// smashing_playas.cpp -- Play as (mod "Play as", Extras): Nigel in Eliza's place.
//
// The disc holds a finished model of Nigel that no level uses, with one move, a
// walk. This draws him wherever the game draws Eliza. Only the picture changes:
// the game still moves, checks and animates Eliza, and never knows.
//
// WHAT IS THE DISC'S: Nigel's shape, his pictures and colors. All of it is read
// from the player's own disc while playing; none of it is in this program.
//
// WHAT IS OURS: his moves. The game has no bones. A character's body is one mesh
// with a stored shape for every pose, so Nigel can't simply use Eliza's moves.
// But parts of her body move nearly stiffly (a shin, a hand), so for each pose we
//
//   1. take her body as the game is about to draw it, and find how each of 14
//      parts of it has turned since her T-pose (the best fit over its corners),
//   2. turn the same parts of Nigel by as much, from joints and weights we chose
//      by eye for his body, keeping his own proportions,
//   3. hold hanging arms further out, since he is much wider than she is,
//   4. raise or lower him so his lower foot is as high off the ground as hers.
//
// It is worked out from her live pose, so every move she has works on him too.
//
// HOW IT IS DRAWN: by the game itself. Three of the parts of her model (Glasses,
// Head, Body) get Nigel's meshes, two (Braids, Lens) are left out, and his
// corners are rewritten just before each draw. So he is lit, sorted, clipped and
// shown at 60 FPS like everybody else. Her shadow, broom and splash stay, and so
// do the helper points the game reads, such as where her hands are.
//
// His voice is in smashing_playas_voice.cpp.
//
//   0x8001961C  draw a model (a0), once its pose is set
//   0x800129FC  set colors (a0 = place, a1 = how many, a2 = from)
//
// In a model: how many parts +0x04, pictures +0x08 and color sets +0x0C, first
// part +0x10, move +0x14, frame +0x16, moves +0x18, color sets +0x34 (48 bytes
// each), the parts from +0x3C, then the pictures. In the moves: bytes per frame
// +0x06, a list by picture of blinks and the like +0x08 (0xFF is none), each
// move's frames from +0x14, 8 bytes apart; a frame starts with its pose number.
//
// In a part: name +0x00, corners +0x08, triangles +0x0A, poses +0x0E, where they
// are +0x10, stored shapes +0x14, pictures +0x18, matrix now +0x1C, shapes +0x3C,
// mesh +0x44 (0 draws nothing), how many children +0x48, children from +0x4C.
//
// In a mesh: 8 bytes a corner (x, y, z, flags, seam), then 20 bytes a triangle
// (corners, flags, normal +0x04, color +0x0A, picture +0x0C, and places in it).
// A shape: 4 bytes, then 11, 10 and 11 bits of x, y and z to add to each corner.
// A picture: 24 bytes, then its pixels. Width +0x10, height +0x12, color set
// +0x14, bits +0x15, and +0x17 bit 1 says that it is in video memory.
#include "smashing_playas.h"
#include "smashing_playas_voice.h"

#include "cpu_state.h"
#include "mod_plugins.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

constexpr const char *kPluginId = SMASHING_PLAYAS_PACKAGE;
constexpr uint32_t kFnDrawModel = 0x8001961Cu;
constexpr uint32_t kFnSetColors = 0x800129FCu;

// The two model files, in GAME.BAF. Any file of Eliza has the same T-pose.
constexpr const char *kArchive = "GAME.BAF";
struct Place { uint32_t offset, size; };
constexpr Place kNigelFile = {0x507800u, 0xF258u};
constexpr Place kElizaFile = {0x280000u, 0x2C280u};
constexpr uint32_t kFileHeader = 0x30;

constexpr uint32_t kElizaBodyVerts = 92, kElizaBodyTris = 150;
constexpr int kVerts = 108;  // Nigel's body
constexpr int kColorSets = 14;
constexpr uint32_t kPictures = 18;
// Nigel's pictures are numbered from here on, clear of the ones that Eliza's
// moves swap for others when she blinks.
constexpr uint32_t kFirstPicture = 32;
constexpr uint32_t kColorSetStride = 48, kColorSetBytes = 32;

// ---------------------------------------------------------------------------
// Small linear algebra: row-major rotation, then translation.

