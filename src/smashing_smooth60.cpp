// smashing_smooth60.cpp -- Smooth 60 (experimental): capture stage.
//
// Goal: a 60 FPS presentation mode that keeps the game's own 30 Hz logic. The
// runtime's geometry interpolation draws an in-between frame from two complete
// scenes; this file builds those scenes from the game's own structures.
// Research and addresses: docs/research/60fps.md.
//
// This stage only CAPTURES and COUNTS. It never writes guest state, never
// changes timing and never alters what is drawn. The performance overlay shows
// the counts, which prove (or disprove) that every 3D triangle in a frame can
// be tied to an explicit object, node and primitive before any in-between
// frame is drawn on top of it.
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
//   flip          0x80013a34  the frame's ordering table is complete: walk it
#include "smashing_smooth60.h"

#include "cpu_state.h"
#include "mod_plugins.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace {

constexpr const char *kPluginId = "slus-01128.enhancement.smooth60";

constexpr uint32_t kFnObjectRoot = 0x8001961Cu;
constexpr uint32_t kFnNodeVerts = 0x8001A134u;
constexpr uint32_t kFnNodeVertsMorph = 0x80019A48u;
constexpr uint32_t kFnNodePrims = 0x80017EA8u;
constexpr uint32_t kFnFlip = 0x80013A34u;
// `sw $t4, 0($t0)`: links packet t1 into ordering-table entry t0.
constexpr uint32_t kOtLinkWord = 0xAD0C0000u;
constexpr uint32_t kOtLinkSites[] = {0x800184ECu, 0x80018580u, 0x8001873Cu,
                                     0x80018798u, 0x8001880Cu, 0x800188A0u};
constexpr uint32_t kOtBasePtr = 0x80094BE8u;  // current frame's OT (2001 entries)
constexpr uint32_t kOtEntries = 0x7D1u;
constexpr uint32_t kPrimBytes = 20;
constexpr uint32_t kMaxVerts = 0x79;      // the node renderer skips nodes with more
constexpr uint32_t kMaxPacketsWalked = 16384;

enum { R_A0 = 4, R_A1 = 5, R_A2 = 6, R_A3 = 7, R_T1 = 9, R_S3 = 19 };

struct Vert {
    int16_t x, y, z;     // local space, morph applied
    uint8_t flags;       // byte 6 of the guest vertex (bit 1: welded)
    uint8_t weld;        // byte 7: weld slot
    int32_t owner;       // index of the vertex whose screen position this one uses
};

struct Node {
    uint32_t object;
    uint32_t index;          // order within the object's tree walk
    int32_t rot[9];          // GTE rotation, 4.12 fixed
    int32_t trans[3];        // GTE translation
    uint32_t first_vert, vert_count;
    uint32_t prims, prim_count;
};

struct Tag {
    uint32_t node;           // index into Scene::nodes
    uint16_t prim;
    uint8_t v[3];
};

struct Scene {
    std::vector<Node> nodes;
    std::vector<Vert> verts;
    std::unordered_map<uint32_t, Tag> tags;   // packet address -> source
    void clear() { nodes.clear(); verts.clear(); tags.clear(); }
};

struct Capture {
    Scene building;
    uint32_t object = 0;
    uint32_t node_counter = 0;
    int32_t weld[256];
    int32_t current_node = -1;   // node whose primitives are being drawn
    uint32_t objects = 0;
    uint32_t prim_errors = 0;
};

Capture g_cap;
std::mutex g_stats_mutex;
SmashingSmooth60Stats g_stats{};
std::atomic<int> g_active{0};

uint32_t rd32(uint32_t a) { return psx_mod_read_word(a); }

void reset_welds() {
    for (int32_t &w : g_cap.weld) w = -1;
}

void on_object_root(CPUState *cpu, uint32_t) {
    g_active.store(1, std::memory_order_relaxed);
    g_cap.object = cpu->gpr[R_A0];
    g_cap.node_counter = 0;
    g_cap.current_node = -1;
    ++g_cap.objects;
    reset_welds();
}

