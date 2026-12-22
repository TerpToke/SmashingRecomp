// smashing_overlay.cpp -- see smashing_overlay.h.
//
// What it reads, all of it data the runtime already keeps:
//   game fps / speed   s_frame_count, the runtime's guest frame counter
//   frame time graph   time between our own draws = time between presents
//   present / hitches  psx_video_telemetry_cadence()
//   native vs interp   psx_execution_counts()
//   renderer, scale    psx_video_telemetry_snapshot()
//   GPU in use         OpenGL's renderer string (smashing_gpu_name)
//   level              which of the disc's 15 GAME.BAF code overlays sits at
//                      0x801F6000, by a hash of its first KiB of code
// Look: the canvas "Smashing diagnostics overlay" -- the game's HUD gold
// (#E8C810) and outline olive, water teal for on-budget, ember for over.
#include "smashing_overlay.h"
#include "smashing_gfxdebug.h"
#include "smashing_gpu.h"
#include "smashing_settings.h"
#include "smashing_smooth60.h"

#if defined(__has_include)
#if __has_include("imgui.h") && __has_include("execution_counts.h") && \
    __has_include("video_telemetry.h")
#define SMASHING_OVERLAY_AVAILABLE 1
#endif
#endif

#if defined(SMASHING_OVERLAY_AVAILABLE)
#include "execution_counts.h"
#include "imgui.h"
#include "video_telemetry.h"
#include "host_span_ring.h"     // always-on host spans (dev builds; empty in player builds)
#if __has_include("gpu_gl_renderer.h")
#include "gpu_gl_renderer.h"   // GL_RENDERER_HAS_SYNC_STATS: GPU waits (local psxrecomp patch)
#endif

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cfloat>
#include <cstring>

extern "C" {
extern uint64_t s_frame_count;              // guest frames (runtime, C linkage)
const uint8_t *replay_host_ram(void);       // guest main RAM (runtime)
}

namespace {

// ---- palette (canvas spec) ------------------------------------------------
constexpr ImU32 kGold   = IM_COL32(0xE8, 0xC8, 0x10, 0xFF);
constexpr ImU32 kText   = IM_COL32(0xED, 0xE6, 0xC8, 0xFF);
constexpr ImU32 kMuted  = IM_COL32(0xB3, 0xAA, 0x85, 0xFF);
constexpr ImU32 kTeal   = IM_COL32(0x58, 0xA0, 0xB8, 0xFF);
constexpr ImU32 kTealLt = IM_COL32(0xA0, 0xC8, 0xD8, 0xFF);
constexpr ImU32 kEmber  = IM_COL32(0xFF, 0x8A, 0x3D, 0xFF);
constexpr ImU32 kTrack  = IM_COL32(0xED, 0xE6, 0xC8, 0x1F);
constexpr ImU32 kRule   = IM_COL32(0xE8, 0xC8, 0x10, 0x2E);
constexpr ImVec4 kPanel(16 / 255.f, 15 / 255.f, 6 / 255.f, 0.82f);
constexpr ImVec4 kEdge(0xE8 / 255.f, 0xC8 / 255.f, 0x10 / 255.f, 0.28f);

// ---- the disc's level overlays (GAME.BAF, loaded whole at 0x801F6000) -----
// FNV-1a 64 of bytes 0x40..0x440 of each overlay as stored on the disc
// (SLUS-01128, SHA-1 1553caad...). All 15 differ. Names are the disc's own.
struct Level { const char *name; uint64_t hash; };
const Level kLevels[] = {
    {"BAMBOO", 0xba9b23b8b6d42dd5ull},
    {"CAPYBARA", 0xdf208a21c93d81cbull},
    {"COVER", 0x4effb5326719f0deull},
    {"GEYSER", 0xbee1f34b72e7f62aull},
    {"GULL", 0xd29b544e7d5ebb31ull},
    {"MENU", 0x1cbd4b16043d5299ull},
    {"MTAILS", 0x80b5c13b942a35fbull},
    {"NIGHT", 0x9ffec61d4fedca36ull},
    {"NILE", 0xf137678125c2254bull},
    {"RAVEN", 0xd72954e975e45350ull},
    {"SAVANNAH", 0xe8a04ef4459228b6ull},
    {"SPHX", 0x8003d5476bb07ee1ull},
    {"STALAC", 0x4c4d8b6eb69dcfa7ull},
    {"VINE", 0xe5e6b0b80be706c4ull},
    {"WTHINGS", 0x06f2f508d5168b75ull},
};
constexpr uint32_t kOverlayCodePhys = 0x001F6040u;  // 0x801F6040, first code
constexpr uint32_t kOverlayCodeLen = 0x400u;

uint64_t fnv1a(const uint8_t *p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 0x100000001b3ull; }
    return h;
}

