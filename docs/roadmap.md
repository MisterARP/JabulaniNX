# Roadmap

## Done (beta 1)

| Milestone | Result |
| --- | --- |
| Clean code generation | `default.xex` and `fifadllzf.xex` recompiled: 91,593 functions. |
| Boot and play on PC | Menus and matches on the PC test build. |
| Boot on Switch | The same code on libnx, started from hbmenu or a forwarder. |
| Native renderer | The base's deko3d renderer with the Direct3D hooks for XDK 9328, and shaders compiled ahead of time. |
| Audio | The game's mixer partly rewritten in NEON; 0.1–0.2 cuts per second at stock clocks, 0 overclocked. |
| Videos | The VP6 movies decoded with FFmpeg. |
| Performance | 54.3 FPS on average in a match at stock clocks (table in the [README](../README.md#tested-clocks-and-average-fps)). |

## Before the public beta

- Installer: web page and local builder.
- A full match from start to finish on the console.
- A build made with the installer, tried on the console. (The repository alone already gives a complete `.nro`: checked on
  Linux, without LTO.)

## After it (beta 2, planned and not started)

1. FPS, in blocks measured on the console one by one; only what really helps stays. The goal is 60 FPS at stock clocks.
2. Rare visual glitches (stretched triangle, cyan dots).
3. Hitches on camera changes and in the walk-out.
4. Loading times.
5. The profile notice of a second controller.

## Rules

- No game material in git: no XEX, assets, shaders, generated code or `.nro`.
- Every performance change is measured on the console and can be switched off in `jabulaninx.toml` while it is new.
- Optimised functions are compared with the originals on the PC (`tools/native/harness`) before they reach the console.
