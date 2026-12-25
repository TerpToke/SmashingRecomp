// smashing_playlog.cpp -- Play log (mod "Play log", Diagnostics, off by
// default): checks the launcher's Hidden Finds against the running game.
//
// The Hidden Finds were judged unused by reading the disc and the code. This
// is the other half of the proof. While you play, it notes what the game
// really draws and plays, and recognises each thing by a checksum of its
// contents in memory, so a find that comes back under another name or from
// another file is still caught. Turned off, none of this runs.
//
// It watches the one routine everything of a kind passes through, read from
// the SLUS-01128 main program:
//
//   0x8001961C  draws a model (a0): which model, and in which pose
//   0x80049EE0  starts a sound on a voice, for effects and music alike
//   0x80025B94  starts a voice line: a0 = file, a1 = channel
//   0x80047930, 0x80047C30  open a tune (a0), by its two kinds
//   0x8005443C  unpacks a full-screen picture (a0)
//   0x8001E3DC  sets up a character or thing (a0), by name
//   0x800121E8  makes a sparkle or spray: a0 = kind
//   0x8001D2D0  once per game frame: the level, its backdrop, the time
//
// It only reads: no game memory, timing or input changes. Every thing is
// written down once per visit to a level, so a frame costs a few lookups.
//
// Two files beside the exe, like smashing.ini:
//   hidden-finds-log.txt  the result, in plain words
//   hidden-finds-log.dat  what was seen, added up over all sessions
// The result is worked out again from the .dat every time, so a newer table
// (tools/playlog_table.py) also judges what was seen before it.
//
// Each thing keeps the levels it was seen in twice: levels the game led to by
// itself, and levels opened from Level select. A level is the same either way,
// so both count, except in the four levels nothing in the game leads to.
#include "smashing_ants.h"
#include "smashing_crossroads.h"
#include "smashing_levelselect.h"

#include "cpu_state.h"
#include "mod_plugins.h"

#include <atomic>
#include <bitset>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

enum Kind { MODEL, MOVE, PICTURE, TUNE, PAD, VOICE, KIND_COUNT };
struct Find { Kind kind; const char *name; };
struct KnownModel { uint64_t key; const char *name; };
struct KnownBank { uint64_t key; const char *name; };
struct KeyFind { uint64_t key; int find; };
struct ToneFind { uint64_t bank; uint32_t slot; int find; };   // 0x10000: a sample number
struct VoiceFind { const char *file; int channel; int find; };
#include "smashing_playlog_table.inc"

constexpr const char *kPluginId = "slus-01128.diagnostics.playlog";
constexpr const char *kDataHead = "smashing-playlog 1";

constexpr uint32_t kFnDrawModel = 0x8001961Cu;
constexpr uint32_t kFnStartSound = 0x80049EE0u;
constexpr uint32_t kFnStartVoice = 0x80025B94u;
constexpr uint32_t kFnOpenTunes = 0x80047930u;
constexpr uint32_t kFnOpenTune = 0x80047C30u;
constexpr uint32_t kFnPicture = 0x8005443Cu;
constexpr uint32_t kFnSpawn = 0x8001E3DCu;
constexpr uint32_t kFnSparks = 0x800121E8u;
constexpr uint32_t kFnFrame = 0x8001D2D0u;

constexpr uint32_t kLevelStatePtr = 0x8008DA88u;  // +1 level, +3 backdrop, +4 won, +0x18 bits 0-1 changing, +0x1D next level
constexpr uint32_t kVoiceFiles = 0x80061C14u;     // first sector of each voice file
constexpr uint32_t kSparkKinds = 0x80060784u;     // 0x68 bytes each, name at +2
constexpr uint32_t kSparkCount = 24;
// The sound library's current voice: tone table, program row, tone, sample.
constexpr uint32_t kToneTable = 0x800FD830u;
constexpr uint32_t kSoundRow = 0x800FD697u;
constexpr uint32_t kSoundTone = 0x800FD69Cu;
constexpr uint32_t kSoundBody = 0x800FD6A6u;
constexpr uint32_t kBankTones = 0x820u;           // the tone table's place in a bank's header

