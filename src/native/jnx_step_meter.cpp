// JabulaniNX (2026-12-26, block 2A): jnx_step_meter, the simulation's speed in one line every 10 s.
//
// The game's clock: sub_8265F210 adds 2.0 (or 1.0) to the doubles at tick+928 and tick+936 for each simulation step
// (sub_8299EAD0; the 2.0 at 0x823074D0, the 1.0 at 0x823026C8), and the game reads tick+936 * 1/60 (0x823B4AD8) as
// seconds: one unit is 1/60 s of game time, so 60 units per real second is real time. The step runs inside Main's
// loop tick, sub_8265B2F8(tick), which is entered every 5 ms or more (its timed wait, jnx_waits.cpp) whether or not
// the clock moves (menus).
//
// This hooks only sub_8265B2F8. At each entry it reads tick+928; a pass whose clock moved since the last entry is a
// step. Every 10 s (Main, one log line): units per second (60 = real time), steps per second, passes per second, and
// per step the mean wall ms between steps, Main's CPU ms and the four Job Manager threads' CPU ms (the kernel's thread
// tick counts; the jobs' read only at the window's ends), plus the longest gap.
// Off (the default) each entry is one load and a branch. jnx_frame_log (a diagnostic build) hooks the same function,
// so the two are never built together (cmake/JabulaniRexGlue.cmake).
#include "fifadll_pch.h"

#include "native/jnx_native_prelude.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <cstdint>
#include <cstring>

REXCVAR_DEFINE_BOOL(jnx_step_meter, false, "JabulaniNX",
                    "Measurement: every 10 s the simulation's speed (game clock units per second, 60 = real time), "
                    "steps per second and wall / Main CPU ms per step; also on with jnx_metricas_ligeras")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

DECLARE_REX_FUNC(__imp__sub_8265B2F8);

#if defined(__SWITCH__)
#include <switch.h>

namespace {
int g_state = 0;  // 0 not read, 1 on, 2 off
bool g_have = false;
double g_last_clock = 0;
uint64_t g_win_sys = 0, g_win_cpu = 0, g_last_step_sys = 0, g_max_gap = 0;
double g_win_clock = 0;
uint32_t g_steps = 0, g_passes = 0;
uint64_t g_win_jobs = 0;  // the Job Manager threads' summed CPU ticks at the window's start

inline uint64_t CpuTicks() {
  uint64_t t = 0;
  svcGetInfo(&t, InfoType_ThreadTickCount, CUR_THREAD_HANDLE, UINT64_MAX);
  return t;
}
extern "C" unsigned long long RexSwitchPerfTicksByPrefix(const char* prefix, int* count);  // switch_perf.cpp
inline uint64_t JobTicks(int* n) { return RexSwitchPerfTicksByPrefix("Job Manager", n); }
inline double Ms(uint64_t ticks) { return double(ticks) * 1000.0 / double(armGetSystemTickFreq()); }
inline double LoadD(uint8_t* base, uint32_t ea) {
  const uint64_t w = REX_LOAD_U64(ea);
  double d;
  std::memcpy(&d, &w, 8);
  return d;
}

void Pass(uint8_t* base, uint32_t tick) {
  const uint64_t now = armGetSystemTick();
  const double clock = LoadD(base, tick + 928);
  if (!g_have) {
    g_have = true;
    g_last_clock = g_win_clock = clock;
    g_win_sys = g_last_step_sys = now;
    g_win_cpu = CpuTicks();
    g_win_jobs = JobTicks(nullptr);
    return;
  }
  ++g_passes;
  if (clock != g_last_clock) {
    ++g_steps;
    const uint64_t gap = now - g_last_step_sys;
    if (gap > g_max_gap) g_max_gap = gap;
    g_last_step_sys = now;
    g_last_clock = clock;
  }
  const uint64_t span = now - g_win_sys;
  if (span < armGetSystemTickFreq() * 10) [[likely]] return;
  const uint64_t cpu = CpuTicks();
  int jobs_n = 0;
  const uint64_t jobs = JobTicks(&jobs_n);
  // a job thread that ended drops out of the sum: no figure for this window
  const double job_ms = jobs >= g_win_jobs && g_steps ? Ms(jobs - g_win_jobs) / g_steps : -1.0;
  const double s = Ms(span) / 1000.0;
  const double units = clock - g_win_clock;
  REXLOG_WARN("[step meter] {:.1f} s: game clock {:.1f} units/s (60 = real time, speed {:.0f} %), {:.1f} steps/s, "
              "{:.1f} passes/s | per step: wall {:.1f} ms, Main CPU {:.1f} ms, Jobs CPU {:.1f} ms ({} threads) | longest gap "
              "{:.1f} ms",
              s, units / s, units / s * (100.0 / 60.0), g_steps / s, g_passes / s,
              g_steps ? Ms(span) / g_steps : 0.0, g_steps ? Ms(cpu - g_win_cpu) / g_steps : 0.0, job_ms, jobs_n, Ms(g_max_gap));
  g_win_sys = now;
  g_win_cpu = cpu;
  g_win_jobs = jobs;
  g_win_clock = clock;
  g_steps = g_passes = 0;
  g_max_gap = 0;
}
}  // namespace

extern "C" REX_FUNC(sub_8265B2F8) {
  if (g_state != 1) [[likely]] {
    if (g_state == 2) [[likely]] {
      __imp__sub_8265B2F8(ctx, base);
      return;
    }
    g_state = (REXCVAR_GET(jnx_step_meter) || REXCVAR_QUERY(bool, jnx_metricas_ligeras)) ? 1 : 2;
    if (g_state == 2) {
      __imp__sub_8265B2F8(ctx, base);
      return;
    }
  }
  Pass(base, ctx.r3.u32);
  __imp__sub_8265B2F8(ctx, base);
}
#endif
