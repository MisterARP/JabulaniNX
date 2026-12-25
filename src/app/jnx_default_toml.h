#pragma once
// JabulaniNX beta 1 (2026-12-25): the settings written as jabulaninx.toml next to the .nro on a first run without one
// (ReXApp::DefaultConfigFile), so a start without a toml runs exactly the beta's settings. A copy of
// out/nro_beta1/jabulaninx.toml: keep the two the same.
inline constexpr char kJnxDefaultToml[] = R"JNXTOML(# JabulaniNX beta 1 (2026-12-25).
# big8 final (2026-12-23): PGO (jnx_pgo_7, the big8_pgogen session) + LTO. big7 + the register diet on 9 functions + mixer round 2 (5 functions) + the hand voice DSP's two-lane log2 + cached level readback + kick timer + late-turn counter + audio_queue_refill.
# JabulaniNX (NRO big6 final, PGO jnx_pgo_3 + LTO; based on big5): no frame cap, free cores, a fixed 960x540 3D image. Play settings: the measurements are off
# (jnx_analisis = true turns them all on; an empty logs/rex/perfil_pilas.flag turns on the stack sampler).
switch_thread_cores = ""
vd_swap_min_interval_us = 0
banjo_renut_dynamic_resolution_handheld = false
banjo_renut_dynamic_resolution_docked = false
banjo_renut_render_height_handheld = 540
banjo_renut_render_height_docked = 540

jnx_display_at_render_height = true
jnx_native_batch = true
jnx_video_ffmpeg = true
jnx_hand_pose = true
jnx_hand_matrices = true

f3_resolve_lock_readback = true

# big5: each new change has its switch here (false = as big4).
jnx_gpu_boost = false           # sys-clk owns the clocks (460 MHz via its per-title profile)
jnx_native_memcpy = true        # the game's memcpy as the host's
switch_physical_phase = true    # physical memory in 2 MB blocks for the 0xE0000000 view
audio_speaker_config = 1        # the game mixes stereo (65537 = 5.1 as before)
audio_xma_kick_without_lock = true
audio_xma_kick_wake_idle_only = true
switch_guest_stack_mb = 4       # 8 = as before
jnx_analisis = false           # true: profiler, GPU profile and info log (only for logs to analyse)
jnx_metricas_ligeras = false   # big7: with analisis off, the cheap 10-30 s lines only (fps, pacing, audio, queue, clocks)
jnx_hand_mixer = true          # the EA mixer DSP by hand
jnx_wait_backoff = true        # job waits sleep 20 us after 64 passes (false = the game poll)
blur_small_alloc_mb = 32        # small C++ allocations per thread (0 = malloc as before)
sasrt_gpu_lazy_depth_resolve = true   # depth decompressed only before a read (false = as big4)

# ---- big5 final (2026-12-21) ----
masseffect_io_ranges_mb = 128   # SD read cache 128 MB (64 = before)
rex_io_ranges_auto_off_mb = 256 # the cache turns itself off only after 256 MB with no hit (128 = before)
# Enable one at a time later (remove the leading #):
# Audio thread priorities (big6b_xma test: the XMA Decoder below the mixer; now also the built-in default):
switch_thread_priorities = "RwAudioCore=0x2C,XMA Decoder=0x2D,XT@831BA3F0=0x2B"  # big7: the audio copying thread too
# C) emulated-read census (diagnostic; needs jnx_analisis = true):
#switch_read_fault_census = true

# NRO big6b (2026-12-22): mixer rewrites, each on by default (PC harness: same bits as the originals)
jnx_cpu_mhz = 0                 # 0: never touches the CPU clock (sys-clk owns it)
jnx_glitch_watch = false        # big6.1: the glitch watch off (poses, packs, memcpy counts, [audio biquad])
jnx_glitch_watch_every = 16     # with jnx_analisis: 1 pose/pack call in 16 checked (CDCDCDCD padding ignored)
jnx_hand_mix_voice = true
jnx_hand_mix_gain = true
jnx_hand_mix_biquad = true
jnx_hand_mix_channels = true
jnx_hand_mix_callers = true
jnx_hand_mix_log2 = true

