#!/usr/bin/env python3
"""JabulaniNX: src/native/jnx_hand_mix_round2.cpp from the recompiled code (2026-12-23, after NRO big7).

The mixer's next leaf functions on RwAudioCore Dac as tools/native/hand_from_generated.py's text (every register in a
C++ local, the frame's saves left out, held to the ABI), with JNX_HAND_PAIR_ADJ=1 (an stvlx128 / stvrx128 pair with
only register work between them: one 16-byte store when the two addresses meet) and the indirect calls (bctrl) given
the volatile registers like the direct ones. Each switched by its own jnx_hand_mix_<address> (off by default), plus
jnx_hand_mix_check (off): every switched call run both ways and compared.

    python mix_round2_from_generated.py --gen JabulaniNX/generated/fifadll --out JabulaniNX/src/native/jnx_hand_mix_round2.cpp
"""
import argparse
import os
import subprocess
import sys

# name, cvar suffix, what it is
FUNCS = [('sub_82F91670', '91670', 'the mixer FFT (bit reversal, 1/n scale, radix passes; a scratch block from its allocator)'),
         ('sub_82F909C8', '909c8', 'the mixer FFT, second form (the same object layout)'),
         ('sub_82F8E630', 'e630', 'dst = src * gain (r3 dst, r4 src, r6 n, f1 gain)'),
         ('sub_82FB8730', 'fb8730', 'int16 ring buffer to float channels (r4 / r5 out, r6 ring, r7 offset, r8 channels, '
                                    'r9 + r10 frames)')]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', required=True)
    ap.add_argument('--out', required=True)
    a = ap.parse_args()
    tool = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'hand_from_generated.py')
    env = dict(os.environ, JNX_HAND_PAIR_ADJ='1', PYTHONHASHSEED='0')
    bodies = []
    for fn, _, _ in FUNCS:
        r = subprocess.run([sys.executable, tool, '--gen', a.gen, '--name', f'JNX_HAND_NAME({fn})', fn],
                           capture_output=True, text=True, env=env)
        if r.returncode != 0 or 'REX_FUNC(JNX_HAND_NAME(' not in r.stdout:
            raise SystemExit(f'{fn}: hand_from_generated failed: {r.stderr.strip()}')
        calls = [l for l in r.stdout.split('\n') if '(ctx, base);' in l and 'left out' not in l and
                 'REX_CALL_INDIRECT_FUNC' not in l]
        if calls:
            raise SystemExit(f'{fn}: calls a function: {calls[0].strip()}')
        bodies.append(r.stdout)
    out = [open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mix_round2_head.inc'), encoding='utf-8').read()]
    out += bodies
    out.append(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mix_round2_tail.inc'), encoding='utf-8').read())
    open(a.out, 'w', encoding='utf-8', newline='\n').write('\n'.join(out))
    print(f'mix_round2_from_generated: {len(FUNCS)} functions')


if __name__ == '__main__':
    main()
