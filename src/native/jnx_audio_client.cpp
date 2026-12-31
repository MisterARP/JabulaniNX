// JabulaniNX (2026-12-22, NRO big6; the owner: "Se entrecorta demasiado"): the game's audio render client, measured.
//
// The game's XAudio render driver client (constructed by sub_831BDA20, registered by sub_831BDBD8 with the callback
// sub_831BDA18 -> sub_831BD850): every 5.33 ms the host calls sub_831BD850, which wakes the mixer (event +40), waits
// with no timeout for the mixer to hand the buffer back (event +44) or for the stop event (+48), then copies the six
// channels of 256 floats (buffer pointer at +24) and submits them (XAudioSubmitRenderDriverFrame). So it never copies
// a half-written buffer. The mixer takes the buffer through the client's second interface (this = client + 4):
// slot 5, sub_831BD728 (lock: returns the buffer, +64 = 1), and gives it back through slot 6, sub_831BD7F0
// (unlock: with r5 == 1 it fills the whole buffer with silence first, sub_831A8778 -> memset; then +64 = 0 and the
// event +44 is set). The exact-zero 5.33 ms blocks of the logs (rex_profile's "silent gaps", ~50 a second in 3D
// scenes, none in the menus, whatever the CPU load or the thread priorities) are blocks handed back that way.
//
// Here sub_831BD7F0 counts the unlocks, the ones with the silence flag, and which game functions call it with the
// flag (the caller's return address, ctx.lr, set by the generated call), reported every 10 s with jnx_analisis'
// info log ([audio client]). With jnx_analisis, also the mixer's time with the buffer, from its lock (sub_831BD728) to
// its unlock on the same thread: wall time and the thread's own CPU time (svcGetInfo ThreadTickCount, 19.2 MHz ticks),
// so a slow mix (CPU) and a preempted one (wall >> CPU) can be told apart. jnx_audio_keep_on_discard (test only, off): an unlock with the flag keeps what the mixer
// wrote instead of clearing it.
//
// 2026-12-22 (the big6 session: the [audio client] lines came from the copying thread, XT@831BA3F0, ~3 % of a core;
// the mixer, "RwAudioCore Dac", ran 87-89 % of the time in the match against half in the menus). With jnx_analisis:
//  - [audio mixer]: sub_82F9EC38, one turn of RwAudioCore Dac's loop (sub_82F9ED90 -> sub_82F9EC38 -> sub_82F9CBC8 ->
//    the DSP), timed per call: calls a second (a block of 256 frames at 48 kHz is 187.5 a second), wall and the
//    thread's CPU per call, the ones over 5.33 ms, and the time between calls (the loop's waits).
//  - [audio pull]: sub_831D7F60, the copying thread's step (lock, (this+8)->vtable+40 hands it the mixed block and
//    writes this+140, unlock with silence when this+140 is still 0): how often +140 came back 0, and, once, the source
//    node's guest vtable and its slot 10 (the function that hands the block over), so the hand-over can be read.

#include "fifadll_pch.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <string>
#include <thread>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

REXCVAR_DEFINE_BOOL(jnx_audio_keep_on_discard, false, "JabulaniNX",
                    "Test only: when the game's mixer hands its buffer back with the silence flag (sub_831BD7F0, "
                    "r5 == 1), keep what it wrote instead of clearing it. false: the game's own behaviour")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
// 2026-12-22 (after big6 final: ~11 silent blocks a second in the match, every one a pull that found no block):
// RwAudioCore Dac (sub_82F9ED90) mixes into two buffers only (state words at +172/+176 of its object: 0 free, 1 mixed,
// 2 submitted to its XAudio2 source voice), so it is never more than one block ahead, and a block that takes longer
// than the 5.33 ms between two pulls of the copying thread (sub_831D7F60) is a silent block, while the mixer idles
// (~0.27 ms a turn) whenever it is ahead. The game's 2 buffers are left as they are; this lets the copying thread wait,
// for at most this long, for the block being mixed when no buffer is submitted as it starts its pull. The host's pump
// keeps its 5.33 ms cadence (a late tick is not skipped while under one period) and the output queue holds 16 blocks,
// so the wait adds no latency and moves no clock; a block later than the wait is silent as before.
REXCVAR_DEFINE_INT32(jnx_audio_pull_wait_us, 0, "JabulaniNX",
                     "Test (0 = off, the game's own behaviour): the copying thread's pull waits up to this many "
                     "microseconds (at most 10000) for RwAudioCore Dac's block in progress when none is submitted, "
                     "instead of handing out a silent block at once")
    .range(0, 10000)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// 2026-12-22 (big7; after the copy thread went to 0x2B: 7.5 silent blocks a second, the mixer's mean turn 5.25 ms
