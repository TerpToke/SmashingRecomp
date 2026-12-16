// smashing_gpu.cpp — ask a hybrid-graphics PC for its dedicated GPU.
//
// On a PC with both integrated and dedicated graphics, the NVIDIA (Optimus)
// and AMD (switchable graphics) drivers start a program on the integrated chip
// unless its .exe exports these two symbols, which the drivers read when the
// program starts. Smashing renders at up to 32x, and the Best preset matches
// the display's resolution, which an integrated chip can't keep up with.
//
// Nothing changes on a PC with one GPU, and players can still choose for
// themselves in Windows' Settings > System > Display > Graphics or in the
// driver's control panel, which take precedence over these hints.
#if defined(_WIN32)
#include <cstdint>

extern "C" {
__declspec(dllexport) std::uint32_t NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif
