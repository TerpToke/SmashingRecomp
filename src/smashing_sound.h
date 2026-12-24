// smashing_sound.h -- separate music, effects and voices volumes. See
// smashing_sound.cpp.
#pragma once

// Hands the saved choices (smashing_settings.h) to the runtime. The settings'
// own setters call it, so a change is heard at once. Any thread.
void smashing_sound_apply(void);
