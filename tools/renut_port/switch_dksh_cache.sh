#!/usr/bin/env bash
# The prebuilt deko3d DKSH cache for the Switch (deko3d_shaders.bin, read next to the NRO by banjo_renut_deko3d.cpp
# LoadCache), so the console does not compile shader variants with uam while the game runs (the first console run
# compiled ~400, 200+ ms each). Made with the base's tools from the PC build's Renut pipeline list
# (out/pc/pipeline_list.bin), its generic variants and the copies for every internal height, then compressed as a
# version 2 cache against a zstd dictionary trained on it (~6x smaller). Needs switch_shaders.sh first (the GLSL),
# Python 3.14 (compression.zstd) and the base's uam build. Game data: written to out/switch_sd only, never committed.
#
#   bash JabulaniNX/tools/renut_port/switch_dksh_cache.sh [extra pipeline lists or console caches to merge...]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
BASE="$ROOT/repos/renut_nx_ultimate_base"
OUT="$ROOT/out/switch_sd/jabulaninx"
mkdir -p "$OUT" "$ROOT/out/switch_dksh"
PY="py -3.14 -I"
LISTS=(--list "$ROOT/out/pc/pipeline_list.bin")
MERGE=()
for f in "$@"; do
  case "$f" in
    *pipeline_list*.bin) LISTS+=(--list "$f") ;;
    *.bin) MERGE=(--merge "$f") ;;
  esac
done
cd "$BASE"
# A plain cache first: the dictionary is trained on its variants.
$PY tools/deko3d_variant_cache.py --generic --res-copies "${LISTS[@]}" "${MERGE[@]}" \
  --out "$ROOT/out/switch_dksh/deko3d_shaders_v1.bin"
$PY tools/deko3d_dksh_dict.py "$ROOT/out/switch_dksh/deko3d_shaders_v1.bin" "$ROOT/out/switch_dksh/deko3d_shaders.dict"
$PY tools/deko3d_variant_cache.py --generic --res-copies "${LISTS[@]}" \
  --merge "$ROOT/out/switch_dksh/deko3d_shaders_v1.bin" \
  --dksh-dict "$ROOT/out/switch_dksh/deko3d_shaders.dict" --out "$OUT/deko3d_shaders.bin"
ls -la "$OUT/deko3d_shaders.bin"
