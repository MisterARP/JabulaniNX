// JabulaniNX (2026-12-26, build N): see jnx_mix_census.h. Every hook runs on the mixer's one thread (RwAudioCore Dac),
// so the counters are plain. A "[mix census]" line every 10 s.
//
// sub_82F96188(r3 bus pointers, r4 voice channel pointers, r6 out channels, r7 in channels, r8 n, f1 level): for the
// layout's entries [first, last] (a byte pair at 0x8248C9F0 + 2 * (r7 * 8 + r6 - 9)), each entry byte x at
// 0x8248CA70 + i: dst = r3[x & 7], src = r4[(x >> 3) & 7], gain = table[x >> 6] * level, then sub_82F95048. Its caller
// (sub_82FA4B60) passes the buses as r5 + c * 1024, so two entries share a dst only where the layout's table says so:
// in this game's tables, only the downmixes (in > out).
#include "fifadll_pch.h"

#include "native/jnx_mix_census.h"
#include "native/jnx_native_prelude.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <chrono>
#include <string>

#include <fmt/format.h>

#if defined(__aarch64__)  // elsewhere the header's empty inline versions

REXCVAR_DEFINE_BOOL(jnx_mix_census, false, "JabulaniNX",
                    "Census of the mixer's bus adds (sub_82F96188) and biquad groups, a line every 10 s; read-only")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace jnx::census {
namespace {

constexpr uint32_t kLayouts = 0x8248C9F0u;  // lis r10,-32183; addi r10,r10,-13840

bool Overlap(uint32_t a, uint32_t n, uint32_t b, uint32_t m) {
  const uint64_t ae = uint64_t(a) + n, be = uint64_t(b) + m;
  return !(ae <= b || be <= a);
}

struct Counts {
  // sub_82F96188
  uint64_t other = 0;  // sub_82F95048 calls not from sub_82F96188
  uint32_t other_lr[4] = {};
  uint64_t other_n[4] = {};
  uint64_t adds = 0, voices = 0, same_dst = 0, runs = 0, same_dst_overlap = 0, odd_n = 0;
  uint64_t layout[64] = {};  // voice calls by r7 * 8 + r6 - 9
  // biquad
  uint64_t groups[4] = {};
  uint64_t after2_join2 = 0, after2_join1 = 0, after2_no = 0, after2_same_co = 0;
};
Counts g_c;
int64_t g_report_ms = 0;

// sub_82F96188: the entry before (within the same voice call)
uint32_t g_prev_dst = 0, g_prev_src = 0;
bool g_prev_same = false;

// the last pair, waiting for the next biquad group
bool g_pair = false;
Chan g_pair_ch[2];
uint32_t g_pair_n = 0, g_pair_co = 0;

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
  // the three most frequent layouts
  std::string top;
  bool used[64] = {};
  for (int t = 0; t < 3; ++t) {
    int best = -1;
    for (int i = 0; i < 64; ++i)
      if (!used[i] && g_c.layout[i] && (best < 0 || g_c.layout[i] > g_c.layout[best])) best = i;
    if (best < 0) break;
    used[best] = true;
    const int r7 = (best + 9) / 8, r6 = (best + 9) % 8;
    top += fmt::format("{}{}>{} {:.0f}%", t ? ", " : "", r7, r6,
                       100.0 * double(g_c.layout[best]) / double(std::max<uint64_t>(g_c.voices, 1)));
  }
  uint64_t down = 0;
  for (int i = 0; i < 64; ++i)
    if ((i + 9) / 8 > (i + 9) % 8) down += g_c.layout[i];
  const double adds = double(std::max<uint64_t>(g_c.adds, 1));
  std::string others;
  for (int i = 0; i < 4; ++i)
    if (g_c.other_n[i]) others += fmt::format(" {:08X}:{}", g_c.other_lr[i], g_c.other_n[i]);
  const uint64_t after2 = g_c.after2_join2 + g_c.after2_join1 + g_c.after2_no;
  REXLOG_INFO(
      "[mix census] {:.1f} s | other sub_82F95048 calls {} ({}) | bus adds {:.0f}/s in {:.0f} voice calls/s; same dst as the entry before {:.1f}% "
      "({} runs, {} overlapping), n != 256 {} | layouts in>out: {}; downmix {:.1f}% | biquad groups/s <4> {:.0f} <2> "
      "{:.0f} <1> {:.0f} cascade {:.0f}; after a <2> ({}): next could join with 2+ channels {}, with 1 {}, no {} "
      "(same coefficients {})",
      s, g_c.other, others.empty() ? "-" : others.substr(1), double(g_c.adds) / s, double(g_c.voices) / s, 100.0 * double(g_c.same_dst) / adds, g_c.runs,
      g_c.same_dst_overlap, g_c.odd_n, top.empty() ? "-" : top,
      100.0 * double(down) / double(std::max<uint64_t>(g_c.voices, 1)), double(g_c.groups[kBiquad4]) / s,
      double(g_c.groups[kBiquad2]) / s, double(g_c.groups[kBiquad1]) / s, double(g_c.groups[kBiquadCascade]) / s,
      after2, g_c.after2_join2, g_c.after2_join1, g_c.after2_no, g_c.after2_same_co);
  g_c = Counts{};
}

// can channel q run together with the waiting pair: nothing either writes (state 16 bytes, output) is read or written
// by the other (state, input, output, coefficients 20 bytes)
bool Joins(const Chan& q, uint32_t n, uint32_t co) {
  const uint32_t bytes = n * 4;
  for (const Chan& p : g_pair_ch) {
    if (Overlap(q.st, 16, p.st, 16) || Overlap(q.st, 16, p.in, bytes) || Overlap(q.st, 16, p.out, bytes) ||
        Overlap(q.st, 16, g_pair_co, 20))
      return false;
    if (Overlap(q.out, bytes, p.st, 16) || Overlap(q.out, bytes, p.in, bytes) ||
        Overlap(q.out, bytes, p.out, bytes) || Overlap(q.out, bytes, g_pair_co, 20))
      return false;
    if (Overlap(q.in, bytes, p.st, 16) || Overlap(q.in, bytes, p.out, bytes) || Overlap(co, 20, p.st, 16) ||
        Overlap(co, 20, p.out, bytes))
      return false;
  }
  return true;
}

}  // namespace

