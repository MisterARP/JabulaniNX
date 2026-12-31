// JabulaniNX (2026-12-22, NRO big6; the owner: the audio "se entrecorta" in every match). The EA mixer's hot functions
// on the RwAudioCore Dac thread, written by hand. Three big5 final sessions settled the cause: the mixer is short of
// CPU (silences 52.8 a second at 1020 MHz against 1.0 at 1785 MHz, the thread at 90 % against 79 %): it needs ~6.7 ms
// for a 5.33 ms block. The localized copies (JNX_NATIVE_AUDIO) keep every vector register in the PPCContext (a store and
// a reload around each instruction) and reload the byte-order mask for each load and store; these keep their values in
// host registers.
//
// Every value is the generated code's own expression, in the same order, so the results are the same bits:
//  - vector float ops (vmaddfp: a multiply, then an add, not fused; vmulfp) as simde's NEON API: NEON on the console,
//    SSE on the PC harness, the same IEEE operations the generated code's simde_mm_* calls make;
//  - scalar ops as the generated code writes them: double(float(a * b)), double(float(std::fma(a, b, c))) (an fma in
//    double, then rounded to float: not a float fma); fnmsubs, double(float(-std::fma(a, b, -c))), as the negation of
//    double(float(std::fma(-a, -b, -c))), the same bits (the sign of zero included);
//  - the flush-to-zero switches where the generated code has them (the Switch build's one float mode leaves them out).
// A guest vector is loaded with each word byte-swapped in place (rev32) instead of lvx128's whole 16-byte reversal: the
// lanes come out in the opposite order, which no function here can see (every operation is lane by lane, and each
// lane is stored back where it was read).
//
// Each has its own switch in the toml (jnx_hand_mix_*, jnx_hand.cpp); off: what ran before (the localized copy or the
// recompiled original). Checked against the originals on the PC harness (tools/native/harness, "abi", the Switch
// build's float mode).

#include "fifadll_pch.h"

#include <cmath>
#include <cstring>
#include <type_traits>

#include <simde/arm/neon/add.h>
#include <simde/arm/neon/dup_n.h>
#include <simde/arm/neon/ld1.h>
#include <simde/arm/neon/mul.h>
#include <simde/arm/neon/reinterpret.h>
#include <simde/arm/neon/rev32.h>
#include <simde/arm/neon/st1.h>

#include "native/jnx_native_prelude.h"
#include "native/jnx_mix_census.h"  // build N: toml jnx_mix_census, read-only

#ifndef JNX_HAND_NAME
#define JNX_HAND_NAME(name) jnxh_##name
#endif
// What runs in the cases left to the earlier code: the localized copy in the game, the original on the PC harness.
#ifndef JNX_HAND_FALLBACK
#define JNX_HAND_FALLBACK(name) jnxn_##name
#endif
#define JNX_MIX_DECLARE(name) DECLARE_REX_FUNC(name)
JNX_MIX_DECLARE(JNX_HAND_FALLBACK(sub_82F95048));
JNX_MIX_DECLARE(JNX_HAND_FALLBACK(sub_82F8E760));
JNX_MIX_DECLARE(JNX_HAND_FALLBACK(sub_82F941E8));
DECLARE_REX_FUNC(sub_82F941E8);

