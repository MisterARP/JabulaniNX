// JabulaniNX (2026-12-26, natives N): jnx_hand_mix_lim4, the hand voice DSP's envelope followers of all the
// channels of a call computed together, before its channel loop, instead of one channel after the other inside it.
//
// sub_82F97B98 (jnx_hand_mixer.cpp, HandVoiceDsp) is the mixer's compressor/limiter. For each of its r5 channels,
// in 8 blocks of 32 samples, it runs an envelope follower over the channel's input:
//   e = fadds(fmadds(|x|, a, fmuls(e, d)), b)       a, b, d: single constants of the image (0x8248CC3C, 0x8248CC38,
//                                                    0x8248C890); e starts from, and goes back to, the float at
//                                                    voice+4*channel at each block's start and end
// three dependent floating-point operations a sample, each rounded to single: 256 x 3 serial operations a channel
// that nothing else in the loop can hide, the one serial chain of the function. The chains of different channels are
// independent. Here (JnxLim4Pre) all the channels' chains run in one loop, sample by sample, channel by channel,
// with the same C++ expressions as HandVoiceDsp (JNX_FMADDS / JNX_FADDS: the same bits, kEnv or not); the results go
// to a buffer of this thread; HandVoiceDsp<..., kPre = true> then takes each sample's e from that buffer (the value
// it would have computed: its own intermediate operations become independent of the previous sample, and the
// compiler drops the dead ones). Everything else HandVoiceDsp does is unchanged: the same loads, stores, compares,
// the vector part, the stored state.
//
// Taken only when that is exactly what the original computes:
//  - not linked channels (voice+92 == 0: that path, loc_82F98974, reads the channels differently; unchanged);
//  - 2 to 8 channels: with 9 or more, the one-pole filter's state of channel 8 (sub_82F8E5D0 writes
//    voice+32+4*channel) would land on voice+64, which the loop reads; with one channel there is nothing to overlap;
//  - no buffer the loop writes for a channel (its output block, 256 floats and the 16-byte stores' rounding, also
//    where sub_82F8E5D0 writes; its input when r6 is given: the loop clears it after the channel) overlaps anything
//    the envelopes of that channel or a later one read (their inputs, their state words), the voice's fields
//    (+0..+95), the two buffer descriptors' fields or the frame. An output that is exactly its own channel's input
//    (in place) is fine: each block is written after it is read.
// Otherwise the call runs HandVoiceDsp as before (kPre = false).
//
// The census (every 10 s, while the toggle is not 0; its own key only): calls per second by channel count, linked, the
// share that took the precomputed path, the overlaps that refused it, and the mean microseconds of a call with and
// without it (mode 2 alternates every 8 s, for the comparison on the console).
#pragma once

#include <cstdlib>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#if defined(__SWITCH__)
#include <switch.h>
#endif

#if !defined(__aarch64__)  // the PC harness has no cvars: on (JNX_LIM4_FORCE=0, or the environment JNX_LIM4=0: off)
#ifndef JNX_LIM4_FORCE
#define JNX_LIM4_FORCE 1
#endif
inline int JnxLim4Mode() {
  static const int mode = std::getenv("JNX_LIM4") ? std::atoi(std::getenv("JNX_LIM4")) : JNX_LIM4_FORCE;
  return mode;
}
inline bool JnxLim4Census() { return false; }
#else
int JnxLim4Mode();     // jnx_hand_lim4.cpp: jnx_hand_mix_lim4 (0 off, 1 on, 2 alternate every 8 s)
bool JnxLim4Census();  // jnx_hand_mix_lim4 != 0 (its own key only)
#endif

