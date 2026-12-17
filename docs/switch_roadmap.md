# Switch roadmap: one change set per NRO

Milestones 5, 6 and 8 of [roadmap.md](roadmap.md) on the console, split into small steps. Each NRO carries **one**
focused change set. The owner decides when each NRO is built and sent. Each step lists its goal, its expected effect,
and what the next console log has to show to call it done. A step that does not show its effect is reverted before
the next one starts.

Logs: `out/switch_runs/<timestamp>.log`, streamed by `tools/switch_send.ps1` (nxlink). The CPU profiler writes its
reports on the SD card, not to the stream: `sdmc:/switch/jabulaninx/logs/rex/banjo_profiler.log`.

## Baseline: run 2 (2026-12-17, handheld, log 20261217-000509.log)

Build 6e200d7, with the prebuilt DKSH cache (2,393 variants) and handheld dynamic resolution (540-720 lines,
31 ms GPU target). About 16 minutes: menus, a match with its intro, half time, and the start of the second half.
The phases are inferred from draws per frame, timing and the asset loads the log shows (only failed opens are logged); nothing in the log names them. The owner confirmed a 1 vs 1 training-ground segment that ran better than the full matches: by fps and draws, 00:15-00:17. Training (2 players) ~23.4 ms a frame against ~30 ms in a match (22 players), with the same GPU and render-thread time: ~6-7 ms of game-thread time scale with the 20 extra players (~0.3 ms a player: AI, animation, physics), and ~23 ms is fixed per-frame work (the match simulation, camera, crowd and stadium logic, audio).

| Phase (inferred) | fps (10 s windows) | p50 / p99 frame | Draws / frame | Render thread | GPU |
| --- | --- | --- | --- | --- | --- |
| Boot, menus | 60 | 16.6 / 18-21 ms | 4-180 | 1-6 ms | 2-10 ms |
| Match intro (heavy scenes) | 10-13 | 75-107 / 140-300 ms | 1,000-1,900 | 28-34 ms | 37-57 ms |
| Line-ups / short scenes | 16-28 | 40-63 / 90-170 ms | ~1,000 | 22-27 ms | 26-30 ms |
| Match, 22 players (00:09-00:15) | 32.8 avg (30-37) | 24-30 / 55-80 ms | ~300 | 9.9 ms | 16.1 ms |
| Training ground, 1 vs 1 (00:15-00:17, after the 00:15:12 loads) | 42.7 avg (35-52) | 18-25 / 37-60 ms | ~200 | 9.6 ms | 15.9 ms |
| Match, 22 players, likely the night stadium (00:21-00:22, after the 00:19:50 loads) | 33.9 avg (27-40) | 25-31 / 67-104 ms | ~345 | 10.2 ms | 18.4 ms |
| Half time / replays | 41.5 steady, some 60 | 23.6 / 32 ms | ~370 | 9.4 ms | 13 ms |

Compared with run 1 (the first console run): gameplay went from 10-15 fps to 30-37 fps. Over the whole session the
console compiled 59 shader variants (run 1: ~400), and 501 came from the cache.

Findings:

1. **Gameplay is bound by the game thread.** The GPU takes ~15 ms and the render thread ~10 ms, but a frame takes
   ~27 ms at the median. Its slowest frames (52-99 ms) show no waits on fences, the swap or the display: guest CPU
   time. Dynamic resolution stays at 720 lines, correctly, because fewer pixels would not help.
2. **The heavy scenes are bound by both the CPU and the GPU.** 1,000-1,900 draws a frame: the render thread takes
   ~30 ms and the GPU 45-57 ms, but the game frame takes 80-110 ms. Dynamic resolution does not step down there
   either: `sasrt_dynamic_cpu_aware` raises the budget to the CPU side's time (~51 ms). These were also the 10 fps
   windows of run 1.
3. **Frame-time spikes in gameplay:** p99 55-80 ms and single frames up to 100 ms, ~every few seconds. There are
   candidates in the log but no proof: 131 `SLOW: read` warnings (8-15 ms reads of data*.big), and XMA work on the
   calling thread with peaks of 11-20 ms per call and lock waits up to 15 ms.
4. **Audio:** the log has no underrun counter. XMA decode on the calling thread costs 350-600 ms per 10 s (3.5-6 %
   of a core), with single calls of 11-20 ms and lock waits of up to 15 ms. That fits the dropouts the owner hears in
   menus and gameplay. The `aemsdata` file-not-found warnings are the same as on the PC: not the cause.
5. **Shaders:** 59 runtime compiles, 412 ms on average. They are rare now, but each one is a visible hitch. The
   console wrote them into its own `deko3d_shaders.bin`.
