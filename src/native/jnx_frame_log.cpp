// JabulaniNX (2026-12-25, after big9e): jnx_frame_log, one line per iteration of the game's main loop.
//
// The question (big9c _hunt): in the slow frames Main and the Job Managers take about twice their usual CPU while the
// render thread does not. Two simulation steps in one frame (a fixed step catching up with real time), or heavier play?
// slow_frames.log keeps only the slow frames, cut at the render thread's Swap; this keeps every iteration of Main's
// own loop.
//
// The loop's tick is sub_8265B2F8(tick): the world update through a virtual call (sub_82651998(f1 = the double at
// tick+936), on a global object), three more virtual updates, then the timed wait sub_82658B88(tick+952, 200) (at least
// 5 ms a tick, jnx_waits.cpp). Each entry to sub_8265B2F8 closes the record of the iteration before it:
//   seq, sys (the system tick in seconds: slow_frames.log's and overlay.log's clock), the iteration's wall ms, Main's
//   CPU ms in it (the kernel's thread tick count), the ms spent inside the tick itself (updates + wait), the calls of
//   sub_82651998 in it ("steps"), the dt it was given (tick+936) and tick+928, and which call site ran the tick (lr).
// So a fixed step with catch-up shows as iterations with 2 (and 0) steps or a dt that doubles; heavier play as one step
// with more CPU.
//
// Also, per iteration: the calls of eight of Main's hot game functions (the match profile's; shared with the Job
// Managers, counted on every thread: exactly doubled counts would mean a second step, the same counts with more CPU
// heavier work), and the CPU of up to four other threads that run them (the Job Managers, found by their first call).
// The target of the world update's virtual call (the global object at 0x839C7D94, its vtable +16) is logged once.
// Counting is a thread-local store (no atomic read-modify-write); off it is one load and a branch per hooked call.
//
// A ring of 16384 records filled by Main (no lock: one writer), written out as text to logs/rex/frame_log.txt by a
// thread of its own (priority 0x3B) twice a second. Off (the default), each hook is one load and a branch.
#include "fifadll_pch.h"

#include "native/jnx_native_prelude.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

REXCVAR_DEFINE_BOOL(jnx_frame_log, false, "JabulaniNX",
                    "Measurement: one line per iteration of the game's main loop (sub_8265B2F8) to "
                    "logs/rex/frame_log.txt: wall and Main CPU ms, simulation steps, dt")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

DECLARE_REX_FUNC(__imp__sub_8265B2F8);
DECLARE_REX_FUNC(__imp__sub_82651998);

#if defined(__SWITCH__)
#include <switch.h>

extern "C" const char* RexSwitchLogDir(void);

