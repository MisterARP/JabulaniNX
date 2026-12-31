// JabulaniNX: what Renut's renderer (cmake/JabulaniRenut.cmake) takes from files of the reNut base this port does not
// build, because their code is written for another game's addresses (cpu/banjo_hot_guest.cpp: hand-written natives;
// cpu/banjo_codegen_checks.cpp: the self-checks of that game's code generator; me/masseffect/*: the PM4 renderer).
// Their keys are defined here with the base's defaults; their reports have nothing to report.

#include <rex/cvar.h>

#include <cstdint>

#include "cpu/banjo_enhancements.h"

// cpu/banjo_enhancements.cpp's master switches (its table lists the other renderer's keys, not built here).
REXCVAR_DEFINE_BOOL(banjo_cpu_enhancements, true, "Banjo/Enhancements",
                    "Master switch of the CPU enhancements (each also has its own key). false = all of them off")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(banjo_noncpu_enhancements, true, "Banjo/Enhancements",
                    "Master switch of the non-CPU enhancements: GPU, driver and storage side. false = all of them off")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace banjo {
bool EnhancementActive(EnhancementGroup group, bool own_key) {
  return own_key && (group == EnhancementGroup::kCpu ? REXCVAR_GET(banjo_cpu_enhancements)
                                                     : REXCVAR_GET(banjo_noncpu_enhancements));
}
}  // namespace banjo

// cpu/banjo_hot_guest.cpp: whether the generated code marks the store cards (tools/store_cards.py, JNX_STORE_CARDS).
// The marks are the views-only, grouped ones (REX_CARD_VIEWS_ONLY, REX_CARD_GROUPS in the generated pch).
#if defined(REX_STORE_CARDS_OFF)
extern "C" const bool g_banjo_store_cards = false;
extern "C" const bool g_banjo_card_groups = false;
#else
extern "C" const bool g_banjo_store_cards = true;
extern "C" const bool g_banjo_card_groups = true;
#endif

namespace banjo {
namespace hot {
void Report() {}
}  // namespace hot
void CodegenChecksReport(int) {}
}  // namespace banjo

// me/masseffect/masseffect_native_draws.cpp's renderer keys (the base's defaults and help).
REXCVAR_DEFINE_BOOL(banjo_gpu_blend_skip, true, "Banjo",
                    "GPU: transparent pixels whose blend would leave the RGBA8 target unchanged are discarded before "
                    "the blend")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(banjo_gpu_tess_grid, true, "Banjo",
                    "GPU: tessellated triangle patches are drawn indexed, one vertex invocation per grid point")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(banjo_gpu_robustness_off, true, "Banjo",
                    "GPU: the game's pipelines are created with buffer and image robustness disabled "
                    "(VK_EXT_pipeline_robustness)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_BOOL(banjo_gpu_bool_spec, true, "Banjo",
                    "GPU: a pipeline is created with the values of the bool constants its shaders test "
                    "(specialization constants)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(banjo_background_compile_core, 2, "Banjo",
                     "Native renderer: the core the background compile threads are pinned to. -1 = not pinned")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

#if !defined(__SWITCH__)
// me/me_pc_stubs.cpp: the Switch's performance counters (sdk/src/core), no-ops on the PC.
extern "C" void RexSwitchPerfCount(unsigned) {}
#endif

#if defined(RENUT_HOOK_BISECT)
#include <rex/kernel.h>
#include <rex/logging.h>
#include <rex/memory.h>

#include <atomic>
#include <cstdlib>
#include <string>

// A RENUT_HOOK_BISECT build: a guest pointer variable (hex) checked at the entry of every hook. When the pointer, the
// first word of what it points at (a vtable) or that table's sixth entry change, the hook reached is logged with the
// previous one: the change happened between them (in the previous hook or in the game's code after it).
REXCVAR_DEFINE_STRING(jnx_renut_watch, "", "Renut",
                      "A RENUT_HOOK_BISECT build: a guest pointer variable to watch (hex), e.g. 839B06D0. Empty: none")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace {
uint32_t LoadBE(uint32_t va) {
  if (va < 0x10000u)
    return 0;
  const auto *p = REX_KERNEL_MEMORY()->TranslateVirtual<const volatile uint8_t *>(va);
#if defined(_WIN32)
  __try {  // a pointer of the game's into memory not mapped yet
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
  } __except (1) {
    return 0xDEADDEADu;
  }
#else
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
#endif
}
}  // namespace

void JnxRenutWatch(const char *hook) {
  static const uint32_t va = uint32_t(std::strtoul(REXCVAR_GET(jnx_renut_watch).c_str(), nullptr, 16));
  if (!va)
    return;
  static std::atomic<const char *> previous{""};
  static std::atomic<uint64_t> seen{~0ull};
  static std::atomic<uint32_t> seen_slot{~0u};
  const uint32_t object = LoadBE(va);
  const uint32_t vtable = object ? LoadBE(object) : 0;
  const uint32_t slot = vtable ? LoadBE(vtable + 20) : 0;
  const uint64_t now = uint64_t(object) << 32 | vtable;
  if (seen.exchange(now) != now || seen_slot.exchange(slot) != slot)
    REXLOG_ERROR("[watch] at {} (after {}): [{:08X}] = {:08X}, its first word {:08X}, entry 5 {:08X}", hook,
                previous.load(), va, object, vtable, slot);
  previous.store(hook);
}
#endif
