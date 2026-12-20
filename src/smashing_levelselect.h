// smashing_levelselect.h -- debug level select, see smashing_levelselect.cpp.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define SMASHING_LEVEL_COUNT 46

// Display names for the game's 46 level IDs (index = level ID).
extern const char *const smashing_level_names[SMASHING_LEVEL_COUNT];

// 1 while the Level select mod is on (launcher > Mods > Debug).
int smashing_levelselect_enabled(void);
// The level the menu has picked (0..45). Session only.
int smashing_levelselect_choice(void);
void smashing_levelselect_set_choice(int level);
// Ask the game to go to the picked level on its next frame. Returns 1 when
// queued, 0 when the mod is off.
int smashing_levelselect_go(void);
// The level ID the game has loaded now, or -1 before the first level.
int smashing_levelselect_current(void);

#ifdef __cplusplus
}
#endif
