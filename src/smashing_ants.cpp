// smashing_ants.cpp -- Ants that never marched (mod, Extras, off by default).
//
// Grin and Capybara It (level 16) was going to have ants. The finished game
// still holds nearly all of it, and nothing that starts it:
//
//   0x801F8EC0  antLines (CAPYBARA.BIN), filled by capyAntsInit (0x801F7314)
//               each time the level starts: 20 bytes a trail, the first with
//               no markers ends the list
//                 +0x00  marker the trail starts at, +0x04 marker it ends at
//                 +0x08  1 = in use
//                 +0x0C  game tick it may start on, 3 apart
//               The level has three trails, 400 units long, in the gaps
//               between the obstacles nearest to Darwin. In a marker, +0x14
//               is its place: x, y, z.
//   0x80060784  the 24 kinds of effect, 104 bytes each. 23 is named "ants":
//               black, 8 at a time, one a tick, 8 units a tick for 60 ticks.
//   0x800121E8  partfxCreate(kind, place, pitch, turn): copies a kind into the
//               next of ten slots at 0x8009452C (index at 0x8008D9B8) and
//               returns the slot. The geysers are its only callers.
//   0x8001243C  partfxUpdate(slot, 0): moves the effect on a tick and draws it
//   0x800120E4  particleEmitterRemove(slot): gives its particles back
//
// This calls those, one effect a trail. A turn of 1024 heads down the x axis,
// which is the way every trail runs from its start marker to its end.
//
// Two things are ours:
//   - Depth. The point drawer sorts by z >> *0x80094BE0. The geysers' level
//     sets that; this one leaves 0, and everything past a depth of 2000 is
//     dropped, ants included. It is 2 while they are drawn, then put back.
//   - Size. The point drawer (0x80011208) fills in a TILE's colour and place
//     but never its length or size, so nothing would show. Each ant is 2 x 2.
//
// They only decorate: Darwin's code never looks at them, and the ants
// draw their random numbers (seed at 0x800CFC00) from a seed of their own, so the
// capybaras do what they would have done, and so does the title menu's recorded
// play. Which slots are ours
// is read from the slots themselves (the kind's name and the trail's start), so
// a loaded savestate or a restarted level needs nothing kept here.
#include "smashing_ants.h"

#include "cpu_state.h"
#include "mod_plugins.h"

#include <cstdint>

