// JabulaniNX (2026-12-25, big9): the voice DSP (sub_82F97B98, jnx_hand_mixer.cpp) left out when its call would repeat
// the last one exactly: a voice whose input is silent and whose state no longer changes.
//
// What the DSP reads and writes (its generated code; r3 the voice, r4 a pair of buffers, r5 the channels, r6 an
// optional send buffer): per channel it reads 256 floats (from r6 + 1 KB a channel, else from the buffer at r4+28),
// writes 256 floats to the buffer at r4+32 (one-pole filtered in place by sub_82F8E5D0), keeps its state in the
// voice's first 96 bytes (per-channel envelopes at +0 and filter states at +32, coefficients at +64..+92), clears the
// send buffer when there is one, and swaps the two buffer pointers at r4+28 / r4+32. Nothing else but its own stack.
//
// So a call is a function of (input samples, the voice's 96 bytes, the channel count, which input, the strides). When
// a call had silent input (every word zero) and left the voice's 96 bytes as they were, the next call with silent
// input and those same 96 bytes writes the same samples again: this keeps them (a copy per voice) and writes them back
// instead of running the DSP. The envelopes and filters decay to a fixed point a few calls after a voice goes silent;
// any non-zero sample, or any change of the state or the coefficients, runs the DSP again. Bit-exact by construction.
//
// jnx_mix_silent: 0 off (the DSP every call: today's code, one load and branch more), 1 on, 2 verify (the DSP runs
// every call, and where the copy would have been used it is compared with the DSP's own output, state and r3;
// mismatches are counted and the first ones logged). A [mix silent] line every 10 s: calls, silent inputs, calls the
// copy covers (or would cover), mismatches.
#include "fifadll_pch.h"

#include "native/jnx_native_prelude.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <chrono>
#include <cstring>

