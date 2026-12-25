// JabulaniNX (2026-12-18): the second batch of native (localized) copies of hot game functions, behind one switch.
//
// The copies are generated at build time by tools/native/localize_guest.py with the prefix jnxn_ (no override); this
// file overrides each generated weak alias and calls the copy, or the original (__imp__) when jnx_native_batch is off.
// Picked from the console profile of 2026-12-18 (log 043, a match at 960x540): equal to the originals on the PC harness
// (every run identical) and faster there.
#include "fifadll_pch.h"

#include <rex/cvar.h>

REXCVAR_DEFINE_BOOL(jnx_native_batch, true, "JabulaniNX",
                    "Use the second batch of native copies of hot game functions (off: the recompiled originals)");

namespace {
bool BatchOn() {
  static const bool on = REXCVAR_GET(jnx_native_batch);
  return on;
}
}  // namespace

#define JNX_NATIVE_SWITCH(name)                     \
  DECLARE_REX_FUNC(jnxn_##name);                    \
  DECLARE_REX_FUNC(__imp__##name);                  \
  extern "C" REX_FUNC(name) {                       \
    if (BatchOn())                                  \
      jnxn_##name(ctx, base);                       \
    else                                            \
      __imp__##name(ctx, base);                     \
  }

JNX_NATIVE_SWITCH(sub_82F2BB48)  // harness x2.23
JNX_NATIVE_SWITCH(sub_832D7880)  // x1.16
JNX_NATIVE_SWITCH(sub_82A36CB0)  // x1.42
JNX_NATIVE_SWITCH(sub_826C63B8)  // x1.05
JNX_NATIVE_SWITCH(sub_82EB97B0)  // x1.02, the VP6 decode job (Job Manager)
JNX_NATIVE_SWITCH(sub_82A78728)  // NRO big6 (2026-12-22, the main thread 1.9 %, log of 21 Dec): harness x1.23-1.25, 2500 runs identical
