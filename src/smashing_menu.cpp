// smashing_menu.cpp -- Smashing's in-game menu (F10 / Ctrl+L / Select+L3).
//
// 1. Use recomp-ui's full menu. psxrecomp makes recomp-ui the in-game menu by
//    default, but in that default role recomp-ui attaches only to multi-disc
//    titles (psx_menu_provider.cpp, p_attach); a single-disc title like this
//    one would be left with the small framebuffer menu (fullscreen, window
//    size, volume, resume). Registering the provider ourselves is the route
//    psx_menu_host.h and recomp-ui's docs/RUNTIME_UI.md give for a title that
//    wants the full menu.
// 2. Add our own rows (recomp-ui title rows, RECOMP_UI_PSX_MENU_HAS_TITLE_ROWS)
//    and lay out the whole menu (RECOMP_UI_PSX_MENU_HAS_LAYOUT, kLayout below),
//    with the section names, option names and order of the launcher's Settings
//    page (its kPsxRows in recomp-ui's launcher_psx_settings.inc):
//      Game          resume, restart, launcher, quit
//      Level select  a folder per country (smashing_levelselect.cpp)
//      Mods          play as (smashing_playas.cpp), home between countries (the
//                    Forest crossroads mod)
//      Display       window, menu size, 60 FPS, VSync, performance overlay
//      Graphics      resolution, PGXP, filters, CRT, renderer, GPU
//      Audio         volume, then music, effects and voices (smashing_sound.cpp)
//      System        pause in menu, Discord status
//      Advanced      controller port, render and present threads
//      Debug tools   60 FPS panel, timing switches and the frame recorder
//                    (smashing_gfxdebug.cpp)
//    The overlay draws through the title HUD hooks in the same recomp-ui
//    change (RECOMP_UI_PSX_MENU_HAS_TITLE_HUD). Without the layout support the
//    rows still show, in recomp-ui's own order.
//
// 3. Put the rows a player may want before the game starts on the launcher's
//    Settings pages too (kLauncherRows, recomp_ui_psx_launcher_rows.h): the
//    same items, so the same names, words and saved values.
//
// All must happen before the game window opens; static initializers do it.
// Compiles to nothing when recomp-ui is missing, and on SDL2, where the
// provider cannot read keys and the framebuffer menu must stay in charge.
#if defined(__has_include)
#if __has_include("psx_menu_host.h") && __has_include("recomp_ui_psx_menu.h")
#define SMASHING_HAS_MENU_PROVIDER 1
#endif
#endif

#if defined(SMASHING_HAS_MENU_PROVIDER) && defined(PSX_SDL3)
#include "psx_menu_host.h"
#include "recomp_runtime_ui.h"
#include "recomp_ui_psx_menu.h"
#if __has_include("recomp_ui_psx_launcher_rows.h")
#include "recomp_ui_psx_launcher_rows.h"
#endif
#include "smashing_crossroads.h"
#include "smashing_gfxdebug.h"
#include "smashing_gpu.h"
#include "smashing_levelselect.h"
#include "smashing_overlay.h"
#include "smashing_playas.h"
#include "smashing_settings.h"
#include "smashing_smooth60.h"
#include "smashing_sound.h"

#include <atomic>
#include <cstring>

// The mod runtime's saved choice for a feature (psxrecomp mod_plugins.h).
extern "C" int psx_mod_feature_selected(const char *package_id, const char *feature_id);

