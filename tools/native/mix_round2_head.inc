// JabulaniNX: written by tools/native/mix_round2_from_generated.py from the recompiled code (with mix_round2_head.inc
// and mix_round2_tail.inc); do not edit by hand (run the script again). 2026-12-23, after NRO big7: the EA mixer's next
// leaf functions on RwAudioCore Dac (the big6 final profile) as tools/native/hand_from_generated.py's text: every
// register in a C++ local (the vector registers too), nothing written back to the PPCContext but r1 and r3 and what a
// callee reads, the frame's saves and restores left out; an stvlx128 / stvrx128 pair one 16-byte store of the reversed
// bytes when its two addresses meet (JNX_HAND_PAIR_ADJ). Plus sub_82F8E5D0 (jnx_hand_e5d0.h).
//   sub_82F91670, sub_82F909C8: the mixer's FFT, two forms (static A57 count against the generated code: -43 % / -40 %
//                               instructions, -59 % / -56 % loads);
//   sub_82F8E630: dst = src * gain (-42 % instructions);
//   sub_82FB8730: an int16 ring buffer to float channels (-86 % instructions: its 40 unaligned stores, byte loops in
//                 the generated code);
//   sub_82F8E5D0: a one-pole filter over a voice's 256 samples (the loop without the context's stores).
// Each switched by its own jnx_hand_mix_<address> (off by default; on in a test toml); off: the generated code
// (__imp__sub_X). jnx_hand_mix_check (off): each switched call run both ways and compared (a debugging aid: twice the
// work). PC harness: tools/native/harness (ABI mode, the game's inputs: Constrain).
#include "fifadll_pch.h"

#include <atomic>
#include <cstring>
#include <vector>

#include "native/jnx_native_prelude.h"

#ifndef JNX_HAND_NAME
#define JNX_HAND_NAME(name) jnxh_##name
#define JNX_HAND_ROUND2_PRODUCT 1
#endif

#include "native/jnx_hand_e5d0.h"

namespace {
inline void StoreReversed16(uint8_t* base, uint32_t ea, const PPCVRegister& v) {
  simde_mm_storeu_si128((simde__m128i*)REX_RAW_ADDR(ea),
                        simde_mm_shuffle_epi8(simde_mm_load_si128((const simde__m128i*)v.u8),
                                              simde_mm_load_si128((const simde__m128i*)VectorMaskL)));
}
}  // namespace
