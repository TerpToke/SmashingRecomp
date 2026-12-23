// smashing_levelselect.cpp -- Level select (mod "Level select", Extras, on by
// default). F10 > Level select lists all 46 of the game's levels by country;
// pressing one sends the game there.
//
// It goes through the game's own path, the one its doors, maps and briefings
// use. Read from the SLUS-01128 main program:
//
//   0x8008DA88 (-32232(gp))  pointer to the level state (0x800CB29C)
//     +0x01  level ID now loaded
//     +0x18  bits 0-1: a level change is pending (1) or running
//     +0x1C  entry point for the pending change
//     +0x1D  level ID for the pending change
//   0x8001B7C0  go_to_level(id, entry): sets +0x18 to pending, +0x1D = id,
//               +0x1C = entry. Called by every level exit in the game.
//               The entry is the camera (level part) the level opens on; it
//               does not move the player, whose place is in the level data.
//   0x8001D2D0  once per game frame from the main loop (0x80010EA4): if a
//               change is pending, 0x8001CCB4 loads the level in +0x1D.
//   0x8006176C  the level table, 20 bytes per ID, 46 IDs; the name of each
//               level's data (BAMA, GEYA, TITL, ...) hangs off word 2.
//
// At the entry of 0x8001D2D0, when a jump is queued and no change is already
// under way, the hook calls go_to_level(id, entry) as a guest call; the game's
// own frame code then does the whole load the same frame.
//
// The entry is the one the game's own way in passes. That is 1 for every level
// but the Sphinx's throne room (24, JING): both doors that lead there, in JINE
// and JINF, pass 2. Donnie starts by the side door, which only camera 2 shows;
// camera 1 looks at the throne and leaves the player out of the picture.
// Checked against every door in all 46 level files and every go_to_level call
// in the main program and overlays (docs/research/levels.md).
//
// First it puts the lens back, as the game does. The Comvee (level 44) is
// drawn with a wide lens, H = 192; everything else uses 440. Loading a level
// doesn't set the lens: the Comvee's own exit (0x801F7604 in MENU.BIN) calls
// set_lens(440) right before go_to_level. Without that, a jump out of the
// Comvee draws the next level's 3D at 44% size, bunched up around the middle
// of a full-size backdrop. Levels run by MENU.BIN, the Comvee included, set
// their own lens when they start, so resetting it is right for every target.
//
//   0x8001AFC0  set_lens(h): keeps h at 0x800C94E0, then SetGeomScreen(h)
//
// Both calls are the game's own code. Level 36, the old forest crossroads, also
// needs the fix in smashing_crossroads.cpp, or it crashes while it loads.
#include "smashing_levelselect.h"

#include "smashing_crossroads.h"

#include "cpu_state.h"
#include "mod_plugins.h"

#include <atomic>
#include <cstdint>