constexpr int kLevels = SMASHING_LEVEL_COUNT;
constexpr int kFirstMenu = 35;                    // from here on: maps, menus and the intro
constexpr uint64_t bit(int level) { return 1ull << level; }
// Nothing in the game leads to these: two golf tests, the Sphinx room with no
// door, and the crossroads. What is seen only there is still a hidden find.
constexpr uint64_t kNoWayIn = bit(14) | bit(15) | bit(23) | bit(36);

// The voice files' first sectors, on the one disc Smashing accepts.
constexpr struct { uint32_t sector; const char *name; } kVoiceFileNames[] = {
    {20606, "XA1"}, {21502, "XA2"}, {22334, "XA3"}, {23518, "LONGXA"}};

// The things the note "Names without a place" lists.
constexpr const char *kUnplaced[] = {"ball", "sthrone", "vinesapi", "coal0", "coal1", "coal2",
                                     "coal3", "coalvis0", "coalvis1", "coalvis2", "coalvis3",
                                     "elizalion"};

// ---------------------------------------------------------------------------
// What was seen. Written by the emulation thread, saved by the worker.

struct Seen { uint64_t visits = 0, door = 0, select = 0; };  // the last two: a bit per level
using Poses = std::bitset<1024>;
struct Record {
    std::map<std::string, Seen> seen;       // "voice XA2 4", "model NIGEL", ...
    std::map<std::string, Poses> poses;     // by model
    double seconds[kLevels] = {};
    unsigned sessions = 0;
};

std::mutex g_lock;            // guards g_record and g_dirty
Record g_record;
bool g_dirty = false;
std::atomic<bool> g_save_soon{false};   // a level opened: write it down now, in case it crashes

// ---------------------------------------------------------------------------
// Checksums, the same as tools/playlog_table.py computes from the disc

struct Sum {
    uint64_t h = 0xCBF29CE484222325ull;
    void byte(uint8_t b) { h = (h ^ b) * 0x100000001B3ull; }
    void ram(uint32_t at, uint32_t bytes) {
        for (uint32_t i = 0; i < bytes; ++i) byte(psx_mod_read_byte(at + i));
    }
};

// In main memory, so a bad pointer is never followed.
bool in_ram(uint32_t a) { return (a & 0x1FFFFFFFu) >= 0x10000u && (a & 0x1FFFFFFFu) < 0x200000u; }

constexpr uint32_t kMaxParts = 256;
uint32_t part_count(uint32_t model) {
    const uint32_t n = psx_mod_read_word(model + 4);
    return n <= kMaxParts ? n : 0;
}

// The part's matrix in a pose, or 0 if it never moves.
uint32_t part_matrix(uint32_t part, uint32_t pose) {
    const uint32_t count = psx_mod_read_half(part + 14);
    const uint32_t base = count ? psx_mod_read_word(part + 16) : 0;
    if (!in_ram(base)) return 0;
    return base + count * 2 + psx_mod_read_half(base + 2 * (pose < count ? pose : count - 1)) * 32u;
}

uint64_t model_sum(uint32_t model) {
    Sum s;
    s.ram(model + 4, 12);
    const uint32_t parts = part_count(model);
    for (uint32_t k = 0; k < parts; ++k) {
        const uint32_t part = psx_mod_read_word(model + 60 + 4 * k);
        if (!in_ram(part)) return 0;
        s.ram(part, 12);
        s.ram(part + 14, 2);
        const uint32_t mesh = psx_mod_read_word(part + 68);
        const uint32_t verts = psx_mod_read_half(part + 8);
        if (in_ram(mesh)) s.ram(mesh, 8 * (verts < 4 ? verts : 4));
        if (const uint32_t m = part_matrix(part, 0)) s.ram(m, 32);
    }
    const uint32_t palettes = psx_mod_read_word(model + 12), at = psx_mod_read_word(model + 52);
    for (uint32_t k = 0; k < palettes && k < 256 && in_ram(at); ++k) s.ram(at + 48 * k, 32);
    return s.h;
}

uint64_t pose_sum(uint32_t model, uint32_t pose) {
    Sum s;
    const uint32_t parts = part_count(model);
    for (uint32_t k = 0; k < parts; ++k) {
        const uint32_t part = psx_mod_read_word(model + 60 + 4 * k);
        if (!in_ram(part)) return 0;
        if (const uint32_t m = part_matrix(part, pose)) s.ram(m, 18);
        const uint32_t frames = psx_mod_read_half(part + 20);
        if (!pose || !frames) continue;
        const uint32_t table = psx_mod_read_word(part + 60);
        if (!in_ram(table)) return 0;
        const uint32_t at = table + psx_mod_read_word(table + 4 * (pose < frames ? pose : frames - 1));
        if (in_ram(at) && psx_mod_read_half(at)) s.ram(at + 4, 4u * psx_mod_read_half(part + 8));
    }
    return s.h;
}

