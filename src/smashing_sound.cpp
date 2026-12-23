// smashing_sound.cpp -- separate volumes for music, effects and voices. Built
// in, not a mod: the hooks need a package to run from, so slus-01128.core.sound
// is always on and hidden.
//
// The game plays music and effects on the PS1's 24 sound voices and spoken
// lines from the disc (XA). This file tells the runtime which is which as each
// sound starts; the runtime does the scaling (psx_mod_spu_voice_group). At 100
// every sample is exactly what it was.
//
// What the game does, read from the SLUS-01128 main program:
//
//   0x80049EE0  starts a sound on a voice, for effects and music alike. By
//               then the voice's entry in the sound library's table says who
//               asked for it: 0x21 for an effect, a tune's number for music
//   0x80025B94  starts a voice line from the disc
//   0x80054CD4  plays a movie. Its music, effects and voices are one recording,
//               so it follows only the main volume
//
// The game's own Sound and Music options still work, underneath these. Nothing
// here writes game RAM. docs/research/sound.md has the details.
#include "smashing_sound.h"
#include "smashing_settings.h"

#include "cpu_state.h"
#include "host_overlay.h"
#include "mod_plugins.h"

#include <cstdint>

namespace {

constexpr const char *kPluginId = "slus-01128.core.sound";
constexpr uint32_t kFnStartSound = 0x80049EE0u;
constexpr uint32_t kFnStartVoiceLine = 0x80025B94u;
constexpr uint32_t kFnPlayMovie = 0x80054CD4u;

constexpr uint32_t kVoiceNow = 0x800FD6A8u;     // half: the voice being started
constexpr uint32_t kVoiceOwners = 0x800FCEA0u;  // half per voice, 56 bytes apart
constexpr uint32_t kVoiceStride = 56;
constexpr unsigned kVoiceCount = 24;
constexpr uint16_t kOwnerEffect = 0x21;
constexpr uint32_t kVoiceLineState = 0x800CE6E8u;  // byte: 1 when none is playing
constexpr uint8_t kVoiceLineIdle = 1;

// The runtime's mix groups. 0 is "not sorted": always at its own level.
enum : unsigned { GROUP_NONE = 0, GROUP_MUSIC = 1, GROUP_EFFECTS = 2, GROUP_VOICES = 3 };

void tag_voice(unsigned voice, int now) {
    const uint16_t owner = psx_mod_read_half(kVoiceOwners + kVoiceStride * voice);
    psx_mod_spu_voice_group(voice, owner == kOwnerEffect ? GROUP_EFFECTS : GROUP_MUSIC, now);
}

void on_start_sound(CPUState *, uint32_t) {
    const unsigned voice = psx_mod_read_half(kVoiceNow);
    if (voice < kVoiceCount) tag_voice(voice, 0);
}

void on_start_voice_line(CPUState *, uint32_t) { psx_mod_spu_cd_group(GROUP_VOICES); }
void on_play_movie(CPUState *, uint32_t) { psx_mod_spu_cd_group(GROUP_NONE); }

// A savestate brings back sounds that are already playing.
void on_savestate() {
    for (unsigned voice = 0; voice < kVoiceCount; ++voice) tag_voice(voice, 1);
    psx_mod_spu_cd_group(psx_mod_read_byte(kVoiceLineState) == kVoiceLineIdle ? GROUP_NONE
                                                                              : GROUP_VOICES);
}

PSX_MOD_CONSTRUCTOR(smashing_sound_register) {
    psx_mod_register_activation_plugin(kPluginId, smashing_sound_apply);
    psx_mod_register_savestate_plugin(kPluginId, on_savestate);
    psx_mod_register_function_entry_plugin(kPluginId, kFnStartSound, on_start_sound);
    psx_mod_register_function_entry_plugin(kPluginId, kFnStartVoiceLine, on_start_voice_line);
    psx_mod_register_function_entry_plugin(kPluginId, kFnPlayMovie, on_play_movie);
}

}  // namespace

void smashing_sound_apply(void) {
    psx_mod_spu_group_volume(GROUP_MUSIC, smashing_volume(SMASHING_VOLUME_MUSIC));
    psx_mod_spu_group_volume(GROUP_EFFECTS, smashing_volume(SMASHING_VOLUME_EFFECTS));
    psx_mod_spu_group_volume(GROUP_VOICES, smashing_volume(SMASHING_VOLUME_VOICES));
    static_assert(int(SMASHING_BACKGROUND_KEEP_PLAYING) == int(PSX_BACKGROUND_KEEP_PLAYING) &&
                  int(SMASHING_BACKGROUND_MUTE) == int(PSX_BACKGROUND_MUTE) &&
                  int(SMASHING_BACKGROUND_PAUSE) == int(PSX_BACKGROUND_PAUSE), "same choices");
    psx_host_set_background_mode(smashing_background());
}
