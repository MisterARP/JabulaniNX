// JabulaniNX (2026-12-22, NRO big6; the owner saw "a stretched triangle, like a misplaced texture" for a fraction of a
// second in a match, first in the big5 final / big6 sessions): a light watch for a bad vertex's likely sources, on only
// with jnx_analisis. Nothing here changes what the game computes; it reads what the functions left.
//
//  - [glitch] pose: after sub_82A82ED0 (a model's pose, the render thread; jnx_hand_pose or the original), its M bone
//    matrices (anim+32 -> +4 bones, 64 bytes each at r5, big-endian floats): values that are not finite, rotation rows
//    (0-2) over 1e3 in size, position rows (3) over 1e5.
//  - [glitch] pack input: before sub_82A81E50 (a model's pose packed into the render stream, the main thread;
//    jnx_hand_matrices or its localized copy), the same check of the M matrices it packs (r5; M from model+32 -> +4).
//    Bad there means bad before the hand functions; bad only after the pose means the pose.
//  - [glitch] memcpy: the game's memcpy (jnx_memcpy.cpp): host copies whose destination is in a physical view
//    (0x7F000000, 0xA0000000-0xFFFFFFFF: what the GPU reads) and copies that reach the 0xE0000000 view's wrapping last
//    page (0xFFFFF000-0xFFFFFFFF; those always run the original).
//
// 1 call in jnx_glitch_watch_every (4) is checked, to keep it to a few tens of microseconds a frame.
// The first bad matrix of each (where, model, bone) pair is logged at once (warning, with the time in the line; at most
// 64 pairs a run), the rest counted, and every 10 s one line of counts plus the watch's own cost (its summed time), so a
// sighting can be matched to a time. (2026-12-27: was the first 16 of any kind, all of them one pair.)
// For a pack input the line also says whether sub_82A81E50 reads that bone at all: it walks the skeleton's entries
// j = 0 .. count-1 (skeleton +0), reads matrix j when its flag byte (+16, byte j) is not 0, and the matrix of its parent
// list[j] (+12, a u32 per entry; -1: none). A bone at or past count, flag 0 and nobody's parent is never packed.
// What it does not do: say whether the original would have made the same value (that would run each call twice), or
// see address translations into the wrapped page outside memcpy.
#include "fifadll_pch.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <string>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_INT32(jnx_glitch_watch_every, 16, "JabulaniNX",
                     "With jnx_analisis: check the bone matrices of 1 pose / pack call in this many (1: every call, "
                     "~60-120 us a frame in a match; 4: ~15-30 us). The memcpy counts are on every call")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// 2026-12-22 (big6.1): the whole watch behind a bool of its own, off by default (6-9 ms a second in big6 final, and its
