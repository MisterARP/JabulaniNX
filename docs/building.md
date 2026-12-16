# Building

## Requirements

**PC (test bench, Windows)**
- CMake ≥ 3.25, Ninja, LLVM clang
- Visual Studio Build Tools (Windows SDK and MSVC libraries, which clang uses on Windows)
- Python 3.10+
- Vulkan SDK (for the base's PC runtime)

**Switch**
- [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `switch-dev` (devkitA64, libnx, switch-tools) and `deko3d`
- The `DEVKITPRO` environment variable (the Windows installer sets it; under MSYS2 it is usually `/opt/devkitpro`)

## Submodules

```sh
git submodule update --init third_party/renut_nx_ultimate_base third_party/devkitnx
```

`reference/*` and `third_party/ffmpeg` are not fetched by default (`update = none`).

## PC

```sh
cmake --preset pc-debug
cmake --build --preset pc-debug
./build/pc-debug/jabulaninx
```

Useful options: `-DJNX_GAME_DIR="D:/path/to/extracted/game"`.

## Switch

```sh
cmake --preset switch-release
cmake --build --preset switch-release
# Output: build/switch-release/jabulaninx.nro
```

Without devkitPro installed, with Docker:

```sh
docker run --rm -v "$PWD:/src" -w /src devkitpro/devkita64 \
  bash -c "cmake --preset switch-release && cmake --build --preset switch-release"
```

## Code generation

Recompiled code goes to `generated/` (ignored). The flow is the base's (`third_party/renut_nx_ultimate_base/docs/building.md`) with the manifest in `config/codegen/jabulani_manifest.toml`. It is wired into CMake in milestone 2 with `-DJNX_USE_RENUT_BASE=ON`.