namespace {

// lis rX,hi + a 16-bit signed offset: the guest address of a constant, as the generated code builds it
constexpr uint32_t Lis(int32_t hi, int32_t lo) { return uint32_t(hi) * 65536u + uint32_t(lo); }

// a guest vector, each word byte-swapped in place (guest word i in lane i)
inline simde_float32x4_t LoadW(const uint8_t* p) {
  return simde_vreinterpretq_f32_u8(simde_vrev32q_u8(simde_vld1q_u8(p)));
}
inline void StoreW(uint8_t* p, simde_float32x4_t v) {
  simde_vst1q_u8(p, simde_vrev32q_u8(simde_vreinterpretq_u8_f32(v)));
}
// vmaddfp vD,vA,vB,vC as the generated code computes it: vA * vB, then + vC
inline simde_float32x4_t MAdd(simde_float32x4_t a, simde_float32x4_t b, simde_float32x4_t c) {
  return simde_vaddq_f32(simde_vmulq_f32(a, b), c);
}

inline double LoadF(uint8_t* base, uint32_t ea) {
  PPCRegister t{};
  t.u32 = REX_LOAD_U32(ea);
  return double(t.f32);
}
inline float LoadS(uint8_t* base, uint32_t ea) {
  PPCRegister t{};
  t.u32 = REX_LOAD_U32(ea);
  return t.f32;
}
inline void StoreS(uint8_t* base, uint32_t ea, float f) {
  PPCRegister t{};
  t.f32 = f;
  REX_STORE_U32(ea, t.u32);
}

// [a, a + n) stays below 4 GB
inline bool NoWrap(uint32_t a, uint64_t n) { return uint64_t(a) + n <= 0x100000000ull; }
// [a, a + n) and [b, b + m) share no byte (a range that runs past 4 GB counts as sharing)
inline bool Apart(uint32_t a, uint32_t n, uint32_t b, uint32_t m) {
  const uint64_t ae = uint64_t(a) + n, be = uint64_t(b) + m;
  if (ae > 0x100000000ull || be > 0x100000000ull) return false;
  return ae <= b || be <= a;
}

// ---- The biquad (sub_82F941E8's loop, loc_82F94264) ----
inline double Rnd(double a) { return double(float(a)); }  // the generated code's float rounding, frsp's work

constexpr uint32_t kBiquadF9 = Lis(-32183, -13256);  // lis r9,-32183; lfs f9,-13256(r9)

// sub_82F941E8's own path applies (n a non-zero multiple of 8, the input not running to 4 GB)
inline bool BiquadPath(uint32_t in, uint32_t n) {
  return n != 0 && (n & 7) == 0 && uint64_t(in) + uint64_t(n) * 4 <= 0xFFFFFFFFull;
}

// one channel's addresses: its state (16 bytes), its input and output (n floats each)
struct Ch {
  uint32_t st, in, out;
};

// The feed-forward half of one block of 8 samples, x[0..7], for one channel: the generated code's statements in its
// order, each value named after its register; the state f7 / f4 (the last two inputs) moved on. ff: what the feedback
// starts each output from, in the order it takes them (f5 f1 f2 f31 f30 f29 f8 f28 after the adds of f9).
inline void FeedForward(double& f7, double& f4, const double* x, double f12, double f11, double f10, double f9,
                        double* ff) {
  const double x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3], x4 = x[4], x5 = x[5], x6 = x[6], x7 = x[7];
  double a1 = Rnd(x0 * f12);
  double a26 = Rnd(x2 * f11);
  double a30 = Rnd(x1 * f12);
  double a22 = Rnd(x4 * f11);
  const double a20 = Rnd(x6 * f11);
  double a28 = Rnd(x1 * f11);
  double a24 = Rnd(x3 * f11);
  const double a21 = Rnd(x5 * f11);
  a1 = Rnd(std::fma(f4, f10, a1));
  double a31 = Rnd(std::fma(x1, f10, a26));
  a30 = Rnd(std::fma(x0, f11, a30));
  a26 = Rnd(std::fma(x3, f10, a22));
  a22 = Rnd(std::fma(x5, f10, a20));
  double a2 = Rnd(std::fma(x0, f10, a28));
  a28 = Rnd(std::fma(x2, f10, a24));
  a24 = Rnd(std::fma(x4, f10, a21));
  f4 = x6;
  a1 = Rnd(std::fma(f7, f11, a1));
  a31 = Rnd(std::fma(x3, f12, a31));
  a30 = Rnd(std::fma(f7, f10, a30));
  f7 = x7;
  const double a27 = Rnd(std::fma(x7, f12, a22));
  a2 = Rnd(std::fma(x2, f12, a2));
  const double a29 = Rnd(std::fma(x4, f12, a28));
  a28 = Rnd(std::fma(x5, f12, a26));
  const double a8 = Rnd(std::fma(x6, f12, a24));
  ff[0] = Rnd(a1 + f9);   // f5
  ff[3] = Rnd(a31 + f9);  // f31
  ff[1] = Rnd(a30 + f9);  // f1
  ff[2] = Rnd(a2 + f9);   // f2
  ff[4] = Rnd(a29 + f9);  // f30
  ff[5] = Rnd(a28 + f9);  // f29
  ff[6] = Rnd(a8 + f9);   // f8
  ff[7] = Rnd(a27 + f9);  // f28
}

