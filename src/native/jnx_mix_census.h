// JabulaniNX (2026-12-26, build N): a census of two mixer candidates, to decide whether they are worth a native.
// toml jnx_mix_census (off by default, its own key only, so timing sessions carry no census cost). Read-only.
//  - sub_82F96188's bus adds (its sub_82F95048 calls): how often an entry adds into the same bus as the entry before
//    it (the only case a "keep dst in registers across entries" native helps), and the voice layouts (in > out).
//  - the biquad groups (jnx_hand_mix.cpp): how many run four, two or one channel at once, and after a pair, whether the
//    next biquad work could have joined it (same n, nothing written by one read or written by the other).
// On the PC harness (not aarch64) it compiles to nothing.
#pragma once

#include <cstdint>

namespace jnx::census {

struct Chan {
  uint32_t st, in, out;
};
enum BiquadKind { kBiquad1 = 0, kBiquad2 = 1, kBiquad4 = 2, kBiquadCascade = 3 };

#if defined(__aarch64__)
bool On();
// From the top of the hand sub_82F95048, every call. lr 0x82F96210 (sub_82F96188's loop; the generated code writes
// ctx.lr before each of the four direct calls to sub_82F95048, after the direct-calls pass too): r30, r31 are
// sub_82F96188's (the layout's [first, last] pair, the entry index), still unchanged at the call. Other return
// addresses are counted apart (the first four distinct ones printed), so a census that never matches shows it.
void BusAdd(uint8_t* base, uint32_t lr, uint32_t r30, uint32_t r31, uint32_t dst, uint32_t src, uint32_t n);
// One biquad group: kind, its k channels (k = 0 for the cascade), n samples, the coefficients.
void Biquad(BiquadKind kind, const Chan* g, uint32_t k, uint32_t n, uint32_t co);
#else
inline bool On() { return false; }
inline void BusAdd(uint8_t*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}
inline void Biquad(BiquadKind, const Chan*, uint32_t, uint32_t, uint32_t) {}
#endif

}  // namespace jnx::census
