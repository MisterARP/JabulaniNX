// JabulaniNX (2026-12-18, the owner: "the videos are not smooth"; "the safest way"): the game's VP6 movies decoded by
// FFmpeg instead of the game's own VP6 decoder (the recompiled code: 28-35 ms a 720p frame on the console, against the
// 33.3 ms a 29.97 fps movie has, so half its frames late). Only the picture changes: the game still reads its .vp6
// files, demuxes them, plays their audio and times every frame; no file is added or changed.
//
// The game's decoder (reverse engineered from the 9328 build, the decoder object of vtable 0x824780D4):
//   - sub_82EB2ED0(decoder, data, size): a whole frame (the plain decoder); sub_82EB3098(job): one slice of a frame, a
//     job of the jobified decoder (the one the game builds). A job is a frame object of a pool (sub_82EB3158 takes
//     one a frame, sub_82EB66F8): the frame's data at +19304, its size at +19308, the slice's rows at +19296, the
//     movie's decoder at +19336. Both parse the frame header (sub_82EB60D0, which reads the data), then call
//     sub_82EB5B00 on the decoder or the job.
//   - sub_82EB5B00(decoder, rows): decodes macroblock rows +19300 (the rows already done this frame) on, `rows` of
//     them (-1: all), into the frame at +492 (sub_82EBC6D8 a macroblock, sub_82EB97B0 its reconstruction, the 63 % of
//     the video threads), and adds them to +19300. The callers then make +492 the shown frame (+500).
//   - The frame's layout, as the frame query sub_82EB2E18 gives it to the player: width +380, height +384, strides
//     +388 (Y) and +392 (U, V), the planes at frame + +452 / +456 / +460, each picture 48 (Y) / 24 (U, V) rows and
//     columns inside its border.
//   - The files hold one key frame, the first (VP6: bit 7 of its first byte 0). (+264 is the header's offset of the
//     second partition, not the data: log 054 of 2026-12-18, where the first version read it as the data and never
//     saw a key frame.)
//
// The jobified decoder decodes a frame's slices one after the other, but the next frame's slices start before this
// one's end (each depends on the same rows of the frame before). FFmpeg decodes each frame whole at its first slice,
// in the order of the first slices (the frames' order), into that frame's own picture; its other slices only count
// their rows.
//
// Here sub_82EB5B00 writes FFmpeg's picture of the frame into the same rows instead. Checked on each movie first: its
// key frame is decoded by both, and FFmpeg's picture must match the game's (the same size, a mean difference of Y
// under 3 levels, upright or flipped: the orientation is the better of the two). Otherwise, or if FFmpeg cannot open
// or decode it, that movie stays with the game's decoder. An FFmpeg error later in a movie (the game's decoder cannot
// take over before the next key frame) keeps the last picture. jnx_video_ffmpeg = false: the game's decoder always.
#include "fifadll_pch.h"
#include "jnx_store_cards.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}

REXCVAR_DEFINE_BOOL(jnx_video_ffmpeg, true, "JabulaniNX",
                    "The VP6 movies decoded by FFmpeg (each movie checked against the game's decoder on its key "
                    "frame; the game's decoder on any difference or error). false: the game's decoder always")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

DECLARE_REX_FUNC(__imp__sub_82EB2ED0);
DECLARE_REX_FUNC(__imp__sub_82EB3098);
DECLARE_REX_FUNC(__imp__sub_82EB5B00);

