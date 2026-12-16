"""Compares an insn_census listing against the instructions the ReXGlue codegen has a builder for
(sdk/src/codegen/instruction_dispatch.cpp). Prints the instructions without a builder, by count.

Usage: python -I insn_vs_codegen.py <sdk folder> <insn_census output>
"""
import os
import re
import sys


def main(sdk, census):
    ids = {}
    for line in open(os.path.join(sdk, 'thirdparty', 'disasm', 'ppc-inst.h')):
        m = re.match(r'#define (PPC_INST_\w+) (\d+)', line)
        if m:
            ids[int(m.group(2))] = m.group(1)
    disp = open(os.path.join(sdk, 'src', 'codegen', 'instruction_dispatch.cpp'), encoding='utf-8').read()
    handled = set(re.findall(r'\{(PPC_INST_\w+),', disp))
    rows, total, missing_total = [], 0, 0
    for line in open(census):
        i, name, count, first = line.split()
        count = int(count)
        total += count
        sym = ids.get(int(i), f'id{i}')
        if sym not in handled:
            rows.append((count, name, sym, first))
            missing_total += count
    print(f'{os.path.basename(census)}: {total} decoded words, {len(rows)} kinds without a builder '
          f'({missing_total} words, {100.0 * missing_total / max(total, 1):.4f}%)')
    for count, name, sym, first in sorted(rows, reverse=True):
        print(f'  {count:8d}  {name:12s} {sym:24s} first at {first}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