struct Vec { double x = 0, y = 0, z = 0; };
Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec operator*(double s, Vec a) { return {s * a.x, s * a.y, s * a.z}; }
Vec cross(Vec a, Vec b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

struct Rot { double m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; };
Vec operator*(const Rot &r, Vec v) {
    return {r.m[0] * v.x + r.m[1] * v.y + r.m[2] * v.z, r.m[3] * v.x + r.m[4] * v.y + r.m[5] * v.z,
            r.m[6] * v.x + r.m[7] * v.y + r.m[8] * v.z};
}
Rot operator*(const Rot &a, const Rot &b) {
    Rot o;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            o.m[3 * i + j] = a.m[3 * i] * b.m[j] + a.m[3 * i + 1] * b.m[3 + j] + a.m[3 * i + 2] * b.m[6 + j];
    return o;
}
Rot transpose(const Rot &r) {
    return {{r.m[0], r.m[3], r.m[6], r.m[1], r.m[4], r.m[7], r.m[2], r.m[5], r.m[8]}};
}

struct Pose { Rot r; Vec t; };
Vec operator*(const Pose &p, Vec v) { return p.r * v + p.t; }
Pose operator*(const Pose &a, const Pose &b) { return {a.r * b.r, a * b.t}; }

// The turn and move that best carry `from` onto `to` (Horn's method: the
// quaternion is the top eigenvector of a 4x4, found with Jacobi rotations).
Pose best_fit(const Vec *from, const Vec *to, const uint8_t *pick, int count) {
    Vec ca, cb;
    for (int i = 0; i < count; ++i) ca = ca + from[pick[i]], cb = cb + to[pick[i]];
    ca = (1.0 / count) * ca, cb = (1.0 / count) * cb;
    double s[3][3] = {};
    for (int i = 0; i < count; ++i) {
        const Vec a = from[pick[i]] - ca, b = to[pick[i]] - cb;
        const double p[3] = {a.x, a.y, a.z}, q[3] = {b.x, b.y, b.z};
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) s[r][c] += p[r] * q[c];
    }
    double n[4][4] = {
        {s[0][0] + s[1][1] + s[2][2], s[1][2] - s[2][1], s[2][0] - s[0][2], s[0][1] - s[1][0]},
        {0, s[0][0] - s[1][1] - s[2][2], s[0][1] + s[1][0], s[2][0] + s[0][2]},
        {0, 0, s[1][1] - s[0][0] - s[2][2], s[1][2] + s[2][1]},
        {0, 0, 0, s[2][2] - s[0][0] - s[1][1]}};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < r; ++c) n[r][c] = n[c][r];
    double v[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    for (int sweep = 0; sweep < 24; ++sweep) {
        double off = 0, on = 0;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) (r == c ? on : off) += n[r][c] * n[r][c];
        if (off <= 1e-22 * on) break;
        for (int p = 0; p < 3; ++p)
            for (int q = p + 1; q < 4; ++q) {
                if (n[p][q] == 0) continue;
                const double theta = (n[q][q] - n[p][p]) / (2 * n[p][q]);
                const double t = (theta < 0 ? -1.0 : 1.0) / (std::fabs(theta) + std::sqrt(theta * theta + 1));
                const double c = 1 / std::sqrt(t * t + 1), d = t * c;
                for (int k = 0; k < 4; ++k) {
                    const double a = n[k][p], b = n[k][q];
                    n[k][p] = c * a - d * b, n[k][q] = d * a + c * b;
                }
                for (int k = 0; k < 4; ++k) {
                    const double a = n[p][k], b = n[q][k];
                    n[p][k] = c * a - d * b, n[q][k] = d * a + c * b;
                }
                for (int k = 0; k < 4; ++k) {
                    const double a = v[k][p], b = v[k][q];
                    v[k][p] = c * a - d * b, v[k][q] = d * a + c * b;
                }
            }
    }
    int top = 0;
    for (int i = 1; i < 4; ++i)
        if (n[i][i] > n[top][top]) top = i;
    const double w = v[0][top], x = v[1][top], y = v[2][top], z = v[3][top];
    Pose out;
    out.r = {{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y),
              2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
              2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}};
    out.t = cb - out.r * ca;
    return out;
}

// ---------------------------------------------------------------------------
// The two bodies. Both files stand in a T-pose at pose 0, face +z, y up.

enum Bone {
    PELVIS, CHEST, HEAD,
    ARM_L, FORE_L, HAND_L, THIGH_L, SHIN_L, FOOT_L,
    ARM_R, FORE_R, HAND_R, THIGH_R, SHIN_R, FOOT_R,
    BONES
};
constexpr int kSide = ARM_R - ARM_L;

// Which corners of Eliza's body belong to each part. Her head is a model part of
// its own, so it isn't here.
struct Group { uint8_t count, at[12]; };
constexpr Group kElizaGroups[BONES] = {
    {6, {14, 21, 22, 66, 67, 34}},
    {12, {12, 13, 20, 65, 18, 63, 17, 62, 19, 64, 23, 68}},
    {0, {}},
    {6, {24, 27, 28, 29, 30, 33}},
    {5, {32, 33, 44, 45, 46}},
    {6, {44, 46, 47, 48, 49, 50}},
    {6, {37, 38, 39, 7, 8, 9}},
    {5, {7, 8, 9, 0, 1}},
    {5, {2, 3, 4, 5, 6}},
    {6, {69, 72, 73, 74, 75, 78}},
    {5, {77, 78, 85, 86, 87}},
    {6, {85, 87, 88, 89, 90, 91}},
    {6, {79, 80, 81, 58, 59, 60}},
    {5, {58, 59, 60, 51, 52}},
    {5, {53, 54, 55, 56, 57}},
};
constexpr Vec kElizaHip = {0, 175, -5};
constexpr Vec kElizaAnkle = {22.4, 27.3, -2.5};  // left; the right one mirrors it

// Nigel's joints, his left side; the right one mirrors it.
struct Joint { int parent; Vec at; };
constexpr Joint kJoints[FOOT_L + 1] = {
    {-1, {0, 175, 0}},          {PELVIS, {0, 227, -5}},   {CHEST, {0, 405, 0}},
    {CHEST, {98, 345, -5}},     {ARM_L, {190, 342, -5}},  {FORE_L, {280, 340, -4}},
    {PELVIS, {72, 178, 3}},     {THIGH_L, {84, 98, 0}},   {SHIN_L, {82, 18, -2}},
};
constexpr double kSole = 18;     // his ankle above the ground
constexpr double kArmsOut = 0.24;  // radians, when they hang straight down

