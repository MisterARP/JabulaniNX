// JabulaniNX (2026-12-27): the Switch's buttons in the game's screens (jnx_switch_ui.h).
#include "jnx_switch_ui.h"

#include <rex/cvar.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/read_filter.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/string/utf8.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/system/xmodule.h>

#if defined(__SWITCH__)
#define JNX_SWITCH_UI_DEFAULT true
#else
#define JNX_SWITCH_UI_DEFAULT false
#endif

REXCVAR_DEFINE_BOOL(jnx_switch_buttons, JNX_SWITCH_UI_DEFAULT, "JabulaniNX",
                    "The game's button icons and controller pictures as the Switch's (over the files as they are read; "
                    "the files stay as they are)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_BOOL(jnx_menu_confirm_a, JNX_SWITCH_UI_DEFAULT, "JabulaniNX",
                    "In the menus the Switch's A accepts and B goes back; the match's controls do not change. false: B "
                    "accepts and A goes back, by position as on the Xbox pad")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace jnx::switch_ui {
namespace {

bool g_buttons = false;
bool g_confirm_a = false;
std::atomic<bool> g_keys_pending{false};
std::atomic<bool> g_practice{false};  // the training's letters are changed: its buttons follow

// The letters the DLL hands to the training's screens. All or none: icons and buttons go together. They are constants, in
// pages the loader leaves read only.
void TrySwapPracticeLetters(rex::memory::Memory* memory) {
  for (const Letter& l : kLetters) {
    auto* heap = memory->LookupHeap(l.address);
    uint32_t protect = 0;
    if (!heap || !heap->QueryProtect(l.address, &protect) || !protect ||
        !LetterKnown(memory->TranslateVirtual<uint8_t*>(l.address), l)) {
      REXLOG_ERROR("[switch ui] training menus: no known text at {:08X}; they stay as they are", l.address);
      return;
    }
  }
  constexpr uint32_t kWrite = rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite;
  size_t done = 0;
  for (const Letter& l : kLetters) {
    auto* heap = memory->LookupHeap(l.address);
    const uint32_t size = uint32_t(std::strlen(l.text)) + 1;
    uint32_t old = 0;
    if (!heap->Protect(l.address, size, kWrite, &old)) break;
    SwapLetter(memory->TranslateVirtual<uint8_t*>(l.address), l);
    heap->Protect(l.address, size, old);
    ++done;
  }
  if (done != std::size(kLetters)) {
    REXLOG_ERROR("[switch ui] training menus: only {} of {} texts changed", done, std::size(kLetters));
    return;
  }
  g_practice.store(true, std::memory_order_release);
  REXLOG_INFO("[switch ui] training menus: A accepts, B goes back");
}

// The game DLL is the one that reads the .big files, so its first read of one finds the DLL loaded; before that (or
// without it) this leaves the tables for the next read.
void TrySwapMenuKeys() {
  auto* kernel = REX_KERNEL_STATE();
  if (!kernel || !kernel->GetModule("fifadllzf.xex", true)) return;
  if (!g_keys_pending.exchange(false)) return;
  unsigned done = 0;
  for (const uint32_t address : kMenuKeyTables) {
    auto* heap = kernel->memory()->LookupHeap(address);
    uint32_t protect = 0;
    if (!heap || !heap->QueryProtect(address, &protect) || !protect) continue;
    done += SwapMenuKeys(kernel->memory()->TranslateVirtual<uint8_t*>(address));
  }
  if (done == std::size(kMenuKeyTables))
    REXLOG_INFO("[switch ui] menus: A accepts, B goes back");
  else
    REXLOG_ERROR("[switch ui] menu keys: {} of {} tables changed (another release of the game?)", done,
                 std::size(kMenuKeyTables));
  if (g_buttons) TrySwapPracticeLetters(kernel->memory());  // without our icons the letters would not match
}

struct GuestMemory {
  rex::memory::Memory* memory;
  uint32_t word(uint32_t address) const { return *memory->TranslateVirtual<rex::be<uint32_t>*>(address); }
  uint8_t byte(uint32_t address) const { return *memory->TranslateVirtual<uint8_t*>(address); }
  void set(uint32_t address, uint32_t value) const { *memory->TranslateVirtual<rex::be<uint32_t>*>(address) = value; }
};

// Before the game takes the pad's state: which button accepts in the training, by where its state machine is.
void OnPad(uint32_t, rex::input::X_INPUT_STATE*) {
  if (!g_practice.load(std::memory_order_acquire)) return;
  const GuestMemory guest{REX_KERNEL_STATE()->memory()};
  const uint32_t machine = guest.word(kPracticeMachine), root = guest.word(kGameRoot);
  if (!machine || !root) return;  // the machine is made by the pad reader's maker: with it, the reader is there or about to be
  const uint32_t reader = guest.word(root + 40);
  static std::atomic<uint32_t> known{0};  // the reader once seen whole
  if (reader != known.load(std::memory_order_relaxed)) {
    auto* heap = reader ? guest.memory->LookupHeap(reader) : nullptr;
    uint32_t protect = 0;
    if (!heap || (reader & 3) || !heap->QueryProtect(reader, &protect) || !protect) return;
    if (guest.word(reader) != kPadReaderVtable || guest.word(machine) != kPracticeMachineVtable) return;
    known.store(reader, std::memory_order_relaxed);
  }
  UpdatePracticePad(guest, root, machine, reader);
}

void OnRead(rex::filesystem::Entry& entry, uint64_t offset, std::span<uint8_t> data) {
  const size_t size = entry.size();
  for (unsigned i = 0; i < std::size(kFiles); ++i) {
    if (size != kFiles[i].size || !rex::string::utf8_equal_case(entry.name(), kFiles[i].name)) continue;
    if (g_keys_pending.load(std::memory_order_relaxed)) TrySwapMenuKeys();
    if (g_buttons) Overlay(i, offset, data, g_confirm_a);
    return;
  }
}

}  // namespace

void Install() {
  g_buttons = REXCVAR_GET(jnx_switch_buttons);
  g_confirm_a = REXCVAR_GET(jnx_menu_confirm_a);
  g_keys_pending = g_confirm_a;
#if defined(__SWITCH__)
  rex::cvar::SetFlagByName("input_ui_accept_by_letter", g_confirm_a ? "true" : "false");
#endif
  if (g_buttons || g_confirm_a) rex::filesystem::SetReadFilter(&OnRead);
  if (g_buttons && g_confirm_a) rex::input::SetStateFilter(&OnPad);
}

}  // namespace jnx::switch_ui