namespace jnx_lim4 {

constexpr uint32_t kMaxChannels = 8;
constexpr uint32_t kSamples = 256;  // 8 blocks of 32 a channel

struct Env {
  alignas(64) float e[kMaxChannels][kSamples];
};
inline Env* Buffer() {
  thread_local Env env;
  return &env;
}

// a range of guest addresses [lo, hi), 64-bit so that nothing wraps
struct Range {
  uint64_t lo, hi;
};
inline bool Overlap(const Range& a, const Range& b) { return a.lo < b.hi && b.lo < a.hi; }

// ---- the census ----
struct Census {
  std::atomic<uint32_t> calls{0}, linked{0}, pre{0}, refused{0};
  std::atomic<uint32_t> by_n[10] = {};
  std::atomic<uint64_t> ticks_on{0}, ticks_off{0};
  std::atomic<uint32_t> calls_on{0}, calls_off{0};
  std::atomic<uint64_t> window{0};
};
inline Census& TheCensus() {
  static Census c;
  return c;
}

inline uint64_t Now() {
#if defined(__SWITCH__)
  return armGetSystemTick();
#else
  return 0;
#endif
}
inline uint64_t TicksPerSecond() {
#if defined(__SWITCH__)
  return armGetSystemTickFreq();
#else
  return 1;
#endif
}

// mode 2: on during the even 8-second periods
inline bool On(int mode) {
  if (mode == 1) return true;
  if (mode != 2) return false;
  return ((Now() / (TicksPerSecond() * 8)) & 1) == 0;
}

void CensusLog(uint64_t now);  // jnx_hand_lim4.cpp (the Switch)

inline void CensusCall(uint32_t n, bool linked) {
  Census& c = TheCensus();
  c.calls.fetch_add(1, std::memory_order_relaxed);
  c.by_n[n < 9 ? n : 9].fetch_add(1, std::memory_order_relaxed);
  if (linked) c.linked.fetch_add(1, std::memory_order_relaxed);
}
inline void CensusTime(bool pre, uint64_t ticks) {
  Census& c = TheCensus();
  if (pre) {
    c.pre.fetch_add(1, std::memory_order_relaxed);
    c.ticks_on.fetch_add(ticks, std::memory_order_relaxed);
    c.calls_on.fetch_add(1, std::memory_order_relaxed);
  } else {
    c.ticks_off.fetch_add(ticks, std::memory_order_relaxed);
    c.calls_off.fetch_add(1, std::memory_order_relaxed);
  }
#if defined(__aarch64__)
  const uint64_t now = Now();
  uint64_t w = c.window.load(std::memory_order_relaxed);
  if (w == 0) {
    c.window.store(now, std::memory_order_relaxed);
  } else if (now - w >= TicksPerSecond() * 10) {
    CensusLog(now);
  }
#endif
}

#if !defined(__aarch64__)
// the PC harness: at exit, how many calls took the precomputed path (random buffers overlap often)
struct HarnessCount {
  std::atomic<uint32_t> calls{0}, taken{0};
  ~HarnessCount() { std::fprintf(stderr, "[lim4] precomputed %u of %u calls\n", taken.load(), calls.load()); }
};
inline HarnessCount& TheHarnessCount() {
  static HarnessCount h;
  return h;
}
#endif

// The precomputed envelopes of the call in ctx (sub_82F97B98's entry registers: r3 the voice, r4 its buffers (+28 the
// input descriptor, +32 the output one: +4 the data, +14 the stride in floats), r5 the channels, r6 an input block
// or 0, r1 the caller's stack). True: written to Buffer(), HandVoiceDsp<..., true> may run.
template <bool kEnv>
bool Pre(PPCContext& ctx, uint8_t* base, bool* linked_out, bool* refused_out) {
  const uint32_t voice = ctx.r3.u32, bufs = ctx.r4.u32, n = ctx.r5.u32, p6 = ctx.r6.u32, sp = ctx.r1.u32;
  *linked_out = false;
  *refused_out = false;
#if !defined(__aarch64__)
  TheHarnessCount().calls.fetch_add(1);
#endif
  if (n < 2 || n > kMaxChannels) return false;
  if (REX_LOAD_U8(voice + 92) != 0) {  // lbz 92(r31): linked channels, the other path
    *linked_out = true;
    return false;
  }
  // the clear after each channel (memset, sub_828209C0, of 1024 bytes at the input) writes exactly [in, in + 1024) only
  // from a 128-byte aligned start: whole dcbzl lines. Else its head and tail stores step by a stride it loads from a
  // game global (0x838F2DC0), which this does not model: such calls are left to the loop as it is.
  if (p6 & 127u) {
    *refused_out = true;
    return false;
  }
  const uint32_t in_desc = REX_LOAD_U32(bufs + 28), out_desc = REX_LOAD_U32(bufs + 32);
  const uint32_t in_stride = REX_LOAD_U16(in_desc + 14), in_data = REX_LOAD_U32(in_desc + 4);
  const uint32_t out_stride = REX_LOAD_U16(out_desc + 14), out_data = REX_LOAD_U32(out_desc + 4);
  uint32_t in[kMaxChannels], out[kMaxChannels];
  for (uint32_t c = 0; c < n; ++c) {
    // the loop's own arithmetic (32-bit: mullw, rlwinm 2, add)
    out[c] = uint32_t(uint32_t(out_stride * c) << 2) + out_data;
    in[c] = p6 ? uint32_t(c << 10) + p6 : uint32_t(uint32_t(in_stride * c) << 2) + in_data;
  }
  // what the loop reads and must not change before it reads it
  const Range fixed[] = {
      {voice, uint64_t(voice) + 96},                      // the voice's fields (+0 the states, +64/+72 the threshold)
      {uint64_t(bufs) + 28, uint64_t(bufs) + 36},         // the two descriptors' addresses
      {uint64_t(in_desc) + 4, uint64_t(in_desc) + 16},    // their data and stride
      {uint64_t(out_desc) + 4, uint64_t(out_desc) + 16},
      {uint64_t(sp) - 4096, uint64_t(sp) + 64},           // the frame (stwu -1488, the saves below it; r5 / r6
                                                          // go to 1524 / 1532 of the new frame: the caller's sp+36/44)
  };
  // what the loop writes besides the buffers (the frame; sub_82F8E5D0's states at voice+32..+63) must not be an input
  for (uint32_t k = 0; k < n; ++k) {
    const Range r_in{in[k], uint64_t(in[k]) + 1024};
    if (Overlap(r_in, fixed[0]) || Overlap(r_in, fixed[4])) {
      *refused_out = true;
      return false;
    }
  }
  for (uint32_t c = 0; c < n; ++c) {
    const Range w_out{out[c] & ~15u, uint64_t(out[c]) + 1040};  // stvx rounds down; sub_82F8E5D0 writes 256 floats
    const Range w_clr{in[c], uint64_t(in[c]) + 1024};           // the clear after the channel (only with r6)
    for (const Range& f : fixed) {
      if (Overlap(w_out, f) || (p6 && Overlap(w_clr, f))) {
        *refused_out = true;
        return false;
      }
    }
    for (uint32_t k = c; k < n; ++k) {
      const Range r_in{in[k], uint64_t(in[k]) + 1024};
      if (Overlap(w_out, r_in) && !(k == c && out[c] == in[c])) {
        *refused_out = true;
        return false;
      }
      if (k > c && p6 && Overlap(w_clr, r_in)) {
        *refused_out = true;
        return false;
      }
    }
  }
  // the constants as HandVoiceDsp has them (lfs: single values in doubles)
  auto lds = [&](uint32_t ea) {
    const uint32_t u = REX_LOAD_U32(ea);
    float f;
    std::memcpy(&f, &u, 4);
    return double(f);
  };
  const double a = lds(0x8248CC3Cu);  // f31: lfs -13252(r6), r6 = 0x82490000
  const double b = lds(0x8248CC38u);  // f30: lfs -13256(r7)
  const double d = lds(0x8248C890u);  // f0: lfs -14192(r15)
  double e[kMaxChannels];
  for (uint32_t c = 0; c < n; ++c) e[c] = lds(voice + 4 * c);  // lfs f13,0(r26)
  Env* env = Buffer();
  for (uint32_t k = 0; k < kSamples; ++k) {
    for (uint32_t c = 0; c < n; ++c) {
      double x = lds(in[c] + 4 * k);
      uint64_t xu;
      std::memcpy(&xu, &x, 8);
      xu &= ~0x8000000000000000ull;  // fabs
      std::memcpy(&x, &xu, 8);
      const double t = double(float(e[c] * d));  // fmuls
      const double p = kEnv ? double(float(x * a + t)) : double(float(std::fma(x, a, t)));  // fmadds (JNX_FMADDS)
      e[c] = kEnv ? double(float(float(p) + float(b))) : double(float(p + b));             // fadds (JNX_FADDS)
      env->e[c][k] = float(e[c]);
    }
  }
#if !defined(__aarch64__)
  TheHarnessCount().taken.fetch_add(1);
#endif
  return true;
}

}  // namespace jnx_lim4
