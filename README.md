<h1 align=center>JabulaniNX 2010</h1>

<p align=center><b>2010 FIFA World Cup South Africa (Xbox 360) as native homebrew for Nintendo Switch.</b></p>

This is not an emulator. The game's PowerPC code is **statically recompiled** to C++ and built for the Switch's ARM64
cores as a `.nro`, on top of the ReXGlue runtime and a native deko3d renderer.

> [!IMPORTANT]
> **This repository contains nothing from the game**: no ISO, no XEX, no code generated from it, no shaders, textures
> or audio, and no ready-made `.nro` (it would carry the recompiled game). You need your own copy of the disc, and what
> you build from it is for your console only: do not share it.

> [!NOTE]
> **Version 0.9.9 is running on a real Switch and is in its final tests** (December 31, 2026): see
> [what is new](#whats-new-in-099). It is not out yet. The
> **[installer page](https://misterarp.github.io/JabulaniNX/)** and the source on this branch are still **beta 1**. Not
> verified yet: a `.nro` made by the installer, on a console, and a full match with 0.9.9.

This is an unofficial fan project, not affiliated with or endorsed by Electronic Arts, FIFA, Microsoft or Nintendo.

## What's new in 0.9.9

**Not out yet: in final tests on the developer's console** (December 31, 2026). Checked so far:

| | Beta 1 (available today) | 0.9.9 |
|---|---|---|
| Game speed at the stock CPU clock | about 50 %: felt like slow motion | **97 %** |
| Match, average FPS | 54.3 | **57.9** |
| Walk-out, average FPS | 24.4 | **37** |
| Audio cuts | 0.1–0.2 per second | **none** in the measured session |
| Clocks | you raise them with sys-clk | set by the port: CPU 1224 MHz, GPU 460.8 MHz in handheld |
| Downloadable content and EA's squads | no | **yes**, from your own files |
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

**Downloadable content.** Your own packages go, as they are, in the `dlc` folder. All four work on the console, and your saved
squads are not touched. None is included here.

| Package | File | What it adds |
|---|---|---|
| Official Kits Update | `8F6F6D4D4F3D28A5A5889C4046B914BB8898A8AF45` | updated 2010 kits for several national teams |
| Flag Themed Ball Updates | `557660EA17E1967382729C67A711562B9EA7ACC445` | four balls with flag designs |
| 2010 FIFA World Cup South Africa Adboards | `65C9D6100BA4C843DE7BB1FE9EE86EF0DA5D582745` | a new adidas board |
| EA's squads of June 12, 2010 | `Squads0 20100612123506` | added once as a new save, for Load Squads |

**New installer.** You put in your ISO, plus the DLC and squads if you have them, and the rest is automatic. It is in
Spanish, English and French, and has an **Update** mode for those who already have the game on their card. Its first full build on
Windows is running now.

**Before it comes out**

- The port setting its clocks by itself, and the FPS at them and at 1280×720.
- A full match, and saving and loading, with this version.
- Round of 16, quarter-final and semi-final as match types: they open the same way as the final, but have not been tried.
- The full build with the new installer, and its `.nro` on a console.

## Supported edition

| Title ID | Version | File | Size | SHA-256 |
|---|---|---|---|---|
| `454108E4` | 0.0.0.1 (disc with English and French) | `default.xex` | 888,832 | `ae2e25e8935ae92c0261f308c7ce82ee6bcdf364b4260e4ab34a543a13994a99` |
| | | `fifadllzf.xex` | 9,629,696 | `701b4737d057b64a228fc8fdbe7a83546fe4b5078ef728b239176fcaa617c1da` |

Other editions have different code addresses and do not work. `python -I tools/xex_check.py game` checks an extracted
copy.

## Tested clocks and average FPS

Beta 1 on a Switch OLED in handheld mode, 960×540, GPU at 460.8 MHz, memory at stock, CPU against CPU:

| CPU clock | Match, average FPS | Match, 1% low | Walk-out, average FPS | Audio cuts per second | Highest SoC temperature | Sessions |
|---|---|---|---|---|---|---|
| **1020 MHz (stock)** | **54.3** | 24.3 | 24.4 | 0.1–0.2 | 40 °C | 2 |
| 1326 MHz | **59.8** | 28.6 | 28.2 | 0.0 | 41 °C | 1 |
| 1581 MHz | **59.2** | 30.6 | 35.9 | 0.0 | 42 °C | 1 |

How to read it:

- The match average covers the first minute of play. The two stock sessions gave 55.0 and 53.5 FPS.
- There is a single session per overclock, so 1326 and 1581 MHz are a tie in the match. The higher clock does help the
  walk-out.
- 460.8 MHz is one of the GPU's official handheld clocks, but the port gets 307.2 MHz unless something raises it. In
  these tests [sys-clk](https://github.com/retronx-team/sys-clk) did. Without sys-clk, set `jnx_gpu_boost = true` in
  `jabulaninx.toml`.
- These builds used a profile (PGO) recorded on the console. A build without it is expected to be slower.
- **Overclocking is optional and at your own risk.** The port never changes the CPU clock; you set it with sys-clk.
- No FPS has been measured in the dock. The developer played there at stock clocks and found it very similar to
  handheld.

## Current status

This is beta 1, as of December 25, 2026.

**Works on the console**

- Starts reliably (3 of 3 boots in the final check), with menus and intro videos.
- CPU against CPU matches with audio, in short sessions.
- Settings are saved and loaded.
- Handheld mode and dock (the dock was tried by the developer, without measuring it).
- A second controller, paired from the menu, is detected as player 2.
- The image is rendered at a fixed 960×540, in handheld and docked.

**Not verified yet**

- A `.nro` made by the installer, on a console. The console results here come from the developer's own build of the same
  source, which also uses a performance profile (PGO); yours may run slower.
- A full match from start to finish.
- Saving a tournament in progress.
- A match with two controllers.

**Known issues**

- The walk-out runs at about 24 FPS at stock clocks, with occasional audio gaps (less than one per second).
- For an instant, a stretched triangle or cyan dots can appear.
- Hitches on scene changes, and long loading times.
- A controller counted as player 2 gets the game's gamer profile notice and cannot save.

**Next:** [version 0.9.9](#whats-new-in-099). See [docs/roadmap.md](docs/roadmap.md).

## Installation

You need Windows 10 or 11, Python 3.10 or newer, [devkitPro](https://devkitpro.org/wiki/Getting_Started) with *Switch
Development*, about 15 GB free plus 7 GB for the game data, and your ISO.

1. Download this repository (**Code → Download ZIP**) and unzip it in a short path, such as `C:\JabulaniNX`.
2. Double-click **`Install JabulaniNX.bat`**. A page opens in your browser, served only from your own PC.
3. Paste the path of your ISO and click **Build the port**. The installer:
   1. checks that the disc is the supported edition;
   2. downloads the base this port is built on and applies `patches/`;
   3. gets the build tools (built by this repository's `host-tools` workflow);
   4. translates the game's code to C++ and its 357 shaders for the Switch's GPU;
   5. compiles `jabulaninx.nro`, about 40 minutes on a 12-thread PC and hours on a slower one, with
      about 9 GB of memory: you can close it and go on later;
   6. leaves a clean folder in `output/switch`, with only the port, its default settings and your disc's files.
4. Copy `output/switch` to the root of your microSD card.

Without a browser: `python installer/build.py "path\to\your.iso"`.

The [web page](https://misterarp.github.io/JabulaniNX/) checks a disc image in the browser and copies its data straight
to the microSD card, which can be done while the PC builds. It uploads nothing.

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

### Settings (`jabulaninx.toml`)

| Key | Beta 1 | Meaning |
|---|---|---|
| `banjo_renut_render_height_handheld`, `banjo_renut_render_height_docked` | `540` | rendered lines (540 = 960×540) |
| `frame_cap` | `"Off"` | `"Game"` brings back the game's own frame limiter |
| `jnx_gpu_boost` | `false` | `true` sets the GPU to 460.8 MHz in handheld when sys-clk is not running |
| `input_single_player` | `false` | `true` lets every controller drive player 1 (no local multiplayer) |
| `four_core_mode` | `true` | uses the fourth core when a forwarder provides it |
| `jnx_analisis` | `false` | `true` writes detailed performance logs (slower) |

## Layout

```text
installer/   local installer: builds the port on the player's PC
web/         web page: checks the disc and prepares the microSD card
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