namespace {
struct Rec {
  uint64_t sys;         // system tick at the iteration's start
  uint32_t wall_us;     // to the next iteration's start
  uint32_t cpu_us;      // Main's CPU in it
  uint32_t tick_us;     // inside sub_8265B2F8 (updates + the timed wait)
  uint16_t steps;       // sub_82651998 calls
  uint16_t site;        // the tick's caller, low 16 bits of lr
  float dt, dt2;        // tick+936, tick+928
  uint32_t calls[8];    // the counted functions' calls (all threads)
  uint32_t job_us[4];   // CPU of the other threads that ran them
};
constexpr int kFuncs = 8;
const uint32_t kFuncAddr[kFuncs] = {0x8383EA00, 0x82763750, 0x82E9B4F0, 0x82973348,
                                    0x83845EC8, 0x8383F8A0, 0x82F20FD0, 0x82F1A460};
// per thread: its own counters (only the owner writes, plain stores); Main sums them
struct alignas(64) ThreadCounts {
  std::atomic<uint32_t> calls[kFuncs];
  Handle handle;
  bool main;
};
constexpr int kMaxThreads = 16;
ThreadCounts g_tc[kMaxThreads];
std::atomic<int> g_tc_used{0};
thread_local ThreadCounts* t_tc = nullptr;
uint32_t g_last_calls[kFuncs];
uint64_t g_job_last[4];
int g_job_slot[4] = {-1, -1, -1, -1};
bool g_target_logged = false;
constexpr uint32_t kRing = 16384;
Rec g_ring[kRing];
std::atomic<uint64_t> g_head{0};  // records completed
uint64_t g_seq = 0;
int g_state = 0;  // 0 not read, 1 on, 2 off
// the open record (Main only)
uint64_t g_open_sys = 0, g_open_cpu = 0, g_open_tick_us = 0;
uint16_t g_open_site = 0;
float g_open_dt = 0, g_open_dt2 = 0;
std::atomic<uint32_t> g_steps{0};
Thread g_writer;

inline uint64_t CpuTicks() {
  uint64_t t = 0;
  svcGetInfo(&t, InfoType_ThreadTickCount, CUR_THREAD_HANDLE, UINT64_MAX);
  return t;
}
inline uint32_t Us(uint64_t ticks) { return uint32_t(ticks * 1000000ull / armGetSystemTickFreq()); }

void Writer(void*) {
  const std::string path = std::string(RexSwitchLogDir()) + "frame_log.txt";
  FILE* f = std::fopen(path.c_str(), "w");
  if (!f) {
    std::fprintf(stderr, "[frame log] fopen %s failed: no frame_log.txt\n", path.c_str());
    return;
  }
  std::fprintf(f, "# frame_log.txt (jnx_frame_log): one line per iteration of the main loop (sub_8265B2F8)\n"
                  "# seq sys_s wall_ms main_cpu_ms tick_ms steps dt dt2 site | calls of 8383EA00 82763750 82E9B4F0 "
                  "82973348 83845EC8 8383F8A0 82F20FD0 82F1A460 | CPU ms of the other threads that ran them (in the order "
                  "they first did) | lost: records overwritten before written\n");
  uint64_t done = 0;
  const double freq = double(armGetSystemTickFreq());
  for (;;) {
    svcSleepThread(500000000LL);
    const uint64_t head = g_head.load(std::memory_order_acquire);
    if (head - done > kRing) {
      std::fprintf(f, "lost %llu\n", (unsigned long long)(head - done - kRing));
      done = head - kRing;
    }
    for (; done < head; ++done) {
      const Rec& r = g_ring[done % kRing];
      std::fprintf(f, "%llu %.4f %.2f %.2f %.2f %u %.5f %.5f %04x | %u %u %u %u %u %u %u %u | %.2f %.2f %.2f %.2f\n",
                   (unsigned long long)done, double(r.sys) / freq, r.wall_us / 1000.0, r.cpu_us / 1000.0,
                   r.tick_us / 1000.0, unsigned(r.steps), r.dt, r.dt2, unsigned(r.site), r.calls[0], r.calls[1],
                   r.calls[2], r.calls[3], r.calls[4], r.calls[5], r.calls[6], r.calls[7], r.job_us[0] / 1000.0,
                   r.job_us[1] / 1000.0, r.job_us[2] / 1000.0, r.job_us[3] / 1000.0);
    }
    std::fflush(f);
  }
}

bool On() {
  if (g_state == 0) [[unlikely]] {
    g_state = REXCVAR_GET(jnx_frame_log) ? 1 : 2;
    if (g_state == 1) {
      const Result rc = threadCreate(&g_writer, Writer, nullptr, nullptr, 64 * 1024, 0x3B, -2);
      const Result rs = R_SUCCEEDED(rc) ? threadStart(&g_writer) : rc;
      if (R_FAILED(rs)) {
        std::fprintf(stderr, "[frame log] writer thread not started (0x%x): off\n", rs);
        g_state = 2;
      }
    }
  }
  return g_state == 1;
}

ThreadCounts* MyCounts(bool main) {
  if (t_tc) [[likely]] return t_tc;
  const int i = g_tc_used.fetch_add(1, std::memory_order_relaxed);
  static ThreadCounts spare;  // over kMaxThreads: counted nowhere visible
  if (i >= kMaxThreads) return t_tc = &spare;
  ThreadCounts* c = &g_tc[i];
  c->handle = threadGetCurHandle();
  c->main = main;
  t_tc = c;
  return c;
}

inline void Count(int k) {
  if (g_state != 1) [[likely]] return;
  std::atomic<uint32_t>& a = MyCounts(false)->calls[k];
  a.store(a.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
}

// Main, at each iteration's end: the counts since the last one, and the other threads' CPU
void Gather(Rec& r) {
  const int used = std::min(g_tc_used.load(std::memory_order_relaxed), kMaxThreads);
  uint32_t total[kFuncs] = {};
  for (int i = 0; i < used; ++i)
    for (int k = 0; k < kFuncs; ++k) total[k] += g_tc[i].calls[k].load(std::memory_order_relaxed);
  for (int k = 0; k < kFuncs; ++k) {
    r.calls[k] = total[k] - g_last_calls[k];
    g_last_calls[k] = total[k];
  }
  int jobs = 0;
  for (int i = 0; i < used && jobs < 4; ++i) {
    if (g_tc[i].main || t_tc == &g_tc[i]) continue;
    if (g_job_slot[jobs] != i) {  // a new thread in this slot: start from now
      g_job_slot[jobs] = i;
      g_job_last[jobs] = 0;
    }
    uint64_t ticks = 0;
    svcGetInfo(&ticks, InfoType_ThreadTickCount, g_tc[i].handle, UINT64_MAX);
    r.job_us[jobs] = g_job_last[jobs] ? Us(ticks - g_job_last[jobs]) : 0;
    g_job_last[jobs] = ticks;
    ++jobs;
  }
  for (; jobs < 4; ++jobs) r.job_us[jobs] = 0;
}

inline float LoadD(uint8_t* base, uint32_t ea) {
  const uint64_t w = REX_LOAD_U64(ea);
  double d;
  std::memcpy(&d, &w, 8);
  return float(d);
}
}  // namespace

extern "C" REX_FUNC(sub_8265B2F8) {
  if (!On()) [[likely]] {
    __imp__sub_8265B2F8(ctx, base);
    return;
  }
  const uint64_t now = armGetSystemTick(), cpu = CpuTicks();
  if (g_open_sys) {
    Rec& r = g_ring[g_seq % kRing];
    r.sys = g_open_sys;
    r.wall_us = Us(now - g_open_sys);
    r.cpu_us = Us(cpu - g_open_cpu);
    r.tick_us = uint32_t(g_open_tick_us);
    r.steps = uint16_t(g_steps.exchange(0, std::memory_order_relaxed));
    r.site = g_open_site;
    r.dt = g_open_dt;
    r.dt2 = g_open_dt2;
    Gather(r);
    ++g_seq;
    g_head.store(g_seq, std::memory_order_release);
  } else {
    g_steps.store(0, std::memory_order_relaxed);
  }
  const uint32_t tick = ctx.r3.u32;
  if (!t_tc) MyCounts(true);  // this thread is Main: not a job thread
  if (!g_target_logged) {
    g_target_logged = true;
    const uint32_t obj = REX_LOAD_U32(0x839C7D94u);
    const uint32_t vt = obj ? REX_LOAD_U32(obj) : 0;
    const uint32_t fn = vt ? REX_LOAD_U32(vt + 16) : 0;
    REXLOG_INFO("[frame log] the world update's virtual call: object {:08X}, vtable {:08X}, +16 -> {:08X}; tick {:08X}, "
                "called from {:08X}", obj, vt, fn, tick, uint32_t(ctx.lr));
  }
  g_open_sys = now;
  g_open_cpu = cpu;
  g_open_site = uint16_t(ctx.lr);
  g_open_dt = LoadD(base, tick + 936);
  g_open_dt2 = LoadD(base, tick + 928);
  __imp__sub_8265B2F8(ctx, base);
  g_open_tick_us = Us(armGetSystemTick() - now);
}

#define JNX_FRAME_COUNT(addr, k)          \
  DECLARE_REX_FUNC(__imp__sub_##addr);    \
  extern "C" REX_FUNC(sub_##addr) {       \
    Count(k);                             \
    __imp__sub_##addr(ctx, base);         \
  }
JNX_FRAME_COUNT(8383EA00, 0)
JNX_FRAME_COUNT(82763750, 1)
JNX_FRAME_COUNT(82E9B4F0, 2)
JNX_FRAME_COUNT(82973348, 3)
JNX_FRAME_COUNT(83845EC8, 4)
JNX_FRAME_COUNT(8383F8A0, 5)
JNX_FRAME_COUNT(82F20FD0, 6)
JNX_FRAME_COUNT(82F1A460, 7)

extern "C" REX_FUNC(sub_82651998) {
  if (g_state == 1) [[unlikely]] g_steps.fetch_add(1, std::memory_order_relaxed);
  __imp__sub_82651998(ctx, base);
}
#endif
