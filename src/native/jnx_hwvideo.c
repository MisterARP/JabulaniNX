// JabulaniNX (2026-12-18): the movie decoders of jnx_video.cpp, on devkitPro's FFmpeg (7.1, its nvtegra hardware
// acceleration: the Tegra X1's NVDEC for HEVC and H.264, the VIC for the copy out of its surfaces).
//
// The SDK builds its own FFmpeg (4.4, for XMA): two FFmpeg versions cannot share one link. So this file and the
// devkitPro libraries it needs are linked into one relocatable object, and every symbol but jnxv_* is made local
// (cmake/JabulaniVideo.cmake: ld -r, then objcopy --keep-global-symbol). It only uses C and libnx.
//
// Three decoders behind one interface: HEVC or H.264 on NVDEC (the re-encoded .jnxv movies), and VP6 in software
// (the game's own frames). A decoded frame is handed out as YUV 4:2:0 planes (U and V apart).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/log.h>

#include "jnx_hwvideo.h"

struct jnxv_decoder {
  AVCodecContext* codec;
  AVBufferRef* device;
  AVPacket* packet;
  AVFrame* frame;     // the decoder's (a hardware surface with NVDEC)
  AVFrame* sw;        // the copy out of it
  uint8_t* nv12_planes[2];  // U and V split from an NV12 copy
  int nv12_size;
  int hw;
  char error[160];
};

static enum AVPixelFormat pick_nvtegra(AVCodecContext* ctx, const enum AVPixelFormat* fmts) {
  (void)ctx;
  for (const enum AVPixelFormat* p = fmts; *p != AV_PIX_FMT_NONE; ++p)
    if (*p == AV_PIX_FMT_NVTEGRA) return *p;
  return AV_PIX_FMT_NONE;  // no software fallback: a HEVC decode on the A57 cannot keep up
}

static void set_error(jnxv_decoder* d, const char* what, int err) {
  char buf[96];
  av_strerror(err, buf, sizeof(buf));
  snprintf(d->error, sizeof(d->error), "%s: %s (%d)", what, buf, err);
}

jnxv_decoder* jnxv_open(int codec_kind, int width, int height, char* error, int error_size) {
  av_log_set_level(AV_LOG_ERROR);
  jnxv_decoder* d = (jnxv_decoder*)calloc(1, sizeof(*d));
  if (!d) return NULL;
  enum AVCodecID id = codec_kind == JNXV_HEVC ? AV_CODEC_ID_HEVC
                      : codec_kind == JNXV_H264 ? AV_CODEC_ID_H264
                                                : AV_CODEC_ID_VP6;
  d->hw = codec_kind != JNXV_VP6;
  int err = 0;
  const AVCodec* c = avcodec_find_decoder(id);
  if (!c) {
    snprintf(d->error, sizeof(d->error), "no decoder for codec %d", (int)id);
    goto fail;
  }
  d->codec = avcodec_alloc_context3(c);
  d->packet = av_packet_alloc();
  d->frame = av_frame_alloc();
  d->sw = av_frame_alloc();
  if (!d->codec || !d->packet || !d->frame || !d->sw) {
    snprintf(d->error, sizeof(d->error), "out of memory");
    goto fail;
  }
  d->codec->width = width;
  d->codec->height = height;
  d->codec->thread_count = 1;
  if (d->hw) {
    err = av_hwdevice_ctx_create(&d->device, AV_HWDEVICE_TYPE_NVTEGRA, NULL, NULL, 0);
    if (err < 0) {
      set_error(d, "NVDEC device", err);
      goto fail;
    }
    d->codec->hw_device_ctx = av_buffer_ref(d->device);
    d->codec->get_format = pick_nvtegra;
  }
  err = avcodec_open2(d->codec, c, NULL);
  if (err < 0) {
    set_error(d, "open", err);
    goto fail;
  }
  return d;
fail:
  if (error && error_size > 0) snprintf(error, (size_t)error_size, "%s", d->error);
  jnxv_close(d);
  return NULL;
}

