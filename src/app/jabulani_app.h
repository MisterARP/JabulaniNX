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
#include "jnx_app_switches.h"
#include "jnx_dlc.h"
#include "jnx_pgo.h"
#if defined(__SWITCH__)
#include "jnx_switch_ui.h"  // the Switch's buttons in the game's screens
#endif
#include "jnx_default_toml.h"  // beta 1: the toml written on a first run

#if defined(__SWITCH__)
std::string JnxNxlinkLogTarget();  // jnx_switch_app_symbols.cpp
namespace blur::small_alloc {
void Enable();  // repos/renut_nx_ultimate_base/app/src/blur_small_alloc.cpp
}
#endif

class JabulaniApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<JabulaniApp>(new JabulaniApp(ctx, "jabulaninx", PPCImageConfig));
  }

  // The game's own settings, before the runtime reads them.
  void OnPreSetup(rex::RuntimeConfig& config) override {
    // NRO big5: the official handheld GPU profile (jnx_gpu_boost), before the renderer starts.
    jnx::app::StartGpuBoost();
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
  // big9 (2026-12-25): the profiler window (banjo_show_profiler, L3 + R3 with jnx_overlay_combo); none was created here.
  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    if (const JnxRenutApi *renut = JnxRenutActive())
    {
      if (renut->create_dialogs) renut->create_dialogs(drawer);
      if (renut->create_game_menu)
        renut->create_game_menu(
            drawer, config_path(), [](void* self) { return static_cast<JabulaniApp*>(self)->runtime(); },
            [](void* self) { return static_cast<JabulaniApp*>(self)->immediate_drawer(); }, this);
    }
  }
  void OnConfigureFonts(ImFontAtlas* atlas) override {
    if (const JnxRenutApi *renut = JnxRenutActive())
      if (renut->configure_fonts) renut->configure_fonts(atlas);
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
    if (const JnxRenutApi *renut = JnxRenutActive()) {
      if (renut->destroy_game_menu) renut->destroy_game_menu();
      renut->shutdown_renderer();
    }
    jnx::pgo::Stop();
    jnx::app::StopGpuBoost();
  }
#else
  void OnShutdown() override {
    jnx::pgo::Stop();
    jnx::app::StopGpuBoost();
  }
#endif

  // The config is loaded and logging not started yet: jnx_analisis turns the measurements (and the info log) on.
  void OnPostConfig() override {
    jnx::app::ApplyAnalysisSwitch();
#if defined(__SWITCH__)
    jnx::switch_ui::Install();
#endif
  }

  // The PGO-instrumented build (JNX_PGO=generate, src/app/jnx_pgo.cpp) saves its counts to pgo/ next to the NRO every
  // 2 minutes, when the game loses focus (the HOME menu: it may be closed from there) and at exit; nothing otherwise.
  void OnPostSetup() override {
#if defined(__SWITCH__)
    // NRO big5: the small-block arena (blur_small_alloc_mb), after setup as the base's RenutApp takes it.
    blur::small_alloc::Enable();
#endif
    jnx::pgo::Start();
    // 0.9.9: the player's DLC packages and squads file (the "dlc" folder), before the game asks for its content.
    jnx::dlc::Install(runtime());
  }
  void OnWindowFocusChanged(bool focused) override {
    if (!focused) jnx::pgo::DumpNow();
  }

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
#if defined(__SWITCH__)
  std::string_view DefaultConfigFile() const override { return {kJnxDefaultToml, sizeof(kJnxDefaultToml) - 1}; }  // beta 1
