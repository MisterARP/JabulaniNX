/* insn_census: decodes every word of the executable sections of an unpacked XEX image (the PE as mapped)
 * with the same binutils decoder and Xenon dialect the ReXGlue codegen uses, and prints
 * "<id> <name> <count> <first address>" per instruction, plus the undecodable words.
 *
 * Usage: insn_census <image.pe> <load address hex>
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dis-asm.h"

#define MAXID 4096
static unsigned long counts[MAXID];
static uint32_t first[MAXID];
static const char *names[MAXID];

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

int main(int argc, char **argv) {
  if (argc != 3) { fprintf(stderr, "usage: insn_census <image.pe> <base>\n"); return 2; }
  FILE *f = fopen(argv[1], "rb");
  fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *img = malloc(len);
  fread(img, 1, len, f); fclose(f);
  uint32_t base = (uint32_t)strtoul(argv[2], NULL, 16);

  disassemble_info info;
  INIT_DISASSEMBLE_INFO(info, stdout, fprintf);
  info.arch = bfd_arch_powerpc;
  info.endian = BFD_ENDIAN_BIG;
  info.private_data = (void *)(uintptr_t)(0x1 | 0x4 | 0x4000 | 0x8000000 | 0x200 | 0x1000000 | 0x10000);

  uint32_t nt = le32(img + 0x3C);
  uint16_t nsec = le16(img + nt + 6), opt = le16(img + nt + 20);
  const uint8_t *sec = img + nt + 24 + opt;
  unsigned long unknown = 0, total = 0;
  for (int s = 0; s < nsec; s++, sec += 40) {
    uint32_t vsize = le32(sec + 8), va = le32(sec + 12), ch = le32(sec + 36);
    char name[9] = {0};
    memcpy(name, sec, 8);
    fprintf(stderr, "section %-8s va %08X size %08X %s\n", name, base + va, vsize, (ch & 0x20000000) ? "code" : "");
    if (!(ch & 0x20000000)) continue;
    for (uint32_t o = 0; o + 4 <= vsize && va + o + 4 <= (uint32_t)len; o += 4) {
      ppc_insn insn;
      memset(&insn, 0, sizeof insn);
      info.buffer = img + va + o;
      info.buffer_vma = base + va + o;
      info.buffer_length = 4;
      decode_insn_ppc(base + va + o, &info, &insn);
      total++;
      if (!insn.opcode) { unknown++; continue; }
      int id = insn.opcode->id;
      if (id < 0 || id >= MAXID) continue;
      if (!counts[id]) { first[id] = base + va + o; names[id] = insn.opcode->name; }
      counts[id]++;
    }
  }
  for (int i = 0; i < MAXID; i++)
    if (counts[i]) printf("%d %s %lu %08X\n", i, names[i], counts[i], first[i]);
  fprintf(stderr, "words %lu, undecodable %lu\n", total, unknown);
  return 0;
}
