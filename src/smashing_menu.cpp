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
//    RECOMP_UI_PSX_MENU_HAS_TITLE_ROWS): Performance overlay, Discord status.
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
#include "smashing_overlay.h"
#include "smashing_settings.h"

namespace {

#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_ROWS)
enum { ROW_OVERLAY, ROW_DISCORD };
const char *const kOverlayChoices[] = {"Off", "Compact", "Full"};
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
};

int row_get(void *, const RecompRuntimeUiItem *item, int *out) {
    if (item == &kRows[ROW_OVERLAY]) { *out = smashing_overlay_mode(); return 1; }
    if (item == &kRows[ROW_DISCORD]) { *out = smashing_discord_enabled(); return 1; }
    return 0;
}
int row_set(void *, const RecompRuntimeUiItem *item, int value) {
    if (item == &kRows[ROW_OVERLAY]) { smashing_set_overlay_mode(value); return 1; }
    if (item == &kRows[ROW_DISCORD]) { smashing_set_discord_enabled(value); return 1; }
    return 0;
}
int row_enabled(void *, const RecompRuntimeUiItem *item) {
    // No application ID built in: the row shows, greyed out.
    if (item == &kRows[ROW_DISCORD]) return smashing_discord_app_id()[0] != '\0';
    return 1;
}

#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_HUD)
void hud_setup(void *, void *atlas) { smashing_overlay_hud_setup(atlas); }
int hud_active(void *) { return smashing_overlay_hud_active(); }
void hud_draw(void *, int w, int h) { smashing_overlay_hud_draw(w, h); }
#endif

const RecompUiPsxTitleRows kTitleRows = {
    kRows, sizeof kRows / sizeof kRows[0], nullptr,
    row_get, row_set, nullptr, row_enabled,
#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_HUD)
    hud_setup, hud_active, hud_draw,
#endif
};
#endif

struct SmashingMenu {
    SmashingMenu() {
        psx_menu_set_provider(recomp_ui_psx_menu_provider());
#if defined(RECOMP_UI_PSX_MENU_HAS_TITLE_ROWS)
        recomp_ui_psx_menu_set_title_rows(&kTitleRows);
#endif
    }
};
const SmashingMenu g_smashing_menu;

}  // namespace
#endif
