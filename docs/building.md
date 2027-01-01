# Building

`installer/build.py` does everything, from your own copy of the game to the microSD folder:

```sh
python installer/build.py <your ISO, or its extracted folder> [--jobs N] [--no-lto] [--until STEP]
```

Each step is skipped when its result is up to date. The output of every command goes to `out/install.log`.

| Step | What it does |
| --- | --- |
| `check` | Hashes of both XEXs and the size of the disc's 44 files; free space. |
| `kit` | Uses the PC's devkitPro, or puts one in `out/msys2` (Windows): MSYS2 and devkitPro's `switch-dev`, with its own package manager and keys. |
| `base` | Downloads the reNut base at the commit in `installer/game.json` and applies `patches/renut_base`. |
| `tools` | CMake, Ninja and Python packages in `out/python`; the host tools in `out/host_tools`. |
| `codegen` | `rexglue` writes the game's 91,593 functions twice: `out/raw`, with guest registers in local variables, and `out/hand_text`, plainer, from which `tools/native/hand_sources.py` recreates the hand-optimised functions. |
| `optimise` | `tools/codegen/optimise.py` runs the base's passes over `out/raw` and writes `generated/`: direct calls, fewer memory accesses, NEON forms and local copies of the hot functions. |
| `shaders` | Extracts the game's 357 shaders and translates them to deko3d's GLSL. |
| `cache` | Compiles the 2,171 variants of `config/shaders/pipeline_list.bin.xz` into `deko3d_shaders.bin`. |
| `build` | CMake and devkitA64: `out/switch/.../jabulaninx.nro`. |
| `package` | `output/switch/jabulaninx`: the port, its default settings and the disc's files, nothing else. |

## Requirements

- `Install JabulaniNX.bat` brings its own Python (`out/py`) and devkitPro. To run `build.py` yourself: Python 3.10+, and
  outside Windows [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `switch-dev` and `deko3d`. 0.9.99 was
  built with devkitA64's GCC 15.2.0, and beta 1 with 16.1.0.
- `-mearly-ra=none` (set by the build) is needed: GCC's early register allocation miscompiles one of the game's memory
  copies, which shows as green bands in the videos.
- `--no-lto` needs much less memory at the end of the build, and the game runs slower.

## The installer page

`web/` is the page, and `installer/install.py` the program that does its work, on `127.0.0.1:20100`. The page checks the
files, hands over the disc's 44 files and the packages for the `dlc` folder, starts `build.py` and shows its progress. The
program refuses any other site (`Host`, `Origin` and the `X-JNX` header) and any file that is not the disc's or a package.
`web/JabulaniNX.bat` is what the page downloads: it gets this repository and runs `Install JabulaniNX.bat`.

## Host tools

`rexglue`, `XenosRecomp`, `spirv-cross` and `uam` run on the PC. `.github/workflows/host-tools.yml` builds them for
Windows and is the reference for building them yourself. On other systems, build them the same way and put them in
`out/host_tools`; on Linux, `rexglue` needs clang 20 with libstdc++ 14 (clang 18 with libstdc++ 13 fails).

XenosRecomp uses Microsoft's shader compiler, v1.9.2609 here; another version gives different shader code.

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

The developer's build is compiled with a profile recorded on a console. The installer does not use one yet, so what it makes
is a little slower. `tools/pgo/profile_apply.py` turns such a recording into the files GCC reads for another folder and
compiler version; it has not been proven in a full build.