// K biquad chains (channels, or the stages of a cascade), each its own state and coefficients, run a block of 8
// samples at a time in lockstep. The feedback, each output from the previous two (fnmsubs: f = -fma(a, b, -c), rounded
// to float), is a chain of ~38 cycles a sample on a Cortex-A57 (llvm-mca: an fma, then the two conversions of the float
// rounding, each output waiting on the one before; the work itself is a quarter of that): K independent chains, step by
// step, fill each other's waits.
// The chain's values are held negated (the n names): -fma(a, b, -c) rounded is the negation of fma(-a, -b, -c)
// rounded (rounding to nearest is symmetric, and (-a) * (-b) is a * b, sign of zero included), so each step is one
// fma and the two conversions, with no negation waiting between one output and the next.
// C: the coefficient sets, K (each chain its own) or 1 (all chains the same: fewer registers, no spills).
template <int K, int C = K>
struct Chains {
  static_assert(C == K || C == 1, "C: K or 1");
  double f7[K], f4[K], f6n[K], f3n[K];          // the state: at r3 +0 +4, +8 and +12 negated
  double f0n_[C], f13n_[C], f12_[C], f11_[C], f10_[C];  // the coefficients: at r6 +0 +4 negated, +8 +12 +16
  double f9;                                     // the constant
  void Load(uint8_t* base, int k, uint32_t st, uint32_t co) {
    f7[k] = LoadF(base, st);
    f4[k] = LoadF(base, st + 4);
    f6n[k] = -LoadF(base, st + 8);
    f3n[k] = -LoadF(base, st + 12);
    if (k >= C) return;
    f0n_[k] = -LoadF(base, co);
    f13n_[k] = -LoadF(base, co + 4);
    f12_[k] = LoadF(base, co + 8);
    f11_[k] = LoadF(base, co + 12);
    f10_[k] = LoadF(base, co + 16);
  }
  void Store(uint8_t* base, int k, uint32_t st) const {
    StoreS(base, st, float(f7[k]));
    StoreS(base, st + 4, float(f4[k]));
    StoreS(base, st + 8, float(-f6n[k]));
    StoreS(base, st + 12, float(-f3n[k]));
  }
  // one block: x[k] the 8 inputs of chain k; out(k, i, v) takes chain k's output i (a float's value) as soon as it
  // is made (all inputs are in ff by then: an output written over its own chain's input changes nothing)
  template <class Out>
  void Block(const double (*x)[8], Out&& out) {
#define JNX_CO(name, k) name##_[C == 1 ? 0 : (k)]
    double ff[K][8], y5n[K], a8n[K];
    for (int k = 0; k < K; ++k) FeedForward(f7[k], f4[k], x[k], JNX_CO(f12, k), JNX_CO(f11, k), JNX_CO(f10, k), f9, ff[k]);
    // the generated code's steps: f5 = fnmsubs(f6, f0, f5), f5 = fnmsubs(f3, f13, f5) -> output 0, and so on
    for (int k = 0; k < K; ++k) y5n[k] = Rnd(std::fma(f6n[k], JNX_CO(f0n, k), -ff[k][0]));
    for (int k = 0; k < K; ++k) out(k, 0, -(y5n[k] = Rnd(std::fma(f3n[k], JNX_CO(f13n, k), y5n[k]))));
    for (int k = 0; k < K; ++k) f3n[k] = Rnd(std::fma(y5n[k], JNX_CO(f0n, k), -ff[k][1]));
    for (int k = 0; k < K; ++k) out(k, 1, -(f6n[k] = Rnd(std::fma(f6n[k], JNX_CO(f13n, k), f3n[k]))));
    for (int k = 0; k < K; ++k) f3n[k] = Rnd(std::fma(f6n[k], JNX_CO(f0n, k), -ff[k][2]));
    for (int k = 0; k < K; ++k) out(k, 2, -(y5n[k] = Rnd(std::fma(y5n[k], JNX_CO(f13n, k), f3n[k]))));
    for (int k = 0; k < K; ++k) f3n[k] = Rnd(std::fma(y5n[k], JNX_CO(f0n, k), -ff[k][3]));
    for (int k = 0; k < K; ++k) out(k, 3, -(f6n[k] = Rnd(std::fma(f6n[k], JNX_CO(f13n, k), f3n[k]))));
    for (int k = 0; k < K; ++k) f3n[k] = Rnd(std::fma(f6n[k], JNX_CO(f0n, k), -ff[k][4]));
    for (int k = 0; k < K; ++k) out(k, 4, -(y5n[k] = Rnd(std::fma(y5n[k], JNX_CO(f13n, k), f3n[k]))));
    for (int k = 0; k < K; ++k) f3n[k] = Rnd(std::fma(y5n[k], JNX_CO(f0n, k), -ff[k][5]));
    for (int k = 0; k < K; ++k) out(k, 5, -(f6n[k] = Rnd(std::fma(f6n[k], JNX_CO(f13n, k), f3n[k]))));
    for (int k = 0; k < K; ++k) a8n[k] = Rnd(std::fma(f6n[k], JNX_CO(f0n, k), -ff[k][6]));
    for (int k = 0; k < K; ++k) out(k, 6, -(a8n[k] = Rnd(std::fma(y5n[k], JNX_CO(f13n, k), a8n[k]))));
    for (int k = 0; k < K; ++k) y5n[k] = Rnd(std::fma(a8n[k], JNX_CO(f0n, k), -ff[k][7]));
    for (int k = 0; k < K; ++k) f3n[k] = a8n[k];
    for (int k = 0; k < K; ++k) out(k, 7, -(f6n[k] = Rnd(std::fma(f6n[k], JNX_CO(f13n, k), y5n[k]))));
  }
#undef JNX_CO
};

