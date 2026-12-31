// JabulaniNX: the PC test harness of the localized copies (tools/native/localize_guest.py).
//
// For each function of harness_list.inc and each seed, the original (sub_X, the generated code) and the copy
// (local_sub_X) run from the same registers over the same guest memory, each in its own 4 GB arena. Guest memory is
// made on demand: the first touch of a page commits it and fills it from (seed, page address) only, so both arenas see
// the same contents wherever they read. The words are a mix of small integers, floats, pointers into one 1 MB window
// and raw bits, so the functions follow their real paths (loops of sane length, structures that point to more
// structures) as well as odd ones (NaN, infinities, denormals).
//
// After both runs: the same pages touched, the same bytes in every page, the same PPCContext (every register, lr,
// fpscr...) and the same host MXCSR. Anything else is a failure, printed with the seed. Then each runs again from the
// initial memory, timed.
//
//   jnx_native_harness [seeds=2000] [timed_runs=20] [first_seed=1] [name filter|all] [nonan]
#include "fifadll_pch.h"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <thread>
#include <utility>
#include <array>
#include <vector>
#include <atomic>
#include <algorithm>
#include <immintrin.h>

#define HARNESS_FUNC(name) \
  extern "C" void name(PPCContext&, uint8_t*); \
  extern "C" void local_##name(PPCContext&, uint8_t*);
#include "harness_list.inc"
#undef HARNESS_FUNC

// a debugging aid: a copy built with harness_trace calls records every value it writes
struct TraceEntry {
  int id;
  uint8_t bytes[16];
};
std::vector<TraceEntry> g_trace[2];
int g_trace_sel = 0;
extern "C" void harness_trace(int id, const void* p, size_t n) {
  TraceEntry e{id, {}};
  std::memcpy(e.bytes, p, n < 16 ? n : 16);
  if (g_trace[g_trace_sel].size() < 1000000) g_trace[g_trace_sel].push_back(e);
}

#if defined(JNX_LIM4_HARNESS)
// The hand voice DSP (jnx_hand_mixer.cpp) asks the game's switches through these; here as the default toml sets them
// (jnx_hand_mix_e5d0 = true, jnx_hand_mix_voice2 = true, jnx_hand_mix_check off, jnx_mix_silent = 0).
uint32_t g_jnx_mix_voices = 0;
bool JnxHandMixE5d0On() { return true; }
bool JnxHandVoice2On() { return true; }
bool JnxHandVoice2Check() { return false; }
int JnxMixSilentMode() { return 0; }
void JnxMixSilent(PPCContext&, uint8_t*, int, void (*)(PPCContext&, uint8_t*)) { std::abort(); }  // mode 0: never
#endif

