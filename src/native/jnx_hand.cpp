// JabulaniNX (2026-12-18): the switches of the hand-written game functions (jnx_hand_*.cpp). Each overrides the
// generated weak alias and calls the hand-written function (jnxh_), or, switched off in the toml, what ran before:
// the recompiled original (__imp__) or its localized copy (jnxn_).
#include "fifadll_pch.h"

#include <atomic>
#include <chrono>
#include <string>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(jnx_hand_pose, true, "JabulaniNX",
                    "sub_82A82ED0 (a model's pose from its animation keys, the render thread) written by hand; false: "
                    "the recompiled original")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_BOOL(jnx_hand_matrices, true, "JabulaniNX",
                    "sub_82A81E50 (a model's pose packed into the render stream, the main thread) written by hand; "
                    "false: its localized copy, as before")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_BOOL(jnx_hand_mixer, true, "JabulaniNX",
                    "sub_82F97B98 (the EA mixer's per-voice DSP, the RwAudioCore thread) with its registers in locals "
                    "(PC harness: 600 runs identical, x1.28); false: the recompiled original")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// NRO big6 (2026-12-22): the mixer's next hottest functions (jnx_hand_mix.cpp), each on its own, on by default (the
// same bits as the originals on the PC harness; differences only in a NaN's payload or sign, which the generated code
// does not keep stable either, and which only a filter gone to infinity makes). Off: what ran in big5 (the localized
// copy, or the recompiled original).
REXCVAR_DEFINE_BOOL(jnx_hand_mix_voice, true, "JabulaniNX",
                    "sub_82F95048 (the EA mixer's voice into a bus: dst += src * gain) written by hand (PC harness: "
                    "8000 runs identical; ARM ~2.5x by llvm-mca); false: its localized copy, as big5")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_gain, true, "JabulaniNX",
                    "sub_82F8E760 (the EA mixer's gain ramp) written by hand (PC harness: 8000 runs identical; ARM "
                    "~4x by llvm-mca); false: its localized copy, as big5")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_biquad, true, "JabulaniNX",
                    "sub_82F941E8 (the EA mixer's biquad filter, one channel) written by hand (PC harness: 8000 "
                    "runs identical; ARM ~1.15x by llvm-mca, its time is a chain of waits); false: its localized "
                    "copy, as big5")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_channels, true, "JabulaniNX",
                    "sub_82FA3880 (a buffer's channels through one biquad) written by hand: four or two channels at "
                    "once, interleaved (PC harness: 8000 runs identical; ARM ~3.8x a channel by llvm-mca); false: "
                    "the recompiled original")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_log2, true, "JabulaniNX",
                    "inside jnx_hand_mixer's sub_82F97B98: its 64 log2f calls a voice (vlogefp) as newlib's own log2f "
                    "inline, the same operations from the same table (the same bits; zero, negative, subnormal, "
                    "infinite and NaN inputs still call log2f); false: the calls, as big5")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_callers, true, "JabulaniNX",
                    "the six mixer functions ending in a channels-through-one-biquad loop (sub_82FA0160 82F9E470 "
                    "82FA0A50 82FA02B8 82FA0BA8 82FABA20) and sub_82FA90E8's two biquad cascades written by hand: "
                    "channels / stages interleaved, four at once (jnx_hand_mix_callers.cpp; PC harness identical); "
                    "false: the recompiled originals. With it on, [audio biquad] no longer sees the grouped calls")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {
bool HandMixer() {
  static const bool on = REXCVAR_GET(jnx_hand_mixer);
  return on;
}
bool HandPose() {
  static const bool on = REXCVAR_GET(jnx_hand_pose);
  return on;
}
bool HandMatrices() {
  static const bool on = REXCVAR_GET(jnx_hand_matrices);
  return on;
}
bool HandMixVoice() {
  static const bool on = REXCVAR_GET(jnx_hand_mix_voice);
  return on;
}
bool HandMixGain() {
  static const bool on = REXCVAR_GET(jnx_hand_mix_gain);
  return on;
}
bool HandMixBiquad() {
  static const bool on = REXCVAR_GET(jnx_hand_mix_biquad);
  return on;
}
bool HandMixChannels() {
  static const bool on = REXCVAR_GET(jnx_hand_mix_channels);
  return on;
}
bool HandMixCallers() {
  static const bool on = REXCVAR_GET(jnx_hand_mix_callers);
  return on;
}
}  // namespace

