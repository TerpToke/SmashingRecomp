// smashing_menu.cpp -- Smashing's in-game menu (F10 / Ctrl+L / Select+L3).
//
// 1. Use recomp-ui's full menu. psxrecomp makes recomp-ui the in-game menu by
//    default, but in that default role recomp-ui attaches only to multi-disc
//    titles (psx_menu_provider.cpp, p_attach); a single-disc title like this
//    one would be left with the small framebuffer menu (fullscreen, window
//    size, volume, resume). Registering the provider ourselves is the route
//    psx_menu_host.h and recomp-ui's docs/RUNTIME_UI.md give for a title that
//    wants the full menu.
// 2. Add a "Smashing" page with our own rows (recomp-ui title rows,
//    RECOMP_UI_PSX_MENU_HAS_TITLE_ROWS): Performance overlay, Discord status,
//    GPU (smashing_gpu.cpp);
//    and a "Graphics debug" page: 60 FPS panel, picture and timing
//    switches, and the frame recorder (smashing_gfxdebug.cpp); and a
//    "Level select" page with a folder per country, one row per level
//    (smashing_levelselect.cpp, mod "Level select").
//    The overlay draws through the title HUD hooks in the same recomp-ui
//    change (RECOMP_UI_PSX_MENU_HAS_TITLE_HUD). Without that change the page
//    is simply absent and everything else still works.
//
// Both must happen before the game window opens; static initializers do it.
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
#include "smashing_gfxdebug.h"
#include "smashing_gpu.h"
#include "smashing_levelselect.h"
#include "smashing_overlay.h"
#include "smashing_settings.h"
#include "smashing_smooth60.h"

