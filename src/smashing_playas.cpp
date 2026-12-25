// smashing_playas.cpp -- Play as (mod "Play as", Extras): Nigel, Marianne or
// Debbie in Eliza's place.
//
// The disc holds a finished model of each of them that no level uses, with one
// move, a walk. This draws them wherever the game draws Eliza. Only the picture
// changes: the game still moves, checks and animates Eliza, and never knows.
//
// WHAT IS THE DISC'S: their shapes, pictures and colors. All of it is read from
// the player's own disc while playing; none of it is in this program.
//
// WHAT IS OURS: their moves. The game has no bones. A character's body is one mesh
// with a stored shape for every pose, so they can't simply use Eliza's moves.
// But parts of her body move nearly stiffly (a shin, a hand), so for each pose we
//
//   1. take her body as the game is about to draw it, and find how each of 14
//      parts of it has turned since her T-pose (the best fit over its corners),
//   2. turn the same parts of theirs by as much, from joints and weights we chose
//      by eye for each body, keeping its own proportions,
//   3. hold hanging arms further out, for those who are wider than she is,
//   4. raise or lower them so their lower foot is as high off the ground as hers.
//
// It is worked out from her live pose, so every move she has works on them too.
//
// GOLF has an Eliza of its own, in a coat and a hat, with a club. Arms of another
// length would let go of it, so there the hands are put where hers are while she
// holds it with both, the elbows follow, and the club goes along with the hands
// while its head stays where she has it: at the ball.
//
// DON'T BE GULL-ABLE is Debbie's level, played as Debbie in her winter coat. She
// gives up her place there just as Eliza does everywhere else. While the choice is
// Eliza, the level is as it was.
//
// HOW IT IS DRAWN: by the game itself. The parts of her model that show her get
// their meshes, or nothing, and the corners are rewritten just before each draw.
// So they are lit, sorted, clipped and shown at 60 FPS like everybody else. Her
// shadow, broom and splash stay, and so do the helper points the game reads, such
// as where her hands are.
//
// Nigel's voice is in smashing_playas_voice.cpp. The other two keep Eliza's.
//
//   0x8001961C  draw a model (a0), once its pose is set
//   0x800129FC  set colors (a0 = place, a1 = how many, a2 = from)
//   0x80015098  give back a picture's place in video memory (a0)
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
// +0x14, bits +0x15, and +0x17 bit 1 says that it is in video memory, at place +0x06.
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
#include <iterator>
#include <vector>

