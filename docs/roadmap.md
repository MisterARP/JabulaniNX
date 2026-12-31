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

## Still to verify in beta 1

- Installer: web page and local builder.
- A full match from start to finish on the console.
- A build made with the installer, tried on the console. (It already gives a complete `.nro` on Windows,
  with LTO, and on Linux without it.)

## Version 0.9.9 (in final tests, December 31, 2026)

- On a newer base with all its post-codegen passes: a match advances at 97 % of real time at stock clocks (beta 1: about
  half), at 57.9 FPS.
- The player's own DLC and squads, match types and extra teams open from the start, Switch buttons, a settings menu.
- An installer that needs only the disc image, with an update mode. Still to do: a full build with it on Windows.

## After it

1. FPS, in blocks measured on the console one by one; only what really helps stays. The goal is 60 FPS at stock clocks.
2. Rare visual glitches (stretched triangle, cyan dots).
3. Hitches on camera changes and in the walk-out.
4. Loading times.
5. The profile notice of a second controller.

## Rules

- No game material in git: no XEX, assets, shaders, generated code or `.nro`.
- Every performance change is measured on the console and can be switched off in `jabulaninx.toml` while it is new.
- Optimised functions are compared with the originals on the PC (`tools/native/harness`) before they reach the console.