// The glitch watch (jnx_glitch_watch.cpp, jnx_analisis): the matrices these two leave are checked after each call.
namespace jnx::glitch {
bool On();
void AfterPose(uint8_t* base, uint32_t anim, uint32_t out);
void BeforePack(uint8_t* base, uint32_t model, uint32_t matrices);
}  // namespace jnx::glitch

DECLARE_REX_FUNC(jnxh_sub_82A82ED0);
DECLARE_REX_FUNC(__imp__sub_82A82ED0);
extern "C" REX_FUNC(sub_82A82ED0) {
  const bool watch = jnx::glitch::On();
  const uint32_t anim = ctx.r3.u32, out = ctx.r5.u32;
  if (HandPose())
    jnxh_sub_82A82ED0(ctx, base);
  else
    __imp__sub_82A82ED0(ctx, base);
  if (watch) jnx::glitch::AfterPose(base, anim, out);
}

DECLARE_REX_FUNC(jnxh_sub_82A81E50);
DECLARE_REX_FUNC(jnxn_sub_82A81E50);
extern "C" REX_FUNC(sub_82A81E50) {
  if (jnx::glitch::On()) jnx::glitch::BeforePack(base, ctx.r3.u32, ctx.r5.u32);
#if defined(REX_STORE_CARDS_OFF)
  const bool hand = HandMatrices();
#else
  constexpr bool hand = false;  // it writes the render stream and marks no store cards; the generated code does
#endif
  if (hand)
    jnxh_sub_82A81E50(ctx, base);
  else
    jnxn_sub_82A81E50(ctx, base);
}

DECLARE_REX_FUNC(jnxh_sub_82F97B98);
DECLARE_REX_FUNC(__imp__sub_82F97B98);
void JnxHandMixLog2Set(bool on);  // jnx_hand_mixer.cpp
extern "C" REX_FUNC(sub_82F97B98) {
  static const bool log2_set = (JnxHandMixLog2Set(REXCVAR_GET(jnx_hand_mix_log2)), true);
  (void)log2_set;
  if (HandMixer())
    jnxh_sub_82F97B98(ctx, base);
  else
    __imp__sub_82F97B98(ctx, base);
}

