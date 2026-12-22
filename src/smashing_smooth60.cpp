// smashing_smooth60.cpp -- 60 FPS: in-between frames.
//
// Goal: a 60 FPS presentation mode that keeps the game's own 30 Hz logic. The
// game shows every frame for two vblanks. On the second (repeated) vblank this
// file shows an in-between image instead: the 3D characters at the midpoint
// of their poses in the shown frame and the next one, which the game has
// already built by then. Research and addresses: docs/research/60fps.md.
//
// Nothing here writes guest state, changes guest timing or alters a native
// frame. The in-between image is drawn into the runtime's private
// presentation target (psx_presentation_gpu_render) and only replaces the
// repeated vblank. Anything that cannot be proven for a frame keeps the
// ordinary repeated image.
//
// What is captured, per game frame (one call of the flip routine):
//   object root   0x8001961c  a0 = object; starts a node tree, clears welds
//   node verts    0x8001a134  a0 = local vertices, a1 = count (plain)
//                 0x80019a48  same, plus a2 = per-vertex morph deltas
//                 GTE rotation/translation already hold the node's matrix
//   node prims    0x80017ea8  a3 = 20-byte primitives (they follow the vertex
//                 array), a2 = count
//   OT links      six `sw $t4,0($t0)` sites in 0x80017ea8: t1 = packet (24 bit),
//                 s3 = primitive being drawn
//   flip          0x80013a34  the frame's ordering table is complete
//   placed        kPlaceSites, 0x8001e3dc  the game puts a thing at a new place
//   turning       0x8001fc74, 0x8001fdac   the game turns a thing toward a point
//
// Timing. flip(n) is entered with OT n complete, before its VSync(2). It then
// shows frame n-1 and starts drawing OT n. So frame n-1 is on screen for the
// next two vblanks, and both scenes of the pair (n-1, n) exist at flip(n):
//
//   flip(n) entry   capture scene n, build midpoint(n-1, n), ask for a
//                   texture snapshot of VRAM (render-thread ordered)
//   vblank A        native frame n-1 (not repeated): the provider renders the
//                   midpoint into the private target, shows native n-1
//   vblank B        repeated n-1: the provider shows the midpoint
//   vblank C        native frame n
//
// 3D packets (tagged at the OT-link sites) get new screen positions from
// interpolated node poses. Everything else in OT n (backdrop, HUD, sprites,
// untagged polygons) is replayed as it is in frame n.
//
// Before a frame's midpoint is used, every tagged vertex is re-projected with
// frame n's own pose and must land on the position the game stored in the
// packet (within one pixel, for GTE division rounding). That proves the
// mesh, weld and projection model for that frame; a frame that fails it is
// never shown.
#include "smashing_smooth60.h"
#include "smashing_gfxdebug.h"

#include "cpu_state.h"
#include "gpu.h"
#include "gpu_render.h"
#include "mod_plugins.h"
#include "pgxp.h"
#include "presentation_gpu.h"

#if defined(__has_include)
// The runtime's PS1 uv-sampling model (header only, not on the include path).
#if __has_include("../psxrecomp/runtime/src/gpu_uv.h")
#include "../psxrecomp/runtime/src/gpu_uv.h"
#define SMOOTH60_SHARED_UV 1
#endif
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

constexpr const char *kPluginId = SMASHING_SMOOTH60_PACKAGE;

constexpr uint32_t kFnObjectRoot = 0x8001961Cu;
constexpr uint32_t kFnNodeVerts = 0x8001A134u;
constexpr uint32_t kFnNodeVertsMorph = 0x80019A48u;
constexpr uint32_t kFnNodePrims = 0x80017EA8u;
constexpr uint32_t kFnFlip = 0x80013A34u;
constexpr uint32_t kFnSpawn = 0x8001E3DCu;      // a0 = entity: sets it up and runs its init
constexpr uint32_t kFnTurnFace = 0x8001FC74u;   // a0 = entity, a1 = point, a2 = largest step
constexpr uint32_t kFnTurnTo = 0x8001FDACu;     // same arguments
// `sw $t4, 0($t0)`: links packet t1 into ordering-table entry t0.
constexpr uint32_t kOtLinkWord = 0xAD0C0000u;
constexpr uint32_t kOtLinkSites[] = {0x800184ECu, 0x80018580u, 0x8001873Cu,
                                     0x80018798u, 0x8001880Cu, 0x800188A0u};
constexpr uint32_t kOtBasePtr = 0x80094BE8u;  // current frame's OT (2001 entries)
constexpr uint32_t kOtEntries = 0x7D1u;
constexpr uint32_t kCameraMatrix = 0x800C9510u;  // PsyQ MATRIX: s16 m[3][3], pad, s32 t[3]
constexpr uint32_t kPrimBytes = 20;
constexpr uint32_t kMaxVerts = 0x79;      // the node renderer skips nodes with more
constexpr uint32_t kMaxPacketsWalked = 16384;

// The lens (H, OFX, OFY) is read from the GTE with each node's matrix. The
// research assumed SetGeomScreen(0x1b8) from init; the first run on hardware
// showed projections ~2.3x too wide with that value, so no constant is kept.

// Camera-cut guards (not measured values): a pair whose camera turns or moves
// further than this in one 30 Hz step, or whose scene mostly changed, keeps
// the ordinary repeated frame instead of smearing across the cut.
constexpr double kCutCameraDegrees = 30.0;
constexpr double kCutCameraMove = 2048.0;
constexpr double kCutMinMatchedNodes = 0.5;

// 0x8001e2e4 draws one game entity (s1): it poses the entity's model, which
// every entity of that kind shares, and walks it with the call that returns
// here. The model pointer comes from a table indexed by entity +0x2c.
constexpr uint32_t kEntityDrawReturn = 0x8001E39Cu;
constexpr uint32_t kModelTable = 0x800C8AF8u;
constexpr uint32_t kEntityModelIndex = 0x2Cu;

// Some things are put straight at a new place while they stay visible. Such a
// thing did not travel there, so it has no halfway position. These are the
// instructions that do it: the store to the entity's x (+0x1c), whose base
// register holds the entity. They come from reading every position write in the
// game's 15 level files and the main program. Left out, because the picture
// does move along: per-frame following (a rider on its mount), root motion, a
// step taken back in the same update, and snaps onto a point the thing had
// already walked up to.
// Every level file loads at the same address. The instruction word tells them
// apart: no other file holds a store to +0x1c at any of these addresses, and a
// hook only runs when the word in memory is the one it was registered with.
// The list must match mod_instruction_sites in game.toml.
struct PlaceSite { uint32_t address, word; };
constexpr PlaceSite kPlaceSites[] = {
    // SAVANNAH
    {0x801F6638u, 0xAE04001Cu}, {0x801F6674u, 0xAE04001Cu}, {0x801F6964u, 0xAE04001Cu},
    {0x801F6A7Cu, 0xAE04001Cu}, {0x801F7D5Cu, 0xAE24001Cu}, {0x801F80ECu, 0xAE04001Cu},
    {0x801F8350u, 0xAE04001Cu}, {0x801FC810u, 0xAE24001Cu}, {0x801FC998u, 0xAE24001Cu},
    {0x801FCE74u, 0xAE24001Cu}, {0x801FCF94u, 0xAE24001Cu}, {0x801FD0E4u, 0xAE24001Cu},
    {0x801FD240u, 0xAE24001Cu}, {0x801FD300u, 0xAE24001Cu}, {0x801FD3C0u, 0xAE24001Cu},
    // BAMBOO
    {0x801F8148u, 0xACA4001Cu},
    // VINE
    {0x801F7700u, 0xAE22001Cu}, {0x801F7DCCu, 0xAE02001Cu},
    // STALAC
    {0x801F6DD8u, 0xACC5001Cu}, {0x801F6E60u, 0xACC5001Cu},
    // NILE: vulture, then turtle and croc
    {0x801F85C0u, 0xAE02001Cu}, {0x801F9528u, 0xAE02001Cu}, {0x801F97F4u, 0xAE02001Cu},
    {0x801F9820u, 0xAE05001Cu},
    // CAPYBARA
    {0x801F65F4u, 0xAE22001Cu},
    // MTAILS
    {0x801F6774u, 0xAE02001Cu},
    // RAVEN: fish, then log and iceberg
    {0x801F8518u, 0xAE04001Cu}, {0x801F8614u, 0xAE04001Cu}, {0x801F87ECu, 0xAE02001Cu},
    {0x801F8B24u, 0xAE02001Cu}, {0x801F8B38u, 0xAE02001Cu}, {0x801F8C60u, 0xAE02001Cu},
    {0x801F8C74u, 0xAE02001Cu}, {0x801F91B0u, 0xAE02001Cu}, {0x801F91C4u, 0xAE02001Cu},
    {0x801F9AECu, 0xAE02001Cu}, {0x801F9D18u, 0xAE02001Cu}, {0x801F9D44u, 0xAE05001Cu},
    // SPHX
    {0x801F62C4u, 0xAE04001Cu}, {0x801F6404u, 0xAE04001Cu}, {0x801F8564u, 0xAE64001Cu},
    // COVER
    {0x801F6564u, 0xAE02001Cu}, {0x801F65C4u, 0xAE02001Cu}, {0x801F6628u, 0xAE02001Cu},
};

// The game builds its camera matrix as a rotation whose screen-x row is
// multiplied by 0x1999 (0x8001ace8), because a 512-wide picture has narrow
// pixels. That stretch is not part of any pose and is taken out before one is
// split into rotation and scale.
constexpr double kScreenStretch = 0x1999 / 4096.0;

// The root node's local matrix (a PsyQ MATRIX) is the entity's place and
// heading in the world; 0x8001e028 writes it just before the walk.
constexpr uint32_t kModelRoot = 0x10u;
constexpr uint32_t kNodeLocal = 0x1Cu;

// Entity heading, 4096 = a full turn. The game turns things in two ways. A
// smooth turn goes through one of two routines (kFnTurnFace, kFnTurnTo) that
// add up to a fixed step each update; the hook on them records that step. Any
// other change writes the new heading: a small one is steering, and one over
// 0x190 is a sudden turn, like Eliza facing where the d-pad points (0x801f7660
// in MENU.BIN, the same code in the levels), which is at least 0x200, one
// eighth of a turn. Called with a step of half a turn the routines write the
// heading whole as well.
constexpr uint32_t kEntityHeading = 0x5Cu;
constexpr int32_t kFastestSteering = 0x190;
constexpr uint32_t kWholeTurn = 0x800u;

enum { R_A0 = 4, R_A1 = 5, R_A2 = 6, R_A3 = 7, R_T0 = 8, R_T1 = 9, R_S1 = 17,
       R_S3 = 19, R_FP = 30, R_RA = 31 };

// ---------------------------------------------------------------------------
// Scene capture (emulation thread)

struct Vert {
    int16_t x, y, z;     // local space, morph applied
    uint8_t flags;       // byte 6 of the guest vertex (bit 1: welded)
    uint8_t weld;        // byte 7: weld slot
    int32_t owner;       // index of the vertex whose screen position this one uses
    uint32_t node;       // index into Scene::nodes
};

// One walk of a model's node tree: one drawn thing.
struct Walk {
    uint32_t object;         // the model
    uint32_t entity;         // the game entity it was drawn for (0: not known)
    uint32_t ordinal;        // earlier walks this frame with the same object and entity
    bool placed;             // the game put it at a new place since it was last drawn
    int32_t step;            // how far the turn routines may have turned it since then
    int32_t heading;         // entity heading (0 without an entity)
    int32_t root[12];        // the root's world matrix: 4.12 rotation, then translation
    int32_t cam[12];         // the camera it is drawn with, same layout
    bool facing;             // the model always faces the camera (model flag 1)
};

struct Node {
    uint32_t object;
    uint32_t walk;           // index into Scene::walks
    uint32_t index;          // order within the object's tree walk
    uint32_t occurrence;     // how many earlier nodes of this walk used the same prims
    int32_t rot[9];          // GTE rotation, 4.12 fixed
    int32_t trans[3];        // GTE translation
    int64_t h, ofx, ofy;     // GTE H (unsigned 16) and OFX/OFY (16.16)
    uint32_t first_vert, vert_count;
    uint32_t prims, prim_count;
    int32_t zsf3;            // GTE average-depth factor, and how far the game shifts
    uint32_t ot_shift;       //   that depth to get an ordering-table slot (set at a link)
};

struct Tag {
    uint32_t node;           // index into Scene::nodes
    uint16_t prim;
    uint8_t v[3];
    uint32_t sxy[3];         // GTE SXY0..2 at the link (diagnostics)
    bool matrix_same;        // GTE matrix at the link == the node's captured one
    uint32_t slot;           // ordering-table entry it was linked into
};

// A 3D triangle as the game drew it, kept for the next pair: when frame n turns
// it away from the viewer, the game leaves it out, but the in-between may still
// need it.
struct Face {
    uint32_t node;           // index into Scene::nodes
    uint16_t prim;
    uint8_t v[3];
    uint8_t count;           // words
    bool precise;            // the renderer drew a corner sub-pixel
    uint32_t slot;
    uint32_t words[9];
    uint32_t e1, tw, mask;   // drawing state it ran under
};

// Where the native renderer draws a tagged vertex, relative to our exact
// (unrounded) projection of it. The renderer can move a corner off the
// packet's whole pixel (PGXP geometry correction); an in-between that ignores
// that disagrees with both native frames around it even when nothing moves.
enum { NAT_UNKNOWN = 0, NAT_INTEGER, NAT_PRECISE };
struct NativeCorner {
    uint8_t kind = NAT_UNKNOWN;
    float dx = 0, dy = 0;    // native position - exact projection (native pixels)
    int32_t x = 0, y = 0;    // the packet's own whole pixel
};

struct Scene {
    std::vector<Walk> walks;
    std::vector<Node> nodes;
    std::vector<Vert> verts;
    std::vector<NativeCorner> native;          // per vertex (owners only)
    std::unordered_map<uint32_t, Tag> tags;   // packet address -> source
    std::vector<Face> faces;                  // tagged triangles, in drawing order
                                              // (empty when no pair was built for the frame)
    int16_t cam_rot[9];
    int32_t cam_trans[3];
    bool valid = false;
    void clear() { walks.clear(); nodes.clear(); verts.clear(); native.clear(); tags.clear(); faces.clear(); valid = false; }
};

// What the game's own code did to an entity between two of its draws. An update
// can move another entity whose draw is already past, so a mark waits for that
// entity's next draw, and it holds for every draw of it in that frame.
struct Mark { bool placed = false; int32_t step = 0; };

struct Capture {
    std::unordered_map<uint32_t, Mark> marks;     // not drawn since
    std::unordered_map<uint32_t, Mark> marks_drawn;   // drawn this frame
    Scene building;
    Scene prev;               // the previous frame's scene (frame n-1)
    uint32_t object = 0;
    uint32_t node_counter = 0;
    // Mesh -> nodes of the current walk that used it. Counted per walk: which
    // meshes a walk draws depends on its animation frame, so a count over the
    // whole frame shifts for everything drawn later when one of several
    // identical things (the ice floes) shows or hides a mesh.
    std::unordered_map<uint32_t, uint32_t> prims_seen;
    int32_t weld[256];
    int32_t current_node = -1;   // node whose primitives are being drawn
    uint32_t objects = 0;
    uint32_t prim_errors = 0;
    int64_t hook_ns = 0;          // host time spent in the hooks this frame
};

