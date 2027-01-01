<h1 align=center>JabulaniNX 2010</h1>

<p align=center><b>2010 FIFA World Cup South Africa (Xbox 360) as native homebrew for Nintendo Switch.</b></p>

This is not an emulator. The game's PowerPC code is **statically recompiled** to C++ and built for the Switch's ARM64
cores as a `.nro`, on top of the ReXGlue runtime and a native deko3d renderer.

> [!IMPORTANT]
> **This repository contains nothing from the game**: no ISO, no XEX, no code generated from it, no shaders, textures
> or audio, and no ready-made `.nro` (it would carry the recompiled game). You need your own copy of the disc, and what
> you build from it is for your console only: do not share it.

> [!WARNING]
> **Please wait before you build.** The 0.9.9 installer has a known fault (found on December 31, 2026): the `.nro` it makes today
> may not work well. The fix is being tested, and this notice goes away with it.

> [!NOTE]
> **Version 0.9.9.** Start at the **[installer page](https://misterarp.github.io/JabulaniNX/)**: it checks your disc
> image and explains how to build the port on your PC. Matches run at about 58 FPS on a real Switch at 960×540 with the CPU
> at its stock clock, with the game's own clock at 85 to 97 % of real time. Not verified yet: see [the current status](#current-status).

This is an unofficial fan project, not affiliated with or endorsed by Electronic Arts, FIFA, Microsoft or Nintendo.

## What's new in 0.9.9

| | Beta 1 | 0.9.9 |
|---|---|---|
| Game speed at the stock CPU clock | about 50 %: felt like slow motion | **97 %** |
| Match, average FPS | 54.3 | **57.9** |
| Walk-out, average FPS | 24.4 | **37** |
| Audio cuts | 0.1–0.2 per second | **none** in the measured session |
| Clocks | you raise them with sys-clk | set by the port: CPU 1224 MHz, GPU 460.8 MHz in handheld |
| Downloadable content and EA's squads | no | **yes**, from your own files ([list](#downloadable-content-and-squads)) |
| Final as match type, Classic XI, adidas U11 | locked | **open from the start** |
| Picture | 960×540 | **1280×720** by default, handheld and dock; can be changed in the settings menu |
| Buttons on screen | Xbox 360 | **Switch**, with **A** to accept and **B** to go back |
| In-game settings menu | no | **yes** |

*Game speed* is how fast the match itself advances: at 100 % its clock runs as on the Xbox 360. The speed, FPS and audio
figures are from the developer's builds on a Switch OLED in handheld mode, 960×540, CPU against CPU. For 0.9.9: one session of
two minutes on the build it is based on, at 1020 / 307.2 / 1331 MHz (CPU / GPU / memory, all stock). For beta 1: two sessions with
the GPU at 460.8 MHz.

**Clocks.** The CPU goes to 1224 MHz in handheld and in the dock, a 20 % overclock over the usual 1020; the GPU to 460.8 MHz in
handheld only; the memory stays at stock. A sys-clk profile for the game wins over them. The FPS at these clocks
and at the new 1280×720 default has not been measured yet: the figures above are at 960×540.

**Installer.** You put in your ISO, plus the DLC and squads if you have them, and the rest is automatic. It is in Spanish,
English and French, and has an **Update** mode for those who already have the game on their card.

## Supported edition

| Title ID | Version | File | Size | SHA-256 |
|---|---|---|---|---|
| `454108E4` | 0.0.0.1 (disc with English and French) | `default.xex` | 888,832 | `ae2e25e8935ae92c0261f308c7ce82ee6bcdf364b4260e4ab34a543a13994a99` |
| | | `fifadllzf.xex` | 9,629,696 | `701b4737d057b64a228fc8fdbe7a83546fe4b5078ef728b239176fcaa617c1da` |

Other editions have different code addresses and do not work. `python -I tools/xex_check.py game` checks an extracted
copy.

## Tested clocks and average FPS

Version 0.9.9 on a Switch OLED in handheld mode, 960×540, CPU at 1020 MHz and memory at 1331 MHz (both stock). CPU against CPU, one session of two minutes per row:

| Build | GPU clock | Match, average FPS | Frames over 33 ms | Game speed | Walk-out, average FPS | Audio cuts |
|---|---|---|---|---|---|---|
| The developer's build (with a console profile) | 307.2 MHz | **57.9** | 0.1 % | 97 % | 37 | none |
| **What the installer makes** (no console profile, an earlier build) | 460.8 MHz | **58.6** | 0.6 % | 85 % | 37.7 | none in the match |
| The developer's earlier build (with a console profile) | 460.8 MHz | **58.5** | 0.16 % | 93 % | 39.0 | none |
| Beta 1, for comparison (with a console profile) | 460.8 MHz | 54.3 | 2.7 % | about 50 % | 24.4 | 0.1–0.2 per second |

How to read it:

- **Game speed** is how fast the match itself advances: at 100 % a second of the match clock lasts what it lasts on the
  Xbox 360. Below that the picture stays smooth but play is a little slow. It was the main fault of beta 1.
- The second row was measured on the developer's build without the profile, made from the same source. A `.nro` made by
  the installer itself has not been measured.
- **Version 0.9.9 sets its own clocks:** CPU 1224 MHz, a 20 % overclock over the 1020 MHz of any game, in handheld and in
  the dock; GPU 460.8 MHz, one of its official handheld clocks, in handheld. The memory stays at stock. The rows above
  were measured at 1020 MHz; 1224 MHz has not been measured yet.
- You do not need [sys-clk](https://github.com/retronx-team/sys-clk). If yours has a profile for the game, that profile wins
  and the port sets nothing. To keep the CPU at stock, set `jnx_cpu_mhz = 0`.
- **The default picture is 1280×720**, in handheld and in the dock. Every row above was measured at 960×540; the FPS at
  1280×720 has not been measured yet. The settings menu changes it.
- No FPS has been measured in the dock.

## Current status

This is version 0.9.9, as of December 31, 2026.

**Not verified yet**

- A `.nro` made by this installer, on a console. A full build finished on the test PC in 2 h 31 min.
- The port setting its clocks by itself, and the FPS at them and at 1280×720.
- Round of 16, quarter-final and semi-final as match types: they open the same way as the final, which works.
- A full match from start to finish with this version.
- Saving a tournament in progress.
- A match with two controllers.

**Known issues**

- Play is still a little slower than real time at the stock CPU clock (at 1224 MHz, not measured yet).
- The walk-out runs at about 38 FPS.
- For an instant, a stretched triangle or cyan dots can appear.
- Hitches on scene changes, and long loading times.
- A controller counted as player 2 gets the game's gamer profile notice and cannot save.

See [docs/roadmap.md](docs/roadmap.md) for what comes next.

## Installation

You need a PC with Windows 10 or 11, about 35 GB free, 24 GB of memory, internet and your ISO (with
16 GB it has not been tried: it may be very slow or fail). Python,
devkitPro and the rest are fetched by themselves into the installer's own folder; nothing is installed in Windows.

1. Open the **[installer page](https://misterarp.github.io/JabulaniNX/)** (Spanish, English or French) on that PC and put
   in your disc image. If you have them, add the game's DLC and a squads file too.
2. Click **Build my port** and open the `JabulaniNX.bat` it downloads. A browser cannot compile a game, so this small
   program does the work on your PC, in the folder `JabulaniNX` of the drive with the most free space. If the browser asks
   whether the page may connect to apps on your device, allow it.
3. Wait: two and a half hours on the test PC (12 threads, 24 GB of memory), longer on a slower one. The page shows each step. You can stop it and go on later by opening `JabulaniNX.bat` again.
4. Put in your microSD card and click it on the page.

Your files never go to the internet: the page hands them to the program on your own PC (`127.0.0.1`), which only answers
this page. If your browser does not allow that, the program opens its own copy of the page.

From a copy of this repository, open **`Install JabulaniNX.bat`**, or without a browser:
`python installer/build.py "path\to\your.iso"`.

## On the Switch

Requires Atmosphère and hbmenu.

```text
sdmc:/switch/jabulaninx/
├── jabulaninx.nro       # built on your PC
├── jabulaninx.toml      # settings (written on the first start if missing)
├── deko3d_shaders.bin   # shader cache built on your PC
└── game_root/           # your extracted disc: default.xex, fifadllzf.xex, data0.big ...
```

Launch it from hbmenu in **application mode** (hold **R** while opening any installed game). In applet mode (from the
Album) there is not enough memory. The game data takes about 6.6 GB.

**Fourth CPU core.** hbmenu gives homebrew three cores. The figures above use four, through a home-screen forwarder.
The port writes `atmosphere/contents/<forwarder id>/exefs/main.npdm` for the ID in `banjo_forwarder_program_id`, and
the fourth core is available from the forwarder's second launch. The built-in ID is `0570832665B3E000`: create your
forwarder with it, or change the key to yours. Never use the ID of a real game.

**Coming from beta 1:** choose **Update** on the installer page and put your card in the PC. You do not need the ISO: only the
files that changed are replaced, and your saves and the settings you changed stay (the old file is kept as
`jabulaninx.old.toml`). By hand, replace `jabulaninx.nro` and `deko3d_shaders.bin` together. A shader cache made for beta 1 does
not work with this version. Delete `jabulaninx.toml` too: beta 1's
settings would keep this version slower.

### Downloadable content and squads

Copy your own packages as they are to `sdmc:/switch/jabulaninx/dlc/`, or give them to the installer, which marks each one it
recognises. No package is included here.

| Package | File | What it adds |
|---|---|---|
| Official Kits Update | `8F6F6D4D4F3D28A5A5889C4046B914BB8898A8AF45` | updated 2010 kits for several national teams |
| Flag Themed Ball Updates | `557660EA17E1967382729C67A711562B9EA7ACC445` | four balls with flag designs |
| 2010 FIFA World Cup South Africa Adboards | `65C9D6100BA4C843DE7BB1FE9EE86EF0DA5D582745` | a new adidas board |
| EA's squads of 12 June 2010 | `Squads0 20100612123506` | added once as a new save, for Load Squads |

### Settings (`jabulaninx.toml`)

| Key | Default | Meaning |
|---|---|---|
| `banjo_renut_render_height_handheld`, `banjo_renut_render_height_docked` | `720` | rendered lines: 720 = 1280×720; 540 = 960×540, less sharp and lighter for the GPU |
| `frame_cap` | `"Off"` | `"Game"` brings back the game's own frame limiter |
| `jnx_cpu_mhz` | `1224` | CPU clock, unless sys-clk has a profile for the game: 0 (stock), 1020, 1122, 1224, 1428, 1581 or 1785 |
| `jnx_gpu_boost` | `true` | sets the GPU to 460.8 MHz in handheld, unless sys-clk has a profile for the game |
| `jnx_unlock_match_types`, `jnx_unlock_classic_xi`, `jnx_unlock_adidas_u11` | `true` | `false` brings back the game's own locks |
| `jnx_menu_confirm_a` | `true` | in the menus A accepts and B goes back; `false` swaps them |
| `input_menu_combo` | `"L+R+MINUS"` | opens the settings menu |
| `input_single_player` | `false` | `true` lets every controller drive player 1 (no local multiplayer) |
| `four_core_mode` | `true` | uses the fourth core when a forwarder provides it |
| `jnx_analisis` | `false` | `true` writes detailed performance logs (slower) |

## Layout

```text
installer/   local installer: builds the port on the player's PC
web/         web page: checks the disc and prepares the microSD card (its pictures: tools/web/make_art.py)
src/         the port's own code: host application, renderer glue and hand-optimised game functions
config/      code generator manifest and overrides, and the list of graphics pipelines
patches/     this port's changes to the reNut base, applied to a clean checkout
cmake/       build of the recompiled modules, the renderer and the NRO
tools/       extraction, code generation, shader, profiling and test tools
docs/        building, game analysis and roadmap
third_party/ reNut base and devkitnx (submodules)
```

Some optimised functions start from the game's own recompiled statements. They are not here: `tools/native` holds only
the hand-written lines, and each build recreates those files from the player's own copy.

## Credits

- [renut_nx_ultimate_base](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_base) (ChanseyIsTheBest): the base of
  this port, with its Switch runtime, code generator and deko3d renderer.
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) (Tom Clay), with portions from [Xenia](https://xenia.jp).
- [reNut](https://github.com/masterspike52/reNut) and [XenosRecomp](https://github.com/hedge-dev/XenosRecomp).
- [nfsmw-nx](https://github.com/StevensND/nfsmw-nx) (StevensND) and
  [skate3recomp-nx](https://github.com/ChanseyIsTheBest/skate3recomp-nx): references for the Switch side and for the
  game's XDK.
- [renut_nx_ultimate_installer](https://github.com/ChanseyIsTheBest/renut_nx_ultimate_installer): reference for the
  installer.
- [devkitPro](https://devkitpro.org) (devkitA64, libnx, deko3d) and [FFmpeg](https://ffmpeg.org).

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for licenses.

2010 FIFA World Cup South Africa and all related marks belong to their respective owners.

## License

[GPL-3.0](LICENSE), like the base it is built on. It covers this repository's code only, never the game or anything
derived from it.
