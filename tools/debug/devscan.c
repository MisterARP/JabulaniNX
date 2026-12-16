/* JabulaniNX (2026-12-16): finds the Direct3D device in a running game's guest memory and dumps it.
   The device's call tables (m_SetRenderStateCall and the rest, from +0x40) hold the addresses of Direct3D's render-
   and sampler-state functions, so the window with the most words pointing into Direct3D's code range is the device.
   Guest virtual address = host address - 0x200000000 (the log's "Guest memory arena mapped" line).
     devscan <pid> <out.bin> [lo hi]   lo/hi: Direct3D's code range in hex (default 8270A000 82740000) */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#define VBASE 0x200000000ULL
static unsigned be(const unsigned char *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "devscan <pid> <out.bin> [lo hi]\n"); return 1; }
  DWORD pid = strtoul(argv[1], 0, 0);
  unsigned lo = argc > 4 ? strtoul(argv[3], 0, 16) : 0x8270A000, hi = argc > 4 ? strtoul(argv[4], 0, 16) : 0x82740000;
  HANDLE p = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
  if (!p) { fprintf(stderr, "open failed %lu\n", GetLastError()); return 1; }
  unsigned long long a = VBASE, end = VBASE + 0x100000000ULL, best_at = 0; int best = 0;
  MEMORY_BASIC_INFORMATION mi;
  while (a < end && VirtualQueryEx(p, (void *)a, &mi, sizeof mi)) {
    unsigned long long rb = (unsigned long long)mi.BaseAddress, rs = mi.RegionSize;
    if (mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && rs < (512ULL << 20)) {
      unsigned char *buf = malloc(rs); SIZE_T got = 0;
      if (buf && ReadProcessMemory(p, (void *)rb, buf, rs, &got) && got >= 404) {
        int s = 0;
        for (SIZE_T i = 0; i + 4 <= got && i < 404; i += 4) { unsigned w = be(buf + i); s += w >= lo && w < hi; }
        for (SIZE_T i = 0; i + 404 + 4 <= got; i += 4) {
          if (s > best) { best = s; best_at = rb + i; }
          unsigned w0 = be(buf + i), w1 = be(buf + i + 404);
          s += (w1 >= lo && w1 < hi) - (w0 >= lo && w0 < hi);
        }
      }
      free(buf);
    }
    a = rb + rs;
  }
  if (!best) { fprintf(stderr, "no window\n"); return 1; }
  /* The call table's first ten entries (states 0-9, unused) point at a stub outside Direct3D's range: the window starts at
     index 10 (ZEnable), device + 0x40 + 10 * 4. */
  unsigned long long dev = best_at - 0x68;
  printf("best window at guest %08llX (%d of 101 words in range); device guess %08llX\n", best_at - VBASE, best, dev - VBASE);
  unsigned char *d = malloc(0x5F00); SIZE_T got = 0;
  ReadProcessMemory(p, (void *)dev, d, 0x5F00, &got);
  FILE *f = fopen(argv[2], "wb"); fwrite(d, 1, got, f); fclose(f);
  printf("dumped %zu bytes\n", got);
  return 0;
}