// bone findings were the pack's index lists). Off: no pose/pack checks, no memcpy counts, no [audio biquad] counters.
REXCVAR_DEFINE_BOOL(jnx_glitch_watch, false, "JabulaniNX",
                    "With jnx_analisis: the glitch watch (bone matrices, memcpy into physical views, the [audio "
                    "biquad] counters). false: none of it, whatever jnx_analisis says")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace jnx::glitch {
namespace {

std::atomic<uint32_t> g_pose_tick{0}, g_pack_tick{0};
bool Sampled(std::atomic<uint32_t>& tick) {
  static const uint32_t every = uint32_t(REXCVAR_GET(jnx_glitch_watch_every) < 1 ? 1 : REXCVAR_GET(jnx_glitch_watch_every));
  return tick.fetch_add(1, std::memory_order_relaxed) % every == 0;
}

std::atomic<uint64_t> g_pose_calls{0}, g_pose_bad{0}, g_pack_calls{0}, g_pack_bad{0}, g_copy_phys{0},
    g_copy_phys_bytes{0}, g_copy_wrap{0}, g_cost_ns{0};
std::atomic<int> g_logged{0};
// the (where, model, bone) pairs already logged (a small table under a spin lock; only bad matrices get here)
struct Pair {
  const char* where;
  uint32_t model, bone;
};
Pair g_pairs[64];
int g_npairs = 0;
std::atomic_flag g_pairs_lock = ATOMIC_FLAG_INIT;
// true the first time (where, model, bone) is seen, then it is remembered (always false once 64 pairs are)
bool FirstOfPair(const char* where, uint32_t model, uint32_t bone) {
  while (g_pairs_lock.test_and_set(std::memory_order_acquire)) {
  }
  bool first = g_npairs < 64;
  for (int k = 0; k < g_npairs && first; ++k)
    if (g_pairs[k].where == where && g_pairs[k].model == model && g_pairs[k].bone == bone) first = false;
  if (first) g_pairs[g_npairs++] = {where, model, bone};
  g_pairs_lock.clear(std::memory_order_release);
  return first;
}
std::atomic<int64_t> g_report_s{0};

int64_t NowNs() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
             std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline uint32_t Be32(const uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, base + a, 4);
  return __builtin_bswap32(v);
}

// The first bad value of M matrices at a (64 bytes each), or -1. kind: what the value broke.
int FirstBad(const uint8_t* base, uint32_t a, uint32_t m, const char** kind) {
  for (uint32_t i = 0; i < m * 16; ++i) {
    const uint32_t bits = Be32(base, a + i * 4);
    // The w column of the three rotation rows (elements 3, 7, 11) is padding the packer never reads: the debug heap's
    // fill (CDCDCDCD, -4.3e8) there is no bad vertex (big6b: 44 % of the packs flagged by model B5BB6C90's bone 138,
    // element 7, with 0 bad poses).
    if (bits == 0xCDCDCDCDu && (i & 3) == 3 && (i & 15) < 12) continue;
    if ((bits & 0x7F800000u) == 0x7F800000u) {
      *kind = "not finite";
      return int(i);
    }
    float f;
    std::memcpy(&f, &bits, 4);
    const float mag = f < 0 ? -f : f;
    const bool position_row = (i & 15) >= 12;
    if (mag > (position_row ? 1e5f : 1e3f)) {
      *kind = position_row ? "position over 1e5" : "rotation/scale over 1e3";
      return int(i);
    }
  }
  return -1;
}

// The model's bone count (skeleton at +32, its bones at +4), or 0 when it does not look like one.
uint32_t Bones(const uint8_t* base, uint32_t object) {
  if (object < 0x10000u || object >= 0xFFFF0000u) return 0;
  const uint32_t skeleton = Be32(base, object + 32);
  if (skeleton < 0x10000u || skeleton >= 0xFFFF0000u) return 0;
  const uint32_t m = Be32(base, skeleton + 4);
  return m <= 256 ? m : 0;
}

void Check(const uint8_t* base, const char* where, uint32_t object, uint32_t matrices, std::atomic<uint64_t>& bad,
           bool pack) {
  const uint32_t m = Bones(base, object);
  if (!m || matrices < 0x10000u || uint64_t(matrices) + m * 64ull > 0x100000000ull) return;
  const char* kind = "";
  const int i = FirstBad(base, matrices, m, &kind);
  if (i < 0) return;
  bad.fetch_add(1, std::memory_order_relaxed);
  const uint32_t bone = uint32_t(i) / 16;
  if (FirstOfPair(where, object, bone)) {
    g_logged.fetch_add(1, std::memory_order_relaxed);
    const uint32_t bits = Be32(base, matrices + uint32_t(i) * 4);
    float f;
    std::memcpy(&f, &bits, 4);
    // does the pack read this bone? (sub_82A81E50's walk, above; only for the pack input)
    std::string used;
    if (pack) {
      const uint32_t skeleton = Be32(base, object + 32);
      const uint32_t count = Be32(base, skeleton + 0), list = Be32(base, skeleton + 12), flags = Be32(base, skeleton + 16);
      if (count > 256 || list < 0x10000u || list >= 0xFFFF0000u || flags < 0x10000u || flags >= 0xFFFF0000u) {
        used = fmt::format(" | pack walk: count {} list {:08X} flags {:08X} (not readable)", count, list, flags);
      } else {
        const int flag = bone < count ? int(base[flags + bone]) : -1;
        uint32_t parent_of = 0, first_child = 0;
        for (uint32_t j = 0; j < count; ++j)
          if (Be32(base, list + 4 * j) == bone && base[flags + j] != 0) {
            if (!parent_of) first_child = j;
            ++parent_of;
          }
        used = fmt::format(" | pack walk: {} entries; this bone {} (flag {:02X}), parent of {} flagged entries{}; "
                           "packed: {}", count, bone < count ? "an entry" : "past the entries", flag < 0 ? 0 : flag,
                           parent_of, parent_of ? fmt::format(" (first {})", first_child) : std::string(),
                           (flag > 0 || parent_of) ? "YES" : "no");
      }
    }
    REXLOG_WARN("[glitch] {}: model {:08X}, {} bones at {:08X}: bone {} element {} = {} ({:08X}, {}){}", where, object,
                m, matrices, bone, i % 16, f, bits, kind, used);
  }
}

void Report() {
  using namespace std::chrono;
  const int64_t now = duration_cast<seconds>(steady_clock::now().time_since_epoch()).count();
  int64_t last = g_report_s.load(std::memory_order_relaxed);
  if (last == 0) {
    g_report_s.compare_exchange_strong(last, now);
    return;
  }
  if (now - last < 10 || !g_report_s.compare_exchange_strong(last, now)) return;
  const uint64_t pc = g_pose_calls.exchange(0), pb = g_pose_bad.exchange(0), kc = g_pack_calls.exchange(0),
                 kb = g_pack_bad.exchange(0), cp = g_copy_phys.exchange(0), cb = g_copy_phys_bytes.exchange(0),
                 cw = g_copy_wrap.exchange(0), ns = g_cost_ns.exchange(0);
  REXLOG_INFO("[glitch] {} s: poses {} ({} bad), packs {} ({} with bad input), host memcpy into physical views {} "
              "({:.1f} MB), memcpy reaching the wrap page {}; the watch cost {:.2f} ms ({:.1f} us a second)",
              now - last, pc, pb, kc, kb, cp, cb / (1024.0 * 1024.0), cw, ns / 1e6, ns / 1e3 / double(now - last));
}

}  // namespace

