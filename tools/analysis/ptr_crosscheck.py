"""For each entry of a *_pointers.toml: local branches (b / bc, not bl) that cross its start. A branch from the code
just before it to at or after it, or from inside its extent back before it, means the address is a label inside a
function, and declaring it a function cuts that function in two. An unconditional b back at its end is a tail
branch (a two-instruction thunk such as 0x82650648) and does not count.

  python tools/compat/ptr_crosscheck.py <image.bin> <base hex> <pointers.toml> [window bytes]
"""
import re
import struct
import sys


def main():
    img = open(sys.argv[1], 'rb').read()
    base = int(sys.argv[2], 16)
    entries = [(int(a, 16), int(e, 16)) for a, e in
               re.findall(r'^"([0-9A-F]{8})" = \{ end = 0x([0-9A-F]{8}) \}', open(sys.argv[3]).read(), re.M)]
    win = int(sys.argv[4]) if len(sys.argv) > 4 else 0x400

    def targets(a, conditional_only=False):
        w = struct.unpack_from('>I', img, a - base)[0]
        op = w >> 26
        if op == 18 and not (w & 1) and not conditional_only:
            li = w & 0x3FFFFFC
            li -= 0x4000000 if li & 0x2000000 else 0
            return a + li if not (w & 2) else li
        if op == 16 and not (w & 1):
            bd = w & 0xFFFC
            bd -= 0x10000 if bd & 0x8000 else 0
            return a + bd if not (w & 2) else bd
        return None

    bad = 0
    for start, end in entries:
        why = []
        for a in range(max(start - win, base), start, 4):
            t = targets(a)
            if t is not None and start <= t < end + win and t != start:
                why.append(f'{a:08X}->{t:08X}')
        for a in range(start, end, 4):
            t = targets(a, conditional_only=True)  # a final b back is a tail branch, fine
            if t is not None and start - win <= t < start:
                why.append(f'{a:08X}->{t:08X}')
        if why:
            bad += 1
            print(f'{start:08X}-{end:08X} crossed by ' + ' '.join(why[:4]))
    print(f'{bad} of {len(entries)} entries crossed', file=sys.stderr)


if __name__ == '__main__':
    main()
