// smashing_crossroads.cpp -- Crossroads signs (mod "Crossroads signs", Extras,
// off by default). Puts the country names back on the blank red banners of the
// old forest crossroads, level 36 (MENU).
//
// THIS IS OUR RECONSTRUCTION. The code that ran the signs was taken out of the
// game before release. What is still on the disc, and used here:
//
//   - three things named "lev", one for each close-up camera (2, 3, 4). Seen
//     from its own camera, each lands on the middle of the painted banner.
//   - their model: one flat board with seven pictures, one per country.
//   - nineteen zones named "name", numbered 1 to 7, in front of the paths.
//     Eliza's own code still checks them and would pass the number on, but it
//     looks for a sign called "lev2", which this level doesn't have.
//
// What is ours, a guess that fits the banner:
//
//   - that the banner names the path Eliza stands in front of, and is blank
//     when she isn't in front of one. The zones point that way.
//   - the size and place. Every name gets the same capital height, about 20 of
//     the picture's 240 lines, and is centered on the banner. That is a little
//     smaller than the names painted on the finished country maps, so nothing
//     hangs over the banner's ragged edge.
//   - standing the board up, square to its camera. As stored it lies flat, so
//     the camera sees it edge-on.
//   - touch-ups to three pictures, in memory only. Belize's letters are empty
//     outlines on the disc and are filled in black like the other six.
//     Colombia's solid black background becomes see-through, and the thick red
//     blot around its second "o" is cut down to an outline. Tasmania's loses a
//     thin line around its edge.
//
// Nothing outside level 36 is touched, and with the mod off nothing here runs.
// A save state keeps the signs as they were when it was made.
//
// The work is done at the game's picture flip, after this frame's drawing and
// before a queued camera change takes effect:
//
//   0x80013A34  flip, once per game frame
//   0x8008DA50  a camera change is queued (0x8001B918 applies it after the flip)
//   0x8008DA78  the level's records: size at +0, type at +4
//   0x8008DA88  the level state: level ID at +1, camera at +3
//   0x800C8AF8  the loaded models, by a thing's +0x2C
//
// In a thing: name +0x0C, place +0x1C, camera it belongs to +0x40, in play
// +0x42, frame and move +0x44, heading +0x5C, flags +0x88. In a zone: center
// +0x08, low and high edge per axis from +0x14, kind +0x2C, name +0x34, number
// +0x4C. More in docs/research/levels.md.
#include "cpu_state.h"
#include "mod_plugins.h"

#include <cstdint>
#include <vector>

