// smashing_smooth60.h -- 60 FPS, see smashing_smooth60.cpp.
#pragma once
#include <stdint.h>

// Counts from the most recent completed game frame (capture) plus running
// totals (in-between frames). Readers get a consistent copy.
// The first tagged packet of a frame that failed the projection check, and
// how many failing packets each alternative explanation fits.
typedef struct SmashingSmooth60Diag {
    uint32_t op, corners;
    int16_t pkt[6];       // packet corners as stored
    int16_t gte[6];       // our projection of the tagged vertices (SX, SY)
    int16_t sxy[6];       // GTE SXY0..2 when the packet was linked
    uint32_t matrix_same, sxy_direct, sxy_mirror, quads;
    uint32_t prev_prim, next_prim, permuted;
} SmashingSmooth60Diag;

// What the native renderer does with the frame's 3D corners, and how the
// in-between placed them (per frame).
typedef struct SmashingSmooth60Native {
    uint32_t geometry, texture_correction, filter;   // renderer settings
    uint32_t corners;              // tagged corners looked up
    uint32_t fallback, dataflow;   // drawn off the packet's integer by PGXP (by tier)
    uint32_t subpixel;             // of those, with a nonzero fraction
    uint32_t anchored, gte_grid;   // in-between corners: native-anchored / GTE grid
    uint32_t grid_off;             // corners whose packet is not frame n's bit-exact RTPS
    uint32_t persp_armed, persp_attempts;  // textured tris drawn perspective-correct
} SmashingSmooth60Native;

// Frame edges (red border hunt): the drawing area the replay clips to, the
// first E5 offset and any change of it, the last fill, and thin primitives
// that lie along the frame's outer edge.
typedef struct SmashingSmooth60Edge {
    int16_t clip[4];       // replay clip, relative to the drawing offset
    int16_t area_ofs[2];   // drawing offset of the environment at flip
    int16_t e5[2];         // first E5 offset in the OT
    uint32_t e5_changes;
    int16_t fill[4];       // last fill: VRAM x, y, w, h
    uint32_t fill_col;
    uint32_t thin;         // thin edge primitives
    uint32_t op, col;      // first thin edge primitive
    int16_t x, y, w, h;
    int8_t semi;
    // The last rectangle drawn over the frame's top-left pixel.
    uint32_t corner_op, corner_page, corner_clut;
    int16_t corner_xy[2], corner_wh[2], corner_uv[2], corner_lim[4];
} SmashingSmooth60Edge;

typedef struct SmashingSmooth60Stats {
    uint32_t frames;           // frames captured since start
    uint32_t objects, nodes, verts, welded;
    uint32_t tags;             // packets tied to (object, node, primitive)
    uint32_t tags_in_ot;       // of those, found in the frame's ordering table
    uint32_t ot_packets;
    uint32_t ot_poly_tagged, ot_poly_untagged;
    uint32_t ot_sprites, ot_lines, ot_env, ot_other;
    uint32_t ot_walk_errors, prim_errors;

    // Host cost of the capture hooks plus the flip work, in microseconds.
    uint32_t hook_us, flip_us;          // this frame
    uint32_t cost_avg_us, cost_max_us;  // since start

    // In-between frames. Per frame: how the newest pair was built.
    uint32_t smooth;                    // 1 in-betweens, 0 switched off for now (capture only)
    uint32_t nodes_matched;             // nodes paired with the previous frame
    uint32_t nodes_ambiguous;           // identity not unique: left unpaired
    uint32_t placed;                    // things the game put at a new place this frame: kept at frame n
    uint32_t turned;                    // things that turned at once this frame: drawn at the new heading
    uint32_t faces_in;                  // faces only the older frame drew, added to the in-between
    uint32_t faces_out;                 // faces only frame n drew, not in view yet in the in-between
    uint32_t interpolated, held;        // 3D packets moved to the midpoint / kept
    uint32_t verify_fail, verify_mirror, verify_direct;
    uint32_t unsupported;               // packets the replay cannot draw
    uint32_t inherited_e1;              // textured sprites before any E1 in the OT
    uint32_t stored_form;               // 0 unknown, 1 SX/SY, 2 512-SX/240-SY
    uint32_t unsupported_op;            // first unsupported GP0 op | 0x100
    int32_t copy[8];                    // last VRAM copy: src x,y dst x,y w,h, frame offset x,y
    int32_t lens[3];                    // GTE H, OFX, OFY at the last node
    SmashingSmooth60Diag diag;
    SmashingSmooth60Native native;
    SmashingSmooth60Edge edge;
    // Running totals.
    uint32_t jobs_built, jobs_refused, cuts, ring_full, snapshot_refused;
    uint32_t rendered, render_failed, shown, not_ready, region_miss;
    uint32_t last_display, last_region;  // (y << 16) | x, for region misses
    // What each native image turned out to be at its present: the older
    // frame of the newest pair, or that pair's newer frame (its in-between
    // is then drawn at the repeated vblank: late_render; pair_missing when
    // that pair did not exist yet).
    uint32_t after_older, after_newer, late_render, pair_missing;
    uint32_t interlaced;   // presents of a 480-line display (never replaced)
    uint32_t before;       // timing: 1 in-between replaces the native present, 0 on the repeat
} SmashingSmooth60Stats;

// Returns 1 and fills out when the 60 FPS mod is active and has captured
// at least one frame; 0 otherwise.
int smashing_smooth60_stats(SmashingSmooth60Stats *out);

// The mod feature the setting is saved under (mods/preloaded). The ids keep the
// feature's first name so choices players already saved still count.
#define SMASHING_SMOOTH60_PACKAGE "slus-01128.enhancement.smooth60"
#define SMASHING_SMOOTH60_FEATURE "smooth60"

int  smashing_smooth60_running(void);          // 1 once the game has drawn 3D objects this session
int  smashing_smooth60_enabled(void);          // 1 while the feature runs this session
// Live switch for a session the feature runs in: 1 shows in-betweens, 0 leaves
// the game's own picture. Starts at 1. Any thread.
int  smashing_smooth60_showing(void);
void smashing_smooth60_set_showing(int on);
// Debug tools (F10 > Debug tools), this session only. Any thread.
int  smashing_smooth60_point(void);            // debug: 0 halfway, 1 older frame, 2 newer frame
void smashing_smooth60_set_point(int point);
int  smashing_smooth60_timing(void);           // 0 in-between first, 1 game frame first
void smashing_smooth60_set_timing(int timing);