#endif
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
        // 30 fps then, at 60 since 0.9.99 (15.5 ms). 0.9.99: docked 720-1080; three heights a range at most, each with its
        // own render targets, so a change finds them made.
        "banjo_renut_dynamic_gpu_ms = 15.5\n"
        "banjo_renut_dynamic_docked_low = 720\n"
        // The console session of 2026-12-31: in the walk-out the height went 540, 648, 720 and back every few seconds.
        // Up only after 8 s in a row with 2 ms of room (1 s and 1 ms before); down 2 s after a change (5 before).
        "banjo_renut_dynamic_up_s = 8.0\n"
        "sasrt_dynamic_up_room_ms = 2.0\n"
        "banjo_renut_dynamic_down_s = 2.0\n"
        "msaa_level_handheld = 1\n"  // 0.9.99: a row a mode in the menu; off
        "msaa_level_docked = 1\n"
        "renut_dynamic_code_per_step = true\n"
        // The owner (2026-12-18): a fixed 960x540 3D image from now on, handheld and docked (the HUD and the output
        // stay at the display's size), no dynamic resolution. Since 2026-12-31 it is 1280x720. Dynamic resolution,
        // anti-aliasing (renut_aa_*) and the upscalers (jnx_upscaler) are in the in-game menu since 0.9.99, off by default;
        // dynamic resolution is on in handheld (the owner, 2026-12-31: the option with the most FPS; walk-out 39.6 against 32.7).
        "banjo_renut_dynamic_resolution_handheld = true\n"
        "banjo_renut_dynamic_resolution_docked = false\n"
        "banjo_renut_render_height_handheld = 720\n"
        "banjo_renut_render_height_docked = 720\n"
        // NRO big5 (2026-12-19): play settings by default. The measurements (the sampling CPU profiler, the slow-frame
        // reports, the GPU profile) cost CPU and SD writes during play; jnx_analisis = true turns them all on
        // (jnx_app_switches.cpp), and logs/rex/perfil_pilas.flag the stack sampler. The log at warn: the info lines
        // (~150 KB a minute) went to the SD during play (nfsmw-nx issue 18).
        "banjo_cpu_profiler = false\n"
        "banjo_slow_frame_profile_ms = 0\n"
        "log_level = \"warn\"\n"
        // The host stack of each guest thread: 4 MB instead of the base's 8 (31 threads at once: ~124 MB back). 8 again
        // in the toml if a deep stack ever runs out.
        "switch_guest_stack_mb = 4\n"
        // The in-game menu's buttons: with L and R held only - is kept from the game, so A, B, X and Y stay the
        // match's (the base's A+B+X+Y+L+R keeps all four from it).
        "input_menu_combo = \"L+R+MINUS\"\n"
        // Audio (docs/switch_roadmap.md, NRO B; the profiler of 2026-12-17): the EA mixer thread was busy 92 % of the
        // time on whatever core it got, behind the game threads at the same priority, and the owner heard dropouts.
        // It runs at a priority above the game threads (0x3B) and below the audio output and its worker (0x2A-0x2B),
        // on any core: pinned alone to core 2 with the main thread kept off it (the run of 2026-12-17 13:37), the
        // game's render thread went from ~10 to ~20 ms a frame. A longer queue before audout (16 game frames, 85 ms,
        // from 10 = 53 ms) lets the mixer run late without a gap.
        "switch_thread_priorities = \"RwAudioCore=0x2C,XMA Decoder=0x2D,XT@831BA3F0=0x2B\"\n"  // big6b_xma: XMA under the mixer; big7: the copy thread (frees the mixer's buffers) above the game
        "audio_switch_frames_in_queue = 16\n"
        // NRO big5 (2026-12-19): the EA mixer (86-98 % of a core in a match, log 059) mixes for two speakers: the
        // title is told analog stereo (1) instead of Xenia's stereo + Dolby Digital (0x00010001), so it no longer mixes
        // six channels that the port folds to stereo anyway (blur-nx: about +8 % fps). The Switch's output is stereo
        // in both cases. 65537 in the toml: 5.1 mixing, as before.
        "audio_speaker_config = 1\n"
        // A kick (XMAEnableContext, from the mixer) sets the context's flag without waiting for a decode in progress,
        // and signals the XMA Decoder only when it waits (blur-nx batch 4, #65): log 059 had ~6 % of the mixer thread
        // in that lock and that signal. The same decodes.
        "audio_xma_kick_without_lock = true\n"
        "audio_xma_kick_wake_idle_only = true\n"
        // Four cores (the owner's choice, 2026-12-17): launched from the owner's forwarder (program id below), the NRO
        // writes sdmc:/atmosphere/contents/<id>/exefs/main.npdm granting CPU 0-3, and the forwarder's next launch gets
        // them (a netloader launch keeps three). Mode 2: the SDK's audio output, XAudio and shader compiles on core 3,
        // and every other thread may use core 3 too; the EA mixer (about one core in a match) keeps no pin, so it is
        // not held to the half of core 3 the system leaves.
        "banjo_forwarder_program_id = \"0570832665B3E000\"\n"
        "four_core_mode = true\n"
        "banjo_system_core = 2\n"
        // The owner (2026-12-18): no frame cap, the raw FPS (the cap is vd_swap_min_interval_us: 33333 = 30 fps).
        // The free core layout and the old dynamic resolution (logs 037/038: pinning the main thread to core 0 put
        // 72 % of its frames late, the lower heights did not lower the intro's GPU time).
#endif
        ;
  }
};