namespace {

constexpr const char *kPluginId = "slus-01128.extras.crossroads";
constexpr uint32_t kFnFlip = 0x80013A34u;
constexpr uint32_t kCameraQueued = 0x8008DA50u;
constexpr uint32_t kLevelRecords = 0x8008DA78u;
constexpr uint32_t kLevelStatePtr = 0x8008DA88u;
constexpr uint32_t kModels = 0x800C8AF8u;

constexpr uint8_t kLevelCrossroads = 36;
constexpr uint32_t kTypeThing = 5;
constexpr uint32_t kTypeZone = 14;
constexpr uint32_t kZoneNamed = 4;
constexpr uint32_t kHidden = 0x20;  // thing +0x88: skip its drawing

constexpr int kSigns = 3;
constexpr int kFirstSignCamera = 2;  // the signs lie in the level in camera order
constexpr int kWidth = 248;  // of each picture
constexpr int kHeight = 48;
constexpr uint32_t kPictureBytes = kWidth * kHeight / 2;  // 4 bits a pixel, low half first
constexpr uint8_t kBlack = 15;  // in every picture's colors; 0 is see-through
constexpr uint32_t kPictureBelize = 0;
constexpr uint32_t kPictureColombia = 1;
constexpr uint32_t kPictureTasmania = 5;

// Which way each sign turns to face its camera (4096 is a full turn), and how
// far it leans back to stay square to it: the cameras look down at the paths.
constexpr int16_t kSignHeading[kSigns] = {408, -7, -416};
constexpr int kSignLean[kSigns] = {66, 57, 57};  // depth for each 256 of height

// Where the letters are in each picture, in pixels, and how tall its capital
// is. Pictures are stored bottom row first, and so are bottom and top here.
struct Lettering {
    int left, right, bottom, top, capital;
};
constexpr Lettering kLettering[7] = {
    {51, 197, 1, 48, 44},   // Belize
    {17, 230, 0, 48, 44},   // Colombia
    {67, 181, 0, 48, 40},   // Egypt
    {38, 210, 1, 48, 44},   // Iceland
    {68, 179, 1, 47, 38},   // Kenya
    {6, 233, 3, 45, 42},    // Tasmania
    {4, 244, 10, 38, 28},   // Vancouver Island
};
// The size of one picture pixel in the level, times the height of the capital.
// The stored board has 332 by 37 units for the 246 by 46 pixels it shows.
constexpr int kPixelWide = 534;
constexpr int kPixelHigh = 318;

// The zones count the countries in door order: aus bel can col egy ice ken.
// The pictures are in order of name: Belize, Colombia, Egypt, Iceland, Kenya,
// Tasmania, Vancouver Island.
constexpr uint8_t kPictureForZone[8] = {0, 5, 0, 6, 1, 2, 3, 4};

bool in_ram(uint32_t p, uint32_t size) {
    return p >= 0x80010000u && p < 0x80200000u && size <= 0x80200000u - p && !(p & 3u);
}

int32_t read_s32(uint32_t p) { return (int32_t)psx_mod_read_word(p); }

// Compares a name field with text of up to 15 letters, its end included.
bool named(uint32_t p, const char *text) {
    for (;; ++p, ++text) {
        if (psx_mod_read_byte(p) != (uint8_t)*text) return false;
        if (!*text) return true;
    }
}

// The game ends the list at a size whose low byte is 0.
bool more_records(uint32_t r) { return in_ram(r, 0x90) && psx_mod_read_byte(r); }

bool zone_holds(uint32_t zone, const int32_t at[3]) {
    for (uint32_t i = 0; i < 3; ++i) {
        const int32_t from_center = at[i] - read_s32(zone + 0x08 + 4 * i);
        if (from_center < read_s32(zone + 0x14 + 8 * i) ||
            from_center > read_s32(zone + 0x18 + 8 * i))
            return false;
    }
    return true;
}

uint8_t get_pixel(uint32_t pixels, int x, int y) {
    const uint8_t pair = psx_mod_read_byte(pixels + (uint32_t)(y * kWidth + x) / 2);
    return x & 1 ? pair >> 4 : pair & 15;
}

void set_pixel(uint32_t pixels, int x, int y, uint8_t color) {
    const uint32_t at = pixels + (uint32_t)(y * kWidth + x) / 2;
    const uint8_t pair = psx_mod_read_byte(at);
    psx_mod_write_byte(at, (uint8_t)(x & 1 ? (pair & 0x0F) | color << 4 : (pair & 0xF0) | color));
}

// Splits the background color in two: what reaches the picture's edge becomes
// see-through, and what the letters close in becomes black.
void separate_letters(uint32_t pixels, uint8_t background) {
    std::vector<uint8_t> outside(kWidth * kHeight, 0);
    std::vector<int> todo;
    const auto visit = [&](int x, int y) {
        if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) return;
        const int i = y * kWidth + x;
        if (outside[i] || get_pixel(pixels, x, y) != background) return;
        outside[i] = 1;
        todo.push_back(i);
    };
    for (int x = 0; x < kWidth; ++x) visit(x, 0), visit(x, kHeight - 1);
    for (int y = 0; y < kHeight; ++y) visit(0, y), visit(kWidth - 1, y);
    while (!todo.empty()) {
        const int x = todo.back() % kWidth, y = todo.back() / kWidth;
        todo.pop_back();
        visit(x - 1, y), visit(x + 1, y), visit(x, y - 1), visit(x, y + 1);
    }
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x)
            if (get_pixel(pixels, x, y) == background)
                set_pixel(pixels, x, y, outside[y * kWidth + x] ? 0 : kBlack);
}

// The red blot around Colombia's second "o": only what touches the letter stays.
void trim_colombia_blot(uint32_t pixels) {
    constexpr uint8_t kBlot = 1;
    constexpr int kLeft = 90, kRight = 117;
    const auto letter = [&](int x, int y) {
        return y >= 0 && y < kHeight && get_pixel(pixels, x, y) > kBlot;
    };
    std::vector<int> extra;
    for (int y = 0; y < kHeight; ++y)
        for (int x = kLeft; x < kRight; ++x)
            if (get_pixel(pixels, x, y) == kBlot && !letter(x - 1, y) && !letter(x + 1, y) &&
                !letter(x, y - 1) && !letter(x, y + 1))
                extra.push_back(y * kWidth + x);
    for (int i : extra) set_pixel(pixels, i % kWidth, i / kWidth, 0);
}

void clear_edge(uint32_t pixels) {
    for (int x = 0; x < kWidth; ++x) set_pixel(pixels, x, 0, 0), set_pixel(pixels, x, kHeight - 1, 0);
    for (int y = 0; y < kHeight; ++y) set_pixel(pixels, 0, y, 0), set_pixel(pixels, kWidth - 1, y, 0);
}

