// smashing_gfxdebug.h -- the Graphics debug page's frame recorder
// (F10 > Graphics debug > Record frames), see smashing_gfxdebug.cpp.
#pragma once

enum {
    SMASHING_RECORD_IDLE = 0,
    SMASHING_RECORD_RECORDING = 1,
    SMASHING_RECORD_WRITING = 2,
    SMASHING_RECORD_DONE = 3,
    SMASHING_RECORD_FAILED = 4,
};

// Start recording the next frames the player sees. 1 when it started; 0 when
// a recording is still running. Any thread.
int smashing_record_start(void);

// F4 in game starts a record at once (no menu to close). Call once per
// presented frame from the thread that owns the window's input (the HUD /
// present thread); it reads SDL's keyboard state and starts on the press.
void smashing_record_poll_hotkey(void);

// Current state (SMASHING_RECORD_*) and a one-line description of it (what
// is being recorded, the file written, or why it failed). Any thread.
int smashing_record_status(char *buf, int size);
