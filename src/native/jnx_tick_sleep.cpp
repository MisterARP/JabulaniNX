// JabulaniNX (2026-12-25, big9d): the game's fixed-rate tick wait sleeps in bigger steps.
//
// sub_826590D8(tick) holds its thread until the tick's next period: the period index is (now_ms - start) / period
// (start a double at +0, the period a float at +16, in ms: the time is the timebase times 1.0 / (freq * 0.001)); while
// the index is the one it came in with (r30) it sleeps the tick's step (+20, a float in ms, cut to whole ms) through
// sub_8267BBF8 (Sleep: 0 ms a yield, otherwise an alertable SleepEx) and looks again. Then it bumps the tick count at
// +36. The FE and Input threads tick this way; in a match they showed ~0.9 ms of CPU a frame inside
// KeDelayExecutionThread plus ~0.6 ms in this function (big8_census2): a step of 0 ms (a yield) or 1 ms means a
// thousand or more wake-ups a second to wait for a period of several ms.
//
// jnx_tick_min_sleep_ms = M (0: off): from that loop only (sub_8267BBF8 called back to 0x826591D8), a step under M ms
// becomes min(M, half the period) ms. The loop still looks at the index after each sleep, so it leaves in the same
// period as before, at most half a period later; it can never step over a whole period, so the tick count (+36) moves
// as before. The sleep stays the game's own alertable one (APCs delivered as before). A [tick sleep] line every 30 s.
#include "fifadll_pch.h"

#include "native/jnx_native_prelude.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>

REXCVAR_DEFINE_INT32(jnx_tick_min_sleep_ms, 0, "JabulaniNX",
                     "The game's fixed-rate tick wait (sub_826590D8, the FE and Input threads) sleeps at least this "
                     "many ms a step (at most half its period) instead of 0-1 ms; 0: the game's steps")
    .range(0, 16)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

DECLARE_REX_FUNC(__imp__sub_8267BBF8);

namespace {
constexpr uint32_t kTickLoopReturn = 0x826591D8;  // after "bl 0x8267bbf8" in sub_826590D8's loop
std::atomic<uint64_t> g_steps{0}, g_raised{0}, g_asked_ms{0}, g_slept_ms{0};
std::atomic<int64_t> g_report_s{0};

void Report() {
  const int64_t now =
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  int64_t last = g_report_s.load(std::memory_order_relaxed);
  if (last == 0) {
    g_report_s.compare_exchange_strong(last, now);
    return;
  }
  if (now - last < 30 || !g_report_s.compare_exchange_strong(last, now)) return;
  const uint64_t steps = g_steps.exchange(0), raised = g_raised.exchange(0), asked = g_asked_ms.exchange(0),
                 slept = g_slept_ms.exchange(0);
  REXLOG_INFO("[tick sleep] 30 s: {} steps of the tick wait ({:.0f} a second), {} raised; asked {} ms in all, slept "
              "{} ms (jnx_tick_min_sleep_ms)",
              steps, double(steps) / 30.0, raised, asked, slept);
}
}  // namespace

extern "C" REX_FUNC(sub_8267BBF8) {
  static const int32_t min_ms = REXCVAR_GET(jnx_tick_min_sleep_ms);
  if (min_ms <= 0 || uint32_t(ctx.lr) != kTickLoopReturn) [[likely]] {
    __imp__sub_8267BBF8(ctx, base);
    return;
  }
  const uint32_t slot = ctx.r3.u32;  // &ms, an int on the caller's stack
  const int32_t asked = int32_t(REX_LOAD_U32(slot));
  int32_t ms = asked;
  if (asked >= 0 && asked < min_ms) {
    // the period: a float at +16 of the tick (r31 in sub_826590D8, kept across the call)
    const uint32_t bits = REX_LOAD_U32(ctx.r31.u32 + 16);
    float period;
    std::memcpy(&period, &bits, 4);
    const int32_t half = (period > 0.0f && period < 100000.0f) ? int32_t(period * 0.5f) : 0;
    ms = std::max(asked, std::min(min_ms, half));
    if (ms != asked) {
      REX_STORE_U32(slot, uint32_t(ms));
      g_raised.fetch_add(1, std::memory_order_relaxed);
    }
  }
  g_steps.fetch_add(1, std::memory_order_relaxed);
  g_asked_ms.fetch_add(uint64_t(std::max(asked, 0)), std::memory_order_relaxed);
  g_slept_ms.fetch_add(uint64_t(std::max(ms, 0)), std::memory_order_relaxed);
  Report();
  __imp__sub_8267BBF8(ctx, base);
}
