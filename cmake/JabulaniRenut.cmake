# JabulaniNX: Renut's native renderer (renut_nx_ultimate_base, app/src/renut_engine/gpu) moved to FIFA World Cup 2010's
# game DLL by tools/renut_port/renut_port_fifawc2010.py (hooks, device offsets, guest data). Included from
# JabulaniRexGlue.cmake after the game DLL's target exists, with JNX_RENUT_RENDERER=ON.
#
# The renderer's hooks replace functions of the game DLL (its Direct3D is linked into fifadllzf, not into the
# launcher), so its objects are linked into the DLL's own target: a hook in the executable could not replace a
# function another module calls directly. On the Switch the module is linked into the NRO
# (rexglue_switch_link_module) with its objects, so the same holds there.
#
# Before configuring, write the ported copy of the base's app/src into ${JNX_GENERATED_DIR}/renut_app/src:
#   python -I tools/renut_port/renut_port_fifawc2010.py <base>/app generated/renut_app/src <state map> <offset sites>
# (the state map from tools/renut_port/d3d_state_tables.py, the sites from the base's tools/renut_offset_sites.py).
# The base's app/thirdparty is linked next to the copy (its sources and shaders include it by relative paths), and
# its XenosRecomp needs the DirectX Shader Compiler in thirdparty/reblue-XenosRecomp/thirdparty/dxc-bin (bin/x64:
# dxc.exe, dxcompiler.dll, dxil.dll; lib/x64: dxcompiler.lib), which the base's checkout does not carry: the Vulkan
# SDK and the Windows SDK have them.
#
# PC: the executable loads the DLL early for the renderer's entry points (src/app/jnx_renut_loader.cpp).
# banjo_renderer = "emulated" keeps the SDK's emulated Xenos GPU as a reference.

get_filename_component(_jnx_renut_base "${JNX_REXSDK_DIR}" DIRECTORY)
set(JNX_RENUT_BASE_DIR "${_jnx_renut_base}" CACHE PATH
    "The reNut base checkout (its app/ folder: thirdparty, cmake, tools)")
set(RENUT_APP_DIR "${JNX_RENUT_BASE_DIR}/app")
set(RENUT_APP_SRC_DIR "${JNX_GENERATED_DIR}/renut_app/src")
if(NOT EXISTS "${RENUT_APP_SRC_DIR}/renut_engine/gpu/gpu.cmake")
    message(FATAL_ERROR "No ported renderer in ${RENUT_APP_SRC_DIR}: run tools/renut_port/renut_port_fifawc2010.py")
endif()
if(NOT EXISTS "${RENUT_APP_DIR}/thirdparty/plume/CMakeLists.txt")
    message(FATAL_ERROR "No ${RENUT_APP_DIR}/thirdparty/plume: set JNX_RENUT_BASE_DIR to a full checkout of the base")
endif()

# The game's shader containers (tools/renut_port: FIFA's shader.big) and the ones the renderer captures at run time
# (renut_shader_capture_dir). An empty folder is valid: the cache starts empty and the captures fill it.
set(RENUT_SHADER_DUMP_DIR "${CMAKE_SOURCE_DIR}/../out/renut_shader_dump" CACHE PATH
    "FIFA's Xenos shader containers for Renut's shader cache (not versioned)")
file(MAKE_DIRECTORY "${RENUT_SHADER_DUMP_DIR}")

# The base's cmake/banjo_renut_gpu.cmake, for the PC: XenosRecomp gets this build's toolchain.
set(BANJO_RENUT_XENOS_RECOMP_ARGS "")
foreach(_jnx_var CMAKE_C_COMPILER_TARGET CMAKE_CXX_COMPILER_TARGET CMAKE_LINKER_TYPE CMAKE_C_FLAGS CMAKE_CXX_FLAGS
                 CMAKE_AR CMAKE_RC_COMPILER CMAKE_MT)
    if(DEFINED ${_jnx_var} AND NOT "${${_jnx_var}}" STREQUAL "")
        list(APPEND BANJO_RENUT_XENOS_RECOMP_ARGS "-D${_jnx_var}=${${_jnx_var}}")
    endif()