namespace {

constexpr const char *kPluginId = "slus-01128.extras.ants";

constexpr uint32_t kFnFrameLevelChange = 0x8001D2D0u;
constexpr uint32_t kFnDrawModel = 0x8001961Cu;
constexpr uint32_t kFnCreate = 0x800121E8u;
constexpr uint32_t kFnUpdate = 0x8001243Cu;
constexpr uint32_t kFnRemove = 0x800120E4u;
constexpr uint32_t kFnDrawPoints = 0x80011208u;

constexpr uint32_t kLevelState = 0x8008DA88u;
constexpr uint32_t kTicks = 0x8008DAA8u;
constexpr uint32_t kPaused = 0x800CEB80u;
constexpr uint32_t kDepthShift = 0x80094BE0u;
constexpr uint32_t kNextPacket = 0x8008D9FCu;
constexpr uint32_t kRandomSeed = 0x800CFC00u;
constexpr uint32_t kSlots = 0x8009452Cu;
constexpr uint32_t kSlotSize = 104;
constexpr int kSlotCount = 10;
constexpr uint32_t kAntLines = 0x801F8EC0u;

constexpr uint32_t kLevel = 16;
constexpr uint32_t kKindAnts = 23;
constexpr uint32_t kTurn = 1024;
constexpr int kTrails = 3;
constexpr uint32_t kAntSize = 2u << 16 | 2u;   // height, width

bool g_drawn = false;   // this frame's ants are done
bool g_starting = false;
uint32_t g_seed = 1;     // the ants' own random numbers

bool in_ram(uint32_t a, uint32_t size) {
    return !(a & 3) && a >= 0x80010000u && a <= 0x80200000u - size;
}

// A slot whose effect is called "ants". The name starts two bytes in.
bool is_ants(uint32_t slot) {
    return psx_mod_read_word(slot) >> 16 == ('a' | 'n' << 8) &&
           (psx_mod_read_word(slot + 4) & 0xFFFFFFu) == ('t' | 's' << 8);
}

uint32_t slot_at(uint32_t place) {
    for (int i = 0; i < kSlotCount; ++i) {
        const uint32_t slot = kSlots + kSlotSize * i;
        if (is_ants(slot) && psx_mod_read_word(slot + 0x14) == psx_mod_read_word(place) &&
            psx_mod_read_word(slot + 0x1C) == psx_mod_read_word(place + 8))
            return slot;
    }
    return 0;
}

// The level is about to go: its ants' particles go back to the shared pool,
// which the game itself never empties.
void send_home(CPUState *cpu) {
    for (int i = 0; i < kSlotCount; ++i) {
        const uint32_t slot = kSlots + kSlotSize * i;
        if (!is_ants(slot)) continue;
        psx_mod_call_guest(cpu, kFnRemove, cpu->gpr[31], slot, 0, 0, 0);
        psx_mod_write_word(slot, 0);
    }
}

void on_frame_level_change(CPUState *cpu, uint32_t) {
    g_drawn = false;
    const uint32_t state = psx_mod_read_word(kLevelState);
    if (!in_ram(state, 0x20)) return;
    if (psx_mod_read_byte(state + 1) != kLevel || (psx_mod_read_byte(state + 0x18) & 3)) send_home(cpu);
}

// The drawer's new packets: a length of 3 words, and a size.
void finish_ants(uint32_t from) {
    const uint32_t to = psx_mod_read_word(kNextPacket);
    for (uint32_t p = from; p + 16 <= to; p += 16) {
        psx_mod_write_word(p, (psx_mod_read_word(p) & 0xFFFFFFu) | 3u << 24);
        psx_mod_write_word(p + 12, kAntSize);
    }
}

// With the frame's first model: the camera is set and the picture is open.
void on_draw_model(CPUState *cpu, uint32_t) {
    if (g_drawn) return;
    g_drawn = true;
    const uint32_t state = psx_mod_read_word(kLevelState);
    if (!in_ram(state, 0x20) || psx_mod_read_byte(state + 1) != kLevel || (psx_mod_read_byte(state + 0x18) & 3)) return;

    const uint32_t shift = psx_mod_read_word(kDepthShift), seed = psx_mod_read_word(kRandomSeed);
    const bool paused = psx_mod_read_word(kPaused) != 0;
    psx_mod_write_word(kDepthShift, 2);
    psx_mod_write_word(kRandomSeed, g_seed);
    for (int i = 0; i < kTrails; ++i) {
        const uint32_t line = kAntLines + 20 * i, start = psx_mod_read_word(line);
        if (!in_ram(start, 0x20) || psx_mod_read_half(line + 8) != 1) break;
        const uint32_t place = start + 0x14;
        uint32_t slot = slot_at(place);
        if (!slot) {
            if (paused || psx_mod_read_word(kTicks) < psx_mod_read_word(line + 12)) continue;
            g_starting = true;
            slot = psx_mod_call_guest(cpu, kFnCreate, cpu->gpr[31], kKindAnts, place, 0, kTurn);
            g_starting = false;
            if (!in_ram(slot, kSlotSize)) break;
        }
        const uint32_t packets = psx_mod_read_word(kNextPacket);
        if (!paused) psx_mod_call_guest(cpu, kFnUpdate, cpu->gpr[31], slot, 0, 0, 0);
        else if (const uint32_t first = psx_mod_read_word(slot + 0x3C))   // held still
            psx_mod_call_guest(cpu, kFnDrawPoints, cpu->gpr[31], slot + 0x14, first, 0, 0);
        finish_ants(packets);
    }
    psx_mod_write_word(kDepthShift, shift);
    g_seed = psx_mod_read_word(kRandomSeed);
    psx_mod_write_word(kRandomSeed, seed);
}

PSX_MOD_CONSTRUCTOR(smashing_ants_register) {
    psx_mod_register_function_entry_plugin(kPluginId, kFnFrameLevelChange, on_frame_level_change);
    psx_mod_register_function_entry_plugin(kPluginId, kFnDrawModel, on_draw_model);
}

}  // namespace

int smashing_ants_starting(void) { return g_starting; }
