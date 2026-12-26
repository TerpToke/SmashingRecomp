// smashing_playas_voice.cpp -- Play as: Nigel says a line of his own where Eliza
// would say hers.
//
// Nigel only talks in the movies. For each of Eliza's 53 lines in the game there
// is a line of his: what he would say himself at that moment, not an answer to
// hers. They are read from the movies on the player's own disc; none of his voice
// is in this program.
//
// The game still plays Eliza's line and never knows: how long it lasts, when the
// next one may come and what waits for it stay hers. Only what is heard changes
// (psx_mod_spu_replace_cd), so the game's Sound option and our Voices volume work
// on him too. He may talk a little longer than she would have. The next line, a
// movie or a pause cuts him short.
//
// HER QUIPS: a cheer when the ball drops in, a groan when she's caught, her thanks
// to a fish. In the game these are effects, not voice lines, so they are swapped
// where an effect starts. Hers plays on with its volume at zero, because the game
// waits for it to end, and his is heard where the disc's voice lines are. In Don't
// Be Gull-able they are Debbie's. The people and animals she meets keep theirs.
//
// WINNING: she says nothing when most levels end, but he does. That line is ours,
// not a swap. The message that comes up then pauses the game, which stops voice
// lines, so he is let off that once.
//
//   0x80025B94  starts a voice line: a0 = file (1 XA1, 2 XA2, 3 XA3, 4 LONGXA),
//               a1 = channel
//   0x80025EF8  ends one. Called from 0x80025B40 at its end mark, from
//               0x80025CD0 to cut it off, and from 0x800283FC when pausing
//   0x8002D834  starts an effect: a0 = program and a1 = tone in the level's own
//               effects, volumes left and right on the stack, +0x10 and +0x14
//   0x80027C7C  shows the message at the end of a level: a1 = 2 when it is won, 1
//               at a checkpoint
//   0x80054CD4  plays a movie
//   0x800CE6D8  the line that was started last: its first sector, then its channel
//   0x800CE6E8  1 idle, 2 starting, 3 playing, 4 ended, 5 stopping
//   0x80061C14  first sector of each voice file
//   0x8008DA88  points to the level's state, its number at +1
//
// Eliza keeps her talks with somebody else (LONGXA 15, 17, 18 and 31), where his
// words would make no sense. Her grunts on the vines, and Debbie's when she jumps,
// have no match in the movies: he makes no sound there.
#include "smashing_playas_voice.h"
#include "smashing_playas.h"

#include "consoles/psx/psx_xa.h"
#include "cpu_state.h"
#include "mod_plugins.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

