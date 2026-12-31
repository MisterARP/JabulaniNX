#!/usr/bin/env python3
"""JabulaniNX (block 2A, beta 2): the list of game functions that must keep their weak sub_X calls, for the base's
tools/direct_calls.py --hooked-list.

direct_calls.py turns `sub_X(ctx, base);` into `__imp__sub_X(ctx, base);` (the original, which GCC can then inline)
when sub_X has no hook. Its own scan reads only the base's sources, so it misses our overrides (src/), the hooks the
CMake adds, and the renderer hooks of our port. A missed name means the game's own calls go past our function; a name
listed that is not hooked only keeps a call weak. So this lists generously: every 82xxxxxx / 83xxxxxx address named in
  - our sources, src/ (code only: comments removed, and __imp__sub_X, which calls the original, ignored),
  - cmake/JabulaniRexGlue.cmake (without # comments),
  - the ported renderer, <generated>/renut_app/src (code only),
  - tools/renut_port/renut_hook_map_fifawc2010.txt (without # comments),
united with the base's own scan (direct_calls.hooked()).

    python tools/hooked_list.py --gen <generated dir> --base <renut base dir> --out hooked.txt [--elf jabulaninx.elf]

With --elf (and the devkitA64 nm), every strong text symbol sub_XXXXXXXX of the ELF (T, not W) is checked against
the list: those missing are printed, and the exit status is 1 if any is.
"""
import argparse
import importlib.util
import os
import re
import subprocess
import sys

ADDR = re.compile(r'(?<![0-9A-Fa-f])(8[23][0-9A-Fa-f]{6})(?![0-9A-Fa-f])')
CODE_SUFFIXES = ('.cpp', '.cc', '.c', '.h', '.hpp', '.inc')
SKIP_SUFFIXES = ('.a', '.o', '.obj', '.png', '.jpg', '.bin', '.gcda', '.gcno')


def load_direct_calls(base):
    path = os.path.join(base, 'tools', 'direct_calls.py')
    spec = importlib.util.spec_from_file_location('direct_calls', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def hash_comments(text):
    return re.sub(r'(?m)(^|[ \t])#[^\n]*', ' ', text)


def walk(root):
    for d, dirs, files in os.walk(root):
        dirs.sort()
        for f in sorted(files):
            if '.pre' in f or f.endswith(SKIP_SUFFIXES):
                continue
            yield os.path.join(d, f)


def scan(paths_and_kinds, code_only):
    found = {}
    for path, kind in paths_and_kinds:
        try:
            text = open(path, encoding='utf-8', errors='ignore').read()
        except OSError:
            continue
        if kind == 'code' or (kind == 'auto' and path.endswith(CODE_SUFFIXES)):
            text = code_only(text)
        elif kind in ('hash', 'auto'):
            text = hash_comments(text)
        for m in ADDR.findall(text):
            found.setdefault('sub_' + m.upper(), path)
    return found


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--gen', required=True, help='generated dir (fifadll/, renut_app/src)')
    ap.add_argument('--base', required=True, help='renut base checkout (tools/direct_calls.py, sdk/)')
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                    help='JabulaniNX root (default: this script\'s)')
    ap.add_argument('--out', required=True)
    ap.add_argument('--elf')
    ap.add_argument('--nm', default=r'C:/devkitPro/devkitA64/bin/aarch64-none-elf-nm.exe')
    a = ap.parse_args()

    os.environ.setdefault('REXSDK_DIR', os.path.join(a.base, 'sdk'))
    dc = load_direct_calls(a.base)
    items = [(p, 'auto') for p in walk(os.path.join(a.root, 'src'))]
    items.append((os.path.join(a.root, 'cmake', 'JabulaniRexGlue.cmake'), 'hash'))
    items += [(p, 'auto') for p in walk(os.path.join(a.gen, 'renut_app', 'src'))]
    items.append((os.path.join(a.root, 'tools', 'renut_port', 'renut_hook_map_fifawc2010.txt'), 'hash'))
    for p, _ in items[-1:]:
        if not os.path.isfile(p):
            sys.exit('hooked_list: missing ' + p)
    ours = scan(items, dc.CodeOnly)
    base = dc.hooked(os.path.join(a.gen, 'fifadll'))
    names = set(ours) | base
    by = {'src': 0, 'cmake': 0, 'renut_app': 0, 'hook_map': 0}
    for n, p in ours.items():
        q = p.replace('\\', '/')
        by['cmake' if q.endswith('.cmake') else 'hook_map' if q.endswith('.txt') else
           'renut_app' if '/renut_app/' in q else 'src'] += 1
    with open(a.out, 'w', encoding='utf-8', newline='\n') as f:
        for n in sorted(names):
            f.write(n + '\n')
    print('hooked_list: %d names (ours %d: first seen in src %d, cmake %d, renut_app %d, hook map %d; base scan %d, '
          '%d of them not in ours) -> %s' % (len(names), len(ours), by['src'], by['cmake'], by['renut_app'],
                                             by['hook_map'], len(base), len(base - set(ours)), a.out))
    if a.elf:
        # With LTO the game's symbols end up local ('t'), weak alias and override alike, so the symbol type tells
        # nothing. What does: a sub_X whose address is not its __imp__sub_X's (an override replaced the alias), or a
        # sub_X with no __imp__sub_X at all (a function that only exists as ours).
        out = subprocess.run([a.nm, a.elf], capture_output=True, text=True, check=True).stdout
        sub, imp = {}, {}
        for line in out.splitlines():
            parts = line.split()
            if len(parts) == 3:
                m = re.fullmatch(r'(__imp__)?(sub_[0-9A-F]{8})', parts[2])
                if m:
                    (imp if m.group(1) else sub)[m.group(2)] = parts[0]
        overridden = {n for n, at in sub.items() if n in imp and imp[n] != at}
        only_ours = {n for n in sub if n not in imp}
        missing = sorted((overridden | only_ours) - names)
        print('ELF %s: %d sub_X, %d overridden (address differs from __imp__), %d without __imp__; missing from the '
              'list: %d' % (a.elf, len(sub), len(overridden), len(only_ours), len(missing)))
        for n in missing:
            print('  MISSING', n)
        sys.exit(1 if missing else 0)


if __name__ == '__main__':
    main()
