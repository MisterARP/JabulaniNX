# Building

`installer/build.py` does everything, from your own copy of the game to the microSD folder:

```sh
python installer/build.py <your ISO, or its extracted folder> [--jobs N] [--no-lto] [--until STEP]
```

Each step is skipped when its result is up to date. The output of every command goes to `out/install.log`.

| Step | What it does |
| --- | --- |
| `check` | Hashes of both XEXs and the size of the disc's 44 files; devkitPro; free space. |
| `base` | Downloads the reNut base at the commit in `installer/game.json` and applies `patches/renut_base`. |
| `tools` | CMake, Ninja and Python packages in `out/python`; the host tools in `out/host_tools`. |
| `codegen` | `rexglue` writes `generated/` (91,593 functions); `tools/native/hand_sources.py` recreates the hand-optimised ones. |
| `shaders` | Extracts the game's 357 shaders and translates them to deko3d's GLSL. |
| `cache` | Compiles the 2,171 variants of `config/shaders/pipeline_list.bin.xz` into `deko3d_shaders.bin`. |
| `build` | CMake and devkitA64: `out/switch/.../jabulaninx.nro`. |
| `package` | `output/switch/jabulaninx`: the port, its default settings and the disc's files, nothing else. |

## Requirements

- Python 3.10+ and [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `switch-dev` and `deko3d`. Beta 1 was
  built with devkitA64's GCC 16.1.0; 15.2.0 also builds it.
- `--no-lto` needs much less memory at the end of the build, and the game runs slower.

## Host tools

`rexglue`, `XenosRecomp`, `spirv-cross` and `uam` run on the PC. `.github/workflows/host-tools.yml` builds them for
Windows and is the reference for building them yourself. On other systems, build them the same way and put them in
`out/host_tools`; on Linux, `rexglue` needs clang 20 with libstdc++ 14 (clang 18 with libstdc++ 13 fails).

XenosRecomp uses Microsoft's shader compiler. Beta 1 used v1.9.2609; another version gives different shader code.

## With a git checkout of the base

The installer downloads the base when `third_party/renut_nx_ultimate_base` is empty, and does not touch a git checkout.
To work on the base itself, initialise the submodule and apply the patches. Some files have CRLF line ends, hence the
option:

```sh
git submodule update --init third_party/renut_nx_ultimate_base
cd third_party/renut_nx_ultimate_base
git apply --ignore-whitespace ../../patches/renut_base/*.patch
```

`generated/`, `game/`, `out/`, `output/` and `.nro` files contain the game. They are in `.gitignore`: never publish them.

## Profile-guided optimisation

Beta 1 was built with a profile recorded on the console (`-DJNX_PGO=generate`, then `tools/pgo/pgo_merge.py` and
`-DJNX_PGO=use`). A profile only fits sources built at the same path, so it is not published. A build without it works,
but is expected to be slower than the README's figures.
