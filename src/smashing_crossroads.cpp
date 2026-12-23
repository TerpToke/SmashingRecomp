// smashing_crossroads.cpp -- Play through the old forest crossroads, level 36
// (MENU): the mod "Forest crossroads" in Extras. Five parts:
//
//   1. The fix that lets the room load. Works whenever the mod is on.
//   2. Home: which room the game returns to between countries.
//   3. X on a path goes to the country Eliza is facing.
//   4. The signs: country names on the blank banners.
//   5. Left and right follow the screen.
//
// Parts 2 to 5 only work once the player picks something other than "Comvee
// only", the default. With that, the game and this room are as they are on the
// disc. The choice can change at any time, and the next trip follows it. The
// game's save doesn't hold where you are, so both homes share it.
//
// THE FIX. Three things in the level are named "lev": the signs. The code that
// ran them was taken out of the game, and its name with it, so the game can't
// find "lev" in its list of things (0x8006226C). It doesn't check for that: it
// takes what lies in front of the list for the sign's code, and jumps to
// address 0.
//
//   0x8001E3DC  sets up a thing in a level (a0): looks up its name, fills in
//               its fields, then calls its own start routine
//
// For "lev" the hook does the same setup and gives the sign routines that do
// nothing, two the game already has for the thing behind its boot logos. No
// other level has a thing the list doesn't know.
//
// HOME. Every trip in the game goes through go_to_level (0x8001B7C0), which
// leaves the level and entry it wants in the level state. The hook sits at
// 0x8001D2D0, the once-a-frame check that starts the load, and changes the
// destination there, going by the level being left:
//
//   to the Comvee, from the title menu, the ending, a map or a chapter:
//       the crossroads, when that is home, on the camera that shows the path
//       to the country just left
//   to the Comvee from the Comvee (its credits):   left alone
//   to the Comvee from the crossroads, Triangle:   left alone
//   to the Comvee from the crossroads, pause Quit: the title menu
//   to the title from the Comvee, Triangle:        the crossroads
//
// So Triangle goes back and forth between the two rooms, and the way out to the
// title menu is Quit in the crossroads' pause menu. Jumps from Level select are
// left alone. When all 14 chapters are done the game swaps in its ending after
// this hook, in the load itself (0x8001CD38), so the ending still plays.
//
// The crossroads' overview, camera 1, uses the Comvee's wide lens, and nothing
// in the game puts it back for a trip from here. The hook does, as the Comvee's
// own exit does (see smashing_levelselect.cpp).
//
// X. Eliza's code (0x801F6BB0 in MENU.BIN) goes to the level in her +0x62 when
// X is pressed, and to nowhere when that is 0. On the country maps the sign
// "lev2" fills it in. Here nothing does, and it keeps its start value, 1. The
// zones in front of the paths count the countries in the order of their map
// levels, 37 to 43, so the number is all it takes. One catch: in her code 43
// stands for level 0, for Bamboo Baffle on the map of Kenya. A trip from here to
// level 0 is therefore Kenya's.
//
// THE SIGNS ARE OUR RECONSTRUCTION. Still on the disc, and used here:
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
//   - that the banner names the path Eliza stands in front of. The zones point
//     that way. Between two zones it names the nearest path in the view, so a
//     name is always up in the three close-up views, and X always has a place to
//     go. On the country maps the game takes the name down there instead.
//   - the size and place. Every name gets the same capital height, about 20 of
//     the picture's 240 lines, and is centered on the banner. That is a little
//     smaller than the names painted on the finished country maps, so nothing
//     hangs over the banner's ragged edge.
//   - turning the board square to its camera. As stored it stands upright and
//     reads the right way round, but it is tiny: 21 by 2 of the picture's 512
//     by 240 pixels.
//   - touch-ups to three pictures, in memory only. Belize's letters are empty
//     outlines on the disc and are filled in black like the other six.
//     Colombia's solid black background becomes see-through, and the thick red
//     blot around its second "o" is cut down to an outline. Tasmania's loses a
//     thin line around its edge.
//
// In a model x runs to the left as you look at it, y in depth and z up. The game
// turns that into its own axes as it draws, and turns the finished picture half
// way round (0x80017FE8), so its view matrix looks upside down.
//
// A save state keeps the signs as they were when it was made.
//
// WALKING. Eliza's code turns the pad or the stick into a point to walk to, by
// the level's axes: right is always +x and up always -z. In the middle view that
// is right and up on the screen, but the left and right views are turned 36
// degrees, so there she walks diagonally. That is how the game was made. Here the
// point is turned the same way as the camera, as Eliza's code measures how far
// off it is:
//
//   0x8001FEE0  distance between two points (a0, a1); called at 0x801F7130
//   0x800C9510  the view: the first row is the screen's x, times 1.6
//
// The signs and X are done at the game's picture flip, after this frame's
// drawing and before a queued camera change takes effect:
//
//   0x80013A34  flip, once per game frame
//   0x8008DA50  a camera change is queued (0x8001B918 applies it after the flip)
//   0x8008DA78  the level's records: size at +0, type at +4
//   0x8008DA88  the level state: level ID at +1, camera at +3, a change of
//               level at +0x18 (bits 0-1), its entry at +0x1C and ID at +0x1D
//   0x800C8AF8  the loaded models, by a thing's +0x2C
//
// In a thing: name +0x0C, place +0x1C, camera it belongs to +0x40, in play
// +0x42, frame and move +0x44, heading +0x5C, flags +0x88. In a zone: center
// +0x08, low and high edge per axis from +0x14, kind +0x2C, name +0x34, number
// +0x4C. In Eliza: what she is doing +0x5E, where X goes +0x62. More in docs/research/levels.md.
#include "smashing_crossroads.h"

