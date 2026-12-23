// smashing_stick_math.h -- the analog stick's arithmetic, on its own so it can
// be tested without the game. Bytes are PS1 stick bytes: 0..255, 0x80 centre.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace smashing_stick {

// Active-high D-pad bits, in the PS1 pad's button order.
constexpr uint32_t kUp = 0x0010u, kRight = 0x0020u, kDown = 0x0040u, kLeft = 0x0080u;
constexpr uint32_t kDpad = kUp | kRight | kDown | kLeft;

// How far the stick is pushed before it counts as a D-pad press, in stick
// bytes: half of the real stick's travel. The runtime has already taken out its
// 10% dead middle and stretched the rest, so 50% arrives as 44% of 127.
constexpr int kPress = 56;

// The stick as a D-pad: eight directions, 45 degrees each, so running straight
// has as much room as running diagonally. tan(22.5 deg) = 0.41421.
inline uint32_t dpad(uint32_t bx, uint32_t by) {
    const int x = (int)bx - 0x80, y = (int)by - 0x80;
    const int ax = std::abs(x), ay = std::abs(y);
    if (ax * ax + ay * ay < kPress * kPress) return 0;
    uint32_t dirs = 0;
    if (ax * 100000 > ay * 41421) dirs |= x < 0 ? kLeft : kRight;
    if (ay * 100000 > ax * 41421) dirs |= y < 0 ? kUp : kDown;
    return dirs;
}

// The stick a third stronger (133%) and with no dead middle, each axis stopping
// at its end, so a lighter push is enough to walk. 133% is what we understand
// DuckStation uses by default, and its feel is the one to match. Our stick arrives as (travel - 10%) / 90%, so
// 1.33 * travel = 0.133 + 1.197 * what arrives, along the same direction.
inline void scale(uint32_t &bx, uint32_t &by) {
    const double x = (double)bx - 128.0, y = (double)by - 128.0;
    const double r = std::sqrt(x * x + y * y);
    if (r < 1.0) return;  // centred stays centred
    const double k = (0.133 * 127.0 + 1.197 * r) / r;
    bx = (uint32_t)std::clamp((int)std::lround(x * k) + 128, 0, 255);
    by = (uint32_t)std::clamp((int)std::lround(y * k) + 128, 0, 255);
}

}  // namespace smashing_stick
