# JabulaniNX: Renut's native renderer (renut_nx_ultimate_base, app/src/renut_engine/gpu) moved to FIFA World Cup 2010's
# game DLL by tools/renut_port/renut_port_fifawc2010.py (hooks, device offsets, guest data). Included from
# JabulaniRexGlue.cmake after the game DLL's target exists, with JNX_RENUT_RENDERER=ON.
#
# The renderer's hooks replace functions of the game DLL (its Direct3D is linked into fifadllzf, not into the
# launcher), so its objects are linked into the DLL's own target: a hook in the executable could not replace a
# function another module calls directly. On the Switch the module is linked into the NRO
# (rexglue_switch_link_module) with its objects, so the same holds there.
#
# The ported copy of the base's app/src, ${JNX_GENERATED_DIR}/renut_app/src, is made at configure (below; the state map
# tools/renut_port/d3d_state_map_fifawc2010.txt comes from tools/renut_port/d3d_state_tables.py).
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
# One source for the renderer (2026-12-18): the base's app/src. The ported copy is brought up to date at every configure
# (tools/renut_port/sync_renut_app.py: only the files whose contents changed are written), and a change to the base's
# app/src or to tools/renut_port configures again. Never edit the copy: the next configure puts the port back.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/renut_port/sync_renut_app.py"
            "${JNX_RENUT_BASE_DIR}" "${RENUT_APP_SRC_DIR}"
            "${CMAKE_SOURCE_DIR}/tools/renut_port/d3d_state_map_fifawc2010.txt"
    RESULT_VARIABLE _jnx_port_result OUTPUT_VARIABLE _jnx_port_out ERROR_VARIABLE _jnx_port_err
    OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _jnx_port_result EQUAL 0)
    message(FATAL_ERROR "The renderer's port failed (tools/renut_port/sync_renut_app.py):\n${_jnx_port_err}")
