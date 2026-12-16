// smashing_widescreen.cpp -- the Widescreen mod (slus-01128.enhancement.widescreen).
//
// The rendering work is psxrecomp's native-wide path: the GTE projects into a
// wider surface, the recompiler widens the game's screen-X culls
// (game.toml [widescreen.cull] auto_screen_x) and the GPU keeps 2D screens
// and FMV at 4:3 ([widescreen] gte_game_mode). All of it is inert at 4:3.
// This plugin only picks the view when the player has the feature on, so the
// default game stays byte-for-byte the disc's presentation.
//
// The aspect is chosen once per session, at activation (before the window
// opens). Changing it in the launcher applies on the next start.
#include "mod_plugins.h"

#include <cstring>

namespace {

void widescreen_activate() {
    char aspect[16] = {0};
    // Unknown or unreadable values fall back to 16:9, the tested default.
    if (psx_mod_current_option_value("aspect", aspect, sizeof aspect) &&
        std::strcmp(aspect, "21:9") == 0) {
        (void)psx_mod_set_fixed_display_aspect(21, 9);
        return;
    }
    (void)psx_mod_set_fixed_display_aspect(16, 9);
}

}  // namespace

PSX_MOD_CONSTRUCTOR(smashing_register_widescreen_plugin) {
    (void)psx_mod_register_activation_plugin("slus-01128.widescreen",
                                             widescreen_activate);
}