// How much each corner of his body follows which part, his left side and middle.
struct Pull { uint8_t first, last, bone_a, bone_b; double a; };  // b gets the rest
constexpr Pull kPulls[] = {
    {0, 3, CHEST, HEAD, .8},       {4, 5, PELVIS, PELVIS, 1},     {6, 7, PELVIS, CHEST, .75},
    {8, 9, CHEST, CHEST, 1},       {10, 11, PELVIS, THIGH_L, .8}, {12, 13, PELVIS, CHEST, .75},
    {14, 14, CHEST, ARM_L, .7},    {15, 15, CHEST, ARM_L, .8},    {16, 16, CHEST, ARM_L, .6},
    {17, 19, ARM_L, FORE_L, .65},  {20, 22, ARM_L, ARM_L, 1},     {23, 25, ARM_L, FORE_L, .5},
    {26, 28, HAND_L, FORE_L, .5},  {29, 31, HAND_L, HAND_L, 1},   {32, 35, PELVIS, THIGH_L, .75},
    {36, 39, PELVIS, THIGH_L, .3}, {40, 42, THIGH_L, THIGH_L, 1}, {43, 45, THIGH_L, SHIN_L, .5},
    {46, 51, SHIN_L, SHIN_L, 1},   {52, 56, FOOT_L, FOOT_L, 1},   {104, 107, HEAD, HEAD, 1},
};

Vec mirrored(Vec v) { return {-v.x, v.y, v.z}; }
Vec joint(int bone) {
    return bone >= ARM_R ? mirrored(kJoints[bone - kSide].at) : kJoints[bone].at;
}
int parent(int bone) {
    if (bone < ARM_R) return kJoints[bone].parent;
    const int p = kJoints[bone - kSide].parent;
    return p >= ARM_L ? p + kSide : p;
}

// ---------------------------------------------------------------------------
// Reading a model file.

struct File {
    const uint8_t *p = nullptr;
    uint32_t size = 0;
    bool ok = true;

    bool has(uint32_t at, uint32_t bytes) { return ok = ok && at <= size && bytes <= size - at; }
    template <class T> T get(uint32_t at) {
        T v{};
        if (has(at, sizeof v)) std::memcpy(&v, p + at, sizeof v);
        return v;
    }
    uint32_t word(uint32_t at) { return get<uint32_t>(at); }
    uint16_t half(uint32_t at) { return get<uint16_t>(at); }
    int16_t s16(uint32_t at) { return get<int16_t>(at); }
    Pose matrix(uint32_t at) {
        Pose o;
        for (uint32_t i = 0; i < 9; ++i) o.r.m[i] = s16(at + 2 * i) / 4096.0;
        o.t = {(double)(int32_t)word(at + 20), (double)(int32_t)word(at + 24), (double)(int32_t)word(at + 28)};
        return o;
    }
    uint32_t parts() { return word(4); }
    uint32_t part(uint32_t i) { return word(0x3C + 4 * i); }
    uint32_t mesh(uint32_t part) { return word(0x38) + word(part + 0x44); }

    // The part with this name; 0 is none, as no part can start there.
    uint32_t find(const char *name) {
        const uint32_t n = parts();
        for (uint32_t i = 0; ok && i < n; ++i) {
            const uint32_t at = part(i);
            if (has(at, 0x50) && !std::strncmp((const char *)p + at, name, 8)) return at;
        }
        return 0;
    }
    // Where a part is in pose 0. The first part is the character as a whole.
    Pose in_t_pose(uint32_t at, int depth = 0) {
        const uint32_t n = parts();
        const uint32_t root = part(word(0x10));
        if (at == root || depth > 16) return {};
        Pose own;
        if (const uint32_t poses = half(at + 0x0E)) {
            const uint32_t list = word(0x20) + word(at + 0x10);
            own = matrix(list + 2 * poses + 32 * half(list));
        } else {
            own = matrix(at + 0x1C);
        }
        for (uint32_t i = 0; ok && i < n; ++i) {
            const uint32_t up = part(i);
            for (uint32_t c = 0; ok && c < half(up + 0x48); ++c)
                if (part(word(up + 0x4C + 4 * c)) == at) return in_t_pose(up, depth + 1) * own;
        }
        ok = false;
        return {};
    }
    std::vector<Vec> corners(uint32_t at) {
        const Pose pose = in_t_pose(at);
        const uint32_t from = mesh(at), n = half(at + 8);
        std::vector<Vec> out(n);
        for (uint32_t i = 0; i < n; ++i)
            out[i] = pose * Vec{(double)s16(from + 8 * i), (double)s16(from + 8 * i + 2),
                                (double)s16(from + 8 * i + 4)};
        return out;
    }
};

struct Mesh {
    std::vector<Vec> rest;        // corners in the T-pose
    std::vector<uint32_t> bytes;  // as on the disc, but for the picture numbers
    uint32_t verts = 0, tris = 0;
};

enum Piece { PIECE_EARS, PIECE_HEAD, PIECE_BODY, PIECES };
constexpr const char *kPieceNames[PIECES] = {"Ears and", "Head", "Body"};

