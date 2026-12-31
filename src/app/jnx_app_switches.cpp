// JabulaniNX (2026-12-19, NRO big5): the application's own switches on the Switch.
//
// jnx_gpu_boost: the official handheld GPU profile (GPU 460.8 MHz with the memory at 1331.2 MHz, configuration
// 0x92220008, the one commercial games use) through the SDK's switch_apm.cpp, which reads the real clocks, checks the
// memory clock did not move (else reverts) and asks nothing when docked. The base's renut_app.h does this with
// banjo_gpu_boost; this app has its own entry (jabulani_app.h), so the request was never made and log 059 showed the
// GPU at 307.2 MHz in handheld.
//
// NRO big5 final (2026-12-21): log 062's run showed the apm path accepted by the system and both configurations
// "discarded" (the clocks never moved in 1.5 s, not even the memory of 0x92220007), then reverted: something sets
// the clocks back (sys-clk, or the system at that point of the boot). So after the apm try a thread of this file holds
// the GPU itself: once a second, handheld only (apm's performance mode Normal), when clkrst reads the GPU below
// 460.8 MHz it sets it to 460.8 MHz through clkrst (sys-clk's way; nfsmw-nx's note: apm returns before the clocks
// change and pcv puts its own clocks back, so a single request does not hold). The memory clock is never touched.
// Each change and the clock read after it go to stderr (rex_stderr.log), the first ones and then a count each minute.
//
// switch_read_fault_census: the SDK's emulated-read census (exception_handler_switch.cpp), a title cvar read by name
// in switch_perf.cpp; defined here, off: true in the toml for one diagnostic run.
//
// jnx_analisis: the measurements (sampling CPU profiler, slow-frame reports, the GPU profile with its per-shader split,
// info-level log). Off for play: the profiler pauses every thread every 2 ms and writes ~1.2 MB a minute to the SD,
// which competes with the game's own reads (nfsmw-nx issue 18). On: all of them, as the measurement NROs had them.
// The stack sampler stays on its own flag file (logs/rex/perfil_pilas.flag, sdk/src/ui/switch_perf.cpp).
#include "jnx_app_switches.h"

#include <rex/cvar.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <cstdio>
#include <cstdlib>
#include <thread>

#if defined(__SWITCH__)
#include <switch.h>
#include <sys/stat.h>
#endif

REXCVAR_DEFINE_BOOL(jnx_gpu_boost, true, "JabulaniNX",
                    "Handheld: the GPU set to 460.8 MHz at boot, and again after a resume or a change of mode if the "
                    "system put it lower (clkrst). Nothing when sys-clk has a profile for this title (or "
                    "that cannot be known) or docked. false: the GPU untouched")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_INT32(jnx_cpu_mhz, 1224, "JabulaniNX",
                     "CPU clock for the game, handheld and docked: 1020, 1122, 1224, 1428, 1581 or 1785 MHz, set at boot "
                     "and again after a resume or a change of mode if the system moved it (clkrst); the original is put "
                     "back on a clean exit. 0 never touches it. Nothing when sys-clk has a profile for this title (it owns "
                     "the clocks) or when that cannot be known")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// Beta 2 (2026-12-30, the owner's request): the memory at 1600 MHz in handheld, through the console's own apm profile
// 0x92220007 (CPU 1020 / GPU 460.8 / memory 1600), as brazuca-nx's wc14_handheld_ram_1600 (sdk/src/ui/switch_apm.cpp,
// GPL-3.0; the profile IDs and the "ask it for the handheld mode even when docked" idea are taken from there).
REXCVAR_DEFINE_INT32(jnx_ram_mhz, 0, "JabulaniNX",
                     "Handheld memory clock: 0 never touches it (default); 1600 asks apm for 0x92220007 (memory 1600, "
                     "GPU 460.8 too, CPU 1020), 1331 for 0x92220008 (memory 1331.2, GPU 460.8). Nothing when sys-clk runs "
                     "or that cannot be known; the previous profile is put back on exit")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_BOOL(jnx_analisis, false, "JabulaniNX",
                    "Measurements on (CPU profiler, slow-frame reports, GPU profile every 10 s, info log). false: "
                    "play, warn-level log and no measurements")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// NRO big7 (2026-12-22): jnx_metricas_ligeras, the real frame rate. With jnx_analisis false: the info log only, so the