// under the 5.33 between pulls, but its fast blocks' spare time lost): RwAudioCore Dac's loop (sub_82F9ED90) with more
// than the game's two buffers, so it can mix ahead and a late block is covered by the ones before it. See the
// override of sub_82F9ED90 below. 2: the game's own loop, untouched.
REXCVAR_DEFINE_INT32(jnx_audio_lookahead, 2, "JabulaniNX",
                     "Buffers RwAudioCore Dac mixes into (2 = the game's own loop; 3 or 4 let it mix 1 or 2 blocks "
                     "ahead, 5.33 ms more audio latency each)")
    .range(2, 4)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

DECLARE_REX_FUNC(__imp__sub_831BD7F0);
DECLARE_REX_FUNC(__imp__sub_831BD728);
DECLARE_REX_FUNC(__imp__sub_82F9EC38); namespace rex::audio { uint64_t XmaKicks(); uint64_t XmaStarvedPasses(); } void JnxLateTurnNote(uint64_t wall_us); extern uint32_t g_jnx_la_states, g_jnx_la_n; extern uint8_t* g_jnx_la_base; extern "C" bool JnxAudioRefillReady(); namespace rex::audio { void SetAudioRefillProbe(bool (*)()); }  // audio_queue_refill (end of file)
DECLARE_REX_FUNC(__imp__sub_831D7F60);

#if defined(__SWITCH__)
extern "C" uint32_t svcGetInfo(uint64_t* out, uint32_t id0, uint32_t handle, uint64_t id1);
#endif

namespace {
std::atomic<uint64_t> g_unlocks{0}, g_silenced{0}, g_kept{0};
std::atomic<int64_t> g_report_s{0};

// The mixer's hold of the buffer (jnx_analisis): microseconds of wall and CPU time, summed and the longest.
std::atomic<uint64_t> g_holds{0}, g_hold_wall_us{0}, g_hold_cpu_us{0}, g_hold_wall_max{0}, g_hold_cpu_max{0},
    g_hold_late{0}, g_hold_late_flagged{0};
thread_local int64_t t_lock_wall_us = -1;
thread_local uint64_t t_lock_cpu_ticks = 0;

bool Measure() {
  // big7: also with jnx_metricas_ligeras (a couple of clock reads a turn, 187.5 turns a second)
  static const bool on = REXCVAR_QUERY(bool, jnx_analisis) || REXCVAR_QUERY(bool, jnx_metricas_ligeras);
  return on;
}
int64_t WallUs() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch()).count();
}
uint64_t CpuTicks() {
#if defined(__SWITCH__)
  uint64_t v = 0;
  if (svcGetInfo(&v, 25u /* InfoType_ThreadTickCount */, 0xFFFF8000u /* CUR_THREAD_HANDLE */, ~0ull) != 0) return 0;
  return v;
#else
  return 0;
#endif
}
void StoreMax(std::atomic<uint64_t>& m, uint64_t v) {
  uint64_t cur = m.load(std::memory_order_relaxed);
  while (v > cur && !m.compare_exchange_weak(cur, v, std::memory_order_relaxed)) {
  }
}

// The callers of the silencing unlock: a small open table of return addresses (16 slots, the rest counted apart).
struct CallerSlot {
  std::atomic<uint32_t> lr{0};
  std::atomic<uint32_t> count{0};
};
std::array<CallerSlot, 16> g_callers;
std::atomic<uint32_t> g_other_callers{0};

void NoteCaller(uint32_t lr) {
  for (CallerSlot& s : g_callers) {
    uint32_t cur = s.lr.load(std::memory_order_relaxed);
    if (cur == 0 && s.lr.compare_exchange_strong(cur, lr, std::memory_order_relaxed)) cur = lr;
    if (cur == lr) {
      s.count.fetch_add(1, std::memory_order_relaxed);
      return;
    }
  }
  g_other_callers.fetch_add(1, std::memory_order_relaxed);
}

// RwAudioCore Dac's turns (jnx_analisis): microseconds.
std::atomic<uint64_t> g_mix_calls{0}, g_mix_wall_us{0}, g_mix_cpu_us{0}, g_mix_wall_max{0}, g_mix_cpu_max{0},
    g_mix_late{0}, g_mix_gap_us{0}, g_mix_gap_max{0};