namespace {

constexpr uint64_t kArenaSize = 0x100000000ull + 0x10000ull;  // + the Win32 physical window's 0x1000 offset
constexpr uint32_t kPage = 0x1000;
constexpr uint32_t kDataWindow = 0x40000000u;  // the pointers in generated memory point here
constexpr uint32_t kStackTop = 0x70080000u;

struct Arena {
  uint8_t* base = nullptr;
  std::vector<uint8_t> committed;  // one byte per guest page
  std::vector<uint32_t> list;      // the committed pages, in order
};

Arena g_arena[2];
uint64_t g_seed = 1;
std::atomic<uint64_t> g_progress{0};

uint64_t Mix(uint64_t x) {
  x ^= x >> 33;
  x *= 0xff51afd7ed558ccdull;
  x ^= x >> 33;
  x *= 0xc4ceb9fe1a85ec53ull;
  x ^= x >> 33;
  return x;
}

bool g_no_nan = false;  // 5th argument "nonan": no NaN, infinity or denormal in memory or registers
bool g_self = false;  // 6th argument "self": the original against itself (is the test deterministic?)
// 7th argument "abi": a hand-written function (src/native/jnx_hand_*.cpp) is held to the calling convention only: the
// registers a caller keeps (r1, r2, r13-r31, f14-f31, v64-v127, cr2-cr4, lr), r3, the floating-point mode and guest
// memory outside the stack below the caller's r1 (the function's own frame and its callees'). The volatile registers
// are copied from the original's context before the comparison.
bool g_abi = false;
constexpr uint32_t kAbiStackBytes = 0x40000;  // the frames below kStackTop the comparison leaves out

// The registers a caller keeps: a hand-written function never touches them, and the original restores them from its
// frame, where random guest memory's wild pointers may have stored (a pointer into the stack): those must equal what
// they were on entry, whatever the original's restore read back.
void AbiMask(const PPCContext& init, PPCContext& from, PPCContext& to) {
  from.lr = init.lr;
  for (int i = 0; i < 18; ++i) (&from.r14)[i] = (&init.r14)[i];
  for (int i = 0; i < 18; ++i) (&from.f14)[i] = (&init.f14)[i];
  for (int i = 0; i < 64; ++i) (&from.v64)[i] = (&init.v64)[i];
  if (g_self) {  // the original against itself: its restores read the same frames
    for (int i = 0; i < 18; ++i) (&to.r14)[i] = (&init.r14)[i];
    for (int i = 0; i < 18; ++i) (&to.f14)[i] = (&init.f14)[i];
    for (int i = 0; i < 64; ++i) (&to.v64)[i] = (&init.v64)[i];
    from.lr = to.lr = init.lr;
  }
  PPCRegister* const vol_r[] = {&to.r0, &to.r4, &to.r5, &to.r6, &to.r7, &to.r8, &to.r9, &to.r10, &to.r11, &to.r12};
  const PPCRegister* const vol_rf[] = {&from.r0, &from.r4, &from.r5, &from.r6, &from.r7, &from.r8, &from.r9, &from.r10,
                                       &from.r11, &from.r12};
  for (size_t i = 0; i < 10; ++i) *vol_r[i] = *vol_rf[i];
  for (int i = 0; i < 14; ++i) (&to.f0)[i] = (&from.f0)[i];
  for (int i = 0; i < 64; ++i) (&to.v0)[i] = (&from.v0)[i];
  to.ctr = from.ctr;
  to.xer = from.xer;
  to.cr0 = from.cr0;
  to.cr1 = from.cr1;
  to.cr5 = from.cr5;
  to.cr6 = from.cr6;
  to.cr7 = from.cr7;
  to.vscr_sat = from.vscr_sat;
}

uint32_t FloatBits(uint64_t h) {
  // mostly [-4, 4), sometimes the edges
  switch (g_no_nan ? 3 : h % 16) {
    case 0: return 0x7FC00000u | uint32_t(h >> 40 & 0x3FFFFF);  // NaN with a payload
    case 1: return uint32_t(h >> 32) & 0x807FFFFFu;              // denormal or zero
    case 2: return (h & 0x100) ? 0xFF800000u : 0x7F800000u;      // infinities
    default: {
      float f = float(double(int64_t(h >> 11) % 8000000) / 1000000.0 - 4.0);
      uint32_t u;
      std::memcpy(&u, &f, 4);
      return u;
    }
  }
}

uint32_t Word(uint64_t h) {
  switch ((h >> 60) % 4) {
    case 0: return uint32_t(h >> 8) % 32;
    case 1: return FloatBits(h);
    case 2: return kDataWindow + (uint32_t(h >> 8) & 0xFFFF0u);
    default: return uint32_t(h >> 16) & 0xFFFFu;  // raw bits, short of a count that would loop for minutes
  }
}

void FillPage(uint8_t* host, uint32_t guest_page) {
  for (uint32_t i = 0; i < kPage; i += 4) {
    uint32_t w = Word(Mix(g_seed * 0x9E3779B97F4A7C15ull ^ (uint64_t(guest_page) + i)));
    w = _byteswap_ulong(w);  // guest memory is big-endian
    std::memcpy(host + i, &w, 4);
  }
}

bool Commit(Arena& a, uint64_t offset) {
  uint64_t page = offset & ~uint64_t(kPage - 1);
  uint32_t idx = uint32_t(page / kPage);
  if (idx >= a.committed.size() || a.committed[idx]) return false;
  a.committed[idx] = 1;  // marked first: a thread killed after this point leaves a mark that Reset's scan finds
  if (!VirtualAlloc(a.base + page, kPage, MEM_COMMIT, PAGE_READWRITE)) {
    a.committed[idx] = 0;
    return false;
  }
  a.list.push_back(idx);  // never allocates (the capacity is reserved)
  // the guest address of this host page (the physical window above 0xE0000000 sits 0x1000 higher)
  FillPage(a.base + page, uint32_t(page));
  return true;
}

// (2026-12-26) the same host stack below each run: the original and the copy run one after the other on the seed's
// thread, so a host local read before it is written (seen as the same function giving two results in "self" mode,
// 82F94838) would read the first run's leftovers in the second. A fixed pattern under both makes them equal.
[[gnu::noinline]] void ScrubStack() {
  volatile uint8_t buf[1u << 20];
  std::memset(const_cast<uint8_t*>(buf), 0xA5, sizeof(buf));
  __asm__ __volatile__("" : : "r"(buf) : "memory");
}

LONG CALLBACK OnFault(EXCEPTION_POINTERS* e) {
  if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
  auto addr = reinterpret_cast<uint8_t*>(e->ExceptionRecord->ExceptionInformation[1]);
  for (Arena& a : g_arena) {
    if (addr >= a.base && addr < a.base + kArenaSize) {
      if (Commit(a, uint64_t(addr - a.base))) return EXCEPTION_CONTINUE_EXECUTION;
    }
  }
  return EXCEPTION_CONTINUE_SEARCH;
}

// (2026-12-26) a seed's thread killed as endless (TerminateThread) may stop inside Commit, after marking a page
// committed but before listing it: that page would then keep an old seed's contents in one arena only (seen as one
// word differing between two runs of the same function, 82F94838 "self"). Reset therefore also scans the marks for
// pages missing from the list (cheap: a byte a page) and counts them; the list's capacity is reserved up front so that
// the fault handler never allocates (a thread killed inside the heap would leave its lock taken: the hang of the
// first 500-seed run).
uint64_t g_stray_pages = 0;
void Reset(Arena& a) {
  for (uint32_t idx : a.list) {
    VirtualFree(a.base + uint64_t(idx) * kPage, kPage, MEM_DECOMMIT);
    a.committed[idx] = 0;
  }
  a.list.clear();
  const uint8_t* m = a.committed.data();
  const size_t n = a.committed.size();
  for (size_t i = 0; i < n; i += 8) {
    uint64_t w;
    std::memcpy(&w, m + i, 8);
    if (!w) [[likely]] continue;
    for (size_t k = i; k < i + 8 && k < n; ++k) {
      if (!a.committed[k]) continue;
      VirtualFree(a.base + uint64_t(k) * kPage, kPage, MEM_DECOMMIT);
      a.committed[k] = 0;
      ++g_stray_pages;
    }
  }
}

void Refill(Arena& a) {
  for (uint32_t idx : a.list) FillPage(a.base + uint64_t(idx) * kPage, idx * kPage);
}

uint32_t ArgWord(uint64_t h) {
  switch (h % 6) {
    case 0: return kDataWindow + (uint32_t(h >> 8) & 0xFFF80u);  // 128-byte aligned
    case 1: return kDataWindow + (uint32_t(h >> 8) & 0xFFFF0u);
    case 2: return (uint32_t(h >> 8) % 9) * 64;                  // a sample count the vector paths take
    case 3: return uint32_t(h >> 8) % 64;
    case 4: return (uint32_t(h >> 8) % 65) * 8;
    default: return uint32_t(h >> 8) % 4096;
  }
}

void InitContext(PPCContext& c, uint32_t mxcsr) {
  std::memset(&c, 0, sizeof(c));
  new (&c) PPCContext();
  uint64_t h = Mix(g_seed * 31 + 7);
  PPCRegister* gpr[] = {&c.r0, &c.r2, &c.r3, &c.r4, &c.r5, &c.r6, &c.r7, &c.r8, &c.r9, &c.r10, &c.r11, &c.r12,
                        &c.r13, &c.r14, &c.r15, &c.r16, &c.r17, &c.r18, &c.r19, &c.r20, &c.r21, &c.r22, &c.r23,
                        &c.r24, &c.r25, &c.r26, &c.r27, &c.r28, &c.r29, &c.r30, &c.r31};
  for (PPCRegister* r : gpr) {
    h = Mix(h + 1);
    r->u64 = ArgWord(h);
  }
  c.r1.u64 = kStackTop;
  PPCRegister* fpr[] = {&c.f0, &c.f1, &c.f2, &c.f3, &c.f4, &c.f5, &c.f6, &c.f7, &c.f8, &c.f9, &c.f10, &c.f11,
                        &c.f12, &c.f13, &c.f14, &c.f15, &c.f16, &c.f17, &c.f18, &c.f19, &c.f20, &c.f21, &c.f22,
                        &c.f23, &c.f24, &c.f25, &c.f26, &c.f27, &c.f28, &c.f29, &c.f30, &c.f31};
  for (PPCRegister* r : fpr) {
    h = Mix(h + 1);
    uint32_t u = FloatBits(h);
    float f;
    std::memcpy(&f, &u, 4);
    r->f64 = double(f);
  }
  h = Mix(h + 1);
  c.lr = 0x82000000u + uint32_t(h & 0xFFFFFC);
  c.fpscr.csr = mxcsr;
}

// What a function's callers always pass where the random registers would make it loop without end (the game's own
// calls, from their code): the loop's exit compares for equality.
bool Commit(Arena& a, uint64_t offset);

// a word of guest memory, the same in both arenas (its page committed with the fill first)
void Poke32(uint32_t ea, uint32_t v) {
  for (Arena& a : g_arena) {
    Commit(a, ea);
    uint32_t w = _byteswap_ulong(v);
    std::memcpy(a.base + ea, &w, 4);
  }
}

// (2026-12-23) the mixer FFT's scratch allocator (sub_82F91670 / sub_82F909C8 call its object's virtual function 1 at
// the start, r3 the object and r4 the size, and its function 3 at the end): a block that depends on both arguments, so a copy
// that called it with stale registers would write somewhere else. Reached through the indirect-call table, whose slot
// for kAllocTarget (and kAllocTarget + 0x10: the free, its function 3) Constrain fills with this function.
constexpr uint32_t kAllocTarget = 0x82650010u;
void HarnessAllocStub(PPCContext& c, uint8_t* base) {
  (void)base;
  c.r3.u64 = 0x40F00000u + ((c.r4.u32 + c.r3.u32 * 3u) & 0x3FF80u);
}

void PokeIndirect(uint32_t target, PPCFunc* f) {
  const uint64_t slot = REX_IMAGE_BASE + REX_IMAGE_SIZE + uint64_t(target - REX_CODE_BASE) * 2;
  for (Arena& a : g_arena) {
    Commit(a, slot);
    std::memcpy(a.base + slot, &f, sizeof(f));
  }
}

std::array<std::atomic<uint64_t>, 6>& TheCoverage94D8() {
  static std::array<std::atomic<uint64_t>, 6> c{};
  return c;
}

void Constrain(const char* name, PPCContext& c) {
  uint64_t h = Mix(g_seed * 131 + 5);
  if (!std::strcmp(name, "sub_82A81E50")) {
    // a model as the game has one: r3+32 -> M, M+0 the bone count, M+12 the list of bone indices (below 150, the
    // visited bytes and the 64-byte inverse table on the stack are 150 long; -1: none), M+16 the flag bytes.
    // Random indices would write those tables far past their end, over the frame's saved registers.
    uint32_t model = kDataWindow + (uint32_t(h >> 8) & 0xFF80u);
    uint32_t m = kDataWindow + 0x20000u + (uint32_t(h >> 24) & 0xFF80u);
    uint32_t list = kDataWindow + 0x40000u + (uint32_t(h >> 40) & 0xFF80u);
    uint32_t count = 1 + uint32_t(h >> 56) % 40;
    c.r3.u64 = model;
    Poke32(model + 32, m);
    Poke32(m + 0, count);
    Poke32(m + 12, list);
    for (uint32_t i = 0; i < count; ++i) {
      uint64_t k = Mix(h + i);
      Poke32(list + 4 * i, (k & 7) == 0 ? 0xFFFFFFFFu : uint32_t(k >> 8) % 150);
    }
    // r5: 150 bone matrices as the game has them (a rotation times a scale, then the position with w = 1), not
    // random words: those make NaNs, whose payload and sign the compiled code does not keep stable
    uint32_t mats = kDataWindow + 0x60000u + (uint32_t(h >> 20) & 0xFF80u);
    c.r5.u64 = mats;
    auto f2u = [](float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; };
    auto unit = [](uint64_t k, int sh) { return float(double((k >> sh) & 0xFFFF) / 65535.0); };
    for (uint32_t b = 0; b < 150; ++b) {
      uint64_t k = Mix(h * 7 + b), k2 = Mix(k);
      float x = unit(k, 0) * 2 - 1, y = unit(k, 16) * 2 - 1, z = unit(k, 32) * 2 - 1, w = unit(k, 48) * 2 - 1;
      float n = std::sqrt(x * x + y * y + z * z + w * w);
      if (n < 1e-3f) { x = 0; y = 0; z = 0; w = 1; n = 1; }
      x /= n; y /= n; z /= n; w /= n;
      float sc = (k2 & 3) ? 1.0f : 0.5f + unit(k2, 8) * 1.5f;
      float m[16] = {(1 - 2 * (y * y + z * z)) * sc, 2 * (x * y + z * w) * sc, 2 * (x * z - y * w) * sc, 0,
                     2 * (x * y - z * w) * sc, (1 - 2 * (x * x + z * z)) * sc, 2 * (y * z + x * w) * sc, 0,
                     2 * (x * z + y * w) * sc, 2 * (y * z - x * w) * sc, (1 - 2 * (x * x + y * y)) * sc, 0,
                     unit(k2, 16) * 100 - 50, unit(k2, 32) * 100 - 50, unit(k2, 48) * 4, 1};
      for (int i = 0; i < 16; ++i) Poke32(mats + b * 64 + 4 * i, f2u(m[i]));
    }
  }
  if (!std::strcmp(name, "sub_82F97B98")) {
    // the mixer's per-voice DSP: r5 channels (1-6, the speaker layouts), r6 an output block or none (0: the voice's
    // own buffer), r3 / r4 the voice and its buffers (random memory: the arena commits whatever they point to)
    c.r3.u64 = kDataWindow + (uint32_t(h >> 8) & 0xFFF80u);
    c.r4.u64 = kDataWindow + (uint32_t(h >> 28) & 0xFFF80u);
    c.r5.u64 = 1 + uint32_t(h >> 48) % 6;
    c.r6.u64 = (h >> 60) & 1 ? kDataWindow + 0x80000u + (uint32_t(h >> 20) & 0x7FF80u) : 0;
  }
  // the biquad's inputs as the game has them (not random words): samples in [-1, 1] (a seed in eight all zero, the
  // silence, whose signs of zero the feedback must keep), a stable filter's coefficients, a small state
  auto f2u = [](float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; };
  auto unitf = [](uint64_t k) { return float(double(k & 0xFFFFFF) / double(0xFFFFFF)) * 2.0f - 1.0f; };
  auto pokeSamples = [&](uint32_t ea, uint32_t count, uint64_t k, bool silent) {
    for (uint32_t i = 0; i < count; ++i) Poke32(ea + 4 * i, silent ? 0u : f2u(unitf(Mix(k + i))));
  };
  auto pokeBiquad = [&](uint32_t co, uint64_t k) {
    Poke32(co + 0, f2u(unitf(Mix(k)) * 1.8f));            // a1
    Poke32(co + 4, f2u((unitf(Mix(k + 1)) + 1) * 0.45f));  // a2
    Poke32(co + 8, f2u(unitf(Mix(k + 2))));
    Poke32(co + 12, f2u(unitf(Mix(k + 3)) * 2));
    Poke32(co + 16, f2u(unitf(Mix(k + 4))));
  };
#if defined(JNX_LIM4_HARNESS)
  if (!std::strcmp(name, "sub_82F97B98") && (h >> 7) % 8 != 0) {
    // (2026-12-26) jnx_hand_mix_lim4: seven seeds in eight the voice as the game has it, varied to cover the
    // precomputed path and its refusals: 1-8 channels; linked (+92 != 0) one in four; the descriptors pointing at real
    // planar buffers, in place one in six, channels overlapping (stride 128) one in eight; r6 (the cleared input) zero
    // half the time, else its own buffer or one over the output; input samples in [-1, 1] (one in eight silent, one in
    // eight with denormals); the per-channel states (+0, +32) small, some denormal; +64 / +72 (the threshold) / +76 /
    // +80 in [0, 1], some zero or denormal. The 8 blocks of 32 samples carry the state from block to block.
    const bool silent = (h >> 3) % 8 == 0, denorm = (h >> 3) % 8 == 1;
    const uint32_t voice = c.r3.u32, bufs = c.r4.u32;
    const uint32_t n = 1 + uint32_t(h >> 58) % 8;
    c.r5.u64 = n;
    const uint8_t linked = (h >> 40) % 4 == 0 ? uint8_t(1 + (h >> 42) % 255) : 0;
    for (Arena& a : g_arena) {
      Commit(a, voice + 92);
      a.base[voice + 92] = linked;
    }
    const uint32_t inDesc = kDataWindow + 0x100000u + (uint32_t(h >> 9) & 0xFF0u);
    const uint32_t outDesc = (h >> 6) % 6 == 0 ? inDesc : inDesc + 0x1000u;
    const uint32_t stride = (h >> 45) % 8 == 0 ? 128u : 256 + 8 * (uint32_t(h >> 13) % 3);
    const uint32_t inData = kDataWindow + 0x110000u + (uint32_t(h >> 16) & 0xFFF0u);
    const uint32_t outData = kDataWindow + 0x130000u + (uint32_t(h >> 32) & 0xFFF0u);
    Poke32(bufs + 28, inDesc);
    Poke32(bufs + 32, outDesc);
    Poke32(inDesc + 4, inData);
    Poke32(outDesc + 4, outDesc == inDesc ? inData : outData);
    for (uint32_t d : {inDesc, outDesc}) {
      for (Arena& a : g_arena) {
        Commit(a, d + 14);
        a.base[d + 14] = uint8_t(stride >> 8);
        a.base[d + 15] = uint8_t(stride);
      }
    }
    auto sample = [&](uint64_t k) -> uint32_t {
      if (silent) return 0u;
      if (denorm && Mix(k) % 4 == 0) return uint32_t(Mix(k + 7) & 0x807FFFFFu);  // a denormal, either sign
      return f2u(unitf(Mix(k)));
    };
    for (uint32_t i = 0; i < stride * n + 256; ++i) Poke32(inData + 4 * i, sample(h * 3 + i));
    const uint32_t r6m = uint32_t(h >> 47) % 4;
    // r6 blocks 128-byte aligned three times in four (the precomputed path takes only those: the clear's footprint)
    const uint32_t r6align = (h >> 50) % 4 ? 0xFF80u : 0xFFF0u;
    c.r6.u64 = r6m < 2 ? 0u : r6m == 2 ? kDataWindow + 0x160000u + (uint32_t(h >> 20) & r6align) : outData;
    Poke32(0x838F2DC0u, 16);  // the clear's (sub_828209C0) store stride, a game global: 16, one vector
    if (c.r6.u32)
      for (uint32_t i = 0; i < 256 * n; ++i) Poke32(c.r6.u32 + 4 * i, sample(h * 11 + i));
    for (uint32_t i = 0; i < 16; ++i)
      Poke32(voice + 4 * i, silent ? 0u
                            : denorm && i % 3 == 0 ? uint32_t(Mix(h * 5 + i) & 0x007FFFFFu)
                                                   : f2u((unitf(Mix(h * 5 + i)) + 1) * 0.25f));
    // the function's scalar constants as the game has them (the envelope's a, b, d; the others it loads), not the
    // page fill: NaN constants never happen in the game, and with two NaN operands which payload an fma keeps depends
    // on how the compiler orders them
    for (const auto& kc : {std::pair<uint32_t, uint32_t>{0x8248CC3Cu, 0x3B449C00u}, {0x8248CC38u, 0x219392EFu},
                           {0x8248C890u, 0x3F7F3B64u}, {0x8248CD78u, 0xC00CCCCDu}, {0x8248CD80u, 0x4005BF0Au},
                           {0x8248CD84u, 0x80000000u}, {0x8230280Cu, 0x3F800000u}, {0x82302804u, 0u}})
      Poke32(kc.first, kc.second);
    for (uint32_t off : {64u, 72u, 76u, 80u}) {
      const uint64_t k = Mix(h * 13 + off);
      Poke32(voice + off, k % 16 == 0 ? 0u : k % 16 == 1 ? uint32_t(Mix(k) & 0x007FFFFFu)
                                                         : f2u((unitf(Mix(k + 1)) + 1) * 0.5f));
    }
  }
#endif
  if (!std::strcmp(name, "sub_82FF94D8") && !std::getenv("JNX_RANDOM_94D8")) {  // env: the old random words
    // (2026-12-26) as its caller (sub_83013DF0) has it: r3 an object (+8 -> a descriptor: +2 / +4 the two runs'
    // counts of output vectors, each run four at a time then one at a time; +6..+13 signed bytes, a scale and an
    // offset), r4 float samples (64 bytes in per 16 out, 4-byte aligned, any 16-byte phase), r5 a table row (r5 & 7,
    // 128 bytes at 0x83941F50, filled at run time: floats in [-1, 1] here), r6 the output (16-byte aligned; in place,
    // trailing the input, one in eight). The counts bounded (0-100 each), with and without remainders; the
    // descriptor and object apart from both buffers (the one-at-a-time loops reread them each vector). Random words
    // gave counts from a wild pointer near 0 and loops of up to 0x383000 bytes.
    const bool silent = (h >> 3) % 8 == 0, denorm = (h >> 3) % 8 == 1;
    const uint32_t obj = kDataWindow + 0x100000u + (uint32_t(h >> 8) & 0xFF0u);
    const uint32_t desc = obj + 0x200u + (uint32_t(h >> 20) & 0xF0u);
    auto count = [&](uint64_t k) -> uint32_t {
      switch (k % 4) {
        case 0: return uint32_t(k >> 8) % 4;               // the short run: one at a time only (or none)
        case 1: return 4 * (1 + uint32_t(k >> 8) % 25);    // whole groups
        default: return uint32_t(k >> 8) % 101;           // any
      }
    };
    const uint32_t n1 = count(Mix(h + 1)), n2 = count(Mix(h + 2));
    Poke32(obj + 8, desc);
    for (Arena& a : g_arena) {
      Commit(a, desc);
      a.base[desc + 2] = uint8_t(n1 >> 8);
      a.base[desc + 3] = uint8_t(n1);
      a.base[desc + 4] = uint8_t(n2 >> 8);
      a.base[desc + 5] = uint8_t(n2);
      for (uint32_t i = 6; i < 14; ++i) a.base[desc + i] = uint8_t(1 + Mix(h * 17 + i) % 127);
    }
    const uint32_t total = n1 + n2;
    const uint32_t in = kDataWindow + 0x200000u + (uint32_t(h >> 28) & 0xFFFCu);
    auto sample = [&](uint64_t k) -> uint32_t {
      if (silent) return 0u;
      if (denorm && Mix(k) % 4 == 0) return uint32_t(Mix(k + 7) & 0x807FFFFFu);
      return f2u(unitf(Mix(k)));
    };
    for (uint32_t i = 0; i < 16 * total + 64; ++i) Poke32(in + 4 * i, sample(h * 3 + i));
    c.r4.u64 = in;
    c.r6.u64 = (h >> 44) % 8 == 0 ? (in & ~15u) : kDataWindow + 0x300000u + (uint32_t(h >> 46) & 0xFFF0u);
    c.r5.u64 = uint32_t(h >> 50);
    c.r3.u64 = obj;
    const float k15b0[8] = {1.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f};  // the image's constants at 0x824D15B0
    for (uint32_t i = 0; i < 8; ++i) Poke32(0x824D15B0u + 4 * i, f2u(k15b0[i]));
    for (uint32_t i = 0; i < 256; ++i) Poke32(0x83941F50u + 4 * i, f2u(unitf(Mix(h * 19 + i))));
    // the basic blocks run (13: entry, each run's group setup / group loop / one-at-a-time check / its loop, exit)
    auto& cov = TheCoverage94D8();
    cov[0].fetch_add(1);
    if (n1 >= 4) cov[1].fetch_add(1);
    if (n1 % 4) cov[2].fetch_add(1);
    if (n2 >= 4) cov[3].fetch_add(1);
    if (n2 % 4) cov[4].fetch_add(1);
    if (n1 >= 4 && n1 % 4 && n2 >= 4 && n2 % 4) cov[5].fetch_add(1);
  }
  if (!std::strcmp(name, "sub_82F941E8")) {
    // r3 state, r4 out, r5 in, r6 coefficients, r7 n: a multiple of 8 (7 seeds in 8; else the general case)
    const bool silent = (h >> 3) % 8 == 0;
    c.r3.u64 = kDataWindow + 0xC0000u + (uint32_t(h >> 8) & 0xFFF0u);
    c.r5.u64 = kDataWindow + (uint32_t(h >> 20) & 0x7FFFCu);
    c.r4.u64 = (h >> 5) % 4 == 0 ? c.r5.u64 : kDataWindow + 0x80000u + (uint32_t(h >> 36) & 0x3FFFCu);  // in place
    c.r6.u64 = kDataWindow + 0xD0000u + (uint32_t(h >> 44) & 0xFFFCu);
    c.r7.u64 = (h >> 52) % 8 ? 8 * (1 + uint32_t(h >> 56) % 40) : uint32_t(h >> 56) % 300;
    pokeSamples(c.r5.u32, c.r7.u32, h * 3, silent);
    for (uint32_t i = 0; i < 4; ++i) Poke32(c.r3.u32 + 4 * i, silent ? 0u : f2u(unitf(Mix(h * 5 + i)) * 0.1f));
    pokeBiquad(c.r6.u32, h * 7);
  }
  if (!std::strcmp(name, "sub_82FA3880")) {
    // r3 filter (+28 / +32: the input and output buffers' descriptors, +4 the data, +14 the stride in floats), r4
    // channels (0-8), r5 states, r6 coefficients, r7 n (256 most often; some lengths for the general case); the
    // buffers planar (stride n, or more), some in place (the same buffer both ways), some with channels overlapping
    const bool silent = (h >> 3) % 8 == 0;
    const uint32_t filter = kDataWindow + 0xE0000u + (uint32_t(h >> 8) & 0xFF0u);
    const uint32_t inDesc = filter + 0x100, outDesc = (h >> 6) % 6 == 0 ? inDesc : filter + 0x200;
    const uint32_t n = (h >> 12) % 4 ? 256 : ((h >> 14) % 2 ? 8 * (1 + uint32_t(h >> 16) % 64) : uint32_t(h >> 16) % 200);
    const uint32_t stride = (h >> 24) % 8 == 0 ? n / 2 : n + 8 * (uint32_t(h >> 27) % 3);  // a half stride: overlap
    const uint32_t channels = uint32_t(h >> 30) % 9;
    const uint32_t inData = kDataWindow + (uint32_t(h >> 34) & 0x1FFF0u);
    const uint32_t outData = kDataWindow + 0x40000u + (uint32_t(h >> 46) & 0x1FFF0u);
    Poke32(filter + 28, inDesc);
    Poke32(filter + 32, outDesc);
    Poke32(inDesc + 4, inData);
    Poke32(outDesc + 4, outDesc == inDesc ? inData : outData);
    for (uint32_t d : {inDesc, outDesc}) {
      for (Arena& a : g_arena) {
        Commit(a, d + 14);
        a.base[d + 14] = uint8_t(stride >> 8);
        a.base[d + 15] = uint8_t(stride);
      }
    }
    pokeSamples(inData, stride * (channels ? channels : 1) + n, h * 3, silent);
    const uint32_t states = kDataWindow + 0xC0000u + (uint32_t(h >> 50) & 0xFFF0u);
    for (uint32_t i = 0; i < 4 * channels; ++i) Poke32(states + 4 * i, silent ? 0u : f2u(unitf(Mix(h * 5 + i)) * 0.1f));
    const uint32_t co = kDataWindow + 0xD0000u + (uint32_t(h >> 54) & 0xFFFCu);
    pokeBiquad(co, h * 7);
    c.r3.u64 = filter;
    c.r4.u64 = channels;
    c.r5.u64 = states;
    c.r6.u64 = co;
    c.r7.u64 = n;
  }
  if (!std::strcmp(name, "sub_82F8FC98")) {
    // (2026-12-22) the mixer's 8-bit sample decode: r3 the voice (+76 the sample count, 32 a step), r5 / r6 two
    // 16-byte-aligned blocks (an int16 scale, then signed bytes), f1 / f2 the gains (> 0), r4 / r7 float buffers; its
    // permute masks are built once behind the flag word at 0x8399EB10 (0 here, so both arenas build them). Random
    // inputs gave a zero scale (f1 / 0 = inf, then inf * 0 = NaN) and NaN vectors, which only the scalars' NaN check
    // covered.
    const uint32_t voice = kDataWindow + 0xF0000u + (uint32_t(h >> 8) & 0xFF0u);
    const uint32_t count = 32 * (1 + uint32_t(h >> 20) % 8);
    Poke32(voice + 76, count);
    Poke32(0x8399EB10u, 0);
    const uint32_t b5 = kDataWindow + (uint32_t(h >> 24) & 0x3FFF0u), b6 = kDataWindow + 0x40000u + (uint32_t(h >> 34) & 0x3FFF0u);
    Poke32(b5, (1u + uint32_t(h >> 40) % 0x7FFF) << 16);
    Poke32(b6, (1u + uint32_t(h >> 44) % 0x7FFF) << 16);
    const uint32_t b4 = kDataWindow + 0x80000u + (uint32_t(h >> 48) & 0x1FFF0u);
    const uint32_t b7 = kDataWindow + 0xA0000u + (uint32_t(h >> 52) & 0x1FFF0u);
    pokeSamples(b4, count * 4 + 128, h * 3, false);
    pokeSamples(b7, count * 4 + 128, h * 5, false);
    c.r3.u64 = voice;
    c.r4.u64 = b4;
    c.r5.u64 = b5;
    c.r6.u64 = b6;
    c.r7.u64 = b7;
    c.f1.f64 = 0.5 + double((h >> 10) & 0xFF) / 128.0;
    c.f2.f64 = 0.5 + double((h >> 18) & 0xFF) / 128.0;
  }
  // the mixer's biquad callers (jnx_hand_mix_callers.cpp): the image's constants they compare against (the arena's
  // random fill would send them down random paths), read from out/jabulani_image.fifadllzf.bin (base 0x82300000)
  auto f2uc = [](float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; };
  auto pokeMixConstants = [&]() {
    const struct { uint32_t ea; float v; } k[] = {
        {0x82302E28u, 6.2831854820251465f}, {0x824C42E0u, 0.0031415929552167654f}, {0x824C42DCu, 3.138451099395752f},
        {0x8230280Cu, 1.0f}, {0x82587A10u, 1.5707963705062866f}, {0x8248CDB0u, 3.1415927410125732f},
        {0x823C94D4u, 2.0f}, {0x82536BFCu, 0.2f}, {0x82329084u, 20.0f}, {0x82302800u, 0.5f}, {0x8231450Cu, 4.0f},
        {0x8231A38Cu, 3.0f}, {0x8231000Cu, 12881.8330078125f}, {0x8231B4F8u, 256.0f},
        {0x82329038u, 0.15915493667125702f}};
    for (const auto& e : k) Poke32(e.ea, f2uc(e.v));
  };
  static const char* const kChannelCallers[] = {"sub_82FA0160", "sub_82F9E470", "sub_82FA0A50",
                                                "sub_82FA02B8", "sub_82FA0BA8", "sub_82FABA20"};
  for (const char* cn : kChannelCallers) {
    if (std::strcmp(name, cn)) continue;
    // r3 the filter object (+42 the channel count, 0-8; +52 / +60 frequencies, +56 or +64 the channels' states, +184
    // or +192 their coefficients, +204 / +212 / +216 the last frequencies), r4 the buffers (+28 / +32 the input and
    // output descriptors as sub_82FA3880's, +40 -> +12 the sample rate); n is always 256
    pokeMixConstants();
    const bool silent = (h >> 3) % 8 == 0;
    const uint32_t obj = kDataWindow + 0xE0000u + (uint32_t(h >> 8) & 0xFF0u);
    const uint32_t bufs = kDataWindow + 0xF0000u + (uint32_t(h >> 20) & 0xFF0u);
    const uint32_t inDesc = bufs + 0x100, outDesc = (h >> 6) % 6 == 0 ? inDesc : bufs + 0x200;
    const uint32_t n = 256;
    const uint32_t stride = (h >> 24) % 8 == 0 ? n / 2 : n + 8 * (uint32_t(h >> 27) % 3);
    const uint32_t channels = uint32_t(h >> 30) % 9;
    const uint32_t inData = kDataWindow + (uint32_t(h >> 34) & 0x1FFF0u);
    const uint32_t outData = kDataWindow + 0x40000u + (uint32_t(h >> 46) & 0x1FFF0u);
    for (uint32_t i = 0; i < 64; ++i) Poke32(obj + 4 * i, silent ? 0u : f2u(unitf(Mix(h * 5 + i)) * 0.1f));
    Poke32(obj + 40, channels << 8);
    Poke32(obj + 52, f2u(std::fabs(unitf(Mix(h * 11))) * 20000.0f));
    Poke32(obj + 60, f2u(std::fabs(unitf(Mix(h * 13))) * 20000.0f));
    if ((h >> 40) % 4 == 0) {  // the last frequencies unchanged: no new coefficients
      Poke32(obj + 204, f2u(std::fabs(unitf(Mix(h * 11))) * 20000.0f));
    }
    pokeBiquad(obj + 184, h * 7);
    pokeBiquad(obj + 192, h * 9);
    Poke32(bufs + 28, inDesc);
    Poke32(bufs + 32, outDesc);
    Poke32(bufs + 40, bufs + 0x300);
    Poke32(bufs + 0x300 + 12, f2u((h >> 44) % 2 ? 48000.0f : 32000.0f));
    Poke32(inDesc + 4, inData);
    Poke32(outDesc + 4, outDesc == inDesc ? inData : outData);
    for (uint32_t d : {inDesc, outDesc}) {
      for (Arena& a : g_arena) {
        Commit(a, d + 14);
        a.base[d + 14] = uint8_t(stride >> 8);
        a.base[d + 15] = uint8_t(stride);
      }
    }
    pokeSamples(inData, stride * (channels ? channels : 1) + n, h * 3, silent);
    c.r3.u64 = obj;
    c.r4.u64 = bufs;
  }
  if (!std::strcmp(name, "sub_82FA90E8")) {
    // r3 the object (+8 -> +0 -> +32 the top of a scratch stack: three 1 KB buffers taken below it; +52 the frequency,
    // +56..+120 the four stages' states, +260 a phase, +264 != 1.0: the path straight to the cascades), r4 the buffers
    // (+28 / +32 descriptors, +4 the data; +40 -> +12 the rate); the coefficients at 0x83938FA8, four of 20 bytes.
    // A seed in eight takes the input inside the scratch buffers (the cascades' own order then counts: the original's
    // four calls)
    pokeMixConstants();
    const bool silent = (h >> 3) % 8 == 0;
    const uint32_t obj = kDataWindow + 0xE0000u + (uint32_t(h >> 8) & 0xFF0u);
    const uint32_t bufs = kDataWindow + 0xF0000u + (uint32_t(h >> 20) & 0xFF0u);
    const uint32_t top = kDataWindow + 0x60000u + (uint32_t(h >> 32) & 0xFFF0u) + 3072;
    for (uint32_t i = 0; i < 72; ++i) Poke32(obj + 4 * i, silent ? 0u : f2u(unitf(Mix(h * 5 + i)) * 0.1f));
    Poke32(obj + 8, obj + 0x200);
    Poke32(obj + 0x200, obj + 0x280);
    Poke32(obj + 0x280 + 32, top);
    Poke32(obj + 52, f2u(std::fabs(unitf(Mix(h * 11))) * 20000.0f));
    Poke32(obj + 260, f2u(std::fabs(unitf(Mix(h * 17))) * 6.0f));
    Poke32(obj + 264, f2u(0.25f));
    const uint32_t inDesc = bufs + 0x100, outDesc = bufs + 0x200;
    const uint32_t inData = (h >> 50) % 8 == 0 ? top - 3072 + 16 * (uint32_t(h >> 53) % 128)
                                               : kDataWindow + (uint32_t(h >> 34) & 0x1FFF0u);
    const uint32_t outData = kDataWindow + 0x40000u + (uint32_t(h >> 46) & 0x1FFF0u);
    Poke32(bufs + 28, inDesc);
    Poke32(bufs + 32, outDesc);
    Poke32(bufs + 40, bufs + 0x300);
    Poke32(bufs + 0x300 + 12, f2u((h >> 44) % 2 ? 48000.0f : 32000.0f));
    Poke32(inDesc + 4, inData);
    Poke32(outDesc + 4, outData);
    pokeSamples(inData, 256, h * 3, silent);
    for (uint32_t i = 0; i < 4; ++i) pokeBiquad(0x83938FA8u + 20 * i, h * 7 + 11 * i);
    c.r3.u64 = obj;
    c.r4.u64 = bufs;
  }
  if (!std::strcmp(name, "sub_82F91670") || !std::strcmp(name, "sub_82F909C8")) {
    // (2026-12-23) the mixer FFT as its callers call it: r3 the object (+0 log2 of the size n, +12 / +16 / +20 the
    // offsets from it of two tables of floats and the bit-reversal table: n words below n), r4 the data (n complex
    // floats in [-1, 1], 128-byte aligned); the allocator through the global at 0x83A5E740 (+36 the allocator object,
    // its vtable's second word the target)
    const uint32_t log2n = 2 + uint32_t(h >> 8) % 9;  // 4 - 1024 points
    const uint32_t n = 1u << log2n;
    const uint32_t obj = kDataWindow + 0xE0000u + (uint32_t(h >> 12) & 0xF80u);
    const uint32_t t0 = 0x1000, t1 = t0 + 32 * n, t2 = t1 + 32 * n;
    Poke32(obj + 0, log2n);
    Poke32(obj + 12, t0);
    Poke32(obj + 16, t1);
    Poke32(obj + 20, t2);
    for (uint32_t i = 0; i < 8 * n; ++i) {
      Poke32(obj + t0 + 4 * i, f2u(unitf(Mix(h * 3 + i))));
      Poke32(obj + t1 + 4 * i, f2u(unitf(Mix(h * 5 + i))));
    }
    for (uint32_t i = 0; i < n; ++i) {
      uint32_t r = 0;
      for (uint32_t b = 0; b < log2n; ++b) r |= ((i >> b) & 1u) << (log2n - 1 - b);
      Poke32(obj + t2 + 4 * i, r);
    }
    const uint32_t data = kDataWindow + (uint32_t(h >> 24) & 0x7FF80u);
    pokeSamples(data, 2 * n, h * 7, (h >> 4) % 16 == 0);
    const uint32_t glob = uint32_t((-31834 << 16) - 6336), g = kDataWindow + 0xF8000u, al = g + 0x100, vt = g + 0x200;
    Poke32(glob, g);
    Poke32(g + 36, al);
    Poke32(al + 0, vt);
    Poke32(vt + 4, kAllocTarget);  // alloc (r4 the size)
    Poke32(vt + 12, kAllocTarget + 0x10);  // free (r4 the block)
    PokeIndirect(kAllocTarget, HarnessAllocStub);
    PokeIndirect(kAllocTarget + 0x10, HarnessAllocStub);
    c.r3.u64 = obj;
    c.r4.u64 = data;
  }
  if (!std::strcmp(name, "sub_82F8E630")) {
    // dst = src * gain: three seeds in four the vector path (both 128-byte aligned, n a non-zero multiple of 64; n = 0
    // there loops round the whole 4 GB), the fourth the scalar loop (any word alignment, n < 300); some in place
    if (h % 4) {
      c.r3.u64 = kDataWindow + (uint32_t(h >> 8) & 0xFFF80u);
      c.r4.u64 = (h >> 7) % 8 == 0 ? c.r3.u64 : kDataWindow + (uint32_t(h >> 28) & 0xFFF80u);
      c.r6.u64 = 64 * (1 + uint32_t(h >> 48) % 8);
    } else {
      c.r3.u64 = kDataWindow + (uint32_t(h >> 8) & 0xFFFFCu);
      c.r4.u64 = kDataWindow + (uint32_t(h >> 28) & 0xFFFFCu);
      c.r6.u64 = uint32_t(h >> 48) % 300;
    }
    pokeSamples(c.r4.u32, c.r6.u32 + 32, h * 3, false);
    c.f1.f64 = double(unitf(Mix(h * 9)) * 2.0f);
  }
  if (!std::strcmp(name, "sub_82FB8730")) {
    // (2026-12-23) its one caller (sub_82FBD1xx): r4 / r5 the channels' float buffers, r6 the 6144-byte int16 ring, r7
    // the read offset in it (even), r8 the channels (1 or 2), r9 the frames before the wrap, r10 after it
    c.r4.u64 = kDataWindow + ((h >> 8) % 4 ? (uint32_t(h >> 10) & 0x3FF80u) : (uint32_t(h >> 10) & 0x3FFFCu));
    c.r5.u64 = kDataWindow + 0x40000u + ((h >> 9) % 4 ? (uint32_t(h >> 30) & 0x3FF80u) : (uint32_t(h >> 30) & 0x3FFFCu));
    c.r6.u64 = kDataWindow + 0x80000u + (uint32_t(h >> 40) & 0xFFF0u) + ((h >> 5) % 4 == 0 ? 2 * (uint32_t(h >> 2) % 8) : 0);
    c.r8.u64 = 1 + (h >> 52) % 2;
    const uint32_t frame_bytes = 2 * c.r8.u32;
    // (2026-12-23, after big8_pgogen's check: differences in the menu) also the caller's whole range: up to a full ring
    // (6144 / frame_bytes frames), the read offset at the ring's end (no frames before the wrap), odd frame counts,
    // the second channel right after the first (r5 = r4 + frames * 4) and any 4-byte alignment of r4
    const uint32_t kind = uint32_t(h >> 56) % 8;
    const uint32_t frames = kind == 0 ? 6144 / frame_bytes : kind == 1 ? 1 + uint32_t(h >> 20) % 31
                            : kind == 2 ? uint32_t(h >> 20) % (6144 / frame_bytes + 1)
                            : (h >> 54) % 4 ? 256 : uint32_t(h >> 20) % 512;
    c.r7.u64 = kind == 3 ? 6144 : 2 * (uint32_t(h >> 36) % (6144 / 2));
    const uint32_t before = std::min<uint32_t>(frames, (6144 - c.r7.u32) / frame_bytes);
    c.r9.u64 = (h >> 3) % 3 == 0 && kind != 3 ? frames : before;
    c.r10.u64 = frames - c.r9.u32;
    if (kind == 4) c.r5.u64 = c.r4.u64 + 4ull * frames;
    if (kind == 5) c.r4.u64 = kDataWindow + (uint32_t(h >> 10) & 0x3FFFCu);
    for (uint32_t i = 0; i < 6144 / 4 + 8; ++i) Poke32(c.r6.u32 + 4 * i, uint32_t(Mix(h * 11 + i)));
  }
  if (!std::strcmp(name, "sub_82F8E5D0")) {
    // (2026-12-23) a voice's one-pole filter: r3 the state block (word r9 + 8), r4 its 256 samples, f1-f4 two
    // coefficient pairs as the voice DSP passes them (small, the second pair the first's mirror)
    c.r3.u64 = kDataWindow + 0xC0000u + (uint32_t(h >> 8) & 0xFFF0u);
    c.r9.u64 = uint32_t(h >> 24) % 16;
    c.r4.u64 = kDataWindow + (uint32_t(h >> 30) & 0x7FFF0u);
    pokeSamples(c.r4.u32, 256, h * 3, (h >> 4) % 16 == 0);
    Poke32(c.r3.u32 + 4 * (c.r9.u32 + 8), f2u(unitf(Mix(h * 13)) * 0.5f));
    c.f1.f64 = double(std::fabs(unitf(Mix(h * 17))));
    c.f2.f64 = double(unitf(Mix(h * 19)) * 0.5f);
    c.f3.f64 = double(std::fabs(unitf(Mix(h * 23))));
    c.f4.f64 = double(unitf(Mix(h * 29)) * 0.5f);
  }
  if (!std::strcmp(name, "sub_82F95048")) {
    // dst += src * gain: three seeds in four the vector path (both 128-byte aligned, n a non-zero multiple of 64: the
    // game's calls; n = 0 there loops round the whole 4 GB), the fourth the scalar loop (any alignment, n < 300)
    if (h % 4) {
      c.r3.u64 = kDataWindow + (uint32_t(h >> 8) & 0xFFF80u);
      c.r4.u64 = (h >> 7) % 8 == 0 ? c.r3.u64 : kDataWindow + (uint32_t(h >> 28) & 0xFFF80u);  // some in place
      c.r6.u64 = 64 * (1 + uint32_t(h >> 48) % 8);
    } else {
      c.r3.u64 = kDataWindow + (uint32_t(h >> 8) & 0xFFFFCu);
      c.r4.u64 = kDataWindow + (uint32_t(h >> 28) & 0xFFFFCu);
      c.r6.u64 = uint32_t(h >> 48) % 300;
    }
  }
  if (!std::strcmp(name, "sub_82F8E760")) {
    // two 128-byte blocks, then the rest of r7 samples (a multiple of 32, at least 96) in blocks of 32
    c.r3.u64 = kDataWindow + (uint32_t(h >> 8) & 0xFFF80u);
    c.r4.u64 = kDataWindow + (uint32_t(h >> 28) & 0xFFF80u);
    c.r7.u64 = 32 * (3 + uint32_t(h >> 48) % 14);  // the second loop runs at least once
  }
}

uint32_t g_mxcsr0 = 0;

// NaN tolerance: the generated code itself does not keep a NaN's payload and sign stable (which operand an x86 or
// AArch64 instruction passes on depends on the order the compiler gives the operands: the same original, built
// twice, differs there). A difference where both sides are a NaN is counted apart.
bool IsNanF(uint32_t u) { return (u & 0x7F800000u) == 0x7F800000u && (u & 0x007FFFFFu); }
bool IsNanD(uint64_t u) { return (u & 0x7FF0000000000000ull) == 0x7FF0000000000000ull && (u & 0x000FFFFFFFFFFFFFull); }

// 0: equal; 1: every differing word a NaN on both sides; 2: a real difference
int CompareWords(const uint8_t* a, const uint8_t* b, size_t n, bool big_endian, bool doubles) {
  int worst = 0;
  size_t w = doubles ? 8 : 4;
  for (size_t i = 0; i + w <= n; i += w) {
    if (!std::memcmp(a + i, b + i, w)) continue;
    bool nan;
    if (doubles) {
      uint64_t x, y;
      std::memcpy(&x, a + i, 8);
      std::memcpy(&y, b + i, 8);
      nan = IsNanD(x) && IsNanD(y);
    } else {
      uint32_t x, y;
      std::memcpy(&x, a + i, 4);
      std::memcpy(&y, b + i, 4);
      if (big_endian) {
        x = _byteswap_ulong(x);
        y = _byteswap_ulong(y);
      }
      nan = IsNanF(x) && IsNanF(y);
    }
    worst = std::max(worst, nan ? 1 : 2);
    if (worst == 2) return 2;
  }
  return worst;
}

struct Result {
  double ms = 0;
  uint32_t mxcsr = 0;
};

Result Run(void (*f)(PPCContext&, uint8_t*), PPCContext& c, Arena& a) {
  _mm_setcsr(g_mxcsr0);
  c.fpscr.csr = g_mxcsr0;
  auto t0 = std::chrono::steady_clock::now();
  f(c, a.base);
  auto t1 = std::chrono::steady_clock::now();
  Result r;
  r.mxcsr = _mm_getcsr();
  _mm_setcsr(g_mxcsr0);
  r.ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
  ++g_progress;
  return r;
}

struct Func {
  const char* name;
  void (*orig)(PPCContext&, uint8_t*);
  void (*local)(PPCContext&, uint8_t*);
};

const Func kFuncs[] = {
#define HARNESS_FUNC(name) {#name, name, local_##name},
#include "harness_list.inc"
#undef HARNESS_FUNC
};

}  // namespace