void capture_node(CPUState *cpu, bool morph) {
    Scene &s = g_cap.building;
    const uint32_t src = cpu->gpr[R_A0];
    const uint32_t count = cpu->gpr[R_A1];
    if (count == 0 || count >= kMaxVerts) { ++g_cap.prim_errors; return; }
    Node n{};
    n.object = g_cap.object;
    n.index = g_cap.node_counter++;
    // Rotation: ctrl 0..4 pack R11 R12 / R13 R21 / R22 R23 / R31 R32 / R33.
    const uint32_t c0 = gte_read_ctrl(cpu, 0), c1 = gte_read_ctrl(cpu, 1),
                   c2 = gte_read_ctrl(cpu, 2), c3 = gte_read_ctrl(cpu, 3),
                   c4 = gte_read_ctrl(cpu, 4);
    const uint32_t packed[5] = {c0, c1, c2, c3, c4};
    for (int i = 0; i < 9; ++i) {
        const uint32_t w = packed[i / 2];
        n.rot[i] = (int16_t)((i & 1) ? (w >> 16) : (w & 0xFFFFu));
    }
    for (int i = 0; i < 3; ++i) n.trans[i] = (int32_t)gte_read_ctrl(cpu, (uint8_t)(5 + i));
    n.first_vert = (uint32_t)s.verts.size();
    n.vert_count = count;
    const uint32_t node_index = (uint32_t)s.nodes.size();
    uint32_t delta = morph ? cpu->gpr[R_A2] : 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t w0 = rd32(src + i * 8), w1 = rd32(src + i * 8 + 4);
        Vert v{};
        v.x = (int16_t)(w0 & 0xFFFFu);
        v.y = (int16_t)(w0 >> 16);
        v.z = (int16_t)(w1 & 0xFFFFu);
        v.flags = (uint8_t)(w1 >> 16);
        v.weld = (uint8_t)(w1 >> 24);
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
    (void)node_index;
    s.nodes.push_back(n);
}

void on_node_verts(CPUState *cpu, uint32_t) { capture_node(cpu, false); }
void on_node_verts_morph(CPUState *cpu, uint32_t) { capture_node(cpu, true); }

void on_node_prims(CPUState *cpu, uint32_t) {
    Scene &s = g_cap.building;
    if (s.nodes.empty() || s.nodes.back().object != g_cap.object) {
        g_cap.current_node = -1; ++g_cap.prim_errors; return;
    }
    Node &n = s.nodes.back();
    n.prims = cpu->gpr[R_A3];   // 0x80017ea8 walks s3 = a3 in 20-byte steps
    n.prim_count = cpu->gpr[R_A2] & 0xFFFFu;
    g_cap.current_node = (int32_t)s.nodes.size() - 1;
}

void on_ot_link(CPUState *cpu, uint32_t) {
    Scene &s = g_cap.building;
    if (g_cap.current_node < 0) { ++g_cap.prim_errors; return; }
    const Node &n = s.nodes[(size_t)g_cap.current_node];
    const uint32_t prim_addr = cpu->gpr[R_S3];
    if (prim_addr < n.prims || (prim_addr - n.prims) % kPrimBytes ||
        (prim_addr - n.prims) / kPrimBytes >= n.prim_count) {
        ++g_cap.prim_errors; return;
    }
    Tag t{};
    t.node = (uint32_t)g_cap.current_node;
    t.prim = (uint16_t)((prim_addr - n.prims) / kPrimBytes);
    const uint32_t idx = rd32(prim_addr);
    for (int i = 0; i < 3; ++i) {
        const int8_t vi = (int8_t)(idx >> (8 * i));
        if (vi < 0 || (uint32_t)vi >= n.vert_count) { ++g_cap.prim_errors; return; }
        t.v[i] = (uint8_t)vi;
    }
    const uint32_t packet = (cpu->gpr[R_T1] & 0x00FFFFFFu) | 0x80000000u;
    s.tags[packet] = t;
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

void on_flip(CPUState *, uint32_t) {
    Scene &s = g_cap.building;
    SmashingSmooth60Stats st{};
    st.objects = g_cap.objects;
    st.nodes = (uint32_t)s.nodes.size();
    st.verts = (uint32_t)s.verts.size();
    for (size_t i = 0; i < s.verts.size(); ++i)
        if (s.verts[i].owner != (int32_t)i) ++st.welded;
    st.tags = (uint32_t)s.tags.size();
    st.prim_errors = g_cap.prim_errors;

    // Walk the frame's ordering table from ot[0], as DrawOTag will.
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

    {
        std::lock_guard<std::mutex> lock(g_stats_mutex);
        st.frames = g_stats.frames + 1;
        g_stats = st;
    }
    s.clear();
    g_cap.objects = 0;
    g_cap.prim_errors = 0;
    g_cap.current_node = -1;
}

PSX_MOD_CONSTRUCTOR(smashing_smooth60_register) {
    psx_mod_register_function_entry_plugin(kPluginId, kFnObjectRoot, on_object_root);
    psx_mod_register_function_entry_plugin(kPluginId, kFnNodeVerts, on_node_verts);
    psx_mod_register_function_entry_plugin(kPluginId, kFnNodeVertsMorph, on_node_verts_morph);
    psx_mod_register_function_entry_plugin(kPluginId, kFnNodePrims, on_node_prims);
    psx_mod_register_function_entry_plugin(kPluginId, kFnFlip, on_flip);
    for (uint32_t site : kOtLinkSites)
        psx_mod_register_instruction_plugin(kPluginId, site, kOtLinkWord, on_ot_link);
}

}  // namespace

int smashing_smooth60_stats(SmashingSmooth60Stats *out) {
    if (!out || !g_active.load(std::memory_order_relaxed)) return 0;
    std::lock_guard<std::mutex> lock(g_stats_mutex);
    *out = g_stats;
    return g_stats.frames != 0;
}