namespace {

const PsxMenuHost *g_host = nullptr;  // set when the menu attaches
std::atomic<int> g_fps60{0};          // the player's 60 FPS choice, as saved

#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_ROWS)
enum { ROW_60FPS, ROW_GPU, ROW_OVERLAY, ROW_DISCORD, ROW_PLAYAS, ROW_HOME, ROW_PANEL, ROW_S60_TIMING, ROW_S60_POINT, ROW_RECORD,
       ROW_MUSIC, ROW_EFFECTS, ROW_VOICES,
       ROW_FIXED_COUNT };
const char *const kOverlayChoices[] = {"Off", "Compact", "Full"};
const char *const kGpuChoices[] = {"Auto", "Dedicated", "Integrated"};
const char *const kHomeChoices[SMASHING_HOME_COUNT] = {"Comvee only", "Comvee first", "Crossroads first"};
const char *const kPlayAsChoices[SMASHING_PLAYAS_COUNT] = {"Eliza", "Nigel", "Marianne", "Debbie"};
const char *const kS60TimingChoices[] = {"In-between first", "Game frame first"};
const char *const kS60PointChoices[] = {"Halfway", "Older frame", "Newer frame"};
const RecompRuntimeUiItem kRows[] = {
    {"title.fps60", "Display", "60 FPS",
     "Smoother 3D: an in-between picture on every other refresh, while the "
     "game keeps its own 30 FPS timing. Switches at once if 60 FPS was on "
     "when Smashing started; otherwise it begins the next time you start.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"title.gpu", "Graphics", "GPU",
     "Which graphics chip draws the game on a PC that has two. Auto uses the "
     "dedicated GPU, unless you picked one for Smashing in Windows' graphics "
     "settings. Takes effect the next time Smashing starts. The performance "
     "overlay's Full view names the GPU in use.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kGpuChoices, 3, nullptr},
    {"title.perf_overlay", "Display", "Performance overlay",
     "Frame rate, frame time, where the game's code is running and which level "
     "is loaded, drawn over the game. Compact is one line; Full adds the "
     "frame-time graph.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kOverlayChoices, 3, nullptr},
    {"title.discord_status", "System", "Discord status",
     "Show that you're playing Smashing, and for how long, on your Discord profile "
     "while the Discord app is running.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"title.playas", "Mods", "Play as",
     "Nigel, Marianne or Debbie takes Eliza's place when she's on foot, golf included, "
     "and Debbie's in Don't Be Gull-able. Their models come from your disc, where we found no level that "
     "uses them. Nigel talks in his own words from the cutscenes; Marianne and Debbie keep "
     "the original voice. Everything else about the game stays Eliza's. Switches at once.",
     RECOMP_RUNTIME_UI_CHOICE, 0, SMASHING_PLAYAS_COUNT - 1, 1, kPlayAsChoices, SMASHING_PLAYAS_COUNT, nullptr},
    {"title.home", "Mods", "Home between countries",
     "Comvee only is the original game. The other two open up the old forest "
     "crossroads: Triangle goes back and forth between it and the Comvee, and "
     "the one you put first is where you start and come back to. Same save "
     "either way; it counts from your next trip. In the crossroads, press Start "
     "and then Select to quit to the title menu.",
     RECOMP_RUNTIME_UI_CHOICE, 0, SMASHING_HOME_COUNT - 1, 1, kHomeChoices, SMASHING_HOME_COUNT, nullptr},
    // Debug tools: for looking into a 60 FPS problem, not for playing.
    {"title.gfx_panel", "Debug tools", "60 FPS panel",
     "Every 60 FPS readout in its own window on the left, apart from the "
     "performance overlay.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"title.gfx_s60_timing", "Debug tools", "60 FPS timing",
     "In-between first: the in-between replaces the game's present and the "
     "game's frame shows one vblank later. Game frame first: the game's frame "
     "shows at once and the in-between on the repeated vblank. This session only.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 1, 1, kS60TimingChoices, 2, nullptr},
    {"title.gfx_s60_point", "Debug tools", "60 FPS in-between at",
     "Halfway is normal 60 FPS. Older or Newer frame draws that end of the "
     "pair instead of the halfway point, so a frame record shows exactly which "
     "game frame each in-between belongs next to. This session only.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kS60PointChoices, 3, nullptr},
    {"title.gfx_record", "Debug tools", "Record 12 frames",
     "Close the menu after pressing this: the next 12 pictures you see are "
     "saved, in the order shown, as 60fps-record-<time>.png and .txt beside "
     "the exe. The 60 FPS panel shows when it is done. In game, F4 records "
     "at once, without the menu.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
    {"title.volume_music", "Audio", "Music volume",
     "The game's music, on top of the main volume. 100 is the original mix. The "
     "Music level in the game's own options still counts too.",
     RECOMP_RUNTIME_UI_INT, 0, 100, 5, nullptr, 0, nullptr},
    {"title.volume_effects", "Audio", "Effects volume",
     "Footsteps, animals, menu sounds and short shouts, on top of the main "
     "volume. 100 is the original mix.",
     RECOMP_RUNTIME_UI_INT, 0, 100, 5, nullptr, 0, nullptr},
    {"title.volume_voices", "Audio", "Voices volume",
     "Spoken lines, on top of the main volume. 100 is the original mix. Movies "
     "have their music and voices in one recording, so they follow only the "
     "main volume.",
     RECOMP_RUNTIME_UI_INT, 0, 100, 5, nullptr, 0, nullptr},
};

#if defined(RECOMP_UI_PSX_MENU_HAS_LAYOUT)
// The whole menu, top to bottom. Keys without "title." are recomp-ui's rows
// (psx_menu_provider.cpp). A row recomp-ui adds later shows after these, in
// the section it came with. The third column is the launcher's name for a row
// recomp-ui calls something else here.
#if defined(RECOMP_RUNTIME_UI_PLACE_HAS_LABEL)
#define SMASHING_ROW(key, section, label) {key, section, label}
#else
#define SMASHING_ROW(key, section, label) {key, section}
#endif
const RecompRuntimeUiPlace kLayout[] = {
    SMASHING_ROW(RECOMP_RUNTIME_UI_KEY_RESUME, "Game", nullptr),
    SMASHING_ROW("system.restart_game", "Game", nullptr),
    SMASHING_ROW("media.reinsert", "Game", nullptr),
    SMASHING_ROW(RECOMP_RUNTIME_UI_KEY_RETURN_TO_LAUNCHER, "Game", nullptr),
    SMASHING_ROW(RECOMP_RUNTIME_UI_KEY_QUIT, "Game", nullptr),
    SMASHING_ROW("title.level.*", nullptr, nullptr),
    SMASHING_ROW("title.playas", "Mods", nullptr),
    SMASHING_ROW("title.home", "Mods", nullptr),
    SMASHING_ROW(RECOMP_RUNTIME_UI_KEY_FULLSCREEN, "Display", nullptr),
    SMASHING_ROW(RECOMP_RUNTIME_UI_KEY_WINDOW_SCALE, "Display", "Window size"),
    SMASHING_ROW("display.menu_size", "Display", nullptr),   // the launcher's too (recomp-ui)
    SMASHING_ROW("title.fps60", "Display", nullptr),
    SMASHING_ROW("graphics.vsync", "Display", nullptr),
    SMASHING_ROW("title.perf_overlay", "Display", nullptr),
    SMASHING_ROW("graphics.internal_resolution", "Graphics", nullptr),
    SMASHING_ROW("graphics.antialiasing", "Graphics", nullptr),
    SMASHING_ROW("graphics.pgxp", "Graphics", "PGXP (steadier 3D)"),
    SMASHING_ROW("display.texture_filtering", "Graphics", nullptr),
    SMASHING_ROW("display.smoothing", "Graphics", nullptr),
    SMASHING_ROW("display.dithering", "Graphics", nullptr),
    SMASHING_ROW("graphics.crt_filter", "Graphics", nullptr),
    SMASHING_ROW("display.scanlines", "Graphics", nullptr),
    SMASHING_ROW("graphics.renderer", "Graphics", nullptr),
    SMASHING_ROW("title.gpu", "Graphics", nullptr),
    SMASHING_ROW(RECOMP_RUNTIME_UI_KEY_VOLUME, "Audio", nullptr),
    SMASHING_ROW("title.volume_music", "Audio", nullptr),
    SMASHING_ROW("title.volume_effects", "Audio", nullptr),
    SMASHING_ROW("title.volume_voices", "Audio", nullptr),
    SMASHING_ROW(RECOMP_RUNTIME_UI_KEY_PAUSE_IN_MENU, "System", nullptr),
    SMASHING_ROW("title.discord_status", "System", nullptr),
    SMASHING_ROW("input.controller_port", "Advanced", nullptr),
    SMASHING_ROW("graphics.render_thread", "Advanced", nullptr),
    SMASHING_ROW("graphics.present_thread", "Advanced", nullptr),
};
#undef SMASHING_ROW
#endif

// 60 FPS is a mod feature: its saved choice lives with the mods, so this row
// and the launcher's Settings > Display switch are the same setting.
void set_fps60(int on) {
    g_fps60.store(on, std::memory_order_relaxed);
    if (smashing_smooth60_enabled()) smashing_smooth60_set_showing(on);
    if (g_host && g_host->mod_set)
        g_host->mod_set(SMASHING_SMOOTH60_PACKAGE, SMASHING_SMOOTH60_FEATURE, nullptr,
                        on ? "true" : "false");
}

// The home is an option of the crossroads mod, so this row and the launcher's
// (Mods > Forest crossroads) are the same setting. mod_set saves it.
void set_home(int home) {
    if (home < 0 || home >= SMASHING_HOME_COUNT || !g_host || !g_host->mod_set) return;
    smashing_crossroads_set_home(home);
    g_host->mod_set(SMASHING_CROSSROADS_PACKAGE, SMASHING_CROSSROADS_FEATURE,
                    SMASHING_CROSSROADS_OPTION, smashing_crossroads_home_value(home));
}

// The same goes for who you play as (Mods > Play as).
void set_playas(int who) {
    if (who < 0 || who >= SMASHING_PLAYAS_COUNT || !g_host || !g_host->mod_set) return;
    smashing_playas_set_who(who);
    g_host->mod_set(SMASHING_PLAYAS_PACKAGE, SMASHING_PLAYAS_FEATURE, SMASHING_PLAYAS_OPTION,
                    smashing_playas_value(who));
}

// The fixed rows, then one Level select row per level (smashing_level_entries
// order). Built once, before the window opens; the menu keeps pointers into it.
RecompRuntimeUiItem g_rows[ROW_FIXED_COUNT + SMASHING_LEVEL_COUNT];
constexpr size_t kRowCount = sizeof g_rows / sizeof g_rows[0];
static_assert(kRowCount <= RECOMP_UI_PSX_MENU_MAX_TITLE_ROWS,
              "recomp-ui would drop rows: the Level select needs its 96-row cap");

void build_rows() {
    static_assert(sizeof kRows / sizeof kRows[0] == ROW_FIXED_COUNT, "row enum");
    for (size_t i = 0; i < ROW_FIXED_COUNT; ++i) g_rows[i] = kRows[i];
    for (size_t i = 0; i < SMASHING_LEVEL_COUNT; ++i) {
        const SmashingLevelEntry &e = smashing_level_entries[i];
        g_rows[ROW_FIXED_COUNT + i] = RecompRuntimeUiItem{
            e.key, e.section, e.label, e.description,
            RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr};
    }
}

// The level a Level select row sends the game to, or -1 for any other row.
int level_of(const RecompRuntimeUiItem *item) {
    if (item < &g_rows[ROW_FIXED_COUNT] || item >= g_rows + kRowCount) return -1;
    return smashing_level_entries[item - &g_rows[ROW_FIXED_COUNT]].id;
}

int row_get(void *, const RecompRuntimeUiItem *item, int *out) {
    if (item == &g_rows[ROW_OVERLAY]) { *out = smashing_overlay_mode(); return 1; }
    if (item == &g_rows[ROW_DISCORD]) { *out = smashing_discord_enabled(); return 1; }
    if (item == &g_rows[ROW_PLAYAS]) { *out = smashing_playas_who(); return 1; }
    if (item == &g_rows[ROW_HOME]) { *out = smashing_crossroads_home(); return 1; }
    if (item == &g_rows[ROW_GPU]) { *out = smashing_gpu_choice(); return 1; }
    if (item == &g_rows[ROW_PANEL]) { *out = smashing_debug_panel(); return 1; }
    if (item == &g_rows[ROW_60FPS]) { *out = g_fps60.load(std::memory_order_relaxed); return 1; }
    if (item == &g_rows[ROW_S60_TIMING]) { *out = smashing_smooth60_timing(); return 1; }
    if (item == &g_rows[ROW_S60_POINT]) { *out = smashing_smooth60_point(); return 1; }
    if (item == &g_rows[ROW_MUSIC]) { *out = smashing_volume(SMASHING_VOLUME_MUSIC); return 1; }
    if (item == &g_rows[ROW_EFFECTS]) { *out = smashing_volume(SMASHING_VOLUME_EFFECTS); return 1; }
    if (item == &g_rows[ROW_VOICES]) { *out = smashing_volume(SMASHING_VOLUME_VOICES); return 1; }
    return 0;
}
int row_set(void *, const RecompRuntimeUiItem *item, int value) {
    if (item == &g_rows[ROW_OVERLAY]) { smashing_set_overlay_mode(value); return 1; }
    if (item == &g_rows[ROW_DISCORD]) { smashing_set_discord_enabled(value); return 1; }
    if (item == &g_rows[ROW_PLAYAS]) { set_playas(value); return 1; }
    if (item == &g_rows[ROW_HOME]) { set_home(value); return 1; }
    if (item == &g_rows[ROW_GPU]) { smashing_gpu_set_choice(value); return 1; }
    if (item == &g_rows[ROW_PANEL]) { smashing_set_debug_panel(value); return 1; }
    if (item == &g_rows[ROW_60FPS]) { set_fps60(value ? 1 : 0); return 1; }
    if (item == &g_rows[ROW_S60_TIMING]) { smashing_smooth60_set_timing(value); return 1; }
    if (item == &g_rows[ROW_S60_POINT]) { smashing_smooth60_set_point(value); return 1; }
    if (item == &g_rows[ROW_MUSIC]) { smashing_set_volume(SMASHING_VOLUME_MUSIC, value); return 1; }
    if (item == &g_rows[ROW_EFFECTS]) { smashing_set_volume(SMASHING_VOLUME_EFFECTS, value); return 1; }
    if (item == &g_rows[ROW_VOICES]) { smashing_set_volume(SMASHING_VOLUME_VOICES, value); return 1; }
    return 0;
}
int row_run(void *, const RecompRuntimeUiItem *item) {
    if (item == &g_rows[ROW_RECORD]) return smashing_record_start();
    const int level = level_of(item);
    if (level >= 0) {
        if (!smashing_levelselect_go(level)) return 0;
#if defined(RECOMP_UI_PSX_TITLE_ACTION_CLOSE)
        return RECOMP_UI_PSX_TITLE_ACTION_CLOSE;  // straight back to the game
#else
        return 1;
#endif
    }
    return 0;
}
int row_enabled(void *, const RecompRuntimeUiItem *item) {
    // No application ID built in: the row shows, greyed out.
    if (item == &g_rows[ROW_DISCORD]) return smashing_discord_app_id()[0] != '\0';
    if (item == &g_rows[ROW_S60_TIMING] || item == &g_rows[ROW_S60_POINT])
        return smashing_smooth60_enabled();
    if (item == &g_rows[ROW_PLAYAS]) return smashing_playas_enabled();
    if (item == &g_rows[ROW_HOME]) return smashing_crossroads_enabled();
    if (level_of(item) >= 0) return smashing_levelselect_can_go(level_of(item));
    return 1;
}

#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_HUD)
void hud_setup(void *, void *atlas) { smashing_overlay_hud_setup(atlas); }
int hud_active(void *) { return smashing_overlay_hud_active(); }
void hud_draw(void *, int w, int h) { smashing_overlay_hud_draw(w, h); }
#endif

const RecompUiPsxTitleRows kTitleRows = {
    g_rows, kRowCount, nullptr,
    row_get, row_set, row_run, row_enabled,
#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_HUD)
    hud_setup, hud_active, hud_draw,
#if defined(RECOMP_UI_PSX_MENU_HAS_LAYOUT)
    kLayout, sizeof kLayout / sizeof kLayout[0],
#endif
#endif
};
#endif

#if defined(RECOMP_UI_HAS_PSX_LAUNCHER_ROWS)
// The launcher's copies of rows above, by page and heading, with what a fresh
// install starts with. Pause in menu is recomp-ui's own row in the game menu;
// Smashing keeps its value (smashing_pause_in_menu) for both.
const RecompRuntimeUiItem kPauseRow = {
    RECOMP_RUNTIME_UI_KEY_PAUSE_IN_MENU, "System", "Pause in menu",
    "The game waits while its menu (F10) is open.",
    RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr};
const RecompUiPsxLauncherRow kLauncherRows[] = {
    {kRows[ROW_GPU], "Hardware", SMASHING_GPU_AUTO},
    {kRows[ROW_MUSIC], "Volumes", 100},
    {kRows[ROW_EFFECTS], "Volumes", 100},
    {kRows[ROW_VOICES], "Volumes", 100},
    {kPauseRow, "While you play", 1},
    {kRows[ROW_DISCORD], "While you play", 0},
};
// The game menu's item with the same key: its callbacks go by the item's place.
const RecompRuntimeUiItem *menu_item(const RecompRuntimeUiItem *item) {
    for (size_t i = 0; i < ROW_FIXED_COUNT; ++i)
        if (!std::strcmp(g_rows[i].key, item->key)) return &g_rows[i];
    return item;
}
void pause_changed(int on) { smashing_set_pause_in_menu(on); }
int launcher_get(void *, const RecompRuntimeUiItem *item, int *out) {
    if (!std::strcmp(item->key, kPauseRow.key)) { *out = smashing_pause_in_menu(); return 1; }
    return row_get(nullptr, menu_item(item), out);
}
int launcher_set(void *, const RecompRuntimeUiItem *item, int value) {
    if (!std::strcmp(item->key, kPauseRow.key)) { smashing_set_pause_in_menu(value); return 1; }
    return row_set(nullptr, menu_item(item), value);
}
int launcher_enabled(void *, const RecompRuntimeUiItem *item) { return row_enabled(nullptr, menu_item(item)); }
const RecompUiPsxLauncherRows kLauncherTable = {
    kLauncherRows, sizeof kLauncherRows / sizeof kLauncherRows[0], nullptr,
    launcher_get, launcher_set, launcher_enabled,
};
#endif

// recomp-ui's provider, with an attach that also keeps the runtime's host (for
// mod_set) and reads the saved 60 FPS choice for this session.
int attach(void *ctx, void *window, void *gl, const PsxMenuHost *host) {
    g_host = host;
#if defined(RECOMP_UI_HAS_PSX_LAUNCHER_ROWS) && defined(RECOMP_UI_PSX_MENU_HAS_PAUSE_CHOICE)
    recomp_ui_psx_menu_pause_in_menu(smashing_pause_in_menu(), pause_changed);
#endif
    g_fps60.store(psx_mod_feature_selected(SMASHING_SMOOTH60_PACKAGE, SMASHING_SMOOTH60_FEATURE),
                  std::memory_order_relaxed);
    return recomp_ui_psx_menu_provider()->attach(ctx, window, gl, host);
}
PsxMenuProvider g_provider;

struct SmashingMenu {
    SmashingMenu() {
        g_provider = *recomp_ui_psx_menu_provider();
        g_provider.attach = attach;
        psx_menu_set_provider(&g_provider);
#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_ROWS)
        build_rows();
        recomp_ui_psx_menu_set_title_rows(&kTitleRows);
#if defined(RECOMP_UI_HAS_PSX_LAUNCHER_ROWS)
        recomp_ui_psx_launcher_set_rows(&kLauncherTable);
#endif
#endif
    }
};
const SmashingMenu g_smashing_menu;

}  // namespace
#endif