const char *current_level() {
    const uint8_t *ram = replay_host_ram();
    if (!ram) return nullptr;
    const uint64_t h = fnv1a(ram + kOverlayCodePhys, kOverlayCodeLen);
    for (const Level &l : kLevels) if (l.hash == h) return l.name;
    return nullptr;  // between levels, mid-load, or none loaded yet
}

// ---- sampling ---------------------------------------------------------------
constexpr double kNtscHz = 59.94;   // SLUS-01128 is NTSC
constexpr int kRing = 90;           // frame-time graph length
constexpr int kSpark = 30;          // compact sparkline length

using clock = std::chrono::steady_clock;

struct Stats {
    float frame_ms[kRing] = {};     // newest at head-1
    int head = 0, filled = 0;
    clock::time_point last_draw{};
    // 500 ms window
    clock::time_point window_start{};
    uint64_t window_frames = 0, window_native = 0, window_interp = 0;
    double game_fps = 0, speed = 0, interp_share = 0;
    // GPU waits: guest VRAM readbacks that stalled emulation, per second.
    uint64_t window_waits = 0, window_wait_us = 0;
    double waits_per_s = 0, wait_ms_per_s = 0;
    bool have_waits = false;
    uint64_t window_packs = 0, window_pack_px = 0;
    double packs_per_s = 0, pack_mpx_per_s = 0;
    // Emulation-thread host spans: present, disc reads, everything else.
    uint64_t span_seq = 0;
    double present_ms_per_s = 0, disc_ms_per_s = 0, other_ms_per_s = 0;
    bool have_spans = false;
    bool have_window = false;
    PsxPresentCadence cadence{};
    PsxVideoTelemetry video{};
    const char *level = nullptr;
} g;

uint64_t guest_frames() { return *(volatile uint64_t *)&s_frame_count; }

void sample(clock::time_point now) {
    if (g.last_draw.time_since_epoch().count()) {
        const float ms = std::chrono::duration<float, std::milli>(now - g.last_draw).count();
        if (ms > 0.f && ms < 1000.f) {  // a pause (menu, focus loss) is not a frame
            g.frame_ms[g.head] = ms;
            g.head = (g.head + 1) % kRing;
            g.filled = std::min(g.filled + 1, kRing);
        }
    }
    g.last_draw = now;

    const double since = std::chrono::duration<double>(now - g.window_start).count();
    if (g.have_window && since < 0.5) return;
    uint64_t native = 0, interp = 0, missed = 0;
    psx_execution_counts(&native, &interp, &missed);
    const uint64_t frames = guest_frames();
    if (g.have_window && since > 0) {
        g.game_fps = (double)(frames - g.window_frames) / since;
        g.speed = g.game_fps / kNtscHz;
        const uint64_t dn = native - g.window_native, di = interp - g.window_interp;
        g.interp_share = (dn + di) ? (double)di / (double)(dn + di) : 0.0;
    }
#if defined(GL_RENDERER_HAS_SYNC_STATS)
    {
        uint64_t st[4] = {};
        gl_renderer_sync_stats(st);
        if (g.have_window && since > 0) {
            g.waits_per_s = (double)(st[0] - g.window_waits) / since;
            g.wait_ms_per_s = (double)(st[1] - g.window_wait_us) / 1000.0 / since;
        }
        if (g.have_window && since > 0) {
            g.packs_per_s = (double)(st[2] - g.window_packs) / since;
            g.pack_mpx_per_s = (double)(st[3] - g.window_pack_px) / 1e6 / since;
        }
        g.window_waits = st[0];
        g.window_wait_us = st[1];
        g.window_packs = st[2];
        g.window_pack_px = st[3];
        g.have_waits = true;
    }
#endif
    {   // spans recorded since the last sample (the ring keeps 65536)
        const uint64_t total = host_span_total();
        if (total > 0) {
            if (!g.have_spans || total - g.span_seq > 60000) g.span_seq = total > 60000 ? total - 60000 : 0;
            uint64_t present = 0, disc = 0, other = 0;
            for (uint64_t seq = g.span_seq; seq < total; ++seq) {
                HostSpan sp{};
                if (!host_span_get(seq, &sp) || !sp.emu) continue;
                if (sp.kind == HSPAN_FRAME_PRESENT) present += sp.dur_us;
                else if (sp.kind == HSPAN_DISC_READ) disc += sp.dur_us;
                else other += sp.dur_us;
            }
            if (g.have_spans && since > 0) {
                g.present_ms_per_s = (double)present / 1000.0 / since;
                g.disc_ms_per_s = (double)disc / 1000.0 / since;
                g.other_ms_per_s = (double)other / 1000.0 / since;
            }
            g.span_seq = total;
            g.have_spans = true;
        }
    }
    g.window_start = now;
    g.window_frames = frames;
    g.window_native = native;
    g.window_interp = interp;
    g.have_window = true;
    psx_video_telemetry_cadence(1000, 0, &g.cadence);
    psx_video_telemetry_snapshot(&g.video);
    g.level = current_level();
}