inline void LoadBlock(uint8_t* base, uint32_t ea, double* x) {
  for (int i = 0; i < 8; ++i) x[i] = LoadF(base, ea + 4 * i);
}
inline void StoreBlock(uint8_t* base, uint32_t ea, const double* y) {
  for (int i = 0; i < 8; ++i) StoreS(base, ea + 4 * i, float(y[i]));
}

// K channels with the same coefficients (K = 1: sub_82F941E8 itself), n samples. Each channel's loads, stores and
// values are the ones it makes alone (the caller has checked, for K > 1, that no channel writes what another reads or
// writes): all of a block's inputs before its outputs, as the generated code.
template <int K>
__attribute__((noinline)) void BiquadK(uint8_t* base, const Ch* c, uint32_t co, uint32_t n) {
  Chains<K, 1> q;
  for (int k = 0; k < K; ++k) q.Load(base, k, c[k].st, co);
  q.f9 = LoadF(base, kBiquadF9);
  for (uint32_t off = 0, end = n * 4; off < end; off += 32) {
    double x[K][8];
    for (int k = 0; k < K; ++k) LoadBlock(base, c[k].in + off, x[k]);
    q.Block(x, [&](int k, int i, double v) { StoreS(base, c[k].out + off + 4 * i, float(v)); });
  }
  for (int k = 0; k < K; ++k) q.Store(base, k, c[k].st);
}

// No channel of c[0..k) writes (its state, its samples) what another reads or writes, the coefficients, the constant
// the two buffer descriptors' fields the channels' addresses come from, or the channel count's byte (countEa, 0: none),
// all read before any channel of the group runs.
bool Independent(const Ch* c, int k, uint32_t bytes, uint32_t co, uint32_t inDesc, uint32_t outDesc, uint32_t countEa) {
  for (int i = 0; i < k; ++i) {
    const uint32_t w[2][2] = {{c[i].st, 16}, {c[i].out, bytes}};
    for (const auto& r : w) {
      if (!Apart(r[0], r[1], co, 20) || !Apart(r[0], r[1], kBiquadF9, 4) || !Apart(r[0], r[1], inDesc + 4, 12) ||
          !Apart(r[0], r[1], outDesc + 4, 12) || (countEa && !Apart(r[0], r[1], countEa, 1)))
        return false;
      for (int j = 0; j < k; ++j) {
        if (j == i) continue;
        if (!Apart(r[0], r[1], c[j].st, 16) || !Apart(r[0], r[1], c[j].in, bytes) ||
            !Apart(r[0], r[1], c[j].out, bytes))
          return false;
      }
    }
  }
  return true;
}

}  // namespace

// sub_82F95048(r3 dst, r4 src, r6 n, f1 gain): dst[i] += src[i] * gain, n floats. The mixer's "voice into the bus".
//  - Vector path (r3 and r4 128-byte aligned, n a multiple of 64): the gain rounded to a float with flush-to-zero off
//    (stfs), then, with it on, 32 floats a pass: the 8 source vectors and the 8 destination vectors loaded, each
//    vmaddfp v0 * src + dst, the 8 stored. The original's order of loads and stores within a pass, so a source over
//    the destination gives the same bytes too.
//  - Otherwise the scalar loop (flush off): fmadds as the generated code computes it.
//  - n == 0 on the vector path: the original runs its loop round the whole 4 GB (it compares for equality): left to
//    the earlier code, whatever it does.
// Registers: r3 is 16 after the vector path (li r3,16) and unchanged after the scalar one; the callee-saved ones
// untouched; the other volatile ones are not read by the callers.
extern "C" REX_FUNC(JNX_HAND_NAME(sub_82F95048)) {
  const uint32_t dst = ctx.r3.u32, src = ctx.r4.u32, n = ctx.r6.u32;
  if (jnx::census::On()) [[unlikely]]  // every call; sub_82F96188's are told by their return address
    jnx::census::BusAdd(base, uint32_t(ctx.lr), ctx.r30.u32, ctx.r31.u32, dst, src, n);
  if (((dst | src) & 0x7F) == 0 && (n & 0x3F) == 0) {
    if (n == 0 || !NoWrap(dst, uint64_t(n) * 4) || !NoWrap(src, uint64_t(n) * 4)) {
      JNX_HAND_FALLBACK(sub_82F95048)(ctx, base);
      return;
    }
    ctx.fpscr.disableFlushMode();
    const float g = float(ctx.f1.f64);  // stfs f1 (x4), lvx128 v0
    ctx.fpscr.enableFlushMode();
    const simde_float32x4_t gain = simde_vdupq_n_f32(g);  int JnxMixZeroMode(); bool JnxMixZeroGain(uint8_t*, uint32_t, uint32_t, uint32_t, float, int); static const int jnx_zero = JnxMixZeroMode(); if (jnx_zero && JnxMixZeroGain(base, dst, src, n, g, jnx_zero)) [[unlikely]] { ctx.r3.s64 = 16; return; }  // JabulaniNX: jnx_mix_zero_gain (jnx_mix_zero.cpp)
    uint8_t* d = base + dst;
    const uint8_t* s = base + src;
    for (uint32_t pass = n / 32; pass; --pass, d += 128, s += 128) {
      simde_float32x4_t sv[8], dv[8];
      for (int i = 0; i < 8; ++i) sv[i] = LoadW(s + 16 * i);
      for (int i = 0; i < 8; ++i) dv[i] = LoadW(d + 16 * i);
      for (int i = 0; i < 8; ++i) StoreW(d + 16 * i, MAdd(gain, sv[i], dv[i]));
    }
    ctx.r3.s64 = 16;
    return;
  }
  // the scalar loop: ctr = ((end - dst - 1) >> 2) + 1 floats, end = dst + 4n (32-bit), none when dst >= end
  const uint32_t end = dst + ((n << 2) & 0xFFFFFFFCu);
  if (dst >= end) return;
  const uint32_t count = ((end - dst - 1u) >> 2) + 1u;
  const uint32_t delta = src - dst;
  ctx.fpscr.disableFlushMode();
  const double gain = ctx.f1.f64;
  uint32_t p = dst;
  for (uint32_t i = 0; i < count; ++i, p += 4) {
    const double a = LoadF(base, p), b = LoadF(base, p + delta);
    StoreS(base, p, float(std::fma(b, gain, a)));
  }
}

