# Roadmap

One milestone at a time. Each one ends with a concrete **exit test** and its own commit (or PR). If a milestone breaks something, go back to the previous milestone's commit.

| # | Milestone | Exit test |
| --- | --- | --- |
| 0 | Repository base | The skeleton builds on PC and produces an `.nro` with devkitA64 (CI green). |
| 1 | Clean code generation | `default.xex` and `fifadllzf.xex` recompiled; 0 unresolved functions, gaps and jump tables declared in the manifests. |
| 2 | Boot on PC | Reaches the main menu on PC, with no asserts or exceptions in the log. |
| 3 | Playable match on PC | A full match with correct graphics, audio and controller. Recorded as the regression match. |
| 4 | Boot on Switch | The same code on libnx reaches the menu on the console (emulated or minimal GPU). |
| 5 | Native renderer | reNut/deko3d with the D3D hooks for build 9328; precompiled DKSH cache, 0 shader compilations during gameplay. |
| 6 | Audio | XMA → PCM on its own thread with a large buffer; 0 dropouts in the regression match. |
| 7 | Videos | VP6 converted ahead of time with FFmpeg (or decoded with a minimal FFmpeg); playback without skips. |
| 8 | 30 FPS without overclock | Regression match on the console: p99 frame time ≤ 33.3 ms handheld and docked at stock clocks. |
| 9 | Polish | Docked/handheld, saves, controls, suspend and resume without faults. |

## Working rules

- **Fixed test bench:** the same recorded match (devkitnx input replay) on every build, with a frame time CSV to compare against the previous one.
- **Frame time target, not FPS:** 33.3 ms maximum per frame.
- **Dynamic resolution** in handheld mode if needed, rather than touching clocks.
- **PC first:** every bug that reproduces on PC is fixed on PC.
- **No game material in git:** no XEX, no assets, no generated code.

## Known risks

- The reNut base was written for XDK 2.0.5632; the D3D device offsets and the XDK 2.0.9328 signatures have to be derived (Skate 3 and other ports of the same build are the guide).
- CPU: 3 A57 cores at 1020 MHz versus the Xenon's 3 cores / 6 threads. Milestone 8 is the longest.
