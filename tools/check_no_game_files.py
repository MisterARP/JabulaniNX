#!/usr/bin/env python3
"""JabulaniNX: fails if a file in git looks like game data or code recompiled from the game.

    python -I tools/check_no_game_files.py
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXTENSIONS = {'.iso', '.xiso', '.xex', '.xexp', '.big', '.bh', '.xur', '.cbac', '.vp6', '.xma', '.ast', '.nro', '.nso',
              '.nsp', '.elf', '.dksh', '.spv', '.gcda', '.stream', '.bin', '.pe'}
MAGIC = {b'XEX2': 'an Xbox 360 executable', b'BIGF': 'an EA archive', b'BIG4': 'an EA archive', b'DKSH': 'a shader',
         b'BDKC': 'a shader cache', b'BDKG': 'a shader package', b'\x7fELF': 'an executable'}
# What the code generator writes: each guest instruction as a comment above its statement, and its functions' heads.
STATEMENT = re.compile(rb'^\t// [a-z][a-z0-9_.]*( [^\r\n]*)?\r?\n\t(ctx\.|L_|ea = |REX_STORE|if \(|goto |sub_)', re.M)
FUNCTION = re.compile(rb'^DEFINE_REX_FUNC\(sub_8', re.M)


def main():
    files = subprocess.run(['git', '-C', ROOT, 'ls-files', '-z'], capture_output=True, check=True).stdout
    bad, count = [], 0
    for name in filter(None, files.decode('utf-8').split('\0')):
        path = os.path.join(ROOT, name)
        if not os.path.isfile(path):
            continue  # a submodule
        count += 1
        data = open(path, 'rb').read()
        if os.path.splitext(name)[1].lower() in EXTENSIONS:
            bad.append(f'{name}: file type')
        if data[0x10000:0x10014] == b'MICROSOFT*XBOX*MEDIA':
            bad.append(f'{name}: a disc image')
        if data[:4] in MAGIC:
            bad.append(f'{name}: {MAGIC[data[:4]]}')
        if data[0x10:0x14] == b'NRO0':
            bad.append(f'{name}: an NRO')
        if FUNCTION.search(data) or len(STATEMENT.findall(data)) >= 5:
            bad.append(f'{name}: recompiled game code')
    print('\n'.join(bad) or f'check_no_game_files: {count} files, none from the game')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