// reports that cost little come out every 10-30 s (renut's frame count and frame pacing, [frame times], the audio
// client's mixer turns with their percentiles, [audio queue], rex_profile.log's clocks and audio gaps), and none of
// the measurements that take CPU: no stack sampler (banjo_cpu_profiler, a thread at 0x1E every 2 ms: the unnamed "?"
// at ~9 % of a core in big6's rex_profile.log), no slow-frame profile, no GPU profile or per-shader split.
REXCVAR_DEFINE_BOOL(jnx_metricas_ligeras, false, "JabulaniNX",
                    "With jnx_analisis false: info log and the cheap counters (fps, frame pacing, audio mixer turns, "
                    "queue, clocks) every 10-30 s; no CPU profiler, slow-frame or GPU profile")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// Log cap (2026-12-30): read by name in the SDK's switch_perf.cpp (RexSwitchLogStartOk), as switch_read_fault_census.
REXCVAR_DEFINE_INT32(switch_log_cap_mb, 16, "JabulaniNX",
                     "banjo_profiler.log and slow_frames.log: at start, one at or over this many MB becomes <name>.old "
                     "(only if there is no .old yet; otherwise the run writes none). 0: no cap")
    .range(0, 4096)
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REXCVAR_DEFINE_BOOL(switch_read_fault_census, false, "JabulaniNX",
                    "Diagnostic: the SDK's census of emulated guest reads in the CPU profile (needs jnx_analisis)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);


namespace jnx::app {
namespace {
#if defined(__SWITCH__)
std::thread g_apm_thread;
constexpr u32 kGpuHz = 460800000u;
constexpr u32 kMarginHz = 2000000u;

bool Handheld() {
  ApmPerformanceMode mode = ApmPerformanceMode_Invalid;
  return R_SUCCEEDED(apmGetPerformanceMode(&mode)) && mode == ApmPerformanceMode_Normal;
}

// NRO big6 (2026-12-22, after the console's pcv fatal 2011-0102 during a big5 final run: one owner of the clocks).
// big5 final held the GPU (a clkrst session open for the whole run, a read every second and a set whenever it read
// below 460.8 MHz; the hang's run set it twice, so something else had put it back to 307.2 in between) after the SDK's
// apm probe (0x92220008, 0x92220007, back to 0x00020003: it never moved a clock on this console, and 0x92220007 asks
// for the memory at 1600 MHz). Another port saw the same pcv fatal while re-setting clocks beside sys-clk, and it
// stopped once sys-clk alone owned them. So now:
//  - sys-clk running (program 00FF0000636C6BFF, looked up through pm:dmnt), or its state unknown: nothing at all; sys-clk owns the clocks
//    (its profile for this title sets the GPU, e.g. 460.8 MHz in handheld).
//    0.9.9: only when its config.ini has a section for this title. Without one sys-clk sets no clock: it
//    only puts the system's own back when the title, the mode or the charger changes (its ClockManager::Tick), so the
//    game asks a few seconds after that.
//  - otherwise, handheld only: one read and, if below 460.8 MHz, one set through clkrst; the session is closed right
//    after. 0.9.9: the system puts its own clocks back when the console wakes and when it goes in or out of the dock,
//    so after those two events (never on a timer) the same read, and one set if the clock is not ours.
//  - no apm probe any more, and nothing on exit.
// jnx_gpu_boost = false: no clock service is opened at all.
constexpr u64 kSysClkProgramId = 0x00FF0000636C6BFFull;

// sys-clk's process: running, not running, or unknown (pm:dmnt not available, or an answer other than "no such
// process"). Unknown is treated as running: nothing is written, so the clocks never have two owners.
enum class SysClk { kRunning, kNotRunning, kUnknown };
SysClk SysClkState() {
  if (R_FAILED(pmdmntInitialize())) return SysClk::kUnknown;
  u64 pid = 0;
  const Result rc = pmdmntGetProcessId(&pid, kSysClkProgramId);
  pmdmntExit();
  if (R_SUCCEEDED(rc)) return pid != 0 ? SysClk::kRunning : SysClk::kUnknown;
  // pm's "process not found" (module 15, description 1): sys-clk is not running
  return (R_MODULE(rc) == 15 && R_DESCRIPTION(rc) == 1) ? SysClk::kNotRunning : SysClk::kUnknown;
}
// Whether sys-clk has a section for the running title: it owns the GPU then. True too when that cannot be known (no
// sdmc:/config/sys-clk: another program of the same id, with its own folder).
bool SysClkHasProfile() {
  u64 title = 0;
  if (R_FAILED(svcGetInfo(&title, InfoType_ProgramId, CUR_PROCESS_HANDLE, 0)) || title == 0) return true;
  std::FILE* f = std::fopen("sdmc:/config/sys-clk/config.ini", "r");
  if (!f) {
    struct stat st{};
    return stat("sdmc:/config/sys-clk", &st) != 0;  // the folder without a config.ini: no profiles
  }
  bool found = false;
  char line[256];
  while (!found && std::fgets(line, sizeof(line), f)) {
    const char* p = line;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p == '[') found = std::strtoull(p + 1, nullptr, 16) == title;
  }
  found = found || std::ferror(f);
  std::fclose(f);
  return found;
}
const char* SysClkWhy(SysClk s) {
  return s == SysClk::kRunning ? "sys-clk is running: its per-title profile (0570832665B3E000) owns the clocks"
                               : "whether sys-clk runs could not be known";
}

// jnx_cpu_mhz (NRO big6, the owner's request; 0.9.9: 1224 by default, the owner's choice for the release): one clkrst
// session, a read, one set if needed, a read to verify, the session closed; the rate found first is put back on a clean
// exit (StopGpuBoost). Only rates of the console's own table are accepted.
std::atomic<u32> g_cpu_original_hz{0};

bool CpuRateOk(int mhz) {
  return mhz == 1020 || mhz == 1122 || mhz == 1224 || mhz == 1428 || mhz == 1581 || mhz == 1785;
}

// One read, and one set when the rate is not the wanted one (a GPU already faster is left alone). clkrst is open.
void SetRate(PcvModuleId module, const char* name, u32 want, bool keep_faster, const char* when) {
  ClkrstSession session{};
  if (R_FAILED(clkrstOpenSession(&session, module, 3))) {
    std::fprintf(stderr, "[jnx %s] no clkrst session: left to the system\n", name);
    return;
  }
  u32 hz = 0;
  if (R_FAILED(clkrstGetClockRate(&session, &hz)) || hz == 0) {
    std::fprintf(stderr, "[jnx %s] %s: the clock could not be read: nothing set\n", name, when);
  } else if ((hz + kMarginHz >= want && hz <= want + kMarginHz) || (keep_faster && hz > want)) {
    std::fprintf(stderr, "[jnx %s] %s: already at %.1f MHz: nothing set\n", name, when, double(hz) / 1e6);
  } else {
    const bool ok = R_SUCCEEDED(clkrstSetClockRate(&session, want));
    u32 after = 0;
    clkrstGetClockRate(&session, &after);
    u32 none = 0;
    if (ok && module == PcvModuleId_CpuBus) g_cpu_original_hz.compare_exchange_strong(none, hz);  // the first one found
    std::fprintf(stderr, "[jnx %s] %s: was %.1f MHz, set to %.1f (%s), now %.1f MHz\n", name, when, double(hz) / 1e6,
                 double(want) / 1e6, ok ? "accepted" : "REFUSED", double(after) / 1e6);
  }
  clkrstCloseSession(&session);
}

void RestoreCpu() {
  const u32 hz = g_cpu_original_hz.exchange(0);
  if (hz == 0 || R_FAILED(clkrstInitialize())) return;
  ClkrstSession cpu{};
  if (R_SUCCEEDED(clkrstOpenSession(&cpu, PcvModuleId_CpuBus, 3))) {
    const bool ok = R_SUCCEEDED(clkrstSetClockRate(&cpu, hz));
    std::fprintf(stderr, "[jnx cpu] CPU put back to %.1f MHz (%s)\n", double(hz) / 1e6, ok ? "accepted" : "REFUSED");
    clkrstCloseSession(&cpu);
  }
  clkrstExit();
}

// jnx_ram_mhz. apm keeps one profile per mode, so the handheld one is asked for whatever the current mode is (it changes
// nothing while docked, where the memory already runs at 1600). One request at boot; after a resume or a change of mode,
// one read of the memory and a new request only if it moved off the target in handheld. No polling; never anything in the
// dock. The handheld profile in place before is put back on a clean exit (libnx's appletExit restores it too). apm is
// opened by libnx only for an application (forwarder); as an applet the request fails and is only logged.
constexpr u32 kEmcMarginHz = 2000000u;
std::atomic<u32> g_ram_config{0};          // the profile asked for (0: jnx_ram_mhz off or not applied)
std::atomic<u32> g_ram_target_hz{0};
std::atomic<u32> g_ram_original_config{0};
std::atomic<bool> g_ram_has_original{false};

bool ReadEmc(u32& hz) {
  hz = 0;
  if (R_FAILED(clkrstInitialize())) return false;
  ClkrstSession ses{};
  bool ok = false;
  if (R_SUCCEEDED(clkrstOpenSession(&ses, PcvModuleId_EMC, 3))) {
    ok = R_SUCCEEDED(clkrstGetClockRate(&ses, &hz)) && hz != 0;
    clkrstCloseSession(&ses);
  }
  clkrstExit();
  return ok;
}

// Reads the memory clock for up to 1.5 s (the raise takes 0.25-1 s) and returns the last value read.
u32 WaitEmc(u32 target_hz) {
  u32 hz = 0;
  for (int i = 0; i < 6; ++i) {
    svcSleepThread(250000000ll);
    if (ReadEmc(hz) && (hz + kEmcMarginHz >= target_hz && hz <= target_hz + kEmcMarginHz)) break;
  }
  return hz;
}

void RequestRam(const char* why) {
  const u32 config = g_ram_config.load();
  if (config == 0) return;
  const Result rc = apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, config);
  if (!Handheld()) {
    std::fprintf(stderr, "[jnx ram] %s: docked; profile 0x%08X asked for the handheld mode -> 0x%X (the dock's own clocks "
                 "are not touched)\n", why, unsigned(config), unsigned(rc));
    return;
  }
  const u32 got = R_SUCCEEDED(rc) ? WaitEmc(g_ram_target_hz.load()) : 0u;
  std::fprintf(stderr, "[jnx ram] %s: asked 0x%08X (memory %.1f MHz, GPU 460.8, CPU 1020) -> 0x%X; memory now %.1f MHz\n",
               why, unsigned(config), double(g_ram_target_hz.load()) / 1e6, unsigned(rc), double(got) / 1e6);
}

bool SetRamOnce(SysClk sysclk) {
  const int mhz = REXCVAR_GET(jnx_ram_mhz);
  if (mhz == 0) return false;
  if (mhz != 1600 && mhz != 1331) {
    std::fprintf(stderr, "[jnx ram] jnx_ram_mhz = %d refused (0, 1331 or 1600): memory left as it is\n", mhz);
    return false;
  }
  if (sysclk != SysClk::kNotRunning) {
    std::fprintf(stderr, "[jnx ram] jnx_ram_mhz = %d not applied: %s; set the memory in sys-clk's config instead\n", mhz,
                 SysClkWhy(sysclk));
    return false;
  }
  u32 emc0 = 0;
  if (!ReadEmc(emc0)) {
    std::fprintf(stderr, "[jnx ram] the memory clock cannot be read (0 or no clkrst: an emulator?): nothing asked\n");
    return false;
  }
  u32 original = 0;
  if (R_SUCCEEDED(apmGetPerformanceConfiguration(ApmPerformanceMode_Normal, &original))) {
    g_ram_original_config.store(original);
    g_ram_has_original.store(true);
  }
  g_ram_target_hz.store(mhz == 1600 ? 1600000000u : 1331200000u);
  g_ram_config.store(mhz == 1600 ? 0x92220007u : 0x92220008u);
  std::fprintf(stderr, "[jnx ram] start: handheld profile 0x%08X, memory %.1f MHz\n", unsigned(original),
               double(emc0) / 1e6);
  RequestRam("boot");
  return true;
}

// After a resume or a change of mode (the applet hook only wakes this thread; the hook itself never waits).
std::thread g_ram_thread;
std::mutex g_ram_mutex;
std::condition_variable g_ram_cv;
bool g_ram_event = false;
bool g_ram_stop = false;
AppletHookCookie g_ram_hook{};
bool g_ram_hooked = false;

void RamHook(AppletHookType hook, void*) {
  if (hook != AppletHookType_OnResume && hook != AppletHookType_OnOperationMode) return;
  if (g_ram_config.load() == 0) return;  // jnx_ram_mhz off or not applied: the hook does nothing
  {
    std::lock_guard<std::mutex> lock(g_ram_mutex);
    g_ram_event = true;
  }
  g_ram_cv.notify_one();
}

void RamWatch() {
  std::unique_lock<std::mutex> lock(g_ram_mutex);
  for (;;) {
    g_ram_cv.wait(lock, [] { return g_ram_event || g_ram_stop; });
    if (g_ram_stop) return;
    g_ram_event = false;
    lock.unlock();
    svcSleepThread(1000000000ll);  // let the system settle its own clocks for the new mode first
    if (Handheld()) {
      u32 hz = 0;
      const u32 target = g_ram_target_hz.load();
      if (ReadEmc(hz) && hz + kEmcMarginHz < target) {
        RequestRam("after a resume or mode change, the memory was below the target");
      } else {
        std::fprintf(stderr, "[jnx ram] after a resume or mode change: memory %.1f MHz, nothing asked\n", double(hz) / 1e6);
      }
    }
    lock.lock();
  }
}

void RestoreRam() {
  if (g_ram_hooked) {
    appletUnhook(&g_ram_hook);
    g_ram_hooked = false;
  }
  if (g_ram_thread.joinable()) {
    {
      std::lock_guard<std::mutex> lock(g_ram_mutex);
      g_ram_stop = true;
    }
    g_ram_cv.notify_one();
    g_ram_thread.join();
  }
  if (g_ram_config.exchange(0) == 0 || !g_ram_has_original.load()) return;
  const u32 original = g_ram_original_config.load();
  const Result rc = apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, original);
  std::fprintf(stderr, "[jnx ram] handheld profile put back to 0x%08X -> 0x%X\n", unsigned(original), unsigned(rc));
}