struct Cast {
    bool tried = false, ready = false;
    Mesh nigel[PIECES];
    std::array<double, BONES> weights[kVerts];
    std::vector<uint32_t> pictures[kPictures];
    std::vector<uint32_t> colors[kColorSets];
    std::vector<Vec> eliza;           // her body in the T-pose
    std::vector<uint8_t> eliza_mesh;  // its corners as stored, to know her by
    Rot eliza_head;                   // her head in the T-pose
};
Cast g_cast;

std::vector<uint32_t> words(File &f, uint32_t at, uint32_t bytes) {
    std::vector<uint32_t> out((bytes + 3) / 4);
    if (f.has(at, bytes)) std::memcpy(out.data(), f.p + at, bytes);
    return out;
}

bool read_nigel(File f, Cast &c) {
    if (f.word(8) != kPictures || f.word(0x0C) != kColorSets) return false;
    for (int i = 0; i < PIECES; ++i) {
        const uint32_t at = f.find(kPieceNames[i]);
        if (!at) return false;
        Mesh &m = c.nigel[i];
        m.verts = f.half(at + 8), m.tris = f.half(at + 0x0A);
        if (!m.verts || m.verts > 120 || m.tris > 400) return false;
        m.rest = f.corners(at);
        m.bytes = words(f, f.mesh(at), 8 * m.verts + 20 * m.tris);
        for (uint32_t t = 0; t < m.tris; ++t) {
            uint32_t &w = m.bytes[2 * m.verts + 5 * t + 3];
            const uint32_t *corner = &m.bytes[2 * m.verts + 5 * t];
            for (int k = 0; k < 3; ++k)
                if ((*corner >> (8 * k) & 0xFF) >= m.verts) return false;
            if ((w & 0xFFFF) >= kPictures) return false;
            w += kFirstPicture;
        }
    }
    if (c.nigel[PIECE_BODY].verts != kVerts) return false;
    for (uint32_t i = 0; i < kPictures; ++i) {
        const uint32_t at = f.word(0x3C + 4 * f.parts() + 4 * i);
        const uint32_t bits = f.get<uint8_t>(at + 0x15);
        if ((bits != 4 && bits != 16) || f.get<uint8_t>(at + 0x14) >= kColorSets) return false;
        c.pictures[i] = words(f, at, 24 + f.half(at + 0x10) * f.half(at + 0x12) * bits / 8);
    }
    for (uint32_t i = 0; i < kColorSets; ++i)
        c.colors[i] = words(f, f.word(0x34) + kColorSetStride * i, kColorSetBytes);
    if (!f.ok) return false;

    // His right side: each corner there has a twin on the left.
    const std::vector<Vec> &body = c.nigel[PIECE_BODY].rest;
    bool set[kVerts] = {};
    for (const Pull &p : kPulls)
        for (int i = p.first; i <= p.last; ++i) {
            c.weights[i].fill(0);
            c.weights[i][p.bone_a] += p.a, c.weights[i][p.bone_b] += 1 - p.a;
            set[i] = true;
        }
    for (int i = 0; i < kVerts; ++i) {
        if (body[i].x <= 5 || !set[i]) continue;
        int twin = -1;
        double nearest = 1e18;
        for (int k = 0; k < kVerts; ++k) {
            const Vec d = mirrored(body[k]) - body[i];
            const double off = d.x * d.x + d.y * d.y + d.z * d.z;
            if (body[k].x <= 0 && off < nearest) nearest = off, twin = k;
        }
        if (twin < 0 || set[twin]) continue;
        for (int b = 0; b < BONES; ++b)
            c.weights[twin][b >= ARM_R ? b - kSide : b >= ARM_L ? b + kSide : b] = c.weights[i][b];
        set[twin] = true;
    }
    return std::all_of(set, set + kVerts, [](bool b) { return b; });
}

bool read_eliza(File f, Cast &c) {
    const uint32_t body = f.find("Body"), head = f.find("Head");
    if (!body || !head || f.half(body + 8) != kElizaBodyVerts || f.half(body + 0x0A) != kElizaBodyTris)
        return false;
    c.eliza = f.corners(body);
    c.eliza_head = f.in_t_pose(head).r;
    if (!f.has(f.mesh(body), 8 * kElizaBodyVerts)) return false;
    c.eliza_mesh.assign(f.p + f.mesh(body), f.p + f.mesh(body) + 8 * kElizaBodyVerts);
    return f.ok;
}

// Reads both models from the player's disc, once. The engine only reads a file
// whole, so this takes in all 41 MB and lets go of it again.
bool load_cast() {
    if (g_cast.tried) return g_cast.ready;
    Cast c;
    c.tried = true;
    uint32_t size = 0;
    if (psx_mod_read_disc_file(kArchive, nullptr, 0, &size) && size >= kNigelFile.offset + kNigelFile.size) {
        std::vector<uint8_t> all(size);
        const auto model = [&](Place p) {
            return File{all.data() + p.offset + kFileHeader, p.size - kFileHeader};
        };
        c.ready = psx_mod_read_disc_file(kArchive, all.data(), size, &size) &&
                  read_nigel(model(kNigelFile), c) && read_eliza(model(kElizaFile), c);
    }
    g_cast = std::move(c);
    psx_mod_counter_add(g_cast.ready ? "playas.loaded" : "playas.load_failed", 1);
    return g_cast.ready;
}