thread_local int64_t t_mix_last_end_us = -1;
// Per-turn distribution (jnx_analisis): 0.1 ms buckets up to 12 ms, wall and CPU.
constexpr int kBuckets = 121;
std::array<std::atomic<uint32_t>, kBuckets> g_wall_hist{}, g_cpu_hist{};
void Bucket(std::array<std::atomic<uint32_t>, kBuckets>& h, uint64_t us) {
  const uint64_t b = us / 100;
  h[b < kBuckets ? b : kBuckets - 1].fetch_add(1, std::memory_order_relaxed);
}
std::string Percentiles(std::array<std::atomic<uint32_t>, kBuckets>& h) {
  std::array<uint32_t, kBuckets> v{};
  uint64_t n = 0;
  for (int i = 0; i < kBuckets; ++i) n += (v[i] = h[i].exchange(0, std::memory_order_relaxed));
  if (!n) return "none";
  const double ps[] = {0.5, 0.9, 0.95, 0.99};
  std::string out;
  for (double p : ps) {
    const uint64_t want = uint64_t(p * double(n) + 0.5);
    uint64_t acc = 0;
    int i = 0;
    for (; i < kBuckets - 1 && acc + v[i] < want; ++i) acc += v[i];
    out += fmt::format("{}p{} {:.1f}", out.empty() ? "" : " ", int(p * 100), (i + 1) / 10.0);
  }
  return out + " ms";
}
// RwAudioCore Dac's object (r3 of sub_82F9EC38) and the end of its last turn, for jnx_audio_pull_wait_us.
std::atomic<uint32_t> g_dac_object{0};
std::atomic<int64_t> g_dac_last_us{0};
std::atomic<uint64_t> g_wait_pulls{0}, g_wait_got{0}, g_wait_us{0}, g_wait_max{0}, g_pred_empty{0};
// The copying thread's pulls (jnx_analisis).
std::atomic<uint64_t> g_pulls{0}, g_pull_empty{0}, g_pull_no_lock{0};
std::atomic<uint32_t> g_pull_last_written{0};
std::atomic<bool> g_pull_described{false};

void Report() {
  using namespace std::chrono;
  const int64_t now = duration_cast<seconds>(steady_clock::now().time_since_epoch()).count();
  int64_t last = g_report_s.load(std::memory_order_relaxed);
  if (last == 0) {
    g_report_s.compare_exchange_strong(last, now);
    return;
  }
  if (now - last < 10 || !g_report_s.compare_exchange_strong(last, now)) return;
  const uint64_t unlocks = g_unlocks.exchange(0), silenced = g_silenced.exchange(0), kept = g_kept.exchange(0);
  std::string callers;
  for (CallerSlot& s : g_callers) {
    const uint32_t n = s.count.exchange(0, std::memory_order_relaxed);
    if (n) callers += fmt::format(" {:08X}:{}", s.lr.load(std::memory_order_relaxed), n);
  }
  const uint32_t other = g_other_callers.exchange(0, std::memory_order_relaxed);
  if (other) callers += fmt::format(" other:{}", other);
  REXLOG_INFO("[audio client] {} s: {} buffers handed back, {} with the silence flag ({} kept: "
              "jnx_audio_keep_on_discard); callers of the flagged ones:{}",
              now - last, unlocks, silenced, kept, callers.empty() ? std::string(" none") : callers);
  if (Measure()) {
    const uint64_t holds = g_holds.exchange(0), wall = g_hold_wall_us.exchange(0), cpu = g_hold_cpu_us.exchange(0);
    const uint64_t wmax = g_hold_wall_max.exchange(0), cmax = g_hold_cpu_max.exchange(0);
    const uint64_t late = g_hold_late.exchange(0), late_flagged = g_hold_late_flagged.exchange(0);
    REXLOG_INFO("[audio client] the mixer's hold of the buffer (lock to unlock): {} holds, wall mean {:.2f} ms max "
                "{:.2f} ms, its thread's CPU mean {:.2f} ms max {:.2f} ms; {} over 5.33 ms ({} of them flagged silent)",
                holds, holds ? wall / 1000.0 / holds : 0.0, wmax / 1000.0, holds ? cpu / 1000.0 / holds : 0.0,
                cmax / 1000.0, late, late_flagged);
    const uint64_t calls = g_mix_calls.exchange(0), mwall = g_mix_wall_us.exchange(0), mcpu = g_mix_cpu_us.exchange(0);
    const uint64_t mwmax = g_mix_wall_max.exchange(0), mcmax = g_mix_cpu_max.exchange(0), mlate = g_mix_late.exchange(0);
    const uint64_t gap = g_mix_gap_us.exchange(0), gmax = g_mix_gap_max.exchange(0);
    const double secs = double(now - last);
    REXLOG_INFO("[audio mixer] RwAudioCore Dac turns (sub_82F9EC38): {} ({:.1f} a second, 187.5 needed), wall mean "
                "{:.2f} ms max {:.2f} ms, CPU mean {:.2f} ms max {:.2f} ms, {} over 5.33 ms; between turns mean {:.2f} "
                "ms max {:.2f} ms",
                calls, calls / secs, calls ? mwall / 1000.0 / calls : 0.0, mwmax / 1000.0,
                calls ? mcpu / 1000.0 / calls : 0.0, mcmax / 1000.0, mlate, calls ? gap / 1000.0 / calls : 0.0,
                gmax / 1000.0);
    const uint64_t pulls = g_pulls.exchange(0), empty = g_pull_empty.exchange(0), nolock = g_pull_no_lock.exchange(0);
    REXLOG_INFO("[audio pull] the copying thread's pulls (sub_831D7F60): {}, {} with nothing written (+140 == 0), {} "
                "without a buffer (+148 == 0); the last +140 written {}; {} began with no submitted block",
                pulls, empty, nolock, g_pull_last_written.load(std::memory_order_relaxed), g_pred_empty.exchange(0));
    const std::string wp = Percentiles(g_wall_hist), cp = Percentiles(g_cpu_hist);
    REXLOG_INFO("[audio mixer] per turn: wall {}; CPU {}", wp, cp);
    const uint64_t wpulls = g_wait_pulls.exchange(0), wgot = g_wait_got.exchange(0), wus = g_wait_us.exchange(0);
    REXLOG_INFO("[audio wait] jnx_audio_pull_wait_us {}: {} pulls waited, {} got their block, {:.1f} ms waited in all "
                "(longest {:.2f} ms)",
                REXCVAR_GET(jnx_audio_pull_wait_us), wpulls, wgot, wus / 1000.0, g_wait_max.exchange(0) / 1000.0);
  }
}
}  // namespace

