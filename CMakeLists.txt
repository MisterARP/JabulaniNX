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
# Block 2A (beta 2): the generated tree the localized native copies are made from (tools/native/localize_guest.py).
# Default: JNX_GENERATED_DIR. With the post-codegen passes applied to JNX_GENERATED_DIR, point this at the untouched
# tree, so the copies stay what beta 1 built and only one thing changes at a time.
set(JNX_HAND_SOURCE_DIR "${JNX_GENERATED_DIR}" CACHE PATH
    "Generated tree the native copies are localized from (default: JNX_GENERATED_DIR)")
option(JNX_USE_RENUT_BASE "Build against the SDK/renderer of the reNut base (the only build since 2026-12-18)" ON)

if(NOT JNX_USE_RENUT_BASE)
    # The milestone-0 skeleton (src/main.cpp, src/platform/) was removed on 2026-12-18: it no longer built anything.
    message(FATAL_ERROR "JabulaniNX builds only on the reNut base: configure with -DJNX_USE_RENUT_BASE=ON "
                        "(tools/build_switch.bat)")
endif()
include(cmake/JabulaniRexGlue.cmake)

# JNX_HOST_O3: the code written by hand (SDK, renderer, natives, port files) at -O3, whatever the build's own level is. The
# generated game code keeps that level (-O2 in the console builds: smaller, and the base's own flag sweep found it cheaper).
option(JNX_HOST_O3 "Everything but the generated game code at -O3 (Switch)" ON)
function(jnx_host_o3 dir)
    get_property(_t DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_x ${_t})
        get_target_property(_ty ${_x} TYPE)
        if(_ty MATCHES "^(STATIC_LIBRARY|OBJECT_LIBRARY|EXECUTABLE)$" AND NOT _x MATCHES "^(jabulani_fifadllzf|jabulaninx_launcher.*)$")
            target_compile_options(${_x} PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:-O3>)
            get_target_property(_s ${_x} SOURCES)
            foreach(_f ${_s})
                if(_f MATCHES "banjo_hot_(shard|guest)" AND NOT _f MATCHES "\\$<")
                    get_target_property(_d ${_x} SOURCE_DIR)
                    set_property(SOURCE "${_f}" TARGET_DIRECTORY ${_x} APPEND PROPERTY COMPILE_OPTIONS -O2)
                endif()
            endforeach()
        endif()
    endforeach()
    get_property(_subs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
    foreach(_sd ${_subs})
        jnx_host_o3("${_sd}")
    endforeach()
endfunction()
if(JNX_HOST_O3 AND REXGLUE_PLATFORM_SWITCH)
    cmake_language(DEFER CALL jnx_host_o3 "${CMAKE_SOURCE_DIR}")
endif()
