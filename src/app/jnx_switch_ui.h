// JabulaniNX (2026-12-27): the Switch's buttons in the game's screens. After JohnJames29/NX-Controller-Integration-Guide.
//
// jnx_switch_buttons: the button icons, the small pads and the controller pictures become the Switch's, and "Press START"
// becomes "Press +" in the three languages (locale.big). The game reads
// the pictures from data0.big / data1.big; the read filter (rex/filesystem/read_filter.h) lays ours over the bytes in memory, the
// files on the SD stay as they are. Every picture takes no more bytes than the one it replaces. The menus take their icons
// from .../platform/proxy/art and nothing takes the identical .../platform/xenon/art; the screens that explain the match's
// controls are pointed at the second set (5 letters of a path), so that A and B can differ between the two.
//
// jnx_menu_confirm_a: in the menus the Switch's A accepts and B goes back. The pad driver stays by position
// (input_xbox_layout: B = the Xbox's A), so the match is untouched: the menus alone get their keys through three tables of
// {button, key} pairs in the game DLL (read by sub_82A66670 and sub_82A63868), where keys 3 (accept) and 4 (back) change
// places. The match reads the pad itself.
//
// The training ground's menus (overlay_60: arena, set pieces, D-pad slots; and its questions, overlay_54) are the game's own
// code, not Flash: one object reads the pad for them (made by sub_82D676A8, read by sub_82D74D20) and holds which button
// accepts and which goes back. The same object serves the recorder of set pieces, the free kick taker and the replays, which
// are play: so the two change places only while the training's state machine is in one of its menus (PracticeMenus), looked at
// each time the game reads the pad (rex::input::SetStateFilter; no function of the game is replaced). Icons: overlay_60 stays
// with the menus' set, and the letters the DLL hands to the questions and to the recorder's help are changed (kLetters).
//
// Another release of the game (other file sizes, other bytes in the tables): nothing is changed.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <span>

#include "jnx_switch_ui_data.h"

