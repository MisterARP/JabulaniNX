// JabulaniNX (2026-12-25, big9d): the mixer's "voice into a bus" (sub_82F95048, dst += src * gain; its hand version
// in jnx_hand_mix.cpp) left out when the gain is zero. sub_82F96188 calls it once per (voice, bus) pair of a routing
// table, the gain a table entry times the voice's level; with stereo output many of those entries can be zero.
//
// With gain 0 every product is a zero (src finite), so dst + 0 is dst again, except for: a NaN/inf source sample
// (NaN), a denormal dst word (the vector path runs with flush-to-zero on, so it comes back as zero), and a -0 dst word
// under a +0 product (+0). None is audible; verify mode counts them.
//
// jnx_mix_zero_gain: 0 off (one load and branch on the vector path), 1 on (zero-gain calls skipped), 2 verify (they
// still run; before they do, the result a skip would leave is compared word by word). A [mix zero] line every 10 s.
#include "fifadll_pch.h"

#include "native/jnx_native_prelude.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <chrono>
#include <cstring>

REXCVAR_DEFINE_INT32(jnx_mix_zero_gain, 0, "JabulaniNX",
                     "The mixer's voice-into-bus add (sub_82F95048) skipped when its gain is zero: 0 off, 1 on, "
                     "2 verify (runs it and counts the words a skip would change)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// C linkage: both are declared at block scope inside the extern "C" hand sub_82F95048 (jnx_hand_mix.cpp)
extern "C" int JnxMixZeroMode() { return std::clamp<int>(REXCVAR_GET(jnx_mix_zero_gain), 0, 2); }

namespace {
// The mixer runs on one thread (RwAudioCore Dac): plain counters.
struct Counts {
  uint64_t calls = 0, zero = 0, floats = 0, zero_floats = 0, skipped = 0, diff_calls = 0, diff_words = 0;
};
Counts g_c;
int64_t g_report_ms = 0;

void Report() {
  const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now().time_since_epoch())
                          .count();
  if (!g_report_ms) {
    g_report_ms = now;
    return;
  }
  if (now - g_report_ms < 10000) return;
  const double s = double(now - g_report_ms) / 1000.0;
  g_report_ms = now;
  const double calls = g_c.calls ? double(g_c.calls) : 1.0, floats = g_c.floats ? double(g_c.floats) : 1.0;
  REXLOG_INFO("[mix zero] {:.1f} s: {} bus adds ({:.0f} a second), {:.1f}% with gain 0 ({:.1f}% of the floats); {} "
              "skipped; verify: {} of the zero-gain calls would differ ({} words)",
              s, g_c.calls, double(g_c.calls) / s, 100.0 * double(g_c.zero) / calls,
              100.0 * double(g_c.zero_floats) / floats, g_c.skipped, g_c.diff_calls, g_c.diff_words);
  g_c = Counts{};
}

inline float WordF(uint8_t* base, uint32_t ea) {
  const uint32_t w = REX_LOAD_U32(ea);
  float f;
  std::memcpy(&f, &w, 4);
  return f;
}
}  // namespace

// Called from the vector path of the hand sub_82F95048 (flush-to-zero on, as the add runs). true: skip the add.
extern "C" bool JnxMixZeroGain(uint8_t* base, uint32_t dst, uint32_t src, uint32_t n, float gain, int mode) {
  ++g_c.calls;
  g_c.floats += n;
  bool skip = false;
  if (gain == 0.0f) {
    ++g_c.zero;
    g_c.zero_floats += n;
    if (mode == 1) {
      ++g_c.skipped;
      skip = true;
    } else {
      uint64_t diff = 0;
      for (uint32_t i = 0; i < n; ++i) {
        const float d = WordF(base, dst + 4 * i), s = WordF(base, src + 4 * i);
        volatile float g = gain;  // the add as the vector path does it: (gain * s) + d
        const float r = g * s + d;
        uint32_t rb, db;
        std::memcpy(&rb, &r, 4);
        std::memcpy(&db, &d, 4);
        diff += rb != db;
      }
      if (diff) {
        ++g_c.diff_calls;
        g_c.diff_words += diff;
      }
    }
  }
  Report();
  return skip;
}