6. **Flickering stadium lights, night stadiums only:** the log has no evidence. JabulaniNX registers no
   `D3DQuery_Issue` / `D3DQuery_GetData` hook, so the renderer's occlusion-query answers
   (`blur_renut_occlusion_queries`, `renut_occlusion_real`) never run for this game. If the floodlight flares are
   gated by occlusion queries, their answer is whatever the guest finds in memory, which would flicker.
   Hypothesis, to be checked in step 4.
7. **The CPU profiler ran**, but its reports are on the SD card (see Logs above). That file decides the contents
   of step 1.

## Steps

### NRO 1: the game thread's hottest functions (gameplay CPU)

- **Input:** the run-2 `banjo_profiler.log` from the SD, named with `tools/switch-cpu-profile.py --elf
  out/switch/jabulaninx`.
- **Change:** the top 5-10 guest functions of the game thread in gameplay:
  - localized hot copies (`banjo_cpu_native_*`, the base's `BANJO_HOT_SOURCES`), or
  - hand-written natives for the obvious ones (memcpy/memset-style loops, matrix maths).

  Nothing else in this NRO.
- **Expected:** gameplay median 27 ms → ≤ 25 ms, i.e. 30 fps holds in gameplay windows (today 30-37 with dips to 25).
- **Verify:** gameplay windows with `fps ≥ 30` in every 10 s window and a lower p50; the profiler's shares for those
  functions drop.

### NRO 2: gameplay frame-time spikes

- **Input:** the profiler's slow-frame reports (frames over 50 ms), matched in time with the `SLOW: read` and
  `[xma]` maxima.
- **Change:** only the cause the reports point to. One of:
  - file reads off the game thread (prefetch / read-ahead of the data*.big ranges it hits);
  - XMA calls that block the game thread.
- **Expected:** gameplay p99 55-80 ms → ≤ 45 ms; fewer than 1 frame over 50 ms per 10 s.
- **Verify:** the `frame pacing` p99 and the "slowest frames" list in gameplay windows.

### NRO 3: audio dropouts

- **Change:**
  - XMA decode and the mixer on a core of their own (`banjo_system_core_xma`, the mixer priority), so the kick
    thread no longer decodes;
  - the audio buffer one period larger.
- **Expected:** `[xma]` calling-thread time and max drop (max call < 2 ms, lock waits < 2 ms); the owner hears no
  dropouts in menus or gameplay.
- **Verify:** the `[xma]` lines, and the owner's report.

### NRO 4: floodlight flicker in night stadiums

- **Investigate first (on the PC):**
  - find FIFA's `D3DQuery_Issue` / `D3DQuery_GetData` in fifadll (the `0xFFFFFEED` sample-count marker, the XDK
    2.0.9328 layout);
  - check on PC D3D12 whether a night stadium flickers there too;
  - take a frame capture (F11) of a flickering frame.
- **Change, if queries:** `RENUT_D3DQUERY_GETDATA_HOOK` / `RENUT_D3DQUERY_ISSUE_HOOK` with the game's addresses
  (blur-nx / Gears-NX form). Otherwise, the draw the capture shows.
- **Expected:** steady floodlight glows in night stadiums, as on the Xbox 360.
- **Verify:** the owner plays a night match; the log shows the query hook's counters.

### NRO 5: the heavy scenes (match intro, 1,000-1,900 draws)

- **Investigate first:** a PC capture of an intro frame:
  - what the 1,900 draws are (crowd, flags, banners?);
  - which renderer costs per draw dominate the render thread's 30 ms.
- **Change:** one per-draw cost from that capture. One of:
  - fewer state binds and descriptor writes;
  - batching repeated crowd draws;
  - dynamic resolution allowed to step down where the GPU is the larger share.
- **Expected:** intro scenes 10-13 fps → ≥ 20 fps.
- **Verify:** the windows with > 1,000 draws a frame: fps, render-thread ms, GPU ms.

### NRO 6: last shader hitches

- **Change:** none to the code. The console's own cache from runs 2+ is copied back and merged (as for run 2:
  `out/switch_dksh`, the union of the PC and console caches), then the cache is rebuilt from the console's pipeline
  list as well (`switch_dksh_cache.sh <pipeline_list.bin>`).
- **Expected:** runtime uam compiles 59 → < 10 per session.
- **Verify:** the `uam N compiles` counter at the end of the log.

### Later (after 30 fps holds)

- **Profiler off** for normal builds (it costs a little).
- **PGO + LTO release build** (the base's `BANJO_SWITCH_LTO`, `BANJO_PGO`).
- **Docked mode run:** dynamic resolution 972-1080 is already on.
- **Menus:** already 60 fps in run 2. Recheck after each NRO.
