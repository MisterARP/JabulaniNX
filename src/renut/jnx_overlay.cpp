// JabulaniNX (2026-12-25, big9): the on-screen profiler on the console, and the button that shows it.
//
// The base creates its ImGui dialogs in its executable (renut_app.h, OnCreateDialogs); this port's executable
// (src/app/jabulani_app.h) created none, so banjo_show_profiler drew nothing here. JnxCreateDialogs (the table's
// create_dialogs) adds the base's ProfilerOverlayDialog ("Profiler" and "Profiler (Renut)"), hidden by default and
// asking for no ImGui frame while hidden (WantsFrame).
//
// jnx_overlay_combo (off by default): both sticks pressed in (L3 + R3) and held jnx_overlay_combo_hold_ms shows or
// hides it. While both are held neither reaches the game (the SDK's ComboAlso, until both are up again); one stick
// alone reaches it after jnx_overlay_combo_wait_ms (0: at once, so a staggered press may show the first stick for a
// few milliseconds).
//
// overlay.log (logs/rex/, beside rex_profile.log): one line a second while the window shows, or always with
// jnx_overlay_log. A thread that sleeps a second between lines, started only when one of the two keys is on.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/platform.h>

#if REX_PLATFORM_SWITCH
#include <switch.h>

#include <rex/input/switch/combo_also.h>
#include <rex/ui/imgui_drawer.h>

#include "profiler/profiler_overlay.h"
#include "renut_engine/gpu/banjo_renut_tuning.h"
#include "renut_engine/perf/frame_stats.h"

REXCVAR_DEFINE_BOOL(jnx_overlay_combo, false, "JabulaniNX",
                    "L3 + R3 held shows or hides the profiler window (banjo_show_profiler); the game does not see "
                    "the two sticks while both are held")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(jnx_overlay_combo_hold_ms, 300, "JabulaniNX",
                     "How long L3 + R3 must be held to show or hide the profiler window")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(jnx_overlay_combo_wait_ms, 0, "JabulaniNX",
                     "One stick pressed alone reaches the game this late (0: at once)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_overlay_log, false, "JabulaniNX",
                    "A line a second to logs/rex/overlay.log even while the profiler window is hidden")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

extern "C" const char* RexSwitchLogDir(void);
// The SDK's input driver (switch_input_driver.cpp): the pad's buttons, before the game's table maps them.
extern uint64_t (*rex_switch_held_filter)(int pad, uint64_t held);