#include "cpu_state.h"
#include "mod_plugins.h"
#include "smashing_levelselect.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

constexpr const char *kPluginId = SMASHING_CROSSROADS_PACKAGE;
constexpr uint32_t kFnFlip = 0x80013A34u;
constexpr uint32_t kCameraQueued = 0x8008DA50u;
constexpr uint32_t kLevelRecords = 0x8008DA78u;
constexpr uint32_t kLevelStatePtr = 0x8008DA88u;
constexpr uint32_t kModels = 0x800C8AF8u;
constexpr uint32_t kFnFrameLevelChange = 0x8001D2D0u;
constexpr uint32_t kFnSetLens = 0x8001AFC0u;
constexpr uint32_t kLensNormal = 440;

constexpr uint32_t kFnDistance = 0x8001FEE0u;
constexpr uint32_t kElizaWalksReturn = 0x801F7138u;  // back from there to Eliza's code
constexpr uint32_t kView = 0x800C9510u;
constexpr int64_t kViewXLength = 0x1999;  // of its first row

constexpr uint32_t kFnSetUpThing = 0x8001E3DCu;
constexpr uint32_t kFnDrawThing = 0x8001E2E4u;    // draws a thing's model; the game's default
constexpr uint32_t kFnDoNothing = 0x80031854u;    // jr $ra
constexpr uint32_t kFnNoResponse = 0x8003185Cu;   // jr $ra
constexpr uint32_t kModelSlots = 0x800CBA94u;     // which loaded model each thing uses
constexpr uint32_t kThingCount = 0x8008D89Cu;     // -0x7FD4(gp), a byte
constexpr uint32_t kNameLev = 0x0076656Cu;        // "lev" and its end

constexpr int kLevelBamboo = 0;
constexpr int kLevelCrossroads = SMASHING_LEVEL_CROSSROADS;
constexpr int kLevelFirstMap = 37;
constexpr int kLevelKenyaMap = 43;
constexpr int kLevelComvee = 44;
constexpr int kLevelTitleMenu = 45;

// What Eliza is doing in the room, her +0x5E.
constexpr uint32_t kStanding = 1;
constexpr uint32_t kWalking = 2;
constexpr uint32_t kLeaving = 14;  // X or Triangle was pressed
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

// Which way each sign turns to face its camera (4096 is a full turn).
constexpr int16_t kSignHeading[kSigns] = {408, -7, -416};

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

// The paths each close-up view shows. Canada and Egypt are each in two.
struct Paths { uint32_t first, last; };
constexpr Paths kPathsInView[kSigns] = {{1, 3}, {3, 5}, {5, 7}};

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

