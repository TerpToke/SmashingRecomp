// smashing_crossroads.h -- the forest crossroads, see smashing_crossroads.cpp.
#pragma once

#define SMASHING_CROSSROADS_PACKAGE "slus-01128.extras.crossroads"
#define SMASHING_CROSSROADS_FEATURE "crossroads"
#define SMASHING_CROSSROADS_OPTION  "home"

#define SMASHING_LEVEL_CROSSROADS 36

#ifdef __cplusplus
extern "C" {
#endif

// Where the game goes between countries.
enum {
    SMASHING_HOME_COMVEE_ONLY = 0,   // the original game, nothing changed
    SMASHING_HOME_COMVEE = 1,        // the Comvee, with the crossroads on Triangle
    SMASHING_HOME_CROSSROADS = 2,    // the crossroads, with the Comvee on Triangle
    SMASHING_HOME_COUNT = 3
};

// 1 while the mod is on (launcher > Mods > Extras).
int smashing_crossroads_enabled(void);
// The player's choice, SMASHING_HOME_*. Comvee only while the mod is off.
int smashing_crossroads_home(void);
// Changes it for this session, from the player's next trip on. Any thread.
void smashing_crossroads_set_home(int home);
// The option's saved value for a choice ("comvee_only", ...).
const char *smashing_crossroads_home_value(int home);

#ifdef __cplusplus
}
#endif