// ---------------------------------------------------------------------------
// Nigel in the game's memory. Each loaded model of Eliza that gets drawn has a
// stage: his meshes and pictures, and what was in her model before. It all lives
// in guest memory, so a save state holds it together with the model.

// Her parts, and what each one shows instead.
enum Part { PART_GLASSES, PART_HEAD, PART_BODY, PART_BRAIDS, PART_LENS, PARTS };
constexpr const char *kPartNames[PARTS] = {"Glasses", "Head", "Body", "Braids", "Lens"};
constexpr int kShows[PARTS] = {PIECE_EARS, PIECE_HEAD, PIECE_BODY, -1, -1};

struct Kept {  // of one part of hers
    uint32_t part, counts, shapes, pictures, mesh;
};
struct Stage {
    uint32_t model;
    uint32_t swaps;              // her list of blinks, by picture
    uint32_t color_set[kColorSets];   // which of hers he borrows
    uint32_t color_place[kColorSets];
    Kept kept[PARTS];
};
constexpr uint32_t kStageMeshes = (sizeof(Stage) + 15) & ~15u;
constexpr int kStages = 4;
constexpr uint32_t kSwapsBytes = 64;

uint32_t g_stages = 0, g_stage_bytes = 0;  // emulation thread only
uint32_t g_mesh_at[PIECES], g_swaps_at, g_table_at, g_colors_at, g_pictures_at;

bool in_ram(uint32_t p, uint32_t size) {
    return p >= 0x80010000u && p < 0x80200000u && size <= 0x80200000u - p && !(p & 3u);
}
uint32_t rd32(uint32_t p) { return psx_mod_read_word(p); }
int16_t rds16(uint32_t p) { return (int16_t)psx_mod_read_half(p); }

Stage read_stage(uint32_t at) {
    Stage s;
    uint32_t w[sizeof s / 4];
    for (uint32_t i = 0; i < sizeof s / 4; ++i) w[i] = rd32(at + 4 * i);
    std::memcpy(&s, w, sizeof s);
    return s;
}

bool make_stages() {
    if (g_stages) return true;
    uint32_t at = kStageMeshes;
    for (int i = 0; i < PIECES; ++i)
        g_mesh_at[i] = at, at += (uint32_t)g_cast.nigel[i].bytes.size() * 4;
    g_swaps_at = at, at += kSwapsBytes;
    g_table_at = at, at += 4 * (kFirstPicture + kPictures);
    g_colors_at = at, at += kColorSets * kColorSetBytes;
    g_pictures_at = at;
    for (const auto &p : g_cast.pictures) at += (uint32_t)p.size() * 4;
    g_stage_bytes = (at + 15) & ~15u;
    // Pictures go to video memory by DMA, so this has to be memory it can reach.
    g_stages = psx_mod_alloc_gpu_dma_memory(g_stage_bytes * kStages, 16);
    return g_stages != 0;
}

bool named(uint32_t part, const char *name) {
    for (uint32_t i = 0; i < 8; ++i) {
        const char c = (char)psx_mod_read_byte(part + i);
        if (c != name[i]) return false;
        if (!c) return true;
    }
    return true;
}

// The part of a loaded model with this name.
uint32_t find_part(uint32_t model, const char *name) {
    const uint32_t n = rd32(model + 4);
    for (uint32_t i = 0; i < n && i < 40; ++i) {
        const uint32_t part = rd32(model + 0x3C + 4 * i);
        if (in_ram(part, 0x50) && named(part, name)) return part;
    }
    return 0;
}

// The stage this model is on, or 0. Loading a level writes over the model, which
// takes it off the stage by itself.
uint32_t stage_of(uint32_t model) {
    for (int i = 0; g_stages && i < kStages; ++i) {
        const uint32_t at = g_stages + g_stage_bytes * (uint32_t)i;
        if (rd32(at) != model) continue;
        const uint32_t body = rd32(at + offsetof(Stage, kept) + sizeof(Kept) * PART_BODY);
        if (in_ram(body, 0x50) && rd32(body + 0x44) == at + g_mesh_at[PIECE_BODY]) return at;
    }
    return 0;
}
uint32_t free_stage(uint32_t model) {
    uint32_t found = 0;
    for (int i = 0; i < kStages; ++i) {
        const uint32_t at = g_stages + g_stage_bytes * (uint32_t)i, owner = rd32(at);
        if (owner == model) return at;
        if (!found && (!owner || !stage_of(owner))) found = at;
    }
    return found;
}

void set_colors(CPUState *cpu, uint32_t place, uint32_t from) {
    psx_mod_call_guest(cpu, kFnSetColors, cpu->gpr[31], place, kColorSetBytes / 2, from, 0);
}

