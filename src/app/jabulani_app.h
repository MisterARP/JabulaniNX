// JabulaniNX: the ReXGlue application. The recompiled launcher (default.xex) is the entry point; it loads the
// recompiled game DLL (fifadllzf.xex -> jabulani_fifadllzf) through XexLoadImage, which the runtime maps to the
// module registry the code generator writes (generated/launcher/module_registry.cpp).
#pragma once

#if defined(_WIN32)
// winmm's timeBeginPeriod, declared here to keep windows.h out of the generated code's headers.
extern "C" __declspec(dllimport) unsigned int __stdcall timeBeginPeriod(unsigned int period);
#endif

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/rex_app.h>

class JabulaniApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<JabulaniApp>(new JabulaniApp(ctx, "jabulaninx", PPCImageConfig));
  }

  // The game's own settings, before the runtime reads them.
  void OnPreSetup(rex::RuntimeConfig& config) override {
#if defined(_WIN32)
    // Guest Sleep(n) and timed waits run on host timers; Windows rounds them up to its 15.6 ms tick unless a process
    // asks for 1 ms. The runtime never asks, so every Sleep(1) of the game's loaders cost ~16 ms.
    timeBeginPeriod(1);
#endif
#if !defined(__SWITCH__)
    // The stock Xenos GPU plugin until the reNut renderer is wired in; --gpu_plugin still overrides it.
    if (config.gpu_plugin.empty()) config.gpu_plugin = "xenos";
#endif
    // The save system passes the profile's XUID as a 64-bit argument (sub_8319C5D0: ld r3,80(r1), then the call to
    // XamContentAggregateCreateEnumerator at 0x8319C670). With the base's default (the low word only) it lists
    // 00000000BABEBABE instead of B13EBABEBABEBABE, never sees the WCSettings save it just wrote, and stops on
    // "Checking your history" at the profile setup (PC run, 2026-12-16; the PC port's NOTES.md, rounds 28-29).
    rex::cvar::SetFlagByName("kernel_u64_args_whole", "true");
#if !defined(__SWITCH__)
    // The keyboard plays as a controller on PC (Space = A, Backspace = B, Return = Start, WASD = left stick; the
    // keybind_* options). The SDK leaves it off by default, so without this only a real gamepad worked.
    rex::cvar::SetFlagByName("mnk_mode", "true");
#endif
  }

  // Defaults for options of the GPU plugin. It loads after OnPreSetup and registers its options late; values from the
  // built-in config wait for that registration, and a user config or the command line still overrides them.
  std::string_view BuiltInConfig() const override {
    return
        // The game binds textures whose fetch constant has type 2 ("invalid texture") in menus and matches (about
        // 17,000 warnings in a half). The console samples them as ordinary textures; skipping them drew black squares.
        "gpu_allow_invalid_fetch_constants = true\n"
        // D3D12 render targets through rasterizer-ordered views. With the default on an NVIDIA GPU (RTV) the match
        // loading screen, the cut-scene wipes and replay transitions came out pure black for seconds; with ROV they
        // draw, and the pitch shows 10 s after Play Match instead of 35 (PC runs r1/r2, 2026-12-16).
        "render_target_path_d3d12 = \"rov\"\n";
  }
};
