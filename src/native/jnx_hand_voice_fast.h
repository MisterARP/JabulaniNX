// JabulaniNX (2026-12-23): jnx_hand_mix_voice2, the hand voice DSP's log2 of a vector (vlogefp128, 16 a voice, in
// jnx_hand_mixer.cpp) as JnxLog2f on two lanes at once (NEON doubles), same bits: the same double operations in the
// same order, an fma for each of JnxLog2f's, the same table, the result rounded to a single by the same conversion. A
// vector with any lane off JnxLog2f's main path (zero, negative, subnormal, infinity, NaN, 1.0) takes JnxLog2f lane by
// lane, out of line. Checked against JnxLog2f on every float (2^32) and 200M mixed vectors: no difference.
// (A branchless envelope threshold select was tried too and dropped: GCC turns it back into the branch, and a forced
// select costs more instructions than the branch, well predicted on a slow envelope.)
// jnx_hand_mix_check: each vector also by JnxLog2f, compared (logged by jnx_hand_mix_round2.cpp), JnxLog2f's kept.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

bool JnxHandVoice2On();
bool JnxHandVoice2Check();
void JnxHandVoice2Differs(const float* in, const float* vec, const float* ref);

namespace {

#if defined(__aarch64__)
// a vector with a lane off the main path, out of line (cold: 16 inlined copies of four JnxLog2f would crowd the hot code)
[[gnu::noinline, gnu::cold]] void JnxLog2fLanes(float* out, const float* in) {
  float t[4];
  for (int i = 0; i < 4; ++i) t[i] = JnxLog2f(in[i]);
  for (int i = 0; i < 4; ++i) out[i] = t[i];
}
inline void JnxLog2fVector(float* out, const float* in) {
  const uint32x4_t ix = vreinterpretq_u32_f32(vld1q_f32(in));
  const uint32x4_t special = vorrq_u32(
      vcgeq_u32(vsubq_u32(ix, vdupq_n_u32(0x00800000u)), vdupq_n_u32(0x7F000000u)),
      vceqq_u32(ix, vdupq_n_u32(0x3F800000u)));
  if (vmaxvq_u32(special)) [[unlikely]] {
    JnxLog2fLanes(out, in);
    return;
  }
  const uint32x4_t tmp = vsubq_u32(ix, vdupq_n_u32(0x3F330000u));
  const uint32x4_t idx = vandq_u32(vshrq_n_u32(tmp, 19), vdupq_n_u32(15));
  const uint32x4_t iz = vsubq_u32(ix, vandq_u32(tmp, vdupq_n_u32(0xFF800000u)));
  const int32x4_t k = vshrq_n_s32(vreinterpretq_s32_u32(tmp), 23);
  uint32_t i4[4];
  vst1q_u32(i4, idx);
  const double invc_lo[2] = {__log2f_data.tab[i4[0]].invc, __log2f_data.tab[i4[1]].invc};
  const double invc_hi[2] = {__log2f_data.tab[i4[2]].invc, __log2f_data.tab[i4[3]].invc};
  const double logc_lo[2] = {__log2f_data.tab[i4[0]].logc, __log2f_data.tab[i4[1]].logc};
  const double logc_hi[2] = {__log2f_data.tab[i4[2]].logc, __log2f_data.tab[i4[3]].logc};
  const double* const A = __log2f_data.poly;
  const float32x4_t zf = vreinterpretq_f32_u32(iz);
  const float64x2_t z[2] = {vcvt_f64_f32(vget_low_f32(zf)), vcvt_high_f64_f32(zf)};
  const float64x2_t kd[2] = {vcvtq_f64_s64(vmovl_s32(vget_low_s32(k))),
                                   vcvtq_f64_s64(vmovl_high_s32(k))};
  const float64x2_t invc[2] = {vld1q_f64(invc_lo), vld1q_f64(invc_hi)};
  const float64x2_t logc[2] = {vld1q_f64(logc_lo), vld1q_f64(logc_hi)};
  float32x2_t res[2];
  for (int h = 0; h < 2; ++h) {
    const float64x2_t r = vfmaq_f64(vdupq_n_f64(-1.0), invc[h], z[h]);   // fma(invc, z, -1)
    const float64x2_t y0 = vaddq_f64(kd[h], logc[h]);                           // k + logc
    float64x2_t y = vfmaq_f64(vdupq_n_f64(A[2]), vdupq_n_f64(A[1]), r);  // fma(A1, r, A2)
    const float64x2_t r2 = vmulq_f64(r, r);
    const float64x2_t p = vfmaq_f64(y0, vdupq_n_f64(A[3]), r);            // fma(A3, r, y0)
    y = vfmaq_f64(y, vdupq_n_f64(A[0]), r2);                                    // fma(A0, r2, y)
    res[h] = vcvt_f32_f64(vfmaq_f64(p, r2, y));                                 // float(fma(r2, y, p))
  }
  vst1q_f32(out, vcombine_f32(res[0], res[1]));
}
#endif

#if defined(__aarch64__)
// jnx_hand_mix_check: both ways, compared, the lane-by-lane result kept
[[gnu::noinline, gnu::cold]] void JnxLog2fChecked(float* out, const float* in) {
  float v[4], ref[4], src[4];
  for (int i = 0; i < 4; ++i) src[i] = in[i];
  JnxLog2fVector(v, src);
  for (int i = 0; i < 4; ++i) ref[i] = JnxLog2f(src[i]);
  if (std::memcmp(v, ref, 16)) JnxHandVoice2Differs(src, v, ref);
  for (int i = 0; i < 4; ++i) out[i] = ref[i];
}
#endif
// vlogefp128: out may be in (read whole first)
inline void JnxLog2fV(bool chk, float* out, const float* in) {
#if defined(__aarch64__)
  if (chk) [[unlikely]] {
    JnxLog2fChecked(out, in);
    return;
  }
  JnxLog2fVector(out, in);
#else
  float t[4];
  for (int i = 0; i < 4; ++i) t[i] = log2f(in[i]);
  for (int i = 0; i < 4; ++i) out[i] = t[i];
#endif
}

}  // namespace