# NRO big6 final (2026-12-22)
jnx_hand_mix_env = true        # sub_82F97B98 envelope chain without the fused op (same bits)
jnx_hand_mix_94838 = true      # big6.1: sub_82F94838 with every register in a local (same bits)
jnx_audio_pull_wait_us = 0     # big6.1: the copying thread waits up to N us for a late mixer block (0 = off)
jnx_audio_lookahead = 3        # big7: RwAudioCore Dac mixes into 3 buffers (2 = the game's own two)
jnx_hand_mix_8fc98 = true      # big7: sub_82F8FC98 with every register in a local (same bits; false = big6's copy)

# ---- big8 (2026-12-23): all off by default in the code; on here ----
frame_cap = "Off"                    # no 60 fps limiter on the game's Swap (W1); jabulaninx_game.toml: "Game"
renut_level_readback_cached = true   # level readbacks from a CPU-cached buffer (flushed by range after the fence)
jnx_hand_mix_91670 = true    # the mixer FFT with every register in a local (PC harness: 600 identical)
jnx_hand_mix_909c8 = true    # the mixer FFT, second form (600 identical)
jnx_hand_mix_e630 = true     # dst = src * gain (600 identical)
jnx_hand_mix_fb8730 = true   # int16 ring to float channels, 16-byte stores (600 identical)
jnx_hand_mix_e5d0 = true     # a voice's one-pole filter, inline in the hand voice DSP (600 + 600 identical)
jnx_hand_mix_voice2 = true   # the hand voice DSP's vector log2 two lanes at a time (every float checked; 800 identical)
jnx_hand_mix_check = false   # true: each switched call run both ways and compared (debug: twice the work)
audio_queue_refill = true    # after a stall left audout's queue low: an extra frame now and then, only with 2+ mixed blocks ready, never above the usual level ([audio refill])
#renut_kick_timing = true     # the render thread's mutex waits before a kick, [kick timing] (on by itself with jnx_analisis; off for the PGO run)
# [audio late turns] (late mixer turns vs voices, XMA kicks, starved passes) every 10 s: on with jnx_metricas_ligeras

# big9_diag (2026-12-24): measurement and test keys (all off = big8 final behaviour)
jnx_slow_frame_log = 0       # ms: frames this long or longer to logs/rex/slow_frames.log, per-thread CPU/blocked/ready; also [lock readback] (0 = off)
jnx_fixed_seed = 0           # every srand seeded with this + its caller (0 = the game's own clock seeds)
jnx_seed_log = false         # [seed] lines and the [dt census] every 10 s (on by itself with jnx_fixed_seed)
jnx_kept_target_ms = 250     # an unused render target kept this long (250 = as before; 60000 keeps the scene cuts' depth target)
jnx_exposure_readback_lag = 0     # exposure lock answered with the value of this many locks before, no drain/GPU wait (0 = the synchronous read)
jnx_exposure_readback_compare = false  # measurement: still synchronous, the lagged value compared ([exposure lag])
jnx_core_census = false       # rex_profile.log: per thread, share of time on each core and migrations a second; the biggest memory regions once
jnx_timer_census = false      # [timer census] every 10 s: the game's timed waits (sub_82658B88) by caller and timer
jnx_timer_own_floor = true    # beta1: a timed wait ends at most 1/rate after the thread's own last mark (never longer than before)

# ---- big9 (2026-12-25) ----
jnx_mix_silent = 0            # voice DSP skipped when silent at a fixed point (bit-exact): 0 off, 1 on, 2 verify
jnx_overlay_combo = false      # L3 + R3 held 0.3 s shows/hides the profiler window (hidden from the game)
jnx_overlay_log = false       # overlay.log a line a second even while hidden
banjo_show_profiler = false   # the profiler window (off: the owner asked for no overlay until further notice)
jnx_mix_zero_gain = 0         # big9e: mixer bus adds with gain 0 skipped: 0 off, 1 on, 2 verify (counts the changed words)
jnx_tick_min_sleep_ms = 0     # big9e: FE/Input tick wait sleeps at least this many ms a step (at most half its period); 0 off
banjo_deko3d_command_stage_poll_us = 200  # renut stage: looks for work every this many us (the default)
jnx_frame_log = false         # big9f: one line per main-loop iteration to logs/rex/frame_log.txt (steps, CPU, call counts)

# Every controller drives player 1 (the profile) when true: no "sign in with a gamer profile" notice from a pad numbered 2, but no local multiplayer.
input_single_player = false
# A controller that has been player 2-4 never takes player 1 (the profile) when player 1's controller sleeps.
input_keep_player_one = true
)JNXTOML";
