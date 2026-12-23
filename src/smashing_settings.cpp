// smashing_settings.cpp -- see smashing_settings.h.
#include "smashing_settings.h"
#include "smashing_sound.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

// Off until the player turns it on (F10 > System): it shows their activity
// to their Discord friends, so it is opt-in like every outward-facing feature.
std::atomic<int> g_discord{0};
std::atomic<int> g_overlay{0};
std::atomic<int> g_debug_panel{0};
std::atomic<int> g_gpu{0};
std::atomic<int> g_gpu_written{-1};
std::atomic<int> g_volume[SMASHING_VOLUME_COUNT] = {{100}, {100}, {100}};
std::atomic<int> g_background{SMASHING_BACKGROUND_KEEP_PLAYING};
std::atomic<int> g_pause_in_menu{1};
std::once_flag g_loaded;
std::mutex g_save_lock;

int percent(int v) { return v < 0 ? 0 : (v > 100 ? 100 : v); }
int background(int v) {
    return v < 0 || v > SMASHING_BACKGROUND_PAUSE ? SMASHING_BACKGROUND_KEEP_PLAYING : v;
}

#if defined(_WIN32)
std::wstring settings_path() {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    if (!n || n >= sizeof buf / sizeof buf[0]) return L"smashing.ini";
    std::wstring path(buf, n);
    const size_t slash = path.find_last_of(L"\\/");
    return (slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1)) + L"smashing.ini";
}
FILE *open_settings(const wchar_t *mode) { return _wfopen(settings_path().c_str(), mode); }
#else
std::string settings_path() {
    char buf[4096];
#if defined(__linux__)
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
#else
    const ssize_t n = -1;
#endif
    if (n <= 0) return "smashing.ini";
    std::string path(buf, (size_t)n);
    const size_t slash = path.find_last_of('/');
    return (slash == std::string::npos ? std::string() : path.substr(0, slash + 1)) + "smashing.ini";
}
FILE *open_settings(const char *mode) { return std::fopen(settings_path().c_str(), mode); }
#endif

void load() {
#if defined(_WIN32)
    FILE *f = open_settings(L"rb");
#else
    FILE *f = open_settings("rb");
#endif
    if (!f) return;  // first run: defaults
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        int v = 0;
        if (std::sscanf(line, " discord = %d", &v) == 1) g_discord = v ? 1 : 0;
        else if (std::sscanf(line, " overlay = %d", &v) == 1)
            g_overlay = v < 0 ? 0 : (v > 2 ? 2 : v);
        else if (std::sscanf(line, " debug_panel = %d", &v) == 1)
            g_debug_panel = v ? 1 : 0;
        else if (std::sscanf(line, " gpu = %d", &v) == 1)
            g_gpu = v < 0 ? 0 : (v > 2 ? 0 : v);
        else if (std::sscanf(line, " gpu_pref_written = %d", &v) == 1)
            g_gpu_written = v < -1 ? -1 : (v > 9 ? -1 : v);
        else if (std::sscanf(line, " volume_music = %d", &v) == 1)
            g_volume[SMASHING_VOLUME_MUSIC] = percent(v);
        else if (std::sscanf(line, " volume_effects = %d", &v) == 1)
            g_volume[SMASHING_VOLUME_EFFECTS] = percent(v);
        else if (std::sscanf(line, " volume_voices = %d", &v) == 1)
            g_volume[SMASHING_VOLUME_VOICES] = percent(v);
        else if (std::sscanf(line, " background = %d", &v) == 1)
            g_background = background(v);
        else if (std::sscanf(line, " pause_in_menu = %d", &v) == 1)
            g_pause_in_menu = v ? 1 : 0;
    }
    std::fclose(f);
}
void ensure_loaded() { std::call_once(g_loaded, load); }

