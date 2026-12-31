// JabulaniNX (2026-12-26, natives N): jnx_hand_mix_lim4's toggle and census log (jnx_hand_lim4.h: what it does).
#include "fifadll_pch.h"

#include "native/jnx_native_prelude.h"
#include "native/jnx_hand_lim4.h"

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_INT32(jnx_hand_mix_lim4, 0, "JabulaniNX",
                     "The hand voice DSP's envelope followers of all channels computed together before its channel "
                     "loop (same bits; jnx_hand_lim4.h): 0 off, 1 on, 2 on and off every 8 s (the census compares "
                     "the two). Also logs the census every 10 s (calls by channel count) while not 0")
    .range(0, 2)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

int JnxLim4Mode() {
#if defined(REX_FPCR_ONE_MODE)
  return REXCVAR_GET(jnx_hand_mix_lim4);
#else
  return 0;  // the hand DSP's other float mode: not checked
#endif
}
bool JnxLim4Census() { return REXCVAR_GET(jnx_hand_mix_lim4) != 0; }  // its own key only: timing sessions pay nothing

namespace jnx_lim4 {
void CensusLog(uint64_t now) {
  Census& c = TheCensus();
  const uint64_t w = c.window.exchange(now, std::memory_order_relaxed);
  if (w == 0 || now <= w) return;
  const double secs = double(now - w) / double(TicksPerSecond());
  uint32_t by[10];
  for (int i = 0; i < 10; ++i) by[i] = c.by_n[i].exchange(0, std::memory_order_relaxed);
  const uint32_t calls = c.calls.exchange(0, std::memory_order_relaxed);
  const uint32_t linked = c.linked.exchange(0, std::memory_order_relaxed);
  const uint32_t pre = c.pre.exchange(0, std::memory_order_relaxed);
  const uint32_t refused = c.refused.exchange(0, std::memory_order_relaxed);
  const uint64_t t_on = c.ticks_on.exchange(0, std::memory_order_relaxed);
  const uint64_t t_off = c.ticks_off.exchange(0, std::memory_order_relaxed);
  const uint32_t n_on = c.calls_on.exchange(0, std::memory_order_relaxed);
  const uint32_t n_off = c.calls_off.exchange(0, std::memory_order_relaxed);
  const double us = 1e6 / double(TicksPerSecond());
  REXLOG_WARN(
      "[lim4] {:.1f} s: {:.0f} calls/s | channels 1:{} 2:{} 3:{} 4:{} 5:{} 6:{} 7:{} 8:{} 9+:{} (0:{}) | linked {} | "
      "precomputed {} ({:.0f} %), refused (overlap) {} | us/call with {:.1f} ({}), without {:.1f} ({})",
      secs, calls / secs, by[1], by[2], by[3], by[4], by[5], by[6], by[7], by[8], by[9], by[0], linked, pre,
      calls ? 100.0 * pre / calls : 0.0, refused, n_on ? us * double(t_on) / n_on : 0.0, n_on,
      n_off ? us * double(t_off) / n_off : 0.0, n_off);
}
}  // namespace jnx_lim4