extern "C" REX_FUNC(sub_831BD728) {
  if (Measure()) {
    t_lock_wall_us = WallUs();
    t_lock_cpu_ticks = CpuTicks();
  }
  __imp__sub_831BD728(ctx, base);
}

extern "C" REX_FUNC(sub_831BD7F0) {
  static const bool keep = REXCVAR_GET(jnx_audio_keep_on_discard);
  g_unlocks.fetch_add(1, std::memory_order_relaxed);
  if (Measure() && t_lock_wall_us >= 0) {
    const uint64_t wall = uint64_t(WallUs() - t_lock_wall_us);
    const uint64_t cpu = (CpuTicks() - t_lock_cpu_ticks) * 10 / 192;  // 19.2 MHz ticks to microseconds
    t_lock_wall_us = -1;
    g_holds.fetch_add(1, std::memory_order_relaxed);
    g_hold_wall_us.fetch_add(wall, std::memory_order_relaxed);
    g_hold_cpu_us.fetch_add(cpu, std::memory_order_relaxed);
    StoreMax(g_hold_wall_max, wall);
    StoreMax(g_hold_cpu_max, cpu);
    if (wall > 5333) {
      g_hold_late.fetch_add(1, std::memory_order_relaxed);
      if (ctx.r5.s32 == 1) g_hold_late_flagged.fetch_add(1, std::memory_order_relaxed);
    }
  }
  if (ctx.r5.s32 == 1) {
    g_silenced.fetch_add(1, std::memory_order_relaxed);
    NoteCaller(uint32_t(ctx.lr));
    if (keep) {
      g_kept.fetch_add(1, std::memory_order_relaxed);
      ctx.r5.u64 = 0;  // the same unlock without the clear: +64 = 0, the event +44 set
    }
  }
  Report();
  __imp__sub_831BD7F0(ctx, base);
}

// One turn of RwAudioCore Dac's loop, timed (jnx_analisis; otherwise straight through).
extern "C" REX_FUNC(sub_82F9EC38) {
  static const bool wait_on = REXCVAR_GET(jnx_audio_pull_wait_us) > 0;
  g_dac_object.store(ctx.r3.u32, std::memory_order_relaxed);  // also for the [audio pull] count with the wait off
  if (!Measure()) {
    __imp__sub_82F9EC38(ctx, base);
    if (wait_on) g_dac_last_us.store(WallUs(), std::memory_order_relaxed);
    return;
  }
  const int64_t w0 = WallUs();
  const uint64_t c0 = CpuTicks();
  if (t_mix_last_end_us >= 0) {
    const uint64_t gap = uint64_t(w0 - t_mix_last_end_us);
    g_mix_gap_us.fetch_add(gap, std::memory_order_relaxed);
    StoreMax(g_mix_gap_max, gap);
  }
  __imp__sub_82F9EC38(ctx, base);
  const int64_t w1 = WallUs();
  const uint64_t wall = uint64_t(w1 - w0), cpu = (CpuTicks() - c0) * 10 / 192;
  t_mix_last_end_us = w1;
  if (wait_on) g_dac_last_us.store(w1, std::memory_order_relaxed);
  Bucket(g_wall_hist, wall);
  Bucket(g_cpu_hist, cpu);
  g_mix_calls.fetch_add(1, std::memory_order_relaxed);
  g_mix_wall_us.fetch_add(wall, std::memory_order_relaxed);
  g_mix_cpu_us.fetch_add(cpu, std::memory_order_relaxed);
  StoreMax(g_mix_wall_max, wall);
  StoreMax(g_mix_cpu_max, cpu);
  if (wall > 5333) g_mix_late.fetch_add(1, std::memory_order_relaxed); JnxLateTurnNote(wall);
}