const SmashingLevelEntry smashing_level_entries[SMASHING_LEVEL_COUNT] = {
    {4, "title.level.04", "Level select/Canada", "Wild Things",
     "Level 4 (DANA)."},
    {27, "title.level.27", "Level select/Canada", "Raven Lunatics",
     "Level 27 (RAVA)."},
    {31, "title.level.31", "Level select/Tasmania", "In a Stalactite Spot",
     "Level 31 (STAA)."},
    {2, "title.level.02", "Level select/Tasmania", "Cover Your Tracks, part 1",
     "Level 2 (COVA)."},
    {3, "title.level.03", "Level select/Tasmania", "Cover Your Tracks, part 2",
     "Level 3 (COVB)."},
    {28, "title.level.28", "Level select/Kenya", "Savannah Snarl, part 1",
     "Level 28 (SAVA)."},
    {29, "title.level.29", "Level select/Kenya", "Savannah Snarl, part 2",
     "Level 29 (SAVB)."},
    {30, "title.level.30", "Level select/Kenya", "Savannah Snarl, part 3",
     "Level 30 (SAVC)."},
    {0, "title.level.00", "Level select/Kenya", "Bamboo Baffle, part 1",
     "Level 0 (BAMA)."},
    {1, "title.level.01", "Level select/Kenya", "Bamboo Baffle, part 2",
     "Level 1 (BAMB)."},
    {17, "title.level.17", "Level select/Iceland", "Don't Be Gull-able",
     "Level 17 (GULA)."},
    {5, "title.level.05", "Level select/Iceland", "Geyser Golf, hole 1",
     "Level 5 (GEYA)."},
    {6, "title.level.06", "Level select/Iceland", "Geyser Golf, hole 2",
     "Level 6 (GEYB)."},
    {7, "title.level.07", "Level select/Iceland", "Geyser Golf, hole 3",
     "Level 7 (GEYC)."},
    {8, "title.level.08", "Level select/Iceland", "Geyser Golf, hole 4",
     "Level 8 (GEYD)."},
    {9, "title.level.09", "Level select/Iceland", "Geyser Golf, hole 5",
     "Level 9 (GEYE)."},
    {10, "title.level.10", "Level select/Iceland", "Geyser Golf, hole 6",
     "Level 10 (GEYF)."},
    {11, "title.level.11", "Level select/Iceland", "Geyser Golf, hole 7",
     "Level 11 (GEYG)."},
    {12, "title.level.12", "Level select/Iceland", "Geyser Golf, hole 8",
     "Level 12 (GEYH)."},
    {13, "title.level.13", "Level select/Iceland", "Geyser Golf, hole 9",
     "Level 13 (GEYI)."},
    {26, "title.level.26", "Level select/Egypt", "After the Nile Crocodile",
     "Level 26 (NILA)."},
    {18, "title.level.18", "Level select/Egypt", "Sphinx Jinx, part 1",
     "Level 18 (JINA)."},
    {19, "title.level.19", "Level select/Egypt", "Sphinx Jinx, part 2",
     "Level 19 (JINB)."},
    {20, "title.level.20", "Level select/Egypt", "Sphinx Jinx, part 3",
     "Level 20 (JINC)."},
    {21, "title.level.21", "Level select/Egypt", "Sphinx Jinx, part 4",
     "Level 21 (JIND)."},
    {22, "title.level.22", "Level select/Egypt", "Sphinx Jinx, part 5",
     "Level 22 (JINE)."},
    {23, "title.level.23", "Level select/Egypt", "Sphinx Jinx, part 6",
     "Level 23 (JINF)."},
    {24, "title.level.24", "Level select/Egypt", "Sphinx Jinx, part 7",
     "Level 24 (JING)."},
    {32, "title.level.32", "Level select/Colombia", "Another Vine Mess",
     "Level 32 (VINA)."},
    {16, "title.level.16", "Level select/Colombia", "Grin and Capybara It",
     "Level 16 (GRIA)."},
    {33, "title.level.33", "Level select/Belize", "The Nightwalkers, part 1",
     "Level 33 (WALA)."},
    {34, "title.level.34", "Level select/Belize", "The Nightwalkers, part 2",
     "Level 34 (WALB)."},
    {25, "title.level.25", "Level select/Belize", "Monkey Tales",
     "Level 25 (MONA)."},
    {39, "title.level.39", "Level select/Maps and menus", "Canada map",
     "Level 39 (CAN)."},
    {37, "title.level.37", "Level select/Maps and menus", "Tasmania map",
     "Level 37 (AUS)."},
    {43, "title.level.43", "Level select/Maps and menus", "Kenya map",
     "Level 43 (KEN)."},
    {42, "title.level.42", "Level select/Maps and menus", "Iceland map",
     "Level 42 (ICE)."},
    {41, "title.level.41", "Level select/Maps and menus", "Egypt map",
     "Level 41 (EGY)."},
    {40, "title.level.40", "Level select/Maps and menus", "Colombia map",
     "Level 40 (COL)."},
    {38, "title.level.38", "Level select/Maps and menus", "Belize map",
     "Level 38 (BEL)."},
    {44, "title.level.44", "Level select/Maps and menus", "The Comvee: Game Select",
     "Level 44 (COMV)."},
    {45, "title.level.45", "Level select/Maps and menus", "Title menu",
     "Level 45 (EXT)."},
    {36, "title.level.36", "Level select/Maps and menus", "Forest crossroads",
     "An early way to pick a country, left on the disc with no door to it. Level 36 (MENU)."},
    {35, "title.level.35", "Level select/Maps and menus", "Logos and intro",
     "Level 35 (TITL)."},
    {14, "title.level.14", "Level select/Golf test levels", "Golf test grid",
     "Left on the disc by the developers: a flat grid with a very high camera. You can still hit the ball. Level 14 (GEYX)."},
    {15, "title.level.15", "Level select/Golf test levels", "Prototype golf hole",
     "Left on the disc by the developers: a greybox golf hole with a bunker, a pond and a flag. Level 15 (GEYZ)."},
};

