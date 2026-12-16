"""Walks EA BIG4 archives recursively (nested .big entries) and prints entry names that match a pattern,
with the first two bytes of each (10fb = RefPack-compressed).

Usage: python -I big_names.py <regex> <file.big> [...]
"""
import re
import struct
import sys


def walk(f, base, size, prefix, pat, out, depth=0):
    f.seek(base)
    head = f.read(16)
    if head[:4] not in (b'BIG4', b'BIGF') or depth > 4:
        return
    count, hsize = struct.unpack_from('>II', head, 8)
    if hsize > size or count > 200000:
        return
    table = f.read(hsize - 16)
    p = 0
    for _ in range(count):
        off, esize = struct.unpack_from('>II', table, p)
        end = table.index(b'\0', p + 8)
        name = table[p + 8:end].decode('latin-1')
        p = end + 1
        full = f'{prefix}/{name}'
        f.seek(base + off)
        magic = f.read(4)
        if magic[:3] == b'BIG':
            walk(f, base + off, esize, full, pat, out, depth + 1)
            continue
        if pat.search(full):
            out.append((full, esize, magic[:2].hex()))


def main(pattern, files):
    pat = re.compile(pattern, re.I)
    for path in files:
        out = []
        with open(path, 'rb') as f:
            walk(f, 0, 1 << 40, path.split('/')[-1], pat, out)
        for full, size, magic in out:
            print(f'{magic} {size:10d} {full}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2:])