float frame_at(int age) {  // age 0 = newest
    return g.frame_ms[((g.head - 1 - age) % kRing + kRing) % kRing];
}

// A hitch is a frame much slower than the game's own steady rate. Many PS1
// games draw every second vblank (30 fps) in heavy scenes; a steady 33 ms
// there is the game's normal cadence, not a stutter. So the reference is the
// median frame time over the graph's window, and a hitch is a frame over 1.5x
// that (never under 20 ms, so 60 fps scenes keep 1.5x of 16.7).
float g_hitch_ms = 25.0f;
bool is_hitch(float ms) { return ms > g_hitch_ms; }

struct Summary { float avg = 0, max = 0, low1_fps = 0, median = 0; int hitches = 0; };
Summary summarize() {
    Summary s;
    if (!g.filled) return s;
    float sorted[kRing];
    for (int i = 0; i < g.filled; ++i) {
        const float ms = frame_at(i);
        sorted[i] = ms;
        s.avg += ms;
        s.max = std::max(s.max, ms);
    }
    s.avg /= (float)g.filled;
    std::sort(sorted, sorted + g.filled);
    s.median = sorted[g.filled / 2];
    g_hitch_ms = std::max(20.0f, s.median * 1.5f);
    for (int i = 0; i < g.filled; ++i) if (is_hitch(sorted[i])) ++s.hitches;
    const float p99 = sorted[std::min(g.filled - 1, (int)(g.filled * 0.99f))];
    s.low1_fps = p99 > 0 ? 1000.0f / p99 : 0;
    return s;
}

// ---- fonts ------------------------------------------------------------------
// ImGui 1.91's default font (ProggyClean, a monospace pixel font) is crisp
// only at whole multiples of 13 px, so the overlay brings its own sizes
// instead of stretching one: 13/26/39 for labels, 26/52/78 for big numbers.
ImFont *g_small[3] = {}, *g_big[3] = {};

int tier(int height) { return height >= 2000 ? 2 : (height >= 1300 ? 1 : 0); }

// ---- drawing ---------------------------------------------------------------
float g_scale = 1;  // 1x / 2x / 3x, from the tier

void text(ImFont *font, ImU32 color, const char *s) {
    if (font) ImGui::PushFont(font);
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(s);
    ImGui::PopStyleColor();
    if (font) ImGui::PopFont();
}

void graph(float width, float height, int count, float max_ms) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, height));
    const float bar_w = width / (float)count;
    auto y_of = [&](float ms) { return p.y + height - std::min(ms, max_ms) / max_ms * height; };
    const int n = std::min(count, g.filled);
    for (int i = 0; i < n; ++i) {
        const float ms = frame_at(i);
        const float x1 = p.x + width - (float)i * bar_w;
        const float x0 = x1 - std::max(1.0f, bar_w - g_scale);
        dl->AddRectFilled(ImVec2(x0, y_of(ms)), ImVec2(x1, p.y + height), is_hitch(ms) ? kEmber : kTeal);
    }
    dl->AddLine(ImVec2(p.x, p.y + height), ImVec2(p.x + width, p.y + height), kTrack, g_scale);
}

void dashed(float y, float x0, float x1, ImU32 color) {
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float dash = 4 * g_scale;
    for (float x = x0; x < x1; x += dash * 2)
        dl->AddLine(ImVec2(x, y), ImVec2(std::min(x + dash, x1), y), color, g_scale);
}

void begin_panel(const char *id, int width, float pad_x, float pad_y, bool left = false) {
    const float margin = 20 * g_scale;
    if (left) ImGui::SetNextWindowPos(ImVec2(margin, margin), ImGuiCond_Always, ImVec2(0, 0));
    else ImGui::SetNextWindowPos(ImVec2((float)width - margin, margin), ImGuiCond_Always, ImVec2(1, 0));
    ImGui::SetNextWindowBgAlpha(kPanel.w);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, kPanel);
    ImGui::PushStyleColor(ImGuiCol_Border, kEdge);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8 * g_scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, g_scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad_x, pad_y));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10 * g_scale, 4 * g_scale));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove;
    ImGui::Begin(id, nullptr, flags);
}

void end_panel() {
    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(2);
}

const char *renderer_name(int r) {
    switch (r) {
    case PSX_VIDEO_OPENGL: return "OpenGL";
    case PSX_VIDEO_VULKAN: return "Vulkan";
    case PSX_VIDEO_SOFTWARE: return "Software";
    default: return "-";
    }
}