Capture g_cap;
int32_t g_env_prev[2] = {0, 0};   // drawing origin at the previous flip
bool g_env_prev_valid = false;
int32_t g_lens[3];   // last captured H, OFX, OFY (overlay)
std::mutex g_stats_mutex;
SmashingSmooth60Stats g_stats{};
std::atomic<int> g_active{0};     // 3D objects captured this session
std::atomic<int> g_enabled{0};    // feature on (activated) this session
std::atomic<int> g_smooth{0};     // show in-betweens (the F10 switch, live)
std::atomic<int> g_point{0};      // debug: in-between at 0 halfway, 1 older frame, 2 newer frame
std::atomic<int> g_before{1};     // debug: timing = before (in-between replaces the native present)
uint64_t g_cost_sum_ns = 0, g_cost_frames = 0, g_cost_max_ns = 0;

// Counters touched by the GL owner (provider / snapshot callback).
std::atomic<int32_t> g_last_display{-1}, g_last_region{-1};
std::atomic<uint32_t> g_shown{0}, g_rendered{0}, g_render_failed{0},
    g_not_ready{0}, g_region_miss{0}, g_snapshot_refused{0},
    g_after_older{0}, g_after_newer{0}, g_late_render{0}, g_pair_missing{0}, g_interlaced{0};

uint32_t rd32(uint32_t a) { return psx_mod_read_word(a); }

int64_t now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct HookTimer {
    int64_t start = now_ns();
    ~HookTimer() { g_cap.hook_ns += now_ns() - start; }
};

void reset_welds() {
    for (int32_t &w : g_cap.weld) w = -1;
}

// The entity being drawn, when the walk comes from the entity draw routine.
uint32_t drawn_entity(const CPUState *cpu, uint32_t model) {
    const uint32_t e = cpu->gpr[R_S1];
    if (cpu->gpr[R_RA] != kEntityDrawReturn || (e & 3) || e < 0x80000000u || e >= 0x80200000u)
        return 0;
    const uint32_t index = rd32(e + kEntityModelIndex);
    if (index >= 0x1000u || rd32(kModelTable + index * 4) != model) return 0;
    return e;
}

Mark *mark_entity(uint32_t e) {
    if ((e & 3) || e < 0x80000000u || e >= 0x80200000u) return nullptr;
    return &g_cap.marks[e];
}

void on_place(CPUState *cpu, uint32_t address) {
    for (const PlaceSite &p : kPlaceSites)
        if (((p.address ^ address) & 0x1FFFFFFFu) == 0) {
            if (Mark *m = mark_entity(cpu->gpr[p.word >> 21 & 31u])) m->placed = true;
            return;
        }
}

// A new thing: it may take the place in memory of one that just went away.
void on_spawn(CPUState *cpu, uint32_t) {
    if (Mark *m = mark_entity(cpu->gpr[R_A0])) *m = Mark{true, 0};
}

void on_turn(CPUState *cpu, uint32_t) {
    const uint32_t step = cpu->gpr[R_A2];
    if (!step || step >= kWholeTurn) return;
    if (Mark *m = mark_entity(cpu->gpr[R_A0]))
        m->step = std::min(m->step + (int32_t)step, (int32_t)kWholeTurn);
}

// A PsyQ MATRIX in guest memory: s16 m[3][3], pad, s32 t[3].
void read_matrix(uint32_t a, int32_t *m) {
    for (uint32_t i = 0; i < 9; ++i) {
        const uint32_t w = rd32(a + i / 2 * 4);
        m[i] = (int16_t)((i & 1) ? (w >> 16) : (w & 0xFFFFu));
    }
    for (uint32_t i = 0; i < 3; ++i) m[9 + i] = (int32_t)rd32(a + 20 + i * 4);
}

// True when the game wrote a new heading whole instead of turning toward it.
bool turned_at_once(const Walk &prev, const Walk &cur) {
    if (!cur.entity) return false;
    const int32_t d = (cur.heading - prev.heading) & 0xFFF;
    return std::min(d, 0x1000 - d) > std::max(kFastestSteering, cur.step);
}

void begin_walk(uint32_t object, uint32_t entity) {
    Walk w{};
    w.object = object;
    w.entity = entity;
    if (entity) {
        const auto waiting = g_cap.marks.find(entity);
        if (waiting != g_cap.marks.end()) {
            g_cap.marks_drawn[entity] = waiting->second;
            g_cap.marks.erase(waiting);
        }
        const auto m = g_cap.marks_drawn.find(entity);
        if (m != g_cap.marks_drawn.end()) { w.placed = m->second.placed; w.step = m->second.step; }
    }
    if (entity) w.heading = (int16_t)(rd32(entity + kEntityHeading) & 0xFFFFu);
    read_matrix(rd32(object + kModelRoot) + kNodeLocal, w.root);
    read_matrix(kCameraMatrix, w.cam);
    w.facing = (rd32(object) & 1u) != 0;
    for (const Walk &o : g_cap.building.walks)
        if (o.object == object && o.entity == entity) ++w.ordinal;
    g_cap.building.walks.push_back(w);
    g_cap.prims_seen.clear();
}

void on_object_root(CPUState *cpu, uint32_t) {
    HookTimer t;
    g_active.store(1, std::memory_order_relaxed);
    g_cap.object = cpu->gpr[R_A0];
    g_cap.node_counter = 0;
    g_cap.current_node = -1;
    ++g_cap.objects;
    begin_walk(g_cap.object, drawn_entity(cpu, g_cap.object));
    reset_welds();
}

void capture_node(CPUState *cpu, bool morph) {
    Scene &s = g_cap.building;
    const uint32_t src = cpu->gpr[R_A0];
    const uint32_t count = cpu->gpr[R_A1];
    if (count == 0 || count >= kMaxVerts) { ++g_cap.prim_errors; return; }
    Node n{};
    n.object = g_cap.object;
    if (s.walks.empty()) begin_walk(g_cap.object, 0);
    n.walk = (uint32_t)s.walks.size() - 1;
    n.index = g_cap.node_counter++;
    // Rotation: ctrl 0..4 pack R11 R12 / R13 R21 / R22 R23 / R31 R32 / R33.
    uint32_t packed[5];
    for (int i = 0; i < 5; ++i) packed[i] = gte_read_ctrl(cpu, (uint8_t)i);
    for (int i = 0; i < 9; ++i) {
        const uint32_t w = packed[i / 2];
        n.rot[i] = (int16_t)((i & 1) ? (w >> 16) : (w & 0xFFFFu));
    }
    for (int i = 0; i < 3; ++i) n.trans[i] = (int32_t)gte_read_ctrl(cpu, (uint8_t)(5 + i));
    n.ofx = (int32_t)gte_read_ctrl(cpu, 24);
    n.ofy = (int32_t)gte_read_ctrl(cpu, 25);
    n.h = gte_read_ctrl(cpu, 26) & 0xFFFFu;   // reads back sign-extended
    g_lens[0] = (int32_t)n.h; g_lens[1] = (int32_t)(n.ofx >> 16); g_lens[2] = (int32_t)(n.ofy >> 16);
    n.first_vert = (uint32_t)s.verts.size();
    n.vert_count = count;
    const uint32_t node_index = (uint32_t)s.nodes.size();
    const uint32_t delta = morph ? cpu->gpr[R_A2] : 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t w0 = rd32(src + i * 8), w1 = rd32(src + i * 8 + 4);
        Vert v{};
        v.x = (int16_t)(w0 & 0xFFFFu);
        v.y = (int16_t)(w0 >> 16);
        v.z = (int16_t)(w1 & 0xFFFFu);
        v.flags = (uint8_t)(w1 >> 16);
        v.weld = (uint8_t)(w1 >> 24);
        v.node = node_index;
        if (morph) {
            // 0x80019a48: x = bits 31..21, y = bits 20..11, z = bits 10..0 (signed).
            const uint32_t d = rd32(delta + i * 4);
            v.x = (int16_t)(v.x + ((int32_t)d >> 21));
            v.y = (int16_t)(v.y + ((int32_t)(d << 11) >> 22));
            v.z = (int16_t)(v.z + ((int32_t)(d << 21) >> 21));
        }
        const int32_t self = (int32_t)s.verts.size();
        v.owner = self;
        if (v.flags & 2) {
            // Joint weld: the first node to project a slot owns it; later nodes
            // reuse that screen position (0x800c8c88 / 0x800c9088 tables).
            int32_t &slot = g_cap.weld[v.weld];
            if (slot < 0) slot = self; else v.owner = slot;
        }
        s.verts.push_back(v);
    }
    s.nodes.push_back(n);
}

void on_node_verts(CPUState *cpu, uint32_t) { HookTimer t; capture_node(cpu, false); }
void on_node_verts_morph(CPUState *cpu, uint32_t) { HookTimer t; capture_node(cpu, true); }

void on_node_prims(CPUState *cpu, uint32_t) {
    HookTimer t;
    Scene &s = g_cap.building;
    if (s.nodes.empty() || s.nodes.back().object != g_cap.object) {
        g_cap.current_node = -1; ++g_cap.prim_errors; return;
    }
    Node &n = s.nodes.back();
    n.prims = cpu->gpr[R_A3];   // 0x80017ea8 walks s3 = a3 in 20-byte steps
    n.prim_count = cpu->gpr[R_A2] & 0xFFFFu;
    n.occurrence = g_cap.prims_seen[n.prims]++;
    g_cap.current_node = (int32_t)s.nodes.size() - 1;
}

void on_ot_link(CPUState *cpu, uint32_t) {
    HookTimer t;
    Scene &s = g_cap.building;
    if (g_cap.current_node < 0) { ++g_cap.prim_errors; return; }
    Node &n = s.nodes[(size_t)g_cap.current_node];
    const uint32_t prim_addr = cpu->gpr[R_S3];
    if (prim_addr < n.prims || (prim_addr - n.prims) % kPrimBytes ||
        (prim_addr - n.prims) / kPrimBytes >= n.prim_count) {
        ++g_cap.prim_errors; return;
    }
    Tag tg{};
    tg.node = (uint32_t)g_cap.current_node;
    tg.prim = (uint16_t)((prim_addr - n.prims) / kPrimBytes);
    const uint32_t idx = rd32(prim_addr);
    for (int i = 0; i < 3; ++i) {
        const int8_t vi = (int8_t)(idx >> (8 * i));
        if (vi < 0 || (uint32_t)vi >= n.vert_count) { ++g_cap.prim_errors; return; }
        tg.v[i] = (uint8_t)vi;
    }
    for (int i = 0; i < 3; ++i) tg.sxy[i] = gte_read_data(cpu, (uint8_t)(12 + i));
    tg.matrix_same = true;
    for (int i = 0; i < 8; ++i) {
        const uint32_t c = gte_read_ctrl(cpu, (uint8_t)i);
        uint32_t want;
        if (i < 5) {
            const uint32_t lo = (uint16_t)n.rot[i * 2];
            const uint32_t hi = i * 2 + 1 < 9 ? (uint16_t)n.rot[i * 2 + 1] : 0u;
            want = lo | (hi << 16);
            if (i == 4) { want &= 0xFFFFu; if ((c & 0xFFFFu) != want) tg.matrix_same = false; continue; }
        } else {
            want = (uint32_t)n.trans[i - 5];
        }
        if (c != want) tg.matrix_same = false;
    }
    n.zsf3 = (int16_t)(gte_read_ctrl(cpu, 29) & 0xFFFFu);
    n.ot_shift = cpu->gpr[R_FP] & 31u;
    tg.slot = (((cpu->gpr[R_T0] & 0x00FFFFFFu) - (rd32(kOtBasePtr) & 0x00FFFFFFu)) & 0x00FFFFFFu) / 4;
    const uint32_t packet = (cpu->gpr[R_T1] & 0x00FFFFFFu) | 0x80000000u;
    s.tags[packet] = tg;
}

// ---------------------------------------------------------------------------
// Pose math

struct Pose { double r[9]; double t[3]; };

Pose node_pose(const Node &n) {
    Pose p;
    for (int i = 0; i < 9; ++i) p.r[i] = n.rot[i] / 4096.0;
    for (int i = 0; i < 3; ++i) p.t[i] = n.trans[i];
    return p;
}

double det3(const double *m) {
    return m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) +
           m[2] * (m[3] * m[7] - m[4] * m[6]);
}

// Splits r into an orthonormal rotation u (det +1) and per-column scale s
// (r = u * diag(s)). Fails when r has shear or a degenerate column.
bool split_scale(const double *r, double *u, double *s) {
    for (int c = 0; c < 3; ++c) {
        s[c] = std::sqrt(r[c] * r[c] + r[3 + c] * r[3 + c] + r[6 + c] * r[6 + c]);
        if (s[c] < 1e-6) return false;
        for (int row = 0; row < 3; ++row) u[row * 3 + c] = r[row * 3 + c] / s[c];
    }
    if (det3(u) < 0) {
        s[0] = -s[0];
        for (int row = 0; row < 3; ++row) u[row * 3] = -u[row * 3];
    }
    for (int a = 0; a < 3; ++a)
        for (int b = a + 1; b < 3; ++b) {
            const double d = u[a] * u[b] + u[3 + a] * u[3 + b] + u[6 + a] * u[6 + b];
            if (std::fabs(d) > 0.02) return false;
        }
    return true;
}

void mat_to_quat(const double *m, double *q) {
    const double tr = m[0] + m[4] + m[8];
    if (tr > 0) {
        const double s = std::sqrt(tr + 1.0) * 2;
        q[0] = 0.25 * s; q[1] = (m[7] - m[5]) / s; q[2] = (m[2] - m[6]) / s; q[3] = (m[3] - m[1]) / s;
    } else if (m[0] > m[4] && m[0] > m[8]) {
        const double s = std::sqrt(1.0 + m[0] - m[4] - m[8]) * 2;
        q[0] = (m[7] - m[5]) / s; q[1] = 0.25 * s; q[2] = (m[1] + m[3]) / s; q[3] = (m[2] + m[6]) / s;
    } else if (m[4] > m[8]) {
        const double s = std::sqrt(1.0 + m[4] - m[0] - m[8]) * 2;
        q[0] = (m[2] - m[6]) / s; q[1] = (m[1] + m[3]) / s; q[2] = 0.25 * s; q[3] = (m[5] + m[7]) / s;
    } else {
        const double s = std::sqrt(1.0 + m[8] - m[0] - m[4]) * 2;
        q[0] = (m[3] - m[1]) / s; q[1] = (m[2] + m[6]) / s; q[2] = (m[5] + m[7]) / s; q[3] = 0.25 * s;
    }
}

void quat_to_mat(const double *q, double *m) {
    const double w = q[0], x = q[1], y = q[2], z = q[3];
    m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y - w * z);     m[2] = 2 * (x * z + w * y);
    m[3] = 2 * (x * y + w * z);     m[4] = 1 - 2 * (x * x + z * z); m[5] = 2 * (y * z - w * x);
    m[6] = 2 * (x * z - w * y);     m[7] = 2 * (y * z + w * x);     m[8] = 1 - 2 * (x * x + y * y);
}

