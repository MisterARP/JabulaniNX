// JabulaniNX (Switch): the base app's symbols that the SDK and the ported Renut renderer reference, from base files
// this project does not build (app/src/me: Mass Effect's native renderer; app/src/blur_small_alloc.cpp). In the
// executable, not the game module: the SDK's own objects reference some of them, and the module's symbols are local
// after rexglue_switch_link_module. The cvars keep the base's defaults; none of them changes what Renut draws here.

#include <rex/cvar.h>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <switch/runtime/nxlink.h>

#include <atomic>
#include <cstdint>
#include <string>

REXCVAR_DEFINE_BOOL(banjo_vblank_from_display, false, "GPU",
                    "The guest's vblanks follow the display's refreshes (base: me_native_system.cpp)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_INT32(banjo_ring_core, 1, "Banjo", "The ring worker's core (base: me_native_system.cpp)");
REXCVAR_DEFINE_INT32(banjo_prewarm_threads, 1, "Banjo", "Pipeline prewarm threads (base: masseffect_native_draws.cpp)");
REXCVAR_DEFINE_BOOL(banjo_gpu_nvk_draw_contract, true, "Banjo", "(base: masseffect_native_draws.cpp)");
REXCVAR_DEFINE_BOOL(masseffect_native_set4_differences, true, "MASSEFFECT", "(base: masseffect_native_draws.cpp)");
REXCVAR_DEFINE_INT32(masseffect_native_nvk_measure, 64, "MASSEFFECT", "(base: masseffect_native_draws.cpp)");
REXCVAR_DEFINE_BOOL(masseffect_native_nvk_emission, true, "MASSEFFECT", "(base: masseffect_native_draws.cpp)");
REXCVAR_DEFINE_BOOL(masseffect_native_nvk_cbufs, true, "MASSEFFECT", "(base: masseffect_native_draws.cpp)");
REXCVAR_DEFINE_BOOL(masseffect_native_nvk_dynamic, true, "MASSEFFECT", "(base: masseffect_native_draws.cpp)");
REXCVAR_DEFINE_BOOL(masseffect_native_nvk_preload, true, "MASSEFFECT", "(base: masseffect_native_draws.cpp)");

namespace rex::graphics {
// The display's refresh count, waited for (set by Renut's display_sync.cpp; read by the SDK's graphics_system.cpp).
uint64_t (*g_display_refresh_wait)(uint64_t seen, uint64_t timeout_ns) = nullptr;
}  // namespace rex::graphics

// The base's allocation census (blur_small_alloc.cpp): never on here, its report empty.
namespace ssasr_alloc_census {
std::atomic<bool> g_on{false};
std::string Report(double) { return {}; }
}  // namespace ssasr_alloc_census

// Launched by nxlink (hbmenu's netloader, Y): the PC that sent the NRO, where `nxlink -s` listens for the program's
// output (port 28771), as "a.b.c.d:28771"; empty otherwise. src/app/jabulani_app.h sends the log there
// (log_network) unless the config names another listener.
std::string JnxNxlinkLogTarget() {
  if (__nxlink_host.s_addr == 0) return {};
  char ip[INET_ADDRSTRLEN] = {};
  if (!inet_ntop(AF_INET, &__nxlink_host, ip, sizeof(ip))) return {};
  return std::string(ip) + ":" + std::to_string(NXLINK_CLIENT_PORT);
}
