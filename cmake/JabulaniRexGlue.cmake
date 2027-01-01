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

# One float mode for all guest code on the Switch (the base's BLUR_FPCR_ONE_MODE, its default there; rex/ppc/context.h):
# no `msr fpcr` switch in the game code after a thread's first, each a pipeline drain on the A57. Not bit-exact for
# scalar denormals (flushed to zero, as the Xenon's VMX unit already does). A compile-time switch for the SDK runtime and
# every generated file, so it is set before the SDK is added. RENUT_FPCR_SET_AT_START: set at each guest thread's start,
# no test in front of vector code.
if(REXGLUE_PLATFORM_SWITCH OR CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
    option(JNX_FPCR_ONE_MODE "All guest float code in the flush mode (no FPCR switches; Switch)" ON)
    if(JNX_FPCR_ONE_MODE)
        add_compile_definitions(REX_FPCR_ONE_MODE REX_FPCR_SET_AT_START)
    endif()
endif()

# The base's compile-time choices for a Switch build (its app/CMakeLists.txt, where each has its reason and its
# measurement), 2026-12-30: until now only the one float mode above was taken over, and the rest ran in their older
# forms. For the SDK, the renderer and the generated code alike, so they stand before the SDK. JNX_BASE_FORMS=OFF: none.
if(REXGLUE_PLATFORM_SWITCH)
    option(JNX_BASE_FORMS "The base's Switch compile-time forms (fixed context register, store cards, inline atomics)" ON)
    # Not bit-exact (the last bits of a float may differ, as in NRO N4): each has its own switch.
    option(JNX_VMX_FAST_ESTIMATES "vrsqrtefp / vrefp / vlogefp as AArch64 estimates, two Newton steps" OFF)
    option(JNX_VMX_FUSED_MADD "vmaddfp / vnmsubfp as one fused multiply-add" OFF)
    # The generated code must have been over tools/fixed_ctx.py (post_codegen.py's last steps).
    option(JNX_FIXED_CTX "The guest registers' address in x27 for all game code" ${JNX_BASE_FORMS})
    option(JNX_FIXED_CTX_CHECK "Test build: stop where host code enters the game without setting x27" OFF)
    if(JNX_BASE_FORMS)
        # (REX_CARD_*: how a store marks its page's card, exact; the cards themselves come with tools/store_cards.py.)
        add_compile_definitions(REX_NX_SNAN_PASS REX_CARD_VIEWS_ONLY REX_CARD_DIRECT REX_CARD_BIT_TEST REX_CARD_STRAIGHT
                                REX_QUIET_CARDS REX_INDIRECT_SHARED REX_TEXT_ALL_QUIET)
        # GCC's default calls a helper for each atomic, which tests for LSE instructions the A57 does not have.
        add_compile_options(-mno-outline-atomics)
        # GCC 16.1's early register allocation pass miscompiles (sub_8282F274, the green bands of 2026-12-27).
        add_compile_options(-mearly-ra=none)
        add_link_options(-mearly-ra=none)
    endif()
    # Store cards (tools/store_cards.py): each guest store marks its page, and the renderer proves its cached vertex and
    # index copies by the marks (banjo_renut_store_cards). OFF compiles the marks out. Functions written by hand that
    # write geometry, indices or textures mark their pages too (src/native/jnx_store_cards.h).
    option(JNX_STORE_CARDS "Guest stores mark their page's card, for the renderer's cached copies" OFF)
    if(NOT JNX_STORE_CARDS)
        add_compile_definitions(REX_STORE_CARDS_OFF)
    endif()
    if(JNX_VMX_FAST_ESTIMATES)
        add_compile_definitions(REX_VMX_FAST_ESTIMATES)
    endif()
    if(JNX_VMX_FUSED_MADD)
        add_compile_definitions(REX_VMX_FUSED_MADD)
    endif()
    if(JNX_FIXED_CTX)
        add_compile_definitions(RENUT_FIXED_CTX)
        if(JNX_FIXED_CTX_CHECK)
            add_compile_definitions(RENUT_FIXED_CTX_CHECK)
        endif()
    endif()
endif()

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
# build N (2026-12-26): -fno-finite-loops on the recompiled code (the game DLL and the launcher): GCC may otherwise
# assume a loop without side effects ends, and drop a guest spin-wait whose exit another thread makes. Per function
# in the LTO stream, so the compile flag carries through the LTO link.
option(JNX_NO_FINITE_LOOPS "-fno-finite-loops on the recompiled code (Switch, GCC)" OFF)
if(JNX_NO_FINITE_LOOPS AND REXGLUE_PLATFORM_SWITCH AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    list(APPEND JNX_RECOMP_OPTIONS -fno-finite-loops)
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

function(jnx_host_sources target module)
    jnx_generated_sources(${module} _jnx_generated)
    get_target_property(_jnx_all ${target} SOURCES)
    foreach(_jnx_s ${_jnx_all})
        if(NOT _jnx_s IN_LIST _jnx_generated AND _jnx_s MATCHES "\\.cpp$" AND NOT _jnx_s MATCHES "jnx_native_plain")
            set_property(SOURCE "${_jnx_s}" APPEND PROPERTY COMPILE_OPTIONS -UREX_GUEST_TU
                         "--include=${CMAKE_SOURCE_DIR}/src/native/jnx_host_calls.h")
            # The hand-written loops (the EA mixer above all) are made for -O3: the base builds everything with -O2, and
            # the mixer then cost 10 % more per block on the console (test 50a: 4.94 ms against N3's 4.47).
            if(_jnx_s MATCHES "/src/native/" AND REXGLUE_PLATFORM_SWITCH)
                set_property(SOURCE "${_jnx_s}" APPEND PROPERTY COMPILE_OPTIONS -O3)
            endif()
        endif()
    endforeach()
endfunction()

function(jnx_recomp_target target module)
    target_include_directories(${target} PRIVATE "${JNX_GENERATED_DIR}/${module}" "${CMAKE_SOURCE_DIR}/src")
    target_link_libraries(${target} PRIVATE rex::runtime)
    target_precompile_headers(${target} PRIVATE "${JNX_GENERATED_DIR}/${module}/${module}_pch.h")
    target_compile_options(${target} PRIVATE ${JNX_RECOMP_OPTIONS})
    # The generated code (rex/ppc/func.h: plain calls, x27 reserved). The hand-written files of the same target take it
    # back (jnx_host_sources, below): they enter the game's code through RexGuestCall.
    target_compile_definitions(${target} PRIVATE REX_GUEST_TU=1)
    rexglue_apply_target_settings(${target})
endfunction()

# The function registration (one function with a call per guest function: ~90,000 in the DLL) at -O0 on the Switch:
# GCC's -O2 ran 30+ minutes on it (the base's BANJO_REGISTER_O0, port 158). It runs once at start.
if(REXGLUE_PLATFORM_SWITCH)
    foreach(_jnx_module launcher fifadll)
        file(STRINGS "${JNX_GENERATED_DIR}/${_jnx_module}/${_jnx_module}_register.cpp" _jnx_table REGEX "REX_REGISTER_TABLE")
        if(_jnx_table)  # the base's port 2630: a table of 8 bytes a function; never GIMPLE (it names the functions in asm)
            set_property(SOURCE "${JNX_GENERATED_DIR}/${_jnx_module}/${_jnx_module}_register.cpp"
                         APPEND PROPERTY COMPILE_DEFINITIONS REX_REGISTER_TABLE=1)
            set_property(SOURCE "${JNX_GENERATED_DIR}/${_jnx_module}/${_jnx_module}_register.cpp"
                         APPEND PROPERTY COMPILE_OPTIONS -fno-lto)
        endif()
        set_property(SOURCE "${JNX_GENERATED_DIR}/${_jnx_module}/${_jnx_module}_register.cpp"
                     APPEND PROPERTY COMPILE_OPTIONS -O0)
        set_property(SOURCE "${JNX_GENERATED_DIR}/${_jnx_module}/${_jnx_module}_register.cpp"
                     PROPERTY SKIP_PRECOMPILE_HEADERS ON)
    endforeach()
endif()

# 2026-12-27 (green bands in the movies, A/N): GCC 16.1 -O3 miscompiles sub_8282F274 (the game's unaligned VMX copy,
# which every chroma row of a movie frame takes) once guest accesses lose volatile (tools/pch_no_volatile.py): register
# allocation overwrites the byte-reverse mask (a constant in GIMPLE) with a guest load and uses it as the tbl index, so
# chroma bytes come out 0 (green). With volatile the file compiles right (fifadll_recomp.314.cpp checked at -S: 3
# self-indexed tbl without, 0 with; the whole A ELF had this pattern only in that function). That file keeps volatile.
# JNX_VOLATILE_SOURCES: the generated files that keep volatile guest accesses (no pch: they include it themselves).
set(JNX_VOLATILE_SOURCES "fifadll/fifadll_recomp.107.cpp" CACHE STRING "Generated files compiled with volatile guest accesses")
foreach(_jnx_vf ${JNX_VOLATILE_SOURCES})
    set_property(SOURCE "${JNX_GENERATED_DIR}/${_jnx_vf}" APPEND PROPERTY COMPILE_DEFINITIONS REX_GUEST_VOLATILE=volatile)
    set_property(SOURCE "${JNX_GENERATED_DIR}/${_jnx_vf}" PROPERTY SKIP_PRECOMPILE_HEADERS ON)
endforeach()

# Host executable: the app, the SDK's main and the recompiled launcher.
jnx_generated_sources(launcher JNX_LAUNCHER_SOURCES)
add_library(jabulaninx_launcher OBJECT ${JNX_LAUNCHER_SOURCES})
jnx_recomp_target(jabulaninx_launcher launcher)

if(WIN32)
    add_executable(jabulaninx WIN32 src/app/main.cpp src/app/jabulani_app.h src/app/jnx_app_switches.cpp src/app/jnx_dlc.cpp)
else()
    add_executable(jabulaninx src/app/main.cpp src/app/jabulani_app.h src/app/jnx_app_switches.cpp src/app/jnx_dlc.cpp)
endif()
if(REXGLUE_PLATFORM_SWITCH)
    target_sources(jabulaninx PRIVATE src/app/jnx_switch_ui.cpp)  # the Switch's buttons in the game's screens
    target_sources(jabulaninx PRIVATE src/app/jnx_pgo.cpp)  # PGO counts (does nothing unless JNX_PGO=generate)
    # NRO big5: the base's per-thread small-block arena for the host's C++ allocations (blur_small_alloc_mb, 32 MB;
    # 0 in the toml: off), so the render thread's work items no longer wait on newlib's malloc lock.
    target_sources(jabulaninx PRIVATE "${JNX_REXSDK_DIR}/../app/src/blur_small_alloc.cpp")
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
    # JNX_SWITCH_LTO (below): the game DLL's objects are GIMPLE, so its merge into the NRO runs the link-time
    # optimisation of the whole DLL (sdk/cmake/rexglue_switch.cmake, REXGLUE_SWITCH_MODULE_LTO_FLAGS).
    option(JNX_SWITCH_LTO "Link-time optimisation of the Switch build" OFF)
    set(JNX_SWITCH_LTO_JOBS "4" CACHE STRING "Parallel LTRANS jobs of the Switch LTO link")
    # JNX_PGO (the base's BANJO_PGO, app/CMakeLists.txt, ported; docs: its pgo-lto.md): generate, an NRO that counts
    # every branch of the game DLL, the launcher, the renderer and the SDK runtime and streams the counts to
    # pgo/jnx_pgo_<N>.stream next to the NRO (src/app/jnx_pgo.cpp); use, those counts merged on the PC
    # (tools/pgo/pgo_merge.py) from JNX_PGO_DIR guide the optimisation. Both need the same sources at the same path.
    set(JNX_PGO "" CACHE STRING "Profile-guided optimisation of the Switch build: empty, generate or use")
    set_property(CACHE JNX_PGO PROPERTY STRINGS "" generate use)
    set(JNX_PGO_DIR "${CMAKE_SOURCE_DIR}/pgo" CACHE PATH "Folder of the PGO profile (.gcda files)")
    get_filename_component(_jnx_pgo_dir "${JNX_PGO_DIR}" ABSOLUTE)
    # backslashes on Windows, as the base does (nfsmw-nx: GCC's -fprofile-prefix-path needs the native separators)
    file(TO_NATIVE_PATH "${_jnx_pgo_dir}" _jnx_pgo_dir)
    file(TO_NATIVE_PATH "${CMAKE_BINARY_DIR}" _jnx_pgo_prefix)
    set(_jnx_pgo "")
    if(JNX_PGO STREQUAL "generate")
        set(_jnx_pgo "-fprofile-generate=${_jnx_pgo_dir}" "-fprofile-prefix-path=${_jnx_pgo_prefix}"
                     -fno-profile-values -fprofile-update=single -fprofile-info-section=gcov_info)
    elseif(JNX_PGO STREQUAL "use")
        file(GLOB _jnx_pgo_gcda "${JNX_PGO_DIR}/*.gcda")
        if(NOT _jnx_pgo_gcda)
            message(FATAL_ERROR "JNX_PGO=use: no profile in ${_jnx_pgo_dir} (tools/pgo/pgo_merge.py makes it)")
        endif()
        # -fprofile-correction: counts taken without atomic updates while several threads ran the same code
        set(_jnx_pgo "-fprofile-use=${_jnx_pgo_dir}" "-fprofile-prefix-path=${_jnx_pgo_prefix}" -fprofile-correction
                     -fno-profile-values -fprofile-partial-training -Wno-missing-profile -Wno-coverage-mismatch)
    elseif(JNX_PGO)
        message(FATAL_ERROR "JNX_PGO must be empty, generate or use (got ${JNX_PGO})")
    endif()
    if(JNX_SWITCH_LTO)
        set(REXGLUE_SWITCH_MODULE_LTO_FLAGS -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -ftls-model=local-exec
            -fPIE -O3 -ffunction-sections -fdata-sections -flto=${JNX_SWITCH_LTO_JOBS} -flto-partition=balanced
            -ffp-contract=off -fno-strict-aliasing ${_jnx_pgo})
        if(JNX_BASE_FORMS)
            list(APPEND REXGLUE_SWITCH_MODULE_LTO_FLAGS -mearly-ra=none -mno-outline-atomics)
        endif()
        if(JNX_FIXED_CTX)
            list(APPEND REXGLUE_SWITCH_MODULE_LTO_FLAGS -ffixed-x27)
        endif()
    endif()
    rexglue_switch_link_module(jabulani_fifadllzf HOST jabulaninx)
endif()
# Native copies of the hottest guest functions (tools/native/localize_guest.py; docs/switch_roadmap.md): the generated
# statements with the guest registers in C++ locals, each the strong definition of its sub_X that replaces the
# generated weak alias at link time. Validated on the PC by tools/native/harness. The Switch only: GCC emits the weak
# aliases this needs (COFF has none).
# JNX_NATIVE_AUDIO: the EA audio mixer's six hottest functions (the RwAudioCore Dac thread, 73 % of a core in a match).
option(JNX_NATIVE_AUDIO "Native copies of the six hottest audio functions (the Switch)" ON)
# sub_82F97B98 (the per-voice DSP) is left out: its copy came out twice the original's size (83 KB), and on the console
# it took 21 % more time than the original (206 ms per second against 170; the profiler of 2026-12-17). The other five
# took 6-33 % less.
# sub_82F941E8, sub_82F95048 and sub_82F8E760 moved to the second batch (2026-12-22, NRO big6): their copies are the
# fallbacks of the hand-written ones (JNX_HAND, src/native/jnx_hand_mix.cpp).
# sub_82F94838 moved to the second batch (2026-12-22, NRO big6.1): its copy is the fallback of the hand-localized one
# (src/native/jnx_hand_mix_94838.cpp).
# sub_82F8FC98 moved to the second batch (2026-12-22, NRO big7): its copy is the fallback of the hand-localized one
# (src/native/jnx_hand_mix_8fc98.cpp). No function is left here.
set(JNX_NATIVE_AUDIO_FUNCS)
if(JNX_NATIVE_AUDIO AND JNX_NATIVE_AUDIO_FUNCS AND REXGLUE_PLATFORM_SWITCH)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_jnx_native_audio "${JNX_GENERATED_DIR}/native/fifadll_native_audio.cpp")
    add_custom_command(OUTPUT "${_jnx_native_audio}"
        COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/native/localize_guest.py"
                --gen "${JNX_HAND_SOURCE_DIR}/fifadll" --out "${_jnx_native_audio}" ${JNX_NATIVE_AUDIO_FUNCS}
        DEPENDS "${CMAKE_SOURCE_DIR}/tools/native/localize_guest.py" "${JNX_HAND_SOURCE_DIR}/fifadll/codegen.stamp"
        COMMENT "Native copies of the audio functions"
        VERBATIM)
    target_sources(jabulani_fifadllzf PRIVATE "${_jnx_native_audio}")
endif()

# JNX_NATIVE_GAME: the match's hot game functions (the console profiler of 2026-12-17): the player matrices
# (sub_82A81E50, main thread), a scene walk (sub_82833540), animation (sub_82FF94D8, sub_8383F548). Kept: the copies
# no bigger than the originals and with clearly fewer memory accesses (AArch64, -O3), equal to the originals on the PC
# harness (sub_82A81E50: the few differences its original shows against itself, NaN and garbage data).
option(JNX_NATIVE_GAME "Native copies of the match's hot game functions (the Switch)" ON)
# sub_82A81E50 moved to the second batch (2026-12-18): its copy is the fallback of the hand-written one (JNX_HAND).
# sub_82833540 moved to the second batch (2026-12-19): its copy is the fallback of the host memcpy (jnx_memcpy.cpp).
set(JNX_NATIVE_GAME_FUNCS sub_82FF94D8 sub_8383F548)
# JNX_NATIVE_PLAIN (2026-12-30): localize_guest.py reads the generator's raw code, where every register is in ctx and a
# return is a line of its own. Over code that has been through the base's post_codegen.py it loses results: a return
# is "{ REX_CARD_FLUSH_G(); return; }" there and got no write-back of the locals. That code keeps its registers in
# locals by itself, so the copies are not needed: jnxn_sub_X just enters the generated function. OFF: the raw code only.
option(JNX_NATIVE_PLAIN "jnxn_ copies are the generated functions themselves (post_codegen.py's output)" ON)
if(JNX_NATIVE_GAME AND NOT JNX_NATIVE_PLAIN AND REXGLUE_PLATFORM_SWITCH)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_jnx_native_game "${JNX_GENERATED_DIR}/native/fifadll_native_game.cpp")
    add_custom_command(OUTPUT "${_jnx_native_game}"
        COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/native/localize_guest.py"
                --gen "${JNX_HAND_SOURCE_DIR}/fifadll" --out "${_jnx_native_game}" ${JNX_NATIVE_GAME_FUNCS}
        DEPENDS "${CMAKE_SOURCE_DIR}/tools/native/localize_guest.py" "${JNX_HAND_SOURCE_DIR}/fifadll/codegen.stamp"
        COMMENT "Native copies of the hot game functions"
        VERBATIM)
    target_sources(jabulani_fifadllzf PRIVATE "${_jnx_native_game}")
