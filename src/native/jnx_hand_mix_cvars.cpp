// JabulaniNX: the cvars of the mixer rewrites added after the big6b profile (their own file, so jnx_hand.cpp, whose
// functions the profile covers, stays as it was).

#include <rex/cvar.h>

REXCVAR_DEFINE_BOOL(jnx_hand_mix_env, true, "JabulaniNX",
                    "inside jnx_hand_mixer's sub_82F97B98: its envelope followers' fmadds/fadds (64 a voice, one serial "
                    "chain) as a double product plus add and a single add, without the double fused op and the "
                    "conversions (exact: single operands; the same bits); false: as big6b")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

bool JnxHandMixEnvCvar() { return REXCVAR_GET(jnx_hand_mix_env); }
