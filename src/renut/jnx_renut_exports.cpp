// JabulaniNX: the game DLL's table of Renut's renderer entry points (jnx_renut_exports.h).

#include "jnx_renut_exports.h"

#include <rex/runtime.h>
#include <rex/cvar.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/keybinds.h>

#include "renut_engine/gpu/banjo_renut_capture.h"
#include "renut_engine/gpu/banjo_renut_select.h"
#include "renut_engine/gpu/guest/guest_records.h"
#include "renut_engine/gpu/overlay/app_integration.h"

#if defined(_WIN32)
#define JNX_RENUT_EXPORT extern "C" __declspec(dllexport)
#else
#define JNX_RENUT_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace banjo::profiler {
void Start();  // profiler/profiler.cpp
}
#if defined(__SWITCH__)
#include <cerrno>
#include <cstdio>
#include <string>
#include <sys/stat.h>
extern "C" const char *RexSwitchLogDir(void);  // the SDK's log folder (<NRO folder>/logs/rex/)
#endif
namespace renut::gpu {
void S4CaptureRequest(int delay_ms, const char *why);  // render/draw.cpp
}

void JnxCreateDialogs(rex::ui::ImGuiDrawer *drawer);  // jnx_overlay.cpp
#if defined(__SWITCH__)
// jnx_game_menu.cpp
void JnxConfigureFonts(ImFontAtlas *atlas);
void JnxCreateGameMenu(rex::ui::ImGuiDrawer *drawer, const std::filesystem::path &config_path,
                       rex::Runtime *(*runtime)(void *), rex::ui::ImmediateDrawer *(*immediate_drawer)(void *),
                       void *user);
void JnxDestroyGameMenu();
#endif

namespace {

bool Active() { return banjo::renut_gpu::Active(); }

rex::ui::ImmediateDrawer *CreateOverlayDrawer() { return renut::gpu::CreateOverlayDrawer().release(); }

bool StartRenderer(rex::ui::WindowedAppContext &app_context, rex::ui::ImGuiDrawer *(*imgui_drawer)(void *),
                   void *user) {
#if !defined(__SWITCH__)
  // PC: F11 asks for a full frame capture (out/pc/captures), as L3 + R3 does on the Switch; only with
  // s4ep2_frame_capture on (read at start), so a normal run binds nothing.
  if (REXCVAR_QUERY(bool, s4ep2_frame_capture))
    rex::ui::RegisterBind("bind_jnx_frame_capture", "F11", "Capture the next frame whole (s4ep2_frame_capture)",
                          [] { renut::gpu::S4CaptureRequest(0, "key (F11)"); });
#else
  // The Switch: per-thread CPU use, and with banjo_cpu_profiler the 500 Hz sampler's reports of the hottest code (the
  // base's renut_app.h starts it the same way).
  banjo::profiler::Start();
  // The profiler writes nothing to this log and opens its file at its first report, 30 s in: say here whether it runs
  // and whether its folder is there. (An fopen probe here failed with EIO on the console while the profiler's own
  // file, opened later, was written: a false alarm.)
  if (REXCVAR_QUERY(bool, banjo_cpu_profiler)) {
    const std::string dir = RexSwitchLogDir();
    std::string folder = dir;
    if (!folder.empty() && folder.back() == '/') folder.pop_back();
    struct stat st {};
    if (stat(folder.c_str(), &st) == 0) {
      REXLOG_INFO("[profiler] CPU profiler on: a report every 30 s appended to {}banjo_profiler.log (the audio "
                  "counters, gaps and audout underruns, go to rex_profile.log beside it)", dir);
    } else {
      REXLOG_ERROR("[profiler] CPU profiler on, but its folder {} is missing (errno {})", dir, errno);
    }
  } else {
    REXLOG_INFO("[profiler] CPU profiler off (banjo_cpu_profiler)");
  }
#endif
  return renut::gpu::StartRenderer(app_context, [imgui_drawer, user] { return imgui_drawer(user); });
}

bool CaptureFrame(rex::ui::RawImage &out, int timeout_ms) { return renut::gpu::CaptureFrame(out, timeout_ms); }

const JnxRenutApi kApi = {
    JNX_RENUT_API_VERSION,
    &Active,
    &renut::gpu::ConfigureRuntime,
    &CreateOverlayDrawer,
    &renut::gpu::OnWindowResized,
    &StartRenderer,
    &renut::gpu::records::PrepareBeforeGame,
    &CaptureFrame,
    &renut::gpu::ShutdownRenderer,
    &JnxCreateDialogs,
#if defined(__SWITCH__)
    &JnxConfigureFonts,
    &JnxCreateGameMenu,
    &JnxDestroyGameMenu,
#else
    nullptr,
    nullptr,
    nullptr,
#endif
};

}  // namespace

JNX_RENUT_EXPORT const JnxRenutApi *JnxRenutGetApi() { return &kApi; }
