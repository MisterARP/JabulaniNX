# JabulaniNX - port nativo (recompilación estática) de
# 2010 FIFA World Cup South Africa (Xbox 360) a Nintendo Switch.
#
# Dos plataformas con el mismo código:
#   - PC     : banco de pruebas y depuración (clang, Ninja).
#   - Switch : NRO con devkitA64 + libnx (+ deko3d desde el hito 5).
#
# Hito 0 (este commit): solo el esqueleto. El runtime ReXGlue/reNut y el código
# recompilado se enganchan aquí en los hitos 1 y 2 (ver docs/hoja-de-ruta.md).

cmake_minimum_required(VERSION 3.25)

# En Switch se usa el toolchain de devkitPro:
#   cmake --preset switch-release   (o -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake)
project(JabulaniNX VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NINTENDO_SWITCH)
    set(JNX_PLATFORM "switch")
else()
    set(JNX_PLATFORM "pc")
endif()
message(STATUS "JabulaniNX: plataforma = ${JNX_PLATFORM}")

# --- Opciones del proyecto ---------------------------------------------------
set(JNX_GAME_DIR "${CMAKE_SOURCE_DIR}/game" CACHE PATH
    "Carpeta con TU copia del juego (default.xex, fifadllzf.xex, datos)")
set(JNX_GENERATED_DIR "${CMAKE_SOURCE_DIR}/generated" CACHE PATH
    "Salida del codegen (no se versiona)")
option(JNX_USE_RENUT_BASE "Compilar contra el SDK/renderer de third_party/renut_nx_ultimate_base (hito 2+)" OFF)
option(JNX_AUTOTEST "Integrar devkitnx (avisos [AT], replay de inputs, frame time)" ON)

# --- Ejecutable -------------------------------------------------------------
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

# devkitnx: header único autotest.h (solo tiene sentido en la consola).
set(JNX_DEVKITNX_DIR "${CMAKE_SOURCE_DIR}/third_party/devkitnx")
if(JNX_AUTOTEST AND JNX_PLATFORM STREQUAL "switch" AND EXISTS "${JNX_DEVKITNX_DIR}/include/autotest.h")
    target_include_directories(jabulaninx PRIVATE "${JNX_DEVKITNX_DIR}/include")
    target_compile_definitions(jabulaninx PRIVATE JNX_HAVE_AUTOTEST=1)
elseif(JNX_PLATFORM STREQUAL "switch")
    target_compile_definitions(jabulaninx PRIVATE AUTOTEST_DISABLE=1)
endif()

if(JNX_USE_RENUT_BASE)
    # Hito 2: aquí entra el SDK ReXGlue con capa Horizon de la base y el código
    # recompilado de los dos módulos (generated/default, generated/fifadllzf).
    message(FATAL_ERROR "JNX_USE_RENUT_BASE todavía no está conectado (hito 2).")
endif()

# --- Empaquetado NRO (Switch) ----------------------------------------------
if(JNX_PLATFORM STREQUAL "switch")
    include(cmake/SwitchNro.cmake)
    jnx_make_nro(jabulaninx)
endif()