namespace {

#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_ROWS)
enum { ROW_OVERLAY, ROW_DISCORD, ROW_GPU, ROW_PANEL, ROW_S60_MODE, ROW_S60_TIMING, ROW_S60_POINT, ROW_S60_CORNERS, ROW_RECORD,
       ROW_FIXED_COUNT };
const char *const kOverlayChoices[] = {"Off", "Compact", "Full"};
const char *const kGpuChoices[] = {"Auto", "Dedicated", "Integrated"};
const char *const kS60ModeChoices[] = {"In-between frames", "Capture only"};
const char *const kS60TimingChoices[] = {"In-between first", "Game frame first"};
const char *const kS60PointChoices[] = {"Halfway", "Older frame", "Newer frame"};
const char *const kS60CornerChoices[] = {"Steady", "Whole pixels"};
const RecompRuntimeUiItem kRows[] = {
    {"title.perf_overlay", "Smashing", "Performance overlay",
     "Frame rate, frame time, where the game's code is running and which level "
     "is loaded, drawn over the game. Compact is one line; Full adds the "
     "frame-time graph.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kOverlayChoices, 3, nullptr},
    {"title.discord_status", "Smashing", "Discord status",
     "Show that you're playing Smashing, and for how long, on your Discord profile "
     "while the Discord app is running.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"title.gpu", "Smashing", "GPU",
     "Which graphics chip draws the game on a PC that has two. Auto uses the "
     "dedicated GPU, unless you picked one for Smashing in Windows' graphics "
     "settings. Takes effect the next time Smashing starts. The performance "
     "overlay's Full view names the GPU in use.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kGpuChoices, 3, nullptr},
    // Graphics debug: 60 FPS development switches and the frame recorder.
    {"title.gfx_panel", "Graphics debug", "60 FPS panel",
     "Every 60 FPS readout in its own window on the left, apart from the "
     "performance overlay.",
     RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr},
    {"title.gfx_s60_mode", "Graphics debug", "60 FPS picture",
     "In-between frames shows the 60 FPS pictures; Capture only keeps the "
     "game's own picture and only counts. This session only; the mod's Mode "
     "option is the starting value. Needs 60 FPS on in the launcher's Mods.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 1, 1, kS60ModeChoices, 2, nullptr},
    {"title.gfx_s60_timing", "Graphics debug", "60 FPS timing",
     "In-between first: the in-between replaces the game's present and the "
     "game's frame shows one vblank later. Game frame first: the game's frame "
     "shows at once and the in-between on the repeated vblank. This session only.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 1, 1, kS60TimingChoices, 2, nullptr},
    {"title.gfx_s60_point", "Graphics debug", "60 FPS in-between at",
     "Halfway is normal 60 FPS. Older or Newer frame draws that end of the "
     "pair instead of the halfway point, so a frame record shows exactly which "
     "game frame each in-between belongs next to. This session only.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, kS60PointChoices, 3, nullptr},
    {"title.gfx_s60_corners", "Graphics debug", "60 FPS 3D corners",
     "Steady places 3D corners exactly, in the game's own pictures too, so slow "
     "things glide. Whole pixels rounds them like the original PlayStation, "
     "which makes slow things pulse. This session only.",
     RECOMP_RUNTIME_UI_CHOICE, 0, 1, 1, kS60CornerChoices, 2, nullptr},
    {"title.gfx_record", "Graphics debug", "Record 12 frames",
     "Close the menu after pressing this: the next 12 pictures you see are "
     "saved, in the order shown, as 60fps-record-<time>.png and .txt beside "
     "the exe. The 60 FPS panel shows when it is done. In game, F4 records "
     "at once, without the menu.",
     RECOMP_RUNTIME_UI_ACTION, 0, 0, 0, nullptr, 0, nullptr},
};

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
    if (item == &g_rows[ROW_GPU]) { *out = smashing_gpu_choice(); return 1; }
    if (item == &g_rows[ROW_PANEL]) { *out = smashing_debug_panel(); return 1; }
    if (item == &g_rows[ROW_S60_MODE]) { *out = smashing_smooth60_mode(); return 1; }
    if (item == &g_rows[ROW_S60_TIMING]) { *out = smashing_smooth60_timing(); return 1; }
    if (item == &g_rows[ROW_S60_POINT]) { *out = smashing_smooth60_point(); return 1; }
    if (item == &g_rows[ROW_S60_CORNERS]) { *out = smashing_smooth60_corners(); return 1; }
    return 0;
}
int row_set(void *, const RecompRuntimeUiItem *item, int value) {
    if (item == &g_rows[ROW_OVERLAY]) { smashing_set_overlay_mode(value); return 1; }
    if (item == &g_rows[ROW_DISCORD]) { smashing_set_discord_enabled(value); return 1; }
    if (item == &g_rows[ROW_GPU]) { smashing_gpu_set_choice(value); return 1; }
    if (item == &g_rows[ROW_PANEL]) { smashing_set_debug_panel(value); return 1; }
    if (item == &g_rows[ROW_S60_MODE]) { smashing_smooth60_set_mode(value); return 1; }
    if (item == &g_rows[ROW_S60_TIMING]) { smashing_smooth60_set_timing(value); return 1; }
    if (item == &g_rows[ROW_S60_POINT]) { smashing_smooth60_set_point(value); return 1; }
    if (item == &g_rows[ROW_S60_CORNERS]) { smashing_smooth60_set_corners(value); return 1; }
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
    if (item == &g_rows[ROW_S60_MODE] || item == &g_rows[ROW_S60_TIMING] ||
        item == &g_rows[ROW_S60_POINT] || item == &g_rows[ROW_S60_CORNERS])
        return smashing_smooth60_enabled();
    if (level_of(item) >= 0) return smashing_levelselect_enabled();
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
#endif
};
#endif

struct SmashingMenu {
    SmashingMenu() {
        psx_menu_set_provider(recomp_ui_psx_menu_provider());
#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_ROWS)
        build_rows();
        recomp_ui_psx_menu_set_title_rows(&kTitleRows);
#endif
    }
};
const SmashingMenu g_smashing_menu;

}  // namespace
#endif