// Shortest-arc rotation with linearly blended scale and translation. Falls
// back to a linear matrix blend when either matrix is not rotation x scale.
Pose blend_pose(const Pose &a, const Pose &b, double alpha) {
    Pose out;
    for (int i = 0; i < 3; ++i) out.t[i] = a.t[i] + (b.t[i] - a.t[i]) * alpha;
    double ua[9], ub[9], sa[3], sb[3];
    if (split_scale(a.r, ua, sa) && split_scale(b.r, ub, sb) &&
        (sa[0] < 0) == (sb[0] < 0)) {
        double qa[4], qb[4];
        mat_to_quat(ua, qa);
        mat_to_quat(ub, qb);
        // A nearly orthonormal matrix gives a nearly unit quaternion; the
        // matrix built back from it must be a true rotation.
        for (double *qq : {qa, qb}) {
            const double l = std::sqrt(qq[0] * qq[0] + qq[1] * qq[1] + qq[2] * qq[2] + qq[3] * qq[3]);
            for (int i = 0; i < 4; ++i) qq[i] /= l;
        }
        double dot = qa[0] * qb[0] + qa[1] * qb[1] + qa[2] * qb[2] + qa[3] * qb[3];
        if (dot < 0) { for (double &c : qb) c = -c; dot = -dot; }
        double wa = 1 - alpha, wb = alpha;
        if (dot < 0.9995) {
            const double th = std::acos(std::min(1.0, dot));
            wa = std::sin((1 - alpha) * th) / std::sin(th);
            wb = std::sin(alpha * th) / std::sin(th);
        }
        double q[4], len = 0;
        for (int i = 0; i < 4; ++i) { q[i] = wa * qa[i] + wb * qb[i]; len += q[i] * q[i]; }
        len = std::sqrt(len);
        for (double &c : q) c /= len;
        // The game's 4.12 matrices are only nearly orthonormal, so the
        // quaternion round trip alone does not give back either endpoint.
        // Turn each endpoint's own rotation part by the blended rotation's
        // offset from that endpoint's quaternion, and blend those: the result
        // is each endpoint exactly when alpha is 0 or 1, or when both
        // frames hold the same matrix (a node that did not move).
        double u[9], ra[9], rb[9];
        quat_to_mat(q, u);
        quat_to_mat(qa, ra);
        quat_to_mat(qb, rb);
        double turned[9];
        for (int row = 0; row < 3; ++row)
            for (int c = 0; c < 3; ++c) {
                double ta = 0, tb = 0;
                for (int k = 0; k < 3; ++k) {
                    // (u * ra^T)[row][k] applied to ua[k][c]; likewise for b.
                    double da = 0, db = 0;
                    for (int j = 0; j < 3; ++j) {
                        da += u[row * 3 + j] * ra[k * 3 + j];
                        db += u[row * 3 + j] * rb[k * 3 + j];
                    }
                    ta += da * ua[k * 3 + c];
                    tb += db * ub[k * 3 + c];
                }
                turned[row * 3 + c] = ta + (tb - ta) * alpha;
            }
        for (int c = 0; c < 3; ++c) {
            const double s = sa[c] + (sb[c] - sa[c]) * alpha;
            for (int row = 0; row < 3; ++row) out.r[row * 3 + c] = turned[row * 3 + c] * s;
        }
        return out;
    }
    for (int i = 0; i < 9; ++i) out.r[i] = a.r[i] + (b.r[i] - a.r[i]) * alpha;
    return out;
}

// a after b: the pose of something placed by b inside a.
Pose compose(const Pose &a, const Pose &b) {
    Pose out;
    for (int row = 0; row < 3; ++row) {
        for (int c = 0; c < 3; ++c)
            out.r[row * 3 + c] = a.r[row * 3] * b.r[c] + a.r[row * 3 + 1] * b.r[3 + c] +
                                 a.r[row * 3 + 2] * b.r[6 + c];
        out.t[row] = a.t[row] + a.r[row * 3] * b.t[0] + a.r[row * 3 + 1] * b.t[1] +
                     a.r[row * 3 + 2] * b.t[2];
    }
    return out;
}

bool invert(const Pose &p, Pose &out) {
    const double *m = p.r;
    const double d = det3(m);
    if (std::fabs(d) < 1e-6) return false;
    const double inv[9] = {
        (m[4] * m[8] - m[5] * m[7]) / d, (m[2] * m[7] - m[1] * m[8]) / d, (m[1] * m[5] - m[2] * m[4]) / d,
        (m[5] * m[6] - m[3] * m[8]) / d, (m[0] * m[8] - m[2] * m[6]) / d, (m[2] * m[3] - m[0] * m[5]) / d,
        (m[3] * m[7] - m[4] * m[6]) / d, (m[1] * m[6] - m[0] * m[7]) / d, (m[0] * m[4] - m[1] * m[3]) / d};
    for (int i = 0; i < 9; ++i) out.r[i] = inv[i];
    for (int row = 0; row < 3; ++row)
        out.t[row] = -(inv[row * 3] * p.t[0] + inv[row * 3 + 1] * p.t[1] + inv[row * 3 + 2] * p.t[2]);
    return true;
}

// Scales the screen-x row of a camera-space pose.
Pose stretch_x(Pose p, double by) {
    for (int c = 0; c < 3; ++c) p.r[c] *= by;
    p.t[0] *= by;
    return p;
}

Pose matrix_pose(const int32_t *m) {
    Pose p;
    for (int i = 0; i < 9; ++i) p.r[i] = m[i] / 4096.0;
    for (int i = 0; i < 3; ++i) p.t[i] = m[9 + i];
    return p;
}

// A drawn thing as a whole, in camera space without the screen stretch, and
// its blend between two frames. The nodes blend inside it, so everything on a
// character turns around the character; blending each node on its own in camera
// space sends every joint along a straight line, through the middle on a turn.
struct WalkBlend {
    Pose to_prev, to_cur;    // camera space -> the thing's own space
    Pose at;                 // the blended thing in camera space
    bool turned = false;     // faces its new heading at once
};

// How far, in radians, a rotation turns to become another. Negative when either
// is not rotation x scale.
double angle_between(const double *a, const double *b) {
    double ua[9], ub[9], sa[3], sb[3], tr = 0;
    if (!split_scale(a, ua, sa) || !split_scale(b, ub, sb)) return -1;
    for (int i = 0; i < 9; ++i) tr += ua[i] * ub[i];
    return std::acos(std::clamp((tr - 1) / 2, -1.0, 1.0));
}

using NodePairs = std::vector<std::pair<const Node *, const Node *>>;   // prev, cur

bool blend_walk(const Walk &prev, const Walk &cur, const NodePairs &nodes, double alpha,
                WalkBlend &out) {
    auto place = [](const Walk &w) {
        Pose p = stretch_x(compose(matrix_pose(w.cam), matrix_pose(w.root)), 1 / kScreenStretch);
        if (w.facing)
            for (int i = 0; i < 9; ++i) p.r[i] = i % 4 == 0;
        return p;
    };
    Pose a = place(prev);
    const Pose b = place(cur);
    if (!invert(a, out.to_prev) || !invert(b, out.to_cur)) return false;
    out.turned = turned_at_once(prev, cur);
    if (out.turned && !cur.facing) {
        // A new heading can also take over a turn that an animation just
        // finished (the climbers in NIGHT): the heading jumps by as much as the
        // body turns back inside it, and nothing turns on screen. Whichever way
        // the body moved less is what happened, inside its heading or in the
        // world, as if the older frame had already had the new heading.
        Walk carried = prev;
        std::copy(cur.root, cur.root + 9, carried.root);
        const Pose c = place(carried);
        Pose to_carried;
        if (invert(c, to_carried)) {
            double inside = 0, world = 0;
            for (const auto &[pn, cn] : nodes) {
                const Pose p = stretch_x(node_pose(*pn), 1 / kScreenStretch);
                const Pose q = compose(out.to_cur, stretch_x(node_pose(*cn), 1 / kScreenStretch));
                const double i = angle_between(compose(out.to_prev, p).r, q.r);
                const double w = angle_between(compose(to_carried, p).r, q.r);
                if (i < 0 || w < 0) continue;
                inside += i * cn->vert_count;
                world += w * cn->vert_count;
            }
            if (world < inside) {
                a = c;
                out.to_prev = to_carried;
                out.turned = false;
            }
        }
    }
    // A sudden turn has no halfway: the game never shows one. The in-between
    // has the new heading; position and limbs still blend.
    if (out.turned) std::copy(b.r, b.r + 9, a.r);
    out.at = blend_pose(a, b, alpha);
    return true;
}

Pose blend_node(const WalkBlend &w, const Node &prev, const Node &cur, double alpha) {
    const Pose a = compose(w.to_prev, stretch_x(node_pose(prev), 1 / kScreenStretch));
    const Pose b = compose(w.to_cur, stretch_x(node_pose(cur), 1 / kScreenStretch));
    return stretch_x(compose(w.at, blend_pose(a, b, alpha)), kScreenStretch);
}

// GTE perspective divide as the hardware computes it: the unsigned
// Newton-Raphson reciprocal from a 257-entry seed table (psx-spx, "GTE
// Division Inaccuracy"; the same algorithm as psxrecomp's gte.cpp, which
// draws the native frames). An exact or rounded H/SZ differs by a unit on
// about a quarter of inputs, which moves a corner by a whole pixel.
uint8_t g_unr_table[0x101];
bool g_unr_ready = false;

uint32_t gte_divide(uint32_t h, uint32_t sz) {
    if (!g_unr_ready) {
        for (uint32_t divisor = 0x8000; divisor < 0x10000; divisor += 0x80) {
            uint32_t xa = 512;
            for (unsigned i = 1; i < 5; i++) xa = (xa * (1024u * 512u - ((divisor >> 7) * xa))) >> 18;
            g_unr_table[(divisor >> 7) & 0xFF] = (uint8_t)(((xa + 1) >> 1) - 0x101);
        }
        g_unr_table[0x100] = g_unr_table[0xFF];
        g_unr_ready = true;
    }
    if (sz * 2 <= h) return 0x1FFFF;
    unsigned shift = 0;
    while (shift < 16 && !(sz & (0x8000u >> shift))) ++shift;
    const uint32_t dividend = h << shift;
    const uint16_t divisor = (uint16_t)((sz << shift) | 0x8000u);
    const int32_t x = 0x101 + g_unr_table[(((divisor & 0x7FFF) + 0x40) >> 7)];
    const int32_t tmp = (((int32_t)divisor * -x) + 0x80) >> 8;
    const int32_t recip = ((x * (131072 + tmp)) + 0x80) >> 8;
    const uint64_t result = ((uint64_t)dividend * (uint32_t)recip + 32768) >> 16;
    return (uint32_t)std::min<uint64_t>(result, 0x1FFFF);
}

// GTE RTPS with sf=1, lm=0, bit for bit: 4.12 rotation, integer translation
// and vertex, MAC >> 12, IR/SZ saturation, UNR divide. False when the
// vertex is past the near limit (2*SZ <= H).
bool gte_rtps(const int32_t *rot, const int32_t *trans, const Node &n, int32_t vx, int32_t vy,
              int32_t vz, int32_t &sx, int32_t &sy) {
    int64_t mac[3];
    for (int r = 0; r < 3; ++r)
        mac[r] = ((int64_t)trans[r] * 4096 + (int64_t)rot[r * 3] * vx + (int64_t)rot[r * 3 + 1] * vy +
                  (int64_t)rot[r * 3 + 2] * vz) >> 12;
    const int64_t ir1 = std::clamp<int64_t>(mac[0], -0x8000, 0x7FFF);
    const int64_t ir2 = std::clamp<int64_t>(mac[1], -0x8000, 0x7FFF);
    const int64_t sz = std::clamp<int64_t>(mac[2], 0, 0xFFFF);
    const int64_t q = gte_divide((uint32_t)n.h, (uint32_t)sz);
    sx = (int32_t)std::clamp<int64_t>((q * ir1 + n.ofx) >> 16, -0x400, 0x3FF);
    sy = (int32_t)std::clamp<int64_t>((q * ir2 + n.ofy) >> 16, -0x400, 0x3FF);
    return sz * 2 > n.h;
}

void gte_project(const Node &n, const Vert &v, int32_t &sx, int32_t &sy) {
    gte_rtps(n.rot, n.trans, n, v.x, v.y, v.z, sx, sy);
}

// ---------------------------------------------------------------------------
// In-between job hand-off (emulation thread -> GL owner)

enum { JOB_FREE = 0, JOB_FILLING, JOB_QUEUED, JOB_READY };

struct Job {
    std::atomic<int> state{JOB_FREE};
    uint64_t seq = 0;
    // Drawing origins (buffers) at flip(n) and at flip(n-1). On Cam's runs
    // (20 Dec) the origin at flip(n) entry is NOT the buffer frame n-1 is
    // displayed from: the game sets the next frame's drawing environment
    // after kicking the previous OT. So region = frame n's buffer and
    // prev = frame n-1's buffer (-1 unknown).
    int32_t region_x = 0, region_y = 0;
    int32_t prev_x = -1, prev_y = -1;
    uint64_t texture_version = 0;
    std::vector<PsxPresentationTriangle> tris;
    std::vector<PsxPresentationMaterial> mats;
};

constexpr int kJobs = 6;
Job g_jobs[kJobs];
uint64_t g_job_seq = 0;   // flips seen; a job's seq is the flip it was built at

// GL-owner state.
struct Presenter {
    uint64_t native_id = 0;            // count of non-repeated presents
    uint64_t rendered_seq = 0;
    uint64_t rendered_native = 0;      // native_id when the target was drawn
    uint64_t output_version = 0;
    uint64_t target_seq = 0;           // pair that belongs after the current native image
    int32_t region_x = -1, region_y = -1;
};
Presenter g_pres;

void release_job(Job &j) {
    if (j.texture_version) psx_presentation_gpu_release(j.texture_version);
    j.texture_version = 0;
    j.state.store(JOB_FREE, std::memory_order_release);
}

void on_snapshot(void *user, uint64_t version) {
    Job &j = *static_cast<Job *>(user);
    j.texture_version = version;
    for (PsxPresentationMaterial &m : j.mats)
        if (m.flags & PSX_PRESENTATION_TEXTURED) m.texture_version = version;
    j.state.store(JOB_READY, std::memory_order_release);
}

// Provider: runs on the GL owner at every native present.
//
// Which in-between belongs next to a native image is decided by which frame
// that image is. Buffer origins can't say (with two buffers, frames n and
// n-2 share one), so the frame distance is the measured kImageLag below: the
// image at a native present is frame (newest pair's seq - kImageLag). Seqs
// count flips, so a flip without a pair leaves a gap and nothing is guessed.
// Measured (Cam's walking record 20 Dec 2026, in-between drawn at the newer
// end of its pair): the image a native present shows is the frame captured
// two flips before the newest built pair. The in-between built from the
// newest pair matched the game image shown five slots (two game frames)
// later, every time. The game builds frame n's OT, the GPU draws it during
// frame n+1, and it is displayed after the next flip. Buffer origins cannot
// tell frame n from n-2 (double buffering), so this is a constant of the
// game's pipeline, not something read per frame.
constexpr uint64_t kImageLag = 2;

Job *job_by_seq(uint64_t seq) {
    for (Job &j : g_jobs)
        if (j.seq == seq && j.state.load(std::memory_order_acquire) == JOB_READY) return &j;
    return nullptr;
}

