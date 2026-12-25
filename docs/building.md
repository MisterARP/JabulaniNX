# Building

The player installer will run all of this on its own. These are the steps it follows, for developers.

## Requirements

- Your own copy of the supported disc (see the [README](../README.md#supported-edition)).
- [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `switch-dev` and `deko3d`. Beta 1 was built with
  devkitA64's GCC 15.2.0.
- Host tools: CMake 3.25+, Ninja and clang (on Linux, clang 20 with libstdc++ 14; clang 18 with libstdc++ 13 fails).
- Python 3.14 (`compression.zstd`) with `xxhash`, and `zstd` on the `PATH`.
- DirectX Shader Compiler, in the base's `app/thirdparty/reblue-XenosRecomp/thirdparty/dxc-bin`.

## Steps

1. **Base.** Check out the submodule and apply this port's changes. Some files have CRLF line ends, hence the option:

   ```sh
   git submodule update --init third_party/renut_nx_ultimate_base
   cd third_party/renut_nx_ultimate_base
   git apply --ignore-whitespace ../../patches/renut_base/*.patch
   ```

2. **Game.** Extract the disc into `game/` (`tools/extract_iso.ps1`) and check it: `python -I tools/xex_check.py game`.

3. **Host tools.** Build `rexglue` (the code generator) from the base's `sdk/`, and `XenosRecomp`, SPIRV-Cross and
   `uam` from the base (`tools/deko3d_build_tools.sh` there).

4. **Code generation.** From `config/codegen`: `rexglue codegen jabulani_manifest.toml`. It takes under a minute and
   writes `generated/launcher` and `generated/fifadll`. The build then recreates the hand-optimised functions from that
   output (`tools/native/hand_sources.py`).

5. **Shaders.** `tools/renut_port/fifa_shader_dump.py --game game --out out/renut_shader_dump` extracts the game's 357
   shaders. `tools/renut_port/switch_shaders.sh` translates them for deko3d, and `switch_dksh_cache.sh` compiles the
   variants of the pipelines in `config/shaders/pipeline_list.bin.xz` into `deko3d_shaders.bin`. The list holds only
   shader hashes and render states.

6. **NRO.** Configure with the base's `tools/switch/cmake/switch-devkitA64.cmake` and

   ```text
   -DJNX_RENUT_RENDERER=ON -DREXGLUE_SWITCH_NVK=OFF -DREX_SWITCH_OPUS=OFF -DREXGLUE_SWITCH_LINK_MODULES=ON
   -DJNX_RECOMP_DEBUG_INFO=none -DJNX_SWITCH_LTO=ON
   ```

   A full build takes a long time and a lot of memory: the game DLL alone is over 650 generated files.

`generated/`, `game/`, `out/` and `.nro` files contain the game. They are in `.gitignore`: never publish them.

## Profile-guided optimisation

Beta 1 was built with a profile recorded on the console (`-DJNX_PGO=generate`, then `tools/pgo/pgo_merge.py` and
`-DJNX_PGO=use`). A profile only fits sources built at the same path, so it is not published. A build without it works,
but is expected to be slower than the README's figures.
