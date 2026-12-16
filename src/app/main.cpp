// JabulaniNX: host entry point when built on the ReXGlue runtime (JNX_USE_RENUT_BASE=ON).
// The SDK provides main() (windowed_app_main_sdl.cpp); this file only names the app.

#include "launcher_init.h"

#include "jabulani_app.h"

REX_DEFINE_APP(jabulaninx, JabulaniApp::Create)

#if defined(_WIN32)
// Laptops with two GPUs (here an RTX 3050 next to the Intel UHD): ask the drivers for the fast one. The SDK has these
// in the GPU plugin DLL, but NVIDIA Optimus and AMD PowerXpress only read them from the executable; without them the
// game ran on the Intel GPU at 100 % (PC run, 2026-12-16).
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif
