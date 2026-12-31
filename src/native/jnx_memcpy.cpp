// JabulaniNX (2026-12-19, NRO big5): the game's two memcpy functions as the host's memcpy.
//
// sub_82827178: the XDK C runtime memcpy (tools/natives_find.py: the same instructions as ssasr-nx's native 8216F670,
// exact registers r1 and r3). Log 059 (big4): 3.0 % of the EA mixer thread, 1.4 % of the render thread, 0.6 % of a Job
// Manager, 0.4 % of the main thread.
// sub_82833540: the other C runtime memcpy (natives_find: "C runtime memcpy", exact r3), so far its localized copy
// (jnxn_): 0.9 % of the main thread, 0.8 % of the render thread, 0.7 % of the front end's.
//
// Both copy r5 bytes from r4 to r3 and return r3; the generated originals keep r14-r31 (saved and restored) and leave
// the volatile registers as scratch, which no caller reads (the ABI; the natives' exact sets above). The host copy
// runs only where the result is the same bytes by construction:
// - both ranges inside one region of the guest window (no 4 GB wrap, no step from one view into another, not the
//   0xE0000000 view's last page, which wraps to physical page 0);
// - the ranges do not overlap, with the physical views (0x7F000000, 0xA0000000, 0xC0000000, 0xE0000000: the same
//   memory) folded onto one another, since the originals copy forwards and an overlap would differ;
// - sub_82827178's byte tail steps by a global (0x838F2E50) that is 1 in the game: anything else declines.
// Anything else runs the original. jnx_native_memcpy = false in the toml: the originals everywhere, as big4.
#include "fifadll_pch.h"

#include <rex/cvar.h>

#include <cstring>

#include "jnx_store_cards.h"

REXCVAR_DEFINE_BOOL(jnx_native_memcpy, true, "JabulaniNX",
                    "The game's two memcpy functions (sub_82827178, sub_82833540) as the host's memcpy; false: the "
                    "recompiled originals")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {

bool NativeOn() {
  static const bool on = REXCVAR_GET(jnx_native_memcpy);
  return on;
}

// The region of a guest address and its place in a common space: virtual memory as it is, the physical views folded
// onto the physical offset (bit 40 set).
struct Where {
  uint32_t region;
  uint64_t key;
};

inline Where Locate(uint32_t a) {
  if (a >= 0xE0000000u) return {5, (1ull << 40) + (a - 0xE0000000u) + 0x1000u};
  if (a >= 0xC0000000u) return {4, (1ull << 40) + (a - 0xC0000000u)};
  if (a >= 0xA0000000u) return {3, (1ull << 40) + (a - 0xA0000000u)};
  if (a >= 0x80000000u) return {2, a};
  if (a >= 0x7F000000u) return {1, (1ull << 40) + (a - 0x7F000000u)};
  return {0, a};
}

// True when the copy of n (> 0) bytes from src to dst can be the host's memcpy.
inline bool Plain(uint32_t dst, uint32_t src, uint32_t n) {
  if (uint64_t(dst) + n > 0x100000000ull || uint64_t(src) + n > 0x100000000ull) return false;
  const Where d0 = Locate(dst), d1 = Locate(dst + n - 1u);
  const Where s0 = Locate(src), s1 = Locate(src + n - 1u);
  if (d0.region != d1.region || s0.region != s1.region) return false;
  if (dst + n - 1u >= 0xFFFFF000u || src + n - 1u >= 0xFFFFF000u) return false;  // the wrapping last page
  return d0.key + n <= s0.key || s0.key + n <= d0.key;
}

inline uint32_t LoadBe32(const uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, base + a, 4);
  return __builtin_bswap32(v);
}

}  // namespace

// The glitch watch (jnx_glitch_watch.cpp, jnx_analisis): host copies into the physical views, and copies that
// reach the 0xE0000000 view's wrapping last page (those always run the original).
namespace jnx::glitch {
bool On();
void NoteCopy(uint32_t dst, uint32_t src, uint32_t n, bool host);
}  // namespace jnx::glitch

DECLARE_REX_FUNC(__imp__sub_82827178);
extern "C" REX_FUNC(sub_82827178) {
  if (NativeOn()) {
    const uint32_t dst = ctx.r3.u32, src = ctx.r4.u32, n = ctx.r5.u32;
    if (n == 0) return;
    const bool host = Plain(dst, src, n) && LoadBe32(base, 0x838F2E50u) == 1u;
    if (jnx::glitch::On()) jnx::glitch::NoteCopy(dst, src, n, host);
    if (host) {
      std::memcpy(base + dst, base + src, n);
      jnx::MarkCards(dst, n);
      return;  // r3 = dst, unchanged
    }
  }
  __imp__sub_82827178(ctx, base);
}

DECLARE_REX_FUNC(jnxn_sub_82833540);
extern "C" REX_FUNC(sub_82833540) {
  if (NativeOn()) {
    const uint32_t dst = ctx.r3.u32, src = ctx.r4.u32, n = ctx.r5.u32;
    if (n == 0) return;
    const bool host = Plain(dst, src, n);
    if (jnx::glitch::On()) jnx::glitch::NoteCopy(dst, src, n, host);
    if (host) {
      std::memcpy(base + dst, base + src, n);
      jnx::MarkCards(dst, n);
      return;
    }
  }
  jnxn_sub_82833540(ctx, base);
}
