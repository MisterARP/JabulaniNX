// JabulaniNX: host entry point when built on the ReXGlue runtime (JNX_USE_RENUT_BASE=ON).
// The SDK provides main() (windowed_app_main_sdl.cpp); this file only names the app.

#include "launcher_init.h"

#include "jabulani_app.h"

REX_DEFINE_APP(jabulaninx, JabulaniApp::Create)