// The pose the model is set to, the way 0x8001A8E8 finds it.
uint32_t current_pose(uint32_t model) {
    const uint32_t table = psx_mod_read_word(model + 24);
    if (!in_ram(table)) return 0;
    const uint32_t frames = psx_mod_read_word(table + 8u * psx_mod_read_half(model + 20) + 20);
    const uint32_t at = frames + (uint32_t)psx_mod_read_half(model + 22) * psx_mod_read_half(table + 6);
    return in_ram(at) ? psx_mod_read_half(at) : 0;
}

// ---------------------------------------------------------------------------
// Where the player is (emulation thread)

struct DrawnModel { std::string name; Poses poses; uint32_t mark[4]; int sequence = -1; };

struct Visit {
    int level = -1;
    bool select = false;             // opened from Level select
    unsigned jumps = 0;              // Level select jumps known about
    bool restored = false;           // a save state was loaded: how we got here is unknown
    std::unordered_set<uint64_t> noted;                 // already written down this visit
    std::unordered_map<uint32_t, DrawnModel> models;    // by address
    std::chrono::steady_clock::time_point last_frame;
    bool timing = false;
} g_visit;

// False until the game has set up its first level.
bool update_visit() {
    const uint32_t state = psx_mod_read_word(kLevelStatePtr);
    if (!in_ram(state)) return false;
    const int level = psx_mod_read_byte(state + 1);
    if (level >= kLevels) return false;
    int target = -1;
    const unsigned jumps = smashing_levelselect_jumps(&target);
    const bool jumped = jumps != g_visit.jumps && level == target;
    if (level == g_visit.level && !jumped) return true;
    // Our crossroads mod leads there too, which says nothing about the game.
    g_visit.select = jumped || g_visit.restored ||
                     (level == SMASHING_LEVEL_CROSSROADS && smashing_crossroads_home());
    g_visit.restored = false;
    if (jumped) g_visit.jumps = jumps;
    g_visit.level = level;
    g_visit.noted.clear();
    g_visit.models.clear();
    return true;
}

void note(const std::string &what) {
    std::lock_guard<std::mutex> lock(g_lock);
    Seen &s = g_record.seen[what];
    ++s.visits;
    (g_visit.select ? s.select : s.door) |= bit(g_visit.level);
    g_dirty = true;
}

// True the first time this visit; `tag` keeps the kinds apart.
bool fresh(uint64_t tag, uint64_t value) {
    return g_visit.noted.insert(value * 0x9E3779B97F4A7C15ull ^ tag).second;
}

std::string hex(uint64_t v) {
    char buf[17];
    std::snprintf(buf, sizeof buf, "%016llx", (unsigned long long)v);
    return buf;
}

template <class T, size_t N>
std::string name_of(const T (&table)[N], uint64_t key) {
    for (const T &row : table) if (row.key == key) return row.name;
    return "?" + hex(key);
}

// Text in game memory: a name of letters, digits and a few marks.
std::string guest_name(uint32_t at, uint32_t most) {
    std::string s;
    for (uint32_t i = 0; i < most; ++i) {
        char c = (char)psx_mod_read_byte(at + i);
        if (!c) break;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        const bool plain = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        s += plain ? c : '.';
    }
    return s;
}

// ---------------------------------------------------------------------------
// Hooks (emulation thread, read only)