namespace {
using Clock = std::chrono::steady_clock;

constexpr uint32_t kWidth = 380, kHeight = 384, kStrideY = 388, kStrideC = 392, kPlaneY = 452, kPlaneU = 456,
                   kPlaneV = 460, kTarget = 492, kRowsDone = 19300, kJobData = 19304, kJobSize = 19308,
                   kJobDecoder = 19336;

// The frame sub_82EB5B00 is decoding on this thread, set by its callers (sub_82EB2ED0, sub_82EB3098).
struct Current {
  bool valid = false;
  uint32_t movie = 0;  // the movie's decoder (the key of g_movies)
  uint32_t data = 0, size = 0;
};
thread_local Current t_current;

struct Movie {
  enum Mode { kNone, kCheck, kFfmpeg, kGame } mode = kNone;
  AVCodecContext* codec = nullptr;
  AVPacket* packet = nullptr;
  AVFrame* frame = nullptr;
  bool have_picture = false;  // frame holds this frame's picture (or the last good one)
  bool flip = false;
  std::vector<uint8_t> key;   // the key frame's bytes, for the check
  uint64_t frames = 0, errors = 0;
  double ms = 0;
  Clock::time_point start{};
};

std::mutex g_mutex;
std::unordered_map<uint32_t, Movie> g_movies;  // by decoder address

bool On() {
  static const bool on = REXCVAR_GET(jnx_video_ffmpeg);
  return on;
}

void Close(Movie& m) {
  if (m.frame) av_frame_free(&m.frame);
  if (m.packet) av_packet_free(&m.packet);
  if (m.codec) avcodec_free_context(&m.codec);
  m.have_picture = false;
}

void Report(uint32_t decoder, const Movie& m, const char* why) {
  if (m.mode != Movie::kFfmpeg || !m.frames) return;
  REXLOG_INFO("[video] decoder {:08X} {}: {} frames decoded by FFmpeg, {:.2f} ms each, {} errors", decoder, why,
              m.frames, m.ms / double(m.frames), m.errors);
}

bool Open(Movie& m) {
  const AVCodec* vp6 = avcodec_find_decoder(AV_CODEC_ID_VP6);
  if (!vp6) return false;
  m.codec = avcodec_alloc_context3(vp6);
  m.packet = av_packet_alloc();
  m.frame = av_frame_alloc();
  if (!m.codec || !m.packet || !m.frame) return false;
  m.codec->thread_count = 1;
  return avcodec_open2(m.codec, vp6, nullptr) == 0;
}

bool Decode(Movie& m, const uint8_t* data, uint32_t size) {
  if (av_new_packet(m.packet, int(size)) < 0) return false;
  std::memcpy(m.packet->data, data, size);
  const int sent = avcodec_send_packet(m.codec, m.packet);
  av_packet_unref(m.packet);
  if (sent < 0) return false;
  if (avcodec_receive_frame(m.codec, m.frame) < 0) return false;
  return m.frame->format == AV_PIX_FMT_YUV420P;
}

struct Planes {
  uint8_t* p[3];
  int stride[3];
  int w, h;
};

Planes Target(uint8_t* base, uint32_t decoder) {
  Planes g{};
  g.w = int(REX_LOAD_U32(decoder + kWidth));
  g.h = int(REX_LOAD_U32(decoder + kHeight));
  g.stride[0] = int(REX_LOAD_U32(decoder + kStrideY));
  g.stride[1] = g.stride[2] = int(REX_LOAD_U32(decoder + kStrideC));
  const uint32_t frame = REX_LOAD_U32(decoder + kTarget);
  g.p[0] = REX_RAW_ADDR(frame + REX_LOAD_U32(decoder + kPlaneY) + uint32_t(g.stride[0] + 1) * 48);
  g.p[1] = REX_RAW_ADDR(frame + REX_LOAD_U32(decoder + kPlaneU) + uint32_t(g.stride[1] + 1) * 24);
  g.p[2] = REX_RAW_ADDR(frame + REX_LOAD_U32(decoder + kPlaneV) + uint32_t(g.stride[2] + 1) * 24);
  return g;
}

bool Sane(const Planes& g) {
  return g.w > 0 && g.h > 0 && g.w <= 4096 && g.h <= 4096 && g.stride[0] >= g.w && g.stride[1] >= g.w / 2;
}

// The mean difference of Y between the game's picture and FFmpeg's (one pixel in 8 each way).
double Difference(const Planes& g, const AVFrame* f, bool flip) {
  uint64_t sum = 0, n = 0;
  for (int y = 0; y < g.h; y += 8) {
    const uint8_t* a = g.p[0] + size_t(y) * g.stride[0];
    const int fy = flip ? g.h - 1 - y : y;
    const uint8_t* b = f->data[0] + ptrdiff_t(fy) * f->linesize[0];
    for (int x = 0; x < g.w; x += 8, ++n) sum += uint32_t(std::abs(int(a[x]) - int(b[x])));
  }
  return n ? double(sum) / double(n) : 1e9;
}

// Luma rows [y0, y1) of FFmpeg's picture into the game's frame, and the chroma rows under them.
void Write(const Planes& g, const AVFrame* f, bool flip, int y0, int y1) {
  y1 = std::min(y1, g.h);
  for (int i = 0; i < 3; ++i) {
    const int w = i ? g.w / 2 : g.w, h = i ? g.h / 2 : g.h;
    const int a = i ? y0 / 2 : y0, b = std::min(i ? (y1 + 1) / 2 : y1, h);
    for (int y = a; y < b; ++y) {
      const int fy = flip ? h - 1 - y : y;
      std::memcpy(g.p[i] + size_t(y) * g.stride[i], f->data[i] + ptrdiff_t(fy) * f->linesize[i], size_t(w));
    }
    if (b > a) jnx::MarkCardsHost(g.p[i] + size_t(a) * g.stride[i], size_t(b - a) * g.stride[i]);
  }
}

}  // namespace

// The frame's data and size, and the movie, for the decode in sub_82EB5B00.
extern "C" REX_FUNC(sub_82EB2ED0) {
  const Current saved = t_current;
  if (On()) t_current = Current{true, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32};
  __imp__sub_82EB2ED0(ctx, base);
  t_current = saved;
}

extern "C" REX_FUNC(sub_82EB3098) {
  const Current saved = t_current;
  if (On()) {
    const uint32_t job = ctx.r3.u32;
    t_current = Current{true, REX_LOAD_U32(job + kJobDecoder), REX_LOAD_U32(job + kJobData), REX_LOAD_U32(job + kJobSize)};
  }
  __imp__sub_82EB3098(ctx, base);
  t_current = saved;
}

