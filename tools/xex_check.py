"""JabulaniNX: checks that a game folder has the two XEXs of the edition the port supports.

Reads only the XEX2 header (nothing is decrypted): load base, image size, original PE name,
Title ID and the XDK static libraries.

Usage: python -I tools/xex_check.py <game folder>
"""
import os
import struct
import sys

# What config/codegen/jabulani_manifest.toml expects.
EXPECTED = {
    'default.xex': {'pe': 'fifalauncherzf.exe', 'base': 0x82000000, 'size': 0x1F0000},
    'fifadllzf.xex': {'pe': 'fifadllzf.dll', 'base': 0x82300000, 'size': 0x1850000},
}
TITLE_ID = 0x454108E4
XDK_BUILD = 9328


def read_xex(path):
    d = open(path, 'rb').read()
    magic, _, _, _, sec_off, nhdr = struct.unpack_from('>4sIIIII', d, 0)
    if magic != b'XEX2':
        raise ValueError('not an XEX2')
    info = {'xdk': set()}
    for i in range(nhdr):
        key, val = struct.unpack_from('>II', d, 0x18 + i * 8)
        if key == 0x000183FF:  # original_pe_name
            length = struct.unpack_from('>I', d, val)[0]
            info['pe'] = d[val + 4:val + length].split(b'\0')[0].decode()
        elif key == 0x000200FF:  # static_libraries
            length = struct.unpack_from('>I', d, val)[0]
            body = d[val + 4:val + length]
            for o in range(0, len(body), 16):
                info['xdk'].add(struct.unpack_from('>H', body, o + 12)[0])
        elif key == 0x00040006:  # execution_info
            info['title'] = struct.unpack_from('>I', d, val + 12)[0]
    info['size'], = struct.unpack_from('>I', d, sec_off + 4)
    info['base'], = struct.unpack_from('>I', d, sec_off + 0x110)
    return info


def main(game_root):
    ok = True
    for name, exp in EXPECTED.items():
        path = os.path.join(game_root, name)
        if not os.path.exists(path):
            print(f'MISSING {name}')
            ok = False
            continue
        info = read_xex(path)
        problems = []
        if info.get('pe') != exp['pe']:
            problems.append(f"PE {info.get('pe')} (expected {exp['pe']})")
        if info['base'] != exp['base'] or info['size'] != exp['size']:
            problems.append(f"image {info['base']:#x}+{info['size']:#x} (expected {exp['base']:#x}+{exp['size']:#x})")
        if info.get('title') != TITLE_ID:
            problems.append(f"Title ID {info.get('title', 0):08X} (expected {TITLE_ID:08X})")
        if info['xdk'] != {XDK_BUILD}:
            problems.append(f"XDK {sorted(info['xdk'])} (expected {XDK_BUILD})")
        print(f"{'OK   ' if not problems else 'BAD  '}{name}: {info.get('pe')} {info['base']:#x}+{info['size']:#x}"
              + (' | ' + '; '.join(problems) if problems else ''))
        ok &= not problems
    return 0 if ok else 1


if __name__ == '__main__':
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(2)
    sys.exit(main(sys.argv[1]))
