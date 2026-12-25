# Switch roadmap: one change per NRO

> **History.** This is the plan followed in December 2026, before beta 1. Its figures and rules are out of date; the
> current state is in the [README](../README.md) and [roadmap.md](roadmap.md).

Milestones 5, 6 and 8 of [roadmap.md](roadmap.md) on the console, done in small steps. This is the plan we follow.

## Rules

1. **One focused change per NRO.** Each step has a goal, an expected effect and a log metric that accepts it. A step
   that does not show its effect is reverted before the next one starts.
2. **The owner gives the go** before each build and each send, and plays every test.
3. **Short builds:**
   - The game-code flags stay frozen (`JNX_RECOMP_OPTIONS`, commit 6e200d7), so a change only recompiles its own
     files. A full rebuild (~45 min) happens only when the game code is regenerated from the XEX.
   - Native replacements go in small separate files, never in the generated code.
   - Target: 3-6 min from an edit to a new NRO.
4. **Settings without an NRO.**
   - The game already reads `sdmc:/switch/jabulaninx/jabulaninx.toml` at start; run 2 logged "No config file ...:
     defaults".
   - Anything that is a cvar (resolution, cores, buffers, the profiler) is tried by copying that file, not by
     building.
5. **PC first for functional and graphics bugs.** The floodlight flicker and anything visual or in the game logic is
   reproduced and fixed on the PC build, with F11 captures. The Switch is for performance and final confirmation.
6. **Logs:**
   - The game streams its log to `out/switch_runs/<timestamp>.log` (`tools/switch_send.ps1`).
   - The CPU profiler writes to the SD card: `sdmc:/switch/jabulaninx/logs/rex/banjo_profiler.log`. The owner copies
     that file to `out/switch_runs/` after a run.

## Baseline: run 2 (2026-12-17, handheld, log 20261217-000509.log, build 6e200d7)

Run 2 had the prebuilt DKSH cache (2,393 variants) and handheld dynamic resolution (540-720 lines). The phases are
inferred from the log's timing, draws per frame and asset loads. The owner confirmed the 1 vs 1 training ground.

| Phase | fps | Frame (mean) | Game thread | Render thread | GPU | Draws / frame |
| --- | --- | --- | --- | --- | --- | --- |
| Menus | 60 | 16.6 ms | - | 1-6 ms | 2-10 ms | 4-180 |
| Training ground, 1 vs 1 | 42.7 (35-52) | ~23 ms | ~23 ms | 9.6 ms | 15.9 ms | ~200 |
| Match, 22 players | ~33 (27-40) | ~30 ms | ~30 ms | ~10 ms | 16-18 ms | 300-345 |
| Match intro scenes | 10-13 | 75-110 ms | ~90 ms | ~30 ms | 45-57 ms | 1,000-1,900 |

- **Match:**
  - The game thread is the limit. The GPU and the render thread have room for 30 fps, and the fence, swap and
    display waits are 0.
  - Training (2 players) against a match (22 players): each player costs about 0.3 ms of the game thread (AI,
    animation, physics).
  - About 23 ms of a frame is fixed work that does not depend on the players: match simulation, camera, crowd,
    stadium, audio.
- **Intro:** the CPU and the GPU are both at their limit. Dynamic resolution does not step down there, because
  `sasrt_dynamic_cpu_aware` raises its budget to the CPU's time.
- **Spikes in a match:** p99 55-104 ms. The log has 131 `SLOW: read` warnings (8-15 ms). XMA calls on the calling
  thread take up to 20 ms, with lock waits of up to 15 ms.
- **Shaders:** 59 compiled at run time (run 1: ~400); 501 were read from the cache.
- **Audio:** the log has no underrun counter. XMA decoding runs on the thread that calls it.
- **Floodlights flicker in night stadiums:** the log has no evidence of it. JabulaniNX hooks no `D3DQuery_Issue` /
  `GetData`, so the renderer's occlusion-query answers never run for this game.
- **Cores:** the log warns "Too few processor cores - scheduling will be wonky": the 360's 6 hardware threads run on
  3 Switch cores.

## Steps

### NRO 0: build speed (no change to the game)

- **Change:**
  - a compiler cache (ccache) in `build_switch.bat`;
  - 12 jobs instead of 8;
  - check that touching one native file rebuilds only that file and the link.
- **Expected:** a one-file change goes from edit to NRO in 3-6 min, and returning to an earlier commit does not
  recompile the generated code.
