// JabulaniNX: the game DLL's table of Renut's renderer entry points (jnx_renut_exports.h).

#include "jnx_renut_exports.h"

#include <rex/runtime.h>
#include <rex/ui/immediate_drawer.h>

#include "renut_engine/gpu/banjo_renut_capture.h"
#include "renut_engine/gpu/banjo_renut_select.h"
#include "renut_engine/gpu/guest/guest_records.h"
#include "renut_engine/gpu/overlay/app_integration.h"

#if defined(_WIN32)
#define JNX_RENUT_EXPORT extern "C" __declspec(dllexport)
#else
#define JNX_RENUT_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {

bool Active() { return banjo::renut_gpu::Active(); }

rex::ui::ImmediateDrawer *CreateOverlayDrawer() { return renut::gpu::CreateOverlayDrawer().release(); }

bool StartRenderer(rex::ui::WindowedAppContext &app_context, rex::ui::ImGuiDrawer *(*imgui_drawer)(void *),
                   void *user) {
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
};

}  // namespace

JNX_RENUT_EXPORT const JnxRenutApi *JnxRenutGetApi() { return &kApi; }