endif()
message(STATUS "${_jnx_port_out}")
file(GLOB_RECURSE _jnx_port_inputs CONFIGURE_DEPENDS
    "${JNX_RENUT_BASE_DIR}/app/src/*" "${CMAKE_SOURCE_DIR}/tools/renut_port/*.py"
    "${CMAKE_SOURCE_DIR}/tools/renut_port/*.txt" "${JNX_RENUT_BASE_DIR}/tools/renut_offset_sites.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_jnx_port_inputs})
if(NOT EXISTS "${RENUT_APP_DIR}/thirdparty/plume/CMakeLists.txt")
    message(FATAL_ERROR "No ${RENUT_APP_DIR}/thirdparty/plume: set JNX_RENUT_BASE_DIR to a full checkout of the base")
endif()

# The game's shader containers (tools/renut_port: FIFA's shader.big) and the ones the renderer captures at run time
# (renut_shader_capture_dir). An empty folder is valid: the cache starts empty and the captures fill it.
set(RENUT_SHADER_DUMP_DIR "${CMAKE_SOURCE_DIR}/out/renut_shader_dump" CACHE PATH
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

# The Switch: Renut on deko3d (the base's app/cmake/banjo_renut_gpu.cmake, its Switch part, with the base's paths).
# XenosRecomp cannot run in a cross build: the game shaders come from installer/build.py, which
# writes the base's app/out/renut_switch from this project's PC build.
if(REXGLUE_PLATFORM_SWITCH)
    set(PLUME_PLATFORM_SWITCH ON CACHE BOOL "" FORCE)
    set(PLUME_SWITCH_DEVKITPRO "${DEVKITPRO}" CACHE PATH "" FORCE)
    set(PLUME_SWITCH_NVK_ROOT "${REXGLUE_SWITCH_NVK_SDK}" CACHE PATH "" FORCE)
    set(PLUME_SWITCH_NVK_LIBRARY "${REXGLUE_SWITCH_NVK_SDK}/lib/libvulkan.a" CACHE FILEPATH "" FORCE)
    set(PLUME_SWITCH_NVK_LINK ${REXGLUE_SWITCH_NVK} CACHE BOOL "" FORCE)
    set(PLUME_SWITCH_UAM_DIR "${RENUT_APP_DIR}/thirdparty/uam" CACHE PATH "" FORCE)
    set(PLUME_DEKO3D ON CACHE BOOL "deko3d back end (Switch)" FORCE)
    set(BANJO_DEKO3D_HOST_SHADERS ON)
    set(_jnx_host_exe "")
    if(CMAKE_HOST_WIN32)
        set(_jnx_host_exe ".exe")
    endif()
    set(BANJO_DEKO3D_SPIRV_CROSS "${JNX_RENUT_BASE_DIR}/out/deko3d_tools/spirv-cross-build/spirv-cross${_jnx_host_exe}" CACHE FILEPATH
        "SPIRV-Cross for the deko3d host shaders")
    set(BANJO_DEKO3D_UAM "${JNX_RENUT_BASE_DIR}/out/deko3d_tools/uam-build/uam${_jnx_host_exe}" CACHE FILEPATH
        "uam built for the PC, for the deko3d host shaders")
    foreach(_jnx_tool BANJO_DEKO3D_SPIRV_CROSS BANJO_DEKO3D_UAM)
        if(NOT EXISTS "${${_jnx_tool}}")
            message(FATAL_ERROR "No ${${_jnx_tool}}: build the deko3d PC tools (the base's tools/deko3d_build_tools.sh)")
        endif()
    endforeach()
    set(_jnx_renut_shaders "${RENUT_APP_DIR}/out/renut_switch")
    set(BANJO_DEKO3D_GLSL_CPP "${_jnx_renut_shaders}/deko3d_glsl_switch.cpp" CACHE FILEPATH
        "The deko3d GLSL package's source (installer/build.py)" FORCE)
    set(BANJO_RENUT_SHADER_CACHE_CPP "${_jnx_renut_shaders}/shader_cache_switch.cpp" CACHE FILEPATH
        "Renut's shader cache for the Switch build (installer/build.py)" FORCE)
    function(banjo_renut_shader_cache_override TARGET)
        if(NOT EXISTS "${BANJO_RENUT_SHADER_CACHE_CPP}")
            message(FATAL_ERROR "No ${BANJO_RENUT_SHADER_CACHE_CPP}: run installer/build.py")
        endif()
        target_sources(${TARGET} PRIVATE "${BANJO_RENUT_SHADER_CACHE_CPP}")
        # The base's ports 981 and 989: its .incbin names the blob relative to app/; no LTO, whose assembler lacks the -I.
        set_source_files_properties("${BANJO_RENUT_SHADER_CACHE_CPP}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON
                                    COMPILE_OPTIONS "-Wa,-I${RENUT_APP_DIR};-fno-lto")
    endfunction()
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
    "${RENUT_APP_SRC_DIR}/cpu/cast_sites.cpp"  # renut::cast_sites::Apply, which the renderer's in-run A/B names
    "${CMAKE_SOURCE_DIR}/src/renut/jnx_renut_glue.cpp"
    "${CMAKE_SOURCE_DIR}/src/renut/jnx_renut_exports.cpp"
    "${CMAKE_SOURCE_DIR}/src/renut/jnx_overlay.cpp")
target_include_directories(jnx_renut_gpu PRIVATE
    "${RENUT_APP_SRC_DIR}/.."
    "${RENUT_APP_SRC_DIR}"
    "${REXGLUE_ENTRYPOINT_INCLUDE_DIR}"
    "${JNX_REXSDK_DIR}/src/core")
target_link_libraries(jnx_renut_gpu PRIVATE rex::runtime)
if(REXGLUE_PLATFORM_SWITCH)
    target_sources(jnx_renut_gpu PRIVATE "${RENUT_APP_SRC_DIR}/renut_engine/gpu/banjo_renut_deko3d.cpp")
    # The base's in-game menu, and its fonts as byte arrays (as the base's app/CMakeLists.txt makes them).
    target_sources(jnx_renut_gpu PRIVATE
        "${RENUT_APP_SRC_DIR}/game_menu.cpp"
        "${CMAKE_SOURCE_DIR}/src/renut/jnx_game_menu.cpp")
    set(_jnx_fonts_dir "${JNX_REXSDK_DIR}/thirdparty/imgui/misc/fonts")
    set(_jnx_fonts_h "${CMAKE_CURRENT_BINARY_DIR}/game_menu_fonts/game_menu_fonts.h")
    if(NOT EXISTS "${_jnx_fonts_h}")
        set(_jnx_fonts "#pragma once\n")
        foreach(_jnx_pair "ProggyTiny:ProggyTiny" "Roboto:Roboto-Medium" "Karla:Karla-Regular" "Cousine:Cousine-Regular")
            string(REPLACE ":" ";" _jnx_parts "${_jnx_pair}")
            list(GET _jnx_parts 0 _jnx_var)
            list(GET _jnx_parts 1 _jnx_file)
            file(READ "${_jnx_fonts_dir}/${_jnx_file}.ttf" _jnx_hex HEX)
            string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _jnx_hex "${_jnx_hex}")
            string(APPEND _jnx_fonts "alignas(4) static const unsigned char kMenuFont${_jnx_var}[] = {${_jnx_hex}};\n")
        endforeach()
        file(WRITE "${_jnx_fonts_h}" "${_jnx_fonts}")
    endif()
    target_include_directories(jnx_renut_gpu PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/game_menu_fonts")
    if(EXISTS "${BANJO_DEKO3D_GLSL_CPP}")
        target_sources(jnx_renut_gpu PRIVATE "${BANJO_DEKO3D_GLSL_CPP}")
        set_source_files_properties("${BANJO_DEKO3D_GLSL_CPP}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON
                                    COMPILE_OPTIONS "-Wa,-I${RENUT_APP_DIR};-fno-lto")
    else()
        message(FATAL_ERROR "No ${BANJO_DEKO3D_GLSL_CPP}: run installer/build.py")
    endif()
    if(NOT REXGLUE_SWITCH_NVK)
        target_compile_definitions(jnx_renut_gpu PRIVATE BANJO_SWITCH_NO_VULKAN=1)
    endif()
    # RENUT_DIAG_CENSUS_OFF: no per-draw census counting on the console (the base's Switch build, its
    # BANJO_SWITCH_DIAG_CENSUS OFF).
    target_compile_definitions(jnx_renut_gpu PRIVATE RENUT_DIAG_CENSUS_OFF)
    # The SDK reaches these files' hooks by weak reference (RexSwitchAppThread*: the profiler's thread names;
    # RexSwitchKeyboardPausePresentation, RexSwitchGpuKickoffFailed), but rex/platform.h hides every declaration on the
    # Switch and the module's hidden symbols are made local in the NRO, so the SDK's empty ones were used. Default
    # visibility for these two files only.
    set_property(SOURCE
        "${RENUT_APP_SRC_DIR}/profiler/profiler.cpp"
        "${RENUT_APP_SRC_DIR}/renut_engine/gpu/backend/present.cpp"
        TARGET_DIRECTORY jnx_renut_gpu APPEND PROPERTY COMPILE_DEFINITIONS REX_DEFAULT_VISIBILITY)
    # The render thread's hot files without thread-safe statics' guards (the base's banjo_renut_gpu.cmake): their
    # function-local statics are cvars read once, the same value from any thread.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set_property(SOURCE
            "${RENUT_APP_SRC_DIR}/renut_engine/gpu/render/draw.cpp"
            "${RENUT_APP_SRC_DIR}/renut_engine/gpu/guest/command_buffers.cpp"
            "${RENUT_APP_SRC_DIR}/renut_engine/gpu/ultimate.cpp"
            "${RENUT_APP_SRC_DIR}/renut_engine/gpu/banjo_renut_tuning.cpp"
            "${RENUT_APP_SRC_DIR}/renut_engine/gpu/backend/render_thread.cpp"
            TARGET_DIRECTORY jnx_renut_gpu APPEND PROPERTY COMPILE_OPTIONS "-fno-threadsafe-statics")
    endif()
endif()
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

# The Switch: the game module is linked into the NRO as one relocatable object of its own objects only
# (rexglue_switch_link_module), so the renderer's libraries are linked into the executable, with the base app's
# Switch profilers and the base app symbols the SDK and the renderer reference (src/app/jnx_switch_app_symbols.cpp).
if(REXGLUE_PLATFORM_SWITCH)
    target_sources(jabulaninx PRIVATE
        "${CMAKE_SOURCE_DIR}/src/app/jnx_switch_app_symbols.cpp"
        "${RENUT_APP_SRC_DIR}/profiler/cpu_profiler_switch.cpp"
        "${RENUT_APP_SRC_DIR}/profiler/stall_watch_switch.cpp")
    target_include_directories(jabulaninx PRIVATE "${RENUT_APP_SRC_DIR}" "${JNX_REXSDK_DIR}/src/core")
    target_link_libraries(jabulaninx PRIVATE plume renut_zstd renut_smolv renut_xxhash rex::o1heap)
endif()