bool put_on_stage(CPUState *cpu, uint32_t model) {
    // Is this Eliza, in one of the nine files with the same body?
    const uint32_t body = find_part(model, "Body");
    if (!body || rd32(body + 8) != (kElizaBodyVerts | kElizaBodyTris << 16)) return false;
    const uint32_t mesh = rd32(body + 0x44);
    if (!in_ram(mesh, 8 * kElizaBodyVerts + 20 * kElizaBodyTris)) return false;
    for (uint32_t i = 0; i < 2 * kElizaBodyVerts; ++i) {
        uint32_t want;
        std::memcpy(&want, &g_cast.eliza_mesh[4 * i], 4);
        if (rd32(mesh + 4 * i) != want) return false;
    }

    Stage s{};
    s.model = model;
    bool uses[256] = {};
    for (int i = 0; i < PARTS; ++i) {
        Kept &k = s.kept[i];
        k.part = find_part(model, kPartNames[i]);
        if (!k.part) return false;
        k.counts = rd32(k.part + 8), k.shapes = rd32(k.part + 0x14);
        k.pictures = rd32(k.part + 0x18), k.mesh = rd32(k.part + 0x44);
        const uint32_t verts = k.counts & 0xFFFF, tris = k.counts >> 16;
        if (!in_ram(k.mesh, 8 * verts + 20 * tris)) return false;
        for (uint32_t t = 0; t < tris; ++t) uses[rd32(k.mesh + 8 * verts + 20 * t + 12) & 0xFF] = true;
    }
    // He borrows the colors of the parts that he replaces. Her 4-bit pictures
    // and her color sets are in the same order, one for one.
    const uint32_t table = s.kept[PART_BODY].pictures, pictures = rd32(model + 8);
    int borrowed = 0;
    uint32_t set = 0;
    for (uint32_t i = 0; i < pictures && i < kFirstPicture; ++i) {
        const uint32_t picture = rd32(table + 4 * i);
        if (!in_ram(picture, 24)) return false;
        if (psx_mod_read_byte(picture + 0x15) != 4) continue;
        if (uses[i] && borrowed < kColorSets) {
            s.color_set[borrowed] = set;
            s.color_place[borrowed++] = psx_mod_read_byte(picture + 0x14);
        }
        ++set;
    }
    if (borrowed != kColorSets || set != rd32(model + 0x0C)) return false;

    const uint32_t at = free_stage(model);
    if (!at) return false;
    const auto put = [](uint32_t to, const std::vector<uint32_t> &from) {
        for (size_t i = 0; i < from.size(); ++i) psx_mod_write_word(to + 4 * (uint32_t)i, from[i]);
    };
    // What her moves swap for blinks stays as it is, and none of his are swapped.
    const uint32_t moves = rd32(model + 0x18);
    if (!in_ram(moves, 0x14)) return false;
    s.swaps = rd32(moves + 8);
    for (uint32_t i = 0; i < kSwapsBytes; ++i)
        psx_mod_write_byte(at + g_swaps_at + i,
                           i < pictures && i < kFirstPicture ? psx_mod_read_byte(s.swaps + i) : 0xFF);
    uint32_t picture = at + g_pictures_at;
    for (uint32_t i = 0; i < kFirstPicture; ++i)
        psx_mod_write_word(at + g_table_at + 4 * i, i < pictures ? rd32(table + 4 * i) : 0);
    for (uint32_t i = 0; i < kPictures; ++i) {
        const std::vector<uint32_t> &from = g_cast.pictures[i];
        put(picture, from);
        if (psx_mod_read_byte(picture + 0x15) == 4)
            psx_mod_write_byte(picture + 0x14, (uint8_t)s.color_place[psx_mod_read_byte(picture + 0x14)]);
        psx_mod_write_word(at + g_table_at + 4 * (kFirstPicture + i), picture);
        picture += 4 * (uint32_t)from.size();
    }
    for (int i = 0; i < PIECES; ++i) put(at + g_mesh_at[i], g_cast.nigel[i].bytes);
    for (uint32_t i = 0; i < kColorSets; ++i) {
        put(at + g_colors_at + kColorSetBytes * i, g_cast.colors[i]);
        set_colors(cpu, s.color_place[i] << 4, at + g_colors_at + kColorSetBytes * i);
    }
    uint32_t w[sizeof s / 4];
    std::memcpy(w, &s, sizeof s);
    for (uint32_t i = 0; i < sizeof s / 4; ++i) psx_mod_write_word(at + 4 * i, w[i]);

    psx_mod_write_word(moves + 8, at + g_swaps_at);
    for (int i = 0; i < PARTS; ++i) {
        const uint32_t part = s.kept[i].part;
        if (kShows[i] < 0) {
            psx_mod_write_word(part + 0x44, 0);
            continue;
        }
        const Mesh &m = g_cast.nigel[kShows[i]];
        psx_mod_write_word(part + 8, m.verts | m.tris << 16);
        psx_mod_write_word(part + 0x14, 0);
        psx_mod_write_word(part + 0x18, at + g_table_at);
        psx_mod_write_word(part + 0x44, at + g_mesh_at[kShows[i]]);
    }
    psx_mod_counter_add("playas.on", 1);
    return true;
}

void take_off_stage(CPUState *cpu, uint32_t at) {
    const Stage s = read_stage(at);
    for (const Kept &k : s.kept) {
        psx_mod_write_word(k.part + 8, k.counts);
        psx_mod_write_word(k.part + 0x14, k.shapes);
        psx_mod_write_word(k.part + 0x18, k.pictures);
        psx_mod_write_word(k.part + 0x44, k.mesh);
    }
    psx_mod_write_word(rd32(s.model + 0x18) + 8, s.swaps);
    const uint32_t colors = rd32(s.model + 0x34);
    for (int i = 0; i < kColorSets; ++i)
        set_colors(cpu, s.color_place[i] << 4, colors + kColorSetStride * s.color_set[i]);
    psx_mod_counter_add("playas.off", 1);
}