// How far a place is from a zone, squared; 0 inside it.
int64_t distance_to_zone(uint32_t zone, const int32_t at[3]) {
    int64_t sum = 0;
    for (uint32_t i = 0; i < 3; ++i) {
        const int64_t from_center = (int64_t)at[i] - read_s32(zone + 0x08 + 4 * i);
        const int64_t low = read_s32(zone + 0x14 + 8 * i), high = read_s32(zone + 0x18 + 8 * i);
        const int64_t off = from_center < low    ? low - from_center
                            : from_center > high ? from_center - high
                                                 : 0;
        sum += off * off;
    }
    return sum;
}

// The path Eliza is at in a close-up view: the zone she is in, or else the
// nearest one of a path the view shows. Where two zones overlap the last one
// counts, as in Eliza's code.
uint32_t path_at(uint32_t records, int camera, const int32_t at[3]) {
    const Paths &view = kPathsInView[camera - kFirstSignCamera];
    uint32_t path = 0;
    int64_t nearest = 0;
    for (uint32_t r = records; more_records(r); r += psx_mod_read_word(r)) {
        if (psx_mod_read_half(r + 4) != kTypeZone || psx_mod_read_word(r + 0x2C) != kZoneNamed ||
            !named(r + 0x34, "name"))
            continue;
        const uint32_t number = psx_mod_read_word(r + 0x4C);
        if (number < 1 || number > 7) continue;
        const int64_t distance = distance_to_zone(r, at);
        if (distance && (number < view.first || number > view.last)) continue;
        if (!path || distance < nearest || !distance) path = number, nearest = distance;
    }
    return path;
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

// Puts one picture's letters on the board, at the banner's size. All three signs
// share the one model, which works because only one shows at a time.
bool set_board(uint32_t sign, uint32_t picture) {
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
        const int x = (l.left + l.right - (c & 1 ? 2 * 246 : 0)) * kPixelWide / (2 * l.capital);
        const int z = ((c & 2 ? 2 * 46 : 0) - l.bottom - l.top) * kPixelHigh / (2 * l.capital);
        const uint32_t at = corners + 8 * (uint32_t)c;
        psx_mod_write_half(at, (uint16_t)x);
        psx_mod_write_half(at + 2, 0);
        psx_mod_write_half(at + 4, (uint16_t)z);
    }
    return true;
}

const char *const kHomeValues[SMASHING_HOME_COUNT] = {"comvee_only", "comvee", "crossroads"};
std::atomic<int> g_enabled{0};
std::atomic<int> g_home{SMASHING_HOME_COMVEE_ONLY};
unsigned g_jumps = 0;  // Level select jumps known about; emulation thread only

// The Eliza in play: the level has one for each camera.
uint32_t find_eliza(uint32_t records, int camera) {
    uint32_t eliza = 0;
    for (uint32_t r = records; more_records(r); r += psx_mod_read_word(r))
        if (psx_mod_read_half(r + 4) == kTypeThing && psx_mod_read_half(r + 0x42) &&
            psx_mod_read_half(r + 0x40) == camera && named(r + 0x0C, "elizamenu"))
            eliza = r;
    return eliza;
}

// The camera that shows the path to the country a level is in. Canada and Egypt
// are each in two views.
int camera_for(int level) {
    constexpr int kLeft = 2, kMiddle = 3, kRight = 4, kOverview = 1;
    switch (level) {
    case 37: case 2: case 3: case 31:                    // Tasmania
    case 38: case 25: case 33: case 34:                  // Belize
    case 39: case 4: case 27:                            // Canada
        return kLeft;
    case 40: case 16: case 32:                           // Colombia
    case 41: case 18: case 19: case 20: case 21: case 22: case 23: case 24: case 26:  // Egypt
        return kMiddle;
    case 42: case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 13:
    case 14: case 15: case 17:                           // Iceland
    case 43: case 0: case 1: case 28: case 29: case 30:  // Kenya
        return kRight;
    default:
        return kOverview;  // the title menu, the ending, the Comvee
    }
}

struct Trip { int level, entry; };