endif()

# JNX_NATIVE_BATCH: the second batch (the console profile of 2026-12-18, log 043): copies equal to the originals on the
# PC harness and faster there, generated as jnxn_sub_* and switched at run time by src/native/jnx_native_batch.cpp
# (jnx_native_batch in the toml, on by default).
option(JNX_NATIVE_BATCH "Second batch of native copies, switchable at run time (the Switch)" ON)
# sub_82A81E50: generated here as jnxn_sub_82A81E50, switched by src/native/jnx_hand.cpp (not jnx_native_batch.cpp).
# sub_82833540: generated as jnxn_sub_82833540, switched by src/native/jnx_memcpy.cpp.
# sub_82F941E8, sub_82F95048, sub_82F8E760: generated as jnxn_, switched by src/native/jnx_hand.cpp (jnx_hand_mix_*).
# sub_82F94838: generated as jnxn_, switched by src/native/jnx_hand_mix_94838.cpp (jnx_hand_mix_94838).
# sub_82F8FC98: generated as jnxn_, switched by src/native/jnx_hand_mix_8fc98.cpp (jnx_hand_mix_8fc98).
set(JNX_NATIVE_BATCH_FUNCS sub_82F2BB48 sub_832D7880 sub_82A36CB0 sub_826C63B8 sub_82EB97B0 sub_82A81E50 sub_82833540
    sub_82A78728 sub_82F941E8 sub_82F95048 sub_82F8E760 sub_82F94838 sub_82F8FC98)