void on_draw_model(CPUState *cpu, uint32_t) {
    const uint32_t model = cpu->gpr[4];
    if (!in_ram(model) || !update_visit()) return;
    // Trying a level again loads it again: these tell if the address has a new model.
    const uint32_t mark[4] = {psx_mod_read_word(model + 4), psx_mod_read_word(model + 16),
                              psx_mod_read_word(model + 24), psx_mod_read_word(model + 60)};
    auto found = g_visit.models.find(model);
    if (found == g_visit.models.end() || std::memcmp(found->second.mark, mark, sizeof mark)) {
        if (!part_count(model)) return;
        const uint64_t sum = model_sum(model);
        found = g_visit.models.insert_or_assign(model, DrawnModel{name_of(kModels, sum), {}, {}, -1}).first;
        std::memcpy(found->second.mark, mark, sizeof mark);
        if (fresh('m', sum)) note("model " + found->second.name);
    }
    DrawnModel &drawn = found->second;
    const int sequence = in_ram(psx_mod_read_word(model + 24)) ? psx_mod_read_half(model + 20) : -1;
    if (sequence >= 0 && sequence != drawn.sequence) {
        drawn.sequence = sequence;
        Sum id;
        for (char c : drawn.name) id.byte((uint8_t)c);
        if (fresh('q', id.h + (uint64_t)sequence)) note("move " + drawn.name + " " + std::to_string(sequence));
    }
    const uint32_t pose = current_pose(model);
    if (pose >= drawn.poses.size() || drawn.poses[pose]) return;
    drawn.poses.set(pose);
    {
        std::lock_guard<std::mutex> lock(g_lock);
        Poses &all = g_record.poses[drawn.name];
        if (!all[pose]) { all.set(pose); g_dirty = true; }
    }
    const uint64_t sum = pose_sum(model, pose);
    for (const KeyFind &f : kPoseFinds)
        if (f.key == sum) { if (fresh('p', sum)) note("pose " + hex(sum)); break; }
}

void on_start_sound(CPUState *, uint32_t) {
    const uint32_t tones = psx_mod_read_word(kToneTable);
    const uint32_t bank = tones - kBankTones;
    if (!in_ram(bank) || psx_mod_read_word(bank) != 0x56414270u /* "pBAV" */ || !update_visit()) return;
    const uint32_t slot = psx_mod_read_byte(kSoundRow) * 16u + psx_mod_read_byte(kSoundTone);
    const uint32_t body = psx_mod_read_half(kSoundBody);
    if (!fresh('t', (uint64_t)bank << 32 | body << 16 | slot)) return;
    Sum s;
    s.ram(bank + 18, 6);
    const uint32_t rows = psx_mod_read_half(bank + 18);
    for (uint32_t i = 0; i < rows * 16 && i < 128 * 16; ++i) s.ram(tones + 32 * i, 24);
    const std::string name = name_of(kBanks, s.h);
    note("tone " + name + " " + std::to_string(slot));
    note("sample " + name + " " + std::to_string(body));
}

void on_start_voice(CPUState *cpu, uint32_t) {
    if (!update_visit() || cpu->gpr[4] > 7) return;
    const uint32_t sector = psx_mod_read_word(kVoiceFiles + 4 * cpu->gpr[4]);
    std::string file = "?" + std::to_string(sector);
    for (const auto &f : kVoiceFileNames) if (f.sector == sector) file = f.name;
    if (fresh('v', (uint64_t)sector << 32 | cpu->gpr[5]))
        note("voice " + file + " " + std::to_string(cpu->gpr[5]));
}

void on_open_tune(CPUState *cpu, uint32_t) {
    const uint32_t at = cpu->gpr[4];
    if (!in_ram(at) || !update_visit()) return;
    Sum s;
    s.ram(at, 256);
    if (fresh('s', s.h)) note("tune " + hex(s.h) + " " + name_of(kTunes, s.h));
}

void on_picture(CPUState *cpu, uint32_t) {
    const uint32_t at = cpu->gpr[4];
    if (!in_ram(at) || !update_visit()) return;
    Sum s;
    s.ram(at, 64);
    if (fresh('i', s.h)) note("picture " + hex(s.h));
}

void on_spawn(CPUState *cpu, uint32_t) {
    const uint32_t entity = cpu->gpr[4];
    if (!in_ram(entity) || !update_visit() || !fresh('c', entity)) return;
    note("thing " + guest_name(entity + 12, 16));
}

void on_sparks(CPUState *cpu, uint32_t) {
    const uint32_t kind = cpu->gpr[4];
    if (smashing_ants_starting()) return;   // our own, not the game's
    if (kind >= kSparkCount || !update_visit() || !fresh('k', kind)) return;
    note("sparks " + guest_name(kSparkKinds + 0x68 * kind + 2, 16));
}