namespace {

std::unique_ptr<ProfilerOverlayDialog> g_profiler;

struct ComboState {
  rex::input::switchpad::ComboAlso also;
  int64_t whole_since_ms = 0;  // both held since (0: not both)
  bool fired = false;          // toggled during this hold
};
ComboState g_combo[8];
int32_t g_hold_ms = 300;
int32_t g_wait_ms = 0;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// The input thread, every poll of every pad: one compare when neither stick is in.
uint64_t HeldFilter(int pad, uint64_t held) {
  constexpr uint64_t kSticks = HidNpadButton_StickL | HidNpadButton_StickR;
  ComboState& s = g_combo[unsigned(pad) & 7];
  if (!(held & kSticks) && s.also.mode == 0) return held;
  const int64_t now = NowMs();
  const uint64_t out = rex::input::switchpad::ApplyComboAlso(s.also, held, kSticks, now, g_wait_ms);
  if ((held & kSticks) == kSticks) {
    if (!s.whole_since_ms) s.whole_since_ms = now;
    if (!s.fired && now - s.whole_since_ms >= g_hold_ms) {
      s.fired = true;
      const bool show = !REXCVAR_GET(banjo_show_profiler);
      rex::cvar::SetFlagByName("banjo_show_profiler", show ? "true" : "false");
      REXLOG_INFO("[overlay] L3 + R3: profiler window {}", show ? "shown" : "hidden");
    }
  } else {
    s.whole_since_ms = 0;
    s.fired = false;
  }
  return out;
}

void LogThread(void* arg) {
  const bool always = arg != nullptr;
  const std::string path = std::string(RexSwitchLogDir()) + "overlay.log";
  uint64_t last_frames = renut::frame_stats::GameFrames();
  uint64_t last_draws = banjo::renut_gpu::g_ab_draws;
  bool header = false;
  for (;;) {
    svcSleepThread(1000000000LL);
    const uint64_t frames = renut::frame_stats::GameFrames();
    const uint64_t draws = banjo::renut_gpu::g_ab_draws;  // a plain counter of the render thread: a torn read is a
                                                           // one-second glitch in a diagnostic line
    const uint64_t df = frames - last_frames, dd = draws - last_draws;
    last_frames = frames;
    last_draws = draws;
    const bool shown = REXCVAR_GET(banjo_show_profiler);
    if (!always && !shown) continue;
    FILE* f = std::fopen(path.c_str(), "a");
    if (!f) continue;
    if (!header) {
      header = true;
      std::fprintf(f, "# overlay.log: a line a second (jnx_overlay_log %d, window shown %d): game frames, fps and "
                      "frame ms over the last second (frame_stats); sys: the system tick in seconds, as slow_frames.log's (sys ...), worst frame, CPU and GPU ms, draws a frame\n",
                   always ? 1 : 0, shown ? 1 : 0);
    }
    const renut::frame_stats::Snapshot snap = renut::frame_stats::Get();
    std::fprintf(f, "sys %.3f | frame %llu | frames %llu | fps %.2f | %.2f ms (worst %.2f) | cpu %.2f gpu %.2f%s | draws/f %.0f%s\n",
                 double(armGetSystemTick()) / double(armGetSystemTickFreq()), (unsigned long long)frames,
                 (unsigned long long)df, snap.fps, snap.frame_ms, snap.worst_ms,
                 snap.cpu_ms, snap.gpu_ms, snap.gpu_known ? "" : " (gpu unknown)",
                 df ? double(dd) / double(df) : 0.0, shown ? " | shown" : "");
    std::fclose(f);
  }
}

}  // namespace

void JnxCreateDialogs(rex::ui::ImGuiDrawer* drawer) {
  if (!drawer || g_profiler) return;
  g_profiler = std::make_unique<ProfilerOverlayDialog>(drawer);
  drawer->AddDialog(g_profiler.get());
  const bool combo = REXCVAR_GET(jnx_overlay_combo);
  const bool always = REXCVAR_GET(jnx_overlay_log);
  if (combo) {
    g_hold_ms = REXCVAR_GET(jnx_overlay_combo_hold_ms);
    g_wait_ms = REXCVAR_GET(jnx_overlay_combo_wait_ms);
    rex_switch_held_filter = &HeldFilter;
  }
  // big9 console crash (2026-12-25): std::thread(...).detach() throws on libnx (no pthread_detach) and ended the game
  // at boot. A libnx thread instead, its results checked: a failure only leaves overlay.log out.
  if (combo || always || REXCVAR_GET(banjo_show_profiler)) {
    static Thread log_thread;
    const Result rc_create = threadCreate(&log_thread, LogThread, always ? reinterpret_cast<void*>(1) : nullptr,
                                          nullptr, 64 * 1024, 0x3B, -2);
    const Result rc_start = R_SUCCEEDED(rc_create) ? threadStart(&log_thread) : rc_create;
    if (R_FAILED(rc_start))
      REXLOG_WARN("[overlay] overlay.log thread not started (create 0x{:x}, start 0x{:x}): no overlay.log", rc_create,
                  rc_start);
  }
  REXLOG_INFO("[overlay] profiler window created (banjo_show_profiler {}), L3 + R3 {} (hold {} ms), overlay.log {}",
              REXCVAR_GET(banjo_show_profiler), combo ? "on" : "off (jnx_overlay_combo)", g_hold_ms,
              always ? "always" : "while shown");
}
#else
namespace rex::ui {
class ImGuiDrawer;
}
// PC: the executable's ImGui is not this DLL's (renut_app.h's note): no dialogs from here.
void JnxCreateDialogs(rex::ui::ImGuiDrawer*) {}
#endif