void draw_compact(int width, ImFont *sm, ImFont *bg) {
    const Summary s = summarize();
    const bool paused = g.have_window && g.game_fps < 0.5;
    const bool behind = g.have_window && !paused && g.speed < 0.95;
    begin_panel("##smashing-perf-compact", width, 12 * g_scale, 8 * g_scale);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    // status dot, vertically centred on the big digits
    const ImVec2 c = ImGui::GetCursorScreenPos();
    const float lh = bg ? bg->FontSize : ImGui::GetFontSize();
    dl->AddCircleFilled(ImVec2(c.x + 4 * g_scale, c.y + lh * 0.5f), 4 * g_scale, behind ? kEmber : kTeal);
    ImGui::Dummy(ImVec2(8 * g_scale, lh));
    ImGui::SameLine();
    char buf[48];
    const float row_y = ImGui::GetCursorPosY();
    std::snprintf(buf, sizeof buf, "%.0f", s.avg > 0 ? 1000.0f / s.avg : 0.0f);
    text(bg, behind ? kEmber : kGold, buf);
    // small text: "fps" sits on the big digits' baseline, the rest is centred
    const float small_h = sm ? sm->FontSize : ImGui::GetFontSize();
    auto small_after = [&](float gap, float dy, ImU32 color, const char *s) {
        ImGui::SameLine(0, gap);
        ImGui::SetCursorPosY(row_y + dy);
        text(sm, color, s);
    };
    const float baseline = lh - small_h - g_scale, centre = (lh - small_h) * 0.5f;
    small_after(3 * g_scale, baseline, kMuted, "fps");
    std::snprintf(buf, sizeof buf, "%.1f ms", s.avg);
    small_after(10 * g_scale, centre, kText, buf);
    std::snprintf(buf, sizeof buf, paused ? "paused" : "%.2fx", g.speed);
    small_after(10 * g_scale, centre, behind ? kEmber : (paused ? kMuted : kText), buf);
    if (behind && g.interp_share >= 0.01) {
        std::snprintf(buf, sizeof buf, "INTERP %.0f%%", g.interp_share * 100.0);
        small_after(10 * g_scale, centre, kEmber, buf);
    }
    if (g.have_waits && g.wait_ms_per_s > 20.0) {
        std::snprintf(buf, sizeof buf, "GPU WAIT %.0f ms/s", g.wait_ms_per_s);
        small_after(10 * g_scale, centre, kEmber, buf);
    }
    ImGui::SameLine();
    ImGui::SetCursorPosY(row_y);
    graph(kSpark * 3 * g_scale, lh, kSpark, 40.0f);
    end_panel();
}

void label(ImFont *sm, const char *s) { text(sm, kMuted, s); }

// Two tiles share a row: the cursor ends below the right one, so move it
// below the left one too when that is taller (VIDEO with a GPU name line).
void below_tiles(float left_bottom) {
    const ImVec2 c = ImGui::GetCursorScreenPos();
    const float y = left_bottom + ImGui::GetStyle().ItemSpacing.y;
    if (y > c.y) ImGui::SetCursorScreenPos(ImVec2(c.x, y));
}