namespace {
// A buffer of RwAudioCore Dac submitted to its voice (state 2 at +172 or +176): the pull will find a block.
// Polled in a loop by WaitForDacBlock: read through volatile in every build, so the read stays in the loop also when
// the generated pch's guest loads are plain (block 2A, tools/pch_no_volatile.py).
uint32_t DacWord(uint8_t* base, uint32_t ea) {
  return __builtin_bswap32(*reinterpret_cast<volatile u32*>(REX_RAW_ADDR(ea)));
}
bool DacSubmitted(uint8_t* base, uint32_t dac) {
  return DacWord(base, dac + 172) == 2 || DacWord(base, dac + 176) == 2;
}
// jnx_audio_pull_wait_us: before the pull, wait (bounded) for the block in progress when none is submitted and the
// mixer is running (a turn ended in the last 20 ms: not while the game's audio is stopped or paused).
void WaitForDacBlock(uint8_t* base) {
  static const int64_t limit_us = REXCVAR_GET(jnx_audio_pull_wait_us);
  const uint32_t dac = g_dac_object.load(std::memory_order_relaxed);
  if (limit_us <= 0 || dac == 0 || DacSubmitted(base, dac)) return;
  const int64_t t0 = WallUs();
  if (t0 - g_dac_last_us.load(std::memory_order_relaxed) > 20000) return;
  bool got = false;
  int64_t now = t0;
  while (now - t0 < limit_us) {
    std::this_thread::sleep_for(std::chrono::microseconds(100));
    now = WallUs();
    if (DacSubmitted(base, dac)) {
      got = true;
      break;
    }
  }
  const uint64_t waited = uint64_t(now - t0);
  g_wait_pulls.fetch_add(1, std::memory_order_relaxed);
  if (got) g_wait_got.fetch_add(1, std::memory_order_relaxed);
  g_wait_us.fetch_add(waited, std::memory_order_relaxed);
  StoreMax(g_wait_max, waited);
}
}  // namespace

// The copying thread's pull of a mixed block (jnx_analisis; otherwise straight through, but for jnx_audio_pull_wait_us).
extern "C" REX_FUNC(sub_831D7F60) {
  WaitForDacBlock(base);
  if (!Measure()) {
    __imp__sub_831D7F60(ctx, base);
    return;
  }
  const uint32_t self = ctx.r3.u32;
  if (!g_pull_described.exchange(true)) {
    const uint32_t node = REX_LOAD_U32(self + 8);
    const uint32_t vtable = node ? REX_LOAD_U32(node + 0) : 0;
    const uint32_t slot10 = vtable ? REX_LOAD_U32(vtable + 40) : 0;
    const uint32_t vtself = REX_LOAD_U32(self + 0);
    REXLOG_INFO("[audio pull] the puller {:08X} (vtable {:08X}); its source node (this+8) {:08X}, vtable {:08X}, "
                "slot 10 (+40, the hand-over) {:08X}; the client (this+132) {:08X}",
                self, vtself, node, vtable, slot10, REX_LOAD_U32(self + 132));
  }
  if (REX_LOAD_U32(self + 148) == 0) g_pull_no_lock.fetch_add(1, std::memory_order_relaxed);
  if (const uint32_t dac = g_dac_object.load(std::memory_order_relaxed); dac && !DacSubmitted(base, dac))
    g_pred_empty.fetch_add(1, std::memory_order_relaxed);
  __imp__sub_831D7F60(ctx, base);
  const uint32_t written = REX_LOAD_U32(self + 140);
  g_pulls.fetch_add(1, std::memory_order_relaxed);
  if (written == 0) g_pull_empty.fetch_add(1, std::memory_order_relaxed);
  else g_pull_last_written.store(written, std::memory_order_relaxed);
}