bool On() {
  static const bool on = REXCVAR_QUERY(bool, jnx_analisis) && REXCVAR_GET(jnx_glitch_watch);
  return on;
}

void AfterPose(uint8_t* base, uint32_t anim, uint32_t out) {
  const int64_t t0 = NowNs();
  g_pose_calls.fetch_add(1, std::memory_order_relaxed);
  if (Sampled(g_pose_tick)) Check(base, "pose (sub_82A82ED0 out)", anim, out, g_pose_bad, false);
  g_cost_ns.fetch_add(uint64_t(NowNs() - t0), std::memory_order_relaxed);
  Report();
}

void BeforePack(uint8_t* base, uint32_t model, uint32_t matrices) {
  const int64_t t0 = NowNs();
  g_pack_calls.fetch_add(1, std::memory_order_relaxed);
  if (Sampled(g_pack_tick)) Check(base, "pack input (sub_82A81E50 r5)", model, matrices, g_pack_bad, true);
  g_cost_ns.fetch_add(uint64_t(NowNs() - t0), std::memory_order_relaxed);
}

void NoteCopy(uint32_t dst, uint32_t src, uint32_t n, bool host) {
  const uint64_t dend = uint64_t(dst) + n, send = uint64_t(src) + n;
  if (dend > 0xFFFFF000ull || send > 0xFFFFF000ull) g_copy_wrap.fetch_add(1, std::memory_order_relaxed);
  if (host && (dst >= 0xA0000000u || (dst >= 0x7F000000u && dst < 0x80000000u))) {
    g_copy_phys.fetch_add(1, std::memory_order_relaxed);
    g_copy_phys_bytes.fetch_add(n, std::memory_order_relaxed);
  }
}

}  // namespace jnx::glitch
