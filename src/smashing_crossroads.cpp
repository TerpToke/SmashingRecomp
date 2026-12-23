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
//   - the size, 12 times the board's own. The finished country maps have the
//     same names painted into the picture, at about this size on the screen.
//   - standing the board up and turning it to its camera. As stored it lies
//     flat, so the camera sees it edge-on.
//   - two touch-ups. Colombia's picture has a solid black background where the
//     others are see-through, and Tasmania's has a thin line around its edge.
//     Both are made see-through in memory. Belize's letters are hollow on the
//     disc, and stay that way.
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
constexpr int kBoardScale = 12;
constexpr int kBoardHalfWidth = 164;  // the first corner's x, as stored
constexpr uint32_t kPictureBytes = 248 * 48 / 2;  // 4 bits a pixel, low half first
constexpr uint32_t kPictureColombia = 1;
constexpr uint32_t kPictureTasmania = 5;

// Which way each sign turns to face its camera (4096 is a full turn).
constexpr int16_t kSignHeading[kSigns] = {408, -7, -416};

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

// Colombia: the background color becomes the see-through one.
void clear_colombia_background(uint32_t pixels) {
    constexpr uint8_t kBackground = 14;
    for (uint32_t i = 0; i < kPictureBytes; ++i) {
        uint8_t pair = psx_mod_read_byte(pixels + i);
        if ((pair & 15) == kBackground) pair &= 0xF0;
        if ((pair >> 4) == kBackground) pair &= 0x0F;
        psx_mod_write_byte(pixels + i, pair);
    }
}

// Tasmania: so do the outermost pixels.
void clear_tasmania_edge(uint32_t pixels) {
    constexpr uint32_t kRow = 248 / 2;
    for (uint32_t i = 0; i < kRow; ++i) {
        psx_mod_write_byte(pixels + i, 0);
        psx_mod_write_byte(pixels + kPictureBytes - kRow + i, 0);
    }
    for (uint32_t row = pixels; row < pixels + kPictureBytes; row += kRow) {
        psx_mod_write_byte(row, psx_mod_read_byte(row) & 0xF0);
        psx_mod_write_byte(row + kRow - 1, psx_mod_read_byte(row + kRow - 1) & 0x0F);
    }
}

// Stands the board up and enlarges it, and touches up two pictures. All three
// signs share the one model. The first corner tells whether it is done already,
// so this runs once per load. The pictures go to video memory when first drawn,
// which is after this.
bool prepare_board(uint32_t sign) {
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

    const int16_t first_x = (int16_t)psx_mod_read_half(corners);
    if (first_x == -kBoardHalfWidth * kBoardScale) return true;
    if (first_x != kBoardHalfWidth) return false;

    const uint32_t colombia = psx_mod_read_word(model + 0x44 + 4 * kPictureColombia);
    const uint32_t tasmania = psx_mod_read_word(model + 0x44 + 4 * kPictureTasmania);
    if (!in_ram(colombia, 24 + kPictureBytes) || !in_ram(tasmania, 24 + kPictureBytes))
        return false;
    clear_colombia_background(colombia + 24);
    clear_tasmania_edge(tasmania + 24);

    // Stored lying flat (y = 0) and, from the camera, upside down.
    for (uint32_t c = corners; c < corners + 32; c += 8) {
        const int x = (int16_t)psx_mod_read_half(c);
        const int z = (int16_t)psx_mod_read_half(c + 4);
        psx_mod_write_half(c, (uint16_t)(-x * kBoardScale));
        psx_mod_write_half(c + 2, (uint16_t)(z * kBoardScale));
        psx_mod_write_half(c + 4, 0);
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

    for (int i = 0; i < kSigns; ++i) {
        const bool show = number && camera == kFirstSignCamera + i && prepare_board(signs[i]);
        const uint32_t flags = psx_mod_read_word(signs[i] + 0x88);
        psx_mod_write_word(signs[i] + 0x88, show ? flags & ~kHidden : flags | kHidden);
        if (!show) continue;
        psx_mod_write_half(signs[i] + 0x44, 0);
        psx_mod_write_half(signs[i] + 0x46, kPictureForZone[number]);
        psx_mod_write_half(signs[i] + 0x5C, (uint16_t)kSignHeading[i]);
    }
}

PSX_MOD_CONSTRUCTOR(smashing_crossroads_register) {
    psx_mod_register_function_entry_plugin(kPluginId, kFnFlip, on_flip);
}

}  // namespace