// Where a trip should go instead. `eliza_leaves`: in the crossroads, she was
// sent off with X or Triangle.
Trip reroute(int home, int from, Trip to, bool eliza_leaves) {
    if (home == SMASHING_HOME_COMVEE_ONLY) return to;
    if (from == kLevelCrossroads) {
        if (to.level == kLevelBamboo) return {kLevelKenyaMap, 1};
        if (to.level == kLevelComvee && !eliza_leaves) return {kLevelTitleMenu, 1};
        return to;
    }
    if (from == kLevelComvee)
        return to.level == kLevelTitleMenu ? Trip{kLevelCrossroads, 1} : to;
    if (to.level == kLevelComvee && home == SMASHING_HOME_CROSSROADS)
        return {kLevelCrossroads, camera_for(from)};
    return to;
}

// The checkpoint box offers "SELECT to go back to Commvee". Both texts take the
// same room, the zeros after them included.
void set_checkpoint_text(int home) {
    constexpr uint32_t kText = 0x80061EF6u;
    constexpr uint32_t kSize = 0x3A;
    static const char kComvee[kSize + 1] =
        "Commvee without Saving or \n\x1F to Save and play next game\0\0";
    static const char kForest[kSize + 1] =
        "the forest without Saving or\n\x1F to Save and play next game";
    const bool forest = home == SMASHING_HOME_CROSSROADS;
    const char *const want = forest ? kForest : kComvee;
    const char *const have = forest ? kComvee : kForest;
    if (psx_mod_read_byte(kText) != (uint8_t)have[0]) return;
    for (uint32_t i = 0; i < kSize; ++i)
        if (psx_mod_read_byte(kText + i) != (uint8_t)have[i]) return;
    for (uint32_t i = 0; i < kSize; ++i) psx_mod_write_byte(kText + i, (uint8_t)want[i]);
}

void on_frame_level_change(CPUState *cpu, uint32_t) {
    const uint32_t state = psx_mod_read_word(kLevelStatePtr);
    if (!in_ram(state, 0x20)) return;  // before the game sets up its first level
    const int home = g_home.load(std::memory_order_relaxed);
    set_checkpoint_text(home);

    // Level select may jump before or after this hook, in the same frame.
    int target;
    const unsigned jumps = smashing_levelselect_jumps(&target);
    const bool jumped = jumps != g_jumps;
    g_jumps = jumps;
    if (jumped || (psx_mod_read_word(state + 0x18) & 3u) != 1) return;

    const int from = psx_mod_read_byte(state + 1);
    const Trip asked = {psx_mod_read_byte(state + 0x1D), psx_mod_read_byte(state + 0x1C)};
    bool eliza_leaves = false;
    if (from == kLevelCrossroads) {
        const uint32_t records = psx_mod_read_word(kLevelRecords);
        const uint32_t eliza =
            in_ram(records, 8) ? find_eliza(records, psx_mod_read_byte(state + 3)) : 0;
        eliza_leaves = eliza && psx_mod_read_half(eliza + 0x5E) == kLeaving;
    }
    const Trip trip = reroute(home, from, asked, eliza_leaves);
    if (trip.level != asked.level || trip.entry != asked.entry) {
        psx_mod_write_byte(state + 0x1D, (uint8_t)trip.level);
        psx_mod_write_byte(state + 0x1C, (uint8_t)trip.entry);
    }
    if (from == kLevelCrossroads)
        psx_mod_call_guest(cpu, kFnSetLens, cpu->gpr[31], kLensNormal, 0, 0, 0);
}