int main(int argc, char** argv) {
  int seeds = argc > 1 ? std::atoi(argv[1]) : 2000;
  int timed = argc > 2 ? std::atoi(argv[2]) : 20;
  uint64_t first = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 1;
  const char* only = argc > 4 ? argv[4] : nullptr;  // run only the functions whose name contains this
  g_no_nan = argc > 5 && !std::strcmp(argv[5], "nonan");
  g_self = argc > 6 && !std::strcmp(argv[6], "self");
  g_abi = argc > 7 && !std::strcmp(argv[7], "abi");
  setvbuf(stdout, nullptr, _IONBF, 0);
  for (Arena& a : g_arena) {
    a.base = static_cast<uint8_t*>(VirtualAlloc(nullptr, kArenaSize, MEM_RESERVE, PAGE_NOACCESS));
    if (!a.base) {
      std::printf("cannot reserve the guest arenas\n");
      return 2;
    }
    a.committed.assign(size_t(kArenaSize / kPage) + 1, 0);
    a.list.reserve(size_t(kArenaSize / kPage) + 1);
  }
  AddVectoredExceptionHandler(1, OnFault);
  g_mxcsr0 = _mm_getcsr();
#if defined(REX_FPCR_ONE_MODE)
  g_mxcsr0 |= 0x8040;  // the Switch build's one mode: the guest code runs flushing, set at each thread's start
#endif
  std::printf("layout: r3 %zu lr %zu ctr %zu xer %zu cr0 %zu cr6 %zu fpscr %zu vscr %zu f0 %zu f31 %zu v0 %zu v1 %zu size %zu\n",
              offsetof(PPCContext, r3), offsetof(PPCContext, lr), offsetof(PPCContext, ctr), offsetof(PPCContext, xer),
              offsetof(PPCContext, cr0), offsetof(PPCContext, cr6), offsetof(PPCContext, fpscr),
              offsetof(PPCContext, vscr_sat), offsetof(PPCContext, f0), offsetof(PPCContext, f31),
              offsetof(PPCContext, v0), offsetof(PPCContext, v1), sizeof(PPCContext));
  int failures = 0;
  for (const Func& fn : kFuncs) {
    if (only && std::strcmp(only, "all") && !std::strstr(fn.name, only)) continue;
    int bad = 0, runs = 0, endless = 0, nan_only = 0;
    double t_orig = 0, t_local = 0;
    size_t pages = 0;
    for (int s = 0; s < seeds; ++s) {
      g_seed = first + uint64_t(s) * 1000003ull + uint64_t(&fn - kFuncs) * 7919ull;
      if (std::getenv("JNX_REPEAT_SEED")) g_seed = first;  // 2026-12-26 debug: the same seed every run
      Reset(g_arena[0]);
      Reset(g_arena[1]);
      // one seed on a thread of its own: random memory can make a loop of the original endless (a count of
      // millions, a list that points to itself). Two seconds without a finished call: the seed is dropped.
      struct Job {
        const Func* fn;
        int timed;
        int* bad;
        int* nan_only;
        int* runs;
        double* t_orig;
        double* t_local;
        size_t* pages;
      } job{&fn, timed, &bad, &nan_only, &runs, &t_orig, &t_local, &pages};
      HANDLE th = CreateThread(nullptr, 64 << 20, [](void* arg) -> DWORD {
        Job& j = *static_cast<Job*>(arg);
        const Func& fn = *j.fn;
        int timed = j.timed;
      PPCContext c0, c1;
      InitContext(c0, g_mxcsr0);
      Constrain(fn.name, c0);
      std::memcpy(&c1, &c0, sizeof(c0));
      PPCContext init;
      std::memcpy(&init, &c0, sizeof(c0));
      g_trace[0].clear();
      g_trace[1].clear();
      g_trace_sel = 0;
      ScrubStack();
      Result r0 = Run(fn.orig, c0, g_arena[0]);
      g_trace_sel = 1;
      ScrubStack();
      Result r1 = Run(g_self ? fn.orig : fn.local, c1, g_arena[1]);
      ++*j.runs;
      if (g_abi) AbiMask(init, c0, c1);
      std::string why;
      int nan_seen = 0;
      if (std::memcmp(&c0, &c1, sizeof(c0)) != 0) {
        // the floating-point registers as doubles, the vector registers as float lanes, the rest exactly
        const uint8_t* a = reinterpret_cast<const uint8_t*>(&c0);
        const uint8_t* b = reinterpret_cast<const uint8_t*>(&c1);
        size_t f0 = offsetof(PPCContext, f0), f_end = offsetof(PPCContext, f31) + 8;
        size_t v0 = offsetof(PPCContext, v0);
        int cf = CompareWords(a + f0, b + f0, f_end - f0, false, true);
        int cv = CompareWords(a + v0, b + v0, sizeof(PPCContext) - v0, false, false);
        bool rest = std::memcmp(a, b, f0) || std::memcmp(a + f_end, b + f_end, v0 - f_end);
        if (!rest && cf < 2 && cv < 2) nan_seen = 1;
      }
      if (nan_seen) {
        // NaN-only in the registers: go on to memory
      } else if (std::memcmp(&c0, &c1, sizeof(c0)) != 0) {
        const uint8_t* p0 = reinterpret_cast<const uint8_t*>(&c0);
        const uint8_t* p1 = reinterpret_cast<const uint8_t*>(&c1);
        size_t k = 0;
        while (p0[k] == p1[k]) ++k;
        char buf[200];
        size_t b = k & ~size_t(15);
        int n = std::snprintf(buf, sizeof(buf), "context differs at byte %zu: [%zu..] ", k, b);
        for (size_t m = 0; m < 16; ++m) n += std::snprintf(buf + n, sizeof(buf) - n, "%02X", p0[b + m]);
        n += std::snprintf(buf + n, sizeof(buf) - n, " vs ");
        for (size_t m = 0; m < 16; ++m) n += std::snprintf(buf + n, sizeof(buf) - n, "%02X", p1[b + m]);
        why = buf;
      } else if ((r0.mxcsr ^ r1.mxcsr) & (g_abi ? ~0x3Fu : ~0u)) {  // abi: the sticky exception flags aside
        why = "MXCSR differs";
      } else {
        // pages: each one touched by either run, compared byte for byte (a page only one run touched holds the
        // fill in the other, which a commit now makes)
        std::vector<uint32_t> all = g_arena[0].list;
        all.insert(all.end(), g_arena[1].list.begin(), g_arena[1].list.end());
        for (uint32_t idx : all) {
          if (g_abi && idx * kPage >= kStackTop - kAbiStackBytes && idx * kPage < kStackTop) continue;
          for (Arena& a : g_arena) Commit(a, uint64_t(idx) * kPage);
          int cmp = CompareWords(g_arena[0].base + uint64_t(idx) * kPage, g_arena[1].base + uint64_t(idx) * kPage,
                                 kPage, true, false);
          if (cmp == 1) nan_seen = 1;
          if (cmp == 2) {
            const uint8_t* q0 = g_arena[0].base + uint64_t(idx) * kPage;
            const uint8_t* q1 = g_arena[1].base + uint64_t(idx) * kPage;
            uint32_t k = 0, n = 0;
            while (q0[k] == q1[k]) ++k;
            for (uint32_t m = k; m < kPage; ++m) n += q0[m] != q1[m];
            char buf[160];
            std::snprintf(buf, sizeof(buf), "guest %08X differs (%u bytes): %02X%02X%02X%02X vs %02X%02X%02X%02X",
                          idx * kPage + k, n, q0[k], q0[k + 1], q0[k + 2], q0[k + 3], q1[k], q1[k + 1], q1[k + 2],
                          q1[k + 3]);
            why = buf;
            break;
          }
        }
      }
      *j.pages += g_arena[0].list.size();
      if (const char* dp = std::getenv("JNX_DUMP_PAGES")) {  // 2026-12-26 debug: arena 0's pages, in commit order
        static int dn = 0;
        char fnm[512];
        std::snprintf(fnm, sizeof(fnm), "%s_%03d_%zu.txt", dp, dn++, g_arena[0].list.size());
        if (FILE* f = std::fopen(fnm, "w")) {
          for (uint32_t pg : g_arena[0].list) std::fprintf(f, "%08X\n", pg * kPage);
          std::fclose(f);
        }
      }
      if (std::getenv("JNX_TRACE_PAGES"))  // 2026-12-26 debug
        std::printf("run pages %zu %zu %s\n", g_arena[0].list.size(), g_arena[1].list.size(), why.empty() ? (nan_seen ? "nan" : "ok") : "DIFF");
      if (why.empty() && nan_seen) ++*j.nan_only;
      if (why.empty() && nan_seen && std::getenv("JNX_NAN_SEEDS"))  // 2026-12-26: which seeds (debug)
        std::printf("nan-only seed %llu\n", (unsigned long long)g_seed);
      if (!why.empty() && !g_trace[0].empty()) {
        size_t n = std::min(g_trace[0].size(), g_trace[1].size()), k = 0;
        while (k < n && g_trace[0][k].id == g_trace[1][k].id && !std::memcmp(g_trace[0][k].bytes, g_trace[1][k].bytes, 16)) ++k;
        std::printf("  trace: %zu / %zu entries; first difference at entry %zu", g_trace[0].size(), g_trace[1].size(), k);
        if (k < n) {
          std::printf(" (instruction %d / %d): ", g_trace[0][k].id, g_trace[1][k].id);
          for (int m = 0; m < 16; ++m) std::printf("%02X", g_trace[0][k].bytes[m]);
          std::printf(" vs ");
          for (int m = 0; m < 16; ++m) std::printf("%02X", g_trace[1][k].bytes[m]);
        }
        std::printf("\n");
      }
      if (!why.empty()) {
        if (*j.bad < 40) std::printf("  FAIL %s seed %llu: %s\n", fn.name, (unsigned long long)g_seed, why.c_str());
        ++*j.bad;
        return 0;
      }
      // timed: from the initial memory and registers again, every page already committed
      for (int t = 0; t < timed; ++t) {
        // the fill again, then what Constrain wrote over it (2026-12-23: the FFT's indirect-call slot among it)
        Refill(g_arena[0]);
        Refill(g_arena[1]);
        {
          PPCContext again;
          InitContext(again, g_mxcsr0);
          Constrain(fn.name, again);
        }
        std::memcpy(&c0, &init, sizeof(c0));
        *j.t_orig += Run(fn.orig, c0, g_arena[0]).ms;
        std::memcpy(&c1, &init, sizeof(c1));
        *j.t_local += Run(fn.local, c1, g_arena[1]).ms;
      }
      return 0;
      }, &job, 0, nullptr);
      uint64_t last = g_progress.load();
      int still = 0;
      while (WaitForSingleObject(th, 250) == WAIT_TIMEOUT) {
        uint64_t now = g_progress.load();
        if (now != last) {
          last = now;
          still = 0;
        } else if (++still >= 8) {
          TerminateThread(th, 1);
          WaitForSingleObject(th, INFINITE);
          ++endless;
          _mm_setcsr(g_mxcsr0);
          break;
        }
      }
      CloseHandle(th);
    }
    failures += bad;
    std::printf("%-14s %5d runs compared (%d endless, dropped), %4d differ (%d more in NaN payloads only), %6.1f pages/run | original %9.3f ms, copy %9.3f ms: x%.2f\n", fn.name,
                runs, endless, bad, nan_only, double(pages) / runs, t_orig, t_local, t_local > 0 ? t_orig / t_local : 0.0);
  }
  if (g_stray_pages) std::printf("stray pages (left by killed seeds, now reset): %llu\n", (unsigned long long)g_stray_pages);
  if (const uint64_t t = TheCoverage94D8()[0].load())
    std::printf("sub_82FF94D8 realistic case, %llu runs: run 1 groups %llu, run 1 remainder %llu, run 2 groups %llu, "
                "run 2 remainder %llu, all 13 blocks %llu\n", (unsigned long long)t,
                (unsigned long long)TheCoverage94D8()[1].load(), (unsigned long long)TheCoverage94D8()[2].load(),
                (unsigned long long)TheCoverage94D8()[3].load(), (unsigned long long)TheCoverage94D8()[4].load(),
                (unsigned long long)TheCoverage94D8()[5].load());
  std::printf(failures ? "RESULT: %d runs differ\n" : "RESULT: every run identical%.0d\n", failures);
  return failures ? 1 : 0;
}