void jnxv_close(jnxv_decoder* d) {
  if (!d) return;
  av_frame_free(&d->sw);
  av_frame_free(&d->frame);
  av_packet_free(&d->packet);
  avcodec_free_context(&d->codec);
  av_buffer_unref(&d->device);
  free(d->nv12_planes[0]);
  free(d);
}

const char* jnxv_error(const jnxv_decoder* d) { return d ? d->error : "no decoder"; }

// One access unit in, its picture out. 1: a picture in *out; 0: none yet (the decoder holds frames back); <0: error.
int jnxv_decode(jnxv_decoder* d, const uint8_t* data, int size, jnxv_picture* out) {
  int err = av_new_packet(d->packet, size);
  if (err < 0) {
    set_error(d, "packet", err);
    return err;
  }
  memcpy(d->packet->data, data, (size_t)size);
  err = avcodec_send_packet(d->codec, d->packet);
  av_packet_unref(d->packet);
  if (err < 0 && err != AVERROR(EAGAIN)) {
    set_error(d, "send", err);
    return err;
  }
  av_frame_unref(d->frame);
  err = avcodec_receive_frame(d->codec, d->frame);
  if (err == AVERROR(EAGAIN)) return 0;
  if (err < 0) {
    set_error(d, "receive", err);
    return err;
  }
  const AVFrame* pic = d->frame;
  if (d->hw) {
    av_frame_unref(d->sw);
    d->sw->format = AV_PIX_FMT_YUV420P;
    err = av_hwframe_transfer_data(d->sw, d->frame, 0);
    if (err < 0) {  // the VIC may give NV12 only
      av_frame_unref(d->sw);
      d->sw->format = AV_PIX_FMT_NV12;
      err = av_hwframe_transfer_data(d->sw, d->frame, 0);
    }
    if (err < 0) {
      set_error(d, "copy out of the NVDEC surface", err);
      return err;
    }
    pic = d->sw;
  }
  out->width = pic->width;
  out->height = pic->height;
  out->plane[0] = pic->data[0];
  out->stride[0] = pic->linesize[0];
  if (pic->format == AV_PIX_FMT_YUV420P) {
    for (int i = 1; i < 3; ++i) {
      out->plane[i] = pic->data[i];
      out->stride[i] = pic->linesize[i];
    }
  } else if (pic->format == AV_PIX_FMT_NV12) {
    const int cw = (pic->width + 1) / 2, ch = (pic->height + 1) / 2;
    if (d->nv12_size < cw * ch) {
      free(d->nv12_planes[0]);
      d->nv12_planes[0] = (uint8_t*)malloc((size_t)cw * ch * 2);
      d->nv12_planes[1] = d->nv12_planes[0] ? d->nv12_planes[0] + (size_t)cw * ch : NULL;
      d->nv12_size = d->nv12_planes[0] ? cw * ch : 0;
      if (!d->nv12_planes[0]) {
        snprintf(d->error, sizeof(d->error), "out of memory (NV12 split)");
        return -1;
      }
    }
    for (int y = 0; y < ch; ++y) {
      const uint8_t* s = pic->data[1] + (ptrdiff_t)y * pic->linesize[1];
      uint8_t* u = d->nv12_planes[0] + (size_t)y * cw;
      uint8_t* v = d->nv12_planes[1] + (size_t)y * cw;
      for (int x = 0; x < cw; ++x) {
        u[x] = s[2 * x];
        v[x] = s[2 * x + 1];
      }
    }
    out->plane[1] = d->nv12_planes[0];
    out->plane[2] = d->nv12_planes[1];
    out->stride[1] = out->stride[2] = cw;
  } else {
    snprintf(d->error, sizeof(d->error), "unexpected picture format %d", pic->format);
    return -1;
  }
  return 1;
}

void jnxv_flush(jnxv_decoder* d) {
  if (d && d->codec) avcodec_flush_buffers(d->codec);
}
