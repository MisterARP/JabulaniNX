// JabulaniNX (2026-12-23): sub_82F8E5D0, a one-pole filter over a voice's 256 samples (in place), as a hand function on
// the caller's registers: the generated statements in the same order (each fmadds / fnmsubs as the recompiler computes
// it: a double std::fma, then rounded to a single and back), with the loop's values in host registers instead of the
// PPCContext (the generated loop stores f0, f11, f12, f13, cr6, r9 and ctr to the context each sample). The registers
// it leaves are the generated code's: r9 (the last sample's address), r10, r11, ctr = 0, f0, f10-f13 and cr6 (its last
// compare). Used inline by the hand voice DSP (jnx_hand_mixer.cpp, jnx_hand_mix_e5d0) and as local_sub_82F8E5D0 on the
// PC harness (jnx_hand_mix_round2.cpp).
#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace jnx_e5d0 {

inline double LoadSingle(uint8_t* base, uint32_t ea) {
  PPCRegister t{};
  t.u32 = REX_LOAD_U32(ea);
  return double(t.f32);
}

// r3: the state (r9 + 8 its word index), r4: the 256 samples, f1-f4: the two coefficient pairs
template <class R, class F, class C>
inline void Run(uint8_t* base, R& r3, R& r4, R& r9, R& r10, R& r11, R& ctr, F& f0, F& f1, F& f2, F& f3, F& f4, F& f10,
                F& f11, F& f12, F& f13, C& cr6) {
  // li r11,256 / addi r10,r9,8 / addi r9,r4,-4 / rlwinm r10,r10,2,0,29 / mtctr r11 / lis r11,-32183
  r10.s64 = r9.s64 + 8;
  r9.s64 = r4.s64 + -4;
  r10.u64 = __builtin_rotateleft64(r10.u32 | (r10.u64 << 32), 2) & 0xFFFFFFFC;
  r11.s64 = -2109145088;
  // lfsx f12,r10,r3 / lfs f10,-13256(r11)
  double y = LoadSingle(base, r10.u32 + r3.u32);
  const double k = LoadSingle(base, r11.u32 + -13256);
  const double a0 = f1.f64, b0 = f2.f64, a1 = f3.f64, b1 = f4.f64;
  uint32_t p = r9.u32;
  double x = 0, prev = y, m = 0;
  // big9 (2026-12-25): the loop carries y from sample to sample, and the pair chosen by x < y sat on that chain (compare,
  // select, fmadds, two conversions, then fnmsubs: ~34 cycles a sample, a third of the voice DSP's samples). Both
  // fmadds results depend on x only, and both fnmsubs on y only: each is computed for both pairs and the result chosen
  // last (compare, fnmsubs, select, conversion on the chain). The same operations on the same values: the same bits.
  for (int i = 0; i < 256; ++i) {
    p += 4;                                  // lfs f11,4(r9) ... stfsu f0,4(r9)
    x = LoadSingle(base, p);
    prev = y;
    const double m0 = double(float(std::fma(b0, x, k)));  // fmadds f13,f13,f11,f10 (either pair)
    const double m1 = double(float(std::fma(b1, x, k)));
    const double t0 = std::fma(a0, prev, -m0), t1 = std::fma(a1, prev, -m1);  // fnmsubs f0,f0,f12,f13 (either pair)
    // fcmpu cr6,f11,f12 / bge cr6: the pair chosen without a branch (the samples decide it: a branch mispredicts)
    y = double(float(-(x < prev ? t0 : t1)));
    PPCRegister t{};
    t.f32 = float(y);
    REX_STORE_U32(p, t.u32);
  }
  m = double(float(std::fma(x < prev ? b0 : b1, x, k)));  // the last sample's f13
  r9.u32 = p;
  // stfsx f0,r10,r3
  {
    PPCRegister t{};
    t.f32 = float(y);
    REX_STORE_U32(r10.u32 + r3.u32, t.u32);
  }
  cr6.compare(x, prev);
  ctr.u64 = 0;
  f0.f64 = y;
  f10.f64 = k;
  f11.f64 = x;
  f12.f64 = y;
  f13.f64 = m;
}

}  // namespace jnx_e5d0