REXCVAR_DEFINE_INT32(jnx_mix_silent, 0, "JabulaniNX",
                     "The voice DSP (sub_82F97B98) skipped when its input is silent and its state at a fixed point (the "
                     "same samples written back, bit-exact): 0 off, 1 on, 2 verify (runs it and compares)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

int JnxMixSilentMode() { return std::clamp<int>(REXCVAR_GET(jnx_mix_silent), 0, 2); }

namespace {

constexpr int kEntries = 32;
constexpr uint32_t kMaxChannels = 8;
constexpr uint32_t kState = 96;
constexpr uint32_t kBlock = 1024;  // 256 floats

struct Entry {
  uint32_t voice = 0;
  uint32_t channels = 0;
  bool send = false;
  bool fixed = false;  // the last call: silent input, state unchanged (out holds its samples)
  uint16_t in_stride = 0, out_stride = 0;
  int64_t r3_delta = 0;  // r3 on return, less r6 (with a send buffer) or less the voice
  uint8_t state[kState];
  uint8_t out[kMaxChannels][kBlock];
};
Entry g_entries[kEntries];
int g_next = 0;

struct Counts {
  uint64_t calls = 0, silent = 0, covered = 0, skipped = 0, ok = 0, bad = 0, odd = 0, sign_only = 0;
} g_c;
int64_t g_report_ms = 0;
int g_logged_bad = 0;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

bool Zero(const uint8_t* p) {
  uint64_t acc = 0;
  for (uint32_t i = 0; i < kBlock; i += 64) {
    uint64_t w[8];
    std::memcpy(w, p + i, 64);
    acc |= w[0] | w[1] | w[2] | w[3] | w[4] | w[5] | w[6] | w[7];
  }
  return acc == 0;
}

Entry* Find(uint32_t voice) {
  for (Entry& e : g_entries)
    if (e.voice == voice) return &e;
  return nullptr;
}

void Report(int64_t now) {
  if (!g_report_ms) {
    g_report_ms = now;
    return;
  }
  if (now - g_report_ms < 10000) return;
  const double s = double(now - g_report_ms) / 1000.0;
  g_report_ms = now;
  const double calls = g_c.calls ? double(g_c.calls) : 1.0;
  REXLOG_INFO("[mix silent] {:.1f} s: {} voice DSP calls ({:.0f} a second), {:.1f}% with silent input, {:.1f}% at a "
              "fixed point (the copy {}: {} skipped), verify {} same / {} different ({} by a zero's sign only), {} odd (channels 0 or over 8)",
              s, g_c.calls, double(g_c.calls) / s, 100.0 * double(g_c.silent) / calls,
              100.0 * double(g_c.covered) / calls, g_c.skipped ? "used" : "not used", g_c.skipped, g_c.ok, g_c.bad,
              g_c.sign_only, g_c.odd);
  g_c = Counts{};
}

}  // namespace

void JnxMixSilent(PPCContext& __restrict ctx, uint8_t* base, int mode, void (*run)(PPCContext&, uint8_t*)) {
  const uint32_t voice = ctx.r3.u32, bufs = ctx.r4.u32, channels = ctx.r5.u32, send = ctx.r6.u32;
  ++g_c.calls;
  if (channels == 0 || channels > kMaxChannels) {
    ++g_c.odd;
    run(ctx, base);
    return;
  }
  const uint32_t a = REX_LOAD_U32(bufs + 28), b = REX_LOAD_U32(bufs + 32);
  const uint16_t in_stride = REX_LOAD_U16(a + 14), out_stride = REX_LOAD_U16(b + 14);
  const uint32_t in_data = REX_LOAD_U32(a + 4), out_data = REX_LOAD_U32(b + 4);
  auto in_ea = [&](uint32_t ch) { return send ? send + (ch << 10) : in_data + uint32_t(in_stride) * ch * 4; };
  auto out_ea = [&](uint32_t ch) { return out_data + uint32_t(out_stride) * ch * 4; };

  // big9 console verify (2026-12-25): with a send buffer the DSP also takes samples from the pair's buffers (the send
  // is a side chain), and it may scale the destination in place: silent means every block it can read is zero, the
  // side chain, the buffer at r4+28 and the destination's previous samples alike.
  bool silent = true;
  for (uint32_t ch = 0; ch < channels && silent; ++ch)
    silent = Zero(REX_RAW_ADDR(in_ea(ch))) && Zero(REX_RAW_ADDR(in_data + uint32_t(in_stride) * ch * 4)) &&
             Zero(REX_RAW_ADDR(out_ea(ch)));
  g_c.silent += silent;

  uint8_t before[kState];
  std::memcpy(before, REX_RAW_ADDR(voice), kState);
  Entry* e = Find(voice);
  const bool covered = silent && e && e->fixed && e->channels == channels && e->send == (send != 0) &&
                       e->in_stride == in_stride && e->out_stride == out_stride &&
                       !std::memcmp(before, e->state, kState);
  g_c.covered += covered;
  const uint32_t r3_base = send ? send : voice;

  if (covered && mode == 1) {
    for (uint32_t ch = 0; ch < channels; ++ch) std::memcpy(REX_RAW_ADDR(out_ea(ch)), e->out[ch], kBlock);
    // the send buffer is cleared by the DSP: silent, it is zero already
    REX_STORE_U32(bufs + 28, b);
    REX_STORE_U32(bufs + 32, a);
    ctx.r3.u64 = uint32_t(int64_t(r3_base) + e->r3_delta);
    ++g_c.skipped;
    const int64_t now = NowMs();
    Report(now);
    return;
  }

  run(ctx, base);

  const uint8_t* after = REX_RAW_ADDR(voice);
  if (covered) {  // mode 2: what the copy would have given against the DSP's own result
    bool same = !std::memcmp(after, before, kState) && int64_t(ctx.r3.u32) - int64_t(r3_base) == e->r3_delta &&
                REX_LOAD_U32(bufs + 28) == b && REX_LOAD_U32(bufs + 32) == a;
    uint32_t bad_ch = 0, bad_off = 0;
    for (uint32_t ch = 0; ch < channels && same; ++ch) {
      const uint8_t* o = REX_RAW_ADDR(out_ea(ch));
      if (std::memcmp(o, e->out[ch], kBlock)) {
        same = false;
        bad_ch = ch;
        while (bad_off < kBlock && o[bad_off] == e->out[ch][bad_off]) ++bad_off;
        bool sign_only = true;  // every differing word only by its sign bit (a zero's sign)
        for (uint32_t w = 0; w < kBlock; w += 4) {
          uint32_t x, y;
          std::memcpy(&x, o + w, 4);
          std::memcpy(&y, e->out[ch] + w, 4);
          if (x != y && ((x ^ y) != 0x80u || ((x | y) & ~0x80u))) sign_only = false;  // guest order: byte 0 has the sign
        }
        g_c.sign_only += sign_only;
        if (g_logged_bad < 8) {
          uint32_t a4[4], b4[4];
          for (int i = 0; i < 4; ++i) {
            a4[i] = REX_LOAD_U32(out_ea(ch) + 4 * i);
            std::memcpy(&b4[i], e->out[ch] + 4 * i, 4);
            b4[i] = __builtin_bswap32(b4[i]);
          }
          REXLOG_WARN("[mix silent] verify: DSP {:08X} {:08X} {:08X} {:08X} / copy {:08X} {:08X} {:08X} {:08X}", a4[0],
                      a4[1], a4[2], a4[3], b4[0], b4[1], b4[2], b4[3]);
        }
      }
    }
    if (same) {
      ++g_c.ok;
    } else {
      ++g_c.bad;
      if (g_logged_bad < 8) {
        ++g_logged_bad;
        REXLOG_WARN("[mix silent] verify: voice {:08X} ({} channels, send {:08X}) differs: state {}, r3 {:08X} "
                    "(copy {:08X}), first sample byte {} of channel {}",
                    voice, channels, send, std::memcmp(after, before, kState) ? "changed" : "same", ctx.r3.u32,
                    uint32_t(int64_t(r3_base) + e->r3_delta), bad_off, bad_ch);
      }
    }
  }

  if (!e) {
    e = &g_entries[g_next];
    g_next = (g_next + 1) % kEntries;
    e->voice = voice;
  }
  e->channels = channels;
  e->send = send != 0;
  e->in_stride = in_stride;
  e->out_stride = out_stride;
  e->r3_delta = int64_t(ctx.r3.u32) - int64_t(r3_base);
  e->fixed = silent && !std::memcmp(after, before, kState);
  if (e->fixed)
    for (uint32_t ch = 0; ch < channels; ++ch) std::memcpy(e->out[ch], REX_RAW_ADDR(out_ea(ch)), kBlock);
  std::memcpy(e->state, after, kState);
  Report(NowMs());
}
