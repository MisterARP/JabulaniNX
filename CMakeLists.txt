# JabulaniNX - native port (static recompilation) of
# 2010 FIFA World Cup South Africa (Xbox 360) to Nintendo Switch.
#
# Two platforms, same code:
#   - PC     : test bench and debugging (clang, Ninja).
#   - Switch : NRO with devkitA64 + libnx (+ deko3d from milestone 5).
#
# The build runs on the reNut base's ReXGlue SDK and renderer (cmake/JabulaniRexGlue.cmake): the recompiled launcher
# and game DLL. JNX_USE_RENUT_BASE must be ON (tools/build_switch.bat sets it).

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
option(JNX_USE_RENUT_BASE "Build against the SDK/renderer of the reNut base (the only build since 2026-12-18)" ON)

if(NOT JNX_USE_RENUT_BASE)
    # The milestone-0 skeleton (src/main.cpp, src/platform/) was removed on 2026-12-18: it no longer built anything.
    message(FATAL_ERROR "JabulaniNX builds only on the reNut base: configure with -DJNX_USE_RENUT_BASE=ON "
                        "(tools/build_switch.bat)")
endif()
include(cmake/JabulaniRexGlue.cmake)
