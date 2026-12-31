#pragma once
// Force-included in the hand-written files of a recompiled module (cmake/JabulaniRexGlue.cmake, jnx_host_sources).
//
// With RENUT_FIXED_CTX the game's code finds its PPCContext in x27. Host code reaches it through RexGuestCall, which
// the names from DECLARE_REX_FUNC do by themselves; the generated header's REX_CALL_INDIRECT_FUNC does not: it is a
// plain call, right only in generated code. A hook with it (sub_82F9ED90, the audio thread's loop) sent the game into
// sub_831A4300 with whatever the compiler kept in x27 (2026-12-30, test 50a: a closed game 7 s after the start).
#include "fifadll_pch.h"
#if !defined(REX_GUEST_TU)
#undef REX_CALL_INDIRECT_FUNC
#define REX_CALL_INDIRECT_FUNC(x)                                                                     \
  do {                                                                                                \
    const uint32_t jnx_target_ = (uint32_t)(x);                                                       \
    PPCFunc* jnx_func_ = nullptr;                                                                     \
    if ((uint32_t)(jnx_target_ - REX_CODE_BASE) < REX_DISPATCH_CHECK_SIZE) [[likely]]                 \
      jnx_func_ = REX_LOOKUP_FUNC(base, jnx_target_);                                                 \
    if (!jnx_func_) [[unlikely]] {                                                                    \
      ctx.last_indirect_target = jnx_target_;                                                         \
      jnx_func_ = rex::runtime::ResolveIndirectFunction(jnx_target_);                                 \
    }                                                                                                 \
    rex::ppc::CallGuest(jnx_func_, ctx, base);                                                        \
  } while (0)
#endif
