# JabulaniNX - native port (static recompilation) of
# 2010 FIFA World Cup South Africa (Xbox 360) to Nintendo Switch.
#
# Two platforms, same code:
#   - PC     : test bench and debugging (clang, Ninja).
#   - Switch : NRO with devkitA64 + libnx (+ deko3d from milestone 5).
#
# Milestone 0: skeleton only. The ReXGlue/reNut runtime and the recompiled
# code are hooked in here in milestones 1 and 2 (see docs/roadmap.md).

cmake_minimum_required(VERSION 3.25)

# On Switch, devkitPro's toolchain is used:
#   cmake --preset switch-release   (or -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake)
project(JabulaniNX VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NINTENDO_SWITCH OR REXGLUE_PLATFORM_SWITCH)
    set(JNX_PLATFORM "switch")
else()
    set(JNX_PLATFORM "pc")
endif()
message(STATUS "JabulaniNX: platform = ${JNX_PLATFORM}")

# --- Project options -------------------------------------------------------
set(JNX_GAME_DIR "${CMAKE_SOURCE_DIR}/game" CACHE PATH
    "Folder with YOUR copy of the game (default.xex, fifadllzf.xex, data)")
set(JNX_GENERATED_DIR "${CMAKE_SOURCE_DIR}/generated" CACHE PATH
    "Code generation output (not versioned)")
option(JNX_USE_RENUT_BASE "Build against the SDK/renderer in third_party/renut_nx_ultimate_base (milestone 2+)" OFF)
option(JNX_AUTOTEST "Integrate devkitnx ([AT] marks, input replay, frame time)" ON)

if(JNX_USE_RENUT_BASE)
    # Milestone 2: the base's ReXGlue SDK, the recompiled launcher and the recompiled game DLL.
    include(cmake/JabulaniRexGlue.cmake)
else()
    # --- Executable ------------------------------------------------------------
    add_executable(jabulaninx
        src/main.cpp
        src/platform/platform.h
    )

    if(JNX_PLATFORM STREQUAL "switch")
        target_sources(jabulaninx PRIVATE src/platform/switch/platform_switch.cpp)
    else()
        target_sources(jabulaninx PRIVATE src/platform/pc/platform_pc.cpp)
    endif()

    target_include_directories(jabulaninx PRIVATE src)
    target_compile_definitions(jabulaninx PRIVATE
        JNX_VERSION="${PROJECT_VERSION}"
        JNX_GAME_DIR="${JNX_GAME_DIR}"
        $<$<STREQUAL:${JNX_PLATFORM},switch>:JNX_PLATFORM_SWITCH=1>
        $<$<STREQUAL:${JNX_PLATFORM},pc>:JNX_PLATFORM_PC=1>
    )

    if(MSVC)
        target_compile_options(jabulaninx PRIVATE /W4)
    else()
        target_compile_options(jabulaninx PRIVATE -Wall -Wextra)
    endif()

    # devkitnx: single header autotest.h (only meaningful on the console).
    set(JNX_DEVKITNX_DIR "${CMAKE_SOURCE_DIR}/third_party/devkitnx")
    if(JNX_AUTOTEST AND JNX_PLATFORM STREQUAL "switch" AND EXISTS "${JNX_DEVKITNX_DIR}/include/autotest.h")
        target_include_directories(jabulaninx PRIVATE "${JNX_DEVKITNX_DIR}/include")
        target_compile_definitions(jabulaninx PRIVATE JNX_HAVE_AUTOTEST=1)
    elseif(JNX_PLATFORM STREQUAL "switch")
        target_compile_definitions(jabulaninx PRIVATE AUTOTEST_DISABLE=1)
    endif()
endif()

# --- NRO packaging (Switch) ------------------------------------------------
if(JNX_PLATFORM STREQUAL "switch" AND NOT JNX_USE_RENUT_BASE)
    include(cmake/SwitchNro.cmake)
    jnx_make_nro(jabulaninx)
endif()