std::atomic<bool> g_gpu_by_ram{false};  // jnx_ram_mhz's apm profile already sets the GPU to 460.8 MHz

// The CPU, then the GPU (handheld only). Each time it asks again who owns the clocks.
void SetCpuGpu(const char* when) {
  const int mhz = REXCVAR_GET(jnx_cpu_mhz);
  const bool cpu = CpuRateOk(mhz);
  if (mhz != 0 && !cpu) {
    std::fprintf(stderr, "[jnx cpu] jnx_cpu_mhz = %d refused (1020, 1122, 1224, 1428, 1581 or 1785): left as it is\n", mhz);
  }
  const bool gpu = REXCVAR_GET(jnx_gpu_boost) && !g_gpu_by_ram.load() && Handheld();
  if (!cpu && !gpu) return;
  const SysClk sysclk = SysClkState();
  if (sysclk == SysClk::kUnknown || (sysclk == SysClk::kRunning && SysClkHasProfile())) {
    std::fprintf(stderr, "[jnx clocks] %s: %s (nothing set)\n", when, SysClkWhy(sysclk));
    return;
  }
  if (R_FAILED(clkrstInitialize())) {
    std::fprintf(stderr, "[jnx clocks] %s: clkrst not available: left to the system\n", when);
    return;
  }
  if (cpu) SetRate(PcvModuleId_CpuBus, "cpu", u32(mhz) * 1000000u, false, when);
  if (gpu) SetRate(PcvModuleId_GPU, "gpu", kGpuHz, true, when);
  clkrstExit();
}

