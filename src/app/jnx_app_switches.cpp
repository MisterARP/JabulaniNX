// JabulaniNX (2026-12-19, NRO big5): the application's own switches on the Switch.
//
// jnx_gpu_boost: the official handheld GPU profile (GPU 460.8 MHz with the memory at 1331.2 MHz, configuration
// 0x92220008, the one commercial games use) through the SDK's switch_apm.cpp, which reads the real clocks, checks the
// memory clock did not move (else reverts) and asks nothing when docked. The base's renut_app.h does this with
// banjo_gpu_boost; this app has its own entry (jabulani_app.h), so the request was never made and log 059 showed the
// GPU at 307.2 MHz in handheld.
//
// NRO big5 final (2026-12-21): log 062's run showed the apm path accepted by the system and both configurations
// "discarded" (the clocks never moved in 1.5 s, not even the memory of 0x92220007), then reverted: something sets
// the clocks back (sys-clk, or the system at that point of the boot). So after the apm try a thread of this file holds
// the GPU itself: once a second, handheld only (apm's performance mode Normal), when clkrst reads the GPU below
// 460.8 MHz it sets it to 460.8 MHz through clkrst (sys-clk's way; nfsmw-nx's note: apm returns before the clocks
// change and pcv puts its own clocks back, so a single request does not hold). The memory clock is never touched.
// Each change and the clock read after it go to stderr (rex_stderr.log), the first ones and then a count each minute.
//
// switch_read_fault_census: the SDK's emulated-read census (exception_handler_switch.cpp), a title cvar read by name
// in switch_perf.cpp; defined here, off: true in the toml for one diagnostic run.
//
// jnx_analisis: the measurements (sampling CPU profiler, slow-frame reports, the GPU profile with its per-shader split,
// info-level log). Off for play: the profiler pauses every thread every 2 ms and writes ~1.2 MB a minute to the SD,
// which competes with the game's own reads (nfsmw-nx issue 18). On: all of them, as the measurement NROs had them.
// The stack sampler stays on its own flag file (logs/rex/perfil_pilas.flag, sdk/src/ui/switch_perf.cpp).
#include "jnx_app_switches.h"

#include <rex/cvar.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#if defined(__SWITCH__)
#include <switch.h>
#endif

REXCVAR_DEFINE_BOOL(jnx_gpu_boost, true, "JabulaniNX",
                    "Handheld: one set of the GPU to 460.8 MHz at boot (clkrst, never re-applied), nothing when sys-clk "
                    "runs (or that cannot be known) or docked. false: the GPU untouched")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_INT32(jnx_cpu_mhz, 0, "JabulaniNX",
                     "CPU clock for the game: 0 never touches it (default); 1020, 1224, 1428, 1581 or 1785 set it once "
                     "at boot through clkrst and put the original back on a clean exit. Nothing when sys-clk runs (its "
                     "per-title profile owns the clocks) or when that cannot be known")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_BOOL(jnx_analisis, false, "JabulaniNX",
                    "Measurements on (CPU profiler, slow-frame reports, GPU profile every 10 s, info log). false: "
                    "play, warn-level log and no measurements")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// NRO big7 (2026-12-22): jnx_metricas_ligeras, the real frame rate. With jnx_analisis false: the info log only, so the