void on_frame(CPUState *, uint32_t) {
    int target;
    const bool jumping = smashing_levelselect_jumps(&target) != g_visit.jumps;
    if (!update_visit()) return;
    const uint32_t state = psx_mod_read_word(kLevelStatePtr);
    if (psx_mod_read_word(state + 0x18) & 3u) {  // on its way to another level
        // Won, a checkpoint, or on to the next part. Quitting goes to the Comvee
        // and trying again to the same level, both without the won mark.
        const int next = psx_mod_read_byte(state + 0x1D);
        const bool won = psx_mod_read_half(state + 4) != 0;
        if (!jumping && (won || (next < kFirstMenu && next != g_visit.level)) && fresh('e', 0))
            note("end " + std::to_string(g_visit.level));
        return;
    }
    if (fresh('l', 0)) {
        note("level " + std::to_string(g_visit.level));
        g_save_soon = true;
    }
    const uint32_t view = psx_mod_read_byte(state + 3);
    if (fresh('b', view)) note("view " + std::to_string(g_visit.level) + " " + std::to_string(view));

    const auto now = std::chrono::steady_clock::now();
    const double step = std::chrono::duration<double>(now - g_visit.last_frame).count();
    g_visit.last_frame = now;
    // A longer gap is the menu or a load, not play.
    if (g_visit.timing && step < 0.25) {
        std::lock_guard<std::mutex> lock(g_lock);
        g_record.seconds[g_visit.level] += step;
        g_dirty = true;
    }
    g_visit.timing = true;
}

// ---------------------------------------------------------------------------
// The files

namespace fs = std::filesystem;

fs::path beside_exe(const char *name) {
    fs::path exe;
#if defined(_WIN32)
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    if (n && n < sizeof buf / sizeof buf[0]) exe = fs::path(std::wstring(buf, n));
#else
    std::error_code none;
    exe = fs::read_symlink("/proc/self/exe", none);
#endif
    return exe.parent_path() / name;
}

std::string ranges(const Poses &p) {
    std::string out;
    for (size_t a = 0; a < p.size(); ++a) {
        if (!p[a]) continue;
        size_t b = a;
        while (b + 1 < p.size() && p[b + 1]) ++b;
        out += (out.empty() ? "" : " ") + std::to_string(a) + (b > a ? "-" + std::to_string(b) : "");
        a = b;
    }
    return out;
}

std::string data_text(const Record &r) {
    std::ostringstream o;
    o << kDataHead << "\nsessions " << r.sessions << '\n';
    for (int i = 0; i < kLevels; ++i)
        if (r.seconds[i] > 0) o << "time " << i << ' ' << (long long)(r.seconds[i] * 1000) << '\n';
    for (const auto &m : r.poses) o << "poses " << m.first << ' ' << ranges(m.second) << '\n';
    for (const auto &s : r.seen)
        o << "seen " << s.second.visits << ' ' << hex(s.second.door) << ' ' << hex(s.second.select)
          << ' ' << s.first << '\n';
    return o.str();
}

// False if the file is not ours to add to.
bool read_data(std::istream &in, Record &r) {
    std::string line;
    if (!std::getline(in, line) || line.rfind(kDataHead, 0) != 0) return false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream s(line);
        std::string word;
        s >> word;
        if (word == "sessions") {
            s >> r.sessions;
        } else if (word == "time") {
            int level = -1;
            double ms = 0;
            if (s >> level >> ms && level >= 0 && level < kLevels) r.seconds[level] = ms / 1000;
        } else if (word == "poses") {
            std::string name;
            s >> name;
            while (s >> word) {
                unsigned a = 0, b = 0;
                const int n = std::sscanf(word.c_str(), "%u-%u", &a, &b);
                if (n == 1) b = a;
                for (; n >= 1 && a <= b && a < 1024; ++a) r.poses[name].set(a);
            }
        } else if (word == "seen") {
            Seen v;
            std::string what;
            if (s >> std::dec >> v.visits >> std::hex >> v.door >> v.select && std::getline(s >> std::ws, what))
                r.seen[what] = v;
        }
    }
    return true;
}

// Written whole beside the old one, then swapped in, so a crash or a full disk
// never costs what was already saved.
bool write_file(const char *name, const std::string &text) {
    const fs::path to = beside_exe(name);
    fs::path part = to;
    part += ".part";
    {
        std::ofstream f(part, std::ios::binary | std::ios::trunc);
        f << text;
        f.close();
        if (!f) return false;
    }
    std::error_code failed;
    fs::rename(part, to, failed);
    return !failed;
}

// ---------------------------------------------------------------------------
// The result