// --- jnx_audio_lookahead: RwAudioCore Dac's loop with N buffers ----------------------------------------------------
//
// The game's loop (sub_82F9ED90; its object built by sub_82FA86D8): two 6144-byte buffers at +84 (one block of 256
// frames, six channels of floats), their states at +172 / +176 (0 free, 1 mixed, 2 submitted to the source voice at
// +76), their XAUDIO2_BUFFERs at +100 / +136 (pContext: the state word), the next one to mix at +92, to submit at +88.
// It mixes into the free buffer (sub_82F9EC38, which writes into +84 + 6144 * +92), submits the mixed ones in order
// (GetState, vtable+100; SubmitSourceBuffer, vtable+84; skipped while more than 2 are queued, which two buffers never
// reach) and, with no buffer free, waits with no timeout for the event +96, which the voice's OnBufferEnd (sub_82FA8668)
// sets after zeroing *pContext, on the copy thread (XT@831BA3F0), when the device has pulled the block.
//
// Here the same loop, step for step (the same calls, globals and order), with N buffers of its own in the system heap:
// states, XAUDIO2_BUFFERs (pContext: our state word, so OnBufferEnd frees ours) and data. For each mix +84 points at
// our buffer and +92 is 0, both put back right after (the object's own buffers, which its teardown frees through the
// game's allocator, stay as they were and unused). The voice's queue holds up to N blocks: N - 2 blocks (5.33 ms each)
// more latency once it is full. The "more than 2 queued" check becomes "more than N" (never reached either).
DECLARE_REX_FUNC(__imp__sub_82F9ED90);
DECLARE_REX_FUNC(sub_82F96D78);
DECLARE_REX_FUNC(sub_82F96D80);
DECLARE_REX_FUNC(sub_82F9D050);
DECLARE_REX_FUNC(sub_82F8D560);
DECLARE_REX_FUNC(sub_82822CE8);

namespace {
constexpr uint32_t kDacMode = 0x83A5EB50;   // lis -31834; -5296: the requested state (0 stop, 1 run, 2 pause)
constexpr uint32_t kDacPrev = 0x83A5EB4C;   // -5300: the state the loop is in
constexpr uint32_t kDacRun = 0x83A5EB03;    // -5373: a byte, 0 ends the loop
constexpr uint32_t kDacTimes = 0x83A5EB68;  // -5272: +4 the running time, +8 its last start
constexpr uint32_t kBlock = 6144;

struct Lookahead {
  uint32_t states = 0, xbufs = 0, data = 0;  // guest addresses
};
Lookahead MakeLookahead(uint8_t* base, int n) {
  Lookahead la;
  const uint32_t mem = rex::system::kernel_memory()->SystemHeapAlloc(256 + uint32_t(n) * kBlock, 256);
  if (!mem) return la;
  la.states = mem;
  la.xbufs = mem + 64;
  la.data = mem + 256;
  for (int k = 0; k < n; ++k) {
    REX_STORE_U32(la.states + 4 * k, 0);
    const uint32_t xb = la.xbufs + 36 * k;
    for (uint32_t w = 0; w < 36; w += 4) REX_STORE_U32(xb + w, 0);
    REX_STORE_U32(xb + 4, kBlock);                 // AudioBytes
    REX_STORE_U32(xb + 8, la.data + k * kBlock);   // pAudioData
    REX_STORE_U32(xb + 32, la.states + 4 * k);     // pContext
    std::memset(base + la.data + k * kBlock, 0, kBlock);
  }
  REXLOG_INFO("[audio lookahead] RwAudioCore Dac mixes into {} buffers (system heap {:08X})", n, mem);
  return la;
}
}  // namespace

