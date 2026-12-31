"""JabulaniNX (2026-12-26, after block 2A): give the game's dcbt / dcbtst back as host prefetches.

The code generator emits nothing for dcbt and dcbtst (818 + 6 in fifadll): the 360 game's hand-placed prefetch hints
are lost and only the A57's hardware prefetcher is left. This pass inserts, after the comment of each dcbt / dcbtst
in the listed functions, REX_DCBT(ea) / REX_DCBTST(ea) with the instruction's own address (rA|0 + rB; the game's
prefetch distance kept as it is), and appends the two macros to the pch:
  - with -DREX_DCBT_PREFETCH: the 360's 128-byte line holding ea, as both of its 64-byte A57 lines
    (__builtin_prefetch on each half; read for dcbt, write for dcbtst);
  - without it: nothing, so a tree that went through the pass builds as before.
A build-time switch only (its own NRO): nothing is tested at run time inside the game's loops.

Left alone: dcbz / dcbzl (they zero memory: their semantics stay the generator's), dcbf, dcbst.
Skipped: a dcbt rA=0 whose rB was the base of a load from the same 128-byte line within the four instructions before
it (the line is already on its way).

Usage:
  py -3 dcbt_prefetch.py --gen <generated tree> [--funcs 82FF94D8,82F20FD0,...] [--all]   apply
  py -3 dcbt_prefetch.py --gen <generated tree> --undo                                     remove
  py -3 dcbt_prefetch.py --gen <generated tree> --check                                    count only
"""
import argparse
import glob
import os
import re
import sys

MARK = '// jnx_dcbt'
PCH_BEGIN = '// ---- jnx dcbt_prefetch.py (begin) ----'
PCH_END = '// ---- jnx dcbt_prefetch.py (end) ----'
PCH_BLOCK = PCH_BEGIN + r'''
// The game's dcbt / dcbtst (tools/dcbt_prefetch.py): with -DREX_DCBT_PREFETCH a prefetch of the 360's 128-byte line
// holding ea (both 64-byte host lines), without it nothing.
#if defined(REX_DCBT_PREFETCH)
#define REX_DCBT(ea)                                       \
  do {                                                     \
    const uint32_t jnx_line_ = uint32_t(ea) & ~127u;       \
    __builtin_prefetch(REX_RAW_ADDR(jnx_line_), 0, 3);      \
    __builtin_prefetch(REX_RAW_ADDR(jnx_line_ + 64), 0, 3); \
  } while (0)
#define REX_DCBTST(ea)                                     \
  do {                                                     \
    const uint32_t jnx_line_ = uint32_t(ea) & ~127u;       \
    __builtin_prefetch(REX_RAW_ADDR(jnx_line_), 1, 3);      \
    __builtin_prefetch(REX_RAW_ADDR(jnx_line_ + 64), 1, 3); \
  } while (0)
#else
#define REX_DCBT(ea) ((void)0)
#define REX_DCBTST(ea) ((void)0)
#endif
''' + PCH_END + '\n'

# Main's and the Job Managers' hot functions with dcbt (big8 match census, 2026-12-26)
DEFAULT_FUNCS = ['82FF94D8', '82F20FD0']

RE_FUNC = re.compile(r'^DEFINE_REX_FUNC\(sub_([0-9A-F]{8})\)', re.M)
RE_DCBT = re.compile(r'^\t// (dcbt|dcbtst) (r\d+),(r\d+)\s*$')
RE_INSN = re.compile(r'^\t// ([a-z][a-z0-9.]*) ?(.*)$')
RE_LOAD = re.compile(r'^(l[bhwd]z?x?|lwa|lha|lfs|lfd|lvx|lvx128|lvlx|lvlx128|lvrx|lvrx128)$')
RE_MEM = re.compile(r'^(r\d+|f\d+|v\d+),(-?\d+)\((r\d+)\)$')


def expr(ra, rb):
    if ra == 'r0':
        return 'ctx.%s.u32' % rb
    return 'ctx.%s.u32 + ctx.%s.u32' % (ra, rb)


def recent_same_line(insns, rb):
    """A load from rB's line within the last four instructions, with rB unchanged since."""
    for mn, ops in reversed(insns[-4:]):
        parts = ops.split(',')
        if parts and parts[0] == rb and not RE_LOAD.match(mn):
            return False  # rB written
        if RE_LOAD.match(mn):
            m = RE_MEM.match(ops)
            if m and m.group(3) == rb and 0 <= int(m.group(2)) < 128:
                return True
            if parts and parts[0] == rb:
                return False  # rB reloaded
    return False


