"""Lists the entries of EA BIG4 archives: count by extension, how many look compressed (RefPack/other magic),
and how many hold Xenos shader containers (magic 0x102A11xx) in plain sight.

Usage: python -P big_census.py <renut tools folder> <file.big> [...]
"""
import collections
import os
import struct
import sys


def entries(path):
    with open(path, 'rb') as f:
        head = f.read(16)
        if head[:4] not in (b'BIG4', b'BIGF'):
            return []
        count, hsize = struct.unpack_from('>II', head, 8)
        f.seek(16)
        table = f.read(hsize - 16)
    out, p = [], 0
    for _ in range(count):
        off, size = struct.unpack_from('>II', table, p)
        end = table.index(b'\0', p + 8)
        out.append((off, size, table[p + 8:end].decode('latin-1')))
        p = end + 1
    return out


def main(tools, files):
    sys.path.append(tools)
    import renut_shader_dump as r
    for path in files:
        ents = entries(path)
        exts, magics, shader_files, shaders = collections.Counter(), collections.Counter(), [], 0
        with open(path, 'rb') as f:
            for off, size, name in ents:
                ext = os.path.splitext(name)[1].lower() or '(none)'
                exts[ext] += 1
                f.seek(off)
                data = f.read(size)
                magics[data[:2].hex() if size >= 2 else ''] += 1
                n = len(r.find_shader_headers(data, aligned=False)) if size < 64 << 20 else 0
                if n:
                    shader_files.append((name, n))
                    shaders += n
        print(f'{os.path.basename(path)}: {len(ents)} entries; ext {dict(exts.most_common(8))}')
        print(f'   first bytes {dict(magics.most_common(6))}')
        print(f'   shader containers in plain sight: {shaders} in {len(shader_files)} entries {shader_files[:5]}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2:])