extern "C" REX_FUNC(sub_82F9ED90) {
  static const int n = REXCVAR_GET(jnx_audio_lookahead);
  static Lookahead la;
  if (n > 2 && la.states == 0) la = MakeLookahead(base, n); if (n > 2 && la.states && !g_jnx_la_states) { g_jnx_la_base = base; g_jnx_la_n = uint32_t(n); g_jnx_la_states = la.states; rex::audio::SetAudioRefillProbe(&JnxAudioRefillReady); }
  if (n <= 2 || la.states == 0) {
    __imp__sub_82F9ED90(ctx, base);
    return;
  }
  const uint64_t lr0 = ctx.lr;
  const uint32_t dac = ctx.r3.u32;
  const uint32_t sp0 = ctx.r1.u32;
  ctx.r1.u64 = sp0 - 160;  // the original's frame (GetState's state at r1 + 80)
  REX_STORE_U32(ctx.r1.u32, sp0);
  auto state = [&](int k) -> uint32_t { return REX_LOAD_U32(la.states + 4 * k); };
  auto set_state = [&](int k, uint32_t v) { REX_STORE_U32(la.states + 4 * k, v); };
  int wr = 0, sub = 0;

  REX_STORE_U32(kDacPrev, REX_LOAD_U32(kDacMode));
  const uint32_t r28 = REX_LOAD_U32(dac + 8);
  ctx.r3.u64 = r28;
  ctx.lr = 0x82F9EDC8;
  sub_82F96D78(ctx, base);
  if (REX_LOAD_U8(kDacRun) == 0) goto end;

wait:
  ctx.r3.u64 = REX_LOAD_U32(dac + 96);
  ctx.r4.s64 = -1;
  ctx.lr = 0x82F9EDE4;
  sub_82822CE8(ctx, base);
  goto check;

body: {
  if (REX_LOAD_U8(kDacRun) == 0) goto again;
  const int32_t prev = int32_t(REX_LOAD_U32(kDacPrev));
  if (prev == 0) {
    ctx.r3.u64 = r28;
    ctx.lr = 0x82F9EE08;
    sub_82F9D050(ctx, base);
    if (REX_LOAD_U8(kDacRun) == 0) goto end;
    goto times;
  }
  if (prev != 1) goto times;
  ctx.lr = 0x82F9EE28;
  sub_82F8D560(ctx, base);
  REX_STORE_U32(kDacTimes + 8, ctx.r3.u32);
  ctx.r3.u64 = r28;
  ctx.lr = 0x82F9EE38;
  sub_82F9D050(ctx, base);
  if (REX_LOAD_U8(kDacRun) == 0) goto end;
  if (int32_t(REX_LOAD_U32(kDacMode)) != 1) goto times;
  {
    const uint32_t buf = la.data + uint32_t(wr) * kBlock;
    const uint32_t save84 = REX_LOAD_U32(dac + 84), save92 = REX_LOAD_U32(dac + 92);
    REX_STORE_U32(dac + 84, buf);
    REX_STORE_U32(dac + 92, 0);
    ctx.r3.u64 = dac;
    ctx.lr = 0x82F9EE58;
    sub_82F9EC38(ctx, base);
    REX_STORE_U32(dac + 84, save84);
    REX_STORE_U32(dac + 92, save92);
    if (ctx.r3.s32 != 1) std::memset(base + buf, 0, kBlock);  // the original's memset (sub_828209C0)
    set_state(wr, 1);
    while (state(sub) == 1) {
      ctx.r3.u64 = REX_LOAD_U32(dac + 76);
      ctx.r4.u64 = ctx.r1.u32 + 80;
      ctx.ctr.u64 = REX_LOAD_U32(REX_LOAD_U32(ctx.r3.u32) + 100);
      ctx.lr = 0x82F9EEA8;
      REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
      if (REX_LOAD_U32(ctx.r1.u32 + 84) > uint32_t(n)) break;  // BuffersQueued
      set_state(sub, 2);
      ctx.r3.u64 = REX_LOAD_U32(dac + 76);
      ctx.r4.u64 = la.xbufs + 36u * uint32_t(sub);
      ctx.r5.u64 = 0;
      ctx.ctr.u64 = REX_LOAD_U32(REX_LOAD_U32(ctx.r3.u32) + 84);
      ctx.lr = 0x82F9EF00;
      REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
      sub = (sub + 1) % n;
    }
    wr = (wr + 1) % n;
  }
}
times:
  if (REX_LOAD_U32(kDacMode) != 0 && int32_t(REX_LOAD_U32(kDacPrev)) != 2) {
    ctx.lr = 0x82F9EF5C;
    sub_82F8D560(ctx, base);
    REX_STORE_U32(kDacTimes + 4,
                  ctx.r3.u32 + (REX_LOAD_U32(kDacTimes + 4) - REX_LOAD_U32(kDacTimes + 8)));
  }
  if (REX_LOAD_U32(kDacPrev) != REX_LOAD_U32(kDacMode)) {
    if (int32_t(REX_LOAD_U32(kDacPrev)) == 2) {
      ctx.r3.u64 = r28;
      ctx.lr = 0x82F9EF90;
      sub_82F96D78(ctx, base);
    }
    if (int32_t(REX_LOAD_U32(kDacMode)) == 2) {
      ctx.r3.u64 = r28;
      ctx.lr = 0x82F9EFA4;
      sub_82F96D80(ctx, base);
    }
    REX_STORE_U32(kDacPrev, REX_LOAD_U32(kDacMode));
  }
  if (int32_t(REX_LOAD_U32(kDacMode)) != 1) goto again;
check:
  if (state(wr) == 0) goto body;
again:
  if (REX_LOAD_U8(kDacRun) != 0) goto wait;
end:
  if (int32_t(REX_LOAD_U32(kDacPrev)) != 2) {
    ctx.r3.u64 = r28;
    ctx.lr = 0x82F9EFF0;
    sub_82F96D80(ctx, base);
  }
  ctx.r1.u64 = sp0;
  ctx.lr = lr0;
}

