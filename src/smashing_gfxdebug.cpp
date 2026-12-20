// smashing_gfxdebug.cpp -- frame recorder for the Graphics debug page
// (F10 > Graphics debug > Record frames).
//
// Records the next kFrames images the player actually sees, in the order
// they were shown, through the runtime's display-sequence capture
// (psx_present_seq_*, presentation_gpu.inc): each composed present is read
// back at the internal resolution, labelled with where it came from (the
// game's own image, or Smooth 60's in-between) and when it was composed.
// A present the runtime skipped because the picture did not change is not
// an image, so it shows up only as a longer gap.
//
// The result is one contact sheet beside the exe,
// smooth60-record-<date>-<time>.png, plus a .txt with the timings and how
// much each image differs from the one and the two before it. For frames
// game n-1, in-between, game n the in-between should sit halfway: its
// difference to each neighbour about half the difference between the two
// game frames. An in-between taken from the wrong pair shows up as a jump.
#include "smashing_gfxdebug.h"
#include "smashing_smooth60.h"

#if defined(__has_include)
#if __has_include("../psxrecomp/runtime/src/png_write.h")
#include "../psxrecomp/runtime/src/png_write.h"
#define SMASHING_HAVE_PNG_WRITE 1
#endif
#endif

#if defined(PSX_SDL3) || defined(PSX_SDL2)
#include "psx_sdl.h"
#define SMASHING_HAVE_SDL_KEYS 1
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

extern "C" {
void psx_present_seq_start(int n);
const uint8_t *psx_present_seq_get(int i, int *w, int *h, int *kind, uint64_t *t);
int psx_present_seq_count(void);
}

