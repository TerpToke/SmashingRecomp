// smashing_stick.cpp -- the analog stick. Built in, not a mod: the hooks need a
// package to run from, so slus-01128.core.controls is always on and hidden. Lets
// the game's own analog walking work, and makes the stick a calm D-pad
// everywhere the game wants a D-pad.
//
// Without it the pad starts digital and the runtime turns each stick axis into
// a full D-pad press at 10% of its travel, so at full tilt anything more than
// about 6 degrees off straight is a diagonal.
//
// What the game does with a DualShock, read from the SLUS-01128 main program:
//
//   0x80016294  reads the pads, once per game frame from the main loop
//   0x80016934  get_axis(player, &x, &y): the left stick, -0x1000..0x1000.
//               Eliza's walking code calls it every frame she can walk. D-pad
//               bits win; otherwise she walks along the stick, any direction
//   0x800C7C80  player 1's pad flags. Bit 0x20: this level uses the stick as a
//               D-pad. Each level sets or clears it when the player starts.
//               The game's own conversion needs about 94% of the travel and
//               has dead gaps between straight and diagonal
//
// Menus and cutscenes read only the buttons. So the left stick is sent as a
// D-pad when the level's flag asks for one or when nothing has read the axes
// for a frame, and as a real stick otherwise. A pad set to Digital in the
// launcher stays digital and always gets the D-pad version.
//
// Nothing here writes game RAM; it only decides what the pad reports.
// docs/research/analog-stick.md has the details.
#include "smashing_stick_math.h"

#include "cpu_state.h"
#include "mod_plugins.h"

#include <cstdint>

namespace {

constexpr const char *kPluginId = "slus-01128.core.controls";
constexpr uint32_t kReadPads = 0x80016294u, kReadPadsWord = 0x27BDFFE0u;
constexpr uint32_t kGetAxis = 0x80016934u, kGetAxisWord = 0x00041080u;
constexpr uint32_t kPadFlags = 0x800C7C80u;
constexpr uint32_t kStickIsDpad = 0x20u;

// Game frames since the axes were last read. The pad is sampled between the
// two hooks or after both, so 1 still means "read last frame". Starts high:
// a D-pad until the game shows it is using the stick.
constexpr uint32_t kLongAgo = 1000;
uint32_t g_frames_since_axis = kLongAgo;  // emulation thread only

void on_read_pads(CPUState *, uint32_t) {
    if (g_frames_since_axis < kLongAgo) ++g_frames_since_axis;
}

void on_get_axis(CPUState *, uint32_t) { g_frames_since_axis = 0; }

bool game_wants_stick() {
    return g_frames_since_axis <= 1 && !(psx_mod_read_word(kPadFlags) & kStickIsDpad);
}

int transform(const PSXModPadFrame *in, PSXModPadOutput *out) {
    if (in->host_flags & PSX_MOD_PAD_HOST_SOURCE) return 0;
    if (in->type != PSX_MOD_PAD_DIGITAL && in->type != PSX_MOD_PAD_DUALSHOCK) return 0;
    out->type = in->type;
    out->buttons = in->buttons;
    out->lx = out->ly = out->rx = out->ry = 0x80;
    const bool analog = in->type == PSX_MOD_PAD_DUALSHOCK;
    if (analog) {
        out->rx = in->rx;
        out->ry = in->ry;
    }
    if (analog && game_wants_stick()) {
        out->lx = in->lx;
        out->ly = in->ly;
        smashing_stick::scale(out->lx, out->ly);
    } else if ((in->buttons & smashing_stick::kDpad) == smashing_stick::kDpad) {
        // Buttons are active low. A held D-pad wins over the stick.
        out->buttons &= ~smashing_stick::dpad(in->lx, in->ly);
    }
    return 1;
}

void on_activate() {
    PSXModPadTransform t{};
    t.struct_size = sizeof t;
    t.allowed_types = PSX_MOD_PAD_TYPE_BIT(PSX_MOD_PAD_DIGITAL) |
                      PSX_MOD_PAD_TYPE_BIT(PSX_MOD_PAD_DUALSHOCK) |
                      PSX_MOD_PAD_TYPE_BIT(PSX_MOD_PAD_JOGCON) |
                      PSX_MOD_PAD_TYPE_BIT(PSX_MOD_PAD_NEGCON);
    t.initial_type = PSX_MOD_PAD_DUALSHOCK;
    t.transform = transform;
    psx_mod_set_pad_transform(0, &t);
}

void forget() { g_frames_since_axis = kLongAgo; }

PSX_MOD_CONSTRUCTOR(smashing_stick_register) {
    psx_mod_register_activation_plugin(kPluginId, on_activate);
    psx_mod_register_session_reset_plugin(kPluginId, forget);
    psx_mod_register_savestate_plugin(kPluginId, forget);
    psx_mod_register_instruction_plugin(kPluginId, kReadPads, kReadPadsWord, on_read_pads);
    psx_mod_register_instruction_plugin(kPluginId, kGetAxis, kGetAxisWord, on_get_axis);
}

}  // namespace