- **Accept:** the build log's time for a test rebuild after touching one renderer file. Not sent to the console
  unless the owner wants.

- **Done (2026-12-17):**
  - ccache 4.14.4 (winget `Ccache.Ccache`; cache in `out/ccache`, 40 GB max; sloppiness `pch_defines,time_macros,include_file_mtime,include_file_ctime`) as the C/C++ compiler launcher.
  - 12 jobs by default in `tools/build_switch.bat` (outside the repo).
  - Measured:
    - full rebuild 19 min (was ~45 at 8 jobs; this one also filled the cache);
    - one renderer file plus one generated file touched: 25 s;
    - a renderer file edited: 22 s.
  - `draw.cpp`, the largest renderer file, compiles in ~4 min alone.
  - The game is unchanged: the same source as 6e200d7.

### NRO 1: core layout

- **Change:**
  - The game's main thread alone on its core; the render thread and audio/IO on the others. Use the SDK's
    thread-affinity settings: in `jabulaninx.toml` first, in code only if needed.
  - Spin-waits on the game thread become real waits.
- **Expected:** the match game thread from ~30 ms to ~27 ms, and fewer spikes.
- **Accept:** frame pacing mean and p99 in the match windows; per-thread CPU use.

### NRO 2: hot functions as native copies

- **Input:** run 2's `banjo_profiler.log`, named with `tools/switch-cpu-profile.py --elf out/switch/jabulaninx`.
- **Change:**
  - The top 10-20 guest functions of the game thread as optimized native copies, using the base's hot-copy files.
  - Hand-written NEON only for plain loops: copies, matrices, skinning.
  - Whichever ranks first in the profiler: the ~23 ms fixed cost or the per-player systems.
- **Expected:** a match at ≤ 25 ms of game thread, a steady 30 fps.
- **Accept:** every 10 s match window at ≥ 30 fps, and the profiler's share for those functions drops.

### NRO 3: frame spikes

- **Change:** the game thread stops waiting on the SD card and on XMA, fixing only the cause the profiler's
  slow-frame reports point to.
  - Reads go asynchronous: read-ahead of the data*.big ranges it hits.
  - XMA calls go off the game thread.
- **Expected:** no frames over 40 ms in a match.
- **Accept:** the "slowest frames" list and the p99 of the match windows; fewer `SLOW: read` warnings.

### NRO 4: audio

- **Change:**
  - XMA decoding and the mixer on a core of their own (`banjo_system_core_xma`, the mixer priority; toml first).
  - One more buffer period.
  - An underrun counter in the log.
- **Expected:** 0 underruns; the owner hears no dropouts.
- **Accept:** the counter at 0; `[xma]` max call and lock wait under 2 ms; the owner's report.

### NRO 5: floodlight flicker at night (PC first)

- **Investigate on the PC:**
  - a night stadium, to see whether it flickers there too;
  - FIFA's `D3DQuery_Issue` / `GetData` in fifadll, found by the `0xFFFFFEED` sample-count marker;
  - an F11 capture of a flickering frame.
- **Change:**
  - If the flares use queries: `RENUT_D3DQUERY_ISSUE_HOOK` / `RENUT_D3DQUERY_GETDATA_HOOK` with the game's
    addresses (the blur-nx / Gears-NX form).
  - Otherwise: the draw the capture shows.
- **Expected:** steady floodlight glows, as on the 360.
- **Accept:** the PC first; then the owner plays a night match on the console, and the log shows the query hook's
  counters.

### NRO 6: match intro scenes

- **Investigate:** a PC capture of an intro frame: what the 1,000-1,900 draws are, and which per-draw cost leads the
  render thread's ~30 ms.
- **Change:** one per-draw saving, for example:
  - state and descriptor caching;
  - batching repeated crowd or flag draws;
  - letting dynamic resolution step down where the GPU is the larger share.
- **Expected:** the intro at ≥ 20 fps.
- **Accept:** fps, render-thread ms and GPU ms in the windows with more than 1,000 draws a frame.

### NRO 7: last shader hitches

- **Change:** none to the code.
  - The console's `deko3d_shaders.bin` is copied back and merged with the PC cache (the union, as for run 2).
  - The cache is rebuilt from the console's pipeline list as well (`tools/renut_port/switch_dksh_cache.sh`).
- **Expected:** fewer than 10 compiles a session.
- **Accept:** the `uam N compiles` counter at the end of the log.