// After a resume or a change of mode: the applet hook only wakes this thread, which waits 3 s for the system (and an
// idle sys-clk, polled every 0.3 s) to have put its own clocks, then asks once.
std::mutex g_clock_mutex;
std::condition_variable g_clock_cv;
bool g_clock_event = false;
bool g_clock_stop = false;
AppletHookCookie g_clock_hook{};
bool g_clock_hooked = false;

void ClockHook(AppletHookType hook, void*) {
  if (hook != AppletHookType_OnResume && hook != AppletHookType_OnOperationMode) return;
  {
    std::lock_guard<std::mutex> lock(g_clock_mutex);
    g_clock_event = true;
  }
  g_clock_cv.notify_one();
}

void ClockThread() {
  const SysClk sysclk = SysClkState();
  // The memory first: its apm profile sets the CPU to 1020 and the GPU to 460.8, so jnx_cpu_mhz goes after it.
  if (SetRamOnce(sysclk)) {
    g_gpu_by_ram.store(true);
    g_ram_thread = std::thread(RamWatch);
  }
  const char* when = "boot";
  std::unique_lock<std::mutex> lock(g_clock_mutex);
  bool wait = sysclk == SysClk::kRunning;  // past sys-clk's reset for a new title
  for (;;) {
    if (wait && g_clock_cv.wait_for(lock, std::chrono::seconds(3), [] { return g_clock_stop; })) return;
    g_clock_event = false;
    lock.unlock();
    SetCpuGpu(when);
    lock.lock();
    g_clock_cv.wait(lock, [] { return g_clock_event || g_clock_stop; });
    if (g_clock_stop) return;
    when = "after a resume or a change of mode";
    wait = true;
  }
}
#endif
}  // namespace