// What 0x8001E3DC does, field for field, with routines of our choice.
void on_set_up_thing(CPUState *cpu, uint32_t) {
    const uint32_t thing = cpu->gpr[4];
    if (psx_mod_read_word(thing + 12) != kNameLev) return;

    psx_mod_write_word(thing + 0x2C,
                       psx_mod_read_half(kModelSlots + 2u * psx_mod_read_half(thing + 8)));
    psx_mod_write_word(thing + 0x30, kFnDoNothing);   // every frame
    psx_mod_write_word(thing + 0x34, kFnNoResponse);  // when something calls on it
    psx_mod_write_word(thing + 0x38, kFnDrawThing);
    psx_mod_write_word(thing + 0x3C, kFnDoNothing);   // on leaving the level
    psx_mod_write_half(thing + 0x44, 0);              // frame
    psx_mod_write_half(thing + 0x46, 0);              // move
    psx_mod_write_word(thing + 0x4C, 0x800);
    psx_mod_write_word(thing + 0x54, 0);
    for (uint32_t c = 0x58; c <= 0x5A; ++c) psx_mod_write_byte(thing + c, 0x80);  // colour
    psx_mod_write_half(thing + 0x5C, 0);              // heading
    psx_mod_write_half(thing + 0x6A, 0xFFFF);
    for (uint32_t f = 0x70; f <= 0x84; f += 4) psx_mod_write_word(thing + f, 0);
    psx_mod_write_word(thing + 0x88, 0x10000);

    uint8_t number = psx_mod_read_byte(kThingCount);
    if (!number) number = 1;
    psx_mod_write_byte(kThingCount, (uint8_t)(number + 1));

    // A thing can belong to one camera (+0x40); it starts only if that one is on.
    const uint32_t camera = psx_mod_read_half(thing + 0x40);
    const bool on = !camera ||
                    camera == psx_mod_read_byte(psx_mod_read_word(kLevelStatePtr) + 3);
    psx_mod_write_byte(thing + 0x8F, on ? number : 0);
    psx_mod_write_half(thing + 0x42, on ? 1 : 0);

    psx_mod_finish_function(cpu);
}

void on_flip(CPUState *, uint32_t) {
    if (g_home.load(std::memory_order_relaxed) == SMASHING_HOME_COMVEE_ONLY) return;
    const uint32_t state = psx_mod_read_word(kLevelStatePtr);
    if (!in_ram(state, 0x20) || psx_mod_read_byte(state + 1) != kLevelCrossroads) return;
    const uint32_t records = psx_mod_read_word(kLevelRecords);
    if (!in_ram(records, 8)) return;
    const int camera = psx_mod_read_byte(state + 3);

    uint32_t signs[kSigns] = {};
    int sign_count = 0;
    for (uint32_t r = records; more_records(r); r += psx_mod_read_word(r)) {
        if (psx_mod_read_half(r + 4) != kTypeThing || !named(r + 0x0C, "lev")) continue;
        if (sign_count < kSigns) signs[sign_count] = r;
        ++sign_count;
    }
    if (sign_count != kSigns) return;
    const uint32_t eliza = find_eliza(records, camera);

    // With a camera change queued, the next picture is another camera's. Leave
    // it blank: the signs of the other two would show at its edge.
    uint32_t number = 0;
    if (eliza && camera >= kFirstSignCamera && !psx_mod_read_word(kCameraQueued)) {
        const int32_t at[3] = {read_s32(eliza + 0x1C), read_s32(eliza + 0x20),
                               read_s32(eliza + 0x24)};
        number = path_at(records, camera, at);
    }

    // X goes where the banner says, and nowhere in the overview. Once she is
    // leaving, +0x62 is the trip under way.
    if (eliza) {
        const uint32_t doing = psx_mod_read_half(eliza + 0x5E);
        if (doing == kStanding || doing == kWalking)
            psx_mod_write_half(eliza + 0x62,
                               (uint16_t)(number ? kLevelFirstMap - 1 + number : 0));
    }

    const uint32_t picture = kPictureForZone[number];
    for (int i = 0; i < kSigns; ++i) {
        const uint32_t flags = psx_mod_read_word(signs[i] + 0x88);
        // Going straight from one name to another leaves the banner blank for
        // one frame, so 60 FPS doesn't blend two sizes of board.
        const bool renamed = !(flags & kHidden) && psx_mod_read_half(signs[i] + 0x46) != picture;
        const bool show = number && camera == kFirstSignCamera + i && !renamed &&
                          set_board(signs[i], picture);
        psx_mod_write_word(signs[i] + 0x88, show ? flags & ~kHidden : flags | kHidden);
        if (!show) continue;
        psx_mod_write_half(signs[i] + 0x44, 0);
        psx_mod_write_half(signs[i] + 0x46, (uint16_t)picture);
        psx_mod_write_half(signs[i] + 0x5C, (uint16_t)kSignHeading[i]);
    }
}

