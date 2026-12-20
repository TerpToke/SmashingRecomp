// smashing_levelselect.cpp -- debug level select. Mod "Level select" is
// developer channel: on in local builds, absent from release packages.
// F10 > Level select picks any of the game's 46 levels and sends the game
// there.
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
//               +0x1C = entry. Called by every level exit in the game, with
//               entry 1 for an ordinary start.
//   0x8001D2D0  once per game frame from the main loop (0x80010EA4): if a
//               change is pending, 0x8001CCB4 loads the level in +0x1D.
//   0x8006176C  the level table, 20 bytes per ID, 46 IDs; the name of each
//               level's data (BAMA, GEYA, TITL, ...) hangs off word 2.
//
// At the entry of 0x8001D2D0, when a jump is queued and no change is already
// under way, the hook calls go_to_level(id, 1) as a guest call; the game's
// own frame code then does the whole load the same frame. Nothing here
// writes game RAM.
#include "smashing_levelselect.h"

#include "cpu_state.h"
#include "mod_plugins.h"

#include <atomic>
#include <cstdint>

const char *const smashing_level_names[SMASHING_LEVEL_COUNT] = {
    "0 Kenya: Bamboo Baffle 1 (BAMA)",
    "1 Kenya: Bamboo Baffle 2 (BAMB)",
    "2 Tasmania: Cover Your Tracks 1 (COVA)",
    "3 Tasmania: Cover Your Tracks 2 (COVB)",
    "4 Canada: Wild Things (DANA)",
    "5 Iceland: Geyser Golf hole 1 (GEYA)",
    "6 Iceland: Geyser Golf hole 2 (GEYB)",
    "7 Iceland: Geyser Golf hole 3 (GEYC)",
    "8 Iceland: Geyser Golf hole 4 (GEYD)",
    "9 Iceland: Geyser Golf hole 5 (GEYE)",
    "10 Iceland: Geyser Golf hole 6 (GEYF)",
    "11 Iceland: Geyser Golf hole 7 (GEYG)",
    "12 Iceland: Geyser Golf hole 8 (GEYH)",
    "13 Iceland: Geyser Golf hole 9 (GEYI)",
    "14 Golf test grid: playable, flat, high camera (GEYX)",
    "15 Prototype golf hole: grid green, bunker, pond (GEYZ)",
    "16 Colombia: Grin and Capybara It (GRIA)",
    "17 Iceland: Don't Be Gull-able (GULA)",
    "18 Egypt: Sphinx Jinx 1 (JINA)",
    "19 Egypt: Sphinx Jinx 2 (JINB)",
    "20 Egypt: Sphinx Jinx 3 (JINC)",
    "21 Egypt: Sphinx Jinx 4 (JIND)",
    "22 Egypt: Sphinx Jinx 5 (JINE)",
    "23 Egypt: Sphinx Jinx 6 (JINF)",
    "24 Egypt: Sphinx Jinx 7 (JING)",
    "25 Belize: Monkey Tales (MONA)",
    "26 Egypt: After the Nile Crocodile (NILA)",
    "27 Canada: Raven Lunatics (RAVA)",
    "28 Kenya: Savannah Snarl 1 (SAVA)",
    "29 Kenya: Savannah Snarl 2 (SAVB)",
    "30 Kenya: Savannah Snarl 3 (SAVC)",
    "31 Tasmania: In a Stalactite Spot (STAA)",
    "32 Colombia: Another Vine Mess (VINA)",
    "33 Belize: The Nightwalkers 1 (WALA)",
    "34 Belize: The Nightwalkers 2 (WALB)",
    "35 Boot: logos and intro (TITL)",
    "36 Menu (MENU)",
    "37 Map: Tasmania (AUS)",
    "38 Map: Belize (BEL)",
    "39 Map: Canada (CAN)",
    "40 Map: Colombia (COL)",
    "41 Map: Egypt (EGY)",
    "42 Map: Iceland (ICE)",
    "43 Map: Kenya (KEN)",
    "44 Comvee: Game Select (COMV)",
    "45 Title menu: New Game, Load, Password (EXT)",
};

namespace {

constexpr const char *kPluginId = "slus-01128.debug.levelselect";
constexpr uint32_t kLevelStatePtr = 0x8008DA88u;
constexpr uint32_t kFnGoToLevel = 0x8001B7C0u;
constexpr uint32_t kFnFrameLevelChange = 0x8001D2D0u;
constexpr uint32_t kEntryNormal = 1;

std::atomic<int> g_enabled{0};
std::atomic<int> g_choice{0};
std::atomic<int> g_pending{-1};
std::atomic<int> g_current{-1};

void on_frame_level_change(CPUState *cpu, uint32_t) {
    const uint32_t state = psx_mod_read_word(kLevelStatePtr);
    if (!state) return;  // before the game sets up its first level
    g_current.store((int8_t)psx_mod_read_byte(state + 0x01), std::memory_order_relaxed);
    int level = g_pending.load(std::memory_order_relaxed);
    if (level < 0) return;
    // A change the game already started finishes first; ours waits a frame.
    if (psx_mod_read_word(state + 0x18) & 3u) return;
    if (!g_pending.compare_exchange_strong(level, -1)) return;  // re-picked meanwhile
    psx_mod_call_guest(cpu, kFnGoToLevel, cpu->gpr[31], (uint32_t)level,
                       kEntryNormal, 0, 0);
}

void on_activate() { g_enabled.store(1, std::memory_order_relaxed); }

void on_session_reset() {
    g_enabled.store(0, std::memory_order_relaxed);
    g_pending.store(-1, std::memory_order_relaxed);
    g_current.store(-1, std::memory_order_relaxed);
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
int smashing_levelselect_choice(void) { return g_choice.load(std::memory_order_relaxed); }
void smashing_levelselect_set_choice(int level) {
    if (level >= 0 && level < SMASHING_LEVEL_COUNT)
        g_choice.store(level, std::memory_order_relaxed);
}
int smashing_levelselect_go(void) {
    if (!smashing_levelselect_enabled()) return 0;
    g_pending.store(g_choice.load(std::memory_order_relaxed), std::memory_order_relaxed);
    return 1;
}
int smashing_levelselect_current(void) { return g_current.load(std::memory_order_relaxed); }