namespace {

constexpr const char *kPluginId = SMASHING_PLAYAS_PACKAGE;
constexpr uint32_t kFnStartVoice = 0x80025B94u;
constexpr uint32_t kFnEndVoice = 0x80025EF8u;
constexpr uint32_t kFnStartEffect = 0x8002D834u;
constexpr uint32_t kFnEndMessage = 0x80027C7Cu;
constexpr uint32_t kFnPlayMovie = 0x80054CD4u;
constexpr uint32_t kReturnCutOff = 0x80025CE0u;
constexpr uint32_t kReturnPause = 0x80028404u;
constexpr uint32_t kVoiceSector = 0x800CE6D8u, kVoiceChannel = 0x800CE6DCu;
constexpr uint32_t kVoiceState = 0x800CE6E8u;
constexpr uint8_t kStateIdle = 1, kStateStarting = 2, kStatePlaying = 3;
constexpr uint32_t kVoiceFiles = 0x80061C14u;
constexpr uint32_t kLevelState = 0x8008DA88u;
constexpr uint32_t kWon = 2;
constexpr unsigned kVoicesGroup = 3;  // as in smashing_sound.cpp

// ---------------------------------------------------------------------------
// His lines: which movie, from and to in seconds, and how much louder, so that
// each is about as loud as Eliza's are.

struct Line { const char *movie; double from, to, gain; };
enum Says {
    HER_OWN, SMASHING, SMASHING_2, HEAVENS, TROUSERS, GOOD_SHOW, GOOD_ONE, NOT_AWARE, BYE_BYE,
    CHAT_LATER, I_SAY, HARD_TO_SEE, STRIPED, RARELY, FIRST_TO_FILM, SHY, FIERCE, OLD_BOY,
    WILDERNESS, VEHICLES, CLOSER_LOOK, SPHINX, CHAMBERS, MYSTERY, MYTH, DEBBIE, SMELL, CAPYBARA,
    SIGHTINGS, EXTINCT, NOWHERE_ELSE, SCIENCE, COINCIDENCE, REDISCOVERED, BONANZA, PRECISELY, QUITE,
    WHAT,
    LINES,
    NOTHING  // hers is silent, and he says nothing
};
constexpr Line kLines[LINES] = {
    {},
    {"WIL", 51.18, 52.15, 0.99},    // SMASHING: Smashing!
    {"GUL", 33.61, 34.38, 0.67},    // SMASHING_2: Smashing!
    {"TIG", 41.86, 43.02, 1.00},    // HEAVENS: Good heavens!
    {"WIL", 45.0, 47.63, 0.99},     // TROUSERS: Well, Lord Nelson's trousers!
    {"STA", 43.42, 44.86, 0.73},    // GOOD_SHOW: Ah, good show!
    {"SAV", 29.1, 30.3, 1.04},      // GOOD_ONE: Ha! Good one!
    {"GUL", 32.05, 33.63, 0.97},    // NOT_AWARE: Wasn't aware of that.
    {"GUL", 38.62, 39.49, 0.64},    // BYE_BYE: Bye-bye!
    {"GUL", 34.56, 36.42, 1.53},    // CHAT_LATER: Perhaps you'll have time to chat later.
    {"BON", 25.2, 25.76, 0.95},     // I_SAY: I say!
    {"SAV", 38.5, 40.44, 1.27},     // HARD_TO_SEE: Very hard to see in all that.
    {"SAV", 34.1, 38.56, 1.06},     // STRIPED: They're striped so they can conceal themselves in the shadow of the bamboo forest.
    {"SAV", 44.85, 47.18, 0.95},    // RARELY: They've rarely been studied in the wild.
    {"SAV", 47.19, 49.6, 0.96},     // FIRST_TO_FILM: We'll be among the first to film them.
    {"BON", 48.44, 50.72, 1.91},    // SHY: They're quite shy, don't you know.
    {"STA", 55.06, 56.84, 1.11},    // FIERCE: And they're not at all fierce.
    {"TIG", 28.32, 32.42, 1.52},    // OLD_BOY: Are you sure we're headed the right way, old boy?
    {"WIL", 14.5, 16.72, 1.20},     // WILDERNESS: This is a true wilderness area.
    {"WIL", 16.8, 20.28, 1.35},     // VEHICLES: Internal combustion vehicles are banned for miles around.
    {"NIL", 13.46, 16.2, 1.74},     // CLOSER_LOOK: I'd go for a closer look if time allowed.
    {"NIL", 6.84, 9.86, 1.02},      // SPHINX: Lovely view of the Sphinx from here, what?
    {"NIL", 16.22, 20.3, 1.26},     // CHAMBERS: Rumour has it there are secret chambers full of treasure beneath it.
    {"NIL", 23.9, 25.92, 1.40},     // MYSTERY: Adds a bit of mystery, what?
    {"NIL", 21.75, 23.3, 1.64},     // MYTH: Probably just a myth.
    {"GUL", 14.35, 16.85, 1.26},    // DEBBIE: Debbie? I say, Debbie!
    {"TAM", 42.32, 44.2, 1.25},     // SMELL: Mmm, what's that smell?
    {"TAM", 42.29, 45.8, 1.25},     // CAPYBARA: Mmm, what's that smell? Rather like capybara.
    {"STA", 65.72, 69.1, 1.15},     // SIGHTINGS: There have been numerous sightings since then, but none authenticated.
    {"STA", 62.7, 65.72, 1.50},     // EXTINCT: Afraid they've been extinct for 50 years, though.
    {"STA", 19.5, 21.62, 0.82},     // NOWHERE_ELSE: animals found nowhere else in the world!
    {"TIG", 53.92, 57.0, 1.26},     // SCIENCE: Oh, this will be a smashing breakthrough for science!
    {"BON", 37.17, 39.35, 1.27},    // COINCIDENCE: Oh, this is a smashing coincidence!
    {"TIG", 52.0, 53.95, 1.10},     // REDISCOVERED: A rediscovered species!
    {"TIG", 57.0, 60.35, 1.36},     // BONANZA: Not to mention a network ratings bonanza!
    {"STA", 61.42, 62.6, 1.16},     // PRECISELY: Precisely!
    {"WAL", 18.3, 19.3, 0.81},      // QUITE: Oh, quite!
    {"WAL", 17.72, 19.3, 0.93},     // WHAT: What? Oh, quite!
};

// Eliza's lines by file and channel, and what he says instead.
constexpr uint8_t kXa1[] = {
    HEAVENS, RARELY, FIERCE, FIRST_TO_FILM, VEHICLES, STRIPED, SMASHING_2, HARD_TO_SEE, CHAT_LATER,
    TROUSERS, HEAVENS, BYE_BYE, NOT_AWARE, SMELL, OLD_BOY, SMASHING, GOOD_SHOW
};
constexpr uint8_t kXa2[] = {
    CAPYBARA, HER_OWN, HER_OWN, HER_OWN, HER_OWN, SMASHING, GOOD_SHOW, WILDERNESS, SHY, HER_OWN,
    TROUSERS, NOT_AWARE, SMELL, HEAVENS, GOOD_ONE, GOOD_SHOW, FIERCE, SHY, SPHINX, CLOSER_LOOK,
    I_SAY, GOOD_ONE, SMASHING_2, GOOD_SHOW
};
constexpr uint8_t kXa3[] = {
    HER_OWN, HER_OWN, HER_OWN, TROUSERS, HEAVENS, HARD_TO_SEE, CHAMBERS, OLD_BOY, MYSTERY, DEBBIE,
    MYTH, GOOD_SHOW, GOOD_ONE, SMASHING, SMASHING_2, SMASHING
};
constexpr uint8_t kLongXa[] = {
    HER_OWN, SIGHTINGS, SCIENCE, NOWHERE_ELSE, EXTINCT
};

Says instead_of(uint32_t file, uint32_t channel) {
    const auto at = [&](const auto &lines) {
        return channel < std::size(lines) ? static_cast<Says>(lines[channel]) : HER_OWN;
    };
    switch (file) {
        case 1: return at(kXa1);
        case 2: return at(kXa2);
        case 3: return at(kXa3);
        case 4: return at(kLongXa);
        default: return HER_OWN;
    }
}

// Her quips by level, program and tone, and what he says instead.
struct Quips {
    uint8_t first_level, last_level;
    uint8_t program, first_tone;
    uint8_t count, lines[15];
};
constexpr Quips kQuips[] = {
    // Cover Your Tracks: 3 to 5 caught by the devils, 6 off with the eagle, 9 and 10
    // the whistle is worn out.
    {2, 3, 1, 3, 4, {FIERCE, HEAVENS, TROUSERS, SMASHING}},
    {2, 3, 1, 9, 2, {NOT_AWARE, I_SAY}},
    // Geyser Golf: 0 under par, 1 and 2 in the hole, 3 to 6 and 14 out of strokes and
    // the geyser goes off, 8 to 13 in the hole with the last stroke.
    {5, 15, 1, 0, 7, {COINCIDENCE, GOOD_SHOW, SMASHING, TROUSERS, HEAVENS, OLD_BOY, NOT_AWARE}},
    {5, 15, 1, 8, 7, {PRECISELY, GOOD_SHOW, SMASHING, SMASHING_2, QUITE, BONANZA, GOOD_ONE}},
    // Don't Be Gull-able, Debbie: 0, 2 and 4 jumping, 1, 3, 5, 6 and 11 hit by a bird,
    // the rest waiting around.
    {17, 17, 0, 6, 2, {NOTHING, NOTHING}},
    {17, 17, 1, 0, 14, {HEAVENS, I_SAY, SMASHING_2, HEAVENS, I_SAY, GOOD_ONE, TROUSERS, OLD_BOY, CLOSER_LOOK,
                        HARD_TO_SEE, SMELL, WHAT, DEBBIE, RARELY}},
    // After the Nile Crocodile: 0 to 2 armor, 3 and 4 no more of it.
    {26, 26, 1, 0, 5, {SMASHING, GOOD_SHOW, SMASHING_2, HEAVENS, TROUSERS}},
    // Raven Lunatics: 0 and 1 in the cold water, 2 and 3 on a spinning log, 4 to 6 a
    // fish goes back in, 7 to 9 thanks to the fish.
    {27, 27, 1, 0, 10, {TROUSERS, HEAVENS, I_SAY, OLD_BOY, BYE_BYE, CHAT_LATER, BYE_BYE, GOOD_SHOW, SMASHING,
                        SMASHING_2}},
    // Savannah Snarl: 3 and 4 the camouflage is gone, 5 and 6 caught.
    {28, 30, 1, 3, 4, {NOT_AWARE, I_SAY, HEAVENS, TROUSERS}},
    // Another Vine Mess: 0 to 4 grunts, 5 to 8 sap, 9 and 10 no more of it, 11 to 14 a fall.
    {32, 32, 1, 0, 15, {NOTHING, NOTHING, NOTHING, NOTHING, NOTHING, SMASHING, GOOD_SHOW, SMASHING_2, QUITE,
                        NOT_AWARE, I_SAY, TROUSERS, HEAVENS, OLD_BOY, GOOD_ONE}},
    // The Nightwalkers: 0 to 2 a light, 3 touched, 4 caught, 5 to 9 tagging them.
    {33, 34, 1, 0, 10, {SMASHING, QUITE, GOOD_SHOW, HEAVENS, TROUSERS, GOOD_ONE, BYE_BYE, SMASHING_2,
                        CHAT_LATER, GOOD_SHOW}},
};

Says instead_of_quip(uint32_t level, uint32_t program, uint32_t tone) {
    for (const Quips &q : kQuips)
        if (level >= q.first_level && level <= q.last_level && program == q.program && tone >= q.first_tone &&
            tone < uint32_t{q.first_tone} + q.count)
            return static_cast<Says>(q.lines[tone - q.first_tone]);
    return HER_OWN;
}

// What he says when a level is won. In golf he has already said it at the hole.
Says on_winning(uint32_t level) {
    switch (level) {
        case 3: return REDISCOVERED;             // Cover Your Tracks: there's the tiger
        case 17: return SMASHING;                // Don't Be Gull-able
        case 26: return GOOD_SHOW;               // After the Nile Crocodile
        case 27: return SMASHING;                // Raven Lunatics
        case 28: case 29: case 30: return COINCIDENCE;  // Savannah Snarl: there are the bongos
        case 32: return SMASHING_2;              // Another Vine Mess
        case 33: case 34: return GOOD_SHOW;      // The Nightwalkers
        default: return HER_OWN;
    }
}

// ---------------------------------------------------------------------------
// Off the disc, and ready for the mix: both sides alike, 44.1 kHz.

constexpr int kMovieChannel = 1;
constexpr double kMovieRate = 37800.0, kOutRate = 44100.0;

using Sound = std::vector<float>;

int read_sector(void *, uint32_t lba, uint8_t sector[2352]) { return psx_mod_read_disc_raw_sector(lba, sector); }

// One side, at the movie's own rate.
Sound read_movie(const Line &line) {
    const std::string file = std::string("FMV/") + line.movie + ".STR";
    uint32_t lba = 0, size = 0;
    PsxXaSound s;
    if (!psx_mod_disc_file_extent(file.c_str(), &lba, &size) ||
        !psx_xa_read_part_with(read_sector, nullptr, lba, (size + 2047) / 2048, kMovieChannel, line.from,
                               line.to - line.from, &s))
        return {};
    Sound out;
    if (s.rate == static_cast<int>(kMovieRate)) {
        out.resize(static_cast<size_t>(s.frames));
        for (int i = 0; i < s.frames; ++i)
            out[i] = 0.5f * (s.samples[i * s.channels] + s.samples[i * s.channels + s.channels - 1]);
    }
    psx_xa_free(&s);
    return out;
}

// The console plays disc sound at 0.906 of full scale, and the engine does the
// same to Eliza's lines. The gains in kLines were set against her full level.
constexpr double kDiscLevel = 0.906;

// 44.1 kHz, both sides, as loud as asked but never past full scale.
std::vector<int16_t> finish(const Sound &in, double gain) {
    float most = 0;
    for (const float v : in) most = std::max(most, std::fabs(v));
    if (most <= 0) return {};
    gain = std::min(gain, 31000.0 / most) * kDiscLevel;
    const int count = static_cast<int>(in.size());
    const auto at = [&](int i) { return in[static_cast<size_t>(std::clamp(i, 0, count - 1))]; };
    std::vector<int16_t> out(static_cast<size_t>(count * kOutRate / kMovieRate) * 2);
    for (size_t n = 0; n < out.size() / 2; ++n) {
        const double where = static_cast<double>(n) * kMovieRate / kOutRate;
        const int i = static_cast<int>(where);
        const double t = where - i;
        const double a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        const double v = b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
        out[2 * n] = out[2 * n + 1] = static_cast<int16_t>(std::clamp(std::lround(v * gain), -32768l, 32767l));
    }
    return out;
}

struct Voice {
    bool tried = false;
    std::vector<int16_t> sound;   // empty when it couldn't be read: she says hers
};
std::array<Voice, LINES> g_voice;

const std::vector<int16_t> &voice(Says says) {
    Voice &v = g_voice[says];
    if (!v.tried) {
        v.tried = true;
        v.sound = finish(read_movie(kLines[says]), kLines[says].gain);
        psx_mod_counter_add(v.sound.empty() ? "playas.voice_failed" : "playas.voice_loaded", 1);
    }
    return v.sound;
}

// ---------------------------------------------------------------------------
// The game.

bool g_through_pause = false;  // the next pause is the message at a level's end

bool is_nigel() { return smashing_playas_who() == SMASHING_PLAYAS_NIGEL; }
void give_back_the_disc() {
    g_through_pause = false;
    psx_mod_spu_replace_cd(nullptr, 0);
}
bool say(Says says) {
    if (says <= HER_OWN || says >= LINES) return false;
    const std::vector<int16_t> &sound = voice(says);
    if (sound.empty() || !psx_mod_spu_replace_cd(sound.data(), static_cast<uint32_t>(sound.size() / 2))) return false;
    g_through_pause = false;
    psx_mod_counter_add("playas.voice_lines", 1);
    return true;
}
uint32_t level_now() {
    const uint32_t state = psx_mod_read_word(kLevelState);
    return state >= 0x80010000u && state < 0x80200000u ? psx_mod_read_byte(state + 1) : 0xFFu;
}

void on_start_voice(CPUState *cpu, uint32_t) {
    if (!is_nigel() || !say(instead_of(cpu->gpr[4], cpu->gpr[5]))) give_back_the_disc();
}

void on_start_effect(CPUState *cpu, uint32_t) {
    if (!is_nigel()) return;
    const Says says = instead_of_quip(level_now(), cpu->gpr[4] & 0xFFFFu, cpu->gpr[5] & 0xFFFFu);
    if (says == HER_OWN || (says != NOTHING && !say(says))) return;
    // A voice line from the disc sets this too, but there may not have been one yet.
    if (says != NOTHING) psx_mod_spu_cd_group(kVoicesGroup);
    psx_mod_write_word(cpu->gpr[29] + 0x10, 0);
    psx_mod_write_word(cpu->gpr[29] + 0x14, 0);
}

void on_end_message(CPUState *cpu, uint32_t) {
    if (!is_nigel()) return;
    if (cpu->gpr[5] == kWon && say(on_winning(level_now()))) psx_mod_spu_cd_group(kVoicesGroup);
    g_through_pause = true;
}

// Her line is over: let him finish his, unless the game cut hers off or paused.
void on_end_voice(CPUState *cpu, uint32_t) {
    const uint8_t state = psx_mod_read_byte(kVoiceState);
    if (cpu->gpr[31] == kReturnPause && g_through_pause) {
        g_through_pause = false;
        return;
    }
    if (cpu->gpr[31] == kReturnPause ||
        (cpu->gpr[31] == kReturnCutOff && (state == kStateStarting || state == kStatePlaying)))
        give_back_the_disc();
}

void on_play_movie(CPUState *, uint32_t) { give_back_the_disc(); }

// A save state may come back to the middle of a line of hers. His isn't in it,
// and hers is not to be heard: a moment of silence, until the next line.
void on_savestate() {
    give_back_the_disc();
    if (!is_nigel() || psx_mod_read_byte(kVoiceState) == kStateIdle) return;
    const uint32_t sector = psx_mod_read_word(kVoiceSector), channel = psx_mod_read_word(kVoiceChannel);
    for (uint32_t file = 1; file <= 4; ++file)
        if (psx_mod_read_word(kVoiceFiles + 4 * file) == sector && instead_of(file, channel) != HER_OWN) {
            const int16_t silence[2] = {0, 0};
            psx_mod_spu_replace_cd(silence, 1);
        }
}

PSX_MOD_CONSTRUCTOR(smashing_playas_voice_register) {
    psx_mod_register_savestate_plugin(kPluginId, on_savestate);
    psx_mod_register_function_entry_plugin(kPluginId, kFnStartVoice, on_start_voice);
    psx_mod_register_function_entry_plugin(kPluginId, kFnEndVoice, on_end_voice);
    psx_mod_register_function_entry_plugin(kPluginId, kFnStartEffect, on_start_effect);
    psx_mod_register_function_entry_plugin(kPluginId, kFnEndMessage, on_end_message);
    psx_mod_register_function_entry_plugin(kPluginId, kFnPlayMovie, on_play_movie);
}

}  // namespace

void smashing_playas_voice_prepare() {
    for (int says = HER_OWN + 1; says < LINES; ++says) voice(static_cast<Says>(says));
}

void smashing_playas_voice_reset() { g_voice = {}; }
