// JabulaniNX: the ReXGlue application. The recompiled launcher (default.xex) is the entry point; it loads the
// recompiled game DLL (fifadllzf.xex -> jabulani_fifadllzf) through XexLoadImage, which the runtime maps to the
// module registry the code generator writes (generated/launcher/module_registry.cpp).
#pragma once

#if defined(_WIN32)
// winmm's timeBeginPeriod, declared here to keep windows.h out of the generated code's headers.
extern "C" __declspec(dllimport) unsigned int __stdcall timeBeginPeriod(unsigned int period);
#endif

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>

#if JNX_RENUT_RENDERER
#include "jnx_renut_loader.h"
#endif

#if defined(__SWITCH__)
std::string JnxNxlinkLogTarget();  // jnx_switch_app_symbols.cpp
#endif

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
#if JNX_RENUT_RENDERER
    // Renut's renderer (in the game DLL): no SDK graphics system and no GPU plugin. banjo_renderer = "emulated" keeps
    // the SDK's emulated GPU as a reference.
    if (const JnxRenutApi *renut = JnxRenutActive()) {
      renut->configure_runtime(config);
    } else
#endif
    {
#if !defined(__SWITCH__)
      // The SDK's Xenos GPU plugin; --gpu_plugin still overrides it.
      if (config.gpu_plugin.empty()) config.gpu_plugin = "xenos";
#endif
    }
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

#if JNX_RENUT_RENDERER
  // Renut's renderer draws the SDK's ImGui through its own plume drawer, and resizes its swapchain itself.
  std::unique_ptr<rex::ui::ImmediateDrawer> OnCreateImmediateDrawer() override {
    if (const JnxRenutApi *renut = JnxRenutActive())
      return std::unique_ptr<rex::ui::ImmediateDrawer>(renut->create_overlay_drawer());
    return rex::ReXApp::OnCreateImmediateDrawer();
  }
  void OnWindowPixelSizeChanged(uint32_t pixel_width, uint32_t pixel_height) override {
    rex::ReXApp::OnWindowPixelSizeChanged(pixel_width, pixel_height);
    if (const JnxRenutApi *renut = JnxRenutActive()) renut->on_window_resized();
  }
  // The window exists here: the renderer comes up before the game starts.
  std::optional<rex::PathConfig> OnFinalizePaths(const rex::PathConfig& defaults,
                                                 std::function<void(rex::PathConfig)> resume) override {
    if (const JnxRenutApi *renut = JnxRenutActive())
      renut->start_renderer(
          app_context(), [](void* self) { return static_cast<JabulaniApp*>(self)->imgui_drawer(); }, this);
    return rex::ReXApp::OnFinalizePaths(defaults, std::move(resume));
  }
  // The record heap and the renderer's physical blocks, before the game's own memory setup takes the free guest
  // physical memory.
  void OnPreLaunchModule() override {
    if (const JnxRenutApi *renut = JnxRenutActive()) renut->prepare_before_game();
  }
  void OnShutdown() override {
    if (const JnxRenutApi *renut = JnxRenutActive()) renut->shutdown_renderer();
  }
#endif

  // A game_root folder next to the executable when no game_data_root was given: on the Switch,
  // sdmc:/switch/jabulaninx/game_root (the extracted disc).
  void OnConfigurePaths(rex::PathConfig& paths) override {
    if (paths.game_data_root.empty()) {
      const auto folder = rex::filesystem::GetExecutableFolder();
      std::error_code ec;
      const auto extracted = folder / "game_root";
      if (!folder.empty() && std::filesystem::is_directory(extracted, ec)) paths.game_data_root = extracted;
#if defined(__SWITCH__)
      // An NRO sent by nxlink without -p lands in sdmc:/switch/: the game stays in its own folder.
      const std::filesystem::path installed = "/switch/jabulaninx/game_root";
      if (paths.game_data_root.empty() && std::filesystem::is_directory(installed, ec))
        paths.game_data_root = installed;
#endif
    }
#if defined(__SWITCH__)
    // Launched by nxlink: the log also goes to the PC that sent the NRO (`nxlink -s`, tools/switch_send.ps1), unless
    // the command line or the config names another listener. The file log on the SD stays.
    if (rex::cvar::GetFlagByName("log_network").empty()) {
      const std::string target = JnxNxlinkLogTarget();
      if (!target.empty()) rex::cvar::SetFlagByName("log_network", target);
    }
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
        "render_target_path_d3d12 = \"rov\"\n"
#if defined(__SWITCH__)
        // The first console run (handheld): ~40-45 ms of GPU a gameplay frame at a fixed 720 lines. Dynamic
        // resolution in handheld too (540-720 lines, lower while the GPU is above banjo_renut_dynamic_gpu_ms), aiming at
        // 30 fps.
        "banjo_renut_dynamic_resolution_handheld = true\n"
        "banjo_renut_dynamic_gpu_ms = 31.0\n"
        // The sampling CPU profiler (logs/rex/banjo_profiler.log every 30 s, and a report for each game frame over
        // 50 ms): where the game threads spend the gameplay frames' ~95 ms.
        "banjo_cpu_profiler = true\n"
        "banjo_slow_frame_profile_ms = 50\n"
#endif
        ;
  }
};