// reports that cost little come out every 10-30 s (renut's frame count and frame pacing, [frame times], the audio
// client's mixer turns with their percentiles, [audio queue], rex_profile.log's clocks and audio gaps), and none of
// the measurements that take CPU: no stack sampler (banjo_cpu_profiler, a thread at 0x1E every 2 ms: the unnamed "?"
// at ~9 % of a core in big6's rex_profile.log), no slow-frame profile, no GPU profile or per-shader split.
REXCVAR_DEFINE_BOOL(jnx_metricas_ligeras, false, "JabulaniNX",
                    "With jnx_analisis false: info log and the cheap counters (fps, frame pacing, audio mixer turns, "
                    "queue, clocks) every 10-30 s; no CPU profiler, slow-frame or GPU profile")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_BOOL(switch_read_fault_census, false, "JabulaniNX",
                    "Diagnostic: the SDK's census of emulated guest reads in the CPU profile (needs jnx_analisis)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);


namespace jnx::app {
namespace {
#if defined(__SWITCH__)
std::thread g_apm_thread;
constexpr u32 kGpuHz = 460800000u;
constexpr u32 kMarginHz = 2000000u;

bool Handheld() {
  ApmPerformanceMode mode = ApmPerformanceMode_Invalid;
  return R_SUCCEEDED(apmGetPerformanceMode(&mode)) && mode == ApmPerformanceMode_Normal;
}

// NRO big6 (2026-12-22, after the console's pcv fatal 2011-0102 during a big5 final run: one owner of the clocks).
// big5 final held the GPU (a clkrst session open for the whole run, a read every second and a set whenever it read
// below 460.8 MHz; the hang's run set it twice, so something else had put it back to 307.2 in between) after the SDK's
// apm probe (0x92220008, 0x92220007, back to 0x00020003: it never moved a clock on this console, and 0x92220007 asks
// for the memory at 1600 MHz). Another port saw the same pcv fatal while re-setting clocks beside sys-clk, and it
// stopped once sys-clk alone owned them. So now:
//  - sys-clk running (program 00FF0000636C6BFF, looked up through pm:dmnt), or its state unknown: nothing at all; sys-clk owns the clocks
//    (its profile for this title sets the GPU, e.g. 460.8 MHz in handheld).
//  - otherwise, handheld only: one read and, if below 460.8 MHz, one set through clkrst; the session is closed right
//    after and nothing is ever re-applied (if the system puts its clock back, it keeps it).
//  - no apm probe any more, and nothing on exit.
// jnx_gpu_boost = false: no clock service is opened at all.
constexpr u64 kSysClkProgramId = 0x00FF0000636C6BFFull;

// sys-clk's process: running, not running, or unknown (pm:dmnt not available, or an answer other than "no such
// process"). Unknown is treated as running: nothing is written, so the clocks never have two owners.
enum class SysClk { kRunning, kNotRunning, kUnknown };
SysClk SysClkState() {
  if (R_FAILED(pmdmntInitialize())) return SysClk::kUnknown;
  u64 pid = 0;
  const Result rc = pmdmntGetProcessId(&pid, kSysClkProgramId);
  pmdmntExit();
  if (R_SUCCEEDED(rc)) return pid != 0 ? SysClk::kRunning : SysClk::kUnknown;
  // pm's "process not found" (module 15, description 1): sys-clk is not running
  return (R_MODULE(rc) == 15 && R_DESCRIPTION(rc) == 1) ? SysClk::kNotRunning : SysClk::kUnknown;
}
const char* SysClkWhy(SysClk s) {
  return s == SysClk::kRunning ? "sys-clk is running: its per-title profile (0570832665B3E000) owns the clocks"
                               : "whether sys-clk runs could not be known";
}

// jnx_cpu_mhz (NRO big6, the owner's request; 1785 MHz took the match's audio silences from 52.8 to 1.0 a second):
// one owner of the clocks, as the GPU's. Without sys-clk: one clkrst session, a read, one set, a read to verify, the
// session closed; never re-applied; the original rate put back on a clean exit (StopGpuBoost). Only the rates of the
// console's own table are accepted.
std::atomic<u32> g_cpu_original_hz{0};

void SetCpuOnce(SysClk sysclk) {
  const int mhz = REXCVAR_GET(jnx_cpu_mhz);
  if (mhz == 0) return;
  if (mhz != 1020 && mhz != 1224 && mhz != 1428 && mhz != 1581 && mhz != 1785) {
    std::fprintf(stderr, "[jnx cpu] jnx_cpu_mhz = %d refused (1020, 1224, 1428, 1581 or 1785): CPU left as it is\n", mhz);
    return;
  }
  if (sysclk != SysClk::kNotRunning) {
    std::fprintf(stderr, "[jnx cpu] jnx_cpu_mhz = %d not applied: %s; set the CPU in sys-clk's config instead\n", mhz,
                 SysClkWhy(sysclk));
    return;
  }
  if (R_FAILED(clkrstInitialize())) {
    std::fprintf(stderr, "[jnx cpu] clkrst not available: CPU left as it is\n");
    return;
  }
  ClkrstSession cpu{};
  if (R_SUCCEEDED(clkrstOpenSession(&cpu, PcvModuleId_CpuBus, 3))) {
    u32 hz = 0;
    if (R_SUCCEEDED(clkrstGetClockRate(&cpu, &hz)) && hz != 0) {
      const u32 want = u32(mhz) * 1000000u;
      const bool ok = R_SUCCEEDED(clkrstSetClockRate(&cpu, want));
      u32 after = 0;
      clkrstGetClockRate(&cpu, &after);
      if (ok) g_cpu_original_hz.store(hz);
      std::fprintf(stderr, "[jnx cpu] CPU was %.1f MHz: set once to %d (%s), now %.1f MHz; put back on exit\n",
                   double(hz) / 1e6, mhz, ok ? "accepted" : "REFUSED", double(after) / 1e6);
    } else {
      std::fprintf(stderr, "[jnx cpu] the CPU clock could not be read: nothing set\n");
    }
    clkrstCloseSession(&cpu);
  } else {
    std::fprintf(stderr, "[jnx cpu] no clkrst session for the CPU: nothing set\n");
  }
  clkrstExit();
}

void RestoreCpu() {
  const u32 hz = g_cpu_original_hz.exchange(0);
  if (hz == 0 || R_FAILED(clkrstInitialize())) return;
  ClkrstSession cpu{};
  if (R_SUCCEEDED(clkrstOpenSession(&cpu, PcvModuleId_CpuBus, 3))) {
    const bool ok = R_SUCCEEDED(clkrstSetClockRate(&cpu, hz));
    std::fprintf(stderr, "[jnx cpu] CPU put back to %.1f MHz (%s)\n", double(hz) / 1e6, ok ? "accepted" : "REFUSED");
    clkrstCloseSession(&cpu);
  }
  clkrstExit();
}

void SetClocksOnce() {
  const SysClk sysclk = SysClkState();
  SetCpuOnce(sysclk);
  if (!REXCVAR_GET(jnx_gpu_boost)) return;
  if (sysclk != SysClk::kNotRunning) {
    std::fprintf(stderr, "[jnx gpu] %s (nothing set)\n", SysClkWhy(sysclk));
    return;
  }
  if (!Handheld()) {
    std::fprintf(stderr, "[jnx gpu] docked: the clocks are left to the system\n");
    return;
  }
  if (R_FAILED(clkrstInitialize())) {
    std::fprintf(stderr, "[jnx gpu] clkrst not available: the GPU is left to the system\n");
    return;
  }
  ClkrstSession gpu{};
  if (R_SUCCEEDED(clkrstOpenSession(&gpu, PcvModuleId_GPU, 3))) {
    u32 hz = 0;
    if (R_SUCCEEDED(clkrstGetClockRate(&gpu, &hz)) && hz != 0 && hz + kMarginHz < kGpuHz) {
      const bool ok = R_SUCCEEDED(clkrstSetClockRate(&gpu, kGpuHz));
      u32 after = 0;
      clkrstGetClockRate(&gpu, &after);
      std::fprintf(stderr, "[jnx gpu] GPU was %.1f MHz: set once to 460.8 (%s), now %.1f MHz; never re-applied\n",
                   double(hz) / 1e6, ok ? "accepted" : "REFUSED", double(after) / 1e6);
    } else {
      std::fprintf(stderr, "[jnx gpu] GPU already at %.1f MHz: nothing set\n", double(hz) / 1e6);
    }
    clkrstCloseSession(&gpu);
  } else {
    std::fprintf(stderr, "[jnx gpu] no clkrst session for the GPU: the GPU is left to the system\n");
  }
  clkrstExit();
}
#endif
}  // namespace

void ApplyAnalysisSwitch() {
  if (!REXCVAR_GET(jnx_analisis)) {
    if (REXCVAR_GET(jnx_metricas_ligeras)) rex::cvar::SetFlagByName("log_level", "info");
    return;
  }
  rex::cvar::SetFlagByName("log_level", "info");
  rex::cvar::SetFlagByName("banjo_cpu_profiler", "true");
  rex::cvar::SetFlagByName("banjo_slow_frame_profile_ms", "50");
  rex::cvar::SetFlagByName("renut_gpu_profile", "10.0");
  rex::cvar::SetFlagByName("banjo_renut_diag_gpu_shaders", "true");
  // big7: the content hashes by call site and the marked deltas' census (MarkedDelta's chunks compared and taken)
  rex::cvar::SetFlagByName("banjo_renut_hash_census", "true"); rex::cvar::SetFlagByName("renut_kick_timing", "true");
  rex::cvar::SetFlagByName("ssasr_renut_host50_census", "true");
}

void StartGpuBoost() {
#if defined(__SWITCH__)
  if (!REXCVAR_GET(jnx_gpu_boost) && REXCVAR_GET(jnx_cpu_mhz) == 0) return;
  // On a thread of its own, once, so the boot never waits on the services.
  g_apm_thread = std::thread(SetClocksOnce);
#endif
}

void StopGpuBoost() {
#if defined(__SWITCH__)
  if (g_apm_thread.joinable()) g_apm_thread.join();
  RestoreCpu();  // only if jnx_cpu_mhz set the CPU (the GPU is never put back: the system's own value returns)
#endif
}

}  // namespace jnx::app