namespace {

constexpr const char *kPluginId = "slus-01128.extras.levelselect";
constexpr uint32_t kLevelStatePtr = 0x8008DA88u;
constexpr uint32_t kFnSetLens = 0x8001AFC0u;
constexpr uint32_t kFnGoToLevel = 0x8001B7C0u;
constexpr uint32_t kFnFrameLevelChange = 0x8001D2D0u;
constexpr int kLevelThroneRoom = 24;  // JING
constexpr uint32_t kLensNormal = 440;  // 0x1B8, the lens set at boot

// The entry the game's own way into this level uses.
constexpr uint32_t entry_for(int level) { return level == kLevelThroneRoom ? 2 : 1; }

std::atomic<int> g_enabled{0};
std::atomic<int> g_pending{-1};
unsigned g_jumps = 0;       // emulation thread only
int g_jumped_to = -1;

void on_frame_level_change(CPUState *cpu, uint32_t) {
    const uint32_t state = psx_mod_read_word(kLevelStatePtr);
    if (!state) return;  // before the game sets up its first level
    int level = g_pending.load(std::memory_order_relaxed);
    if (level < 0) return;
    // A change the game already started finishes first; ours waits a frame.
    if (psx_mod_read_word(state + 0x18) & 3u) return;
    if (!g_pending.compare_exchange_strong(level, -1)) return;  // re-picked meanwhile
    ++g_jumps;
    g_jumped_to = level;
    psx_mod_call_guest(cpu, kFnSetLens, cpu->gpr[31], kLensNormal, 0, 0, 0);
    psx_mod_call_guest(cpu, kFnGoToLevel, cpu->gpr[31], (uint32_t)level,
                       entry_for(level), 0, 0);
}

void on_activate() { g_enabled.store(1, std::memory_order_relaxed); }

void on_session_reset() {
    g_enabled.store(0, std::memory_order_relaxed);
    g_pending.store(-1, std::memory_order_relaxed);
}

void on_savestate() { g_pending.store(-1, std::memory_order_relaxed); }

PSX_MOD_CONSTRUCTOR(smashing_levelselect_register) {
    psx_mod_register_activation_plugin(kPluginId, on_activate);
    psx_mod_register_session_reset_plugin(kPluginId, on_session_reset);
    psx_mod_register_savestate_plugin(kPluginId, on_savestate);
    psx_mod_register_function_entry_plugin(kPluginId, kFnFrameLevelChange,
                                           on_frame_level_change);
}

}  // namespace

int smashing_levelselect_enabled(void) { return g_enabled.load(std::memory_order_relaxed); }
int smashing_levelselect_can_go(int level) {
    if (!smashing_levelselect_enabled() || level < 0 || level >= SMASHING_LEVEL_COUNT)
        return 0;
    return level != SMASHING_LEVEL_CROSSROADS || smashing_crossroads_enabled();
}
int smashing_levelselect_go(int level) {
    if (!smashing_levelselect_can_go(level)) return 0;
    g_pending.store(level, std::memory_order_relaxed);
    return 1;
}
unsigned smashing_levelselect_jumps(int *level) {
    *level = g_jumped_to;
    return g_jumps;
}
