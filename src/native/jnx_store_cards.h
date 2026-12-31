// JabulaniNX: the store cards (rex/system/xmemory.h, JNX_STORE_CARDS) for host code that writes guest memory the
// renderer may keep a copy of (geometry, indices, textures). Call after the bytes are written. Nothing with
// JNX_STORE_CARDS off. Functions that write only the stack, audio buffers or their own objects need no mark: no copy
// of the renderer is made from those bytes, and a page's card only speaks for the bytes a copy was made from.
#pragma once

#include <cstddef>
#include <cstdint>

#include <rex/system/xmemory.h>

namespace jnx {
inline void MarkCards([[maybe_unused]] uint32_t guest, [[maybe_unused]] uint32_t bytes) {
#if !defined(REX_STORE_CARDS_OFF)
  // Most calls find their pages' cards zero already (nothing of the renderer's proven there): one look, no barrier.
  const uint8_t* const cards = rex::memory::g_store_cards;
  if (!cards || !bytes) return;
  const uint32_t last = uint32_t((uint64_t(guest) + bytes - 1) >> 12) & 0xFFFFFu;
  __asm__ volatile("" ::: "memory");
  uint32_t set = 0;
  for (uint32_t page = guest >> 12; page <= last; ++page) set |= cards[page];
  if (!set) return;
#if defined(__aarch64__)
  __asm__ volatile("dmb ishst" ::: "memory");  // the bytes before their card, as MarkExportWrite does
#endif
  rex::memory::MarkStoreCards(guest, bytes);
#endif
}
inline void MarkCardsHost([[maybe_unused]] const void* host, [[maybe_unused]] size_t bytes) {
#if !defined(REX_STORE_CARDS_OFF)
#if defined(__aarch64__)
  __asm__ volatile("dmb ishst" ::: "memory");
#endif
  rex::memory::MarkStoreCardsHost(host, bytes);
#endif
}
}  // namespace jnx