extern "C" REX_FUNC(sub_82EB5B00) {
  const uint32_t frame_obj = ctx.r3.u32;  // the decoder (plain) or the job (jobified): the frame's layout and rows
  const int32_t asked = int32_t(ctx.r4.u32);
  const Current cur = t_current;
  if (!On() || !cur.valid || !cur.movie || !cur.data) {
    __imp__sub_82EB5B00(ctx, base);
    return;
  }
  std::unique_lock lock(g_mutex);
  Movie& m = g_movies[cur.movie];
  const uint32_t decoder = cur.movie;
  const uint32_t done = REX_LOAD_U32(frame_obj + kRowsDone);
  const uint8_t* data = REX_RAW_ADDR(cur.data);
  const uint32_t size = cur.size;
  const bool first_rows = done == 0;
  const bool key = first_rows && size > 0 && size < (16u << 20) && (data[0] & 0x80) == 0;

  if (key) {  // a movie starts (or starts again): check FFmpeg on its key frame
    Report(decoder, m, "movie ended");
    Close(m);
    m = Movie{};
    m.mode = Movie::kCheck;
    m.key.assign(data, data + size);
    m.start = Clock::now();
  }

  if (m.mode == Movie::kFfmpeg) {
    const auto t0 = Clock::now();
    const Planes g = Target(base, frame_obj);
    const int mb_rows = (g.h + 15) / 16;
    const int rows = asked < 0 ? mb_rows - int(done) : std::min(asked, mb_rows - int(done));
    if (first_rows) {  // the whole frame, into this frame's own picture
      if (size < (16u << 20) && Decode(m, data, size) && m.frame->width == g.w && m.frame->height == g.h) {
        m.have_picture = true;
      } else if (m.errors++ < 4) {
        REXLOG_WARN("[video] decoder {:08X}: FFmpeg could not decode frame {} ({} bytes): the last picture kept",
                    decoder, m.frames, size);
      }
      ++m.frames;
      if (m.have_picture && Sane(g)) Write(g, m.frame, m.flip, 0, g.h);
    }
    REX_STORE_U32(frame_obj + kRowsDone, done + uint32_t(std::max(rows, 0)));
    m.ms += std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    if (first_rows && m.frames % 300 == 0) Report(decoder, m, "10 s");
    return;
  }

  // The game's decoder: kNone (no key frame seen yet), kGame, or kCheck (the key frame's rows).
  lock.unlock();
  __imp__sub_82EB5B00(ctx, base);
  lock.lock();
  if (m.mode != Movie::kCheck) return;
  const Planes g = Target(base, frame_obj);
  if (int(REX_LOAD_U32(frame_obj + kRowsDone)) * 16 < g.h) return;  // more slices of the key frame to come
  m.mode = Movie::kGame;
  if (!Sane(g)) {
    REXLOG_INFO("[video] decoder {:08X}: frame layout {}x{} (strides {} {}) not understood: the game's decoder", decoder,
                g.w, g.h, g.stride[0], g.stride[1]);
    return;
  }
  if (!Open(m) || !Decode(m, m.key.data(), uint32_t(m.key.size()))) {
    REXLOG_INFO("[video] decoder {:08X}: {}x{}, key frame {} bytes (first {:02X} {:02X} {:02X} {:02X}): FFmpeg could "
                "not decode it: the game's decoder",
                decoder, g.w, g.h, m.key.size(), m.key.size() > 0 ? m.key[0] : 0, m.key.size() > 1 ? m.key[1] : 0,
                m.key.size() > 2 ? m.key[2] : 0, m.key.size() > 3 ? m.key[3] : 0);
    Close(m);
    return;
  }
  if (m.frame->width != g.w || m.frame->height != g.h) {
    REXLOG_INFO("[video] decoder {:08X}: FFmpeg's picture {}x{} against the game's {}x{}: the game's decoder", decoder,
                m.frame->width, m.frame->height, g.w, g.h);
    Close(m);
    return;
  }
  const double up = Difference(g, m.frame, false), down = Difference(g, m.frame, true);
  m.flip = down < up;
  const double best = m.flip ? down : up;
  const bool match = best < 3.0;
  REXLOG_INFO("[video] decoder {:08X}: {}x{} (strides {} {}), key frame {} bytes: FFmpeg's picture {} the game's (mean "
              "difference {:.2f} upright, {:.2f} flipped): {}",
              decoder, g.w, g.h, g.stride[0], g.stride[1], m.key.size(), match ? "matches" : "differs from", up, down,
              match ? "FFmpeg from the next frame" : "the game's decoder");
  if (match) {
    m.mode = Movie::kFfmpeg;
    m.have_picture = true;
    m.frames = 1;
  } else {
    Close(m);
  }
  m.key.clear();
  m.key.shrink_to_fit();
}
