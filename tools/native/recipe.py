#!/usr/bin/env python3
"""JabulaniNX: hand-tuned sources rebuilt from the player's own recompiled code, without publishing that code.

Some files of src/native started as tools/native/hand_from_generated.py's text (statements made from the game) and
were then edited by hand. They are not in the repository. What is there is a recipe: the hand-written lines, and which
line ranges of the generated text they replace, by number. The game's own statements never appear in a recipe; the
SHA-256 of the starting text and of the result make sure both are the expected ones.

    python recipe.py make  BASE FINAL RECIPE
    python recipe.py apply BASE RECIPE OUT
"""
import difflib
import hashlib
import sys


def sha(t):
    return hashlib.sha256(t.encode('utf-8')).hexdigest()


def read(p):
    return open(p, encoding='utf-8', newline='').read().replace('\r\n', '\n')


def make(base, final):
    a, b = base.split('\n'), final.split('\n')
    out = ['# JabulaniNX recipe 1: see tools/native/recipe.py', f'base {sha(base)}', f'final {sha(final)}']
    for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes():
        if tag != 'equal':
            out.append(f'@ {i1} {i2} {j2 - j1}')
            out += ['+' + l for l in b[j1:j2]]
    return '\n'.join(out) + '\n'


def apply(base, recipe):
    r = recipe.split('\n')
    if r[1] != f'base {sha(base)}':
        raise SystemExit('recipe: the generated text is not the one this recipe was made from (another game version '
                         'or another code generator)')
    a, out, pos, k = base.split('\n'), [], 0, 3
    while k < len(r) and r[k].startswith('@ '):
        i1, i2, n = map(int, r[k].split()[1:])
        out += a[pos:i1] + [l[1:] for l in r[k + 1:k + 1 + n]]
        pos, k = i2, k + 1 + n
    final = '\n'.join(out + a[pos:])
    if r[2] != f'final {sha(final)}':
        raise SystemExit('recipe: the result is not the expected file')
    return final


def main():
    if len(sys.argv) != 5 or sys.argv[1] not in ('make', 'apply'):
        raise SystemExit(__doc__)
    mode, base, other, out = sys.argv[1:]
    text = (make if mode == 'make' else apply)(read(base), read(other))
    open(out, 'w', encoding='utf-8', newline='\n').write(text)


if __name__ == '__main__':
    main()