void ApplyAnalysisSwitch() {
  // The renderer's boost mode while a draw waits for a shader: at its end the system puts its own clocks back, and ours
  // would be lost for the rest of the run.
  if (REXCVAR_GET(jnx_cpu_mhz) != 0 || REXCVAR_GET(jnx_gpu_boost))
    rex::cvar::SetFlagByName("banjo_deko3d_compile_wait_boost", "false");
  if (!REXCVAR_GET(jnx_analisis)) {
    if (REXCVAR_GET(jnx_metricas_ligeras)) rex::cvar::SetFlagByName("log_level", "info");
    return;
  }
  rex::cvar::SetFlagByName("log_level", "info");
  rex::cvar::SetFlagByName("banjo_cpu_profiler", "true");
  rex::cvar::SetFlagByName("banjo_slow_frame_profile_ms", "50");
  rex::cvar::SetFlagByName("renut_gpu_profile", "10.0");
  rex::cvar::SetFlagByName("banjo_renut_diag_gpu_shaders", "true");
  // big7: the content hashes by call site and the marked deltas' census (MarkedDelta's chunks compared and taken)
  rex::cvar::SetFlagByName("banjo_renut_hash_census", "true"); rex::cvar::SetFlagByName("renut_kick_timing", "true");
  rex::cvar::SetFlagByName("ssasr_renut_host50_census", "true");
}