bool render_job(Job &j, int display_x, int display_y) {
    if (!psx_presentation_gpu_render(j.tris.data(), (uint32_t)j.tris.size(),
                                     j.mats.data(), (uint32_t)j.mats.size())) {
        g_render_failed.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    g_pres.rendered_seq = j.seq;
    g_pres.rendered_native = g_pres.native_id;
    g_pres.output_version = psx_presentation_gpu_output_version();
    g_pres.region_x = display_x;
    g_pres.region_y = display_y;
    g_rendered.fetch_add(1, std::memory_order_relaxed);
    return true;
}

int provide(void *, int display_x, int display_y, int width, int height,
            int repeated, int crop[4]) {
    // The record hotkey (F4) also works with the overlay and panel off.
    smashing_record_poll_hotkey();
    if (!g_smooth.load(std::memory_order_relaxed)) {
        for (Job &j : g_jobs)
            if (j.state.load(std::memory_order_acquire) == JOB_READY) release_job(j);
        return 0;
    }
    // An interlaced display (480 lines) interleaves two fields drawn at
    // different times; one replayed frame cannot stand in for that. Such
    // screens keep the plain repeat.
    if (height > 256) {
        if (!repeated) g_pres.target_seq = 0;
        g_interlaced.fetch_add(1, std::memory_order_relaxed);
        return 0;
    }
    if (g_before.load(std::memory_order_relaxed)) {
        // Timing "before": pair (image - 1, image) replaces the native
        // present and the image itself is seen on the repeated vblank: one
        // vblank of latency, every image in order.
        if (repeated) return 0;
        ++g_pres.native_id;
        g_pres.target_seq = 0;
        g_last_display.store((display_y << 16) | (display_x & 0xFFFF), std::memory_order_relaxed);
        Job *newest = nullptr;
        for (Job &j : g_jobs)
            if (j.state.load(std::memory_order_acquire) == JOB_READY && (!newest || j.seq > newest->seq))
                newest = &j;
        if (!newest) return 0;
        g_last_region.store((newest->region_y << 16) | (newest->region_x & 0xFFFF), std::memory_order_relaxed);
        // The image this present shows is frame newest - kImageLag (see
        // kImageLag): pair (image - 1, image) goes in front of it.
        // The flip hook runs at the flip's entry, before its VSync(2), so
        // where it lands against this present moves with the game's CPU
        // load. Light frames enter flip(n+1) before this vblank (newest is
        // two flips past the image, kImageLag); heavy frames enter it after
        // (newest is one flip past). The buffers alternate every flip, so
        // exactly one of the two candidates has its older frame in the
        // buffer this present shows: that one is the image.
        if (newest->seq <= kImageLag) return 0;
        uint64_t want = newest->seq - kImageLag;
        Job *t = job_by_seq(want);
        bool late_hook = false;
        if (!t || t->prev_x != display_x || t->prev_y != display_y) {
            Job *u = job_by_seq(newest->seq - 1);
            if (u && u->prev_x == display_x && u->prev_y == display_y) {
                t = u;
                want = u->seq;
                late_hook = true;
            }
        }
        for (Job &j : g_jobs)
            if (j.state.load(std::memory_order_acquire) == JOB_READY && j.seq < want) release_job(j);
        if (!t) {
            g_pair_missing.fetch_add(1, std::memory_order_relaxed);
            return 0;
        }
        if (t->prev_x != display_x || t->prev_y != display_y) {
            g_region_miss.fetch_add(1, std::memory_order_relaxed);
            return 0;
        }
        (late_hook ? g_after_newer : g_after_older).fetch_add(1, std::memory_order_relaxed);
        if (t->seq == g_pres.rendered_seq || !render_job(*t, display_x, display_y)) return 0;
        crop[0] = 0; crop[1] = 0; crop[2] = width; crop[3] = height;
        g_shown.fetch_add(1, std::memory_order_relaxed);
        return 1;
    }
    if (!repeated) {
        ++g_pres.native_id;
        g_pres.target_seq = 0;
        g_last_display.store((display_y << 16) | (display_x & 0xFFFF), std::memory_order_relaxed);
        Job *newest = nullptr;
        for (Job &j : g_jobs)
            if (j.state.load(std::memory_order_acquire) == JOB_READY && (!newest || j.seq > newest->seq))
                newest = &j;
        if (newest) {
            g_last_region.store((newest->region_y << 16) | (newest->region_x & 0xFFFF),
                                std::memory_order_relaxed);
            if (newest->prev_x == display_x && newest->prev_y == display_y) {
                g_pres.target_seq = newest->seq + 1 > kImageLag ? newest->seq + 1 - kImageLag : 0;
                g_after_older.fetch_add(1, std::memory_order_relaxed);
            } else if (newest->region_x == display_x && newest->region_y == display_y) {
                g_pres.target_seq = newest->seq + 2 > kImageLag ? newest->seq + 2 - kImageLag : 0;
                g_after_newer.fetch_add(1, std::memory_order_relaxed);
            } else {
                g_region_miss.fetch_add(1, std::memory_order_relaxed);
            }
            // Pairs older than the one this image needs can never be shown.
            const uint64_t keep = g_pres.target_seq ? g_pres.target_seq : newest->seq;
            for (Job &j : g_jobs)
                if (j.state.load(std::memory_order_acquire) == JOB_READY && j.seq < keep)
                    release_job(j);
        }
        if (Job *t = g_pres.target_seq ? job_by_seq(g_pres.target_seq) : nullptr)
            if (t->prev_x == display_x && t->prev_y == display_y) render_job(*t, display_x, display_y);
        return 0;
    }
    if (!g_pres.target_seq) return 0;
    if (g_pres.rendered_seq != g_pres.target_seq || g_pres.rendered_native != g_pres.native_id) {
        // The pair was built after the native present (the frame shown is
        // the newest one). Draw it now: same context, so this present
        // samples it after the draw without waiting on the CPU.
        Job *t = job_by_seq(g_pres.target_seq);
        if (!t || t->prev_x != display_x || t->prev_y != display_y) {
            g_pair_missing.fetch_add(1, std::memory_order_relaxed);
            return 0;
        }
        if (!render_job(*t, display_x, display_y)) return 0;
        g_late_render.fetch_add(1, std::memory_order_relaxed);
    } else {
        if (g_pres.region_x != display_x || g_pres.region_y != display_y) return 0;
        if (!psx_presentation_gpu_output_ready(g_pres.output_version)) {
            g_not_ready.fetch_add(1, std::memory_order_relaxed);
            return 0;
        }
    }
    crop[0] = 0; crop[1] = 0; crop[2] = width; crop[3] = height;
    g_shown.fetch_add(1, std::memory_order_relaxed);
    return 1;
}

// ---------------------------------------------------------------------------
// Ordering-table replay (emulation thread, at flip)

int32_t sext11(uint32_t v) { return (int32_t)(v << 21) >> 21; }

struct Replay {
    std::vector<PsxPresentationTriangle> *tris;
    std::vector<PsxPresentationMaterial> *mats;
    uint32_t e1 = 0, tw = 0, mask = 0;
    bool e1_seen = false;
    bool e5_seen = false;
    int32_t ofs_x = 0, ofs_y = 0;   // frame n's drawing offset, from its own E5
    int16_t clip[4];
};

PsxPresentationMaterial material(const Replay &r, bool textured, bool raw, bool semi,
                                 uint32_t texpage, uint32_t clut, bool dither,
                                 const int lim[4]) {
    PsxPresentationMaterial m{};
    m.flags = (textured ? (uint32_t)PSX_PRESENTATION_TEXTURED : 0u) |
              (textured && raw ? (uint32_t)PSX_PRESENTATION_RAW_TEXTURE : 0u) |
              ((r.mask & 1) ? (uint32_t)PSX_PRESENTATION_MASK_SET : 0u) |
              ((r.mask & 2) ? (uint32_t)PSX_PRESENTATION_MASK_CHECK : 0u) |
              (dither ? (uint32_t)PSX_PRESENTATION_DITHER : 0u);
    uint32_t page = texpage & 0x1FFu;
    if (((page >> 7) & 3) == 3) page = (page & ~0x180u) | 0x100u;  // mode 3 samples as 15 bit
    m.texpage = (uint16_t)page;
    m.texture_window = r.tw & 0xFFFFFu;
    m.clut_x = (uint16_t)((clut & 0x3Fu) * 16);
    m.clut_y = (uint16_t)((clut >> 6) & 0x1FFu);
    m.semi = semi ? (int16_t)((texpage >> 5) & 3) : (int16_t)-1;
    std::memcpy(m.clip, r.clip, sizeof m.clip);
    for (int i = 0; i < 4; ++i) m.uv_limits[i] = (uint16_t)std::clamp(lim[i], 0, 255);
    m.filter = 0;
    return m;
}

void push_tri(Replay &r, uint32_t mat, const double *x, const double *y,
              const int *u, const int *v, const uint32_t *col, double du = 0, double dv = 0) {
    PsxPresentationTriangle t{};
    t.identity = r.tris->size();
    t.resource = mat;
    t.flags = PSX_PRESENTATION_AFFINE_UV;   // the PS1 maps textures affinely
    for (int i = 0; i < 3; ++i) {
        PsxPresentationDrawVertex &d = t.vertices[i];
        d.x = x[i]; d.y = y[i]; d.reciprocal_z = 1.0;
        d.uv[0] = (float)(u[i] + du); d.uv[1] = (float)(v[i] + dv);
        d.color[0] = (float)(col[i] & 0xFF) / 255.0f;
        d.color[1] = (float)((col[i] >> 8) & 0xFF) / 255.0f;
        d.color[2] = (float)((col[i] >> 16) & 0xFF) / 255.0f;
        d.color[3] = 1.0f;
    }
    r.tris->push_back(t);
}

uint32_t push_material(Replay &r, const PsxPresentationMaterial &m) {
    r.mats->push_back(m);
    return (uint32_t)r.mats->size() - 1;
}

// How the game stores a projected corner: SX/SY as the GTE gives them, or
// 512-SX / 240-SY (what the research found). Learned once, then enforced.
enum { FORM_UNKNOWN = 0, FORM_DIRECT, FORM_MIRROR };
int g_form = FORM_UNKNOWN;

struct FrameCounters {
    uint32_t unsupported = 0, lines = 0, verify_fail = 0, verify_direct = 0,
             verify_mirror = 0, inherited_e1 = 0, interpolated = 0, held = 0;
    uint32_t unsupported_op = 0;
    int32_t copy[8] = {0, 0, 0, 0, 0, 0, 0, 0};   // last VRAM copy: src, dst, size, offset
    SmashingSmooth60Diag diag{};
    SmashingSmooth60Native native{};
    SmashingSmooth60Edge edge{};
};

// VRAM-to-VRAM copy into frame n's buffer: the source is read from the
// snapshot as raw 15-bit texels over a black base (a copy writes texel 0 as
// black, while a textured draw would skip it). Only copies whose destination
// lies inside the frame and whose source lies outside it can be replayed.
bool copy_rect(Replay &r, const uint32_t *w, FrameCounters &fc) {
    const int32_t sx = (int32_t)(w[1] & 0x3FFu), sy = (int32_t)((w[1] >> 16) & 0x1FFu);
    const int32_t dx = (int32_t)(w[2] & 0x3FFu), dy = (int32_t)((w[2] >> 16) & 0x1FFu);
    int32_t cw = (int32_t)(w[3] & 0xFFFFu), ch = (int32_t)(w[3] >> 16);
    cw = cw ? ((cw - 1) & 0x3FF) + 1 : 0x400;
    ch = ch ? ((ch - 1) & 0x1FF) + 1 : 0x200;
    fc.copy[0] = sx; fc.copy[1] = sy; fc.copy[2] = dx; fc.copy[3] = dy;
    fc.copy[4] = cw; fc.copy[5] = ch; fc.copy[6] = r.e5_seen ? r.ofs_x : -1;
    fc.copy[7] = r.e5_seen ? r.ofs_y : -1;
    // A copy onto itself leaves VRAM unchanged (the game issues a 2x1 one at
    // 0,0 every frame); there is nothing to replay.
    if (sx == dx && sy == dy) return true;
    if (!r.e5_seen) return false;
    const int32_t fw = r.clip[2] + 1, fh = r.clip[3] + 1;   // frame size
    const int32_t rx = dx - r.ofs_x, ry = dy - r.ofs_y;
    if (rx < 0 || ry < 0 || rx + cw > fw || ry + ch > fh) return false;
    if (sx < r.ofs_x + fw && sx + cw > r.ofs_x && sy < r.ofs_y + fh && sy + ch > r.ofs_y)
        return false;   // reads this frame's own drawing: not in the snapshot
    Replay base = r;
    base.mask = r.mask;
    const int none[4] = {0, 0, 0, 0};
    const uint32_t black = push_material(r, material(base, false, false, false, 0, 0, false, none));
    const uint32_t col0[3] = {0, 0, 0}, colw[3] = {0x808080u, 0x808080u, 0x808080u};
    const int zuv[3] = {0, 0, 0};
    const double x0 = rx, y0 = ry, x1 = rx + cw, y1 = ry + ch;
    { const double tx[3] = {x0, x1, x0}, ty[3] = {y0, y0, y1}; push_tri(r, black, tx, ty, zuv, zuv, col0); }
    { const double tx[3] = {x1, x0, x1}, ty[3] = {y0, y1, y1}; push_tri(r, black, tx, ty, zuv, zuv, col0); }
    // 15-bit texture pages: base x in 64-texel steps, y in 256-line steps,
    // u/v up to 255 within a page.
    for (int32_t oy = 0; oy < ch;) {
        const int32_t py = sy + oy, page_y = py & ~255, v = py - page_y;
        const int32_t th = std::min(ch - oy, 256 - v);
        for (int32_t ox = 0; ox < cw;) {
            const int32_t px = sx + ox, page_x = px & ~63, u = px - page_x;
            const int32_t tw = std::min(cw - ox, 256 - u);
            const uint32_t page = (uint32_t)(page_x / 64) | ((uint32_t)(page_y / 256) << 4) | (2u << 7);
            const int lim[4] = {u, v, u + tw - 1, v + th - 1};
            Replay tex = r;
            tex.tw = 0;
            const uint32_t m = push_material(r, material(tex, true, true, false, page, 0, false, lim));
            const double ax = rx + ox, ay = ry + oy, bx = ax + tw, by = ay + th;
            { const double tx[3] = {ax, bx, ax}, ty[3] = {ay, ay, by};
              const int us[3] = {u, u + tw, u}, vs[3] = {v, v, v + th};
              push_tri(r, m, tx, ty, us, vs, colw); }
            { const double tx[3] = {bx, ax, bx}, ty[3] = {ay, by, by};
              const int us[3] = {u + tw, u, u + tw}, vs[3] = {v, v + th, v + th};
              push_tri(r, m, tx, ty, us, vs, colw); }
            ox += tw;
        }
        oy += th;
    }
    return true;
}

// A single line (GP0 0x40-0x47 flat, 0x50-0x57 shaded) as the native renderer
// draws it above 1x: a quad one native pixel thick, one pixel per step along
// the longer axis, with both end pixels covered (line_to_quad in
// gpu_gl_renderer.c). It stays at frame n's position, like a sprite.
void replay_line(Replay &r, const uint32_t *w) {
    const uint32_t op = w[0] >> 24;
    const bool shaded = op & 0x10, semi = op & 2;
    const uint32_t v0 = w[1], v1 = w[shaded ? 3 : 2];
    const int32_t ix0 = sext11(v0 & 0xFFFFu), iy0 = sext11(v0 >> 16);
    const int32_t ix1 = sext11(v1 & 0xFFFFu), iy1 = sext11(v1 >> 16);
    // The GPU itself skips a line longer than this.
    if (std::abs(ix1 - ix0) >= 1024 || std::abs(iy1 - iy0) >= 512) return;
    const double x0 = ix0 + 0.5, y0 = iy0 + 0.5, x1 = ix1 + 0.5, y1 = iy1 + 0.5;
    const double dx = x1 - x0, dy = y1 - y0;
    double ex, ey, nx = 0, ny = 0;   // half a pixel along, and across
    if (std::fabs(dx) >= std::fabs(dy)) {
        ex = dx < 0 ? -0.5 : 0.5;
        ey = dx != 0 ? ex * dy / dx : 0.0;
        ny = 0.5;
    } else {
        ey = dy < 0 ? -0.5 : 0.5;
        ex = ey * dx / dy;
        nx = 0.5;
    }
    const double ax = x0 - ex, ay = y0 - ey, bx = x1 + ex, by = y1 + ey;
    const uint32_t c0 = w[0] & 0xF8F8F8u, c1 = shaded ? w[2] & 0xF8F8F8u : c0;
    const int none[4] = {0, 0, 0, 0}, zuv[3] = {0, 0, 0};
    const bool dither = shaded && ((r.e1 >> 9) & 1);
    const uint32_t mat = push_material(r, material(r, false, false, semi, r.e1, 0, dither, none));
    { const double tx[3] = {ax - nx, bx - nx, ax + nx}, ty[3] = {ay - ny, by - ny, ay + ny};
      const uint32_t col[3] = {c0, c1, c0};
      push_tri(r, mat, tx, ty, zuv, zuv, col); }
    { const double tx[3] = {bx - nx, ax + nx, bx + nx}, ty[3] = {by - ny, ay + ny, by + ny};
      const uint32_t col[3] = {c1, c0, c1};
      push_tri(r, mat, tx, ty, zuv, zuv, col); }
}

struct PolyWords {
    int n;
    uint32_t xy_word[4];   // index of each corner's position word in the command
    int32_t x[4], y[4];
    int u[4], v[4];
    uint32_t col[4];
    uint32_t clut, tpage;
};

bool decode_poly(const uint32_t *w, uint32_t count, PolyWords &p) {
    const uint32_t op = w[0] >> 24;
    const bool quad = op & 8, tex = op & 4, gouraud = op & 0x10;
    p.n = quad ? 4 : 3;
    uint32_t k = 1;
    p.clut = p.tpage = 0;
    for (int i = 0; i < p.n; ++i) {
        if (gouraud && i > 0) { if (k >= count) return false; p.col[i] = w[k++] & 0xFFFFFFu; }
        else p.col[i] = w[0] & 0xFFFFFFu;
        if (k >= count) return false;
        p.xy_word[i] = k;
        p.x[i] = sext11(w[k] & 0xFFFFu);
        p.y[i] = sext11(w[k] >> 16);
        ++k;
        p.u[i] = p.v[i] = 0;
        if (tex) {
            if (k >= count) return false;
            p.u[i] = (int)(w[k] & 0xFF);
            p.v[i] = (int)((w[k] >> 8) & 0xFF);
            if (i == 0) p.clut = w[k] >> 16;
            if (i == 1) p.tpage = w[k] >> 16;
            ++k;
        }
    }
    return true;
}

// How the native renderer samples one triangle's texture, given the whole-pixel
// corners the game drew it with: sampling bounds, and the part of a texel it
// adds along each axis (center-sample compensation, gpu_uv.h).
struct TriUv {
    double du = 0, dv = 0;
    int lim[4] = {0, 0, 255, 255};
};

TriUv native_tri_uv(const int32_t *xs, const int32_t *ys, const int *us, const int *vs) {
    TriUv t;
#ifdef SMOOTH60_SHARED_UV
    const int x[3] = {xs[0], xs[1], xs[2]}, y[3] = {ys[0], ys[1], ys[2]};
    float off[2];
    psx_uv_tri_center_sample(x, y, us, vs, 0, off, t.lim);
    t.du = off[0];
    t.dv = off[1];
#else
    (void)xs; (void)ys;
    t.lim[0] = std::min({us[0], us[1], us[2]}); t.lim[2] = std::max({us[0], us[1], us[2]});
    t.lim[1] = std::min({vs[0], vs[1], vs[2]}); t.lim[3] = std::max({vs[0], vs[1], vs[2]});
#endif
    return t;
}

// The in-between's sampling lies between its two native frames', as its
// corners do. Worked out from the in-between's own fractional corners instead,
// rounded down, it would follow a shape neither native frame had.
TriUv blend_tri_uv(const TriUv &prev, const TriUv &cur, double alpha) {
    TriUv t;
    t.du = (1 - alpha) * prev.du + alpha * cur.du;
    t.dv = (1 - alpha) * prev.dv + alpha * cur.dv;
    for (int i = 0; i < 2; ++i) {
        t.lim[i] = std::min(prev.lim[i], cur.lim[i]);
        t.lim[i + 2] = std::max(prev.lim[i + 2], cur.lim[i + 2]);
    }
    return t;
}

// Diagnostics for a tagged packet that failed the check: which nearby
// explanation (neighbouring primitive, corner order, raw GTE output) fits.
bool corners_match(const Scene &cur, const Node &n, int prim, const int32_t *px,
                   const int32_t *py, int form, int perm) {
    static const int kPerm[6][3] = {{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
    if (prim < 0 || (uint32_t)prim >= n.prim_count) return false;
    const uint32_t idx = rd32(n.prims + (uint32_t)prim * kPrimBytes);
    for (int i = 0; i < 3; ++i) {
        const int8_t vi = (int8_t)(idx >> (8 * kPerm[perm][i]));
        if (vi < 0 || (uint32_t)vi >= n.vert_count) return false;
        const Vert &ov = cur.verts[(uint32_t)cur.verts[n.first_vert + (uint32_t)vi].owner];
        int32_t sx, sy;
        gte_project(cur.nodes[ov.node], ov, sx, sy);
        if (form == FORM_MIRROR) { sx = 512 - sx; sy = 240 - sy; }
        if (std::abs(px[i] - sx) > 1 || std::abs(py[i] - sy) > 1) return false;
    }
    return true;
}

void diagnose(const Scene &cur, const Tag &tg, uint32_t op, const int32_t *px,
              const int32_t *py, int n_corners, FrameCounters &fc) {
    SmashingSmooth60Diag &d = fc.diag;
    const Node &n = cur.nodes[tg.node];
    if (tg.matrix_same) ++d.matrix_same;
    int sxy_direct = 1, sxy_mirror = 1;
    for (int i = 0; i < 3; ++i) {
        const int32_t sx = (int16_t)(tg.sxy[i] & 0xFFFFu), sy = (int16_t)(tg.sxy[i] >> 16);
        if (sx != px[i] || sy != py[i]) sxy_direct = 0;
        if (512 - sx != px[i] || 240 - sy != py[i]) sxy_mirror = 0;
    }
    d.sxy_direct += (uint32_t)sxy_direct;
    d.sxy_mirror += (uint32_t)sxy_mirror;
    if (n_corners == 4) ++d.quads;
    for (int form = FORM_DIRECT; form <= FORM_MIRROR; ++form) {
        if (corners_match(cur, n, tg.prim - 1, px, py, form, 0)) { ++d.prev_prim; break; }
        if (corners_match(cur, n, tg.prim + 1, px, py, form, 0)) { ++d.next_prim; break; }
        bool perm = false;
        for (int k = 1; k < 6 && !perm; ++k) perm = corners_match(cur, n, tg.prim, px, py, form, k);
        if (perm) { ++d.permuted; break; }
    }
    if (d.op) return;   // keep the first failure of the frame
    d.op = op;
    d.corners = (uint32_t)n_corners;
    for (int i = 0; i < 3; ++i) {
        d.pkt[i * 2] = (int16_t)px[i];
        d.pkt[i * 2 + 1] = (int16_t)py[i];
        d.sxy[i * 2] = (int16_t)(tg.sxy[i] & 0xFFFFu);
        d.sxy[i * 2 + 1] = (int16_t)(tg.sxy[i] >> 16);
        const Vert &ov = cur.verts[(uint32_t)cur.verts[n.first_vert + tg.v[i]].owner];
        int32_t sx, sy;
        gte_project(cur.nodes[ov.node], ov, sx, sy);
        d.gte[i * 2] = (int16_t)sx;
        d.gte[i * 2 + 1] = (int16_t)sy;
    }
}


// Screen position for a tagged vertex at the midpoint. Returns false when the
// vertex cannot be paired with the previous frame (it then keeps frame n).
struct Midpoint {
    const Scene *cur, *prev;
    const std::vector<int32_t> *match;   // cur node -> prev node or -1
    std::vector<Pose> poses;             // per cur node, blended
    std::vector<uint8_t> pose_ok;
    std::vector<uint8_t> turned;         // per cur node: its thing turned at once
    double alpha = 0.5;
};

// Exact (unrounded) screen position of a camera-space point under node n's
// lens, in the packet's stored form.
bool exact_xy(const Node &n, double X, double Y, double Z, bool mirror, double &px, double &py) {
    const double h = (double)n.h;
    if (Z * 2 <= h) return false;     // past the GTE's near limit
    const double sx = ((double)n.ofx + h * 65536.0 * X / Z) / 65536.0;
    const double sy = ((double)n.ofy + h * 65536.0 * Y / Z) / 65536.0;
    px = mirror ? 512.0 - sx : sx;
    py = mirror ? 240.0 - sy : sy;
    return true;
}

// Exact position of vertex `owner` of scene s under its own frame's pose.
bool exact_vertex_xy(const Scene &s, uint32_t owner, bool mirror, double &px, double &py) {
    const Vert &v = s.verts[owner];
    const Node &n = s.nodes[v.node];
    double c[3];
    for (int r = 0; r < 3; ++r)
        c[r] = (double)n.trans[r] + (n.rot[r * 3] * (double)v.x + n.rot[r * 3 + 1] * (double)v.y +
                                     n.rot[r * 3 + 2] * (double)v.z) / 4096.0;
    return exact_xy(n, c[0], c[1], c[2], mirror, px, py);
}

// Where the game drew vertex `owner` in the previous frame, or null.
const NativeCorner *prev_corner(const Midpoint &mp, uint32_t owner) {
    const uint32_t ni = mp.cur->verts[owner].node;
    const int32_t pi = (*mp.match)[ni];
    if (pi < 0) return nullptr;
    if (mp.turned[ni]) return nullptr;   // drawn from another side: nothing to compare
    const size_t i = mp.prev->nodes[(size_t)pi].first_vert + (owner - mp.cur->nodes[ni].first_vert);
    if (i >= mp.prev->native.size() || mp.prev->native[i].kind == NAT_UNKNOWN) return nullptr;
    return &mp.prev->native[i];
}

// The game draws a one-sided triangle only when this is negative (NCLIP at
// 0x80017fbc). Mirroring both axes, as the packets do, does not change it.
double facing(const double *x, const double *y) {
    return x[0] * (y[1] - y[2]) + x[1] * (y[2] - y[0]) + x[2] * (y[0] - y[1]);
}

// True when frame s's own pose turns this triangle of node n away.
bool faced_away(const Scene &s, const Node &n, const uint8_t *v) {
    double x[3], y[3];
    for (int i = 0; i < 3; ++i) {
        const Vert &ov = s.verts[(size_t)s.verts[n.first_vert + v[i]].owner];
        int32_t sx, sy;
        gte_project(s.nodes[ov.node], ov, sx, sy);
        x[i] = sx; y[i] = sy;
    }
    return facing(x, y) >= 0;
}

bool two_sided(const Node &n, uint16_t prim) {
    return (rd32(n.prims + (uint32_t)prim * kPrimBytes) >> 24 & 1u) != 0;
}

uint64_t face_key(uint32_t node, uint16_t prim) { return (uint64_t)node << 16 | prim; }

struct MidpointCounts { uint32_t anchored = 0, gte_grid = 0; };

bool midpoint_xy(Midpoint &mp, uint32_t owner, bool mirror, double &px, double &py,
                 MidpointCounts &mc) {
    const Vert &v = mp.cur->verts[owner];
    const uint32_t ni = v.node;
    const int32_t pi = (*mp.match)[ni];
    if (pi < 0 || !mp.pose_ok[ni]) return false;
    const Node &cn = mp.cur->nodes[ni];
    const Node &pn = mp.prev->nodes[(size_t)pi];
    const uint32_t prev_index = pn.first_vert + (owner - cn.first_vert);
    const Vert &pv = mp.prev->verts[prev_index];
    const double lx = pv.x + (v.x - pv.x) * mp.alpha;
    const double ly = pv.y + (v.y - pv.y) * mp.alpha;
    const double lz = pv.z + (v.z - pv.z) * mp.alpha;
    const Pose &p = mp.poses[ni];
    const double X = p.t[0] + p.r[0] * lx + p.r[1] * ly + p.r[2] * lz;
    const double Y = p.t[1] + p.r[3] * lx + p.r[4] * ly + p.r[5] * lz;
    const double Z = p.t[2] + p.r[6] * lx + p.r[7] * ly + p.r[8] * lz;
    const double h = (double)cn.h;
    if (Z * 2 <= h) return false;     // past the GTE's near limit

    // Anchor to where the renderer actually drew this corner in the two
    // native frames around the in-between: the blend of both frames' offsets
    // from the exact projection. A corner that does not move then lands
    // exactly where both native frames put it (the GTE's whole pixel, or off
    // it with PGXP geometry correction), and one that moves lands between
    // its two native positions. Rounding the in-between to whole pixels
    // instead splits things that move less than a pixel a frame: some corners
    // of one flat piece round forward and the others back.
    static const NativeCorner kNone;
    const NativeCorner &nc = owner < mp.cur->native.size() ? mp.cur->native[owner] : kNone;
    const NativeCorner &np = prev_index < mp.prev->native.size() && !mp.turned[ni]
                                 ? mp.prev->native[prev_index] : kNone;
    if (nc.kind != NAT_UNKNOWN || np.kind != NAT_UNKNOWN) {
        double ex, ey;
        if (!exact_xy(cn, X, Y, Z, mirror, ex, ey)) return false;
        double dx, dy;
        if (nc.kind != NAT_UNKNOWN && np.kind != NAT_UNKNOWN) {
            dx = (1 - mp.alpha) * np.dx + mp.alpha * nc.dx;
            dy = (1 - mp.alpha) * np.dy + mp.alpha * nc.dy;
        } else {
            const NativeCorner &k = nc.kind != NAT_UNKNOWN ? nc : np;
            dx = k.dx; dy = k.dy;
        }
        // To the renderer's own 16.16, so that float noise cannot move an
        // unmoved corner across a pixel edge.
        px = std::round((ex + dx) * 65536.0) / 65536.0;
        py = std::round((ey + dy) * 65536.0) / 65536.0;
        ++mc.anchored;
        return true;
    }

    // Neither frame's position is known. The in-between is what the GTE
    // itself would produce if the game had fed it the blended pose: matrix
    // and vertex quantized to the registers the game loads (4.12 rotation,
    // integer translation, int16 vertex), then RTPS bit for bit.
    int32_t rot[9], trans[3];
    for (int i = 0; i < 9; ++i) rot[i] = (int32_t)std::lround(p.r[i] * 4096.0);
    for (int i = 0; i < 3; ++i) trans[i] = (int32_t)std::lround(p.t[i]);
    int32_t sx, sy;
    if (!gte_rtps(rot, trans, cn, (int32_t)std::lround(lx), (int32_t)std::lround(ly),
                  (int32_t)std::lround(lz), sx, sy))
        return false;
    px = mirror ? 512.0 - sx : sx;
    py = mirror ? 240.0 - sy : sy;
    ++mc.gte_grid;
    return true;
}

// The faces of frame n-1 that frame n turned away, where the in-between still
// sees them. Each comes with the ordering-table slot to draw it from: its own,
// moved by the change in the depth the game sorts it by.
struct Extra { const Face *face; uint32_t slot; double x[3], y[3]; };

std::vector<Extra> hidden_faces(Midpoint &mp, bool mirror, MidpointCounts &mc) {
    const Scene &cur = *mp.cur, &prev = *mp.prev;
    std::vector<Extra> out;
    std::vector<int32_t> now(prev.nodes.size(), -1);   // prev node -> cur node
    for (size_t i = 0; i < cur.nodes.size(); ++i)
        if ((*mp.match)[i] >= 0 && mp.pose_ok[i] && !mp.turned[i]) now[(size_t)(*mp.match)[i]] = (int32_t)i;
    std::unordered_set<uint64_t> drawn;
    for (const auto &t : cur.tags) drawn.insert(face_key(t.second.node, t.second.prim));
    for (const Face &f : prev.faces) {
        const int32_t ni = now[f.node];
        if (ni < 0 || drawn.count(face_key((uint32_t)ni, f.prim))) continue;
        const Node &cn = cur.nodes[(size_t)ni], &pn = prev.nodes[f.node];
        // Left out for another reason (off the screen): not ours to add.
        if (two_sided(cn, f.prim) || !faced_away(cur, cn, f.v)) continue;
        Extra e{&f, f.slot, {}, {}};
        bool ok = true;
        double z_prev = 0, z_mid = 0;
        for (int i = 0; i < 3 && ok; ++i) {
            const uint32_t owner = (uint32_t)cur.verts[cn.first_vert + f.v[i]].owner;
            ok = midpoint_xy(mp, owner, mirror, e.x[i], e.y[i], mc);
            if (!ok) break;
            const Vert &pv = prev.verts[(size_t)prev.verts[pn.first_vert + f.v[i]].owner];
            const Node &on = prev.nodes[pv.node];
            z_prev += on.trans[2] + (on.rot[6] * (double)pv.x + on.rot[7] * (double)pv.y +
                                     on.rot[8] * (double)pv.z) / 4096.0;
            const Vert &v = cur.verts[owner];
            const Pose &p = mp.poses[v.node];
            z_mid += p.t[2] + p.r[6] * v.x + p.r[7] * v.y + p.r[8] * v.z;
        }
        if (!ok || facing(e.x, e.y) >= 0) continue;
        // Bit 4 marks a primitive with a fixed depth: it keeps its slot.
        if (!(rd32(cn.prims + (uint32_t)f.prim * kPrimBytes) >> 24 & 0x10u)) {
            auto depth = [&](double z) {
                return (int64_t)std::floor(z * pn.zsf3 / 4096.0) >> pn.ot_shift;
            };
            e.slot = (uint32_t)std::clamp<int64_t>((int64_t)f.slot - (depth(z_mid) - depth(z_prev)),
                                                   0, kOtEntries - 1);
        }
        out.push_back(e);
    }
    return out;
}

// A node's identity within the frame, given the index its walk pairs under.
uint64_t node_key(const Node &n, uint32_t walk) {
    return ((uint64_t)(n.prims & 0x1FFFFFu)) | ((uint64_t)(n.occurrence & 0x3FFu) << 21) |
           ((uint64_t)(n.vert_count & 0xFFu) << 31) | ((uint64_t)walk << 39);
}

// Pairs each walk of cur with the walk of prev that drew the same thing, or -1.
// Things that share an identity (one entity drawn several times, or walks with
// no known entity) are told apart by draw order only, which says nothing once
// their number changes: they pair only while it stays the same.
std::vector<int32_t> match_walks(const Scene &prev, const Scene &cur) {
    auto same = [](const Walk &a, const Walk &b) { return a.object == b.object && a.entity == b.entity; };
    std::vector<int32_t> out(cur.walks.size(), -1);
    for (size_t i = 0; i < cur.walks.size(); ++i) {
        const Walk &w = cur.walks[i];
        uint32_t now = 0, before = 0;
        int32_t at = -1;
        for (const Walk &o : cur.walks) now += same(o, w);
        for (size_t k = 0; k < prev.walks.size(); ++k)
            if (same(prev.walks[k], w)) {
                ++before;
                if (prev.walks[k].ordinal == w.ordinal) at = (int32_t)k;
            }
        if (now == before) out[i] = at;
    }
    return out;
}

void read_camera(Scene &s) {
    for (int i = 0; i < 9; ++i) {
        const uint32_t w = rd32(kCameraMatrix + (uint32_t)(i / 2) * 4);
        s.cam_rot[i] = (int16_t)((i & 1) ? (w >> 16) : (w & 0xFFFFu));
    }
    for (int i = 0; i < 3; ++i) s.cam_trans[i] = (int32_t)rd32(kCameraMatrix + 20 + (uint32_t)i * 4);
}

bool camera_cut(const Scene &a, const Scene &b) {
    if (!std::memcmp(a.cam_rot, b.cam_rot, sizeof a.cam_rot) &&
        !std::memcmp(a.cam_trans, b.cam_trans, sizeof a.cam_trans))
        return false;   // the fixed-camera rooms
    double ra[9], rb[9];
    for (int i = 0; i < 9; ++i) { ra[i] = a.cam_rot[i] / 4096.0; rb[i] = b.cam_rot[i] / 4096.0; }
    // Angle of ra^T rb.
    double tr = 0;
    for (int c = 0; c < 3; ++c)
        for (int row = 0; row < 3; ++row) tr += ra[row * 3 + c] * rb[row * 3 + c];
    const double cosang = std::clamp((tr - 1) / 2, -1.0, 1.0);
    const double deg = std::acos(cosang) * 180.0 / 3.14159265358979;
    double move = 0;
    for (int i = 0; i < 3; ++i) {
        const double d = (double)b.cam_trans[i] - a.cam_trans[i];
        move += d * d;
    }
    return deg > kCutCameraDegrees || std::sqrt(move) > kCutCameraMove;
}

// Builds midpoint(prev, cur) into job. Returns true when the job may be shown.
// The renderer's texture filter for one primitive, by its own rule
// (gpu_textured_triangle): "stable" (2) only filters proven world geometry,
// i.e. a triangle drawn with a sub-pixel position; the other modes filter
// everything textured.
uint8_t native_filter(int mode, bool precise) {
    if (mode < 0 || mode > 3) return 0;
    if (mode == 2 && !precise) return 0;
    return (uint8_t)mode;
}

// Records a primitive that lies along the frame's outer edge in a thin strip
// (the map's red border hunt).
void note_edge(Replay &r, FrameCounters &fc, uint32_t op, double x0, double y0, double x1,
               double y1, uint32_t col, int semi) {
    const double w = x1 - x0, h = y1 - y0;
    if (w > 2.5 && h > 2.5) return;
    if (x0 > r.clip[0] + 1 && y0 > r.clip[1] + 1 && x1 < r.clip[2] && y1 < r.clip[3]) return;
    SmashingSmooth60Edge &e = fc.edge;
    if (!e.thin++) {
        e.op = op; e.x = (int16_t)std::floor(x0); e.y = (int16_t)std::floor(y0);
        e.w = (int16_t)std::ceil(w); e.h = (int16_t)std::ceil(h);
        e.col = col; e.semi = (int8_t)semi;
    }
}

bool build_job(Scene &cur, const Scene &prev, Job &job, FrameCounters &fc,
               SmashingSmooth60Stats &st) {
    // Pair nodes by explicit identity: the thing drawn (entity and model),
    // then mesh (prims), occurrence within it, and size.
    // An identity that is not unique in either frame pairs nothing.
    constexpr uint32_t kAmbiguous = 0xFFFFFFFFu;
    const std::vector<int32_t> walk_match = match_walks(prev, cur);
    constexpr uint32_t kNoWalk = 0xFFFFFFu;
    auto cur_key = [&](const Node &n) {
        const int32_t w = walk_match[n.walk];
        return node_key(n, w < 0 ? kNoWalk : (uint32_t)w);
    };
    std::unordered_map<uint64_t, uint32_t> prev_index, cur_count;
    prev_index.reserve(prev.nodes.size() * 2);
    for (uint32_t i = 0; i < prev.nodes.size(); ++i) {
        auto ins = prev_index.emplace(node_key(prev.nodes[i], prev.nodes[i].walk), i);
        if (!ins.second) ins.first->second = kAmbiguous;
    }
    for (const Node &n : cur.nodes) ++cur_count[cur_key(n)];
    std::vector<int32_t> match(cur.nodes.size(), -1);
    uint32_t matched = 0;
    for (uint32_t i = 0; i < cur.nodes.size(); ++i) {
        if (walk_match[cur.nodes[i].walk] < 0) continue;
        const uint64_t key = cur_key(cur.nodes[i]);
        auto it = prev_index.find(key);
        if (it == prev_index.end()) continue;
        if (it->second == kAmbiguous || cur_count[key] != 1) { ++st.nodes_ambiguous; continue; }
        match[i] = (int32_t)it->second;
        ++matched;
    }
    st.nodes_matched = matched;
    if (cur.nodes.empty() || matched < cur.nodes.size() * kCutMinMatchedNodes ||
        camera_cut(prev, cur)) {
        ++st.cuts;
        return false;
    }
    // A thing the game just put at a new place stays at frame n.
    std::vector<uint8_t> placed(cur.walks.size(), 0);
    for (size_t i = 0; i < cur.walks.size(); ++i) {
        const int32_t w = walk_match[i];
        placed[i] = w >= 0 && cur.walks[i].placed;
        st.placed += placed[i];
    }
    for (size_t i = 0; i < cur.nodes.size(); ++i)
        if (placed[cur.nodes[i].walk]) match[i] = -1;

    Midpoint mp;
    MidpointCounts mc;
    // Debug (Debug tools > 60 FPS in-between at): draw an endpoint
    // instead of the halfway point. Since unmoved corners are bit-exact, an
    // endpoint in-between matches its game frame pixel for pixel, so a
    // record shows exactly which game frame each in-between sits next to.
    {
        const int point = g_point.load(std::memory_order_relaxed);
        mp.alpha = point == 1 ? 0.0 : point == 2 ? 1.0 : 0.5;
    }
    mp.cur = &cur; mp.prev = &prev; mp.match = &match;
    cur.native.assign(cur.verts.size(), NativeCorner{});
    // What the renderer will do with this frame's packets: PGXP geometry
    // correction moves corners off the whole pixel; the texture filter mode
    // applies per primitive by its own rule.
    const bool geometry = gte_geometry_correction_enabled() != 0;
    const int filter_mode = gr_texture_filter();
    SmashingSmooth60Native &nat = fc.native;
    nat.geometry = geometry ? 1u : 0u;
    nat.texture_correction = gpu_texture_correction_enabled() ? 1u : 0u;
    nat.filter = (uint32_t)filter_mode;
    mp.poses.resize(cur.nodes.size());
    mp.pose_ok.assign(cur.nodes.size(), 0);
    mp.turned.assign(cur.nodes.size(), 0);
    std::vector<WalkBlend> walks(cur.walks.size());
    std::vector<uint8_t> walk_ok(cur.walks.size(), 0);
    std::vector<NodePairs> pairs(cur.walks.size());
    for (size_t i = 0; i < cur.nodes.size(); ++i)
        if (match[i] >= 0) pairs[cur.nodes[i].walk].emplace_back(&prev.nodes[(size_t)match[i]], &cur.nodes[i]);
    for (size_t i = 0; i < cur.walks.size(); ++i) {
        if (walk_match[i] < 0 || placed[i]) continue;
        walk_ok[i] = blend_walk(prev.walks[(size_t)walk_match[i]], cur.walks[i], pairs[i],
                                mp.alpha, walks[i]);
        st.turned += walk_ok[i] && walks[i].turned;
    }
    for (uint32_t i = 0; i < cur.nodes.size(); ++i) {
        const uint32_t w = cur.nodes[i].walk;
        if (match[i] < 0 || !walk_ok[w]) continue;
        mp.poses[i] = blend_node(walks[w], prev.nodes[(size_t)match[i]], cur.nodes[i], mp.alpha);
        mp.pose_ok[i] = 1;
        mp.turned[i] = walks[w].turned;
    }

    GpuDrawingEnvironment env;
    gpu_get_drawing_environment(&env);
    job.region_x = env.area.offset_x;
    job.region_y = env.area.offset_y;
    job.prev_x = job.prev_y = -1;
    job.tris.clear();
    job.mats.clear();

    Replay r;
    r.tris = &job.tris;
    r.mats = &job.mats;
    // gpu.c packs E1 bits 0..9, then set-mask at bit 11 and check-mask at 12.
    r.e1 = env.mode & 0x3FFu;
    r.mask = ((env.mode >> 11) & 1u) | (((env.mode >> 12) & 1u) << 1);
    r.tw = env.texture_window & 0xFFFFFu;
    r.clip[0] = (int16_t)std::clamp<int32_t>((int32_t)env.area.left - env.area.offset_x, 0, 1023);
    r.clip[1] = (int16_t)std::clamp<int32_t>((int32_t)env.area.top - env.area.offset_y, 0, 511);
    r.clip[2] = (int16_t)std::clamp<int32_t>((int32_t)env.area.right - env.area.offset_x, 0, 1023);
    r.clip[3] = (int16_t)std::clamp<int32_t>((int32_t)env.area.bottom - env.area.offset_y, 0, 511);
    for (int i = 0; i < 4; ++i) fc.edge.clip[i] = r.clip[i];
    fc.edge.area_ofs[0] = (int16_t)env.area.offset_x;
    fc.edge.area_ofs[1] = (int16_t)env.area.offset_y;

    // Which stored form the game uses (512-SX / 240-SY per the research),
    // proven per frame on every tagged vertex below.
    const uint32_t ot = rd32(kOtBasePtr);
    const uint32_t ot_end = ot + kOtEntries * 4;
    // Which triangles frame n-1 drew, and where each slot's drawing starts.
    std::unordered_set<uint64_t> prev_drawn;
    for (const auto &t : prev.tags) prev_drawn.insert(face_key(t.second.node, t.second.prim));
    std::vector<size_t> slot_start(kOtEntries, SIZE_MAX);
    cur.faces.clear();
    bool stored_mirror = false;
    uint32_t words[16];
    uint32_t addr = ot;
    for (uint32_t walked = 0; walked < kMaxPacketsWalked; ++walked) {
        const uint32_t tag = rd32(addr);
        const uint32_t len = tag >> 24;
        const bool ot_entry = addr >= ot && addr < ot_end;
        if (ot_entry) slot_start[(addr - ot) / 4] = job.tris.size();
        if (len && !ot_entry) {
            const auto tagged = cur.tags.find(addr);
            uint32_t k = 0;
            while (k < len) {
                const uint32_t w0 = rd32(addr + 4 + k * 4);
                const uint32_t op = w0 >> 24;
                int cnt = gpu_gp0_command_word_count((uint8_t)op);
                if (op == 0x00 || op == 0x01 || op == 0x1F) { k += 1; continue; }
                if (cnt <= 0 || (uint32_t)cnt > 16 || k + (uint32_t)cnt > len) {
                    if (!fc.unsupported_op) fc.unsupported_op = op | 0x100u;
                    ++fc.unsupported; break;
                }
                for (int i = 0; i < cnt; ++i) words[i] = rd32(addr + 4 + (k + (uint32_t)i) * 4);
                const uint32_t cmd_addr = addr + 4 + k * 4;   // the command's first word
                k += (uint32_t)cnt;
                if (op >= 0x20 && op < 0x40) {
                    PolyWords p;
                    if (!decode_poly(words, (uint32_t)cnt, p)) { ++fc.unsupported; continue; }
                    const bool tex = op & 4, raw = op & 1, semi = op & 2, gouraud = op & 0x10;
                    if (tex) r.e1 = (r.e1 & ~0x9FFu) | (p.tpage & 0x9FFu);
                    const uint32_t page = tex ? p.tpage : r.e1;
                    const bool dither = ((r.e1 >> 9) & 1) && (gouraud || (tex && !raw));
                    double fx[4], fy[4];
                    for (int i = 0; i < p.n; ++i) { fx[i] = p.x[i]; fy[i] = p.y[i]; }
                    bool precise = false;   // the renderer draws a corner sub-pixel
                    bool have_prev = false; // the game's previous corners are known
                    bool away = false;      // the in-between sees this face from behind
                    int32_t prev_x[3], prev_y[3];
                    if (tagged != cur.tags.end() && p.n == 3) {
                        // Regenerate this 3D packet's corners from the blended pose.
                        const Tag &tg = tagged->second;
                        const Node &n = cur.nodes[tg.node];
                        uint32_t owner[3];
                        bool direct = g_form != FORM_MIRROR, mirror = g_form != FORM_DIRECT;
                        for (int i = 0; i < 3; ++i) {
                            owner[i] = (uint32_t)cur.verts[n.first_vert + tg.v[i]].owner;
                            const Vert &ov = cur.verts[owner[i]];
                            int32_t sx, sy;
                            gte_project(cur.nodes[ov.node], ov, sx, sy);
                            if (std::abs(p.x[i] - sx) > 1 || std::abs(p.y[i] - sy) > 1) direct = false;
                            if (std::abs(p.x[i] - (512 - sx)) > 1 || std::abs(p.y[i] - (240 - sy)) > 1) mirror = false;
                            // The grid in-between assumes our RTPS is the
                            // game's to the bit; count every corner where not.
                            if (!(p.x[i] == sx && p.y[i] == sy) && !(p.x[i] == 512 - sx && p.y[i] == 240 - sy))
                                ++fc.native.grid_off;
                        }
                        if (!direct && !mirror) {
                            ++fc.verify_fail;
                            diagnose(cur, tg, op, p.x, p.y, 3, fc);
                        }
                        else {
                            if (!mirror) ++fc.verify_direct;
                            else if (!direct) ++fc.verify_mirror;
                            // The stored form is a property of the game's code:
                            // learn it from the first unambiguous packet.
                            if (direct != mirror && g_form == FORM_UNKNOWN)
                                g_form = direct ? FORM_DIRECT : FORM_MIRROR;
                            mirror = mirror && g_form != FORM_DIRECT;
                            stored_mirror = mirror;
                            // Where the renderer will draw each corner of frame
                            // n (the same per-word lookup gpu.c does at draw
                            // time), as an offset from our exact projection.
                            for (int i = 0; i < 3; ++i) {
                                int32_t x16 = p.x[i] * 65536, y16 = p.y[i] * 65536;
                                uint16_t sz = 0;
                                int src = PGXP_SRC_NATIVE;
                                if (geometry)
                                    src = pgxp_get_precise_vertex((cmd_addr + p.xy_word[i] * 4) & 0x1FFFFFFFu,
                                                                  words[p.xy_word[i]], p.x[i], p.y[i],
                                                                  &x16, &y16, &sz);
                                ++nat.corners;
                                if (src == PGXP_SRC_FALLBACK) ++nat.fallback;
                                else if (src == PGXP_SRC_DATAFLOW) ++nat.dataflow;
                                const bool sub = src != PGXP_SRC_NATIVE &&
                                                 ((x16 & 0xFFFF) || (y16 & 0xFFFF));
                                if (src != PGXP_SRC_NATIVE) precise = true;
                                if (sub) ++nat.subpixel;
                                NativeCorner &ncr = cur.native[owner[i]];
                                double ex, ey;
                                if (ncr.kind == NAT_UNKNOWN &&
                                    exact_vertex_xy(cur, owner[i], mirror, ex, ey)) {
                                    ncr.kind = src != PGXP_SRC_NATIVE ? NAT_PRECISE : NAT_INTEGER;
                                    ncr.dx = (float)(x16 / 65536.0 - ex);
                                    ncr.dy = (float)(y16 / 65536.0 - ey);
                                    ncr.x = p.x[i]; ncr.y = p.y[i];
                                }
                            }
                            if (cnt <= (int)std::size(Face{}.words)) {
                                Face f{};
                                f.node = tg.node; f.prim = tg.prim; f.slot = tg.slot;
                                std::copy(tg.v, tg.v + 3, f.v);
                                f.count = (uint8_t)cnt;
                                f.precise = precise;
                                std::copy(words, words + cnt, f.words);
                                f.e1 = r.e1; f.tw = r.tw; f.mask = r.mask;
                                cur.faces.push_back(f);
                            }
                            double mx[3], my[3];
                            bool ok = true;
                            for (int i = 0; i < 3 && ok; ++i) ok = midpoint_xy(mp, owner[i], mirror, mx[i], my[i], mc);
                            if (ok) {
                                have_prev = true;
                                for (int i = 0; i < 3; ++i) {
                                    fx[i] = mx[i]; fy[i] = my[i];
                                    const NativeCorner *pc = prev_corner(mp, owner[i]);
                                    if (pc) { prev_x[i] = pc->x; prev_y[i] = pc->y; }
                                    else have_prev = false;
                                }
                                ++fc.interpolated;
                                // New in frame n because it turned into view:
                                // the game's own test decides whether the
                                // in-between's pose has it in view yet.
                                const int32_t pi = match[tg.node];
                                away = pi >= 0 && !prev.faces.empty() && !mp.turned[tg.node] &&
                                       facing(mx, my) >= 0 &&
                                       !two_sided(n, tg.prim) &&
                                       !prev_drawn.count(face_key((uint32_t)pi, tg.prim)) &&
                                       faced_away(prev, prev.nodes[(size_t)pi], tg.v);
                            } else {
                                ++fc.held;
                            }
                        }
                    } else if (tagged != cur.tags.end()) {
                        ++fc.verify_fail;   // a tagged quad: its fourth corner has no source index
                        diagnose(cur, tagged->second, op, p.x, p.y, p.n, fc);
                    }
                    if (away) { ++st.faces_out; continue; }
                    const int tris = p.n == 4 ? 2 : 1;
                    for (int t = 0; t < tris; ++t) {
                        const int a = t, b = t + 1, c = t + 2;   // PS1 quads: (0,1,2), (1,2,3)
                        const int32_t xs[3] = {p.x[a], p.x[b], p.x[c]}, ys[3] = {p.y[a], p.y[b], p.y[c]};
                        const int us[3] = {p.u[a], p.u[b], p.u[c]}, vs[3] = {p.v[a], p.v[b], p.v[c]};
                        TriUv uv;
                        if (tex) {
                            uv = native_tri_uv(xs, ys, us, vs);
                            // Only a tagged triangle has previous corners (a, b, c = 0, 1, 2).
                            if (have_prev)
                                uv = blend_tri_uv(native_tri_uv(prev_x, prev_y, us, vs), uv, mp.alpha);
                        }
                        PsxPresentationMaterial pm = material(r, tex, raw, semi, page, p.clut, dither, uv.lim);
                        if (tex) pm.filter = native_filter(filter_mode, precise);
                        const uint32_t mat = push_material(r, pm);
                        const double tx[3] = {fx[a], fx[b], fx[c]}, ty[3] = {fy[a], fy[b], fy[c]};
                        note_edge(r, fc, op, std::min({tx[0], tx[1], tx[2]}), std::min({ty[0], ty[1], ty[2]}),
                                  std::max({tx[0], tx[1], tx[2]}), std::max({ty[0], ty[1], ty[2]}),
                                  p.col[a], semi ? (int)((page >> 5) & 3) : -1);
                        const uint32_t col[3] = {p.col[a], p.col[b], p.col[c]};
                        push_tri(r, mat, tx, ty, us, vs, col, uv.du, uv.dv);
                    }
                } else if (op >= 0x60 && op < 0x80) {
                    const bool tex = op & 4, raw = op & 1, semi = op & 2;
                    const uint32_t size = (op >> 3) & 3;
                    uint32_t k2 = 1;
                    const int32_t x = sext11(words[k2] & 0xFFFFu), y = sext11(words[k2] >> 16);
                    ++k2;
                    int u = 0, v = 0;
                    uint32_t clut = 0;
                    if (tex) { u = (int)(words[k2] & 0xFF); v = (int)((words[k2] >> 8) & 0xFF); clut = words[k2] >> 16; ++k2; }
                    int32_t w = 1, h = 1;
                    if (size == 0) { w = (int32_t)(words[k2] & 0x3FFu); h = (int32_t)((words[k2] >> 16) & 0x1FFu); }
                    else if (size == 2) { w = h = 8; }
                    else if (size == 3) { w = h = 16; }
                    if (tex && !r.e1_seen) ++fc.inherited_e1;
                    if (tex && (r.e1 & 0x3000u)) { ++fc.unsupported; continue; }   // flipped rects
                    int lim[4] = {u, v, std::min(u + w - 1, 255), std::min(v + h - 1, 255)};
#ifdef SMOOTH60_SHARED_UV
                    if (tex) psx_uv_rect_limits(u, v, u + w, v + h, lim);
#endif
                    PsxPresentationMaterial pm = material(r, tex, raw, semi, r.e1, clut, false, lim);
                    if (tex) pm.filter = native_filter(filter_mode, false);
                    const uint32_t mat = push_material(r, pm);
                    const double x0 = x, y0 = y, x1 = x + w, y1 = y + h;
                    note_edge(r, fc, op, x0, y0, x1, y1, words[0] & 0xFFFFFFu,
                              semi ? (int)((r.e1 >> 5) & 3) : -1);
                    if (x0 <= r.clip[0] && y0 <= r.clip[1] && x1 > r.clip[0] && y1 > r.clip[1]) {
                        // The last rectangle over the frame's top-left pixel.
                        SmashingSmooth60Edge &e = fc.edge;
                        e.corner_op = op; e.corner_xy[0] = (int16_t)x; e.corner_xy[1] = (int16_t)y;
                        e.corner_wh[0] = (int16_t)w; e.corner_wh[1] = (int16_t)h;
                        e.corner_uv[0] = (int16_t)u; e.corner_uv[1] = (int16_t)v;
                        e.corner_page = r.e1 & 0x1FFu; e.corner_clut = clut;
                        e.corner_lim[0] = (int16_t)lim[0]; e.corner_lim[1] = (int16_t)lim[1];
                        e.corner_lim[2] = (int16_t)lim[2]; e.corner_lim[3] = (int16_t)lim[3];
                    }
                    const int u1 = u + w, v1 = v + h;
                    const uint32_t c = words[0] & 0xFFFFFFu, col[3] = {c, c, c};
                    { const double tx[3] = {x0, x1, x0}, ty[3] = {y0, y0, y1};
                      const int us[3] = {u, u1, u}, vs[3] = {v, v, v1};
                      push_tri(r, mat, tx, ty, us, vs, col); }
                    { const double tx[3] = {x1, x0, x1}, ty[3] = {y0, y1, y1};
                      const int us[3] = {u1, u, u1}, vs[3] = {v, v1, v1};
                      push_tri(r, mat, tx, ty, us, vs, col); }
                } else if (op == 0x02) {
                    // Fill: absolute VRAM coordinates, no clip, mask or blend.
                    // Only a fill that covers the whole drawing area (a clear)
                    // maps to this image without knowing the buffer's origin.
                    const int32_t w = (int32_t)(words[2] & 0x3FFu), h = (int32_t)((words[2] >> 16) & 0x1FFu);
                    fc.edge.fill[0] = (int16_t)(words[1] & 0x3FFu);
                    fc.edge.fill[1] = (int16_t)((words[1] >> 16) & 0x1FFu);
                    fc.edge.fill[2] = (int16_t)w; fc.edge.fill[3] = (int16_t)h;
                    fc.edge.fill_col = words[0] & 0xFFFFFFu;
                    if (w < r.clip[2] - r.clip[0] + 1 || h < r.clip[3] - r.clip[1] + 1) { ++fc.unsupported; continue; }
                    Replay fill = r;
                    fill.mask = 0;
                    const int lim[4] = {0, 0, 0, 0};
                    const uint32_t mat = push_material(r, material(fill, false, false, false, 0, 0, false, lim));
                    const uint32_t c = words[0] & 0xF8F8F8u, col[3] = {c, c, c};
                    const double x0 = r.clip[0], y0 = r.clip[1], x1 = r.clip[2] + 1.0, y1 = r.clip[3] + 1.0;
                    const int zuv[3] = {0, 0, 0};
                    { const double tx[3] = {x0, x1, x0}, ty[3] = {y0, y0, y1}; push_tri(r, mat, tx, ty, zuv, zuv, col); }
                    { const double tx[3] = {x1, x0, x1}, ty[3] = {y0, y1, y1}; push_tri(r, mat, tx, ty, zuv, zuv, col); }
                } else if (op == 0xE1) {
                    r.e1 = w0 & 0x3FFFu; r.e1_seen = true;
                } else if (op == 0xE2) {
                    r.tw = w0 & 0xFFFFFu;
                } else if (op == 0xE6) {
                    r.mask = w0 & 3u;
                } else if (op == 0xE5) {
                    // Frame n's drawing offset (its buffer origin). The
                    // in-between image is drawn relative to it.
                    const int32_t ox = sext11(w0 & 0x7FFu), oy = sext11((w0 >> 11) & 0x7FFu);
                    // Every primitive is replayed relative to one origin, so
                    // a second, different offset in one frame would shift
                    // whatever is drawn under it. Counted, not assumed away.
                    if (r.e5_seen && (ox != r.ofs_x || oy != r.ofs_y)) ++fc.edge.e5_changes;
                    if (!r.e5_seen) { fc.edge.e5[0] = (int16_t)ox; fc.edge.e5[1] = (int16_t)oy; }
                    r.ofs_x = ox;
                    r.ofs_y = oy;
                    r.e5_seen = true;
                } else if (op == 0x80) {
                    if (!copy_rect(r, words, fc)) {
                        if (!fc.unsupported_op) fc.unsupported_op = op | 0x100u;
                        ++fc.unsupported;
                    }
                } else if (op == 0xE3 || op == 0xE4) {
                    // Drawing area: the frame's own buffer setup.
                } else if (op >= 0x40 && op < 0x60 && !(op & 8)) {
                    replay_line(r, words);
                } else if (op >= 0x40 && op < 0x60) {
                    ++fc.lines;   // polylines
                } else {
                    if (!fc.unsupported_op) fc.unsupported_op = op | 0x100u;
                    ++fc.unsupported;
                }
            }
        }
        const uint32_t next = tag & 0x00FFFFFFu;
        if (next == 0x00FFFFFFu) break;
        if (next >= 0x00200000u) { ++fc.unsupported; break; }
        addr = next | 0x80000000u;
        if (walked + 1 == kMaxPacketsWalked) ++fc.unsupported;
    }
    if (fc.verify_direct && fc.verify_mirror) ++fc.verify_fail;  // one game, one form

    // Faces only frame n-1 drew, each put first in its slot.
    std::vector<Extra> extra = hidden_faces(mp, stored_mirror, mc);
    extra.erase(std::remove_if(extra.begin(), extra.end(),
                               [&](const Extra &e) { return slot_start[e.slot] == SIZE_MAX; }),
                extra.end());
    if (!extra.empty()) {
        std::stable_sort(extra.begin(), extra.end(), [&](const Extra &a, const Extra &b) {
            return slot_start[a.slot] < slot_start[b.slot];
        });
        std::vector<PsxPresentationTriangle> merged;
        merged.reserve(job.tris.size() + extra.size());
        size_t done = 0;
        Replay x = r;
        x.tris = &merged;
        for (const Extra &e : extra) {
            const Face &f = *e.face;
            PolyWords p;
            if (!decode_poly(f.words, f.count, p)) continue;
            const size_t at = slot_start[e.slot];
            merged.insert(merged.end(), job.tris.begin() + (ptrdiff_t)done, job.tris.begin() + (ptrdiff_t)at);
            done = at;
            const uint32_t op = f.words[0] >> 24;
            const bool tex = op & 4, raw = op & 1, semi = op & 2, gouraud = op & 0x10;
            const uint32_t page = tex ? p.tpage : f.e1;
            x.tw = f.tw; x.mask = f.mask;
            TriUv uv;
            if (tex) uv = native_tri_uv(p.x, p.y, p.u, p.v);
            const bool dither = ((f.e1 >> 9) & 1) && (gouraud || (tex && !raw));
            PsxPresentationMaterial pm = material(x, tex, raw, semi, page, p.clut, dither, uv.lim);
            if (tex) pm.filter = native_filter(filter_mode, f.precise);
            push_tri(x, push_material(x, pm), e.x, e.y, p.u, p.v, p.col, uv.du, uv.dv);
            ++st.faces_in;
        }
        merged.insert(merged.end(), job.tris.begin() + (ptrdiff_t)done, job.tris.end());
        for (size_t i = 0; i < merged.size(); ++i) merged[i].identity = i;
        job.tris.swap(merged);
    }
    // The other buffer: the drawing origin at the previous flip, when it
    // differs from this one. (The OT's E5 says 0,0 in every frame, so it
    // cannot tell the buffers apart.)
    if (g_env_prev_valid && (g_env_prev[0] != job.region_x || g_env_prev[1] != job.region_y)) {
        job.prev_x = g_env_prev[0];
        job.prev_y = g_env_prev[1];
    }
    nat.anchored = mc.anchored;
    nat.gte_grid = mc.gte_grid;
    return fc.unsupported == 0 && fc.lines == 0 && fc.verify_fail == 0 && fc.interpolated > 0;
}

// GP0 packet classes, by the command byte of the first data word.
void classify(uint32_t cmd, bool tagged, SmashingSmooth60Stats &st) {
    const uint32_t c = cmd >> 24;
    if (c >= 0x20 && c < 0x40) {
        if (tagged) ++st.ot_poly_tagged; else ++st.ot_poly_untagged;
    } else if (c >= 0x60 && c < 0x80) {
        ++st.ot_sprites;
    } else if (c >= 0x40 && c < 0x60) {
        ++st.ot_lines;
    } else if (c >= 0xE1 && c <= 0xE6) {
        ++st.ot_env;
    } else {
        ++st.ot_other;
    }
}

void count_ot(const Scene &s, SmashingSmooth60Stats &st) {
    const uint32_t ot = rd32(kOtBasePtr);
    uint32_t addr = ot;
    const uint32_t ot_end = ot + kOtEntries * 4;
    for (uint32_t walked = 0; walked < kMaxPacketsWalked; ++walked) {
        const uint32_t tag = rd32(addr);
        const uint32_t words = tag >> 24;
        const bool ot_entry = addr >= ot && addr < ot_end;
        if (words && !ot_entry) {
            ++st.ot_packets;
            const bool tagged = s.tags.count(addr) != 0;
            if (tagged) ++st.tags_in_ot;
            classify(rd32(addr + 4), tagged, st);
        } else if (words && ot_entry) {
            ++st.ot_walk_errors;
        }
        const uint32_t next = tag & 0x00FFFFFFu;
        if (next == 0x00FFFFFFu) break;
        if (next >= 0x00200000u) { ++st.ot_walk_errors; break; }
        addr = next | 0x80000000u;
        if (walked + 1 == kMaxPacketsWalked) ++st.ot_walk_errors;
    }
}

Job *free_job() {
    for (Job &j : g_jobs) {
        int expected = JOB_FREE;
        if (j.state.compare_exchange_strong(expected, JOB_FILLING, std::memory_order_acq_rel))
            return &j;
    }
    return nullptr;
}

void on_flip(CPUState *, uint32_t) {
    const int64_t start = now_ns();
    // Every flip counts, built or not: the provider finds the pair for an
    // image by frame distance (kImageLag), so a skipped flip must leave a gap.
    const uint64_t flip_seq = ++g_job_seq;
    Scene &s = g_cap.building;
    read_camera(s);
    s.valid = true;
    SmashingSmooth60Stats st{};
    st.objects = g_cap.objects;
    st.nodes = (uint32_t)s.nodes.size();
    st.verts = (uint32_t)s.verts.size();
    for (size_t i = 0; i < s.verts.size(); ++i)
        if (s.verts[i].owner != (int32_t)i) ++st.welded;
    st.tags = (uint32_t)s.tags.size();
    st.prim_errors = g_cap.prim_errors;
    count_ot(s, st);

    FrameCounters fc;
    if (g_smooth.load(std::memory_order_relaxed) && g_cap.prev.valid && !s.tags.empty() &&
        st.ot_walk_errors == 0 && st.prim_errors == 0) {
        Job *job = free_job();
        if (!job) {
            ++st.ring_full;
        } else if (build_job(s, g_cap.prev, *job, fc, st)) {
            job->seq = flip_seq;
            job->texture_version = 0;
            job->state.store(JOB_QUEUED, std::memory_order_release);
            if (psx_presentation_gpu_snapshot_async(on_snapshot, job)) {
                ++st.jobs_built;
            } else {
                job->state.store(JOB_FREE, std::memory_order_release);
                g_snapshot_refused.fetch_add(1, std::memory_order_relaxed);
            }
        } else {
            job->state.store(JOB_FREE, std::memory_order_release);
            ++st.jobs_refused;
        }
    }
    st.interpolated = fc.interpolated;
    st.held = fc.held;
    st.verify_fail = fc.verify_fail;
    st.verify_mirror = fc.verify_mirror;
    st.verify_direct = fc.verify_direct;
    st.unsupported = fc.unsupported + fc.lines;
    st.inherited_e1 = fc.inherited_e1;
    st.unsupported_op = fc.unsupported_op;
    std::memcpy(st.copy, fc.copy, sizeof st.copy);
    std::memcpy(st.lens, g_lens, sizeof st.lens);
    st.diag = fc.diag;
    st.native = fc.native;
    st.edge = fc.edge;
    {
        // Textured triangles the renderer drew perspective-correct since the
        // last flip (the in-between maps textures affinely).
        static uint64_t last_armed = 0, last_attempts = 0;
        uint64_t attempts = 0, armed = 0;
        gpu_texture_correction_stats(&attempts, &armed, nullptr, nullptr, nullptr);
        st.native.persp_armed = (uint32_t)(armed - last_armed);
        st.native.persp_attempts = (uint32_t)(attempts - last_attempts);
        last_armed = armed; last_attempts = attempts;
    }

    // This frame becomes the older half of the next pair.
    std::swap(g_cap.prev, g_cap.building);
    g_cap.building.clear();

    const int64_t build_ns = now_ns() - start;
    const int64_t total_ns = build_ns + g_cap.hook_ns;
    g_cost_sum_ns += (uint64_t)total_ns;
    ++g_cost_frames;
    g_cost_max_ns = std::max<uint64_t>(g_cost_max_ns, (uint64_t)total_ns);
    {
        std::lock_guard<std::mutex> lock(g_stats_mutex);
        st.frames = g_stats.frames + 1;
        st.jobs_built += g_stats.jobs_built;
        st.jobs_refused += g_stats.jobs_refused;
        st.cuts += g_stats.cuts;
        st.ring_full += g_stats.ring_full;
        st.hook_us = (uint32_t)(g_cap.hook_ns / 1000);
        st.flip_us = (uint32_t)(build_ns / 1000);
        st.cost_avg_us = (uint32_t)(g_cost_sum_ns / g_cost_frames / 1000);
        st.cost_max_us = (uint32_t)(g_cost_max_ns / 1000);
        g_stats = st;
    }
    {
        GpuDrawingEnvironment env;
        gpu_get_drawing_environment(&env);
        g_env_prev[0] = env.area.offset_x;
        g_env_prev[1] = env.area.offset_y;
        g_env_prev_valid = true;
    }
    g_cap.objects = 0;
    g_cap.marks_drawn.clear();
    g_cap.prims_seen.clear();
    g_cap.prim_errors = 0;
    g_cap.current_node = -1;
    g_cap.hook_ns = 0;
}

// ---------------------------------------------------------------------------
// Activation

void on_activate() {
    g_enabled.store(1, std::memory_order_relaxed);
    g_smooth.store(1, std::memory_order_relaxed);
    psx_presentation_gpu_set_provider(provide, nullptr);
}

void on_session_reset() {
    psx_presentation_gpu_set_provider(nullptr, nullptr);
    for (Job &j : g_jobs) {
        if (j.state.load(std::memory_order_acquire) == JOB_READY) release_job(j);
        else if (j.state.load(std::memory_order_acquire) != JOB_QUEUED)
            j.state.store(JOB_FREE, std::memory_order_release);
    }
    g_pres = Presenter{};
    g_cap.prev.clear();
    g_cap.building.clear();
    g_cap.marks.clear();
    g_cap.marks_drawn.clear();
    g_cap.prims_seen.clear();
    g_env_prev_valid = false;
    g_active.store(0, std::memory_order_relaxed);
    g_enabled.store(0, std::memory_order_relaxed);
}

void on_savestate() {
    // A restored state has no previous scene to pair with.
    g_cap.prev.clear();
    g_cap.building.clear();
    g_cap.marks.clear();
    g_cap.marks_drawn.clear();
}

PSX_MOD_CONSTRUCTOR(smashing_smooth60_register) {
    reset_welds();
    psx_mod_register_activation_plugin(kPluginId, on_activate);
    psx_mod_register_session_reset_plugin(kPluginId, on_session_reset);
    psx_mod_register_savestate_plugin(kPluginId, on_savestate);
    psx_mod_register_function_entry_plugin(kPluginId, kFnObjectRoot, on_object_root);
    psx_mod_register_function_entry_plugin(kPluginId, kFnNodeVerts, on_node_verts);
    psx_mod_register_function_entry_plugin(kPluginId, kFnNodeVertsMorph, on_node_verts_morph);
    psx_mod_register_function_entry_plugin(kPluginId, kFnNodePrims, on_node_prims);
    psx_mod_register_function_entry_plugin(kPluginId, kFnFlip, on_flip);
    psx_mod_register_function_entry_plugin(kPluginId, kFnSpawn, on_spawn);
    psx_mod_register_function_entry_plugin(kPluginId, kFnTurnFace, on_turn);
    psx_mod_register_function_entry_plugin(kPluginId, kFnTurnTo, on_turn);
    for (const PlaceSite &p : kPlaceSites)
        psx_mod_register_instruction_plugin(kPluginId, p.address, p.word, on_place);
    for (uint32_t site : kOtLinkSites)
        psx_mod_register_instruction_plugin(kPluginId, site, kOtLinkWord, on_ot_link);
}

}  // namespace

int smashing_smooth60_stats(SmashingSmooth60Stats *out) {
    if (!out || !g_active.load(std::memory_order_relaxed)) return 0;
    std::lock_guard<std::mutex> lock(g_stats_mutex);
    *out = g_stats;
    out->smooth = (uint32_t)g_smooth.load(std::memory_order_relaxed);
    out->shown = g_shown.load(std::memory_order_relaxed);
    out->rendered = g_rendered.load(std::memory_order_relaxed);
    out->render_failed = g_render_failed.load(std::memory_order_relaxed);
    out->not_ready = g_not_ready.load(std::memory_order_relaxed);
    out->region_miss = g_region_miss.load(std::memory_order_relaxed);
    out->after_older = g_after_older.load(std::memory_order_relaxed);
    out->after_newer = g_after_newer.load(std::memory_order_relaxed);
    out->late_render = g_late_render.load(std::memory_order_relaxed);
    out->pair_missing = g_pair_missing.load(std::memory_order_relaxed);
    out->interlaced = g_interlaced.load(std::memory_order_relaxed);
    out->before = (uint32_t)g_before.load(std::memory_order_relaxed);
    out->snapshot_refused = g_snapshot_refused.load(std::memory_order_relaxed);
    out->last_display = (uint32_t)g_last_display.load(std::memory_order_relaxed);
    out->last_region = (uint32_t)g_last_region.load(std::memory_order_relaxed);
    out->stored_form = (uint32_t)g_form;
    return g_stats.frames != 0;
}

int smashing_smooth60_running(void) { return g_active.load(std::memory_order_relaxed); }
int smashing_smooth60_enabled(void) { return g_enabled.load(std::memory_order_relaxed); }
int smashing_smooth60_showing(void) { return g_smooth.load(std::memory_order_relaxed); }
void smashing_smooth60_set_showing(int on) {
    g_smooth.store(on ? 1 : 0, std::memory_order_relaxed);
}
int smashing_smooth60_point(void) { return g_point.load(std::memory_order_relaxed); }
void smashing_smooth60_set_point(int point) { g_point.store(point, std::memory_order_relaxed); }
int smashing_smooth60_timing(void) { return g_before.load(std::memory_order_relaxed) ? 0 : 1; }
void smashing_smooth60_set_timing(int timing) {
    g_before.store(timing == 0, std::memory_order_relaxed);
}
