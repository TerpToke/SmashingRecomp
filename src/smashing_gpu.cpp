// smashing_gpu.cpp -- which GPU Smashing runs on (F10 > Graphics > GPU).
//
// On a PC with both integrated and dedicated graphics, Windows and the
// graphics drivers decide which chip a program draws on. Smashing renders at
// up to 32x, and the Best preset matches the display's resolution, which an
// integrated chip can't keep up with, so Auto asks for the dedicated GPU.
//
// The player's choice reaches Windows two ways, both read when the program
// starts, so a change takes effect the next time Smashing starts:
//
// 1. Windows' own per-app graphics preference: the value Settings > System >
//    Display > Graphics writes, under HKCU\Software\Microsoft\DirectX\UserGpuPreferences,
//    named by the exe's full path, "GpuPreference=N;"
//    (0 let Windows decide, 1 power saving, 2 high performance). Windows
//    gives it precedence over the drivers' own settings. Only the
//    GpuPreference entry of that string is touched; Windows keeps other
//    entries in it. Auto leaves a preference the player set in Windows'
//    Settings themselves (one Smashing didn't write) alone.
// 2. The NVIDIA Optimus and AMD switchable-graphics exports below, which those
//    drivers look for when the program loads. They start at "dedicated" and a
//    static initializer lowers them when the player picks Integrated.
//
// The performance overlay's Full view shows the GPU actually drawing
// (smashing_gpu_name), so the choice can be checked rather than assumed.
#include "smashing_gpu.h"
#include "smashing_settings.h"

#include <cstdint>
#include <cstring>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

extern "C" {
__declspec(dllexport) std::uint32_t NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

#if defined(__has_include)
#if __has_include(<SDL3/SDL.h>)
#include <SDL3/SDL.h>
#define SMASHING_GPU_HAS_SDL3 1
#endif
#endif

namespace {

#if defined(_WIN32)
constexpr wchar_t kPrefsKey[] = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
constexpr wchar_t kToken[] = L"GpuPreference=";

std::wstring exe_path() {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    if (!n || n >= sizeof buf / sizeof buf[0]) return std::wstring();
    return std::wstring(buf, n);
}

// The GpuPreference value in a UserGpuPreferences string, or -1 if absent.
int read_pref(const std::wstring &s) {
    const size_t at = s.find(kToken);
    if (at == std::wstring::npos) return -1;
    const wchar_t c = at + 14 < s.size() ? s[at + 14] : L'\0';
    return (c >= L'0' && c <= L'9') ? (int)(c - L'0') : -1;
}

// s with its GpuPreference entry set to pref, every other entry kept.
std::wstring with_pref(std::wstring s, int pref) {
    const std::wstring entry = std::wstring(kToken) + (wchar_t)(L'0' + pref) + L";";
    const size_t at = s.find(kToken);
    if (at == std::wstring::npos) {
        if (!s.empty() && s.back() != L';') s += L';';
        return s + entry;
    }
    size_t end = s.find(L';', at);
    end = end == std::wstring::npos ? s.size() : end + 1;
    return s.replace(at, end - at, entry);
}

void apply_windows_preference(int choice) {
    const std::wstring exe = exe_path();
    if (exe.empty()) return;
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kPrefsKey, 0, nullptr, 0,
                        KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return;
    std::wstring current;
    {
        wchar_t buf[512];
        DWORD type = 0, bytes = sizeof buf - sizeof(wchar_t);
        if (RegQueryValueExW(key, exe.c_str(), nullptr, &type, (LPBYTE)buf, &bytes) == ERROR_SUCCESS &&
            type == REG_SZ) {
            buf[bytes / sizeof(wchar_t)] = L'\0';
            current = buf;
        }
    }
    const int have = read_pref(current);
    const int want = choice == SMASHING_GPU_INTEGRATED ? 1 : 2;
    // Auto never overrides a preference the player chose in Windows' Settings.
    if (choice == SMASHING_GPU_AUTO && have >= 0 && have != smashing_gpu_pref_written()) {
        RegCloseKey(key);
        return;
    }
    if (have != want) {
        const std::wstring next = with_pref(current, want);
        if (RegSetValueExW(key, exe.c_str(), 0, REG_SZ, (const BYTE *)next.c_str(),
                           (DWORD)((next.size() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS) {
            RegCloseKey(key);
            return;
        }
    }
    RegCloseKey(key);
    if (smashing_gpu_pref_written() != want) smashing_set_gpu_pref_written(want);
}
#endif

void apply(int choice) {
#if defined(_WIN32)
    const bool integrated = choice == SMASHING_GPU_INTEGRATED;
    NvOptimusEnablement = integrated ? 0u : 1u;
    AmdPowerXpressRequestHighPerformance = integrated ? 0 : 1;
    apply_windows_preference(choice);
#else
    (void)choice;  // Linux and macOS: the driver and desktop decide (e.g. DRI_PRIME)
#endif
}

int g_started_with = SMASHING_GPU_AUTO;

// Before main, so before the launcher or the game opens a window or loads a
// graphics driver.
struct ApplyAtStart {
    ApplyAtStart() {
        g_started_with = smashing_gpu_choice();
        apply(g_started_with);
    }
};
const ApplyAtStart g_apply_at_start;

}  // namespace

void smashing_gpu_set_choice(int choice) {
    smashing_set_gpu_choice(choice);
    apply(smashing_gpu_choice());
}

int smashing_gpu_restart_pending(void) {
    return smashing_gpu_choice() != g_started_with;
}

const char *smashing_gpu_name(void) {
    static std::string name;
#if defined(SMASHING_GPU_HAS_SDL3)
    if (name.empty() && SDL_GL_GetCurrentContext()) {
        typedef const unsigned char *(*GetString)(unsigned int);
        const GetString get = (GetString)SDL_GL_GetProcAddress("glGetString");
        const char *s = get ? (const char *)get(0x1F01 /* GL_RENDERER */) : nullptr;
        if (s && *s) {
            name = s;
            // NVIDIA appends the bus and instruction set ("/PCIe/SSE2").
            const size_t slash = name.find('/');
            if (slash != std::string::npos && slash > 0) name.resize(slash);
        }
    }
#endif
    return name.c_str();
}