// JabulaniNX (2026-12-23): the late-turn counter, with the mixer's turn timing above (jnx_analisis or
// jnx_metricas_ligeras): per turn of RwAudioCore Dac, the voices the hand voice DSP ran (sub_82F97B98 calls,
// g_jnx_mix_voices: jnx_hand_mixer.cpp counts them, so 0 with jnx_hand_mixer off), the XMA kicks since the last turn and
// the XMA decode passes that ended with no input (a stream not refilled in time, or a sound at its end), split between
// the late turns (over 5.33 ms: a block late, a silence if the queue runs dry) and the others. One line every 10 s. All
// on the mixer's thread: plain adds, two relaxed loads of the XMA counters a turn.
uint32_t g_jnx_mix_voices = 0;
namespace {
struct LateSide {
  uint64_t turns = 0, voices = 0, kicks = 0, starved = 0;
  uint32_t voices_max = 0, starved_turns = 0;
};
}  // namespace
void JnxLateTurnNote(uint64_t wall_us) {
  static LateSide late, ok;
  static uint32_t last_voices = 0;
  static uint64_t last_kicks = rex::audio::XmaKicks(), last_starved = rex::audio::XmaStarvedPasses();
  static int64_t since = WallUs();
  const uint32_t voices = g_jnx_mix_voices - last_voices;
  last_voices = g_jnx_mix_voices;
  const uint64_t kicks_now = rex::audio::XmaKicks(), starved_now = rex::audio::XmaStarvedPasses();
  const uint64_t kicks = kicks_now - last_kicks, starved = starved_now - last_starved;
  last_kicks = kicks_now;
  last_starved = starved_now;
  LateSide& s = wall_us > 5333 ? late : ok;
  ++s.turns;
  s.voices += voices;
  s.kicks += kicks;
  s.starved += starved;
  if (voices > s.voices_max) s.voices_max = voices;
  if (starved) ++s.starved_turns;
  const int64_t now = WallUs();
  if (now - since < 10000000) return;
  auto mean = [](uint64_t v, uint64_t n) { return n ? double(v) / double(n) : 0.0; };
  REXLOG_INFO("[audio late turns] {:.1f} s: {} late turns (over 5.33 ms): voices mean {:.1f} max {}, XMA kicks mean "
              "{:.1f}, XMA passes with no input {:.2f} a turn ({} turns had one) | {} on time: voices mean {:.1f} max {}, "
              "kicks mean {:.1f}, passes with no input {:.2f} a turn ({} turns had one)",
              double(now - since) / 1e6, late.turns, mean(late.voices, late.turns), late.voices_max,
              mean(late.kicks, late.turns), mean(late.starved, late.turns), late.starved_turns, ok.turns,
              mean(ok.voices, ok.turns), ok.voices_max, mean(ok.kicks, ok.turns), mean(ok.starved, ok.turns),
              ok.starved_turns);
  late = LateSide{};
  ok = LateSide{};
  since = now;
}
// 2026-12-23 (big8): the SDK's audio_queue_refill (switch_audio_system.cpp; registered above when the lookahead is made) asks for an extra frame only when this says
// RwAudioCore Dac has two blocks or more mixed and submitted to its voice (state 2 in our jnx_audio_lookahead buffers:
// with lookahead the game's own states at +172 / +176 are unused) and is running (the requested state 1), so the extra
// pull takes mixed audio and one block stays in reserve. Without the lookahead (2 buffers): never.
uint32_t g_jnx_la_states = 0, g_jnx_la_n = 0;
uint8_t* g_jnx_la_base = nullptr;
extern "C" bool JnxAudioRefillReady() {
  const uint32_t states = g_jnx_la_states;
  uint8_t* const base = g_jnx_la_base;
  if (!states || !base || g_jnx_la_n < 3) return false;
  if (REX_LOAD_U32(0x83A5EB50) != 1) return false;  // kDacMode: running
  uint32_t ready = 0;
  for (uint32_t k = 0; k < g_jnx_la_n; ++k) ready += REX_LOAD_U32(states + 4 * k) == 2 ? 1 : 0;
  return ready >= 2;
}
