// JabulaniNX: finds Renut's renderer in the game DLL (src/renut/jnx_renut_exports.h).
//
// PC: the DLL is loaded here, before the runtime is set up, from the executable's folder (the module registry's
// XexLoadImage later loads the same file and gets this module). Switch: the module is linked into the NRO, so the
// table is a direct call.

#include "jnx_renut_loader.h"

#include <rex/filesystem.h>
#include <rex/logging.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
extern "C" const JnxRenutApi *JnxRenutGetApi();
#endif

const JnxRenutApi *JnxRenutApiGet() {
  static const JnxRenutApi *api = []() -> const JnxRenutApi * {
#if defined(_WIN32)
    const auto path = rex::filesystem::GetExecutableFolder() / "jabulani_fifadllzf.dll";
    HMODULE module = LoadLibraryW(path.c_str());
    if (!module) {
      REXLOG_ERROR("[renut] could not load {} ({}): the emulated GPU draws", path.string(), GetLastError());
      return nullptr;
    }
    const auto get = reinterpret_cast<JnxRenutGetApiFn>(GetProcAddress(module, JNX_RENUT_API_SYMBOL));
    const JnxRenutApi *table = get ? get() : nullptr;
#else
    const JnxRenutApi *table = JnxRenutGetApi();
#endif
    if (!table || table->version != JNX_RENUT_API_VERSION) {
      REXLOG_ERROR("[renut] the game DLL has no renderer table of version {}: the emulated GPU draws",
                   JNX_RENUT_API_VERSION);
      return nullptr;
    }
    return table;
  }();
  return api;
}

const JnxRenutApi *JnxRenutActive() {
  const JnxRenutApi *api = JnxRenutApiGet();
  return api && api->active() ? api : nullptr;
}