void StartGpuBoost() {
#if defined(__SWITCH__)
  if (!REXCVAR_GET(jnx_gpu_boost) && REXCVAR_GET(jnx_cpu_mhz) == 0 && REXCVAR_GET(jnx_ram_mhz) == 0) return;
  // The memory's hook is put on the main thread (libnx's hook list is walked by appletMainLoop on this thread).
  if (REXCVAR_GET(jnx_ram_mhz) != 0) {
    appletHook(&g_ram_hook, RamHook, nullptr);
    g_ram_hooked = true;
  }
  appletHook(&g_clock_hook, ClockHook, nullptr);
  g_clock_hooked = true;
  // On a thread of its own, so the boot never waits on the services.
  g_apm_thread = std::thread(ClockThread);
#endif
}

void StopGpuBoost() {
#if defined(__SWITCH__)
  if (g_clock_hooked) {
    appletUnhook(&g_clock_hook);
    g_clock_hooked = false;
  }
  {
    std::lock_guard<std::mutex> lock(g_clock_mutex);
    g_clock_stop = true;
  }
  g_clock_cv.notify_one();
  if (g_apm_thread.joinable()) g_apm_thread.join();
  RestoreRam();  // only if jnx_ram_mhz asked apm for a profile
  RestoreCpu();  // only if jnx_cpu_mhz set the CPU (the GPU is never put back: the system's own value returns)
#endif
}

}  // namespace jnx::app