if(JNX_NATIVE_BATCH AND REXGLUE_PLATFORM_SWITCH)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_jnx_native_batch "${JNX_GENERATED_DIR}/native/fifadll_native_batch.cpp")
    if(JNX_NATIVE_PLAIN)
        set(_jnx_native_batch "${CMAKE_BINARY_DIR}/jnx_native_plain.cpp")
        set(_jnx_plain "// Written by cmake/JabulaniRexGlue.cmake (JNX_NATIVE_PLAIN)\n#include \"fifadll_pch.h\"\n")
        foreach(_f IN LISTS JNX_NATIVE_BATCH_FUNCS)
            string(APPEND _jnx_plain "extern \"C\" REX_FUNC(__imp__${_f});\n"
                   "extern \"C\" REX_FUNC(jnxn_${_f}) { __imp__${_f}(ctx, base); }\n")
        endforeach()
        file(CONFIGURE OUTPUT "${_jnx_native_batch}" CONTENT "${_jnx_plain}" @ONLY)
    else()
    add_custom_command(OUTPUT "${_jnx_native_batch}"
        COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/native/localize_guest.py"
                --gen "${JNX_HAND_SOURCE_DIR}/fifadll" --out "${_jnx_native_batch}" --prefix jnxn_ --no-override
                ${JNX_NATIVE_BATCH_FUNCS}
        DEPENDS "${CMAKE_SOURCE_DIR}/tools/native/localize_guest.py" "${JNX_HAND_SOURCE_DIR}/fifadll/codegen.stamp"
        COMMENT "Native copies of the second batch"
        VERBATIM)
    endif()
    target_sources(jabulani_fifadllzf PRIVATE "${_jnx_native_batch}" "${CMAKE_SOURCE_DIR}/src/native/jnx_native_batch.cpp"
        "${CMAKE_SOURCE_DIR}/src/native/jnx_memcpy.cpp")
