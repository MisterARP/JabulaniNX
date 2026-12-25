// JabulaniNX (2026-12-24, after big8 final; measurement only, every key off by default): repeatable CPU vs CPU matches
// and the slow-frame ring log's key.
//
// 1) jnx_fixed_seed = N (0: off). The game seeds the CRT's rand() (sub_8319D5B0: x = x * 214013 + 2531011, the state
//    per thread at ptd+20; a thread that never seeds starts at 1, so it is already repeatable) through srand,
//    sub_8319D580, from five places (2026-12-24, the generated code):
//      sub_8287E2F8, sub_8287E9D0: srand(QueryPerformanceCounter) (sub_82956468 -> sub_82820B68, the mftb);
//      sub_82D1B470: srand(QPC * a global);  sub_8288D758: srand(the global at 0x839B3694);  sub_8295E578: srand(the
//      result of sub_829649A0(.., 1)).
//    With N set, every srand is given N + the caller's return address instead (the same value at every run for the
//    same caller). The gameplay's own per-object generator (state at +1116, x = x * (x * 1103515245 + 12345)) is
//    seeded with the constant 1234 by its constructor sub_8303F3B8: already repeatable, not touched.
// 2) jnx_seed_log (also on by itself with jnx_fixed_seed): each srand call logged ([seed]: caller, the game's value,
//    the value used), and every 10 s the census of sub_82956490 (QPC tick difference -> seconds, a float, the game's
//    one converter: (b - a) / the cached QueryPerformanceFrequency) by caller: calls, mean and largest value. A caller
//    that runs about once a frame with values near the frame time is a measured dt: if it feeds the simulation, two
//    runs with the same seed still part ways when their frame times differ ([dt census]).
// 3) jnx_slow_frame_log = T ms (0: off): the slow-frame ring log, written by the SDK (sdk/src/ui/switch_perf.cpp, end
//    of file: RexSwitchSlowFrameNote, called at each game frame by renut's frame_stats.cpp) to <log folder>
//    slow_frames.log: every frame of T ms or more, each watched thread's CPU, blocked (inside a blocking system call)
//    and ready (the rest of the frame: runnable, not running) time. Only the key is defined here.
//
// Nothing here runs unless its key is on: the overrides call the game's own function first thing otherwise.
#include "fifadll_pch.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_INT32(jnx_fixed_seed, 0, "JabulaniNX",
                     "Measurement: every srand of the game (sub_8319D580) seeded with this + its caller's address, so "
                     "CPU vs CPU matches repeat (0: the game's own seeds, from the clock)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_seed_log, false, "JabulaniNX",
                    "Measurement: log each srand ([seed]) and, every 10 s, the game's tick-to-seconds conversions by "
                    "caller ([dt census]); on by itself with jnx_fixed_seed")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(jnx_slow_frame_cap, 40, "JabulaniNX",
                     "Measurement: at most this many slow frames written to slow_frames.log per 10 s (jnx_slow_frame_log)")
    .range(1, 1000)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(jnx_slow_frame_log, 0, "JabulaniNX",
                     "Measurement: frames of this many ms or more to slow_frames.log, with each watched thread's CPU, "
                     "blocked and ready time (sdk switch_perf.cpp; 0: off)")
    .range(0, 1000)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_core_census, false, "JabulaniNX",
                    "Measurement: per thread, the share of its time on each core and its migrations a second, and the "
                    "process's biggest memory regions once, in rex_profile.log (sdk switch_perf.cpp; light: one "
                    "svcGetCurrentProcessorNumber per wait and yield of the registered threads)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

DECLARE_REX_FUNC(__imp__sub_8319D580);
DECLARE_REX_FUNC(__imp__sub_82956490);

namespace {

int32_t FixedSeed() {
  static const int32_t seed = REXCVAR_GET(jnx_fixed_seed);
  return seed;
}

bool SeedLog() {
  static const bool on = FixedSeed() != 0 || REXCVAR_GET(jnx_seed_log);
  return on;
}

std::atomic<uint32_t> g_srand_calls{0};

// The dt census: a small open-addressed table by caller (return address), written under a mutex (the converter runs
// some hundreds of times a second at most; only with jnx_seed_log).
struct DtSite {
  uint32_t caller = 0;
  uint32_t calls = 0;
  double sum = 0.0, max = 0.0;
};
constexpr int kDtSites = 64;
std::mutex g_dt_mutex;
DtSite g_dt[kDtSites];
std::chrono::steady_clock::time_point g_dt_report{};

void DtNote(uint32_t caller, double seconds) {
  const auto now = std::chrono::steady_clock::now();
  std::lock_guard lock(g_dt_mutex);
  for (int probe = 0; probe < kDtSites; ++probe) {
    DtSite& s = g_dt[(caller / 4 + probe) % kDtSites];
    if (s.caller == 0) s.caller = caller;
    if (s.caller != caller) continue;
    ++s.calls;
    s.sum += seconds;
    if (seconds > s.max) s.max = seconds;
    break;
  }
  if (g_dt_report == std::chrono::steady_clock::time_point{}) g_dt_report = now;
  const double window = std::chrono::duration<double>(now - g_dt_report).count();
  if (window < 10.0) return;
  g_dt_report = now;
  std::string line;
  for (DtSite& s : g_dt) {
    if (s.caller == 0 || s.calls == 0) continue;
    line += fmt::format(" {:08X}: {:.1f}/s mean {:.4f} s max {:.4f};", s.caller, s.calls / window, s.sum / s.calls,
                        s.max);
    s.calls = 0;
    s.sum = s.max = 0.0;
  }
  REXLOG_INFO("[dt census] tick-to-seconds conversions (sub_82956490) by caller in {:.1f} s:{}", window, line);
}

}  // namespace

// srand(seed)
extern "C" REX_FUNC(sub_8319D580) {
  if (!SeedLog()) [[likely]] {
    __imp__sub_8319D580(ctx, base);
    return;
  }
  const uint32_t caller = uint32_t(ctx.lr);
  const uint32_t given = ctx.r3.u32;
  const int32_t fixed = FixedSeed();
  const uint32_t used = fixed != 0 ? uint32_t(fixed) + caller : given;
  ctx.r3.u64 = used;
  const uint32_t n = g_srand_calls.fetch_add(1, std::memory_order_relaxed) + 1;
  if (n <= 256) {
    REXLOG_INFO("[seed] srand #{} from {:08X}: the game's value {:08X}, used {:08X}{}", n, caller, given, used,
                fixed != 0 ? " (jnx_fixed_seed)" : "");
  }
  __imp__sub_8319D580(ctx, base);
}

// float seconds(QPC a, QPC b): (b - a) / the performance frequency
extern "C" REX_FUNC(sub_82956490) {
  if (!SeedLog()) [[likely]] {
    __imp__sub_82956490(ctx, base);
    return;
  }
  const uint32_t caller = uint32_t(ctx.lr);
  __imp__sub_82956490(ctx, base);
  DtNote(caller, ctx.f1.f64);
}
