// smashing_playas_voice.h -- Nigel's voice for Play as, see smashing_playas_voice.cpp.
#pragma once

// Reads all of his lines from the disc now, so that none is read mid-game.
// From an activation callback.
void smashing_playas_voice_prepare();
// Forgets them, for a new session (and perhaps another disc).
void smashing_playas_voice_reset();