namespace {

constexpr int kFrames = 12;        // 0.2 s at 60 FPS: six game frames
constexpr int kColumns = 4;
constexpr int kTileW = 480;        // 1.5x the game's 320 width
constexpr int kBand = 14;          // label band above each tile
constexpr int kGap = 4;
constexpr int kTimeoutMs = 4000;

std::atomic<int> g_state{SMASHING_RECORD_IDLE};
std::mutex g_msg_mutex;
std::string g_msg;

std::atomic<int64_t> g_ended_ms{0};   // when the last record finished (steady clock)
constexpr int64_t kShowResultMs = 30000;

int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

void set_status(int state, const std::string &msg) {
    {
        std::lock_guard<std::mutex> lock(g_msg_mutex);
        g_msg = msg;
    }
    if (state == SMASHING_RECORD_DONE || state == SMASHING_RECORD_FAILED)
        g_ended_ms.store(now_ms(), std::memory_order_relaxed);
    g_state.store(state, std::memory_order_release);
}

// ---- output path: beside the exe, like smashing.ini -------------------------
#if defined(_WIN32)
std::wstring exe_dir() {
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    if (!n || n >= sizeof buf / sizeof buf[0]) return std::wstring();
    std::wstring path(buf, n);
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
}
FILE *open_out(const std::string &name) {
    std::wstring w = exe_dir();
    for (char c : name) w.push_back((wchar_t)(unsigned char)c);
    return _wfopen(w.c_str(), L"wb");
}
#else
std::string exe_dir() {
    char buf[4096];
#if defined(__linux__)
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
#else
    const ssize_t n = -1;
#endif
    if (n <= 0) return std::string();
    std::string path(buf, (size_t)n);
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}
FILE *open_out(const std::string &name) { return std::fopen((exe_dir() + name).c_str(), "wb"); }
#endif

// ---- a 3x5 pixel font for the tile labels -----------------------------------
// Rows top to bottom, 3 bits each (bit 2 = left column).
const uint8_t *glyph(char c) {
    static const uint8_t digits[10][5] = {
        {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
        {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7},
    };
    static const uint8_t dot[5] = {0, 0, 0, 0, 2}, plus[5] = {0, 2, 7, 2, 0},
                         hash[5] = {5, 7, 5, 7, 5}, g[5] = {7, 4, 5, 5, 7},
                         m[5] = {5, 7, 7, 5, 5}, d[5] = {6, 5, 5, 5, 6},
                         space[5] = {0, 0, 0, 0, 0};
    if (c >= '0' && c <= '9') return digits[c - '0'];
    switch (c) {
    case '.': return dot;
    case '+': return plus;
    case '#': return hash;
    case 'G': return g;
    case 'M': return m;
    case 'D': return d;
    default: return space;
    }
}

struct Sheet {
    int w = 0, h = 0;
    std::vector<uint8_t> rgb;
    void fill(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
        for (int y = std::max(0, y0); y < std::min(h, y1); ++y)
            for (int x = std::max(0, x0); x < std::min(w, x1); ++x) {
                uint8_t *p = &rgb[((size_t)y * w + x) * 3];
                p[0] = r; p[1] = g; p[2] = b;
            }
    }
    void text(int x, int y, const char *s, int scale) {
        for (; *s; ++s, x += 4 * scale) {
            const uint8_t *gl = glyph(*s);
            for (int row = 0; row < 5; ++row)
                for (int col = 0; col < 3; ++col)
                    if (gl[row] & (4 >> col))
                        fill(x + col * scale, y + row * scale, x + (col + 1) * scale,
                             y + (row + 1) * scale, 0xFF, 0xFF, 0xFF);
        }
    }
};

// Box-filter one captured image into a tile of the sheet. The runtime's
// framebuffers keep VRAM row 0 at GL row 0, so the read-back rows are already
// top-down (the first record, 20 Dec, came out upside down with a flip here). Also keeps the tile's luma for the difference column.
void blit_tile(Sheet &sheet, int ox, int oy, int tw, int th, const uint8_t *px, int w, int h,
               std::vector<float> &luma) {
    luma.assign((size_t)tw * th, 0.0f);
    for (int ty = 0; ty < th; ++ty) {
        const int sy0 = ty * h / th, sy1 = std::max(sy0 + 1, (ty + 1) * h / th);
        for (int tx = 0; tx < tw; ++tx) {
            const int sx0 = tx * w / tw, sx1 = std::max(sx0 + 1, (tx + 1) * w / tw);
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int sy = sy0; sy < sy1; ++sy) {
                const uint8_t *row = px + (size_t)sy * w * 4;
                for (int sx = sx0; sx < sx1; ++sx) {
                    r += row[sx * 4 + 0]; g += row[sx * 4 + 1]; b += row[sx * 4 + 2]; ++n;
                }
            }
            uint8_t *o = &sheet.rgb[((size_t)(oy + ty) * sheet.w + ox + tx) * 3];
            o[0] = (uint8_t)(r / n); o[1] = (uint8_t)(g / n); o[2] = (uint8_t)(b / n);
            luma[(size_t)ty * tw + tx] = 0.299f * o[0] + 0.587f * o[1] + 0.114f * o[2];
        }
    }
}

float mean_abs_diff(const std::vector<float> &a, const std::vector<float> &b) {
    if (a.empty() || a.size() != b.size()) return -1.0f;
    double s = 0;
    for (size_t i = 0; i < a.size(); ++i) s += std::fabs(a[i] - b[i]);
    return (float)(s / (double)a.size());
}

const char *kind_name(int kind) {
    return kind == 0 ? "game" : kind == 1 ? "in-between" : kind == 2 ? "display-rate" : "?";
}

void write_record(int count, const std::string &stamp) {
#if !defined(SMASHING_HAVE_PNG_WRITE)
    (void)count; (void)stamp;
    set_status(SMASHING_RECORD_FAILED, "this build has no PNG writer");
#else
    struct Frame { const uint8_t *px; int w, h, kind; uint64_t t; };
    std::vector<Frame> frames;
    for (int i = 0; i < count; ++i) {
        Frame f{};
        f.px = psx_present_seq_get(i, &f.w, &f.h, &f.kind, &f.t);
        if (f.px && f.w > 0 && f.h > 0) frames.push_back(f);
    }
    if (frames.empty()) {
        set_status(SMASHING_RECORD_FAILED, "no frames came back");
        return;
    }
    // One tile size for the sheet: the first image's aspect.
    const int tw = kTileW;
    const int th = std::max(1, kTileW * frames[0].h / frames[0].w);
    const int rows = ((int)frames.size() + kColumns - 1) / kColumns;
    Sheet sheet;
    sheet.w = kColumns * tw + (kColumns + 1) * kGap;
    sheet.h = rows * (th + kBand) + (rows + 1) * kGap;
    sheet.rgb.assign((size_t)sheet.w * sheet.h * 3, 0x10);

    std::vector<std::vector<float>> luma(frames.size());
    std::string txt;
    char line[1024];
    std::snprintf(line, sizeof line,
                  "Smooth 60 frame record %s\nmode %s, timing %s, in-between at %s, smooth 60 %s\n"
                  "Each image in the order it was shown. dt = ms since the previous image.\n"
                  "d1 / d2 = mean luma difference to the image 1 / 2 before it (0-255, at tile size).\n"
                  "For game, in-between, game: the in-between's d1 and the next game's d1 should\n"
                  "each be about half of that game frame's d2.\n\n"
                  " #  kind          dt ms     d1      d2    size\n",
                  stamp.c_str(),
                  smashing_smooth60_mode() == 0 ? "in-between frames" : "capture only",
                  smashing_smooth60_timing() == 0 ? "in-between first" : "game frame first",
                  smashing_smooth60_point() == 1   ? "older frame"
                  : smashing_smooth60_point() == 2 ? "newer frame"
                                                   : "halfway",
                  smashing_smooth60_running()   ? "running"
                  : smashing_smooth60_enabled() ? "on, no 3D scene yet"
                                                : "off");
    txt += line;
    for (size_t i = 0; i < frames.size(); ++i) {
        const Frame &f = frames[i];
        const int col = (int)i % kColumns, row = (int)i / kColumns;
        const int ox = kGap + col * (tw + kGap);
        const int oy = kGap + row * (th + kBand + kGap);
        // Band: teal = the game's image, orange = in-between, violet = display-rate.
        if (f.kind == 0) sheet.fill(ox, oy, ox + tw, oy + kBand, 0x2E, 0x7A, 0x90);
        else if (f.kind == 1) sheet.fill(ox, oy, ox + tw, oy + kBand, 0xE0, 0x70, 0x20);
        else sheet.fill(ox, oy, ox + tw, oy + kBand, 0x80, 0x50, 0xC0);
        blit_tile(sheet, ox, oy + kBand, tw, th, f.px, f.w, f.h, luma[i]);
        const double dt = i ? (double)(f.t - frames[i - 1].t) / 1e6 : 0.0;
        const float d1 = i >= 1 ? mean_abs_diff(luma[i], luma[i - 1]) : -1.0f;
        const float d2 = i >= 2 ? mean_abs_diff(luma[i], luma[i - 2]) : -1.0f;
        char label[48];
        std::snprintf(label, sizeof label, "#%zu %s +%.1f", i, f.kind == 0 ? "G" : f.kind == 1 ? "M" : "D", dt);
        sheet.text(ox + 4, oy + 2, label, 2);
        std::snprintf(line, sizeof line, "%2zu  %-12s %6.1f  %6.2f  %6.2f   %dx%d\n", i,
                      kind_name(f.kind), dt, d1, d2, f.w, f.h);
        txt += line;
    }
    SmashingSmooth60Stats st;
    if (smashing_smooth60_stats(&st)) {
        std::snprintf(line, sizeof line,
                      "\nstats: shown %u drawn %u built %u refused %u cuts %u region miss %u "
                      "older %u newer %u late %u pair missing %u not ready %u\n",
                      st.shown, st.rendered, st.jobs_built, st.jobs_refused, st.cuts,
                      st.region_miss, st.after_older, st.after_newer, st.late_render,
                      st.pair_missing, st.not_ready);
        txt += line;
    }

    const std::string base = "smooth60-record-" + stamp;
    FILE *png = open_out(base + ".png");
    const bool png_ok = png && png_write_rgb(png, sheet.rgb.data(), (uint32_t)sheet.w,
                                             (uint32_t)sheet.h);
    if (png) std::fclose(png);
    FILE *t = open_out(base + ".txt");
    if (t) {
        std::fwrite(txt.data(), 1, txt.size(), t);
        std::fclose(t);
    }
    if (!png_ok) {
        set_status(SMASHING_RECORD_FAILED, "could not write " + base + ".png beside the exe");
        return;
    }
    char msg[160];
    std::snprintf(msg, sizeof msg, "saved %s.png + .txt beside the exe (%zu frames)",
                  base.c_str(), frames.size());
    set_status(SMASHING_RECORD_DONE, msg);
#endif
}

uint32_t game_frames() {
    SmashingSmooth60Stats st;
    return smashing_smooth60_stats(&st) ? st.frames : 0;
}

// The menu pauses the game: start once the game has drawn a few frames of
// its own again (Smooth 60 counts them), so the record is of play. Without
// Smooth 60 running, start after a short delay.
void wait_for_game() {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    if (!smashing_smooth60_running()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(800));
        return;
    }
    const auto start = std::chrono::steady_clock::now();
    const uint32_t f0 = game_frames();
    while (game_frames() - f0 < 4 &&
           std::chrono::steady_clock::now() - start < std::chrono::seconds(120))
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

void worker() {
    const auto start = std::chrono::steady_clock::now();
    while (psx_present_seq_count() < kFrames &&
           std::chrono::steady_clock::now() - start < std::chrono::milliseconds(kTimeoutMs))
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    // Frames past this count may still arrive; they land in slots we do not read.
    const int count = std::min(psx_present_seq_count(), kFrames);
    if (count <= 0) {
        set_status(SMASHING_RECORD_FAILED,
                   "no frames captured in 4 s (game paused, or not the OpenGL renderer?)");
        return;
    }
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
    set_status(SMASHING_RECORD_WRITING, "writing the contact sheet...");
    write_record(count, stamp);
}

}  // namespace

