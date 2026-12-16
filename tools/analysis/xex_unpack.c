/* xex_unpack: decrypts and decompresses a retail XEX2 (encryption 1, compression 2 "normal" LZX) into its
 * raw PE image, the bytes the console maps at the load address. For local analysis only: the output is
 * game data and is never committed or distributed.
 *
 * Same steps as ReXGlue's XexModule::ReadImageCompressed (sdk/src/system/xex_module.cpp):
 *   session key = AES-128-CBC-decrypt(retail key, security_info.aes_key)
 *   payload     = AES-128-CBC-decrypt(session key, file after header), zero IV
 *   de-block    = walk blocks {u32 size, sha1[20], chunks {u16 len, bytes}...}
 *   image       = LZX(window_size) of the de-blocked stream
 *
 * Usage: xex_unpack <in.xex> <out.bin>
 * Build (MSYS2 MINGW64), from this folder:
 *   gcc -O2 -I<sdk>/thirdparty/crypto -I<sdk>/thirdparty/libmspack/libmspack/mspack xex_unpack.c \
 *       <sdk>/thirdparty/crypto/rijndael-alg-fst.c <mspack>/lzxd.c <mspack>/system.c -o xex_unpack.exe
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rijndael-alg-fst.h"
#include "mspack.h"
#include "lzx.h"

static const uint8_t kRetailKey[16] = {0x20, 0xB1, 0x85, 0xA5, 0x9D, 0x28, 0xFD, 0xC3,
                                       0x40, 0x58, 0x3F, 0xBB, 0x08, 0x96, 0xBF, 0x91};

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

static void aes_cbc_decrypt(const uint8_t key[16], const uint8_t *in, uint8_t *out, size_t n) {
  u32 rk[4 * (MAXNR + 1)];
  uint8_t iv[16] = {0};
  int nr = rijndaelKeySetupDec(rk, key, 128);
  for (size_t o = 0; o + 16 <= n; o += 16) {
    uint8_t ct[16];
    memcpy(ct, in + o, 16);
    rijndaelDecrypt(rk, nr, ct, out + o);
    for (int i = 0; i < 16; i++) { out[o + i] ^= iv[i]; iv[i] = ct[i]; }
  }
}

/* In-memory mspack_system, as in ReXGlue's lzx.cpp. */
typedef struct { uint8_t *buf; off_t size, off; } memfile;
static struct mspack_file *mopen(struct mspack_system *s, const char *f, int m) { (void)s; (void)f; (void)m; return NULL; }
static void mclose(struct mspack_file *f) { (void)f; }
static int mread(struct mspack_file *f, void *b, int n) {
  memfile *m = (memfile *)f; off_t r = m->size - m->off; if (n > r) n = (int)r;
  memcpy(b, m->buf + m->off, n); m->off += n; return n;
}
static int mwrite(struct mspack_file *f, void *b, int n) {
  memfile *m = (memfile *)f; off_t r = m->size - m->off; if (n > r) n = (int)r;
  memcpy(m->buf + m->off, b, n); m->off += n; return n;
}
static int mseek(struct mspack_file *f, off_t o, int mode) { (void)f; (void)o; (void)mode; return -1; }
static off_t mtell(struct mspack_file *f) { return ((memfile *)f)->off; }
static void mmsg(struct mspack_file *f, const char *fmt, ...) { (void)f; (void)fmt; }
static void *malloc_(struct mspack_system *s, size_t n) { (void)s; return calloc(n, 1); }
static void free_(void *p) { free(p); }
static void copy_(void *s, void *d, size_t n) { memcpy(d, s, n); }

int main(int argc, char **argv) {
  if (argc != 3) { fprintf(stderr, "usage: xex_unpack <in.xex> <out.bin>\n"); return 2; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) { perror(argv[1]); return 1; }
  fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *x = malloc(len);
  if (fread(x, 1, len, f) != (size_t)len) { fprintf(stderr, "read failed\n"); return 1; }
  fclose(f);
  if (memcmp(x, "XEX2", 4)) { fprintf(stderr, "not XEX2\n"); return 1; }

  uint32_t pe_off = be32(x + 8), sec_off = be32(x + 16), nhdr = be32(x + 20);
  uint32_t ffi = 0;
  for (uint32_t i = 0; i < nhdr; i++)
    if (be32(x + 0x18 + i * 8) == 0x000003FF) ffi = be32(x + 0x1C + i * 8);
  if (!ffi) { fprintf(stderr, "no file format info\n"); return 1; }
  uint16_t enc = be16(x + ffi + 4), comp = be16(x + ffi + 6);
  if (enc != 1 || comp != 2) { fprintf(stderr, "unsupported: encryption %u compression %u\n", enc, comp); return 1; }
  uint32_t window = be32(x + ffi + 8);
  uint32_t image_size = be32(x + sec_off + 4);

  uint8_t session[16];
  aes_cbc_decrypt(kRetailKey, x + sec_off + 0x150, session, 16);

  size_t n = (size_t)len - pe_off;
  uint8_t *dec = malloc(n), *packed = malloc(n);
  aes_cbc_decrypt(session, x + pe_off, dec, n & ~(size_t)15);

  /* De-block. The first block's size is in the header; each block starts with the next one's size and hash. */
  uint32_t block = be32(x + ffi + 12);
  const uint8_t *p = dec;
  size_t d = 0;
  while (block) {
    const uint8_t *next = p + block;
    uint32_t next_block = be32(p);
    const uint8_t *q = p + 24;
    for (;;) {
      uint16_t c = be16(q); q += 2;
      if (!c) break;
      memcpy(packed + d, q, c); q += c; d += c;
    }
    p = next;
    block = next_block;
  }

  uint8_t *img = calloc(image_size, 1);
  int bits = 0;
  while ((1u << bits) < window) bits++;
  struct mspack_system sys = {mopen, mclose, mread, mwrite, mseek, mtell, mmsg, malloc_, free_, copy_, NULL};
  memfile src = {packed, (off_t)d, 0}, dst = {img, (off_t)image_size, 0};
  struct lzxd_stream *lz = lzxd_init(&sys, (struct mspack_file *)&src, (struct mspack_file *)&dst, bits, 0, 0x8000,
                                     (off_t)image_size, 0);
  int rc = lz ? lzxd_decompress(lz, (off_t)image_size) : -1;
  if (lz) lzxd_free(lz);
  if (rc) { fprintf(stderr, "LZX failed: %d\n", rc); return 1; }
  if (img[0] != 'M' || img[1] != 'Z') { fprintf(stderr, "no MZ header: wrong key?\n"); return 1; }

  FILE *o = fopen(argv[2], "wb");
  fwrite(img, 1, image_size, o);
  fclose(o);
  printf("%s: %u bytes (window %#x, packed %zu)\n", argv[2], image_size, window, d);
  return 0;
}
