#!/usr/bin/env python3
"""JabulaniNX: a console profile (jnx_pgo_<N>.stream) as the .gcda files of ANOTHER build folder, for -DJNX_PGO=use.

pgo_merge.py is for the PC that built the instrumented NRO: the stream names every file with that PC's folders. This one
writes each object's counts under the name that object has in the build folder given here, and marks them with the version
of the compiler given here. GCC finds a function by its symbol's name and the shape of its control flow, so the game's
functions (all external symbols) keep their counts in another folder; a function whose shape changed is left out by GCC
itself. File-private functions of the host code are identified with their source's path too and get no counts.

    python tools/pgo/profile_apply.py <stream> --build <configured Ninja folder> --out <profile folder> --gcc <aarch64-none-elf-g++>
"""
import argparse
import collections
import os
import re
import struct
import subprocess
import sys

DATA, NAME, SUMMARY, ARCS = 0x67636461, 0x6763666E, 0xA1000000, 0x01A10000


def version_word(gcc):
    """The word GCC writes for its version: 16.1.0 is 'B61*' (gcc/gcov-io.h's GCOV_VERSION, built by gcov-iov)."""
    major, minor = map(int, subprocess.run([gcc, '-dumpfullversion'], capture_output=True, text=True,
                                          check=True).stdout.split('.')[:2])
    text = f'{chr(ord("A") + major // 10)}{major % 10}{minor}*'
    return struct.unpack('>I', text.encode())[0]


def read(stream):
    """{the file's name when it was recorded: (its header and records, each as (tag, length, data))}"""
    d, pos, files = open(stream, 'rb').read(), 0, collections.OrderedDict()
    while pos < len(d):
        magic, _, size = struct.unpack_from('<III', d, pos)
        if magic != NAME:
            sys.exit(f'profile_apply: {stream}: no file name at {pos}')
        name = d[pos + 12:pos + 12 + size].split(b'\0')[0].decode()
        pos += 12 + size
        magic, _, stamp, checksum = struct.unpack_from('<IIII', d, pos)
        if magic != DATA:
            sys.exit(f'profile_apply: {stream}: no counts for {name}')
        pos += 16
        records = []
        while pos < len(d) and struct.unpack_from('<I', d, pos)[0] != NAME:
            tag = struct.unpack_from('<I', d, pos)[0]
            if tag == 0:
                pos += 4
                continue
            length = struct.unpack_from('<i', d, pos + 4)[0]
            records.append((tag, length, d[pos + 8:pos + 8 + max(length, 0)]))
            pos += 8 + max(length, 0)
        files[name] = (stamp, checksum, records)
    return files


def key(name):
    """An object's name without the folders of either PC: its target, then the source's path from a known folder on."""
    name = re.sub(r'\.(gcda|obj|o)$', '', name).replace('\\', '#').replace('/', '#')
    target = re.search(r'#?([\w.+-]+)\.dir#(.*)$', name)
    if not target:
        return None
    path = target[2]
    for mark in ('#fifadll#', '#launcher#', '#renut_app#src#', '#app#src#', '#sdk#src#', '#src#'):
        if mark in '#' + path:
            path = mark + ('#' + path).split(mark, 1)[1]
            break
    return target[1], path


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('stream')
    for n in ('build', 'out', 'gcc'):
        ap.add_argument('--' + n, required=True)
    a = ap.parse_args()
    files = read(a.stream)
    top = max((max(struct.unpack(f'<{len(data) // 8}Q', data), default=0) for _, _, records in files.values()
               for tag, _, data in records if tag == ARCS), default=0)
    ninja = open(os.path.join(a.build, 'build.ninja'), encoding='utf-8').read().replace('$:', ':').replace('$ ', '\1')
    here = {}
    for m in re.finditer(r'(?m)^build (\S+?\.(?:obj|o)):', ninja):
        obj = m[1].replace('\1', ' ')
        if k := key(obj):
            here.setdefault(k, []).append(obj)
    version, lost = version_word(a.gcc), []
    os.makedirs(a.out, exist_ok=True)
    for name, (stamp, checksum, records) in files.items():
        objs = here.get(key(os.path.basename(name)), [])
        if len(objs) != 1:
            lost.append(name)
            continue
        # the stream has no summary: one session, and the largest count of the program
        out = struct.pack('<IIIIIiII', DATA, version, stamp, checksum, SUMMARY, 8, 1, min(top, 0xFFFFFFFF))
        for tag, length, data in records:
            if tag != SUMMARY:
                out += struct.pack('<Ii', tag, length) + data
        # GCC's name for it: the object's path in the build folder, '#' for each separator
        mangled = re.sub(r'\.(obj|o)$', '', objs[0]).replace('\\', '#').replace('/', '#')
        with open(os.path.join(a.out, mangled + '.gcda'), 'wb') as f:
            f.write(out + b'\0\0\0\0')
    print(f'profile_apply: {len(files) - len(lost)} of {len(files)} files, largest count {top}')
    for name in lost[:20]:
        print('  no object for', os.path.basename(name))
    if len(lost) * 20 > len(files):
        sys.exit('profile_apply: more than 5 % of the profile has no object here: it is not for these sources')


if __name__ == '__main__':
    main()