void draw_full(int width, ImFont *sm, ImFont *bg) {
    begin_panel("##smashing-perf-full", width, 18 * g_scale, 16 * g_scale);
    const float col_w = 140 * g_scale;
    char buf[64];
    const Summary s = summarize();

    text(sm, kGold, "SMASHING / DIAGNOSTICS");

    // hero row: GAME / FRAME / SPEED
    ImGui::Dummy(ImVec2(0, 6 * g_scale));
    const float x0 = ImGui::GetCursorPosX();
    const float y0 = ImGui::GetCursorPosY();
    // Paused (the game menu pauses emulation): nothing is behind, say so.
    const bool paused = g.have_window && g.game_fps < 0.5;
    const bool behind = g.have_window && !paused && g.speed < 0.95;
    const char *heads[3] = {"FPS", "FRAME ms", "SPEED"};
    char vals[3][24];
    std::snprintf(vals[0], sizeof vals[0], "%.0f", s.avg > 0 ? 1000.0f / s.avg : 0.0f);
    std::snprintf(vals[1], sizeof vals[1], "%.1f", s.avg);
    std::snprintf(vals[2], sizeof vals[2], paused ? "paused" : "%.2fx", g.speed);
    for (int i = 0; i < 3; ++i) {
        ImGui::SetCursorPos(ImVec2(x0 + col_w * (float)i, y0));
        ImGui::BeginGroup();
        label(sm, heads[i]);
        text(bg, (i == 2 && behind) ? kEmber : (i == 2 && paused) ? kMuted : (i == 0 ? kGold : kText), vals[i]);
        ImGui::EndGroup();
    }

    // frame-time graph, 90 presents, lines at 16.7 and 33.3 ms
    ImGui::Dummy(ImVec2(0, 8 * g_scale));
    label(sm, "FRAME TIME / LAST 90 FRAMES");
    const float gw = col_w * 3 - 34 * g_scale, gh = 76 * g_scale, max_ms = 40.0f;
    const ImVec2 gp = ImGui::GetCursorScreenPos();
    graph(gw, gh, kRing, max_ms);
    // room for the 16.7 / 33.3 labels, so the auto-sized panel includes them
    ImGui::SameLine(0, 0);
    ImGui::Dummy(ImVec2((sm ? sm->CalcTextSizeA(sm->FontSize, FLT_MAX, 0, "33.3").x : 28.0f) + 8 * g_scale, gh));
    const float y16 = gp.y + gh - 16.7f / max_ms * gh, y33 = gp.y + gh - 33.3f / max_ms * gh;
    dashed(y16, gp.x, gp.x + gw, IM_COL32(0xE8, 0xC8, 0x10, 0x8C));
    dashed(y33, gp.x, gp.x + gw, IM_COL32(0xFF, 0x8A, 0x3D, 0x80));
    ImDrawList *dl = ImGui::GetWindowDrawList();
    if (sm) {
        dl->AddText(sm, sm->FontSize, ImVec2(gp.x + gw + 6 * g_scale, y16 - sm->FontSize * 0.5f), kGold, "16.7");
        dl->AddText(sm, sm->FontSize, ImVec2(gp.x + gw + 6 * g_scale, y33 - sm->FontSize * 0.5f), kEmber, "33.3");
    }
    std::snprintf(buf, sizeof buf, "avg %.1f ms  1%% low %.0f fps  max %.1f ms", s.avg, s.low1_fps, s.max);
    text(sm, kMuted, buf);
    std::snprintf(buf, sizeof buf, "hitches %d", s.hitches);
    text(sm, s.hitches ? kEmber : kMuted, buf);

    // rule
    ImGui::Dummy(ImVec2(0, 6 * g_scale));
    {
        const ImVec2 r = ImGui::GetCursorScreenPos();
        dl->AddLine(r, ImVec2(r.x + col_w * 3 - 10 * g_scale, r.y), kRule, g_scale);
        ImGui::Dummy(ImVec2(0, 6 * g_scale));
    }

    // tiles: EXECUTION | LEVEL, then VIDEO | PRESENT
    const float tile_w = col_w * 1.5f;
    const float tx = ImGui::GetCursorPosX(), ty = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    label(sm, "EXECUTION");
    {
        const ImVec2 b = ImGui::GetCursorScreenPos();
        const float bw = tile_w - 24 * g_scale, bh = 8 * g_scale;
        const float native_w = bw * (float)(1.0 - g.interp_share);
        dl->AddRectFilled(b, ImVec2(b.x + bw, b.y + bh), kTrack, bh * 0.5f);
        dl->AddRectFilled(b, ImVec2(b.x + native_w, b.y + bh), kTeal, bh * 0.5f);
        if (native_w < bw) dl->AddRectFilled(ImVec2(b.x + native_w, b.y), ImVec2(b.x + bw, b.y + bh), kEmber, bh * 0.5f);
        ImGui::Dummy(ImVec2(bw, bh));
    }
    std::snprintf(buf, sizeof buf, "native %.1f%%", (1.0 - g.interp_share) * 100.0);
    text(sm, kTealLt, buf);
    std::snprintf(buf, sizeof buf, "interp %.1f%%", g.interp_share * 100.0);
    text(sm, g.interp_share >= 0.01 ? kEmber : kMuted, buf);
    ImGui::EndGroup();
    float row_bottom = ImGui::GetItemRectMax().y;

    ImGui::SetCursorPos(ImVec2(tx + tile_w, ty));
    ImGui::BeginGroup();
    label(sm, "LEVEL");
    text(bg, kGold, g.level ? g.level : "-");
    text(sm, kMuted, g.level ? "GAME.BAF overlay" : "none matched");
    ImGui::EndGroup();
    below_tiles(row_bottom);

    ImGui::Dummy(ImVec2(0, 4 * g_scale));
    const float ty2 = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    label(sm, "VIDEO");
    if (g.video.valid) {
        std::snprintf(buf, sizeof buf, "%s %dx", renderer_name(g.video.renderer), g.video.internal_scale);
        text(sm, kText, buf);
        std::snprintf(buf, sizeof buf, "%dx%d", g.video.drawable_width, g.video.drawable_height);
        text(sm, kMuted, buf);
        const char *gpu = smashing_gpu_name();
        if (gpu[0]) text(sm, kMuted, gpu);
        if (smashing_gpu_restart_pending()) text(sm, kEmber, "GPU: restart to switch");
    } else {
        text(sm, kMuted, "-");
    }
    ImGui::EndGroup();
    row_bottom = ImGui::GetItemRectMax().y;
    ImGui::SetCursorPos(ImVec2(tx + tile_w, ty2));
    ImGui::BeginGroup();
    label(sm, "EMULATION");
    std::snprintf(buf, sizeof buf, "%.0f vblanks/s", g.game_fps);
    text(sm, behind ? kEmber : (paused ? kMuted : kText), buf);
    if (paused) {
        text(sm, kMuted, "paused");
    } else {   // how often the game draws: every vblank (60 fps), every 2nd (30), ...
        const int every = s.median > 0 ? (int)(s.median / (1000.0f / (float)kNtscHz) + 0.5f) : 0;
        if (every >= 2)
            std::snprintf(buf, sizeof buf, "draws every %d%s vblank", every,
                          every == 2 ? "nd" : (every == 3 ? "rd" : "th"));
        else if (every == 1) std::snprintf(buf, sizeof buf, "draws every vblank");
        else std::snprintf(buf, sizeof buf, "-");
        text(sm, kMuted, buf);
    }
    ImGui::EndGroup();
    below_tiles(row_bottom);
    if (g.have_waits) {
        // A wait costs real time the game needed: over ~2% of each second
        // (20 ms/s) shows up as stutter and crackle.
        const bool heavy = g.wait_ms_per_s > 20.0;
        ImGui::Dummy(ImVec2(0, 4 * g_scale));
        label(sm, "GPU WAITS");
        std::snprintf(buf, sizeof buf, "%.0f/s  %.1f ms/s", g.waits_per_s, g.wait_ms_per_s);
        text(sm, heavy ? kEmber : (g.waits_per_s > 0 ? kText : kMuted), buf);
        std::snprintf(buf, sizeof buf, "packs %.0f/s  %.2f Mpx/s", g.packs_per_s, g.pack_mpx_per_s);
        text(sm, kMuted, buf);
    }
    if (g.have_spans) {
        // Milliseconds per second of the emulation thread. A second has 1000;
        // the more of it goes here, the less is left to run the game.
        ImGui::Dummy(ImVec2(0, 4 * g_scale));
        label(sm, "HOST TIME / EMULATION THREAD");
        std::snprintf(buf, sizeof buf, "present %.0f  disc %.0f  other %.0f  ms/s",
                      g.present_ms_per_s, g.disc_ms_per_s, g.other_ms_per_s);
        const double busiest = std::max(g.present_ms_per_s, std::max(g.disc_ms_per_s, g.other_ms_per_s));
        text(sm, busiest > 250.0 ? kEmber : kText, buf);
    }
    SmashingSmooth60Stats sm60;
    if (smashing_smooth60_stats(&sm60)) {
        ImGui::Dummy(ImVec2(0, 4 * g_scale));
        label(sm, sm60.smooth ? "60 FPS" : "60 FPS (OFF)");
        // Two lines: on one, the panel's width clipped the verify count.
        std::snprintf(buf, sizeof buf, "shown %u  drawn %u  built %u",
                      sm60.shown, sm60.rendered, sm60.jobs_built);
        text(sm, kText, buf);
        std::snprintf(buf, sizeof buf, "refused %u  verify fail %u", sm60.jobs_refused, sm60.verify_fail);
        text(sm, sm60.verify_fail ? kEmber : kText, buf);
        if (!smashing_debug_panel()) text(sm, kMuted, "details: F10 > Debug tools");
    }
    end_panel();
}

