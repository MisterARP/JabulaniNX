// JabulaniNX (2026-12-18, the owner: "the videos stutter too"): the timing of the game's VP6 videos, a log only.
//
// The game's VP6 decoder (EA's VideoDecoder_Vp6, jobified) hands each decoded frame on through its two TransferData
// methods, virtual (their names are in the decoder's allocation tags at 0x82477E74 and 0x82477E98: sub_82EA0780 and
// sub_82EA08C8). Each call here is timed, and so is the gap since the last: a 720p30 video hands a frame every
// 33.3 ms, so gaps over 40 ms are frames late (the decoder or the reads behind). The behaviour is the game's own.
// jnx_video_timing = false: no timing. A line [video] every 10 s while a video plays, and one when it stops.
#include "fifadll_pch.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(jnx_video_timing, true, "JabulaniNX",
                    "Log the VP6 videos' frame handoffs (the decoder's TransferData): how many, how long each took, "
                    "and the gaps over 40 ms (late frames), every 10 s while one plays. A log only");

DECLARE_REX_FUNC(__imp__sub_82EA0780);
DECLARE_REX_FUNC(__imp__sub_82EA08C8);

namespace {
using clock = std::chrono::steady_clock;
std::mutex g_mutex;
clock::time_point g_last{}, g_report{};
uint64_t g_calls = 0, g_late = 0;
double g_busy_ms = 0, g_max_ms = 0, g_max_gap_ms = 0, g_gap_ms = 0;

void Flush(const char* why) {
  if (!g_calls) return;
  REXLOG_INFO("[video] {}: {} frame handoffs ({:.1f} a second), {:.2f} ms each (max {:.2f}); gaps over 40 ms {}, "
              "the longest {:.1f} ms",
              why, g_calls, g_gap_ms > 0 ? g_calls * 1000.0 / g_gap_ms : 0.0, g_busy_ms / g_calls, g_max_ms, g_late,
              g_max_gap_ms);
  g_calls = g_late = 0;
  g_busy_ms = g_max_ms = g_max_gap_ms = g_gap_ms = 0;
}

template <PPCFunc* Original>
void Timed(PPCContext& ctx, uint8_t* base) {
  if (!REXCVAR_GET(jnx_video_timing)) {
    rex::ppc::CallGuest(Original, ctx, base);
    return;
  }
  const auto t0 = clock::now();
  rex::ppc::CallGuest(Original, ctx, base);
  const auto t1 = clock::now();
  std::lock_guard lock(g_mutex);
  if (g_last != clock::time_point{}) {
    const double gap = std::chrono::duration<double, std::milli>(t0 - g_last).count();
    if (gap > 2000.0) {  // a new video
      Flush("video ended");
      g_report = t0;
    } else {
      g_gap_ms += gap;
      g_late += gap > 40.0;
      g_max_gap_ms = std::max(g_max_gap_ms, gap);
    }
  } else {
    g_report = t0;
  }
  g_last = t0;
  const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
  g_busy_ms += ms;
  g_max_ms = std::max(g_max_ms, ms);
  ++g_calls;
  if (t0 - g_report >= std::chrono::seconds(10)) {
    Flush("10 s");
    g_report = t0;
  }
}
}  // namespace

extern "C" REX_FUNC(sub_82EA0780) { Timed<&__imp__sub_82EA0780>(ctx, base); }
extern "C" REX_FUNC(sub_82EA08C8) { Timed<&__imp__sub_82EA08C8>(ctx, base); }