// jnx_hand_mix.cpp: the three were localized copies in big5 (JNX_NATIVE_AUDIO), now generated as jnxn_ (JNX_NATIVE_BATCH)
#define JNX_HAND_MIX_SWITCH(name, on, off)    \
  DECLARE_REX_FUNC(jnxh_##name);              \
  DECLARE_REX_FUNC(off##name);                \
  extern "C" REX_FUNC(name) {                 \
    if (on())                                 \
      jnxh_##name(ctx, base);                 \
    else                                      \
      off##name(ctx, base);                   \
  }
JNX_HAND_MIX_SWITCH(sub_82F95048, HandMixVoice, jnxn_)
JNX_HAND_MIX_SWITCH(sub_82F8E760, HandMixGain, jnxn_)
// jnx_hand_mix_callers.cpp (tools/native/mix_callers_from_generated.py): off, the recompiled originals
JNX_HAND_MIX_SWITCH(sub_82FA0160, HandMixCallers, __imp__)
JNX_HAND_MIX_SWITCH(sub_82F9E470, HandMixCallers, __imp__)
JNX_HAND_MIX_SWITCH(sub_82FA0A50, HandMixCallers, __imp__)
JNX_HAND_MIX_SWITCH(sub_82FA02B8, HandMixCallers, __imp__)
JNX_HAND_MIX_SWITCH(sub_82FA0BA8, HandMixCallers, __imp__)
JNX_HAND_MIX_SWITCH(sub_82FABA20, HandMixCallers, __imp__)
JNX_HAND_MIX_SWITCH(sub_82FA90E8, HandMixCallers, __imp__)

// With jnx_analisis: where the biquad's calls come from (each caller's return address; sub_82FA3880's channels are
// counted at sub_82FA3880, since its hand-written version runs most of them without calling sub_82F941E8), a line
// every 10 s. Tells which callers' channel loops are worth taking four channels at once, as sub_82FA3880's.
namespace {
constexpr uint32_t kBiquadCallers[] = {0x82F9E634, 0x82FA0270, 0x82FA03C0, 0x82FA0B60, 0x82FA0CB0,
                                       0x82FA2258, 0x82FA38EC, 0x82FA91E8, 0x82FA9204, 0x82FA9220,
                                       0x82FA923C, 0x82FABBC4, 0x82FAC18C};
constexpr int kBiquadSlots = sizeof(kBiquadCallers) / sizeof(kBiquadCallers[0]) + 1;  // the last: any other
std::atomic<uint64_t> g_bq_calls[kBiquadSlots], g_bq_samples[kBiquadSlots];
std::atomic<uint64_t> g_ch_calls{0}, g_ch_channels{0}, g_ch_samples{0};
std::atomic<int64_t> g_bq_last{0};

void BiquadReport() {
  const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now().time_since_epoch())
                          .count();
  int64_t last = g_bq_last.load(std::memory_order_relaxed);
  if (last == 0) {
    g_bq_last.compare_exchange_strong(last, now);
    return;
  }
  if (now - last < 10000 || !g_bq_last.compare_exchange_strong(last, now)) return;
  std::string by;
  for (int i = 0; i < kBiquadSlots; ++i) {
    const uint64_t n = g_bq_calls[i].exchange(0), smp = g_bq_samples[i].exchange(0);
    if (!n) continue;
    by += i + 1 < kBiquadSlots ? fmt::format(" {:08X}: {} ({} samples)", kBiquadCallers[i], n, smp)
                               : fmt::format(" other: {} ({} samples)", n, smp);
  }
  REXLOG_INFO("[audio biquad] {:.1f} s: sub_82F941E8 calls by caller (return address):{} | sub_82FA3880: {} calls, {} "
              "channels, {} samples",
              (now - last) / 1000.0, by.empty() ? " none" : by, g_ch_calls.exchange(0), g_ch_channels.exchange(0),
              g_ch_samples.exchange(0));
}
}  // namespace

DECLARE_REX_FUNC(jnxh_sub_82F941E8);
DECLARE_REX_FUNC(jnxn_sub_82F941E8);
extern "C" REX_FUNC(sub_82F941E8) {
  if (jnx::glitch::On()) {
    const uint32_t lr = uint32_t(ctx.lr);
    int i = 0;
    while (i + 1 < kBiquadSlots && kBiquadCallers[i] != lr) ++i;
    g_bq_calls[i].fetch_add(1, std::memory_order_relaxed);
    g_bq_samples[i].fetch_add(ctx.r7.u32, std::memory_order_relaxed);
    BiquadReport();
  }
  if (HandMixBiquad())
    jnxh_sub_82F941E8(ctx, base);
  else
    jnxn_sub_82F941E8(ctx, base);
}

DECLARE_REX_FUNC(jnxh_sub_82FA3880);
DECLARE_REX_FUNC(__imp__sub_82FA3880);
extern "C" REX_FUNC(sub_82FA3880) {
  if (jnx::glitch::On()) {
    g_ch_calls.fetch_add(1, std::memory_order_relaxed);
    g_ch_channels.fetch_add(ctx.r4.u32, std::memory_order_relaxed);
    g_ch_samples.fetch_add(uint64_t(ctx.r4.u32) * ctx.r7.u32, std::memory_order_relaxed);
    BiquadReport();
  }
  if (HandMixChannels())
    jnxh_sub_82FA3880(ctx, base);
  else
    __imp__sub_82FA3880(ctx, base);
}