namespace {

constexpr const char *kPluginId = SMASHING_PLAYAS_PACKAGE;
constexpr uint32_t kFnDrawModel = 0x8001961Cu;
constexpr uint32_t kFnSetColors = 0x800129FCu;
constexpr uint32_t kFnFreePicture = 0x80015098u;

// The model files, in GAME.BAF.
constexpr const char *kArchive = "GAME.BAF";
struct Place { uint32_t offset, size; };
constexpr uint32_t kFileHeader = 0x30;

// The most color sets we use, which is what all of her models have to lend.
constexpr uint32_t kMaxColorSets = 14;
constexpr uint32_t kMaxPictures = 24;
// Our pictures are numbered from here on, clear of the ones that Eliza's moves
// swap for others when she blinks.
constexpr uint32_t kFirstPicture = 32;
// Corners with the same seam number meet at one point on the screen. The game reads
// corners in threes, so past the end of some meshes it takes a triangle's normal for
// a corner, with up to 15 or from 240 for a seam. Ours are clear of those.
constexpr uint32_t kFirstSeam = 64;
// How much of the light a triangle gives back. Everyone she stands beside has the
// second gray. Marianne's file has the first, which left her in the shade.
constexpr uint32_t kDimGray = 0x4210, kEverydayGray = 0x6B5A;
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
Pose inverse(const Pose &p) {
    const Rot back = transpose(p.r);
    return {back, -1.0 * (back * p.t)};
}

double dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double length(Vec a) { return std::sqrt(dot(a, a)); }
Vec unit(Vec a) {
    const double n = length(a);
    return n > 1e-9 ? (1 / n) * a : Vec{0, 1, 0};
}
Vec mix(Vec a, Vec b, double t) { return (1 - t) * a + t * b; }
double smooth(double t) { return t = std::clamp(t, 0.0, 1.0), t * t * (3 - 2 * t); }

// The shortest turn from one direction to another.
Rot turn_between(Vec from, Vec to) {
    const Vec a = unit(from), b = unit(to), v = cross(a, b);
    const double c = dot(a, b);
    if (c < -0.9999) return {};
    const double k = 1 / (1 + c);
    return {{c + k * v.x * v.x, k * v.x * v.y - v.z, k * v.x * v.z + v.y,
             k * v.x * v.y + v.z, c + k * v.y * v.y, k * v.y * v.z - v.x,
             k * v.x * v.z - v.y, k * v.y * v.z + v.x, c + k * v.z * v.z}};
}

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
// The bodies. All files stand in a T-pose at pose 0, face +z, y up.

enum Bone {
    PELVIS, CHEST, HEAD,
    ARM_L, FORE_L, HAND_L, THIGH_L, SHIN_L, FOOT_L,
    ARM_R, FORE_R, HAND_R, THIGH_R, SHIN_R, FOOT_R,
    BONES
};
constexpr int kSide = ARM_R - ARM_L;
constexpr int kMaxPieces = 5;

// Eliza, as two sets of files know her, and Debbie where the game itself plays as
// her: "she" and "hers" from here on. Which corners of her body belong to each
// part; her head is a model part of its own, so it isn't among them.
struct Group { uint8_t count, at[12]; };
struct Look {
    Place file;                     // any file with this body: all have the same T-pose
    const char *parts[kMaxPieces];  // the parts that show her: HER_GLASSES and on
    uint32_t verts, tris;           // of her body
    Group groups[BONES];
    Vec hip, ankle;                 // left; the right one mirrors it
    double stands;                  // how high her ankle is when she stands
    int face;                       // the part that turns with her head
    const char *club;               // what she holds
    bool slouches;                  // leans from the waist, running and standing
};
enum { HER_GLASSES, HER_HEAD, HER_BODY, HER_LENS, HER_BRAIDS };
constexpr Look kLooks[] = {
    // In nine files.
    {{0x280000u, 0x2C280u},
     {"Glasses", "Head", "Body", "Lens", "Braids"},
     92, 150,
     {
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
     },
     {0, 175, -5}, {22.4, 27.3, -2.5}, 27.3, HER_HEAD, nullptr, false},
    // Dressed for Iceland: golf. Her head turns by its stored shapes, as it is one
    // with a hat that flops, but her glasses turn with it.
    {{0x23000u, 0x229E0u},
     {"Glasses", "Head", "body", "Lens", nullptr},
     90, 160,
     {
         {6, {6, 7, 16, 57, 46, 87}},
         {11, {0, 1, 2, 49, 8, 19, 60, 20, 61, 48, 89}},
         {0, {}},
         {7, {58, 59, 60, 61, 62, 63, 64}},
         {6, {62, 63, 64, 50, 51, 52}},
         {6, {50, 51, 52, 53, 54, 55}},
         {7, {77, 78, 79, 73, 74, 75, 76}},
         {8, {73, 74, 75, 76, 69, 70, 71, 80}},
         {10, {65, 66, 67, 68, 81, 82, 83, 84, 85, 86}},
         {7, {17, 18, 19, 20, 21, 22, 23}},
         {6, {21, 22, 23, 9, 10, 11}},
         {6, {9, 10, 11, 12, 13, 14}},
         {7, {36, 37, 38, 32, 33, 34, 35}},
         {8, {32, 33, 34, 35, 28, 29, 30, 39}},
         {10, {24, 25, 26, 27, 40, 41, 42, 43, 44, 45}},
     },
     {0, 170, -5}, {23, 28, 0}, 28, HER_GLASSES, "Club", false},
    // Debbie in her winter coat: Don't Be Gull-able. In place of glasses she has
    // hair, and a helper point that shows nothing lends its place to a lens. Her
    // T-pose has the soles a little below the ground.
    {{0x800u, 0x22674u},
     {"Hair", "Face", "Body", "Dummy05", nullptr},
     110, 180,
     {
         {8, {4, 54, 60, 62, 70, 8, 10, 18}},
         {11, {0, 1, 61, 64, 9, 12, 96, 44, 3, 99, 47}},
         {0, {}},
         {5, {67, 68, 69, 98, 100}},
         {6, {67, 68, 69, 72, 73, 74}},
         {10, {72, 73, 74, 75, 76, 77, 106, 107, 108, 109}},
         {7, {102, 103, 104, 80, 81, 82, 83}},
         {7, {80, 81, 82, 83, 84, 86, 87}},
         {9, {84, 86, 87, 88, 89, 90, 91, 92, 93}},
         {5, {15, 16, 17, 46, 48}},
         {6, {15, 16, 17, 20, 21, 22}},
         {10, {20, 21, 22, 23, 24, 25, 56, 57, 58, 59}},
         {7, {51, 52, 53, 28, 29, 30, 31}},
         {7, {28, 29, 30, 31, 32, 34, 35}},
         {9, {32, 34, 35, 36, 37, 38, 39, 40, 41}},
     },
     {0, 200, -15}, {43, 20, -5}, 29, HER_HEAD, nullptr, true},
};
constexpr int kLookCount = static_cast<int>(std::size(kLooks));

// Who can take her place. Joints are of the left side; the right one mirrors it.
constexpr int kParents[FOOT_L + 1] = {-1, PELVIS, CHEST, CHEST, ARM_L, FORE_L, PELVIS, THIGH_L, SHIN_L};

// How much each corner of the body follows which part, the left side and middle.
struct Pull { uint8_t first, last, bone_a, bone_b; double a; };  // b gets the rest

struct Actor {
    Place file;
    uint32_t pictures, color_sets;
    const char *pieces[kMaxPieces];  // by which part of hers shows it
    Vec joints[FOOT_L + 1];
    double sole;        // ankle above the ground
    double arms_out;    // radians, when they hang straight down
    double upright;     // how much of a slouch isn't theirs: 0 copies all of it
    double reach;       // how much further out the hands swing a club, clear of the body
    // Long hair hangs down the back, so from hair_top to hair_end it follows the
    // chest more and more.
    int hair;
    double hair_top, hair_end, hair_hangs;
    uint32_t verts;     // of the body
    const Pull *pulls;
    size_t pull_count;
};

constexpr Pull kNigelPulls[] = {
    {0, 3, CHEST, HEAD, .8},       {4, 5, PELVIS, PELVIS, 1},     {6, 7, PELVIS, CHEST, .75},
    {8, 9, CHEST, CHEST, 1},       {10, 11, PELVIS, THIGH_L, .8}, {12, 13, PELVIS, CHEST, .75},
    {14, 14, CHEST, ARM_L, .7},    {15, 15, CHEST, ARM_L, .8},    {16, 16, CHEST, ARM_L, .6},
    {17, 19, ARM_L, FORE_L, .65},  {20, 22, ARM_L, ARM_L, 1},     {23, 25, ARM_L, FORE_L, .5},
    {26, 28, HAND_L, FORE_L, .5},  {29, 31, HAND_L, HAND_L, 1},   {32, 35, PELVIS, THIGH_L, .75},
    {36, 39, PELVIS, THIGH_L, .3}, {40, 42, THIGH_L, THIGH_L, 1}, {43, 45, THIGH_L, SHIN_L, .5},
    {46, 51, SHIN_L, SHIN_L, 1},   {52, 56, FOOT_L, FOOT_L, 1},   {104, 107, HEAD, HEAD, 1},
};
constexpr Pull kMariannePulls[] = {
    {0, 1, CHEST, PELVIS, .7},     {2, 6, CHEST, CHEST, 1},       {7, 8, HEAD, HEAD, 1},
    {9, 10, CHEST, PELVIS, .5},    {11, 15, PELVIS, PELVIS, 1},   {16, 17, CHEST, PELVIS, .7},
    {18, 19, CHEST, ARM_L, .7},    {20, 21, CHEST, ARM_L, .85},   {22, 22, CHEST, CHEST, 1},
    {23, 23, HEAD, HEAD, 1},       {24, 25, ARM_L, FORE_L, .5},   {26, 27, HAND_L, FORE_L, .5},
    {28, 29, HAND_L, HAND_L, 1},   {30, 31, CHEST, PELVIS, .5},   {32, 33, PELVIS, PELVIS, 1},
    {34, 35, PELVIS, THIGH_L, .5}, {36, 36, CHEST, ARM_L, .7},    {37, 37, ARM_L, FORE_L, .5},
    {38, 38, HAND_L, FORE_L, .5},  {39, 39, HAND_L, HAND_L, 1},   {40, 43, THIGH_L, SHIN_L, .5},
    {44, 46, SHIN_L, SHIN_L, 1},   {47, 55, FOOT_L, FOOT_L, 1},
};
constexpr Pull kDebbiePulls[] = {
    {0, 1, CHEST, PELVIS, .9},     {2, 5, CHEST, CHEST, 1},       {6, 8, PELVIS, PELVIS, 1},
    {9, 9, PELVIS, CHEST, .5},     {10, 11, PELVIS, PELVIS, 1},   {12, 12, PELVIS, CHEST, .5},
    {13, 13, CHEST, ARM_L, .6},    {14, 14, PELVIS, CHEST, .5},   {15, 15, PELVIS, THIGH_L, .6},
    {16, 16, CHEST, PELVIS, .9},   {17, 19, CHEST, CHEST, 1},     {20, 22, ARM_L, FORE_L, .6},
    {23, 23, PELVIS, PELVIS, 1},   {24, 24, PELVIS, CHEST, .5},   {25, 25, PELVIS, THIGH_L, .6},
    {26, 28, ARM_L, FORE_L, .8},   {29, 31, HAND_L, FORE_L, .5},  {32, 34, HAND_L, HAND_L, 1},
    {35, 37, HEAD, HEAD, 1},       {38, 38, CHEST, CHEST, 1},     {66, 69, PELVIS, PELVIS, 1},
    {88, 89, PELVIS, THIGH_L, .75}, {90, 90, PELVIS, THIGH_L, .5}, {91, 91, PELVIS, THIGH_L, .2},
    {92, 95, THIGH_L, SHIN_L, .5}, {96, 99, SHIN_L, SHIN_L, 1},   {100, 105, FOOT_L, FOOT_L, 1},
};

constexpr Actor kActors[SMASHING_PLAYAS_COUNT] = {
    {},  // Eliza herself
    {{0x507800u, 0xF258u}, 18, 14, {"Ears and", "Head", "Body", nullptr, nullptr},
     {{0, 175, 0}, {0, 227, -5}, {0, 405, 0}, {98, 345, -5}, {190, 342, -5}, {280, 340, -4},
      {72, 178, 3}, {84, 98, 0}, {82, 18, -2}},
     18, .24, 0, 60, -1, 0, 0, 0, 108, kNigelPulls, std::size(kNigelPulls)},
    {{0x4B4000u, 0x160D4u}, 19, 6, {"glasses", "Head", "Body", "glasses0", nullptr},
     {{0, 225, 0}, {0, 270, 5}, {0, 440, 5}, {52, 376, 2}, {136, 372, -3}, {227, 371, -2},
      {26, 220, 0}, {24, 127, 8}, {28, 30, 10}},
     26, .06, .6, 20, -1, 0, 0, 0, 96, kMariannePulls, std::size(kMariannePulls)},
    {{0x196800u, 0x11A08u}, 24, 23, {"Hair", "Face", "Body", nullptr, nullptr},
     {{0, 215, -10}, {0, 262, -10}, {0, 465, 0}, {46, 392, -24}, {158, 386, -20}, {272, 384, -16},
      {38, 215, -10}, {38, 110, -14}, {40, 26, -18}},
     26, .12, 0, 30, HER_GLASSES, 480, 271, .6, 106, kDebbiePulls, std::size(kDebbiePulls)},
};

Vec mirrored(Vec v) { return {-v.x, v.y, v.z}; }
Vec joint(const Actor &a, int bone) {
    return bone >= ARM_R ? mirrored(a.joints[bone - kSide]) : a.joints[bone];
}
int parent(int bone) {
    if (bone < ARM_R) return kParents[bone];
    const int p = kParents[bone - kSide];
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

// One of them, off the disc.
struct Person {
    bool ready = false;
    Mesh pieces[kMaxPieces];
    std::vector<std::array<double, BONES>> weights;  // of the body's corners
    std::vector<std::vector<uint32_t>> pictures, colors;
};
// Eliza's body, off the disc.
struct Eliza {
    bool ready = false;
    std::vector<Vec> body;      // in the T-pose
    std::vector<uint8_t> mesh;  // its corners as stored, to know her by
    Rot head;                   // her head in the T-pose
};
struct Cast {
    bool tried = false;
    Person people[SMASHING_PLAYAS_COUNT];
    Eliza eliza[kLookCount];
};
Cast g_cast;

std::vector<uint32_t> words(File &f, uint32_t at, uint32_t bytes) {
    std::vector<uint32_t> out((bytes + 3) / 4);
    if (f.has(at, bytes)) std::memcpy(out.data(), f.p + at, bytes);
    return out;
}

// Eliza's models only lend us so many color sets. When a person needs more, the
// smallest pictures get their colors written into every dot instead.
void spare_color_sets(Person &p) {
    const auto header = [](std::vector<uint32_t> &w) { return reinterpret_cast<uint8_t *>(w.data()); };
    std::vector<std::vector<uint32_t>> kept;
    std::vector<int> now(p.colors.size(), -1);
    size_t needed = p.colors.size();
    while (needed > kMaxColorSets) {
        std::vector<uint32_t> *least = nullptr;
        for (auto &w : p.pictures)
            if (header(w)[0x15] == 4 && (!least || w.size() < least->size())) least = &w;
        if (!least) break;
        const std::vector<uint32_t> small = *least;
        const size_t dots = (small[4] & 0xFFFF) * (small[4] >> 16);
        const std::vector<uint32_t> &colors = p.colors[header(*least)[0x14]];
        least->assign(6 + (dots + 1) / 2, 0);
        std::copy_n(small.begin(), 6, least->begin());
        header(*least)[0x14] = 0, header(*least)[0x15] = 16;
        for (size_t i = 0; i < dots; ++i) {
            const uint32_t color = small[6 + i / 8] >> (4 * (i % 8)) & 15;
            (*least)[6 + i / 2] |= (colors[color / 2] >> (16 * (color % 2)) & 0xFFFF) << (16 * (i % 2));
        }
        std::fill(now.begin(), now.end(), -1);
        needed = 0;
        for (auto &w : p.pictures)
            if (header(w)[0x15] == 4 && now[header(w)[0x14]]++ < 0) ++needed;
    }
    std::fill(now.begin(), now.end(), -1);
    for (auto &w : p.pictures) {
        uint8_t *const h = header(w);
        if (h[0x15] != 4) continue;
        if (now[h[0x14]] < 0) now[h[0x14]] = (int)kept.size(), kept.push_back(p.colors[h[0x14]]);
        h[0x14] = (uint8_t)now[h[0x14]];
    }
    p.colors = std::move(kept);
}

bool read_person(File f, const Actor &a, Person &p) {
    if (f.word(8) != a.pictures || f.word(0x0C) != a.color_sets) return false;
    for (int i = 0; i < kMaxPieces; ++i) {
        if (!a.pieces[i]) continue;
        const uint32_t at = f.find(a.pieces[i]);
        if (!at) return false;
        Mesh &m = p.pieces[i];
        m.verts = f.half(at + 8), m.tris = f.half(at + 0x0A);
        if (!m.verts || m.verts > 120 || m.tris > 400) return false;
        m.rest = f.corners(at);
        m.bytes = words(f, f.mesh(at), 8 * m.verts + 20 * m.tris);
        for (uint32_t v = 0; v < m.verts; ++v)
            if (uint32_t &w = m.bytes[2 * v + 1]; w >> 16 & 2) w += kFirstSeam << 24;
        for (uint32_t t = 0; t < m.tris; ++t) {
            uint32_t &w = m.bytes[2 * m.verts + 5 * t + 3];
            const uint32_t *corner = &m.bytes[2 * m.verts + 5 * t];
            for (int k = 0; k < 3; ++k)
                if ((*corner >> (8 * k) & 0xFF) >= m.verts) return false;
            if ((w & 0xFFFF) >= a.pictures) return false;
            w += kFirstPicture;
            if (uint32_t &gray = m.bytes[2 * m.verts + 5 * t + 2]; gray >> 16 == kDimGray)
                gray = kEverydayGray << 16 | (gray & 0xFFFF);
        }
    }
    if (p.pieces[HER_BODY].verts != a.verts) return false;
    for (uint32_t i = 0; i < a.pictures; ++i) {
        const uint32_t at = f.word(0x3C + 4 * f.parts() + 4 * i);
        const uint32_t bits = f.get<uint8_t>(at + 0x15);
        if ((bits != 4 && bits != 16) || (bits == 4 && f.get<uint8_t>(at + 0x14) >= a.color_sets)) return false;
        p.pictures.push_back(words(f, at, 24 + f.half(at + 0x10) * f.half(at + 0x12) * bits / 8));
    }
    for (uint32_t i = 0; i < a.color_sets; ++i)
        p.colors.push_back(words(f, f.word(0x34) + kColorSetStride * i, kColorSetBytes));
    if (!f.ok) return false;
    spare_color_sets(p);
    if (p.colors.size() > kMaxColorSets) return false;

    // The right side: each corner there has a twin on the left.
    const std::vector<Vec> &body = p.pieces[HER_BODY].rest;
    std::vector<bool> chosen(a.verts);
    p.weights.assign(a.verts, {});
    for (size_t n = 0; n < a.pull_count; ++n)
        for (uint32_t i = a.pulls[n].first; i <= a.pulls[n].last && i < a.verts; ++i) {
            p.weights[i][a.pulls[n].bone_a] += a.pulls[n].a, p.weights[i][a.pulls[n].bone_b] += 1 - a.pulls[n].a;
            chosen[i] = true;
        }
    for (uint32_t i = 0; i < a.verts; ++i) {
        if (chosen[i]) continue;
        int twin = -1;
        double nearest = 1e18;
        for (uint32_t k = 0; k < a.verts; ++k) {
            const Vec d = mirrored(body[k]) - body[i];
            if (chosen[k] && dot(d, d) < nearest) nearest = dot(d, d), twin = (int)k;
        }
        if (twin < 0) return false;
        for (int b = 0; b < BONES; ++b)
            p.weights[i][b >= ARM_R ? b - kSide : b >= ARM_L ? b + kSide : b] = p.weights[(size_t)twin][b];
    }
    return p.ready = true;
}

bool read_eliza(File f, const Look &look, Eliza &e) {
    const uint32_t body = f.find(look.parts[HER_BODY]), head = f.find(look.parts[look.face]);
    if (!body || !head || f.half(body + 8) != look.verts || f.half(body + 0x0A) != look.tris) return false;
    e.body = f.corners(body);
    e.head = f.in_t_pose(head).r;
    if (!f.has(f.mesh(body), 8 * look.verts)) return false;
    e.mesh.assign(f.p + f.mesh(body), f.p + f.mesh(body) + 8 * look.verts);
    return e.ready = f.ok;
}

// Reads all of the models from the player's disc, once. The engine only reads a
// file whole, so this takes in all 41 MB and lets go of it again.
bool load_cast() {
    if (g_cast.tried) return g_cast.eliza[0].ready;
    Cast c;
    c.tried = true;
    uint32_t size = 0;
    if (psx_mod_read_disc_file(kArchive, nullptr, 0, &size) && size) {
        std::vector<uint8_t> all(size);
        const auto model = [&](Place p) {
            const bool there = p.size > kFileHeader && p.offset <= size && p.size <= size - p.offset;
            return there ? File{all.data() + p.offset + kFileHeader, p.size - kFileHeader} : File{};
        };
        if (psx_mod_read_disc_file(kArchive, all.data(), size, &size)) {
            for (int i = 0; i < kLookCount; ++i) read_eliza(model(kLooks[i].file), kLooks[i], c.eliza[i]);
            for (int i = SMASHING_PLAYAS_ELIZA + 1; i < SMASHING_PLAYAS_COUNT; ++i)
                psx_mod_counter_add(read_person(model(kActors[i].file), kActors[i], c.people[i])
                                        ? "playas.loaded" : "playas.load_failed", 1);
        }
    }
    g_cast = std::move(c);
    return g_cast.eliza[0].ready;
}

// ---------------------------------------------------------------------------
// In the game's memory. Each loaded model of Eliza that gets drawn has a stage:
// somebody's meshes and pictures, and what was in her model before. It all lives
// in guest memory, so a save state holds it together with the model.

struct Kept {  // of one part of hers
    uint32_t part, counts, shapes, pictures, mesh;
};
struct Stage {
    uint32_t model;
    uint32_t who, look;
    uint32_t swaps;                       // her list of blinks, by picture
    uint32_t color_set[kMaxColorSets];    // which of hers are borrowed
    uint32_t color_place[kMaxColorSets];
    Kept kept[kMaxPieces];
    Kept club;
};
constexpr uint32_t kStageMeshes = (sizeof(Stage) + 15) & ~15u;
constexpr int kStages = 4;
constexpr uint32_t kSwapsBytes = 64;
constexpr uint32_t kClubVerts = 32, kClubTris = 64;  // room for it

uint32_t g_stages = 0, g_stage_bytes = 0;  // emulation thread only
// Where things are on a stage. The first five are the same whoever is on it.
constexpr uint32_t kSwapsAt = kStageMeshes;
constexpr uint32_t kTableAt = kSwapsAt + kSwapsBytes;
constexpr uint32_t kColorsAt = kTableAt + 4 * (kFirstPicture + kMaxPictures);
constexpr uint32_t kClubAt = kColorsAt + kMaxColorSets * kColorSetBytes;
constexpr uint32_t kBodyAt = kClubAt + 8 * kClubVerts + 20 * kClubTris;
struct Layout {
    uint32_t mesh[kMaxPieces], pictures, bytes;
};
Layout layout(int who) {
    const Person &p = g_cast.people[who];
    Layout l{};
    uint32_t at = kBodyAt;
    // The body comes first, so that it is found without knowing whose it is.
    for (const int i : {HER_BODY, HER_GLASSES, HER_HEAD, HER_LENS, HER_BRAIDS})
        l.mesh[i] = at, at += (uint32_t)p.pieces[i].bytes.size() * 4;
    l.pictures = at;
    for (const auto &picture : p.pictures) at += (uint32_t)picture.size() * 4;
    l.bytes = (at + 15) & ~15u;
    return l;
}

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
    for (int i = 0; i < SMASHING_PLAYAS_COUNT; ++i)
        if (g_cast.people[i].ready) g_stage_bytes = std::max(g_stage_bytes, layout(i).bytes);
    // Pictures go to video memory by DMA, so this has to be memory it can reach.
    if (g_stage_bytes) g_stages = psx_mod_alloc_gpu_dma_memory(g_stage_bytes * kStages, 16);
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
        const uint32_t who = rd32(at + offsetof(Stage, who));
        if (who >= SMASHING_PLAYAS_COUNT || !g_cast.people[who].ready ||
            rd32(at + offsetof(Stage, look)) >= (uint32_t)kLookCount) continue;
        const uint32_t body = rd32(at + offsetof(Stage, kept) + sizeof(Kept) * HER_BODY);
        if (in_ram(body, 0x50) && rd32(body + 0x44) == at + kBodyAt) return at;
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

// Takes a picture out of video memory. The game puts it back when it draws it.
void free_picture(CPUState *cpu, uint32_t picture) {
    const uint8_t flags = psx_mod_read_byte(picture + 0x17);
    if (!(flags & 2)) return;
    psx_mod_call_guest(cpu, kFnFreePicture, cpu->gpr[31], psx_mod_read_half(picture + 6), 0, 0, 0);
    psx_mod_write_byte(picture + 0x17, flags & ~2);
}

Kept keep(uint32_t part) {
    return {part, rd32(part + 8), rd32(part + 0x14), rd32(part + 0x18), rd32(part + 0x44)};
}

// Which of the bodies she has this model is, or -1.
int look_of(uint32_t model) {
    for (int i = 0; i < kLookCount; ++i) {
        const Look &look = kLooks[i];
        const Eliza &eliza = g_cast.eliza[i];
        const uint32_t body = eliza.ready ? find_part(model, look.parts[HER_BODY]) : 0;
        if (!body || rd32(body + 8) != (look.verts | look.tris << 16)) continue;
        const uint32_t mesh = rd32(body + 0x44);
        if (!in_ram(mesh, 8 * look.verts + 20 * look.tris)) continue;
        bool same = true;
        for (uint32_t w = 0; same && w < 2 * look.verts; ++w) {
            uint32_t want;
            std::memcpy(&want, &eliza.mesh[4 * w], 4);
            same = rd32(mesh + 4 * w) == want;
        }
        if (same) return i;
    }
    return -1;
}

bool put_on_stage(CPUState *cpu, uint32_t model, int who) {
    const Person &person = g_cast.people[who];
    const int which = person.ready ? look_of(model) : -1;
    if (which < 0) return false;
    const Look &look = kLooks[which];

    Stage s{};
    s.model = model, s.who = (uint32_t)who, s.look = (uint32_t)which;
    bool uses[256] = {};
    for (int i = 0; i < kMaxPieces; ++i) {
        if (!look.parts[i]) continue;
        const uint32_t part = find_part(model, look.parts[i]);
        if (!part) return false;
        const Kept k = s.kept[i] = keep(part);
        const uint32_t verts = k.counts & 0xFFFF, tris = k.counts >> 16;
        if (!k.mesh && !k.counts) continue;  // a helper point
        if (!in_ram(k.mesh, 8 * verts + 20 * tris)) return false;
        for (uint32_t t = 0; t < tris; ++t) uses[rd32(k.mesh + 8 * verts + 20 * t + 12) & 0xFF] = true;
    }
    if (look.club) {
        const uint32_t part = find_part(model, look.club);
        if (!part) return false;
        s.club = keep(part);
        const uint32_t verts = s.club.counts & 0xFFFF, tris = s.club.counts >> 16;
        if (!verts || verts > kClubVerts || tris > kClubTris || !in_ram(s.club.mesh, 8 * verts + 20 * tris))
            return false;
    }
    // The colors of the parts that are replaced are free to borrow. Her 4-bit
    // pictures and her color sets are in the same order, one for one.
    const uint32_t table = s.kept[HER_BODY].pictures, pictures = rd32(model + 8);
    size_t borrowed = 0;
    uint32_t set = 0;
    for (uint32_t i = 0; i < pictures && i < kFirstPicture; ++i) {
        const uint32_t picture = rd32(table + 4 * i);
        if (!in_ram(picture, 24)) return false;
        if (psx_mod_read_byte(picture + 0x15) != 4) continue;
        if (uses[i] && borrowed < person.colors.size()) {
            s.color_set[borrowed] = set;
            s.color_place[borrowed++] = psx_mod_read_byte(picture + 0x14);
        }
        ++set;
    }
    if (borrowed != person.colors.size() || set != rd32(model + 0x0C)) return false;

    const uint32_t at = free_stage(model);
    if (!at) return false;
    const Layout l = layout(who);
    const auto put = [](uint32_t to, const std::vector<uint32_t> &from) {
        for (size_t i = 0; i < from.size(); ++i) psx_mod_write_word(to + 4 * (uint32_t)i, from[i]);
    };
    // What her moves swap for blinks stays as it is, and none of ours are swapped.
    const uint32_t moves = rd32(model + 0x18);
    if (!in_ram(moves, 0x14)) return false;
    s.swaps = rd32(moves + 8);
    for (uint32_t i = 0; i < kSwapsBytes; ++i)
        psx_mod_write_byte(at + kSwapsAt + i,
                           i < pictures && i < kFirstPicture ? psx_mod_read_byte(s.swaps + i) : 0xFF);
    // Video memory is short in some levels, so hers make way for ours.
    for (uint32_t i = 0; i < kFirstPicture; ++i) {
        const uint32_t picture = i < pictures ? rd32(table + 4 * i) : 0;
        psx_mod_write_word(at + kTableAt + 4 * i, picture);
        if (picture && uses[i]) free_picture(cpu, picture);
    }
    uint32_t picture = at + l.pictures;
    for (uint32_t i = 0; i < person.pictures.size(); ++i) {
        const std::vector<uint32_t> &from = person.pictures[i];
        put(picture, from);
        if (psx_mod_read_byte(picture + 0x15) == 4)
            psx_mod_write_byte(picture + 0x14, (uint8_t)s.color_place[psx_mod_read_byte(picture + 0x14)]);
        psx_mod_write_word(at + kTableAt + 4 * (kFirstPicture + i), picture);
        picture += 4 * (uint32_t)from.size();
    }
    for (int i = 0; i < kMaxPieces; ++i) put(at + l.mesh[i], person.pieces[i].bytes);
    for (uint32_t i = 0; i < person.colors.size(); ++i) {
        put(at + kColorsAt + kColorSetBytes * i, person.colors[i]);
        set_colors(cpu, s.color_place[i] << 4, at + kColorsAt + kColorSetBytes * i);
    }
    uint32_t w[sizeof s / 4];
    std::memcpy(w, &s, sizeof s);
    for (uint32_t i = 0; i < sizeof s / 4; ++i) psx_mod_write_word(at + 4 * i, w[i]);

    psx_mod_write_word(moves + 8, at + kSwapsAt);
    for (int i = 0; i < kMaxPieces; ++i) {
        const uint32_t part = s.kept[i].part;
        if (!part) continue;
        const Mesh &m = person.pieces[i];
        if (!m.verts) {
            psx_mod_write_word(part + 0x44, 0);
            continue;
        }
        psx_mod_write_word(part + 8, m.verts | m.tris << 16);
        psx_mod_write_word(part + 0x14, 0);
        psx_mod_write_word(part + 0x18, at + kTableAt);
        psx_mod_write_word(part + 0x44, at + l.mesh[i]);
    }
    if (s.club.part) psx_mod_write_word(s.club.part + 0x44, at + kClubAt);
    psx_mod_counter_add("playas.on", 1);
    return true;
}

void take_off_stage(CPUState *cpu, uint32_t at) {
    const Stage s = read_stage(at);
    const auto give_back = [](const Kept &k) {
        if (!k.part) return;
        psx_mod_write_word(k.part + 8, k.counts);
        psx_mod_write_word(k.part + 0x14, k.shapes);
        psx_mod_write_word(k.part + 0x18, k.pictures);
        psx_mod_write_word(k.part + 0x44, k.mesh);
    };
    for (const Kept &k : s.kept) give_back(k);
    give_back(s.club);
    psx_mod_write_word(rd32(s.model + 0x18) + 8, s.swaps);
    const Person &person = g_cast.people[s.who];
    for (uint32_t i = 0; i < person.pictures.size(); ++i)
        free_picture(cpu, rd32(at + kTableAt + 4 * (kFirstPicture + i)));
    const uint32_t colors = rd32(s.model + 0x34);
    for (size_t i = 0; i < person.colors.size(); ++i)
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
std::vector<Vec> eliza_now(uint32_t model, const Kept &body, const Pose &pose) {
    std::vector<Vec> out(body.counts & 0xFFFF);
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
    for (uint32_t i = 0; i < out.size(); ++i) {
        Vec v = {(double)rds16(body.mesh + 8 * i), (double)rds16(body.mesh + 8 * i + 2),
                 (double)rds16(body.mesh + 8 * i + 4)};
        if (shape) {
            const uint32_t d = rd32(shape + 4 * i);
            v = v + Vec{(double)((int32_t)d >> 21), (double)((int32_t)(d << 11) >> 22),
                        (double)((int32_t)(d << 21) >> 21)};
        }
        out[i] = pose * v;
    }
    return out;
}

// How far apart her palms are when both hold the club, and when one has let go.
constexpr double kTogether = 45, kApart = 100;

// Which way the club goes: hers to ours.
struct Club {
    Vec head;        // its far end now, in: hers
    Pose moved;      // out
};

// Puts the hand's palm somewhere, and bends the elbow to match.
void reach(const Actor &a, int arm, Vec palm, Vec to, Rot *turn, Vec *at) {
    const int fore = arm + 1, hand = arm + 2;
    const double upper = length(joint(a, fore) - joint(a, arm)), lower = length(joint(a, hand) - joint(a, fore));
    Vec wrist = to - turn[hand] * (palm - joint(a, hand));
    const Vec line = wrist - at[arm];
    const double far = std::clamp(length(line), std::fabs(upper - lower) + 1, upper + lower - 1);
    const Vec along = unit(line);
    wrist = at[arm] + far * along;
    // The elbow stays on the side where it was.
    const Vec was = at[fore] - at[arm];
    const Vec side = unit(was - dot(was, along) * along);
    const double in = (upper * upper - lower * lower + far * far) / (2 * far);
    const Vec elbow = at[arm] + in * along + std::sqrt(std::max(0.0, upper * upper - in * in)) * side;
    turn[arm] = turn_between(was, elbow - at[arm]) * turn[arm];
    turn[fore] = turn_between(at[hand] - at[fore], wrist - elbow) * turn[fore];
    at[fore] = elbow, at[hand] = wrist;
}

// Somebody's bones for Eliza's body: how each has moved from the T-pose.
void pose_bones(const Actor &a, const Look &look, const Eliza &rest, const std::vector<Vec> &eliza,
                const Rot &head, Pose *bones, Club *club) {
    Pose hers[BONES];
    for (int b = 0; b < BONES; ++b)
        if (b != HEAD)
            hers[b] = best_fit(rest.body.data(), eliza.data(), look.groups[b].at, look.groups[b].count);
    hers[HEAD].r = head * transpose(rest.head);

    Rot turn[BONES];
    for (int b = 0; b < BONES; ++b) turn[b] = hers[b].r;
    if (look.slouches && a.upright > 0) {
        // Only the back straightens. Her head and arms point the way they did.
        const Vec up = turn[CHEST] * Vec{0, 1, 0};
        Vec ahead = turn[PELVIS] * Vec{0, 0, 1};
        ahead = unit({ahead.x, 0, ahead.z});
        const double lean = std::atan2(dot(up, ahead), up.y);
        if (lean > 0) {
            const Vec now = std::cos(lean) * Vec{0, 1, 0} + std::sin(lean) * ahead;
            const double left = (1 - a.upright) * lean;
            turn[CHEST] = turn_between(now, std::cos(left) * Vec{0, 1, 0} + std::sin(left) * ahead) * turn[CHEST];
        }
    }
    for (int side = 0; side < 2; ++side) {
        const double out = side ? -1 : 1;
        const int arm = ARM_L + side * kSide;
        const Vec along = transpose(turn[CHEST]) * (turn[arm] * Vec{out, 0, 0});
        const double angle = out * a.arms_out * smooth(-along.y);
        const double c = std::cos(angle), s = std::sin(angle);
        const Rot swing = turn[CHEST] * Rot{{c, -s, 0, s, c, 0, 0, 0, 1}} * transpose(turn[CHEST]);
        for (int b = arm; b < arm + 3; ++b) turn[b] = swing * turn[b];
    }

    Vec at[BONES];
    at[PELVIS] = joint(a, PELVIS) + (hers[PELVIS] * look.hip) - look.hip;
    for (int b = CHEST; b < BONES; ++b)
        at[b] = at[parent(b)] + turn[parent(b)] * (joint(a, b) - joint(a, parent(b)));
    const double foot = std::min((hers[FOOT_L] * look.ankle).y, (hers[FOOT_R] * mirrored(look.ankle)).y);
    const double lift = foot - look.stands - (std::min(at[FOOT_L].y, at[FOOT_R].y) - a.sole);
    for (Vec &v : at) v.y += lift;

    if (club) {
        // Her palms, and ours in the same place on the hand.
        Vec her_palm[2], palm[2], now[2];
        for (int side = 0; side < 2; ++side) {
            const int hand = HAND_L + side * kSide;
            Vec middle;
            for (int i = 0; i < look.groups[hand].count; ++i) middle = middle + rest.body[look.groups[hand].at[i]];
            middle = (1.0 / look.groups[hand].count) * middle;
            her_palm[side] = hers[hand] * middle;
            palm[side] = joint(a, hand) + Vec{side ? -20.0 : 20.0, 0, 0};
            now[side] = at[hand] + turn[hand] * (palm[side] - joint(a, hand));
        }
        // 1 while she holds the club with both hands.
        const double held = smooth((kApart - length(her_palm[0] - her_palm[1])) / (kApart - kTogether));
        const Vec further = turn[PELVIS] * Vec{0, 0, a.reach};
        const Vec grip = her_palm[1];
        if (held > 0)
            for (int side = 0; side < 2; ++side) {
                now[side] = mix(now[side], her_palm[side] + further, held);
                reach(a, ARM_L + side * kSide, palm[side], now[side], turn, at);
                const int hand = HAND_L + side * kSide;
                now[side] = at[hand] + turn[hand] * (palm[side] - joint(a, hand));
            }
        const Rot with_hand = turn[HAND_R] * transpose(hers[HAND_R].r);
        const Vec was = club->head - grip;
        const Rot aim = turn_between(with_hand * was, mix(with_hand * was, club->head - now[1], held)) * with_hand;
        club->moved = {aim, now[1] - aim * grip};
    }
    for (int b = 0; b < BONES; ++b) bones[b] = {turn[b], at[b] - turn[b] * joint(a, b)};
}

uint32_t s16_pair(double low, double high) {
    const auto fit = [](double v) {
        return (uint32_t)(uint16_t)(int16_t)std::lround(std::clamp(v, -32768.0, 32767.0));
    };
    return fit(low) | fit(high) << 16;
}

// Writes a mesh with its corners moved, and the way its triangles face.
void write_mesh(uint32_t to, std::vector<uint32_t> bytes, const std::vector<Vec> &now, uint32_t tris) {
    const size_t verts = now.size();
    for (size_t i = 0; i < verts; ++i) {
        bytes[2 * i] = s16_pair(now[i].x, now[i].y);
        bytes[2 * i + 1] = (bytes[2 * i + 1] & 0xFFFF0000u) | s16_pair(now[i].z, 0);
    }
    for (uint32_t t = 0; t < tris; ++t) {
        uint32_t *tri = &bytes[2 * verts + 5 * t];
        const Vec a = now[tri[0] & 0xFF];
        const Vec n = cross(now[tri[0] >> 8 & 0xFF] - a, now[tri[0] >> 16 & 0xFF] - a);
        const double size = length(n);
        if (size < 1e-3) continue;
        const Vec facing = (4095 / size) * n;
        tri[1] = s16_pair(facing.x, facing.y);
        tri[2] = (tri[2] & 0xFFFF0000u) | s16_pair(facing.z, 0);
    }
    psx_mod_write_gpu_draw_memory(to, bytes.data(), (uint32_t)bytes.size() * 4);
}

void write_piece(uint32_t to, int who, int piece, const Pose &part, const Pose *bones) {
    const Actor &a = kActors[who];
    const Person &p = g_cast.people[who];
    const Mesh &m = p.pieces[piece];
    std::vector<Vec> now(m.verts);
    const Pose back = inverse(part);
    for (uint32_t i = 0; i < m.verts; ++i) {
        Vec v;
        if (piece == HER_BODY) {
            for (int b = 0; b < BONES; ++b)
                if (const double w = p.weights[i][b]) v = v + w * (bones[b] * m.rest[i]);
        } else {
            v = bones[HEAD] * m.rest[i];
            if (piece == a.hair) {
                const double hangs = a.hair_hangs * smooth((a.hair_top - m.rest[i].y) / (a.hair_top - a.hair_end));
                v = mix(v, bones[CHEST] * m.rest[i], hangs);
            }
        }
        now[i] = back * v;
    }
    write_mesh(to, m.bytes, now, m.tris);
}

void strike_pose(uint32_t at) {
    const Stage s = read_stage(at);
    const Look &look = kLooks[s.look];
    const uint32_t root = rd32(s.model + 0x10);
    if (!in_ram(root, 0x50)) return;
    Pose parts[kMaxPieces], club_part;
    for (int i = 0; i < kMaxPieces; ++i)
        if (s.kept[i].part && !find_pose(root, {}, s.kept[i].part, 0, parts[i])) return;
    if (s.club.part && !find_pose(root, {}, s.club.part, 0, club_part)) return;
    const std::vector<Vec> eliza = eliza_now(s.model, s.kept[HER_BODY], parts[HER_BODY]);

    // The club: its far end is the corner furthest from her right hand.
    Club club;
    std::vector<uint32_t> club_mesh;
    std::vector<Vec> club_corners;
    if (s.club.part) {
        const uint32_t verts = s.club.counts & 0xFFFF, tris = s.club.counts >> 16;
        club_mesh.resize(2 * verts + 5 * tris);
        for (uint32_t i = 0; i < club_mesh.size(); ++i) club_mesh[i] = rd32(s.club.mesh + 4 * i);
        const Vec hand = eliza[look.groups[HAND_R].at[0]];
        double furthest = -1;
        for (uint32_t i = 0; i < verts; ++i) {
            const Vec v = club_part * Vec{(double)(int16_t)club_mesh[2 * i], (double)(int16_t)(club_mesh[2 * i] >> 16),
                                          (double)(int16_t)club_mesh[2 * i + 1]};
            club_corners.push_back(v);
            if (length(v - hand) > furthest) furthest = length(v - hand), club.head = v;
        }
    }
    Pose bones[BONES];
    pose_bones(kActors[s.who], look, g_cast.eliza[s.look], eliza, parts[look.face].r, bones,
               s.club.part ? &club : nullptr);
    const Layout l = layout((int)s.who);
    for (int i = 0; i < kMaxPieces; ++i)
        if (g_cast.people[s.who].pieces[i].verts && s.kept[i].part)
            write_piece(at + l.mesh[i], (int)s.who, i, parts[i], bones);
    if (s.club.part) {
        const Pose move = inverse(club_part) * club.moved;
        for (Vec &v : club_corners) v = move * v;
        write_mesh(at + kClubAt, std::move(club_mesh), club_corners, s.club.counts >> 16);
    }
}

// ---------------------------------------------------------------------------

const char *const kValues[SMASHING_PLAYAS_COUNT] = {"eliza", "nigel", "marianne", "debbie"};
std::atomic<int> g_enabled{0};
std::atomic<int> g_who{SMASHING_PLAYAS_ELIZA};

void on_draw_model(CPUState *cpu, uint32_t) {
    const int who = g_who.load(std::memory_order_relaxed);
    if (who == SMASHING_PLAYAS_ELIZA && !g_stages) return;
    const uint32_t model = cpu->gpr[4];
    if (!in_ram(model, 0x40)) return;
    if (who != SMASHING_PLAYAS_ELIZA && (!load_cast() || !make_stages())) return;
    uint32_t stage = stage_of(model);
    if (stage && (int)rd32(stage + offsetof(Stage, who)) != who) {
        take_off_stage(cpu, stage);
        stage = 0;
    }
    if (who == SMASHING_PLAYAS_ELIZA) return;
    if (!stage && put_on_stage(cpu, model, who)) stage = stage_of(model);
    if (stage) strike_pose(stage);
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
    // Read the disc now rather than in the middle of the game. Choosing somebody
    // later, in the game's menu, reads it then.
    if (who == SMASHING_PLAYAS_ELIZA) return;
    if (load_cast()) make_stages();
    if (who == SMASHING_PLAYAS_NIGEL) smashing_playas_voice_prepare();
}

void on_session_reset() {
    g_enabled.store(0, std::memory_order_relaxed);
    g_who.store(SMASHING_PLAYAS_ELIZA, std::memory_order_relaxed);
    g_stages = g_stage_bytes = 0;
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
