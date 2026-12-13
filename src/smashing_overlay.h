// smashing_overlay.h -- Smashing's performance overlay (F10 > Smashing >
// Performance overlay). Drawn with Dear ImGui inside recomp-ui's menu frame
// (the title HUD hooks in recomp_ui_psx_menu.h), on the GL thread.
#pragma once

int  smashing_overlay_hud_active(void);
void smashing_overlay_hud_setup(void *imgui_font_atlas);
void smashing_overlay_hud_draw(int width, int height);
