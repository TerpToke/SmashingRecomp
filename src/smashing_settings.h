// smashing_settings.h -- Smashing's own player settings (not the runtime's).
//
// Kept in smashing.ini next to the exe, beside the runtime's config.ini. The
// launcher's Settings and the game menu (F10) read and write them; every
// accessor is safe from any thread.
#pragma once

// Discord application ID for Rich Presence. It is public (it is not a
// secret), so it lives in source. Empty turns presence off entirely; the
// environment variable SMASHING_DISCORD_APP_ID overrides it for testing.
#define SMASHING_DISCORD_APP_ID "1581834703483441204"

// What Discord shows. large_image must match an Art Asset name uploaded in
// the Discord Developer Portal (Rich Presence > Art Assets).
#define SMASHING_PRESENCE_DETAILS     "On safari"
#define SMASHING_PRESENCE_LARGE_IMAGE "smashing_logo"
#define SMASHING_PRESENCE_LARGE_TEXT  "Smashing! The Wild Thornberrys: Animal Adventures Recompiled"

int  smashing_discord_enabled(void);        // the player's choice (default off)
void smashing_set_discord_enabled(int on);  // saves smashing.ini
const char *smashing_discord_app_id(void);  // "" when presence is unavailable

// Performance overlay: 0 off, 1 compact, 2 full (default off).
enum { SMASHING_OVERLAY_OFF = 0, SMASHING_OVERLAY_COMPACT = 1, SMASHING_OVERLAY_FULL = 2 };
int  smashing_overlay_mode(void);
void smashing_set_overlay_mode(int mode);   // saves smashing.ini

// 60 FPS debug panel (F10 > Debug tools): its own window with every
// 60 FPS readout, apart from the performance overlay. Default off.
int  smashing_debug_panel(void);
void smashing_set_debug_panel(int on);      // saves smashing.ini

// GPU (Graphics): 0 Auto (the dedicated GPU unless the player
// picked one in Windows' graphics settings), 1 dedicated, 2 integrated.
// Change it through smashing_gpu_set_choice (smashing_gpu.h), which also
// tells Windows and the drivers.
enum { SMASHING_GPU_AUTO = 0, SMASHING_GPU_DEDICATED = 1, SMASHING_GPU_INTEGRATED = 2 };
int  smashing_gpu_choice(void);
void smashing_set_gpu_choice(int choice);   // saves smashing.ini
// The Windows GpuPreference value Smashing last wrote for its exe, -1 none.
// Lets Auto tell Smashing's own value from one the player set in Windows.
int  smashing_gpu_pref_written(void);
void smashing_set_gpu_pref_written(int pref);  // saves smashing.ini

// Separate volumes (Audio), 0-100. They scale the game's own mix; 100,
// the default, leaves it exactly as it was. Heard at once.
enum { SMASHING_VOLUME_MUSIC = 0, SMASHING_VOLUME_EFFECTS = 1, SMASHING_VOLUME_VOICES = 2,
       SMASHING_VOLUME_COUNT = 3 };
int  smashing_volume(int which);
void smashing_set_volume(int which, int percent);  // saves smashing.ini

// While the game's window isn't the active one (System): default keep playing.
enum { SMASHING_BACKGROUND_KEEP_PLAYING = 0, SMASHING_BACKGROUND_MUTE = 1,
       SMASHING_BACKGROUND_PAUSE = 2 };
int  smashing_background(void);
void smashing_set_background(int mode);     // saves smashing.ini

// The game waits while its menu (F10) is open. Default on.
int  smashing_pause_in_menu(void);
void smashing_set_pause_in_menu(int on);    // saves smashing.ini