### Secondary

- **PC:** the 144 Hz frame-pacing judder and the CPU dips at scene changes.
- **After a steady 30 fps:**
  - the profiler off by default;
  - a PGO + LTO release build (the base's `BANJO_SWITCH_LTO`, `BANJO_PGO`);
  - a docked run (dynamic resolution 972-1080 is already on).

## Profiler, run 2 (banjo_profiler.log, 2026-12-17)

Named with `tools/switch-cpu-profile.py --elf out/switch/jabulaninx`.

- **Match:** 13 reports, 390 s (00:09-00:15 and 00:21-00:22).
- **Training 1 vs 1:** 4 reports, 120 s.
- **Unit:** "ms/s" is the thread's own CPU time per second of play.

**The CPU is oversubscribed in a match.** Thread demand adds up to ~3.6 cores' worth on the 3 cores the game gets
(Main 68 %, the guest RenderThread 72 %, the RwAudioCore mixer 73 %, the four Job Manager workers 76 % together, the
Renut render thread 27 %, FEThread 18 %). Anything taken off one thread frees time for the others.

The profile is flat: no single function is more than ~4 % of the main thread. Most of the samples outside the game's
own code are waits.

### Candidates for NRO 2, in order

| # | Function | Thread | Match ms/s | x vs training | What it is (from its instructions) | Method | Expected |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | sub_82F97B98 | RwAudioCore | 195 | 1.6 | audio DSP, 1,885 instr. (VMX + scalar float, vsel/fabs: effects / per-voice processing) | hand NEON rewrite | -100..130 ms/s |
| 2 | sub_82F941E8 | RwAudioCore | 98 (163 in training) | 0.6 | scalar float filter loop (fmadds/fnmsubs: IIR / biquad) | hand C++/NEON | -50..70 |
| 3 | sub_82F95048, sub_82F8E760 | RwAudioCore | 48 + 47 | 1.1 | mix loops (vmaddfp / vmulfp gain-and-accumulate) | hand NEON | -40..60 |
| 4 | sub_82F8FC98, sub_82F94838 | RwAudioCore | 38 + 37 | 0.5 / 1.6 | sample conversion (vcsxwfp, fcfid: int-float, resampling) | hand NEON | -30..45 |
| 5 | sub_82A81E50 | Main | 35 | 1.6 | VMX matrix / transform blending, 1,055 instr. (per player) | hot copy, then NEON | -10..20 |
| 6 | sub_82A82ED0 | guest RenderThread | 82 | 1.4 | VMX matrix palette building (vspltw/vmulfp/stvx) | hot copy, then NEON | -25..40 |
| 7 | sub_82FF94D8 | Main + Jobs | ~25 | 1.2 | packed animation key unpacking (vupkhsb, vcsxwfp, unaligned lvlx/lvrx) | hand NEON | -10..15 |
| 8 | sub_8383EA00, sub_8383F548, sub_8383F8A0 | Main + Jobs | ~45 | 1.4 | quaternion / vector maths (vpermwi, vmaddfp) | hot copy | -10..15 |
| 9 | sub_82763750, sub_82F20FD0, sub_82E7FCB0 | Main + Jobs | ~40 | 1.3 | vector leaf maths, matrix transform | hot copy | -10..15 |
| 10 | sub_8271A290, sub_82A78728, sub_82E9B4F0 | RenderThread / Main | ~75 | 1.3 | integer traversal / sorting; sub_82E9B4F0 is a lock (mtmsrd) | hot copy | -10..20 |

- **Rows 1-4 (the EA audio mixer, ~460 ms/s in all):**
  - The largest saving and the audio dropouts' likely cause: the mixer needs ~73 % of a core and loses it to the
    game threads.
  - Rewritten in NEON at 2-3x, it gives back ~0.25-0.3 of a core.
- **Rows 5-10 (game and animation code):**
  - These grow with the player count (x1.3-1.7 from training to a match).
  - Hot copies of the top ~30 functions: 10-15 % of the main and render threads, about 3-4 ms a frame.
- **What a native rewrite has to match:**
  - Each one is checked against the recompiled function on the PC (same input, same output) before it reaches the
    console.
  - Audio is compared sample by sample.
- **Other finds:**
  - About 10 % of the main thread's samples are guest spin-yields: `rex::thread::MaybeYield` from sub_82658B88 /
    sub_8265B2F8.
  - That is for NRO 1 (core layout and waits).
