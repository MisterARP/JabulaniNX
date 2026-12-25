// JabulaniNX (2026-12-18): the vector operations of the hand-written game functions (jnx_hand_*.cpp), each one the
// exact expression the recompiler emits for its guest instruction (the generated code, generated/fifadll), on C++
// values instead of the PPCContext's registers. A hand-written function computes every value the same way as the
// recompiled original; it only keeps them in host registers, leaves out the guest's register bookkeeping (condition
// registers, the count register, the saves and restores of the frame) and reads its constants once.
//
// A value is a vector register in the recompiler's layout: four 32-bit lanes, the guest's element 0 in lane 3.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace jnx::hand {

union VR {
  simde__m128i i;
  simde__m128 f;
  uint16_t u16[8];
  int16_t s16[8];
  uint32_t u32[4];
  float f32[4];
};

inline VR I(simde__m128i v) {
  VR r;
  r.i = v;
  return r;
}
inline VR Fv(simde__m128 v) {
  VR r;
  r.f = v;
  return r;
}

// lvx128 / stvx128: an aligned vector, byte-reversed (guest memory is big-endian)
inline VR Lvx(uint8_t* base, uint32_t ea) {
  return I(simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)REX_RAW_ADDR(ea & ~0xFu)),
                                 simde_mm_load_si128((simde__m128i*)VectorMaskL)));
}
inline void Stvx(uint8_t* base, uint32_t ea, VR v) {
  simde_mm_store_si128((simde__m128i*)REX_RAW_ADDR(ea & ~0xFu),
                       simde_mm_shuffle_epi8(v.i, simde_mm_load_si128((simde__m128i*)VectorMaskL)));
}
// lvlx128 / lvrx128
inline VR Lvlx(uint8_t* base, uint32_t ea) {
  return I(simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)REX_RAW_ADDR(ea & ~0xFu)),
                                 simde_mm_load_si128((simde__m128i*)&VectorMaskL[(ea & 0xF) * 16])));
}
inline VR Lvrx(uint8_t* base, uint32_t ea) {
  return I(ea & 0xF ? simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)REX_RAW_ADDR(ea & ~0xFu)),
                                            simde_mm_load_si128((simde__m128i*)&VectorMaskR[(ea & 0xF) * 16]))
                    : simde_mm_setzero_si128());
}
// vsldoi128 vD,vA,vB,n
template <int n>
inline VR Sldoi(VR a, VR b) {
  return I(simde_mm_alignr_epi8(a.i, b.i, 16 - n));
}
inline VR Or(VR a, VR b) { return I(simde_mm_or_si128(a.i, b.i)); }
// vsel vD,vA,vB,vC
inline VR Sel(VR a, VR b, VR mask) {
  return I(simde_mm_or_si128(simde_mm_andnot_si128(mask.i, a.i), simde_mm_and_si128(mask.i, b.i)));
}
// vpermwi128 / vspltw128 (the recompiler's shuffle immediate, given here)
template <int imm>
inline VR Shuf(VR a) {
  return I(simde_mm_shuffle_epi32(a.i, imm));
}
// vrlimi128 (the recompiler's permute and blend immediates)
template <int perm, int blend>
inline VR Rlimi(VR d, VR a) {
  return Fv(simde_mm_blend_ps(d.f, simde_mm_permute_ps(a.f, perm), blend));
}
// vmrglw128 vD,vA,vB
inline VR Mrglw(VR a, VR b) { return I(simde_mm_unpacklo_epi32(b.i, a.i)); }

