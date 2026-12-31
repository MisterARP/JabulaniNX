// JabulaniNX 0.9.9: content the game locks behind the World Cup mode, available from the start.
//
// The game keeps what a player has unlocked as bits in each profile (4 profiles, 0x1FD0 bytes each, the bits at
// +0x1F08) and asks for one with sub_82C87DE8(object, unlockable id): true when any profile has the bit. Every lock of
// the menus goes through it. The ids are the rows of the disc's own "unlockables" table (fifa_ng_db.db):
//   220-223  the match types Round of 16, Quarter-final, Semi-final and Final of Kick-Off (item type 11)
//   218      the Classic XI team (item type 8, team 111205)
//   219      the adidas Ultimate 11 team (item type 8, team 112190), a code from EA's site
//
// This is the whole function, with those ids answered "unlocked" when their key is on. It only answers: nothing is
// written to the profile, so the saves stay as they are and with the keys off the game's own locks are back. The bit
// the game sets for a real win is written elsewhere (sub_82C87E38) and is not touched.
//
// The function is a leaf and enters no game code. Its generated callers must call sub_82C87DE8, not __imp__sub_82C87DE8
// or an inlined copy (tools/hooked_list.py lists it for post_codegen.py's direct_calls step).
#include "fifadll_pch.h"

#include <rex/cvar.h>

#include <cstdint>

REXCVAR_DEFINE_BOOL(jnx_unlock_match_types, true, "JabulaniNX",
                    "Kick-Off: Round of 16, Quarter-final, Semi-final and Final available from the start")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_unlock_classic_xi, true, "JabulaniNX", "The Classic XI team available from the start")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(jnx_unlock_adidas_u11, true, "JabulaniNX",
                    "The adidas Ultimate 11 team available from the start (EA gave its code on a web site)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {
bool OpenFromTheStart(uint32_t id) {
  switch (id) {
    case 218:
      return REXCVAR_GET(jnx_unlock_classic_xi);
    case 219:
      return REXCVAR_GET(jnx_unlock_adidas_u11);
    case 220:
    case 221:
    case 222:
    case 223:
      return REXCVAR_GET(jnx_unlock_match_types);
    default:
      return false;
  }
}
}  // namespace

extern "C" REX_FUNC(sub_82C87DE8) {
  const uint32_t id = ctx.r4.u32;
  uint64_t unlocked = OpenFromTheStart(id) ? 1 : 0;
  if (!unlocked) {
    const uint32_t profiles = REX_LOAD_U32(ctx.r3.u32 + 4);
    const uint32_t bit = 1u << (id & 31);
    for (uint32_t p = 0; p < 4; ++p) {
      if (REX_LOAD_U32(profiles + p * 0x1FD0 + 0x1F08 + (id >> 5) * 4) & bit) unlocked = 1;
    }
  }
  ctx.r3.u64 = unlocked;
}
