// smashing_ants.h -- Ants that never marched, see smashing_ants.cpp.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// 1 while the mod is starting an effect, so the play log can tell that it
// wasn't the game. Game thread only.
int smashing_ants_starting(void);

#ifdef __cplusplus
}
#endif
