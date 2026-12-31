"""JabulaniNX (2026-12-26, after block 2A): the seq_cst fences of mfmsr / mtmsrd, behind a build macro, per function.

With skip_msr off (our codegen) each guest mfmsr / mtmsrd is emitted as std::atomic_thread_fence(seq_cst) (a dmb ish)
plus the thread's own "interrupts off" depth. On the 360 they mask interrupts on the guest's own hardware thread and
order nothing for other threads; the base's other Switch ports use skip_msr = true and emit none of them, relying on
the host compare-and-swaps the lwarx/ldarx ... stwcx./stdcx. sequences become (__sync_bool_compare_and_swap: a full
barrier). The first function: sub_82E9B4F0, the Job Managers' slot claim / release (a ld scan of 64-bit slot words,
then mfmsr, mtmsrd r13, ldarx, stdcx., mtmsrd: three fences around each CAS, which stays; no isync / lwsync in it).

This pass replaces, in the listed functions only, the fence emitted for each mfmsr / mtmsrd with REX_MSR_FENCE(),
appended to the pch as the same fence unless -DREX_MSR_NO_FENCE (then nothing). The depth bookkeeping stays.

Usage:
  py -3 msr_fences.py --gen <generated tree> [--funcs 82E9B4F0]   apply
  py -3 msr_fences.py --gen <generated tree> --undo               restore the fences as emitted
  py -3 msr_fences.py --gen <generated tree> --check              count only
"""
import argparse
import glob
import os
import re
import sys

FENCE = '\tstd::atomic_thread_fence(std::memory_order_seq_cst);'
NEW = '\tREX_MSR_FENCE();  // jnx_msr'
MARK = '// jnx_msr'
PCH_BEGIN = '// ---- jnx msr_fences.py (begin) ----'
PCH_END = '// ---- jnx msr_fences.py (end) ----'
PCH_BLOCK = PCH_BEGIN + r'''
// mfmsr / mtmsrd's fence in the functions tools/msr_fences.py lists: -DREX_MSR_NO_FENCE drops it (the CAS inside
// the region stays a full barrier).
#if defined(REX_MSR_NO_FENCE)
#define REX_MSR_FENCE() ((void)0)
#else
#define REX_MSR_FENCE() std::atomic_thread_fence(std::memory_order_seq_cst)
#endif
''' + PCH_END + '\n'

RE_FUNC = re.compile(r'^DEFINE_REX_FUNC\(sub_([0-9A-F]{8})\)')
RE_MSR = re.compile(r'^\t// (mfmsr|mtmsrd) ')


def pch_set(pch, on):
    text = open(pch, encoding='utf-8', newline='').read()
    has = PCH_BEGIN in text
    nl = '\r\n' if '\r\n' in text else '\n'
    if on and not has:
        text = text.rstrip('\r\n') + nl + nl + PCH_BLOCK.replace('\n', nl)
        open(pch, 'w', encoding='utf-8', newline='').write(text)
    elif not on and has:
        a = text.index(PCH_BEGIN)
        b = text.index(PCH_END) + len(PCH_END)
        open(pch, 'w', encoding='utf-8', newline='').write(text[:a].rstrip('\r\n') + text[b:])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', required=True)
    ap.add_argument('--funcs', default='82E9B4F0')
    ap.add_argument('--undo', action='store_true')
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    d = os.path.join(a.gen, 'fifadll')
    files = sorted(glob.glob(os.path.join(d, 'fifadll_recomp.*.cpp')))
    pch = os.path.join(d, 'fifadll_pch.h')
    if not files or not os.path.exists(pch):
        sys.exit('no generated fifadll in ' + d)
    funcs = set(x.strip().upper() for x in a.funcs.split(',') if x.strip())
    total = 0
    seen = set()
    for f in files:
        text = open(f, encoding='utf-8', newline='').read()
        if a.check:
            total += text.count(MARK)
            continue
        if a.undo:
            if MARK in text:
                text = text.replace(NEW, FENCE)
                open(f, 'w', encoding='utf-8', newline='').write(text)
                total += 1
            continue
        if not any('DEFINE_REX_FUNC(sub_%s)' % n in text for n in funcs):
            continue
        nl = '\r\n' if '\r\n' in text else '\n'
        lines = text.split(nl)
        cur = None
        n = 0
        for i, line in enumerate(lines):
            m = RE_FUNC.match(line)
            if m:
                cur = m.group(1)
            if cur in funcs and RE_MSR.match(line) and i + 1 < len(lines) and lines[i + 1] == FENCE:
                lines[i + 1] = NEW
                n += 1
                seen.add(cur)
        if n:
            open(f, 'w', encoding='utf-8', newline='').write(nl.join(lines))
            total += n
    if a.check:
        print('msr_fences: %d fences behind REX_MSR_FENCE' % total)
    elif a.undo:
        pch_set(pch, False)
        print('msr_fences --undo: %d files restored' % total)
    else:
        pch_set(pch, True)
        print('msr_fences: %d fences in %s behind REX_MSR_FENCE' % (total, ', '.join(sorted(seen)) or 'nothing'))
        if funcs - seen:
            print('  listed without a fence: ' + ', '.join(sorted(funcs - seen)))


if __name__ == '__main__':
    main()