const SmashingLevelEntry *level_entry(int id) {
    for (const SmashingLevelEntry &e : smashing_level_entries) if (e.id == id) return &e;
    return nullptr;
}
std::string level_label(int id) {
    const SmashingLevelEntry *e = level_entry(id);
    return e ? e->label : "level " + std::to_string(id);
}
std::string level_labels(uint64_t levels) {
    std::string out;
    for (int i = 0; i < kLevels; ++i)
        if (levels & bit(i)) out += (out.empty() ? "" : ", ") + level_label(i);
    return out;
}

struct Finding { std::string name; uint64_t used = 0, hidden = 0; };  // levels it was seen in

void add(Finding &f, const Record &r, const std::string &what) {
    const auto s = r.seen.find(what);
    if (s == r.seen.end()) return;
    // Reached by the game itself, a "no way in" level has a way in after all.
    f.used |= s->second.door | (s->second.select & ~kNoWayIn);
    f.hidden |= s->second.select & kNoWayIn;
}

std::vector<Finding> judge(const Record &r) {
    static const char *const kKindNames[KIND_COUNT] = {"model", "move", "picture", "tune", "sound", "voice line"};
    std::vector<Finding> out;
    for (const Find &f : kFinds) out.push_back({std::string(f.name) + " (" + kKindNames[f.kind] + ")", 0, 0});
    for (const KeyFind &k : kModelFinds) add(out[k.find], r, "model " + name_of(kModels, k.key));
    for (const KeyFind &k : kPoseFinds) add(out[k.find], r, "pose " + hex(k.key));
    for (const KeyFind &k : kPictureFinds) add(out[k.find], r, "picture " + hex(k.key));
    for (const KeyFind &k : kTuneFinds) add(out[k.find], r, "tune " + hex(k.key) + " " + name_of(kTunes, k.key));
    for (const VoiceFind &v : kVoiceFinds) add(out[v.find], r, std::string("voice ") + v.file + " " + std::to_string(v.channel));
    for (const ToneFind &t : kToneFinds)
        add(out[t.find], r, (t.slot & 0x10000 ? "sample " : "tone ") + name_of(kBanks, t.bank) + " " +
                                std::to_string(t.slot & 0xFFFF));

    // The notes that can be caught in the act.
    auto way_in = [&](const char *title, std::initializer_list<int> levels) {
        Finding f{std::string(title) + " (note)", 0, 0};
        for (int level : levels) {
            const auto s = r.seen.find("level " + std::to_string(level));
            if (s != r.seen.end()) f.used |= s->second.door;
        }
        out.push_back(f);
    };
    way_in("The first golf hole", {14, 15});
    way_in("The room with no way in", {23});
    way_in("The crossroads", {36});
    Finding things{"Names without a place (note)", 0, 0}, sparks{"Sparks nobody lit (note)", 0, 0};
    for (const char *name : kUnplaced) add(things, r, std::string("thing ") + name);
    for (const auto &s : r.seen)
        if (s.first.rfind("sparks ", 0) == 0 && s.first != "sparks geyser" && s.first != "sparks steam")
            add(sparks, r, s.first);
    out.push_back(things);
    out.push_back(sparks);
    return out;
}

std::string duration(double seconds) {
    if (seconds < 60) return std::to_string((int)seconds) + " s";
    const long minutes = (long)(seconds / 60 + 0.5);
    if (minutes < 60) return std::to_string(minutes) + " min";
    return std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
}

// What the log caught, the game's ordinary things included: a kind it never
// catches proves nothing about the finds of that kind.
struct Caught { const char *what, *one, *many; };
constexpr Caught kCaught[] = {{"model ", "model", "models"}, {"move ", "move", "moves"},
                              {"tone ", "sound", "sounds"}, {"voice ", "voice line", "voice lines"},
                              {"tune ", "tune", "tunes"}, {"picture ", "picture", "pictures"}};

bool known(const std::string &what) {
    if (what.rfind("model ?", 0) == 0)  // noted before the table had it
        return name_of(kModels, std::strtoull(what.c_str() + 7, nullptr, 16))[0] != '?';
    if (what.rfind("picture ", 0) != 0) return what.find('?') == std::string::npos;
    const uint64_t h = std::strtoull(what.c_str() + 8, nullptr, 16);
    for (uint64_t k : kBackdrops) if (k == h) return true;
    for (const KeyFind &k : kPictureFinds) if (k.key == h) return true;
    return false;
}

