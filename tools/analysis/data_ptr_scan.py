#!/usr/bin/env python3
"""Code pointers stored in a module's data (vtables, callback tables) or built in its code (lis + addi/ori) that no
generated function starts at.

  python tools/compat/data_ptr_scan.py <image.bin> <base hex> <generated/<module>/<module>_init.cpp> [--toml]

A candidate is a 4-aligned word outside the code section whose value is a 4-aligned address inside it, not a
registered function nor inside a .pdata function, and whose previous instruction ends a block (blr, bctr, unconditional b, or a zero padding word),
so it cannot be the middle of straight-line code. Its extent runs to the next registered function start or the next candidate, whichever comes first.
"""
import bisect
import re
import struct
import sys


def sections(img):
    nt = struct.unpack_from('<I', img, 0x3C)[0]
    nsec = struct.unpack_from('<H', img, nt + 6)[0]
    opt = struct.unpack_from('<H', img, nt + 20)[0]
    out = []
    for s in range(nsec):
        o = nt + 24 + opt + s * 40
        name = img[o:o + 8].rstrip(b'\0').decode('ascii', 'replace')
        vsize, va, rawsize, rawptr, = struct.unpack_from('<IIII', img, o + 8)
        flags = struct.unpack_from('<I', img, o + 36)[0]
        out.append((name, va, max(vsize, rawsize), flags))
    return out


def pdata_ranges(img, base, secs):
    out = []
    for name, va, size, fl in secs:
        if name == '.pdata':
            for e in range(va, va + size, 8):
                b, w = struct.unpack_from('>II', img, e)
                if b:
                    out.append((b, b + ((w >> 8) & 0x3FFFFF) * 4))
    return sorted(out)


def ends_block(w):
    if w == 0:
        return True
    op = w >> 26
    if op == 18 and not (w & 1):
        return True
    if op == 19:
        xo = (w >> 1) & 0x3FF
        bo = (w >> 21) & 0x1F
        return xo in (16, 528) and (bo & 0x14) == 0x14 and not (w & 1)
    return False


def main():
    path, base, init = sys.argv[1], int(sys.argv[2], 16), sys.argv[3]
    toml = '--toml' in sys.argv
    img = open(path, 'rb').read()
    secs = sections(img)
    code = [(va, size) for name, va, size, fl in secs if fl & 0x20000000]
    regs = sorted(int(m, 16) for m in re.findall(r'\{ 0x([0-9A-Fa-f]{8}), ', open(init).read()))
    rset = set(regs)

    def in_code(a):
        return any(base + va <= a < base + va + size for va, size in code)

    found = {}
    for name, va, size, fl in secs:
        if fl & 0x20000000 or name in ('.pdata', '.reloc'):
            continue
        for off in range(va, min(va + size, len(img)) - 3, 4):
            v = struct.unpack_from('>I', img, off)[0]
            if v & 3 or v in rset or not in_code(v):
                continue
            prev = struct.unpack_from('>I', img, v - 4 - base)[0]
            if not ends_block(prev):
                continue
            found.setdefault(v, []).append(base + off)
    # Addresses built in code: lis rD,hi then addi/ori rY,rD,lo within 24 instructions (no switch-table mtctr after).
    for va, size in code:
        for off in range(va, min(va + size, len(img)) - 4, 4):
            w = struct.unpack_from('>I', img, off)[0]
            if w >> 26 != 15 or (w >> 16) & 31:
                continue
            rd, hi = (w >> 21) & 31, (w & 0xFFFF) << 16
            for k in range(1, 24):
                o2 = off + 4 * k
                if o2 + 4 > va + size:
                    break
                w2 = struct.unpack_from('>I', img, o2)[0]
                op, rt, ra = w2 >> 26, (w2 >> 21) & 31, (w2 >> 16) & 31
                if (op == 14 and ra == rd) or (op == 24 and rt == rd):
                    lo = w2 & 0xFFFF
                    v = (hi + (lo - 0x10000 if op == 14 and lo & 0x8000 else lo)) & 0xFFFFFFFF
                    follow = [struct.unpack_from('>I', img, o2 + 4 * j)[0] for j in range(1, 7)]
                    if (not v & 3 and v not in rset and in_code(v)
                            and not any((f & 0xFC1FFFFF) == 0x7C0903A6 for f in follow)
                            and ends_block(struct.unpack_from('>I', img, v - 4 - base)[0])):
                        found.setdefault(v, []).append(base + o2)
                if op in (14, 15, 24, 25, 32, 7, 8, 33, 34, 35, 40, 41, 42, 43, 46, 58, 12, 13) and rt == rd \
                        and not (op == 14 and ra == rd):
                    break
                if w2 == 0x4E800020 or op == 18:
                    break
    pd = pdata_ranges(img, base, secs)
    pst = [f[0] for f in pd]
    for v in list(found):
        j = bisect.bisect_right(pst, v) - 1
        if j >= 0 and pd[j][0] <= v < pd[j][1]:
            del found[v]  # inside a .pdata function: an SEH filter or a block label, never declared from here
    cands = sorted(found)
    for n, v in enumerate(cands):
        i = bisect.bisect_right(regs, v)
        end = regs[i] if i < len(regs) else 0
        if n + 1 < len(cands) and cands[n + 1] < end:
            end = cands[n + 1]  # the next candidate follows a block end, so this one stops there
        refs = found[v]
        ref = ', '.join(f'0x{r:08X}' for r in refs[:3]) + (f' (+{len(refs) - 3})' if len(refs) > 3 else '')
        if toml:
            print(f'"{v:08X}" = {{ end = 0x{end:08X} }}  # stored at {ref}')
        else:
            print(f'{v:08X} end {end:08X} ({(end - v) // 4} insns) refs {ref}')
    print(f'{len(found)} candidates', file=sys.stderr)


if __name__ == '__main__':
    main()
