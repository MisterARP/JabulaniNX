// JabulaniNX: the movie decoders (src/native/jnx_hwvideo.c), a C interface over devkitPro's FFmpeg kept apart from the
// SDK's own FFmpeg (cmake/JabulaniVideo.cmake).
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { JNXV_HEVC = 1, JNXV_H264 = 2, JNXV_VP6 = 3 };

typedef struct jnxv_decoder jnxv_decoder;

typedef struct jnxv_picture {
  const uint8_t* plane[3];  // Y, U, V (4:2:0)
  int stride[3];
  int width, height;
} jnxv_picture;

jnxv_decoder* jnxv_open(int codec_kind, int width, int height, char* error, int error_size);
void jnxv_close(jnxv_decoder* d);
const char* jnxv_error(const jnxv_decoder* d);
int jnxv_decode(jnxv_decoder* d, const uint8_t* data, int size, jnxv_picture* out);
void jnxv_flush(jnxv_decoder* d);

#ifdef __cplusplus
}
#endif