namespace jnx::switch_ui {

// Lays the patches over `data`, the bytes of kFiles[file] from `offset` on. Returns how many it touched.
inline unsigned Overlay(unsigned file, uint64_t offset, std::span<uint8_t> data, bool confirm_a) {
  const uint64_t end = offset + data.size();
  constexpr uint32_t kLongest = [] {
    uint32_t n = 0;
    for (const Patch& p : kPatches) n = std::max(n, p.size);
    return n;
  }();
  // sorted by file and offset: the first one that can reach into the read
  const uint64_t from = offset > kLongest ? offset - kLongest : 0;
  const Patch* p = std::partition_point(std::begin(kPatches), std::end(kPatches), [&](const Patch& q) {
    return q.file != file ? q.file < file : q.offset < from;
  });
  unsigned touched = 0;
  for (; p != std::end(kPatches) && p->file == file && p->offset < end; ++p) {
    if (p->when != 0 && (p->when == 1) != confirm_a) continue;
    const uint64_t a = std::max<uint64_t>(offset, p->offset);
    const uint64_t b = std::min<uint64_t>(end, uint64_t(p->offset) + p->size);
    if (a >= b) continue;
    uint8_t* to = data.data() + (a - offset);
    if (p->old >= 0 && *to != uint8_t(p->old)) continue;
    std::memcpy(to, kBlob + p->blob + (a - p->offset), size_t(b - a));
    ++touched;
  }
  return touched;
}

// The three tables of the game DLL: pairs of big-endian words. Button 1 (the right one) gives key 4 (back) at +0x0C and
// button 3 (the bottom one) key 3 (accept) at +0x1C.
inline constexpr uint32_t kMenuKeyTables[] = {0x8391B410u, 0x8391B498u, 0x8391B4F8u};
inline constexpr uint8_t kMenuKeysGame[32] = {0, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0, 1, 0, 0, 0, 4,
                                              0, 0, 0, 2, 0, 0, 0, 6, 0, 0, 0, 3, 0, 0, 0, 3};

// Swaps the two keys if the table is the one we know.
inline bool SwapMenuKeys(uint8_t* table) {
  if (std::memcmp(table, kMenuKeysGame, sizeof(kMenuKeysGame)) != 0) return false;
  table[0x0F] = 3;
  table[0x1F] = 4;
  return true;
}

// The training's menus. Both objects are made once, when the game starts.
inline constexpr uint32_t kGameRoot = 0x83A4648Cu;       // -> the object with the pad reader at +40
inline constexpr uint32_t kPracticeMachine = 0x83A464B4u;  // -> the training's state machine
inline constexpr uint32_t kPadReaderVtable = 0x824562B8u, kPracticeMachineVtable = 0x8243ADCCu;
inline constexpr uint32_t kPadAccept = 36, kPadBack = 40;  // fields of the pad reader: 3 (the bottom button) and 1 (the right one)

// The states that wait for "accept" or "back" (sub_82CB1F98's table, events 2 and 3) in a menu or a question. Left out: 59, the
// recorder, where the two buttons choose a player and record.
inline constexpr bool PracticeMenu(uint32_t state) {
  switch (state) {
    case 12:  // question: leave without saving the set piece
    case 15:  // the arena's menu
    case 19:  // notice: sign in
    case 21:  // set pieces
    case 28:  // create a set piece
    case 34:  // choose the region
    case 43:  // edit a set piece
    case 46:  // the D-pad's slots
    case 52:  // save slot
    case 53:  // notice: empty set piece
    case 62:  // question: overwrite
    case 67:  // practice match
    case 87:  // question: leave for the start menu
      return true;
    default:
      return false;
  }
}

// Sets which button accepts and which goes back in the pad reader, and writes only when that changes. The match reads the two
// fields in two places alone, the free kick taker (overlay_65; the root's byte 150 while it shows) and the replays (the reader's
// byte 44 is 0 while one runs): in both they are the game's own whatever the state machine says, so a training left in an odd
// way cannot change the match. `memory`: word(address), byte(address), set(address, value). Returns whether it wrote.
template <class Memory>
bool UpdatePracticePad(Memory&& memory, uint32_t root, uint32_t machine, uint32_t reader) {
  const uint32_t state = memory.word(machine + 52);
  const bool menu = state && PracticeMenu(memory.word(state + 4)) && !memory.byte(root + 150) && memory.byte(reader + 44);
  const uint32_t accept = menu ? 1 : 3, back = menu ? 3 : 1;
  const uint32_t now = memory.word(reader + kPadAccept);
  if (now == accept || now + memory.word(reader + kPadBack) != 4) return false;  // as it should be, or not the pair we know
  memory.set(reader + kPadAccept, accept);
  memory.set(reader + kPadBack, back);
  return true;
}

// The letters of the buttons in the DLL's constants: `at` is the letter's place in `text`, the constant as the game has it.
struct Letter {
  uint32_t address;
  const char* text;
  uint8_t at[2];  // 0xFF: none
};
inline constexpr Letter kLetters[] = {
    {0x823B74ACu, "|EmptySetPieceBodyText|A||%s", {23, 0xFF}},
    {0x823B778Cu, "|UserShouldLoginBodyText|A||%s", {25, 0xFF}},
    {0x823B75D8u, "LostSetPieceConfirmation|LostSetPieceConfirmationBodyText|A||%s|B||%s", {58, 64}},
    {0x823B7638u, "OverwriteSetPieceConfirmation|OverwriteSetPieceConfirmationBodyText|A||%s|B||%s", {68, 74}},
    {0x823B7698u, "GotoStartMenuConfirmationTitle|GotoStartMenuConfirmationBodyText|A||%s|B||%s", {65, 71}},
    {0x8246E654u, "B", {0, 0xFF}},  // the recorder's help: record / stop
    {0x8246E748u, "A", {0, 0xFF}},  // the recorder's help: choose a player
};

inline bool LetterKnown(const uint8_t* text, const Letter& l) { return std::memcmp(text, l.text, std::strlen(l.text) + 1) == 0; }

// A <-> B at the letter's places.
inline void SwapLetter(uint8_t* text, const Letter& l) {
  for (const uint8_t at : l.at)
    if (at != 0xFF) text[at] ^= 'A' ^ 'B';
}

void Install();  // jnx_switch_ui.cpp: call once the config is loaded

}  // namespace jnx::switch_ui
