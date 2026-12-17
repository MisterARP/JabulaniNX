# JabulaniNX on the ReXGlue runtime (JNX_USE_RENUT_BASE=ON): the base's SDK, the recompiled launcher in the host
# executable and the recompiled game DLL as its own module library, as the code generator's rexglue.cmake and
# dll_targets.cmake would set them up (those two assume generated/ next to the manifest, which is not our layout).
#
# Generate the code first (tools/codegen.bat): a cross build (the Switch) cannot run the generator.

set(JNX_REXSDK_DIR "${CMAKE_SOURCE_DIR}/third_party/renut_nx_ultimate_base/sdk" CACHE PATH
    "ReXGlue SDK source tree (the reNut base's sdk/)")
set(JNX_RECOMP_DEBUG_INFO "line-tables-only" CACHE STRING
    "Debug info for the generated code: line-tables-only, full or none")

if(NOT EXISTS "${JNX_REXSDK_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "No ReXGlue SDK at ${JNX_REXSDK_DIR}: run 'git submodule update --init third_party/renut_nx_ultimate_base' or set JNX_REXSDK_DIR")
endif()
foreach(_jnx_module launcher fifadll)
    if(NOT EXISTS "${JNX_GENERATED_DIR}/${_jnx_module}/sources.cmake")
        message(FATAL_ERROR "No generated code in ${JNX_GENERATED_DIR}/${_jnx_module}: run tools/codegen.bat first")
    endif()
endforeach()

add_subdirectory("${JNX_REXSDK_DIR}" rexglue-sdk)

# The generated code's own options (rexglue.cmake): guest SEH scopes need asynchronous EH, and line tables keep the
# 4.8 M-instruction DLL's objects small.
set(JNX_RECOMP_OPTIONS "")
if(WIN32)
    if(MSVC AND NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        list(APPEND JNX_RECOMP_OPTIONS /EHa)
    else()
        list(APPEND JNX_RECOMP_OPTIONS -fasync-exceptions)
    endif()
endif()
# The Switch (GCC), as the base's app/CMakeLists.txt builds its game code: no FMA fusing across guest statements and no
# strict aliasing (the 360's floating point and the type-punned guest accesses, as on the PC), no errno bookkeeping in
# math functions (sqrt is one instruction) and no x29 frame chain.
if(REXGLUE_PLATFORM_SWITCH AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    list(APPEND JNX_RECOMP_OPTIONS -ffp-contract=off -fno-strict-aliasing -fno-math-errno -fomit-frame-pointer)
endif()
if(JNX_RECOMP_DEBUG_INFO STREQUAL "none")
    list(APPEND JNX_RECOMP_OPTIONS $<$<CXX_COMPILER_ID:Clang,AppleClang,GNU>:-g0>)
elseif(JNX_RECOMP_DEBUG_INFO STREQUAL "line-tables-only")
    list(APPEND JNX_RECOMP_OPTIONS $<$<CXX_COMPILER_ID:Clang,AppleClang>:-gline-tables-only>)
endif()

# Each generated folder's sources.cmake sets GENERATED_SOURCES.
function(jnx_generated_sources module out_var)
    include("${JNX_GENERATED_DIR}/${module}/sources.cmake")
    set(${out_var} ${GENERATED_SOURCES} PARENT_SCOPE)
endfunction()

function(jnx_recomp_target target module)
    target_include_directories(${target} PRIVATE "${JNX_GENERATED_DIR}/${module}" "${CMAKE_SOURCE_DIR}/src")
    target_link_libraries(${target} PRIVATE rex::runtime)
    target_precompile_headers(${target} PRIVATE "${JNX_GENERATED_DIR}/${module}/${module}_pch.h")
    target_compile_options(${target} PRIVATE ${JNX_RECOMP_OPTIONS})
    rexglue_apply_target_settings(${target})
endfunction()

# The function registration (one function with a call per guest function: ~90,000 in the DLL) at -O0 on the Switch:
# GCC's -O2 ran 30+ minutes on it (the base's BANJO_REGISTER_O0, port 158). It runs once at start.
if(REXGLUE_PLATFORM_SWITCH)
    foreach(_jnx_module launcher fifadll)
        set_property(SOURCE "${JNX_GENERATED_DIR}/${_jnx_module}/${_jnx_module}_register.cpp"
                     APPEND PROPERTY COMPILE_OPTIONS -O0)
        set_property(SOURCE "${JNX_GENERATED_DIR}/${_jnx_module}/${_jnx_module}_register.cpp"
                     PROPERTY SKIP_PRECOMPILE_HEADERS ON)
    endforeach()
endif()

# Host executable: the app, the SDK's main and the recompiled launcher.
jnx_generated_sources(launcher JNX_LAUNCHER_SOURCES)
add_library(jabulaninx_launcher OBJECT ${JNX_LAUNCHER_SOURCES})
jnx_recomp_target(jabulaninx_launcher launcher)

if(WIN32)
    add_executable(jabulaninx WIN32 src/app/main.cpp src/app/jabulani_app.h)
else()
    add_executable(jabulaninx src/app/main.cpp src/app/jabulani_app.h)
endif()
target_include_directories(jabulaninx PRIVATE "${JNX_GENERATED_DIR}/launcher" "${CMAKE_SOURCE_DIR}/src/app")
target_link_libraries(jabulaninx PRIVATE jabulaninx_launcher rex::runtime)
if(WIN32)
    target_link_libraries(jabulaninx PRIVATE winmm)  # timeBeginPeriod (src/app/jabulani_app.h)
endif()
target_compile_definitions(jabulaninx PRIVATE JNX_VERSION="${PROJECT_VERSION}")
# imgui and xxhash are private to rexruntime when the SDK is built from source; the SDK's rex_app.cpp, compiled into
# the host, includes them (the reNut base's app/CMakeLists.txt does the same).
foreach(_jnx_dep imgui xxhash)
    if(TARGET ${_jnx_dep})
        target_include_directories(jabulaninx PRIVATE $<TARGET_PROPERTY:${_jnx_dep},INTERFACE_INCLUDE_DIRECTORIES>)
    endif()
endforeach()
# The SDK's Xenos GPU emulation (Vulkan or D3D12), staged next to the executable; run with --gpu_plugin=xenos.
rexglue_configure_target(jabulaninx GPU_PLUGINS xenos)

# Game DLL: the name the launcher's module registry loads (jabulani_fifadllzf), next to the executable.
if(NOT DEFINED REXGLUE_MODULE_LIBRARY_TYPE)
    set(REXGLUE_MODULE_LIBRARY_TYPE SHARED)
endif()
jnx_generated_sources(fifadll JNX_FIFADLL_SOURCES)
add_library(jabulani_fifadllzf ${REXGLUE_MODULE_LIBRARY_TYPE} ${JNX_FIFADLL_SOURCES})
jnx_recomp_target(jabulani_fifadllzf fifadll)
set_target_properties(jabulani_fifadllzf PROPERTIES CXX_VISIBILITY_PRESET hidden)
rexglue_configure_module_target(jabulani_fifadllzf HOST jabulaninx)
if(REXGLUE_PLATFORM_SWITCH AND COMMAND rexglue_switch_link_module)
    rexglue_switch_link_module(jabulani_fifadllzf HOST jabulaninx)
endif()

# Renut's native renderer in the game DLL (cmake/JabulaniRenut.cmake); off, the SDK's Xenos emulation draws.
option(JNX_RENUT_RENDERER "Link Renut's native renderer (ported to this game) into the game DLL" OFF)
if(JNX_RENUT_RENDERER)
    include("${CMAKE_SOURCE_DIR}/cmake/JabulaniRenut.cmake")
endif()

# The Switch's NRO (the SDK's rexglue_switch_add_nro: nacptool, strip, elf2nro). The game's files go to
# sdmc:/switch/jabulaninx/game_root next to it (src/app/jabulani_app.h OnConfigurePaths).
if(REXGLUE_PLATFORM_SWITCH AND COMMAND rexglue_switch_add_nro)
    set(JNX_SWITCH_ICON "${CMAKE_SOURCE_DIR}/assets/switch/icon.jpg")
    set(_jnx_icon_arg)
    if(EXISTS "${JNX_SWITCH_ICON}")
        set(_jnx_icon_arg ICON "${JNX_SWITCH_ICON}")
    endif()
    # Ryujinx starts an NRO without argv: the SDK then takes this as the executable's path (its folder: game_root,
    # jabulaninx.toml, the logs).
    target_compile_definitions(rexcore PRIVATE REX_SWITCH_FALLBACK_EXE="/switch/jabulaninx/jabulaninx.nro")
    rexglue_switch_add_nro(jabulaninx
        NAME "2010 FIFA World Cup South Africa"
        AUTHOR "JabulaniNX"
        VERSION "${PROJECT_VERSION}"
        ${_jnx_icon_arg})
endif()