def apply_file(path, funcs, allf, stats):
    text = open(path, encoding='utf-8', newline='').read()
    if MARK in text:
        stats['already'] += 1
        return
    nl = '\r\n' if '\r\n' in text else '\n'
    lines = text.split(nl)
    out = []
    cur = None
    insns = []
    changed = False
    for line in lines:
        m = RE_FUNC.match(line)
        if m:
            cur = m.group(1)
            insns = []
        out.append(line)
        if cur is None or not (allf or cur in funcs):
            continue
        d = RE_DCBT.match(line)
        if d:
            kind, ra, rb = d.groups()
            if ra == 'r0' and recent_same_line(insns, rb):
                stats['skipped'] += 1
            else:
                macro = 'REX_DCBT' if kind == 'dcbt' else 'REX_DCBTST'
                out.append('\t%s(%s);  %s' % (macro, expr(ra, rb), MARK))
                stats[kind] += 1
                stats['funcs'].add(cur)
                changed = True
        mi = RE_INSN.match(line)
        if mi:
            insns.append((mi.group(1), mi.group(2).strip()))
    if changed:
        open(path, 'w', encoding='utf-8', newline='').write(nl.join(out))
        stats['files'] += 1


def undo_file(path, stats):
    text = open(path, encoding='utf-8', newline='').read()
    if MARK not in text:
        return
    nl = '\r\n' if '\r\n' in text else '\n'
    lines = [l for l in text.split(nl) if MARK not in l]
    open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
    stats['files'] += 1


def pch_set(pch, on):
    text = open(pch, encoding='utf-8', newline='').read()
    has = PCH_BEGIN in text
    if on and not has:
        nl = '\r\n' if '\r\n' in text else '\n'
        text = text.rstrip('\r\n') + nl + nl + PCH_BLOCK.replace('\n', nl)
        open(pch, 'w', encoding='utf-8', newline='').write(text)
    elif not on and has:
        a = text.index(PCH_BEGIN)
        b = text.index(PCH_END) + len(PCH_END)
        text = text[:a].rstrip('\r\n') + text[b:]
        open(pch, 'w', encoding='utf-8', newline='').write(text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', required=True, help='generated tree (the folder holding fifadll/)')
    ap.add_argument('--funcs', default=','.join(DEFAULT_FUNCS))
    ap.add_argument('--all', action='store_true', help='every function (not only --funcs)')
    ap.add_argument('--undo', action='store_true')
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    d = os.path.join(a.gen, 'fifadll')
    files = sorted(glob.glob(os.path.join(d, 'fifadll_recomp.*.cpp')))
    pch = os.path.join(d, 'fifadll_pch.h')
    if not files or not os.path.exists(pch):
        sys.exit('no generated fifadll in ' + d)
    if a.check:
        n = sum(open(f, encoding='utf-8').read().count(MARK) for f in files)
        print('dcbt_prefetch: %d inserted prefetches; pch block %s' %
              (n, 'present' if PCH_BEGIN in open(pch, encoding='utf-8').read() else 'absent'))
        return
    stats = {'files': 0, 'already': 0, 'dcbt': 0, 'dcbtst': 0, 'skipped': 0, 'funcs': set()}
    if a.undo:
        for f in files:
            undo_file(f, stats)
        pch_set(pch, False)
        print('dcbt_prefetch --undo: %d files restored, pch block removed' % stats['files'])
        return
    funcs = set(x.strip().upper() for x in a.funcs.split(',') if x.strip())
    for f in files:
        apply_file(f, funcs, a.all, stats)
    pch_set(pch, True)
    print('dcbt_prefetch: %d dcbt + %d dcbtst in %d functions (%d files; %d skipped: same line just loaded; %d files '
          'already done)' % (stats['dcbt'], stats['dcbtst'], len(stats['funcs']), stats['files'], stats['skipped'],
                             stats['already']))
    if not a.all:
        missing = funcs - stats['funcs']
        if missing:
            print('  listed without a dcbt: ' + ', '.join(sorted(missing)))


if __name__ == '__main__':
    main()
