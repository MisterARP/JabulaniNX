# 2010 FIFA World Cup South Africa (Xbox 360) → Nintendo Switch: analysis

Date: 2026-12-16. No game files go into this repository: `game/` and `generated/` are in `.gitignore`.

## 1. What is on the disc

ISO extracted with extract-xiso (`tools/extract_iso.ps1`): 46 files, 6.59 GB.

| File | What it is |
|---|---|
| `default.xex` (868 KB) | **Launcher**: original PE `fifalauncherzf.exe`, base 0x82000000, image 0x1F0000, entry 0x820FB900. Statically links XUI (XUIRUN/XUIRNDR) for the loading screens in `data\launcher\*.xur`. |
| `fifadllzf.xex` (9.2 MB) | **The actual game**: a DLL (`fifadllzf.dll`), base 0x82300000, image 0x1850000 (~24 MB), entry 0x82833420. The launcher loads it with `XexLoadImage`. |
| `data0.big` … `data8.big` + `.bh` | EA data in **BIG4** format with `.bh` indexes (~5.3 GB). |
| `data\movies\*.vp6` | Videos in an EA container (MVhd/SCHl), **VP6 1280×720 at 29.97 fps**, English and French. |
| `data\ant.cbac` | Animations (EA's ANT system). |
| `data\loc\locale.big`, `data\ui\artAssets\heads\2dheads.big` | Text and 2D faces. |
| `$SystemUpdate\`, `nxeart` | Console update and dashboard art. Not used by the port. |

**Title ID 454108E4** (alternate 454108BC), version 0.0.0.1, disc 1/1. The ISO has no Title Update. If one exists, decide early whether to use it, because it changes the code that is recompiled.

## 2. XDK version

Read with reNut's `tools/xex_info.py` on both XEXs. They match:

- **XDK 2.0.9328, max QFE 9** (XAPILIB 2.0.9328.9, XAUDIO2/XAPOBA 2.0.9328.4, the rest 2.0.9328.0).
- Imports xboxkrnl.exe and xam.xex 2.0.9328.0, minimum kernel 2.0.8955.0.
- Game (DLL) libraries: XGRAPHC, D3D9, D3DX9, XAPILIB, XBOXKRNL, LIBCMT, XAUDIO2, XAPOBA, XMCORE, XNET, XONLINE, XPARTY, XHV2 (voice), XMP (user music), XCAM (Xbox Live Vision). The launcher adds XUIRUN and XUIRNDR.
- No compiler or linker is recorded (that only appears from XDK 2.0.11164).

## 3. Comparison with games already ported

reNut's `docs/xdk-versions.md` lists **four games with the same XDK and QFE 9**:

| Game | Port | Why it matters |
|---|---|---|
| **Skate 3** (EA, 454108E6) | [skate3recomp-nx](https://github.com/ChanseyIsTheBest/skate3recomp-nx), **public code** | **The closest reference**: same publisher (EA), same XDK and QFE, neighbouring Title ID, and it also loads an extra XEX (`EAWebkit.xex`) with a second code generation manifest (`manifests/eawebkit.toml.in`). Native renderer (D3D12/Vulkan), ISO installer and Title Update handling. Note: it is a PC port, uses its own ReXGlue fork (`rexglue-skate3`, SDK 0.8.1) and has no `LICENSE`, so it is a reference for method only and no code is copied until the license is clear. |
| Sonic & SEGA All-Stars Racing | ssasr-nx | Same XDK, already on Switch. |
| Mushihimesama Futari | futari-nx | Same XDK, and loads extra DLL modules (the characters). |
| Ketsui | ketsui-nx | Same XDK. |

Consequences:
- The game's D3D is build 9328's. The reNut base was written for 5632 (Beautiful Katamari), so the device offsets and D3D hooks need adapting, but there are four ports of the same build to take values from. First step: run `tools/d3d_*` and `xdk_sigmatch.py` over the DLL.
- reNut ships XDK signatures for builds 5632, 6274, 6534 and 11164, **not 9328**. They have to be generated from Skate 3 or SSASR.
- For 9328 there is only one hand-written native (SSASR's memcpy). The other CRT and D3D natives have to be verified here with `run_pc_verify.ps1`.
- **The game is launcher + DLL.** reNut's code generator supports it (manifest with `[[modules]]` and `guest_path`; at run time `XexLoadImage` links the recompiled library). All the heavy work (D3D, AI, physics, audio) is in `fifadllzf.xex`.

No previous port or recompilation of this game was found. ReStreet (FIFA Street 2012, PC) exists, and a FIFA 08 X360 recompilation was announced on SoccerGaming (unverified).

## 4. Videos: FFmpeg

Tested: **FFmpeg's `ea` demuxer opens the `.vp6` files and decodes the VP6 720p30 video without problems**. The video audio is an EA (SCHl) track with **6 channels (5.1)** that FFmpeg rejects ("Unsupported number of channels: 6"). Options, in order:
1. Patch FFmpeg's `ea` demuxer in our build to accept 6 channels (probably a demuxer limit, not a codec one).
2. Decode that audio with vgmstream and use FFmpeg only for video.
3. Downmix to stereo on the fly.

On Switch, FFmpeg is built with devkitA64 (only the `ea` demuxer and the `vp6`/EA audio decoders) and linked statically, as nfsmw-nx did for WMV3. VP6 at 720p30 is light for the A57s.

## 5. Gaps specific to this game

1. **Two code generation runs** (launcher and DLL), each with its gaps, jump tables and overrides. The DLL image is ~24 MB, about 10 times the launcher.
2. **Launcher XUI**: statically linked, so it is recompiled like normal code. Only its kernel/XAM calls need to be covered.
3. **Services that must fail cleanly**: XONLINE, XNET, XPARTY, XHV2 (voice), XCAM (camera) and XMP (custom music) must return "not available" consistently.
4. **D3D hooks for build 9328** and tracing of the passes (stadium, grass, players, crowd, shadows, post-processing, HUD).
5. **Shaders**: find where they live inside the BIG4 archives (or capture them at run time) and run them through XenosRecomp → GLSL → uam → DKSH (the reNut path).
6. **Videos**: FFmpeg plus a solution for the 5.1 audio (section 4).
7. **CPU**: a FIFA 10-era engine, lighter than FIFA 14 but with 22 players, AI and animation. Still the main risk.
8. **Title Update**: find out whether one exists and pin one edition.

## 6. Console testing: devkitnx

[devkitnx](https://github.com/tbittech/devkitnx) (commit 38510d7, MIT) automates tests of homebrew ports on real hardware:
- **Deployment without touching the SD card**: builds, sends the `.nro` over Wi-Fi with nxlink and starts it. Uses a netloader NSP forwarder (title mode, full RAM) and **sys-botbase** to press HOME/A from the PC.
- **Logs**: everything the port prints arrives over nxlink in `runs/<game>/<date>/log.txt`, together with `summary.json` (pass/fail and reason).
- **Measurement**: single header `include/autotest.h` with marks (`at_mark("menu_ready")`), per-frame time zones (`at_zone_begin/end`, or `AT_SCOPE` in C++), a per-frame `perf.csv` and `nxtest.py analyze` against a budget (33.3 ms for 30 FPS).
- **Reproducible matches**: record and replay buttons (`--at-record` / `--at-input`) and `--at-clock=vblank`, which suits a recompilation because it counts game logic ticks, not displayed frames.
- **Screenshots** via sys-botbase.
- No breakpoint debugging: crashes are diagnosed with Atmosphère crash reports and logs.

How it fits the plan:
- The NRO includes `autotest.h` from the first Switch build, with `at_init(argc, argv, AT_INIT_NO_SOCKETS)` if the SDK already opens sockets/nxlink, and `-DAUTOTEST_DISABLE` in the final build.
- Suggested marks: `launcher_ready` (XUI), `dll_loaded` (after `XexLoadImage` of `fifadllzf.xex`), `menu_ready`, `match_start`. `perf_from_mark = "match_start"` so menus and loading do not skew the numbers.
- Zones: game threads, GPU (with `at_zone_add`), present and audio.
- Config in `configs/wc2010.json` with `upload_path` next to the game data on the SD card.

Needed on the console side when the Switch milestones start: the Switch's IP, devkitnx's `sd/switch/` and `sd/atmosphere/` on the SD card, `Netloader.nsp` installed and pinned first on HOME, and a firewall rule for devkitPro's `nxlink.exe`.

## 7. Next step

Run the first code generation of `default.xex` (the small one, to validate the chain) and then `fifadllzf.xex`, with `config/codegen/jabulani_manifest.toml`. The PC build needs the Visual Studio Build Tools.