void save() {
    std::lock_guard<std::mutex> lk(g_save_lock);
#if defined(_WIN32)
    FILE *f = open_settings(L"wb");
#else
    FILE *f = open_settings("wb");
#endif
    if (!f) return;
    std::fprintf(f, "; Smashing settings, written by the launcher and the game menu (F10).\n");
    std::fprintf(f, "discord = %d\n", g_discord.load());
    std::fprintf(f, "; performance overlay: 0 off, 1 compact, 2 full\n");
    std::fprintf(f, "overlay = %d\n", g_overlay.load());
    std::fprintf(f, "; 60 FPS debug panel (F10 > Debug tools): 0 off, 1 on\n");
    std::fprintf(f, "debug_panel = %d\n", g_debug_panel.load());
    std::fprintf(f, "; GPU: 0 auto (dedicated), 1 dedicated, 2 integrated; next start\n");
    std::fprintf(f, "gpu = %d\n", g_gpu.load());
    std::fprintf(f, "; Windows GpuPreference Smashing last wrote for this exe (-1 none)\n");
    std::fprintf(f, "gpu_pref_written = %d\n", g_gpu_written.load());
    std::fprintf(f, "; music, effects and voices, 0-100, on top of the main volume\n");
    std::fprintf(f, "volume_music = %d\n", g_volume[SMASHING_VOLUME_MUSIC].load());
    std::fprintf(f, "volume_effects = %d\n", g_volume[SMASHING_VOLUME_EFFECTS].load());
    std::fprintf(f, "volume_voices = %d\n", g_volume[SMASHING_VOLUME_VOICES].load());
    std::fprintf(f, "; when you Alt+Tab: 0 keep playing, 1 mute, 2 pause\n");
    std::fprintf(f, "background = %d\n", g_background.load());
    std::fprintf(f, "; the game waits while its menu (F10) is open: 0 off, 1 on\n");
    std::fprintf(f, "pause_in_menu = %d\n", g_pause_in_menu.load());
    std::fclose(f);
}

}  // namespace

int smashing_discord_enabled(void) {
    ensure_loaded();
    return g_discord.load();
}

void smashing_set_discord_enabled(int on) {
    ensure_loaded();
    g_discord = on ? 1 : 0;
    save();
}

int smashing_overlay_mode(void) {
    ensure_loaded();
    return g_overlay.load();
}

void smashing_set_overlay_mode(int mode) {
    ensure_loaded();
    g_overlay = mode < 0 ? 0 : (mode > 2 ? 2 : mode);
    save();
}

int smashing_debug_panel(void) {
    ensure_loaded();
    return g_debug_panel.load();
}

void smashing_set_debug_panel(int on) {
    ensure_loaded();
    g_debug_panel = on ? 1 : 0;
    save();
}

int smashing_gpu_choice(void) {
    ensure_loaded();
    return g_gpu.load();
}

void smashing_set_gpu_choice(int choice) {
    ensure_loaded();
    g_gpu = choice < 0 || choice > 2 ? 0 : choice;
    save();
}

int smashing_gpu_pref_written(void) {
    ensure_loaded();
    return g_gpu_written.load();
}

void smashing_set_gpu_pref_written(int pref) {
    ensure_loaded();
    g_gpu_written = pref;
    save();
}

int smashing_volume(int which) {
    ensure_loaded();
    return which < 0 || which >= SMASHING_VOLUME_COUNT ? 100 : g_volume[which].load();
}

void smashing_set_volume(int which, int value) {
    if (which < 0 || which >= SMASHING_VOLUME_COUNT) return;
    ensure_loaded();
    g_volume[which] = percent(value);
    smashing_sound_apply();
    save();
}

int smashing_background(void) {
    ensure_loaded();
    return g_background.load();
}

void smashing_set_background(int mode) {
    ensure_loaded();
    g_background = background(mode);
    smashing_sound_apply();
    save();
}

const char *smashing_discord_app_id(void) {
    static const std::string id = [] {
        const char *env = std::getenv("SMASHING_DISCORD_APP_ID");
        std::string v = env && *env ? env : SMASHING_DISCORD_APP_ID;
        // An application ID is a Discord snowflake: digits only.
        for (char c : v) if (c < '0' || c > '9') return std::string();
        return v;
    }();
    return id.c_str();
}

int smashing_pause_in_menu(void) {
    ensure_loaded();
    return g_pause_in_menu.load();
}

void smashing_set_pause_in_menu(int on) {
    ensure_loaded();
    g_pause_in_menu = on ? 1 : 0;
    save();
}