// 60 FPS debug panel (F10 > Debug tools): its own
// window on the left, so the performance overlay stays about performance.
void draw_smooth60_panel(int width, ImFont *sm) {
    char buf[256];
    begin_panel("##smashing_smooth60_panel", width, 14 * g_scale, 10 * g_scale, true);
    SmashingSmooth60Stats sm60;
    const bool have = smashing_smooth60_stats(&sm60) != 0;
    if (have) {
        // 60 FPS: every 3D triangle must be tagged (untagged polys are
        // either 2D layers or a draw path not yet covered).
        label(sm, sm60.smooth ? (sm60.before ? "60 FPS  in-between first" : "60 FPS  game frame first")
                              : "60 FPS  switched off");
        std::snprintf(buf, sizeof buf, "obj %u  nodes %u (paired %u, ambiguous %u, placed %u)  verts %u (welded %u)",
                      sm60.objects, sm60.nodes, sm60.nodes_matched, sm60.nodes_ambiguous, sm60.placed,
                      sm60.verts, sm60.welded);
        text(sm, sm60.nodes_ambiguous ? kEmber : kText, buf);
        std::snprintf(buf, sizeof buf, "turned %u  faces +%u -%u  tagged %u  in OT %u  polys %u/%u untagged",
                      sm60.turned, sm60.faces_in, sm60.faces_out, sm60.tags, sm60.tags_in_ot, sm60.ot_poly_untagged,
                      sm60.ot_poly_tagged + sm60.ot_poly_untagged);
        text(sm, sm60.tags_in_ot == sm60.tags ? kText : kEmber, buf);
        std::snprintf(buf, sizeof buf, "sprites %u  lines %u  env %u  other %u",
                      sm60.ot_sprites, sm60.ot_lines, sm60.ot_env, sm60.ot_other);
        text(sm, kMuted, buf);
        std::snprintf(buf, sizeof buf, "errors: walk %u  prim %u",
                      sm60.ot_walk_errors, sm60.prim_errors);
        text(sm, (sm60.ot_walk_errors || sm60.prim_errors) ? kEmber : kMuted, buf);
        std::snprintf(buf, sizeof buf, "cost: hooks %u us  flip %u us  avg %u  max %u us",
                      sm60.hook_us, sm60.flip_us, sm60.cost_avg_us, sm60.cost_max_us);
        text(sm, sm60.cost_max_us > 4000 ? kEmber : kMuted, buf);
        if (sm60.smooth) {
            static const char *kForm[] = {"?", "SX", "512-SX"};
            std::snprintf(buf, sizeof buf, "moved %u  held %u  verify fail %u  form %s",
                          sm60.interpolated, sm60.held, sm60.verify_fail,
                          kForm[sm60.stored_form < 3 ? sm60.stored_form : 0]);
            text(sm, sm60.verify_fail ? kEmber : kText, buf);
            std::snprintf(buf, sizeof buf, "shown %u  drawn %u  built %u  refused %u  cuts %u",
                          sm60.shown, sm60.rendered, sm60.jobs_built, sm60.jobs_refused, sm60.cuts);
            text(sm, kText, buf);
            std::snprintf(buf, sizeof buf,
                          "unsupported %u  e1? %u  late %u  fail %u  full %u  snap %u",
                          sm60.unsupported, sm60.inherited_e1, sm60.not_ready,
                          sm60.render_failed, sm60.ring_full, sm60.snapshot_refused);
            text(sm, (sm60.unsupported || sm60.render_failed) ? kEmber : kMuted, buf);
            std::snprintf(buf, sizeof buf, "region miss %u  display %u,%u  job %u,%u",
                          sm60.region_miss, sm60.last_display & 0xFFFFu, sm60.last_display >> 16,
                          sm60.last_region & 0xFFFFu, sm60.last_region >> 16);
            text(sm, sm60.region_miss ? kEmber : kMuted, buf);
            // Before: how far the newest pair was past the image (2 = flip
            // entered before this vblank, 1 = after it, under heavier load).
            std::snprintf(buf, sizeof buf, sm60.before
                              ? "before: image = 2 back %u  1 back %u  late draw %u  pair missing %u  480i %u"
                              : "after: image = older %u  newer %u  late draw %u  pair missing %u  480i %u",
                          sm60.after_older, sm60.after_newer, sm60.late_render, sm60.pair_missing,
                          sm60.interlaced);
            text(sm, sm60.pair_missing ? kEmber : kText, buf);
            std::snprintf(buf, sizeof buf, "lens H %d  OF %d,%d", sm60.lens[0], sm60.lens[1], sm60.lens[2]);
            text(sm, kMuted, buf);
            // What the renderer does with the 3D corners and textures, and
            // how the in-between followed it.
            static const char *kFilter[] = {"nearest", "bilinear", "stable", "xbr"};
            const SmashingSmooth60Native &n = sm60.native;
            std::snprintf(buf, sizeof buf, "native: pgxp %s  persp %s %u/%u  filter %s",
                          n.geometry ? "on" : "off", n.texture_correction ? "on" : "off",
                          n.persp_armed, n.persp_attempts, kFilter[n.filter < 4 ? n.filter : 0]);
            text(sm, n.persp_armed ? kEmber : kText, buf);
            std::snprintf(buf, sizeof buf, "corners %u  pgxp %u (cache %u, flow %u, sub-px %u)  anchored %u  grid %u  off %u",
                          n.corners, n.fallback + n.dataflow, n.fallback, n.dataflow, n.subpixel,
                          n.anchored, n.gte_grid, n.grid_off);
            text(sm, n.subpixel ? kEmber : kText, buf);
            const SmashingSmooth60Edge &e = sm60.edge;
            std::snprintf(buf, sizeof buf, "edge: clip %d,%d-%d,%d  ofs %d,%d  e5 %d,%d (+%u)  fill %d,%d %dx%d #%06X",
                          e.clip[0], e.clip[1], e.clip[2], e.clip[3], e.area_ofs[0], e.area_ofs[1],
                          e.e5[0], e.e5[1], e.e5_changes, e.fill[0], e.fill[1], e.fill[2], e.fill[3],
                          e.fill_col);
            text(sm, e.e5_changes ? kEmber : kMuted, buf);
            if (e.corner_op) {
                std::snprintf(buf, sizeof buf, "corner rect %02X at %d,%d %dx%d uv %d,%d lim %d,%d-%d,%d page %03X clut %04X",
                              e.corner_op, e.corner_xy[0], e.corner_xy[1], e.corner_wh[0], e.corner_wh[1],
                              e.corner_uv[0], e.corner_uv[1], e.corner_lim[0], e.corner_lim[1],
                              e.corner_lim[2], e.corner_lim[3], e.corner_page, e.corner_clut);
                text(sm, kMuted, buf);
            }
            if (e.thin) {
                std::snprintf(buf, sizeof buf, "edge thin %u: op %02X at %d,%d %dx%d col #%06X semi %d",
                              e.thin, e.op, e.x, e.y, e.w, e.h, e.col, e.semi);
                text(sm, kEmber, buf);
            }
            if (sm60.unsupported_op) {
                std::snprintf(buf, sizeof buf, "first unsupported op %02X", sm60.unsupported_op & 0xFFu);
                text(sm, kEmber, buf);
            }
            if (sm60.copy[4]) {
                std::snprintf(buf, sizeof buf, "copy %d,%d -> %d,%d  %dx%d  frame ofs %d,%d",
                              sm60.copy[0], sm60.copy[1], sm60.copy[2], sm60.copy[3],
                              sm60.copy[4], sm60.copy[5], sm60.copy[6], sm60.copy[7]);
                text(sm, kMuted, buf);
            }
            const SmashingSmooth60Diag &d = sm60.diag;
            if (d.op) {
                std::snprintf(buf, sizeof buf, "fail op %02X n%u pkt %d,%d %d,%d %d,%d",
                              d.op, d.corners, d.pkt[0], d.pkt[1], d.pkt[2], d.pkt[3], d.pkt[4], d.pkt[5]);
                text(sm, kEmber, buf);
                std::snprintf(buf, sizeof buf, "  ours %d,%d %d,%d %d,%d",
                              d.gte[0], d.gte[1], d.gte[2], d.gte[3], d.gte[4], d.gte[5]);
                text(sm, kEmber, buf);
                std::snprintf(buf, sizeof buf, "  sxy %d,%d %d,%d %d,%d",
                              d.sxy[0], d.sxy[1], d.sxy[2], d.sxy[3], d.sxy[4], d.sxy[5]);
                text(sm, kEmber, buf);
                std::snprintf(buf, sizeof buf, "  mat same %u  sxy= %u/%u  quads %u  prim-1 %u +1 %u perm %u",
                              d.matrix_same, d.sxy_direct, d.sxy_mirror, d.quads,
                              d.prev_prim, d.next_prim, d.permuted);
                text(sm, kEmber, buf);
            }
        }
    } else {
        label(sm, "60 FPS");
        // On but nothing 3D drawn yet (logos, 2D menus): nothing to smooth
        // is expected there, not a fault.
        text(sm, kMuted, smashing_smooth60_running()   ? "waiting for the first frame"
                         : smashing_smooth60_enabled() ? "on: starts with the first 3D scene"
                                                       : "off: F10 > Display > 60 FPS, then restart Smashing");
    }
    char rec[192];
    const int rs = smashing_record_status(rec, sizeof rec);
    if (rs != SMASHING_RECORD_IDLE) {
        ImGui::Dummy(ImVec2(0, 4 * g_scale));
        label(sm, "FRAME RECORD");
        text(sm, rs == SMASHING_RECORD_FAILED ? kEmber : rs == SMASHING_RECORD_DONE ? kGold : kText, rec);
    }
    end_panel();
}

}  // namespace

