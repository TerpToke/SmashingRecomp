// smashing_levelselect.h -- Level select, see smashing_levelselect.cpp.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define SMASHING_LEVEL_COUNT 46

// One row of the in-game menu's Level select page, in menu order.
typedef struct SmashingLevelEntry {
    int id;                    // the game's level number (0..45)
    const char *key;           // menu row key ("title.level.NN")
    const char *section;       // "Level select/<country or group>"
    const char *label;         // what the row says
    const char *description;   // the line under it
} SmashingLevelEntry;

extern const SmashingLevelEntry smashing_level_entries[SMASHING_LEVEL_COUNT];

// 1 while the Level select mod is on (launcher > Mods > Extras).
int smashing_levelselect_enabled(void);
// 1 when smashing_levelselect_go would take this level. The crossroads needs its
// own mod on as well, because that holds the fix that lets it load.
int smashing_levelselect_can_go(int level);
// Ask the game to go to this level on its next frame. Returns 1 when queued,
// 0 when smashing_levelselect_can_go says no.
int smashing_levelselect_go(int level);
// How many jumps have been made since the game started, and where the last one
// went. The play log uses it to tell a jump from the game's own way in.
unsigned smashing_levelselect_jumps(int *level);

#ifdef __cplusplus
}
#endif
