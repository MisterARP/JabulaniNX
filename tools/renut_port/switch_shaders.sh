#!/usr/bin/env bash
# JabulaniNX: the Switch build's shader inputs, as the base's tools/switch_shaders.ps1 makes them, from this project's
# PC build (out/pc, built with -DJNX_RENUT_RENDERER=ON) and FIFA's shader dump (out/renut_shader_dump,
# tools/renut_port/fifa_shader_dump.py). Work files go to the base's out/deko3d_shaders, the package to its
# app/out/renut_switch (where its CMake and renut_switch_shader_cache.py look).
#   bash tools/renut_port/switch_shaders.sh
# Needs the deko3d PC tools in <base>/out/deko3d_tools (spirv-cross, uam) and zstd on PATH.
set -euo pipefail
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
BASE="${JNX_RENUT_BASE_DIR:-$PROJ/repos/renut_nx_ultimate_base}"
PY="${PYTHON:-python}"
EXE="$PROJ/out/pc/xenos_recomp/build/XenosRecomp/XenosRecomp.exe"
COMMON="$BASE/app/thirdparty/reblue-XenosRecomp/XenosRecomp/shader_common.h"
DUMP="$PROJ/out/renut_shader_dump"
WORK="$BASE/out/deko3d_shaders"
PKG="$BASE/app/out/renut_switch"
[ -x "$EXE" ] || { echo "no $EXE: build the PC game DLL with JNX_RENUT_RENDERER=ON first"; exit 1; }
rm -rf "$WORK/early_alpha_hlsl" "$WORK/spirv"
mkdir -p "$WORK/early_alpha_hlsl" "$WORK/spirv" "$PKG"
unset BANJO_CENTROID
BANJO_HLSL_DUMP_ONLY=1 "$EXE" "$DUMP" "$WORK/early_alpha_pass1.cpp" "$COMMON" "$WORK/early_alpha_hlsl"
"$PY" "$BASE/tools/renut_early_alpha.py" "$WORK/early_alpha_hlsl"
"$PY" "$BASE/tools/pgr3_no_fallthrough.py" "$WORK/early_alpha_hlsl" --hash-file "$BASE/tools/pgr3_no_fallthrough_hashes.txt"
BANJO_HLSL_OVERRIDE="$WORK/early_alpha_hlsl" BANJO_DEKO3D_SPIRV_DIR="$WORK/spirv" \
    "$EXE" "$DUMP" "$WORK/shader_cache_deko3d.cpp" "$COMMON"
cd "$BASE"
"$PY" tools/deko3d_shaders.py --spirv "$WORK/spirv" --out "$WORK"
"$PY" tools/deko3d_glsl_opt.py --in "$WORK/glsl" --out "$WORK/glsl_opt"
"$PY" tools/deko3d_shader_package.py --glsl "$WORK/glsl_opt" --out "$PKG"
# The SPIR-V-free shader cache the console build compiles in, from this project's PC build.
"$PY" tools/renut_switch_shader_cache.py --pc "$PROJ/out/pc"
ls -la "$PKG"
