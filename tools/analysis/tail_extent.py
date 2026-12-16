"""For code addresses the codegen reports as "target not in any function", finds each fragment's extent:
walks forward from the address, following conditional branches that stay ahead, and stops at the first
unconditional terminator (b, blr, bctr) past every pending internal target. Also reports the next .pdata
function start, so the extent can be checked not to run into a known function.

Usage: python -I tail_extent.py <image.bin> <base hex> <addr hex> [...]
Prints TOML lines: "ADDR" = { end = 0xEND }  # n instructions, ends in ..., next .pdata start ...
"""
import bisect
import struct
import sys


def pdata_starts(img, base):
    nt = struct.unpack_from('<I', img, 0x3C)[0]
    nsec, opt = struct.unpack_from('<H', img, nt + 6)[0], struct.unpack_from('<H', img, nt + 20)[0]
    starts = []
    for s in range(nsec):
        o = nt + 24 + opt + s * 40
        if img[o:o + 6] == b'.pdata':
            vsize, va = struct.unpack_from('<II', img, o + 8)
            for e in range(va, va + vsize, 8):
                begin = struct.unpack_from('>I', img, e)[0]
                if begin:
                    starts.append(begin)
    return sorted(set(starts))


def extent(img, base, addr, cap=None, limit=4096):
    pending = addr
    a = addr
    for _ in range(limit):
        w = struct.unpack_from('>I', img, a - base)[0]
        op = w >> 26
        if op == 16:  # bc
            bd = w & 0xFFFC
            bd = bd - 0x10000 if bd & 0x8000 else bd
            t = bd if w & 2 else a + bd
            if t > a and (cap is None or t < cap):
                pending = max(pending, t)
        elif op == 18:  # b
            li = w & 0x3FFFFFC
            li = li - 0x4000000 if li & 0x2000000 else li
            t = li if w & 2 else a + li
            if not (w & 1):  # not bl: an unconditional jump
                internal_forward = a < t <= pending
                if not internal_forward and a >= pending:
                    return a + 4, f'b {t:08X}'
        elif op == 19:
            xo = (w >> 1) & 0x3FF
            bo = (w >> 21) & 0x1F
            if xo in (16, 528) and (bo & 0x14) == 0x14 and not (w & 1) and a >= pending:
                return a + 4, 'blr' if xo == 16 else 'bctr'
        a += 4
    return None, 'no terminator'


def main(path, base, addrs):
    img = open(path, 'rb').read()
    base = int(base, 16)
    starts = pdata_starts(img, base)
    for s in addrs:
        addr = int(s, 16)
        i = bisect.bisect_right(starts, addr)
        nxt = starts[i] if i < len(starts) else 0
        end, how = extent(img, base, addr, nxt or None)
        warn = '  !! runs past the next .pdata start' if end and nxt and end > nxt else ''
        n = (end - addr) // 4 if end else 0
        print(f'"{addr:08X}" = {{ end = 0x{end or 0:08X} }}  # {n} instructions, ends in {how}; next .pdata start {nxt:08X}{warn}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