// sub_82F8E760(r3 dst, r4 src, r7 n, f1 gain, f2 step): dst = src * a gain ramp, n floats. The first 64 floats with a
// gain that moves from f1 towards f1 + f2 (the per-lane offsets are game constants), the rest with f1 + f2 * k (k a
// game constant). The generated code's scalar set-up (flush off), then its two loops (flush on):
//  - the ramp: two passes of 32 floats; each pass the 8 source vectors loaded, the 8 gains made from v0 (v0 first, then
//    v0 + step * a constant each), v0 moved on, dcbzl, the 8 products stored;
//  - the rest: (n * 4 & ~15) - 256 bytes, 128 a pass, each source vector times the one gain.
// Left to the earlier code: a destination not 128-byte aligned (dcbzl would clear bytes the stores do not cover), a
// source not 16-byte aligned (lvx128 rounds its address down), and a length with which the second loop, which compares
// for equality, would not end at its first match.
extern "C" REX_FUNC(JNX_HAND_NAME(sub_82F8E760)) {
  const uint32_t dst = ctx.r3.u32, src = ctx.r4.u32;
  const uint32_t span = (ctx.r7.u32 << 2) & 0xFFFFFFF0u;  // rlwinm r9,r7,2,0,27
  if ((dst & 127) || (src & 15) || span <= 256 || ((span - 256) & 127) || !NoWrap(dst, span) || !NoWrap(src, span)) {
    JNX_HAND_FALLBACK(sub_82F8E760)(ctx, base);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const double f1 = ctx.f1.f64, f2 = ctx.f2.f64;
  const double k0 = LoadF(base, Lis(-32207, 17676)), k1 = LoadF(base, Lis(-32183, -14240));
  const double f11 = double(float(f2 * k0));               // fmuls f11,f2,f0
  const double f12 = double(float(std::fma(f2, k1, f1)));  // fmadds f12,f2,f13,f1
  const double e1 = double(float(f1 + f2));                // fadds f0,f1,f2
  const double k2 = LoadF(base, Lis(-32195, -27436)), k3 = LoadF(base, Lis(-32206, -23668));
  const double e2 = double(float(std::fma(f2, k2, f1)));  // fmadds f0,f2,f0,f1
  const double e3 = double(float(std::fma(f2, k3, f1)));  // fmadds f13,f2,f13,f1
  // the stack vectors (stfs, then lvx128): v13 the step four times, v0 = {f1, e1, e2, e3}
  const float v0w[4] = {float(f1), float(e1), float(e2), float(e3)};
  const simde_float32x4_t v13 = simde_vdupq_n_f32(float(f11));
  simde_float32x4_t v0 = simde_vld1q_f32(v0w);
  const simde_float32x4_t v28 = LoadW(base + Lis(-32183, -12960)), v29 = LoadW(base + Lis(-32183, -12976)),
                          v3 = LoadW(base + Lis(-32183, -12992)), v30 = LoadW(base + Lis(-32183, -13008)),
                          v31 = LoadW(base + Lis(-32183, -13024)), v1 = LoadW(base + Lis(-32183, -13040)),
                          v4 = LoadW(base + Lis(-32206, 23376)), v2 = LoadW(base + Lis(-32183, -13056));
  ctx.fpscr.enableFlushMode();
  uint8_t* d = base + dst;
  const uint8_t* s = base + src;
  for (int pass = 0; pass < 2; ++pass, d += 128, s += 128) {
    simde_float32x4_t x[8];
    for (int i = 0; i < 8; ++i) x[i] = LoadW(s + 16 * i);
    const simde_float32x4_t v12 = MAdd(v28, v13, v0);
    const simde_float32x4_t v11 = MAdd(v4, v13, v0);
    const simde_float32x4_t v55 = v0;
    const simde_float32x4_t v10 = MAdd(v3, v13, v0);
    const simde_float32x4_t v9 = MAdd(v2, v13, v0);
    const simde_float32x4_t v8 = MAdd(v1, v13, v0);
    const simde_float32x4_t v7 = MAdd(v31, v13, v0);
    const simde_float32x4_t v6 = MAdd(v30, v13, v0);
    const simde_float32x4_t v5 = MAdd(v29, v13, v0);
    v0 = v12;
    // dcbzl r0,r10: the 128 bytes the eight stores then cover (the destination is 128-byte aligned)
    StoreW(d + 0, simde_vmulq_f32(v55, x[0]));
    StoreW(d + 16, simde_vmulq_f32(v11, x[1]));
    StoreW(d + 32, simde_vmulq_f32(v10, x[2]));
    StoreW(d + 48, simde_vmulq_f32(v9, x[3]));
    StoreW(d + 64, simde_vmulq_f32(v8, x[4]));
    StoreW(d + 80, simde_vmulq_f32(v7, x[5]));
    StoreW(d + 96, simde_vmulq_f32(v6, x[6]));
    StoreW(d + 112, simde_vmulq_f32(v5, x[7]));
  }
  ctx.fpscr.disableFlushModeUnconditional();
  const simde_float32x4_t v63 = simde_vdupq_n_f32(float(f12));  // stfs f12 (x4), lvx128 v63
  ctx.fpscr.enableFlushMode();
  for (uint32_t pass = (span - 256) / 128; pass; --pass, d += 128, s += 128) {
    simde_float32x4_t x[8];
    for (int i = 0; i < 8; ++i) x[i] = LoadW(s + 16 * i);
    for (int i = 0; i < 8; ++i) StoreW(d + 16 * i, simde_vmulq_f32(v63, x[i]));
  }
  ctx.r3.s64 = 16;
}

// sub_82F941E8(r3 state, r4 out, r5 in, r6 coefficients, r7 n): one channel through a biquad, n samples, 8 at a time.
// Its values in host registers instead of the localized copy's locals and loads, the same statements (BiquadK above).
// n not a non-zero multiple of 8: the original calls sub_82F94148 (the general case): left to the earlier code.
// Registers: r3 unchanged, as the original leaves it; f14-f31 untouched (the original saves and restores f20-f31).
extern "C" REX_FUNC(JNX_HAND_NAME(sub_82F941E8)) {
  const uint32_t n = ctx.r7.u32;
  if (jnx::census::On()) [[unlikely]] {
    const jnx::census::Chan c1 = {ctx.r3.u32, ctx.r5.u32, ctx.r4.u32};
    jnx::census::Biquad(jnx::census::kBiquad1, &c1, 1, n, ctx.r6.u32);
  }
  if (!BiquadPath(ctx.r5.u32, n)) {
    JNX_HAND_FALLBACK(sub_82F941E8)(ctx, base);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const Ch one = {ctx.r3.u32, ctx.r5.u32, ctx.r4.u32};
  BiquadK<1>(base, &one, ctx.r6.u32, n);
}

namespace jnx::mix {
// The game's loop "every channel of a buffer through one biquad" (sub_82FA3880's, and the same loop inside six other
// mixer functions): for c = 0 while c < the count (fixedCount, or the byte at countEa read again after each channel),
// sub_82F941E8 with state states + 16 * c, coefficients co, n samples, the input and output at the descriptors'
// data + ((stride * c) << 2) (inDesc / outDesc: +4 the data pointer, +14 the stride in floats, read for each channel).
// Four channels at once where they can go, else two, else one through sub_82F941E8 as the loop calls it (lr: the
// loop's return address, put back after). A group is taken only where no channel writes what another reads or writes
// (states, samples, the coefficients, the descriptors, the count, the constant): then the order between them is unseen,
// and each channel's values are the ones it gets alone. Returns the channel count the loop ended at; r3 is left as the
// loop leaves it (the last channel's state; untouched with no channel).
// build N census (jnx_mix_census.h): one biquad group as the census sees it
inline void CensusGroup(jnx::census::BiquadKind kind, const Ch* g, uint32_t k, uint32_t n, uint32_t co) {
  jnx::census::Chan c[4];
  for (uint32_t i = 0; i < k; ++i) c[i] = {g[i].st, g[i].in, g[i].out};
  jnx::census::Biquad(kind, c, k, n, co);
}
uint32_t BiquadChannels(PPCContext& ctx, uint8_t* base, uint32_t inDesc, uint32_t outDesc, uint32_t countEa,
                        uint32_t fixedCount, uint32_t states, uint32_t co, uint32_t n, uint32_t retLr) {
  auto count = [&]() -> uint32_t { return countEa ? uint32_t(REX_LOAD_U8(countEa)) : fixedCount; };
  // the generated code's addresses: data + ((stride * c) << 2), the product 32-bit
  auto chIn = [&](uint32_t c) -> uint32_t {
    return REX_LOAD_U32(inDesc + 4) + ((uint32_t(REX_LOAD_U16(inDesc + 14)) * c) << 2);
  };
  auto chOut = [&](uint32_t c) -> uint32_t {
    return REX_LOAD_U32(outDesc + 4) + ((uint32_t(REX_LOAD_U16(outDesc + 14)) * c) << 2);
  };
  const uint64_t lr = ctx.lr;
  const uint32_t bytes = n * 4;
  uint32_t c = 0;
  for (uint32_t total = count(); c < total; total = count()) {
    if (n < 0x10000000u) {
      Ch g[4];
      uint32_t k = 0;
      while (k < 4 && c + k < total) {
        g[k] = {states + 16 * (c + k), chIn(c + k), chOut(c + k)};
        if (!BiquadPath(g[k].in, n)) break;
        ++k;
      }
      if (k == 4 && Independent(g, 4, bytes, co, inDesc, outDesc, countEa)) {
        if (jnx::census::On()) [[unlikely]] CensusGroup(jnx::census::kBiquad4, g, 4, n, co);
        ctx.fpscr.disableFlushMode();
        BiquadK<4>(base, g, co, n);
        ctx.r3.u64 = g[3].st;  // sub_82F941E8 leaves r3 as it found it
        c += 4;
        continue;
      }
      if (k >= 2 && Independent(g, 2, bytes, co, inDesc, outDesc, countEa)) {
        if (jnx::census::On()) [[unlikely]] CensusGroup(jnx::census::kBiquad2, g, 2, n, co);
        ctx.fpscr.disableFlushMode();
        BiquadK<2>(base, g, co, n);
        ctx.r3.u64 = g[1].st;
        c += 2;
        continue;
      }
    }
    ctx.r3.u64 = states + 16 * c;
    ctx.r4.u64 = chOut(c);
    ctx.r5.u64 = chIn(c);
    ctx.r6.u64 = co;
    ctx.r7.u64 = n;
    ctx.lr = retLr;
    sub_82F941E8(ctx, base);
    ctx.lr = lr;
    ++c;
  }
  return c;
}

// sub_82FA90E8's four biquad calls, back to back (n samples, states at states +0 +16 +32 +48, coefficients at co +0 +20
// +40 +60, in order): A in -> b1, B b1 -> b2, C in -> b1, D b1 -> b3. So two cascades over one input: b2 = B(A(in)),
// b1 = C(in) (C writes over A's output), b3 = D(C(in)). Where no buffer, state, coefficient or the constant written by
// one stage is read or written by another (in apart from b1 b2 b3, the three apart from each other, the states from
// all of them), the stages run together, block by block: A and C on block j while B and D take block j - 1 (four
// independent chains, as BiquadK), A's output kept in registers, and each memory result the one the four calls leave.
// Else the four calls as the original makes them. Registers: as after the fourth call (r3 the last state, r4 b3, r5 b1,
// r6 its coefficients, r7 n), lr as it came.
void BiquadCascade(PPCContext& ctx, uint8_t* base, uint32_t states, uint32_t in, uint32_t b1, uint32_t b2, uint32_t b3,
                   uint32_t co, uint32_t n) {
  if (jnx::census::On()) [[unlikely]] jnx::census::Biquad(jnx::census::kBiquadCascade, nullptr, 0, n, co);
  const uint32_t bytes = n * 4;
  const uint32_t st[4] = {states, states + 16, states + 32, states + 48};
  const uint32_t cs[4] = {co, co + 20, co + 40, co + 60};
  bool fast = BiquadPath(in, n) && BiquadPath(b1, n) && Apart(in, bytes, b1, bytes) && Apart(in, bytes, b2, bytes) &&
              Apart(in, bytes, b3, bytes) && Apart(b1, bytes, b2, bytes) && Apart(b1, bytes, b3, bytes) &&
              Apart(b2, bytes, b3, bytes) && Apart(states, 64, co, 80) && Apart(states, 64, kBiquadF9, 4);
  for (uint32_t b : {b1, b2, b3})
    fast = fast && Apart(b, bytes, states, 64) && Apart(b, bytes, co, 80) && Apart(b, bytes, kBiquadF9, 4);
  if (!fast) {
    const uint64_t lr = ctx.lr;
    const uint32_t ins[4] = {in, b1, in, b1}, outs[4] = {b1, b2, b1, b3};
    const uint32_t rets[4] = {0x82FA91E8, 0x82FA9204, 0x82FA9220, 0x82FA923C};
    for (int i = 0; i < 4; ++i) {
      ctx.r3.u64 = st[i];
      ctx.r4.u64 = outs[i];
      ctx.r5.u64 = ins[i];
      ctx.r6.u64 = cs[i];
      ctx.r7.u64 = n;
      ctx.lr = rets[i];
      sub_82F941E8(ctx, base);
    }
    ctx.lr = lr;
    return;
  }
  ctx.fpscr.disableFlushMode();
  // the chains: 0 A, 1 C (block j), 2 B, 3 D (block j - 1)
  Chains<4> q;
  const int stage[4] = {0, 2, 1, 3};
  for (int k = 0; k < 4; ++k) q.Load(base, k, st[stage[k]], cs[stage[k]]);
  q.f9 = LoadF(base, kBiquadF9);
  auto save = [&](int k, double* v) { v[0] = q.f7[k]; v[1] = q.f4[k]; v[2] = q.f6n[k]; v[3] = q.f3n[k]; };
  auto restore = [&](int k, const double* v) { q.f7[k] = v[0]; q.f4[k] = v[1]; q.f6n[k] = v[2]; q.f3n[k] = v[3]; };
  const uint32_t blocks = n / 8;
  double x[4][8] = {};  // A and C: block j of the input; B and D: A's and C's outputs of block j - 1
  // step j: A and C on block j where first, B and D on block j - 1 where second; a stage with no block runs on
  // zeros, its state put back after (its outputs unused). The first and last steps apart: the loop has no tests.
  auto step = [&](uint32_t j, auto firstC, auto secondC) {
    constexpr bool first = decltype(firstC)::value, second = decltype(secondC)::value;
    if (first) {
      LoadBlock(base, in + 32 * j, x[0]);
      for (int i = 0; i < 8; ++i) x[1][i] = x[0][i];
    }
    double keep[2][4];
    if (!first) { save(0, keep[0]); save(1, keep[1]); }
    if (!second) { save(2, keep[0]); save(3, keep[1]); }
    double a[8], c[8];
    q.Block(x, [&](int k, int i, double v) {
      if (k == 0) a[i] = v;  // A's output: never seen in memory (C writes over it), B's next input
      if (k == 1) { c[i] = v; if (first) StoreS(base, b1 + 32 * j + 4 * i, float(v)); }
      if (k == 2 && second) StoreS(base, b2 + 32 * (j - 1) + 4 * i, float(v));
      if (k == 3 && second) StoreS(base, b3 + 32 * (j - 1) + 4 * i, float(v));
    });
    if (!first) { restore(0, keep[0]); restore(1, keep[1]); }
    if (!second) { restore(2, keep[0]); restore(3, keep[1]); }
    for (int i = 0; i < 8; ++i) { x[2][i] = a[i]; x[3][i] = c[i]; }
  };
  using T = std::true_type;
  using F = std::false_type;
  step(0, T{}, F{});
  for (uint32_t j = 1; j < blocks; ++j) step(j, T{}, T{});
  for (int i = 0; i < 8; ++i) { x[0][i] = 0; x[1][i] = 0; }
  step(blocks, F{}, T{});
  for (int k = 0; k < 4; ++k) q.Store(base, k, st[stage[k]]);
  ctx.r3.u64 = st[3];
  ctx.r4.u64 = b3;
  ctx.r5.u64 = b1;
  ctx.r6.u64 = cs[3];
  ctx.r7.u64 = n;
}
}  // namespace jnx::mix

// sub_82FA3880(r3 filter, r4 channels, r5 states, r6 coefficients, r7 n): every channel of a buffer through one
// biquad (jnx::mix::BiquadChannels: the input and output buffers' descriptors at r3+28 and r3+32, the count fixed),
// then the two buffers swapped (ping-pong). Registers: r3 as the original leaves it (the last channel's state, or the
// filter with no channel); the callee-saved ones untouched (the original saves and restores r24-r31), lr as it came.
extern "C" REX_FUNC(JNX_HAND_NAME(sub_82FA3880)) {
  const uint32_t filter = ctx.r3.u32;
  jnx::mix::BiquadChannels(ctx, base, REX_LOAD_U32(filter + 28), REX_LOAD_U32(filter + 32), 0, ctx.r4.u32, ctx.r5.u32,
                           ctx.r6.u32, ctx.r7.u32, 0x82FA38EC);
  // the two buffers swapped
  const uint32_t a = REX_LOAD_U32(filter + 32), b = REX_LOAD_U32(filter + 28);
  REX_STORE_U32(filter + 28, a);
  REX_STORE_U32(filter + 32, b);
}
