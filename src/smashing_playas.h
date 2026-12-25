// smashing_playas.h -- play as Nigel, Marianne or Debbie, see smashing_playas.cpp.
#pragma once

#define SMASHING_PLAYAS_PACKAGE "slus-01128.extras.playas"
#define SMASHING_PLAYAS_FEATURE "playas"
#define SMASHING_PLAYAS_OPTION  "who"

#ifdef __cplusplus
extern "C" {
#endif

// Who is drawn where the game draws Eliza.
enum {
    SMASHING_PLAYAS_ELIZA = 0,  // the original game, nothing changed
    SMASHING_PLAYAS_NIGEL = 1,
    SMASHING_PLAYAS_MARIANNE = 2,
    SMASHING_PLAYAS_DEBBIE = 3,
    SMASHING_PLAYAS_COUNT = 4
};

// 1 while the mod is on (launcher > Mods > Extras).
int smashing_playas_enabled(void);
// The player's choice, SMASHING_PLAYAS_*. Eliza while the mod is off.
int smashing_playas_who(void);
// Changes it for this session, from the next frame on. Any thread.
void smashing_playas_set_who(int who);
// The option's saved value for a choice ("eliza", ...).
const char *smashing_playas_value(int who);

#ifdef __cplusplus
}
#endif