bool On() {
  static const bool on = REXCVAR_GET(jnx_mix_census);  // its own key only
  return on;
}

void BusAdd(uint8_t* base, uint32_t lr, uint32_t r30, uint32_t r31, uint32_t dst, uint32_t src, uint32_t n) {
  if (lr != 0x82F96210u) {
    ++g_c.other;
    // the first four distinct return addresses of the window (then lumped in the total only)
    for (int i = 0; i < 4; ++i)
      if (g_c.other_lr[i] == lr || !g_c.other_n[i]) {
        g_c.other_lr[i] = lr;
        ++g_c.other_n[i];
        break;
      }
    Report();
    return;
  }
  ++g_c.adds;
  if (n != 256) ++g_c.odd_n;
  const bool start = uint32_t(REX_LOAD_U8(r30)) == r31;
  if (start) {
    ++g_c.voices;
    const uint32_t key = (r30 - kLayouts) / 2;
    if (key < 64) ++g_c.layout[key];
    g_prev_same = false;
  } else if (dst == g_prev_dst) {
    ++g_c.same_dst;
    if (!g_prev_same) ++g_c.runs;
    const uint32_t bytes = n * 4;
    if (Overlap(src, bytes, dst, bytes) || Overlap(g_prev_src, bytes, dst, bytes)) ++g_c.same_dst_overlap;
    g_prev_same = true;
  } else {
    g_prev_same = false;
  }
  g_prev_dst = dst;
  g_prev_src = src;
  Report();
}

void Biquad(BiquadKind kind, const Chan* g, uint32_t k, uint32_t n, uint32_t co) {
  ++g_c.groups[kind];
  if (g_pair) {
    g_pair = false;
    uint32_t joined = 0;
    if (n == g_pair_n)
      while (joined < std::min<uint32_t>(k, 2) && Joins(g[joined], n, co)) ++joined;
    if (joined >= 2)
      ++g_c.after2_join2;
    else if (joined == 1)
      ++g_c.after2_join1;
    else
      ++g_c.after2_no;
    if (joined && co == g_pair_co) ++g_c.after2_same_co;
  }
  if (kind == kBiquad2) {
    g_pair = true;
    g_pair_ch[0] = g[0];
    g_pair_ch[1] = g[1];
    g_pair_n = n;
    g_pair_co = co;
  }
  Report();
}

}  // namespace jnx::census

#endif  // __aarch64__