// ---------------------------------------------------------------------------
// A pose.

Pose guest_matrix(uint32_t at) {
    Pose o;
    for (uint32_t i = 0; i < 9; ++i) o.r.m[i] = rds16(at + 2 * i) / 4096.0;
    o.t = {(double)(int32_t)rd32(at + 20), (double)(int32_t)rd32(at + 24), (double)(int32_t)rd32(at + 28)};
    return o;
}

// Where a part is now, in the character's own space: the chain of matrices the
// game has just set, without the first part's, which puts the character in the
// level.
bool find_pose(uint32_t from, const Pose &here, uint32_t part, int depth, Pose &out) {
    if (from == part) return out = here, true;
    if (depth > 16) return false;
    const uint32_t children = psx_mod_read_half(from + 0x48);
    for (uint32_t i = 0; i < children && i < 40; ++i) {
        const uint32_t child = rd32(from + 0x4C + 4 * i);
        if (in_ram(child, 0x50) && find_pose(child, here * guest_matrix(child + 0x1C), part, depth + 1, out))
            return true;
    }
    return false;
}

// The corners of her body as the game would draw them.
void eliza_now(uint32_t model, const Kept &body, const Pose &pose, Vec *out) {
    const uint32_t moves = rd32(model + 0x18);
    const uint32_t frames = rd32(moves + 0x14 + 8 * psx_mod_read_half(model + 0x14));
    const uint32_t number =
        psx_mod_read_half(frames + psx_mod_read_half(model + 0x16) * psx_mod_read_half(moves + 6));
    uint32_t shape = 0;
    if (number < body.shapes) {
        const uint32_t shapes = rd32(body.part + 0x3C);
        const uint32_t at = shapes + rd32(shapes + 4 * number);
        if (rds16(at)) shape = at + 4;
    }
    for (uint32_t i = 0; i < kElizaBodyVerts; ++i) {
        Vec v = {(double)rds16(body.mesh + 8 * i), (double)rds16(body.mesh + 8 * i + 2),
                 (double)rds16(body.mesh + 8 * i + 4)};
        if (shape) {
            const uint32_t d = rd32(shape + 4 * i);
            v = v + Vec{(double)((int32_t)d >> 21), (double)((int32_t)(d << 11) >> 22),
                        (double)((int32_t)(d << 21) >> 21)};
        }
        out[i] = pose * v;
    }
}

// Nigel's bones for Eliza's body: how each has moved from his T-pose.
void pose_nigel(const Vec *eliza, const Rot &head, Pose *bones) {
    Pose hers[BONES];
    for (int b = 0; b < BONES; ++b)
        if (b != HEAD)
            hers[b] = best_fit(g_cast.eliza.data(), eliza, kElizaGroups[b].at, kElizaGroups[b].count);
    hers[HEAD].r = head * transpose(g_cast.eliza_head);

    Rot turn[BONES];
    for (int b = 0; b < BONES; ++b) turn[b] = hers[b].r;
    for (int side = 0; side < 2; ++side) {
        const double out = side ? -1 : 1;
        const int arm = ARM_L + side * kSide;
        const Vec along = transpose(turn[CHEST]) * (turn[arm] * Vec{out, 0, 0});
        const double down = std::clamp(-along.y, 0.0, 1.0);
        const double angle = out * kArmsOut * down * down * (3 - 2 * down);
        const double c = std::cos(angle), s = std::sin(angle);
        const Rot swing = turn[CHEST] * Rot{{c, -s, 0, s, c, 0, 0, 0, 1}} * transpose(turn[CHEST]);
        for (int b = arm; b < arm + 3; ++b) turn[b] = swing * turn[b];
    }

    Vec at[BONES];
    at[PELVIS] = joint(PELVIS) + (hers[PELVIS] * kElizaHip) - kElizaHip;
    for (int b = CHEST; b < BONES; ++b)
        at[b] = at[parent(b)] + turn[parent(b)] * (joint(b) - joint(parent(b)));
    const double foot = std::min((hers[FOOT_L] * kElizaAnkle).y, (hers[FOOT_R] * mirrored(kElizaAnkle)).y);
    const double lift = foot - kElizaAnkle.y - (std::min(at[FOOT_L].y, at[FOOT_R].y) - kSole);
    for (int b = 0; b < BONES; ++b)
        bones[b] = {turn[b], at[b] + Vec{0, lift, 0} - turn[b] * joint(b)};
}

uint32_t s16_pair(double low, double high) {
    const auto fit = [](double v) {
        return (uint32_t)(uint16_t)(int16_t)std::lround(std::clamp(v, -32768.0, 32767.0));
    };
    return fit(low) | fit(high) << 16;
}