endif()

# JNX_HAND: game functions written by hand (src/native/jnx_hand_*.cpp: the recompiled code's own expressions, the values
# in host registers), each switched at run time by src/native/jnx_hand.cpp (jnx_hand_* in the toml, on by default).
# Checked against the originals on the PC harness (tools/native/harness, JNX_NATIVE_HARNESS_HAND).
option(JNX_HAND "Hand-written game functions, switchable at run time (the Switch)" ON)
if(JNX_HAND AND REXGLUE_PLATFORM_SWITCH)
    # The functions made from the recompiled code's own statements are never in the repository: each build writes them
    # from its own generated code (tools/native/hand_sources.py, tools/native/recipes). Their text comes from code
    # generated with config/codegen/jabulani_manifest.toml, the options they were written on (JNX_HAND_TEXT_DIR), not
    # from the optimised code of JNX_GENERATED_DIR.
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(JNX_HAND_TEXT_DIR "${CMAKE_SOURCE_DIR}/out/hand_text" CACHE PATH "Generated tree the hand functions are made from")
    set(_jnx_hand_dir "${JNX_GENERATED_DIR}/native/hand")
    set(_jnx_hand_made)
    foreach(_f matrices mixer mix_callers mix_94838 mix_8fc98 mix_round2)
        list(APPEND _jnx_hand_made "${_jnx_hand_dir}/jnx_hand_${_f}.cpp")
    endforeach()
    file(GLOB _jnx_hand_inputs CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tools/native/*.py"
        "${CMAKE_SOURCE_DIR}/tools/native/*.inc" "${CMAKE_SOURCE_DIR}/tools/native/recipes/*.recipe")
    add_custom_command(OUTPUT ${_jnx_hand_made}
        COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/native/hand_sources.py"
                --gen "${JNX_HAND_TEXT_DIR}/fifadll" --out "${_jnx_hand_dir}"
        COMMAND ${CMAKE_COMMAND} -E touch ${_jnx_hand_made}
        DEPENDS ${_jnx_hand_inputs} "${JNX_HAND_TEXT_DIR}/fifadll/codegen.stamp"
        COMMENT "Hand-tuned game functions, from the recompiled code"
        VERBATIM)
    target_sources(jabulani_fifadllzf PRIVATE ${_jnx_hand_made}
        "${CMAKE_SOURCE_DIR}/src/native/jnx_hand.cpp"
        "${CMAKE_SOURCE_DIR}/src/native/jnx_hand_pose.cpp"
        "${CMAKE_SOURCE_DIR}/src/native/jnx_hand_mix.cpp"
        "${CMAKE_SOURCE_DIR}/src/native/jnx_hand_mix_cvars.cpp"
        "${CMAKE_SOURCE_DIR}/src/native/jnx_mix_silent.cpp"
        "${CMAKE_SOURCE_DIR}/src/native/jnx_mix_zero.cpp"
        "${CMAKE_SOURCE_DIR}/src/native/jnx_mix_census.cpp"
        "${CMAKE_SOURCE_DIR}/src/native/jnx_hand_lim4.cpp"
        "${CMAKE_SOURCE_DIR}/src/native/jnx_tick_sleep.cpp"
)
endif()

# Block 2A (beta 2): the per-iteration frame log (src/native/jnx_frame_log.cpp, toml jnx_frame_log) holds about ten
# game functions behind strong overrides even with its key off: out of the normal build, a diagnostic build only.
option(JNX_FRAME_LOG "Build the per-iteration frame log (src/native/jnx_frame_log.cpp); a diagnostic build only" OFF)
if(JNX_FRAME_LOG AND JNX_HAND AND REXGLUE_PLATFORM_SWITCH)
    target_sources(jabulani_fifadllzf PRIVATE "${CMAKE_SOURCE_DIR}/src/native/jnx_frame_log.cpp")
elseif(JNX_HAND AND REXGLUE_PLATFORM_SWITCH)
    # The light step meter (src/native/jnx_step_meter.cpp, toml jnx_step_meter): hooks only sub_8265B2F8, which the
    # frame log also hooks, so it is built whenever the frame log is not.
    target_sources(jabulani_fifadllzf PRIVATE "${CMAKE_SOURCE_DIR}/src/native/jnx_step_meter.cpp")
endif()

# The game's timed busy-wait as a host sleep (src/native/jnx_waits.cpp; jnx_wait_sleep, on by default) and the VP6
# videos' frame timing, a log (src/native/jnx_video_timing.cpp; jnx_video_timing), kept until the videos are fixed.
if(REXGLUE_PLATFORM_SWITCH)
    target_sources(jabulani_fifadllzf PRIVATE "${CMAKE_SOURCE_DIR}/src/native/jnx_waits.cpp"
                                             "${CMAKE_SOURCE_DIR}/src/native/jnx_unlocks.cpp"
                                             "${CMAKE_SOURCE_DIR}/src/native/jnx_audio_client.cpp"
                                             "${CMAKE_SOURCE_DIR}/src/native/jnx_glitch_watch.cpp"
                                             "${CMAKE_SOURCE_DIR}/src/native/jnx_measure.cpp"
                                             "${CMAKE_SOURCE_DIR}/src/native/jnx_video_timing.cpp")
    target_include_directories(jabulani_fifadllzf PRIVATE "${CMAKE_SOURCE_DIR}/src")
    # The VP6 movies decoded by FFmpeg (src/native/jnx_video.cpp; jnx_video_ffmpeg): the SDK's own FFmpeg (4.4), whose
    # VP6 decoder sdk/thirdparty/FFmpeg/config_jabulani_vp6.h turns on, at the game's macroblock-row decode
    # (sub_82EB5B00), which both of the game's decoders (plain and jobified) reach. The first try (2026-12-18, at
    # sub_82EB2ED0 only) never ran: the game builds the jobified decoder, whose slices are sub_82EB3098.
    option(JNX_VIDEO_FFMPEG "Decode the VP6 movies with FFmpeg on the Switch" ON)
    if(JNX_VIDEO_FFMPEG AND TARGET libavcodec)
        target_sources(jabulani_fifadllzf PRIVATE "${CMAKE_SOURCE_DIR}/src/native/jnx_video.cpp")
        target_link_libraries(jabulani_fifadllzf PRIVATE libavcodec)
    endif()
endif()

if(REXGLUE_PLATFORM_SWITCH)
    jnx_host_sources(jabulani_fifadllzf fifadll)
endif()

# The machine-made copies of the hot functions (the base's tools/localize_native.py --bulk, written into
# <generated>/fifadll/hot by tools/post_codegen.py from a console profile): each takes its function's symbol (the base's
# SASRT_HOT_IN_PLACE), its guest registers in locals, its small callees inside. Off: the generated functions alone.
option(JNX_HOT_COPIES "The hot functions' localized copies, in place of their generated functions" ON)
file(GLOB _jnx_hot_headers "${JNX_GENERATED_DIR}/fifadll/hot/n_*.h")
if(JNX_HOT_COPIES AND _jnx_hot_headers AND REXGLUE_PLATFORM_SWITCH)
    list(LENGTH _jnx_hot_headers _jnx_hot_count)
    set(_jnx_base_app "${JNX_REXSDK_DIR}/../app/src")
    # the base's files name the generated header after its own project
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/jnx_hot/renut_pch.h" CONTENT "#pragma once\n#include \"fifadll_pch.h\"\n")
    target_include_directories(jabulani_fifadllzf PRIVATE "${CMAKE_BINARY_DIR}/jnx_hot")
    foreach(_k RANGE 0 11)
        set(_jnx_shard "${_jnx_base_app}/cpu/banjo_hot_shard_${_k}.cpp")
        target_sources(jabulani_fifadllzf PRIVATE "${_jnx_shard}")
        set_property(SOURCE "${_jnx_shard}" APPEND PROPERTY COMPILE_DEFINITIONS
                     BANJO_HOT_IN_PLACE=1 BANJO_HOT_GUARD_FORMS=0 SASRT_HOT_CARD_RUNS)
        set_property(SOURCE "${_jnx_shard}" APPEND PROPERTY INCLUDE_DIRECTORIES "${_jnx_base_app}")
    endforeach()
    message(STATUS "JabulaniNX: ${_jnx_hot_count} hot functions as localized copies")
endif()

# Renut's native renderer in the game DLL (cmake/JabulaniRenut.cmake); off, the SDK's Xenos emulation draws.
option(JNX_RENUT_RENDERER "Link Renut's native renderer (ported to this game) into the game DLL" OFF)
if(JNX_RENUT_RENDERER)
    include("${CMAKE_SOURCE_DIR}/cmake/JabulaniRenut.cmake")
endif()

# The Switch's NRO (the SDK's rexglue_switch_add_nro: nacptool, strip, elf2nro). The game's files go to
# sdmc:/switch/jabulaninx/game_root next to it (src/app/jabulani_app.h OnConfigurePaths).
if(REXGLUE_PLATFORM_SWITCH AND COMMAND rexglue_switch_add_nro)
    # The NRO's metadata. The icon and the author are local settings (the cache): the icon is the owner's own file,
    # never committed (assets/ is git-ignored).
    set(JNX_SWITCH_ICON "${CMAKE_SOURCE_DIR}/assets/switch/icon.jpg" CACHE FILEPATH "The NRO's icon (a 256x256 JPEG)")
    set(JNX_SWITCH_AUTHOR "JabulaniNX" CACHE STRING "The NRO's author field")
    set(JNX_SWITCH_VERSION "0.9.99" CACHE STRING "The NRO's version field (hbmenu shows it)")
    set(_jnx_icon_arg)
    if(EXISTS "${JNX_SWITCH_ICON}")
        set(_jnx_icon_arg ICON "${JNX_SWITCH_ICON}")
    endif()
    # Ryujinx starts an NRO without argv: the SDK then takes this as the executable's path (its folder: game_root,
    # jabulaninx.toml, the logs).
    target_compile_definitions(rexcore PRIVATE REX_SWITCH_FALLBACK_EXE="/switch/jabulaninx/jabulaninx.nro")
    rexglue_switch_add_nro(jabulaninx
        NAME "2010 FIFA World Cup South Africa"
        AUTHOR "${JNX_SWITCH_AUTHOR}"
        VERSION "${JNX_SWITCH_VERSION}"
        ${_jnx_icon_arg})
endif()

# The PC test harness of the localized copies (tools/native/harness/harness_main.cpp): the originals of the copies'
# closure and the copies, from generated/native/harness (tools/native/harness_sources.py), against each other.
option(JNX_NATIVE_HARNESS "Build the PC test harness of the native copies (tools/native/harness)" OFF)
if(JNX_NATIVE_HARNESS AND WIN32)
    set(_jnx_harness_dir "${JNX_GENERATED_DIR}/native/harness")
    add_executable(jnx_native_harness
        tools/native/harness/harness_main.cpp
        "${_jnx_harness_dir}/harness_orig.cpp"
        "${_jnx_harness_dir}/harness_local.cpp")
    jnx_recomp_target(jnx_native_harness fifadll)
    target_include_directories(jnx_native_harness PRIVATE "${_jnx_harness_dir}")
    # as the Switch build compiles the game: no type-based alias analysis (a guest load through a vector pointer must
    # not move past a guest store through a word pointer), no fused multiply-adds
    target_compile_options(jnx_native_harness PRIVATE -fno-strict-aliasing -ffp-contract=off)
    # JNX_NATIVE_HARNESS_STRICT: the originals with the compiler's strict floating-point model, which keeps every
    # operation where it is relative to a write of the MXCSR (the flush-mode switches): the guest's own order, a
    # reference that does not depend on how the compiler schedules the generated code.
    # JNX_NATIVE_HARNESS_ONE_MODE: the originals and the copies in the Switch build's one float mode (REX_FPCR_ONE_MODE:
    # no flush switches, the MXCSR flushing from the start), as the console runs them. The hand-written functions keep
    # their vectors in registers across the switches, which only this mode leaves out.
    option(JNX_NATIVE_HARNESS_ONE_MODE "The harness in the Switch build's one float mode" OFF)
    if(JNX_NATIVE_HARNESS_ONE_MODE)
        target_compile_definitions(jnx_native_harness PRIVATE REX_FPCR_ONE_MODE REX_FPCR_SET_AT_START)
    endif()
    option(JNX_NATIVE_HARNESS_STRICT "The harness's originals under -ffp-model=strict" OFF)
    if(JNX_NATIVE_HARNESS_STRICT)
        set_source_files_properties("${_jnx_harness_dir}/harness_orig.cpp" PROPERTIES
            SKIP_PRECOMPILE_HEADERS ON COMPILE_OPTIONS "-ffp-model=strict")
    endif()
endif()

# Link-time optimisation of the Switch build (the base's BANJO_SWITCH_LTO, app/CMakeLists.txt, ported): the game DLL
# (the generated code, the native copies and Renut's renderer), the launcher, plume and the SDK runtime are compiled to
# GIMPLE and optimised as one program at the link (-flto=N, balanced partitions: N parallel LTRANS jobs, low for the
# build machine's memory). The link repeats -ffp-contract=off and -fno-strict-aliasing (the LTRANS stage must not fuse
# what the compile stage kept apart); xxHash without its strict-aliasing loads (nfsmw-nx: garbage keys once inlined).
# The SDK files that define --wrap's functions or have top-level asm naming C symbols stay out (the base's list).
# OFF by default: a release is built in a folder of its own (out/switch_lto).
if(REXGLUE_PLATFORM_SWITCH)
    option(JNX_SWITCH_LTO "Link-time optimisation of the Switch build" OFF)
    set(JNX_SWITCH_LTO_JOBS "4" CACHE STRING "Parallel LTRANS jobs of the Switch LTO link")
    if(JNX_SWITCH_LTO)
        set(_jnx_lto_compile -flto -fno-fat-lto-objects)
        set(_jnx_lto_link -flto=${JNX_SWITCH_LTO_JOBS} -flto-partition=balanced -ffp-contract=off -fno-strict-aliasing)
        if(JNX_FIXED_CTX)  # the link has to know the register before its first function (rex/ppc/fixed_ctx.h)
            list(APPEND _jnx_lto_link -ffixed-x27)
        endif()
        foreach(_t jabulani_fifadllzf jabulaninx_launcher jabulaninx plume rexruntime rexaudio rexcore rexfilesystem
                   rexinput rexui rexkernel rexgraphics rexsystem rexcpu)
            if(TARGET ${_t})
                target_compile_options(${_t} PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:${_jnx_lto_compile}>")
                target_compile_definitions(${_t} PRIVATE XXH_FORCE_MEMORY_ACCESS=0)
            endif()
        endforeach()
        target_link_options(jabulaninx PRIVATE ${_jnx_lto_link})
        set(_jnx_sdk_src "${JNX_REXSDK_DIR}/src")
        foreach(_f core/threading_switch.cpp ui/switch_perf.cpp core/exception_handler_switch.cpp core/fiber_switch.cpp
                   core/fixed_ctx_switch.cpp core/quiet_calls_switch.cpp
                   core/library_calls_switch.cpp core/library_text_switch.cpp audio/celt_short.cpp)
            if(EXISTS "${_jnx_sdk_src}/${_f}")
                set_property(SOURCE "${_jnx_sdk_src}/${_f}" TARGET_DIRECTORY rexcore rexui rexaudio APPEND PROPERTY
                             COMPILE_OPTIONS -fno-lto)
            endif()
        endforeach()
        message(STATUS "JabulaniNX: Switch LTO (${JNX_SWITCH_LTO_JOBS} jobs)")
    endif()
    if(_jnx_pgo)
        foreach(_t jabulani_fifadllzf jabulaninx_launcher jabulaninx jnx_renut_gpu plume rexruntime rexaudio rexcore
                   rexfilesystem rexinput rexui rexkernel rexgraphics rexsystem rexcpu)
            if(TARGET ${_t})
                target_compile_options(${_t} PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:${_jnx_pgo}>")
            endif()
        endforeach()
        target_link_options(jabulaninx PRIVATE ${_jnx_pgo})
        if(JNX_PGO STREQUAL "generate")
            target_compile_definitions(jabulaninx PRIVATE JNX_PGO_GENERATE=1)
        endif()
        # The game code's inliner limits with a profile (the base's BANJO_SWITCH_INLINE_AUTO / _UNIT_GROWTH, sa2-nx's
        # measurements). They touch no recorded profile. OFF: the compiler's own.
        option(JNX_PGO_INLINE_LIMITS "max-inline-insns-auto 64 and inline-unit-growth 12 for the game code with a profile" ON)
        if(JNX_PGO STREQUAL "use" AND JNX_PGO_INLINE_LIMITS)
            set(_jnx_inline --param=max-inline-insns-auto=64 --param=inline-unit-growth=12)
            target_compile_options(jabulani_fifadllzf PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:${_jnx_inline}>")
        endif()
        message(STATUS "JabulaniNX: PGO ${JNX_PGO} (${_jnx_pgo_dir})")
    endif()
    # JNX_MACRO_PREFIX_MAP (2026-12-25, release builds): __FILE__ in the binary without the build machine's folder
    # (the logs' source paths: "D:/<project>/..." becomes "..."). -fmacro-prefix-map only: the debug info and the
    # PGO profile's paths stay as they are, so the .gcda files still match. Every source is compiled again.
    option(JNX_MACRO_PREFIX_MAP "Strip the build folder from __FILE__ (release builds)" OFF)
    if(JNX_MACRO_PREFIX_MAP)
        get_filename_component(_jnx_root "${CMAKE_SOURCE_DIR}/.." ABSOLUTE)
        foreach(_t jabulani_fifadllzf jabulaninx_launcher jabulaninx jnx_renut_gpu plume rexruntime rexaudio rexcore
                   rexfilesystem rexinput rexui rexkernel rexgraphics rexsystem rexcpu rexglue_switch_startup
                   rexglue_switch_nvk rexgpu-xenos libavcodec libavutil)
            if(TARGET ${_t})
                get_target_property(_jnx_type ${_t} TYPE)
            endif()
            if(TARGET ${_t} AND NOT _jnx_type STREQUAL "INTERFACE_LIBRARY")
                target_compile_options(${_t} PRIVATE "-fmacro-prefix-map=${_jnx_root}/=")
            endif()
        endforeach()
        message(STATUS "JabulaniNX: __FILE__ without ${_jnx_root}/")
    endif()
endif()
