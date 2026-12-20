// smashing_smooth60.h -- Smooth 60 (experimental), see smashing_smooth60.cpp.
#pragma once
#include <stdint.h>

// Counts from the most recent completed game frame. Everything is captured on
// the emulation thread; readers get a consistent copy.
typedef struct SmashingSmooth60Stats {
    uint32_t frames;           // frames captured since start
    uint32_t objects, nodes, verts, welded;
    uint32_t tags;             // packets tied to (object, node, primitive)
    uint32_t tags_in_ot;       // of those, found in the frame's ordering table
    uint32_t ot_packets;
    uint32_t ot_poly_tagged, ot_poly_untagged;
    uint32_t ot_sprites, ot_lines, ot_env, ot_other;
    uint32_t ot_walk_errors, prim_errors;
} SmashingSmooth60Stats;

// Returns 1 and fills out when the Smooth 60 mod is active and has captured
// at least one frame; 0 otherwise.
int smashing_smooth60_stats(SmashingSmooth60Stats *out);
