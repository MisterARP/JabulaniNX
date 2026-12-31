// sub_82F8E5D0 on the context's registers (the hand voice DSP runs jnx_e5d0::Run inline on its own locals)
extern "C" REX_FUNC(JNX_HAND_NAME(sub_82F8E5D0)) {
  ctx.fpscr.disableFlushMode();
  jnx_e5d0::Run(base, ctx.r3, ctx.r4, ctx.r9, ctx.r10, ctx.r11, ctx.ctr, ctx.f0, ctx.f1, ctx.f2, ctx.f3, ctx.f4,
                ctx.f10, ctx.f11, ctx.f12, ctx.f13, ctx.cr6);
}

#if defined(JNX_HAND_ROUND2_PRODUCT)
#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(jnx_hand_mix_91670, false, "JabulaniNX",
                    "sub_82F91670 (the mixer FFT) with every register in a local; false: the generated code")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_909c8, false, "JabulaniNX",
                    "sub_82F909C8 (the mixer FFT, second form) with every register in a local; false: the generated code")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_e630, false, "JabulaniNX",
                    "sub_82F8E630 (dst = src * gain) with every register in a local; false: the generated code")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_fb8730, false, "JabulaniNX",
                    "sub_82FB8730 (int16 ring buffer to float channels) with every register in a local and its unaligned "
                    "stores as 16-byte stores; false: the generated code")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_e5d0, false, "JabulaniNX",
                    "sub_82F8E5D0 (a voice's one-pole filter) by hand, inline in the hand voice DSP (jnx_hand_mixer); "
                    "false: the generated code, called")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_hand_mix_check, false, "JabulaniNX",
                    "A debugging aid: each call of a switched jnx_hand_mix_round2 function run both ways (the hand one, "
                    "then the generated one from the same memory) and compared byte for byte; logs the differences. "
                    "Twice the work: off for play")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_BOOL(jnx_hand_mix_voice2, false, "JabulaniNX",
                    "The hand voice DSP's vector log2 two lanes at a time (jnx_hand_voice_fast.h; same bits)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

DECLARE_REX_FUNC(__imp__sub_82F91670);
DECLARE_REX_FUNC(__imp__sub_82F909C8);
DECLARE_REX_FUNC(__imp__sub_82F8E630);
DECLARE_REX_FUNC(__imp__sub_82FB8730);
DECLARE_REX_FUNC(__imp__sub_82F8E5D0);

namespace {

struct Region {
  uint32_t ea, size;
};

// the guest memory each function writes (what the check compares): the FFTs their data in place (n complex floats, n =
// 1 << [r3]); sub_82F8E630 its n floats; sub_82FB8730 its one or two channels, exactly r9 + r10 floats each (its dcbz
// clears whole 128-byte blocks inside that range only: (r9 + r10) / 32 of them, from a 128-byte aligned r4); sub_82F8E5D0
// its 256 samples and the state word.
// (2026-12-23, big8_pgogen's check: sub_82FB8730 "differed" ~1 call in 6 from the main menu on, while the PC harness
// agrees over the caller's whole range. The regions were rounded out to 128 bytes plus 128, so the two channels, which
// lie next to each other, overlapped, and restoring the first before the second was read put the first's old bytes
// over the second's: a false difference on every two-channel call. Now: exact regions, every region read before any is
// restored, and a difference logs the inputs, the first differing byte and whether the source changed meanwhile.)
int Regions(int which, const PPCContext& c, uint8_t* base, Region* out) {
  switch (which) {
    case 0:
    case 1: {
      const uint32_t log2n = REX_LOAD_U32(c.r3.u32);
      if (log2n > 16) return -1;
      out[0] = {c.r4.u32, 8u << log2n};
      return 1;
    }
    case 2:
      out[0] = {c.r3.u32, (c.r6.u32 & 0xFFFFFu) * 4u};
      return 1;
    case 3: {
      const uint32_t frames = c.r9.u32 + c.r10.u32;
      if (frames > 0x10000u) return -1;
      out[0] = {c.r4.u32, frames * 4u};
      if (c.r8.u32 != 2) return 1;
      out[1] = {c.r5.u32, frames * 4u};
      return 2;
    }
    case 4:
      out[0] = {c.r4.u32, 1024};
      out[1] = {c.r3.u32 + ((c.r9.u32 + 8u) << 2), 4};
      return 2;
  }
  return -1;
}

// what the function reads that another thread may write meanwhile: sub_82FB8730's 6144-byte int16 ring (r6)
Region Source(int which, const PPCContext& c) {
  if (which == 3) return {c.r6.u32, 6144};
  return {0, 0};
}

std::atomic<uint64_t> g_check_calls[5], g_check_diffs[5], g_check_source_moved[5];

void Checked(int which, const char* name, PPCFunc* hand, PPCFunc* orig, PPCContext& ctx, uint8_t* base) {
  Region rg[2];
  const int n = Regions(which, ctx, base, rg);
  if (n < 0) {
    rex::ppc::CallGuest(orig, ctx, base);
    return;
  }
  const Region src = Source(which, ctx);
  const uint32_t in[7] = {ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32};
  std::vector<uint8_t> before[2], after_hand[2], src_before;
  for (int i = 0; i < n; ++i) before[i].assign(base + rg[i].ea, base + rg[i].ea + rg[i].size);
  if (src.size) src_before.assign(base + src.ea, base + src.ea + src.size);
  PPCContext c_hand;
  std::memcpy(&c_hand, &ctx, sizeof(ctx));
  hand(c_hand, base);
  for (int i = 0; i < n; ++i) after_hand[i].assign(base + rg[i].ea, base + rg[i].ea + rg[i].size);
  for (int i = n - 1; i >= 0; --i) std::memcpy(base + rg[i].ea, before[i].data(), rg[i].size);  // all read first
  rex::ppc::CallGuest(orig, ctx, base);  // the generated code's result is the one kept
  bool same = c_hand.r1.u64 == ctx.r1.u64 && c_hand.r3.u64 == ctx.r3.u64;
  int bad = -1;
  uint32_t off = 0;
  for (int i = 0; i < n && bad < 0; ++i) {
    const uint8_t* now = base + rg[i].ea;
    for (uint32_t k = 0; k < rg[i].size; ++k) {
      if (now[k] != after_hand[i][k]) {
        bad = i;
        off = k;
        break;
      }
    }
  }
  if (bad >= 0) same = false;
  const uint64_t calls = g_check_calls[which].fetch_add(1) + 1;
  if (!same) {
    const bool moved = src.size && std::memcmp(base + src.ea, src_before.data(), src.size) != 0;
    if (moved) g_check_source_moved[which].fetch_add(1);
    const uint64_t d = g_check_diffs[which].fetch_add(1) + 1;
    if (d <= 10 || (d & (d - 1)) == 0) {
      uint32_t hb = 0, ob = 0;
      if (bad >= 0) {
        const uint32_t k = off & ~3u;
        if (k + 4 <= rg[bad].size) {
          std::memcpy(&hb, after_hand[bad].data() + k, 4);
          std::memcpy(&ob, base + rg[bad].ea + k, 4);
        }
      }
      REXLOG_WARN("[hand check] {}: the hand version differs from the generated code ({} of {} calls; r3 {:08X} / "
                  "{:08X}); in r4-r10 {:08X} {:08X} {:08X} {:08X} {} {} {}; region {} at {:08X}, first byte {} (word "
                  "hand {:08X} / generated {:08X}); source changed meanwhile: {} ({} so far)",
                  name, d, calls, uint32_t(c_hand.r3.u32), uint32_t(ctx.r3.u32), in[0], in[1], in[2], in[3], in[4],
                  in[5], in[6], bad, bad >= 0 ? rg[bad].ea : 0u, off, hb, ob, moved ? "yes" : "no",
                  g_check_source_moved[which].load());
    }
  } else if ((calls & (calls - 1)) == 0 && calls >= 1024) {
    REXLOG_INFO("[hand check] {}: {} calls compared, {} different", name, calls, g_check_diffs[which].load());
  }
}

}  // namespace

#define JNX_ROUND2_SWITCH(fn, cvar, which)                                                   \
  extern "C" REX_FUNC(fn) {                                                                \
    static const bool on = REXCVAR_GET(cvar);                                              \
    static const bool check = REXCVAR_GET(jnx_hand_mix_check);                             \
    if (!on) [[unlikely]] {                                                                \
      __imp__##fn(ctx, base);                                                              \
    } else if (check) [[unlikely]] {                                                       \
      Checked(which, #fn, jnxh_##fn, __imp__##fn, ctx, base);                              \
    } else {                                                                               \
      jnxh_##fn(ctx, base);                                                                \
    }                                                                                      \
  }

JNX_ROUND2_SWITCH(sub_82F91670, jnx_hand_mix_91670, 0)
JNX_ROUND2_SWITCH(sub_82F909C8, jnx_hand_mix_909c8, 1)
JNX_ROUND2_SWITCH(sub_82F8E630, jnx_hand_mix_e630, 2)
JNX_ROUND2_SWITCH(sub_82FB8730, jnx_hand_mix_fb8730, 3)
JNX_ROUND2_SWITCH(sub_82F8E5D0, jnx_hand_mix_e5d0, 4)

// the hand voice DSP's inline sub_82F8E5D0 (jnx_hand_mixer.cpp): the same switch; with jnx_hand_mix_check the call
// instead (the switch above compares it); only in the one float mode (the inline code does not set the flush mode as
// the generated function does)
bool JnxHandMixE5d0On() {
#if defined(REX_FPCR_ONE_MODE)
  static const bool on = REXCVAR_GET(jnx_hand_mix_e5d0) && !REXCVAR_GET(jnx_hand_mix_check);
  return on;
#else
  return false;
#endif
}
// jnx_hand_mix_voice2 (jnx_hand_voice_fast.h, jnx_hand_mixer.cpp): only in the one float mode, as the E5D0 inline; with
// jnx_hand_mix_check each vector log2 is also computed lane by lane and compared, the lane-by-lane result kept
bool JnxHandVoice2On() {
#if defined(REX_FPCR_ONE_MODE)
  static const bool on = REXCVAR_GET(jnx_hand_mix_voice2);
  return on;
#else
  return false;
#endif
}
bool JnxHandVoice2Check() {
  static const bool on = REXCVAR_GET(jnx_hand_mix_check);
  return on;
}
void JnxHandVoice2Differs(const float* in, const float* vec, const float* ref) {
  static std::atomic<uint64_t> n{0};
  const uint64_t d = n.fetch_add(1) + 1;
  if (d <= 10 || (d & (d - 1)) == 0) {
    uint32_t a[4], b[4], c[4];
    std::memcpy(a, in, 16);
    std::memcpy(b, vec, 16);
    std::memcpy(c, ref, 16);
    REXLOG_WARN("[hand check] vector log2 differs ({} so far): in {:08X} {:08X} {:08X} {:08X}, vector {:08X} {:08X} "
                "{:08X} {:08X}, lane by lane {:08X} {:08X} {:08X} {:08X}",
                d, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3], c[0], c[1], c[2], c[3]);
  }
}
#endif  // JNX_HAND_ROUND2_PRODUCT