struct Count { int all = 0, known = 0; };
Count count(const Record &r, const char *what, uint64_t levels) {
    Count n;
    for (auto s = r.seen.lower_bound(what); s != r.seen.end() && s->first.rfind(what, 0) == 0; ++s)
        if ((s->second.door | s->second.select) & levels) { ++n.all; n.known += known(s->first); }
    return n;
}

std::string result_text(const Record &r) {
    const std::vector<Finding> finds = judge(r);
    size_t used = 0;
    for (const Finding &f : finds) used += f.used != 0;
    double total = 0;
    for (double s : r.seconds) total += s;

    std::ostringstream list;
    int levels = 0, ended = 0, opened = 0, menus = 0, reached = 0;
    std::string section;
    for (const SmashingLevelEntry &e : smashing_level_entries) {
        if (bit(e.id) & kNoWayIn) continue;
        const char *slash = std::strrchr(e.section, '/');
        const std::string here = slash ? slash + 1 : e.section;
        if (here != section) list << here << '\n';
        section = here;
        const std::string id = std::to_string(e.id);
        const auto s = r.seen.find("level " + id);
        const bool been = s != r.seen.end(), menu = e.id >= kFirstMenu;
        const bool door = been && s->second.door, end = r.seen.count("end " + id) != 0;
        (menu ? menus : levels) += 1;
        ended += !menu && end;
        reached += menu && door;
        opened += !menu && been && !end;
        if (!been) {
            list << "  [ ] " << e.label << ": not opened\n";
            continue;
        }
        const int views = count(r, ("view " + id + " ").c_str(), ~0ull).all;
        list << (end || (menu && door) ? "  [x] " : "  [-] ") << e.label << ": "
             << (menu ? (door ? "reached by playing, " : "opened, ") : end ? "played to the end, " : "only opened, ")
             << duration(r.seconds[e.id]) << ", " << views << " of " << (int)kLevelViews[e.id]
             << (kLevelViews[e.id] == 1 ? " view" : " views") << (door ? "" : ", from Level select only")
             << "\n        caught: ";
        bool any = false;
        for (const Caught &c : kCaught) {
            const int n = count(r, c.what, bit(e.id)).all;
            if (n) list << (any ? ", " : "") << n << ' ' << (n == 1 ? c.one : c.many);
            any |= n != 0;
        }
        list << (any ? "\n" : "nothing\n");
    }

    char when[32] = "";
    const std::time_t now = std::time(nullptr);
    if (const std::tm *t = std::localtime(&now)) std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", t);

    std::ostringstream o;
    o << "SMASHING PLAY LOG: THE HIDDEN FINDS\n\n"
      << "Updated " << when << ". " << r.sessions << (r.sessions == 1 ? " session, " : " sessions, ")
      << duration(total) << " in the game.\n\n";

    if (used) {
        o << "THE GAME USED " << used << " OF THE " << finds.size() << ". These are not lost after all:\n";
        for (const Finding &f : finds)
            if (f.used) o << "  " << f.name << ": " << level_labels(f.used) << '\n';
        o << '\n';
    } else {
        o << "NONE OF THE " << finds.size() << " FINDS HAS TURNED UP" << (ended < levels ? " YET" : "") << ".\n";
    }
    o << "Levels played to the end: " << ended << " of " << levels << ". Only opened: " << opened
      << ".\nMaps and menus reached by playing: " << reached << " of " << menus << ".\n";
    if (ended < levels) o << "Until every level is played to the end, a find that hasn't turned up still might.\n";

    bool heading = false;
    for (const Finding &f : finds) {
        if (f.used || !f.hidden) continue;
        if (!heading) o << "\nSeen only where nothing in the game leads, so still hidden:\n";
        heading = true;
        o << "  " << f.name << ": " << level_labels(f.hidden) << '\n';
    }

    o << "\nIS THE LOG WORKING?\n"
         "What it caught so far, the game's ordinary things included:\n";
    for (const Caught &c : kCaught) {
        const Count n = count(r, c.what, ~0ull);
        o << "  " << c.many << ": " << n.all;
        if (!n.all) o << ". Until this is above 0, the log says nothing about lost " << c.many << '.';
        else if (n.known < n.all) o << ", " << n.all - n.known << " of them not recognised";
        o << '\n';
    }

    o << "\nLEVEL BY LEVEL\n"
         "[x] played to the end  [-] only opened  [ ] not opened\n"
      << list.str();

    o << "\nHOW TO READ THIS\n"
         "A find the game uses was never lost, and one catch is proof. A find that hasn't\n"
         "turned up is only as sure as the levels played to the end above. Finish them, lose\n"
         "them, stand still a while, and try the odd corners.\n"
         "What a level shows counts the same when you open it from Level select. That skips\n"
         "what happens on the way in, so each level still wants one visit the normal way.\n"
         "\nFOUND ONE, OR FINISHED A FEW LEVELS? SEND THIS FILE\n"
         "https://github.com/TerpToke/SmashingRecomp/issues/new?template=play_log.yml\n"
         "It holds what you see here and nothing about you or your PC.\n";
    return o.str();
}

