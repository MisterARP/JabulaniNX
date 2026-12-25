// JabulaniNX (2026-12-17, the owner: "make the FPS as stable as possible on this CPU, and verify everything"):
// the game's timed busy-wait as a real sleep.
//
// sub_82658B88(timer, rate) holds its caller until 1/rate s after the timer's last mark (+0, in timebase ticks; the
// timebase frequency at +24), spinning in blocks of 256 no-ops (each with a spin hint) between timebase reads, then
// marks the timer again (sub_82658AF8). The game's per-frame tick sub_8265B2F8 calls it with rate 200 (at least 5 ms
// a tick). On the console profile of 2026-12-17 (log 030, a match) the spin was ~5 % of the main thread's samples,
// on its core, while the job and render threads it waits for wanted that core. Here the remaining time is slept on
// the host (whole microseconds, the last ~50 us yielded), with the same timebase reads deciding when it is over, so
// the caller leaves at the same moment; the mark is the game's own.
//
// jnx_wait_sleep = false: the game's spin, as before (the toml's A/B). Every 30 s the log says how many waits there
// were and how long they slept ([waits]).
#include "fifadll_pch.h"

#include <atomic>
#include <chrono>
#include <thread>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(jnx_wait_sleep, true, "JabulaniNX",
                    "The game's timed busy-wait (sub_82658B88, the 5 ms floor of its frame tick) sleeps on the host "
                    "instead of spinning on the main thread's core. false: the game's spin, as before");

DECLARE_REX_FUNC(__imp__sub_82658B88);
DECLARE_REX_FUNC(sub_82658AF8);
DECLARE_REX_FUNC(sub_82820B68); int64_t JnxTimerGoal(uint32_t timer, int64_t rate, int64_t freq, int64_t target, uint32_t lr); void JnxTimerNote(uint32_t timer, int64_t rate, uint32_t lr, int64_t first, int64_t target, int64_t goal, int64_t freq, uint64_t slept_us, uint8_t* base);  // JabulaniNX: jnx_timer_census / jnx_timer_own_floor (end of file)

namespace {
std::atomic<uint64_t> g_waits{0}, g_slept_us{0}, g_spin_waits{0};
std::atomic<int64_t> g_report_tick{0};

// The guest's timebase through its own reader (mftb), into an 8-byte slot below the caller's stack pointer.
int64_t GuestTimebase(PPCContext& ctx, uint8_t* base) {
  const uint32_t slot = (ctx.r1.u32 - 64) & ~7u;
  ctx.r3.u64 = slot;
  sub_82820B68(ctx, base);
  return int64_t(REX_LOAD_U64(slot));
}

void Report() {
  using namespace std::chrono;
  const int64_t now = duration_cast<seconds>(steady_clock::now().time_since_epoch()).count();
  int64_t last = g_report_tick.load(std::memory_order_relaxed);
  if (last == 0) {
    g_report_tick.compare_exchange_strong(last, now);
    return;
  }
  if (now - last < 30 || !g_report_tick.compare_exchange_strong(last, now)) return;
  const uint64_t waits = g_waits.exchange(0), slept = g_slept_us.exchange(0), spins = g_spin_waits.exchange(0);
  REXLOG_INFO("[waits] jnx_wait_sleep: {} timed waits in 30 s slept {:.1f} ms in all ({:.2f} ms each), {} spun "
              "(jnx_wait_sleep off)",
              waits, slept / 1000.0, waits ? slept / 1000.0 / waits : 0.0, spins);
}
}  // namespace