// Puts one picture's letters on the board and stands it up. All three signs
// share the one model, which works because only one shows at a time.
bool set_board(uint32_t sign, uint32_t picture, int lean) {
    const uint32_t slot = psx_mod_read_word(sign + 0x2C);
    if (slot >= 100) return false;
    const uint32_t model = psx_mod_read_word(kModels + 4 * slot);
    if (!in_ram(model, 0x64)) return false;
    // Two parts (the board, then the root it hangs from) and eight pictures.
    if (psx_mod_read_word(model + 4) != 2 || psx_mod_read_word(model + 8) != 8) return false;
    const uint32_t board = psx_mod_read_word(model + 0x3C);
    if (!in_ram(board, 0x4C) || psx_mod_read_half(board + 8) != 4) return false;
    const uint32_t corners = psx_mod_read_word(board + 0x44);
    if (!in_ram(corners, 32)) return false;

    // Touch up the pictures once a load, before they are first drawn: that is
    // when the game copies them to video memory. Colombia's background tells.
    uint32_t pixels[3];
    constexpr uint32_t kTouched[3] = {kPictureBelize, kPictureColombia, kPictureTasmania};
    for (int i = 0; i < 3; ++i) {
        const uint32_t p = psx_mod_read_word(model + 0x44 + 4 * kTouched[i]);
        if (!in_ram(p, 24 + kPictureBytes) || psx_mod_read_half(p + 16) != kWidth ||
            psx_mod_read_half(p + 18) != kHeight)
            return false;
        pixels[i] = p + 24;
    }
    constexpr uint8_t kColombiaBackground = 14;
    if (get_pixel(pixels[1], 0, 0) == kColombiaBackground) {
        separate_letters(pixels[0], 0);
        separate_letters(pixels[1], kColombiaBackground);
        trim_colombia_blot(pixels[1]);
        clear_edge(pixels[2]);
    }

    // The corners: bottom left, bottom right, top left, top right. They show the
    // picture's pixels 0 to 246 across and 0 to 46 up.
    const Lettering &l = kLettering[picture];
    for (int c = 0; c < 4; ++c) {
        const int x = ((c & 1 ? 2 * 246 : 0) - l.left - l.right) * kPixelWide / (2 * l.capital);
        const int y = ((c & 2 ? 2 * 46 : 0) - l.bottom - l.top) * kPixelHigh / (2 * l.capital);
        const uint32_t at = corners + 8 * (uint32_t)c;
        psx_mod_write_half(at, (uint16_t)x);
        psx_mod_write_half(at + 2, (uint16_t)y);
        psx_mod_write_half(at + 4, (uint16_t)(-y * lean / 256));
    }
    return true;
}

void on_flip(CPUState *, uint32_t) {
    const uint32_t state = psx_mod_read_word(kLevelStatePtr);
    if (!in_ram(state, 0x20) || psx_mod_read_byte(state + 1) != kLevelCrossroads) return;
    const uint32_t records = psx_mod_read_word(kLevelRecords);
    if (!in_ram(records, 8)) return;
    const int camera = psx_mod_read_byte(state + 3);

    // The signs, and the Eliza in play: the level has one for each camera.
    uint32_t signs[kSigns] = {};
    int sign_count = 0;
    uint32_t eliza = 0;
    for (uint32_t r = records; more_records(r); r += psx_mod_read_word(r)) {
        if (psx_mod_read_half(r + 4) != kTypeThing) continue;
        if (named(r + 0x0C, "lev")) {
            if (sign_count < kSigns) signs[sign_count] = r;
            ++sign_count;
        } else if (psx_mod_read_half(r + 0x42) && psx_mod_read_half(r + 0x40) == camera &&
                   named(r + 0x0C, "elizamenu")) {
            eliza = r;
        }
    }
    if (sign_count != kSigns) return;

    // With a camera change queued, the next picture is another camera's. Leave
    // it blank: the signs of the other two would show at its edge.
    uint32_t number = 0;
    if (eliza && camera >= kFirstSignCamera && !psx_mod_read_word(kCameraQueued)) {
        const int32_t at[3] = {read_s32(eliza + 0x1C), read_s32(eliza + 0x20),
                               read_s32(eliza + 0x24)};
        for (uint32_t r = records; more_records(r); r += psx_mod_read_word(r)) {
            // Where two overlap the last one counts, as in Eliza's code.
            if (psx_mod_read_half(r + 4) == kTypeZone &&
                psx_mod_read_word(r + 0x2C) == kZoneNamed && named(r + 0x34, "name") &&
                zone_holds(r, at))
                number = psx_mod_read_word(r + 0x4C);
        }
        if (number > 7) number = 0;
    }

    const uint32_t picture = kPictureForZone[number];
    for (int i = 0; i < kSigns; ++i) {
        const uint32_t flags = psx_mod_read_word(signs[i] + 0x88);
        // Going straight from one name to another leaves the banner blank for
        // one frame, so 60 FPS doesn't blend two sizes of board.
        const bool renamed = !(flags & kHidden) && psx_mod_read_half(signs[i] + 0x46) != picture;
        const bool show = number && camera == kFirstSignCamera + i && !renamed &&
                          set_board(signs[i], picture, kSignLean[i]);
        psx_mod_write_word(signs[i] + 0x88, show ? flags & ~kHidden : flags | kHidden);
        if (!show) continue;
        psx_mod_write_half(signs[i] + 0x44, 0);
        psx_mod_write_half(signs[i] + 0x46, (uint16_t)picture);
        psx_mod_write_half(signs[i] + 0x5C, (uint16_t)kSignHeading[i]);
    }
}

PSX_MOD_CONSTRUCTOR(smashing_crossroads_register) {
    psx_mod_register_function_entry_plugin(kPluginId, kFnFlip, on_flip);
}

}  // namespace
