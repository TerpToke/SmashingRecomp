// smashing_smooth60.h -- Smooth 60 (experimental), see smashing_smooth60.cpp.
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
    uint32_t smooth;                    // mode: 1 in-betweens, 0 capture only
    uint32_t nodes_matched;             // nodes paired with the previous frame
    uint32_t nodes_ambiguous;
    uint32_t precise;                   // PGXP geometry correction on: sub-pixel corners           // identity not unique: left unpaired
    uint32_t interpolated, held;        // 3D packets moved to the midpoint / kept
    uint32_t verify_fail, verify_mirror, verify_direct;
    uint32_t unsupported;               // packets the replay cannot draw
    uint32_t inherited_e1;              // textured sprites before any E1 in the OT
    uint32_t stored_form;               // 0 unknown, 1 SX/SY, 2 512-SX/240-SY
    uint32_t unsupported_op;            // first unsupported GP0 op | 0x100
    int32_t copy[8];                    // last VRAM copy: src x,y dst x,y w,h, frame offset x,y
    int32_t lens[3];                    // GTE H, OFX, OFY at the last node
    SmashingSmooth60Diag diag;
    // Running totals.
    uint32_t jobs_built, jobs_refused, cuts, ring_full, snapshot_refused;
    uint32_t rendered, render_failed, shown, not_ready, region_miss;
    uint32_t last_display, last_region;  // (y << 16) | x, for region misses
} SmashingSmooth60Stats;

// Returns 1 and fills out when the Smooth 60 mod is active and has captured
// at least one frame; 0 otherwise.
int smashing_smooth60_stats(SmashingSmooth60Stats *out);
