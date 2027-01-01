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

## Done (0.9.99)

| Milestone | Result |
| --- | --- |
| Base | Synced with a newer reNut base, with its passes over the generated code. |
| Game speed | About half of real time in beta 1, 99 % in 0.9.99 at its clocks (with a console profile). |
| Walk-out | From 24 to about 37 FPS. |
| Picture | Dynamic resolution in handheld; anti-aliasing and scalers in the settings menu. |
| Content | Kick-Off's knock-out match types, Classic XI and adidas U11 from the start; the player's own DLC and squads. |
| Controls | The Switch's buttons on screen, A to accept, and a settings menu in the game. |

## Done (1.0)

| Milestone | Result |
| --- | --- |
| 60 FPS | 60 FPS and full speed on average in live play at CPU 1224 MHz, with no repeated pictures. |
| Walk-out | About 42 FPS. |
| Audio | A lighter mixer with the same sound. |
| Clocks | Set again after the charger is plugged in or out. |

## Still to verify

- Version 1.0 in the dock.
- A full match, a saved tournament and a match with two controllers.

## Next

1. Version 1.0 in the web installer, which still makes 0.9.99, and its source here.
2. Version 1.1: full speed at the stock 1020 MHz of the CPU.
3. Rare visual glitches (stretched triangle, cyan dots).
4. Hitches on camera changes, and loading times.
5. The profile notice of a second controller.

## Rules

- No game material in git: no XEX, assets, shaders, generated code or `.nro`.
- Every performance change is measured on the console and can be switched off in `jabulaninx.toml` while it is new.
- Optimised functions are compared with the originals on the PC (`tools/native/harness`) before they reach the console.