int smashing_overlay_hud_active(void) {
    return smashing_overlay_mode() != SMASHING_OVERLAY_OFF || smashing_debug_panel() ||
           smashing_record_status(nullptr, 0) != SMASHING_RECORD_IDLE;
}

void smashing_overlay_hud_setup(void *atlas_ptr) {
    ImFontAtlas *atlas = static_cast<ImFontAtlas *>(atlas_ptr);
    if (!atlas) return;
    atlas->AddFontDefault();  // first: stays the menu's font, exactly as before
    for (int t = 0; t < 3; ++t) {
        ImFontConfig small_cfg, big_cfg;
        small_cfg.SizePixels = 13.0f * (float)(t + 1);
        big_cfg.SizePixels = 26.0f * (float)(t + 1);
        g_small[t] = atlas->AddFontDefault(&small_cfg);
        g_big[t] = atlas->AddFontDefault(&big_cfg);
    }
}

void smashing_overlay_hud_draw(int width, int height) {
    smashing_record_poll_hotkey();
    const int mode = smashing_overlay_mode();
    if (width <= 0 || height <= 0) return;
    sample(clock::now());
    const int t = tier(height);
    g_scale = (float)(t + 1);
    if (mode == SMASHING_OVERLAY_COMPACT) draw_compact(width, g_small[t], g_big[t]);
    else if (mode == SMASHING_OVERLAY_FULL) draw_full(width, g_small[t], g_big[t]);
    // The panel also comes up by itself while a frame record runs or after it.
    if (smashing_debug_panel() || smashing_record_status(nullptr, 0) != SMASHING_RECORD_IDLE)
        draw_smooth60_panel(width, g_small[t]);
}

#else  // no ImGui or runtime telemetry in this build: the row does nothing

int smashing_overlay_hud_active(void) { return 0; }
void smashing_overlay_hud_setup(void *) {}
void smashing_overlay_hud_draw(int, int) {}

#endif