namespace {
int start_record(bool from_menu) {
    int expected = g_state.load(std::memory_order_acquire);
    if (expected == SMASHING_RECORD_RECORDING || expected == SMASHING_RECORD_WRITING) return 0;
    if (!g_state.compare_exchange_strong(expected, SMASHING_RECORD_RECORDING)) return 0;
    {
        std::lock_guard<std::mutex> lock(g_msg_mutex);
        g_msg = from_menu ? "close the menu: recording starts when the game runs"
                          : "recording the next 12 frames...";
    }
    std::thread([from_menu] {
        // From the menu, wait for the game to run again. From the hotkey the
        // game is already running: record from the very next present.
        if (from_menu) wait_for_game();
        set_status(SMASHING_RECORD_RECORDING, "recording the next 12 frames...");
        psx_present_seq_start(kFrames);
        worker();
    }).detach();
    return 1;
}
}  // namespace

int smashing_record_start(void) { return start_record(true); }

void smashing_record_poll_hotkey(void) {
#if defined(SMASHING_HAVE_SDL_KEYS)
    static bool was_down = false;
    const auto *keys = SDL_GetKeyboardState(nullptr);
    const bool down = keys && keys[SDL_SCANCODE_F4];
    if (down && !was_down) start_record(false);
    was_down = down;
#endif
}

int smashing_record_status(char *buf, int size) {
    int state = g_state.load(std::memory_order_acquire);
    // A finished record's line stays up for 30 s, then the state reads idle.
    if ((state == SMASHING_RECORD_DONE || state == SMASHING_RECORD_FAILED) &&
        now_ms() - g_ended_ms.load(std::memory_order_relaxed) > kShowResultMs)
        state = SMASHING_RECORD_IDLE;
    if (buf && size > 0) {
        std::lock_guard<std::mutex> lock(g_msg_mutex);
        std::snprintf(buf, (size_t)size, "%s", g_msg.c_str());
    }
    return state;
}