void on_distance(CPUState *cpu, uint32_t) {
    if (cpu->gpr[31] != kElizaWalksReturn ||
        g_home.load(std::memory_order_relaxed) == SMASHING_HOME_COMVEE_ONLY)
        return;
    const uint32_t state = psx_mod_read_word(kLevelStatePtr);
    if (!in_ram(state, 0x20) || psx_mod_read_byte(state + 1) != kLevelCrossroads) return;
    const uint32_t here = cpu->gpr[4], there = cpu->gpr[5];
    if (!in_ram(here, 12) || !in_ram(there, 12)) return;

    // Where right on the screen points in the level. The view's x runs the other way.
    const int64_t right_x = -(int64_t)(int16_t)psx_mod_read_half(kView);
    const int64_t right_z = -(int64_t)(int16_t)psx_mod_read_half(kView + 4);
    const int64_t length = right_x * right_x + right_z * right_z;
    constexpr int64_t kWanted = kViewXLength * kViewXLength;
    if (length < kWanted * 9 / 10 || length > kWanted * 11 / 10) return;  // not a view yet

    const int64_t x = (int64_t)read_s32(there) - read_s32(here);
    const int64_t z = (int64_t)read_s32(there + 8) - read_s32(here + 8);
    psx_mod_write_word(there, (uint32_t)(read_s32(here) +
                                         (int32_t)((x * right_x - z * right_z) / kViewXLength)));
    psx_mod_write_word(there + 8, (uint32_t)(read_s32(here + 8) +
                                             (int32_t)((x * right_z + z * right_x) / kViewXLength)));
}

int home_from(const char *value) {
    for (int i = 0; i < SMASHING_HOME_COUNT; ++i)
        if (!std::strcmp(value, kHomeValues[i])) return i;
    return SMASHING_HOME_COMVEE_ONLY;
}

void on_activate() {
    char value[32];
    int target;
    psx_mod_option_value(SMASHING_CROSSROADS_PACKAGE, SMASHING_CROSSROADS_FEATURE,
                         SMASHING_CROSSROADS_OPTION, value, sizeof value);
    g_home.store(home_from(value), std::memory_order_relaxed);
    g_jumps = smashing_levelselect_jumps(&target);
    g_enabled.store(1, std::memory_order_relaxed);
}

void on_session_reset() {
    g_enabled.store(0, std::memory_order_relaxed);
    g_home.store(SMASHING_HOME_COMVEE_ONLY, std::memory_order_relaxed);
}

int on_option_changed(const char *option, const char *value) {
    if (std::strcmp(option, SMASHING_CROSSROADS_OPTION)) return 0;
    g_home.store(home_from(value), std::memory_order_relaxed);
    return 1;
}

PSX_MOD_CONSTRUCTOR(smashing_crossroads_register) {
    psx_mod_register_activation_plugin(kPluginId, on_activate);
    psx_mod_register_session_reset_plugin(kPluginId, on_session_reset);
    psx_mod_register_option_changed_plugin(kPluginId, on_option_changed);
    psx_mod_register_function_entry_plugin(kPluginId, kFnSetUpThing, on_set_up_thing);
    psx_mod_register_function_entry_plugin(kPluginId, kFnFrameLevelChange, on_frame_level_change);
    psx_mod_register_function_entry_plugin(kPluginId, kFnFlip, on_flip);
    psx_mod_register_function_entry_plugin(kPluginId, kFnDistance, on_distance);
}

}  // namespace

int smashing_crossroads_enabled(void) { return g_enabled.load(std::memory_order_relaxed); }
int smashing_crossroads_home(void) { return g_home.load(std::memory_order_relaxed); }
void smashing_crossroads_set_home(int home) {
    if (smashing_crossroads_enabled() && home >= 0 && home < SMASHING_HOME_COUNT)
        g_home.store(home, std::memory_order_relaxed);
}
const char *smashing_crossroads_home_value(int home) {
    return kHomeValues[home < 0 || home >= SMASHING_HOME_COUNT ? 0 : home];
}