extern "C" REX_FUNC(sub_82658B88) {
  const uint32_t timer = ctx.r3.u32;
  const int64_t rate = int32_t(ctx.r4.u32);
  if (!REXCVAR_GET(jnx_wait_sleep) || rate <= 0) {
    g_spin_waits.fetch_add(1, std::memory_order_relaxed);
    Report();
    __imp__sub_82658B88(ctx, base);
    return;
  }
  const int64_t freq = int64_t(REX_LOAD_U64(timer + 24));
  const int64_t target = int64_t(REX_LOAD_U64(timer + 0)) + (freq > 0 ? freq / rate : 0);
  uint64_t slept = 0; int64_t jnx_first = 0; const int64_t jnx_goal = JnxTimerGoal(timer, rate, freq, target, uint32_t(ctx.lr));
  for (;;) {
    const int64_t now = GuestTimebase(ctx, base); if (!jnx_first) jnx_first = now;
    if (now >= jnx_goal || freq <= 0) break;
    const int64_t us = (jnx_goal - now) * 1000000 / freq;
    if (us > 60) {
      const auto t0 = std::chrono::steady_clock::now();
      std::this_thread::sleep_for(std::chrono::microseconds(us - 50));
      slept += uint64_t(
          std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
    } else {
      std::this_thread::yield();
    }
  }
  g_waits.fetch_add(1, std::memory_order_relaxed);
  g_slept_us.fetch_add(slept, std::memory_order_relaxed);
  Report();
  ctx.r3.u64 = timer;
  sub_82658AF8(ctx, base); JnxTimerNote(timer, rate, uint32_t(ctx.lr), jnx_first, target, jnx_goal, freq, slept, base);
}

// NRO big5 (2026-12-19): the job waits' poll. sub_82E991D0 waits for a set of jobs: each pass asks the jobs (virtual
// calls) and then sub_82E98948, which calls the wait's callback, sleeps when the caller gave a time, spins once
// (rex_spin_hint: a yield) and checks the cancel flag and the timeout; 1 = go round again. Log 059: the main thread and
// the render thread spent 2-4 % of their time going round it, on a core the Job Managers they wait for want. Here a
// wait that has gone round jnx_wait_backoff_spins times (the same wait: the same start time in r6) sleeps 20 us a
// pass instead: the same checks in the same order, the jobs get the core. Its first passes are as before, so a short
// wait costs nothing more. jnx_wait_backoff = false: the game's own poll.
REXCVAR_DEFINE_BOOL(jnx_wait_backoff, true, "JabulaniNX",
                    "The job waits' poll (sub_82E98948) sleeps 20 us a pass once a wait has gone round "
                    "jnx_wait_backoff_spins times, instead of yielding; false: the game's poll")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(jnx_wait_backoff_spins, 64, "JabulaniNX",
                     "Passes of a job wait before jnx_wait_backoff sleeps")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

DECLARE_REX_FUNC(__imp__sub_82E98948);
extern "C" REX_FUNC(sub_82E98948) {
  static const bool on = REXCVAR_GET(jnx_wait_backoff);
  static const uint32_t spins = uint32_t(REXCVAR_GET(jnx_wait_backoff_spins));
  if (!on) {
    __imp__sub_82E98948(ctx, base);
    return;
  }
  thread_local uint64_t t_start = 0;
  thread_local uint32_t t_passes = 0;
  const uint64_t start = ctx.r6.u64;
  if (start != t_start) {
    t_start = start;
    t_passes = 0;
  }
  __imp__sub_82E98948(ctx, base);
  if ((ctx.r3.u32 & 0xFF) != 0 && ++t_passes > spins) std::this_thread::sleep_for(std::chrono::microseconds(20));
}


// JabulaniNX (2026-12-24, the walk-out: the main thread and the render thread each ~11 ms a frame asleep here; census
// profile of big8). sub_82658B88 is not a poll of a condition: it holds its caller until 1/rate s after the timer's
// LAST MARK, whoever made it, then marks it (sub_82658AF8, which also turns the time since the previous mark into the
// timer's dt). Callers: sub_8265B2F8 (the main thread's tick, rate 200: 5 ms), sub_8265AF70 (rate 40: 25 ms, when an
// object's virtual +8 or +20 says so; the render thread in the walk-out) and sub_8265B288 (rate 60), all on the timer
// at +952 of their object. If two threads share one timer, each one's floor starts at the other's mark.
//
// jnx_timer_census: per caller and timer, every 10 s, the waits, how long each asked for (to the shared target) and how
// long it slept ([timer census]). jnx_timer_own_floor: a wait ends at the earlier of the shared target and the calling
// thread's own last mark of that timer + 1/rate, so a thread never waits longer than before, and never less than 1/rate
// after its own previous pass; with one thread per timer nothing changes. The marks, and so the timer's dt, are the
// game's own.
REXCVAR_DEFINE_BOOL(jnx_timer_census, false, "JabulaniNX",
                    "Measurement: the game's timed waits (sub_82658B88) by caller and timer every 10 s ([timer census])")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_timer_own_floor, true, "JabulaniNX",
                    "Test: a timed wait (sub_82658B88) ends at most 1/rate s after the calling thread's own last mark "
                    "of that timer, not another thread's (never longer than before; the marks and dt unchanged)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

#include <mutex>

namespace {
struct TimerOwn {
  uint32_t timer = 0;
  int64_t mark = 0;
};
thread_local TimerOwn t_own[4];

struct TimerRow {
  uint32_t lr = 0, timer = 0;
  int32_t rate = 0;
  uint64_t waits = 0, asked = 0, shortened = 0;  // asked: waits that had time left at entry
  double asked_ms = 0, slept_ms = 0, saved_ms = 0, max_asked_ms = 0;
  uint64_t other_mark = 0;  // the timer's last mark was another thread's
};
std::mutex g_tm_mutex;
TimerRow g_tm_rows[16];
int64_t g_tm_report = 0;
}  // namespace

int64_t JnxTimerGoal(uint32_t timer, int64_t rate, int64_t freq, int64_t target, uint32_t lr) {
  static const bool own = REXCVAR_GET(jnx_timer_own_floor);
  if (!own || freq <= 0 || rate <= 0) return target;
  for (const TimerOwn& o : t_own) {
    if (o.timer == timer && o.mark != 0) return o.mark < target - 5 * (freq / rate) ? target : std::min(target, o.mark + freq / rate);  // big9f: a stale own mark (over 4 periods before the timer's last mark: the thread's first wait after a pause) gives the game's own wait, not none (census 2026-12-25: 625 ms 'saved' a wait)
  }
  return target;
}

void JnxTimerNote(uint32_t timer, int64_t rate, uint32_t lr, int64_t first, int64_t target, int64_t goal, int64_t freq,
                  uint64_t slept_us, uint8_t* base) {
  static const bool census = REXCVAR_GET(jnx_timer_census), own = REXCVAR_GET(jnx_timer_own_floor);
  if (!census && !own) return;
  // the mark this call just made (sub_82658AF8 stored the time at +0)
  const int64_t mark = int64_t(REX_LOAD_U64(timer + 0));
  int slot = -1;
  bool mine_before = false;
  for (int i = 0; i < 4; ++i) {
    if (t_own[i].timer == timer) {
      slot = i;
      mine_before = target - (freq > 0 && rate > 0 ? freq / rate : 0) == t_own[i].mark;
    }
  }
  if (slot < 0) {
    slot = 0;
    for (int i = 0; i < 4; ++i) if (t_own[i].timer == 0) { slot = i; break; }
  }
  t_own[slot] = {timer, mark};
  if (!census || freq <= 0) return;
  const double ms_per_tick = 1000.0 / double(freq);
  std::lock_guard lock(g_tm_mutex);
  TimerRow* row = nullptr;
  for (TimerRow& r : g_tm_rows) {
    if (r.waits && r.lr == lr && r.timer == timer && r.rate == int32_t(rate)) { row = &r; break; }
    if (!r.waits) { row = &r; row->lr = lr; row->timer = timer; row->rate = int32_t(rate); break; }
  }
  if (row) {
    ++row->waits;
    const double asked = first && target > first ? double(target - first) * ms_per_tick : 0.0;
    if (asked > 0) ++row->asked;
    row->asked_ms += asked;
    row->max_asked_ms = std::max(row->max_asked_ms, asked);
    row->slept_ms += double(slept_us) / 1000.0;
    if (goal < target) { ++row->shortened; row->saved_ms += double(target - goal) * ms_per_tick; }
    if (!mine_before) ++row->other_mark;
  }
  using namespace std::chrono;
  const int64_t now = duration_cast<seconds>(steady_clock::now().time_since_epoch()).count();
  if (g_tm_report == 0) g_tm_report = now;
  if (now - g_tm_report < 10) return;
  g_tm_report = now;
  for (TimerRow& r : g_tm_rows) {
    if (!r.waits) continue;
    REXLOG_INFO("[timer census] 10 s: caller {:08X} timer {:08X} rate {} ({:.1f} ms): {} waits, {} with time left "
                "(asked {:.1f} ms in all, {:.2f} each, longest {:.1f}), slept {:.1f} ms; the last mark another "
                "thread's in {}; jnx_timer_own_floor shortened {} ({:.1f} ms)",
                r.lr, r.timer, r.rate, r.rate ? 1000.0 / r.rate : 0.0, r.waits, r.asked, r.asked_ms,
                r.asked ? r.asked_ms / double(r.asked) : 0.0, r.max_asked_ms, r.slept_ms, r.other_mark, r.shortened,
                r.saved_ms);
    r = TimerRow{};
  }
}