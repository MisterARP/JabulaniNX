# JabulaniNX

A native port of **2010 FIFA World Cup South Africa** (Xbox 360) to **Nintendo Switch** through static recompilation: the game's PowerPC code is translated to C++ and compiled for the Switch's Cortex-A57 cores, with no emulation.

**Goal:** 30 FPS like the Xbox 360, but steadier (frame time ≤ 33.3 ms), at the Switch's stock clocks (no overclock), with no graphical glitches and no audio stutter.

> [!IMPORTANT]
> This repository contains **no game files** and no code generated from them. To build it you need your own legal copy of the disc. The `.gitignore` blocks ISOs, XEXs, extracted assets and code generation output; do not work around it.

## Status

| Milestone | Status |
| --- | --- |
| 0. Repository base (layout, PC/Switch CMake, submodules) | ✅ |
| 1. Clean code generation | ⏳ in progress (manifest in `config/codegen/`) |
| 2–9 | pending |

## Game facts

| | |
| --- | --- |
| XDK | 2.0.9328 (QFE 9), the same as Skate 3 |
| `default.xex` | Launcher: loads the game DLL with `XexLoadImage` |
| `fifadllzf.xex` | The whole game (D3D, AI, physics, audio) |
| Videos | VP6, 720p30 (EA container) |
| Audio | XMA, 5.1 |

**Two modules** have to be recompiled, like `default.xex` + `EAWebkit.xex` in skate3recomp-nx.

## Roadmap

Each milestone ends with a concrete test and **one commit per milestone**, so any step can be rolled back. Details and exit criteria are in [docs/roadmap.md](docs/roadmap.md).

1. **Clean code generation:** `default.xex` and `fifadllzf.xex` recompiled with no unresolved functions.
2. **Boot on PC:** reaches the main menu. Debugging on PC is much faster than on the Switch.
3. **Playable match on PC:** correct graphics, audio and input. Most bugs are caught here.
4. **Boot on Switch:** the same code on libnx, first without full graphics.
5. **Native renderer:** deko3d (reNut), precompiled shaders: no stutter from shader compilation.
6. **Audio:** XMA decoded to PCM on its own thread with a large buffer.
7. **Videos with FFmpeg:** converted ahead of time to a lightweight format.
8. **Steady 30 FPS without overclock:** profiling, native (NEON) versions of hot functions, work spread over the 3 cores.
9. **Polish:** docked/handheld, saves, controls, suspend.

## Layout

| Folder | Contents |
| --- | --- |
| `src/` | The port's own code: host, platform layer (`platform/pc`, `platform/switch`) and, later, the game's hooks and native functions |
| `config/codegen/` | Code generation manifest templates (`*.toml.in`), one per module |
| `cmake/` | CMake modules (NRO packaging) |
| `tools/` | Project scripts: extraction, video conversion, test bench |
| `docs/` | Roadmap, build guide, game analysis ([docs/analysis.md](docs/analysis.md)) |
| `game/` | Your copy of the game (ignored by git) |
| `generated/` | Code generation output (ignored by git) |
| `third_party/` | Dependencies that are built (submodules) |
| `reference/` | Reference ports, read only (submodules with `update = none`) |

## Dependencies

| Submodule | Use |
| --- | --- |
| [renut_nx_ultimate_base](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base) | **Technical base**: ReXGlue SDK with the Horizon layer, code generator, reNut renderer on deko3d, adapted XenosRecomp, tools |
| [devkitnx](https://github.com/tbittech/devkitnx) | Automated tests on real Switch hardware: nxlink upload, input replay, frame time CSV |
| [FFmpeg](https://github.com/FFmpeg/FFmpeg) | VP6 videos (only the `ea` demuxer and the decoders needed). Milestone 7 |
| [skate3recomp-nx](https://github.com/ChanseyIsTheBest/skate3recomp-nx) | Reference: same XDK, also EA, also loads a second XEX. No LICENSE: method only, no code is copied |
| [nfsmw-nx](https://github.com/StevensND/nfsmw-nx) | Main reference for the Switch side (memory, threads, exceptions). Renderer plan B: Vulkan/NVK |
| [XenosRecomp](https://github.com/hedge-dev/XenosRecomp) | Reference for the original shader translator (the base ships its own adapted version) |
| [deko3d](https://github.com/devkitPro/deko3d), [libnx](https://github.com/switchbrew/libnx) | Read only; builds use the devkitPro packages |

```sh
git clone --recurse-submodules https://github.com/MisterARP/JabulaniNX.git
# or, in an existing clone:
git submodule update --init third_party/renut_nx_ultimate_base third_party/devkitnx
```

## Building

Summary (details in [docs/building.md](docs/building.md)):

```sh
# PC (test bench): clang + Ninja
cmake --preset pc-debug
cmake --build --preset pc-debug

# Switch: devkitA64 + libnx (DEVKITPRO set)
cmake --preset switch-release
cmake --build --preset switch-release   # -> build/switch-release/jabulaninx.nro
```

## Testing on Switch

With devkitnx: the `.nro` is sent over Wi-Fi, a recorded match is replayed and every frame is timed. The target is measured in **frame time** (spikes ≤ 33.3 ms), not average FPS: stutter lives in the spikes.

## License

[GPL-3.0](LICENSE), the same license as the reNut base the port is built on. Each submodule keeps its own license. The license covers this repository's code only, never the game or anything derived from it.