// Writes one piece's corners and the way its triangles face.
void write_piece(uint32_t to, int piece, const Pose &part, const Pose *bones) {
    const Mesh &m = g_cast.nigel[piece];
    std::vector<uint32_t> bytes = m.bytes;
    std::vector<Vec> now(m.verts);
    const Rot back = transpose(part.r);
    for (uint32_t i = 0; i < m.verts; ++i) {
        Vec v;
        if (piece == PIECE_BODY) {
            for (int b = 0; b < BONES; ++b)
                if (const double w = g_cast.weights[i][b]) v = v + w * (bones[b] * m.rest[i]);
        } else {
            v = bones[HEAD] * m.rest[i];
        }
        now[i] = back * (v - part.t);
        bytes[2 * i] = s16_pair(now[i].x, now[i].y);
        bytes[2 * i + 1] = (bytes[2 * i + 1] & 0xFFFF0000u) | s16_pair(now[i].z, 0);
    }
    for (uint32_t t = 0; t < m.tris; ++t) {
        uint32_t *tri = &bytes[2 * m.verts + 5 * t];
        const Vec a = now[tri[0] & 0xFF];
        const Vec n = cross(now[tri[0] >> 8 & 0xFF] - a, now[tri[0] >> 16 & 0xFF] - a);
        const double length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        if (length < 1e-3) continue;
        const Vec unit = (4095 / length) * n;
        tri[1] = s16_pair(unit.x, unit.y);
        tri[2] = (tri[2] & 0xFFFF0000u) | s16_pair(unit.z, 0);
    }
    psx_mod_write_gpu_draw_memory(to, bytes.data(), (uint32_t)bytes.size() * 4);
}

void strike_pose(uint32_t at) {
    const Stage s = read_stage(at);
    const uint32_t root = rd32(s.model + 0x10);
    if (!in_ram(root, 0x50)) return;
    Pose parts[PARTS];
    for (int i = 0; i < PARTS; ++i)
        if (kShows[i] >= 0 && !find_pose(root, {}, s.kept[i].part, 0, parts[i])) return;
    Vec eliza[kElizaBodyVerts];
    eliza_now(s.model, s.kept[PART_BODY], parts[PART_BODY], eliza);
    Pose bones[BONES];
    pose_nigel(eliza, parts[PART_HEAD].r, bones);
    for (int i = 0; i < PARTS; ++i)
        if (kShows[i] >= 0) write_piece(at + g_mesh_at[kShows[i]], kShows[i], parts[i], bones);
}

// ---------------------------------------------------------------------------

const char *const kValues[SMASHING_PLAYAS_COUNT] = {"eliza", "nigel"};
std::atomic<int> g_enabled{0};
std::atomic<int> g_who{SMASHING_PLAYAS_ELIZA};

void on_draw_model(CPUState *cpu, uint32_t) {
    const bool nigel = g_who.load(std::memory_order_relaxed) == SMASHING_PLAYAS_NIGEL;
    if (!nigel && !g_stages) return;
    const uint32_t model = cpu->gpr[4];
    if (!in_ram(model, 0x40)) return;
    uint32_t stage = stage_of(model);
    if (!nigel) {
        if (stage) take_off_stage(cpu, stage);
        return;
    }
    if (!stage) {
        if (!load_cast() || !make_stages() || !put_on_stage(cpu, model)) return;
        stage = stage_of(model);
        if (!stage) return;
    }
    strike_pose(stage);
}

int who_from(const char *value) {
    for (int i = 0; i < SMASHING_PLAYAS_COUNT; ++i)
        if (!std::strcmp(value, kValues[i])) return i;
    return SMASHING_PLAYAS_ELIZA;
}

void on_activate() {
    char value[32];
    psx_mod_current_option_value(SMASHING_PLAYAS_OPTION, value, sizeof value);
    const int who = who_from(value);
    g_who.store(who, std::memory_order_relaxed);
    g_enabled.store(1, std::memory_order_relaxed);
    // Read the disc now rather than in the middle of the game. Choosing Nigel
    // later, in the game's menu, reads it then.
    if (who != SMASHING_PLAYAS_NIGEL) return;
    if (load_cast()) make_stages();
    smashing_playas_voice_prepare();
}

void on_session_reset() {
    g_enabled.store(0, std::memory_order_relaxed);
    g_who.store(SMASHING_PLAYAS_ELIZA, std::memory_order_relaxed);
    g_stages = 0;
    g_cast = Cast{};
    smashing_playas_voice_reset();
}

int on_option_changed(const char *option, const char *value) {
    if (std::strcmp(option, SMASHING_PLAYAS_OPTION)) return 0;
    g_who.store(who_from(value), std::memory_order_relaxed);
    return 1;
}

PSX_MOD_CONSTRUCTOR(smashing_playas_register) {
    psx_mod_register_activation_plugin(kPluginId, on_activate);
    psx_mod_register_session_reset_plugin(kPluginId, on_session_reset);
    psx_mod_register_option_changed_plugin(kPluginId, on_option_changed);
    psx_mod_register_function_entry_plugin(kPluginId, kFnDrawModel, on_draw_model);
}

}  // namespace

int smashing_playas_enabled(void) { return g_enabled.load(std::memory_order_relaxed); }
int smashing_playas_who(void) { return g_who.load(std::memory_order_relaxed); }
void smashing_playas_set_who(int who) {
    if (smashing_playas_enabled() && who >= 0 && who < SMASHING_PLAYAS_COUNT)
        g_who.store(who, std::memory_order_relaxed);
}
const char *smashing_playas_value(int who) {
    return kValues[who < 0 || who >= SMASHING_PLAYAS_COUNT ? 0 : who];
}