// ---------------------------------------------------------------------------
// Saving: a thread of its own, so the game never waits for the disk

class Saver {
public:
    void start() {
        if (thread_.joinable()) return;
        stop_ = false;
        thread_ = std::thread([this] { run(); });
    }
    void stop() {
        {
            std::lock_guard<std::mutex> lock(wake_lock_);
            stop_ = true;
        }
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
    }
    ~Saver() { stop(); }

private:
    void run() {
        std::unique_lock<std::mutex> lock(wake_lock_);
        for (int seconds = 1;; ++seconds) {
            const bool stopping = wake_.wait_for(lock, std::chrono::seconds(1), [this] { return stop_; });
            if (stopping || g_save_soon.exchange(false) || seconds >= 10) {
                save();
                seconds = 0;
            }
            if (stopping) return;
        }
    }
    static void save() {
        Record copy;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            if (!g_dirty) return;
            copy = g_record;
            g_dirty = false;
        }
        const bool kept = write_file("hidden-finds-log.dat", data_text(copy));
        if (write_file("hidden-finds-log.txt", result_text(copy)) && kept) return;
        std::lock_guard<std::mutex> lock(g_lock);
        g_dirty = true;   // try again next time
    }

    std::mutex wake_lock_;
    std::condition_variable wake_;
    bool stop_ = false;
    std::thread thread_;
};
Saver g_saver;   // after g_record and g_lock: stops, and saves, before they go

void on_activate() {
    Record r;
    const fs::path path = beside_exe("hidden-finds-log.dat");
    bool ours = true;
    {
        std::ifstream f(path, std::ios::binary);
        if (f) ours = read_data(f, r);
    }
    if (!ours) {   // not a file we can read: keep it, and start a new one
        std::error_code ignored;
        fs::rename(path, beside_exe("hidden-finds-log.old"), ignored);
    }
    ++r.sessions;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_record = std::move(r);
        g_dirty = true;
    }
    g_visit = Visit{};
    int target;
    g_visit.jumps = smashing_levelselect_jumps(&target);
    g_saver.start();
}

void on_session_reset() { g_saver.stop(); }

void on_savestate() {
    g_visit.restored = true;
    g_visit.level = -1;
    g_visit.timing = false;
}

PSX_MOD_CONSTRUCTOR(smashing_playlog_register) {
    psx_mod_register_activation_plugin(kPluginId, on_activate);
    psx_mod_register_session_reset_plugin(kPluginId, on_session_reset);
    psx_mod_register_savestate_plugin(kPluginId, on_savestate);
    psx_mod_register_function_entry_plugin(kPluginId, kFnDrawModel, on_draw_model);
    psx_mod_register_function_entry_plugin(kPluginId, kFnStartSound, on_start_sound);
    psx_mod_register_function_entry_plugin(kPluginId, kFnStartVoice, on_start_voice);
    psx_mod_register_function_entry_plugin(kPluginId, kFnOpenTunes, on_open_tune);
    psx_mod_register_function_entry_plugin(kPluginId, kFnOpenTune, on_open_tune);
    psx_mod_register_function_entry_plugin(kPluginId, kFnPicture, on_picture);
    psx_mod_register_function_entry_plugin(kPluginId, kFnSpawn, on_spawn);
    psx_mod_register_function_entry_plugin(kPluginId, kFnSparks, on_sparks);
    psx_mod_register_function_entry_plugin(kPluginId, kFnFrame, on_frame);
}

}  // namespace