endforeach()
if(TARGET o1heap AND NOT TARGET rex::o1heap)
    add_library(rex::o1heap ALIAS o1heap)
endif()

set(REXGLUE_ENTRYPOINT_INCLUDE_DIR "${JNX_GENERATED_DIR}/fifadll")
include("${RENUT_APP_SRC_DIR}/renut_engine/gpu/gpu.cmake")

add_library(jnx_renut_gpu OBJECT
    "${RENUT_APP_SRC_DIR}/renut_engine/gpu/banjo_renut_select.cpp"
    "${RENUT_APP_SRC_DIR}/renut_engine/gpu/banjo_renut_tuning.cpp"
    "${RENUT_APP_SRC_DIR}/renut_engine/gpu/ultimate.cpp"
    "${RENUT_APP_SRC_DIR}/renut_engine/gpu/sasrt_gpu_round.cpp"
    "${RENUT_APP_SRC_DIR}/renut_engine/gpu/ssasr_host50.cpp"
    "${RENUT_APP_SRC_DIR}/renut_engine/gpu/banjo_renut_checks.cpp"
    "${RENUT_APP_SRC_DIR}/renut_engine/gpu/banjo_renut_record.cpp"
    "${RENUT_APP_SRC_DIR}/renut_engine/display_sync.cpp"
    "${RENUT_APP_SRC_DIR}/renut_engine/perf/frame_stats.cpp"
    # The base's app files the renderer calls: the profiler, the frame cap and the keys of
    # files not built here (katamari_keys.cpp is game-neutral despite its name), and this port's own glue.
    "${RENUT_APP_SRC_DIR}/profiler/profiler.cpp"
    "${RENUT_APP_SRC_DIR}/katamari_keys.cpp"
    "${CMAKE_SOURCE_DIR}/src/renut/jnx_renut_glue.cpp"
    "${CMAKE_SOURCE_DIR}/src/renut/jnx_renut_exports.cpp")
target_include_directories(jnx_renut_gpu PRIVATE
    "${RENUT_APP_SRC_DIR}/.."
    "${RENUT_APP_SRC_DIR}"
    "${REXGLUE_ENTRYPOINT_INCLUDE_DIR}"
    "${JNX_REXSDK_DIR}/src/core")
target_link_libraries(jnx_renut_gpu PRIVATE rex::runtime)
target_compile_options(jnx_renut_gpu PRIVATE ${JNX_RECOMP_OPTIONS})
if(COMMAND rexglue_apply_target_settings)
    rexglue_apply_target_settings(jnx_renut_gpu)
endif()
renut_gpu_setup(jnx_renut_gpu)
# The hooks register (banjo_renut_select.h: KATAMARI_RENUT_HOOKS is the base's name for "this game's addresses").
target_compile_definitions(jnx_renut_gpu PRIVATE KATAMARI_RENUT_HOOKS=1 BANJO_RENUT_RENDERER=1)

# Port 746's bisect build: renut_hooks_off / renut_hooks_only choose the hooks that run, and each hook's first call is
# logged (a new game's first runs).
option(JNX_RENUT_HOOK_BISECT "Renut hooks chosen at run time (renut_hooks_off / renut_hooks_only), first calls logged" OFF)
if(JNX_RENUT_HOOK_BISECT)
    target_compile_definitions(jnx_renut_gpu PRIVATE RENUT_HOOK_BISECT=1)
endif()

target_link_libraries(jabulani_fifadllzf PRIVATE jnx_renut_gpu)
if(WIN32)
    target_link_options(jabulani_fifadllzf PRIVATE "LINKER:/errorlimit:0")
endif()

# The host application's side: the renderer's entry points, from the DLL (src/app/jnx_renut_loader.cpp).
target_sources(jabulaninx PRIVATE "${CMAKE_SOURCE_DIR}/src/app/jnx_renut_loader.cpp")
target_include_directories(jabulaninx PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_definitions(jabulaninx PRIVATE JNX_RENUT_RENDERER=1)
