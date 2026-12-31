// JabulaniNX: the entry points of Renut's renderer for the host application (src/app/jabulani_app.h).
//
// The renderer lives in the game DLL (cmake/JabulaniRenut.cmake): its hooks replace that module's Direct3D. The
// application glue the reNut base keeps in its executable (renut_app.h: OnPreSetup, the overlay drawer, the window's
// resize, the renderer's start and stop) reaches it through this table, which the DLL exports as one C function.
// On the PC the executable loads the DLL early to call it; the launcher's XexLoadImage later gets the same module.
#pragma once

#include <cstdint>
#include <filesystem>

struct ImFontAtlas;

namespace rex {
class Runtime;
struct RuntimeConfig;
namespace ui {
class ImGuiDrawer;
class ImmediateDrawer;
class WindowedAppContext;
struct RawImage;
}  // namespace ui
}  // namespace rex

#define JNX_RENUT_API_VERSION 1u

struct JnxRenutApi {
  uint32_t version;  // JNX_RENUT_API_VERSION
  // banjo_renderer is not "emulated": Renut draws, and the SDK's GPU plugin is not loaded.
  bool (*active)();
  void (*configure_runtime)(rex::RuntimeConfig &config);
  // Owned by the caller (delete it).
  rex::ui::ImmediateDrawer *(*create_overlay_drawer)();
  void (*on_window_resized)();
  bool (*start_renderer)(rex::ui::WindowedAppContext &app_context, rex::ui::ImGuiDrawer *(*imgui_drawer)(void *),
                         void *user);
  void (*prepare_before_game)();
  bool (*capture_frame)(rex::ui::RawImage &out, int timeout_ms);
  void (*shutdown_renderer)();
  // JabulaniNX (2026-12-25, big9): the app's ImGui dialogs (the profiler window; src/renut/jnx_overlay.cpp).
  void (*create_dialogs)(rex::ui::ImGuiDrawer *drawer);
  // JabulaniNX (2026-12-27): the base's in-game menu (src/renut/jnx_game_menu.cpp; null on the PC). The runtime and the
  // drawer are asked for when the menu draws; destroy_game_menu goes before the ImGuiDrawer does.
  void (*configure_fonts)(ImFontAtlas *atlas);
  void (*create_game_menu)(rex::ui::ImGuiDrawer *drawer, const std::filesystem::path &config_path,
                           rex::Runtime *(*runtime)(void *), rex::ui::ImmediateDrawer *(*immediate_drawer)(void *),
                           void *user);
  void (*destroy_game_menu)();
};

#define JNX_RENUT_API_SYMBOL "JnxRenutGetApi"
using JnxRenutGetApiFn = const JnxRenutApi *(*)();