inline VR Add(VR a, VR b) { return Fv(simde_mm_add_ps(a.f, b.f)); }
inline VR Sub(VR a, VR b) { return Fv(simde_mm_sub_ps(a.f, b.f)); }
inline VR Mul(VR a, VR b) { return Fv(simde_mm_mul_ps(a.f, b.f)); }
// vmaddfp vD,vA,vC,vB (and vmaddcfp128): A*C + B, not fused
inline VR Madd(VR a, VR c, VR b) { return Fv(simde_mm_add_ps(simde_mm_mul_ps(a.f, c.f), b.f)); }
// vnmsubfp vD,vA,vC,vB: -(A*C - B)
inline VR Nmsub(VR a, VR c, VR b) {
  return Fv(simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(a.f, c.f), b.f),
                            simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
}
template <int imm>
inline VR Dp(VR a, VR b) {
  return Fv(simde_mm_dp_ps(a.f, b.f, imm));
}
inline VR Rsqrte(VR a) { return Fv(simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(a.f))); }
// big7 (2026-12-22): Rsqrte of a vector whose four lanes are the same value (Dp<0xFF>'s broadcast sum): one scalar
// square root and divide, then the splat. The same bits as Rsqrte lane for lane (IEEE single sqrt and divide, correctly
// rounded either way; FPCR's flush-to-zero and default-NaN apply to scalar and vector alike), and on the A57 a scalar
// FSQRT / FDIV instead of the 4-lane ones, which take two passes each.
inline VR RsqrteSplat(VR a) {
#if defined(__aarch64__)
  // GCC with -fno-math-errno: one FSQRT S and one FDIV S
  const float s = simde_mm_cvtss_f32(a.f);
  return Fv(simde_mm_set1_ps(1.0f / __builtin_sqrtf(s)));
#else
  const simde__m128 r = simde_mm_div_ss(simde_mm_set_ss(1.0f), simde_mm_sqrt_ss(a.f));
  return Fv(simde_mm_shuffle_ps(r, r, 0));
#endif
}
inline VR CmpGt(VR a, VR b) { return Fv(simde_mm_cmpgt_ps(a.f, b.f)); }
inline VR SplatI(int v) { return I(simde_mm_set1_epi32(v)); }
// vcsxwfp128 vD,vB,0 / 1
inline VR Cvt0(VR a) { return Fv(simde_mm_cvtepi32_ps(a.i)); }
inline VR Cvt1(VR a) {
  return Fv(simde_mm_mul_ps(simde_mm_cvtepi32_ps(a.i), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000)))));
}
// vupkd3d128 vD,vB,20: four half floats to floats
inline uint32_t Half(uint32_t h) {
  uint32_t r = ((h & 0x8000) << 16) | (((h & 0x7C00) + 0x1C000) << 13) | ((h & 0x03FF) << 13);
  if ((h & 0x7C00) == 0) r = (h & 0x8000) << 16;
  return r;
}
inline VR UnpackHalf4(VR a) {
  VR r;
  r.u32[3] = Half(a.u16[3]);
  r.u32[2] = Half(a.u16[2]);
  r.u32[1] = Half(a.u16[1]);
  r.u32[0] = Half(a.u16[0]);
  return r;
}
// lvlx128 vA,p; vsldoi128 vA,vA,vA,8; lvrx128 vB,p+8; vor128 vA,vA,vB: the 16 bytes at an unaligned p, as the game
// reads its packed animation keys
inline VR LoadUnaligned(uint8_t* base, uint32_t p) {
  const VR l = Lvlx(base, p);
  return Or(Sldoi<8>(l, l), Lvrx(base, p + 8));
}

inline uint32_t Lw(uint8_t* base, uint32_t ea) { return REX_LOAD_U32(ea); }
inline float Lfs(uint8_t* base, uint32_t ea) {
  const uint32_t u = REX_LOAD_U32(ea);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
inline void Stfs(uint8_t* base, uint32_t ea, double v) {
  const float f = float(v);
  uint32_t u;
  std::memcpy(&u, &f, 4);
  REX_STORE_U32(ea, u);
}
// rlwinm rD,rS,6,0,25 of a 32-bit value (the index of a 64-byte matrix)
inline uint32_t Mat(uint32_t v) { return v << 6; }

}  // namespace jnx::hand
