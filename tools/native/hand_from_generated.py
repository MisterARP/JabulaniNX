#!/usr/bin/env python3
"""JabulaniNX: the starting text of a hand-written game function (src/native/jnx_hand_*.cpp), from the recompiled
function's own statements (the base's guide, docs/hand-and-machine-optimising-guide.md 3.2: start from the machine
copy's statements and rewrite the costly part).

Against localize_guest.py's copies (the registers a caller can see kept exact at every call and return), this text is
held to the ABI only, as the PC harness's ABI comparison checks it (tools/native/harness, JNX_NATIVE_HARNESS_HAND):
  - every register in a C++ local, the vector registers too, and nothing written back to the PPCContext but what a
    callee reads (r1, r3-r10) and, at the return, the stack pointer; the callees' r3 is read back. A caller keeps
    r1, r2, r13-r31, f14-f31, v64-v127 and the non-volatile condition fields, which the function's own saves and
    restores leave as they were: here they are never written at all.
  - the frame's register saves and restores (__savegprlr_*, __restgprlr_*, __savevmx_*, __restvmx_*) left out;
  - a stvlx128 / stvrx128 pair of one register at ea and ea + 16 (r31 = 16) as one 16-byte store of its reversed bytes:
    the same bytes in the same places (the costly part the guide names: two byte loops a store).

    python hand_from_generated.py --gen JabulaniNX/generated/fifadll --name jnxh_sub_X sub_X > out.cpp
"""
import argparse
import os
import re
import sys

os.environ['JNX_LOCALIZE_VECTORS'] = '1'
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import localize_guest as lg  # noqa: E402

SAVE_RE = re.compile(r'^\s*__(save|rest)(gprlr|vmx|fpr|gpr)_\d+\(ctx, base\);\s*$')
ARGS = ['r1', 'r3', 'r4', 'r5', 'r6', 'r7', 'r8', 'r9', 'r10']


def volatile(r):
    n = int(re.sub(r'\D', '', r) or 0)
    if r in ('ctr', 'xer'):
        return True
    if r.startswith('cr'):
        return n in (0, 1, 5, 6, 7)
    if r[0] == 'r':
        return n == 0 or 3 <= n <= 12
    if r[0] == 'f':
        return n <= 13
    return n <= 63  # v


def writes(text, r):
    """Whether the generated statements may write register r (an assignment to it, a store into it, its address)."""
    return any(re.search(rf'^\s*ctx\.{r}\.\w+(\[[^]]*\])? =', l) or re.search(rf'store\w*\(\s*(\([^)]*\))?\s*ctx\.{r}\.', l)
               or re.search(rf'&\s*ctx\.{r}\b', l) or re.search(rf'\bctx\.{r}\b[^;=]*(\+\+|--)', l)
               for l in text.split('\n'))


def blocks(body):
    """The body as (comment, lines) per guest instruction; labels and the prologue as their own blocks."""
    out, cur = [], [None, []]
    for line in body.split('\n'):
        s = line.strip()
        if s.startswith('// ') or lg.LABEL_RE.match(line):
            out.append(cur)
            cur = [s[3:] if s.startswith('// ') else None, [line]]
        else:
            cur[1].append(line)
    out.append(cur)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', required=True)
    ap.add_argument('--name', required=True)
    ap.add_argument('function')
    a = ap.parse_args()
    fn, body = lg.find_function(a.gen, a.function)
    bl = blocks(body)
    # stvlx / stvrx pairs
    pending = {}
    if os.environ.get('JNX_HAND_PAIR_ADJ') == '1':
        # an stvlx128 and a later stvrx128 of the same register with nothing between them that touches memory, branches,
        # calls, or names the register or the stvlx128's address registers: both stores at the stvrx128, as one 16-byte
        # store of the reversed bytes when the second address is the first plus 16 (checked when it runs), otherwise the
        # two byte loops as before (nothing between reads or writes memory, so moving the first store there is exact)
        for i in range(len(bl)):
            c = bl[i][0] or ''
            m = re.fullmatch(r'stvlx128 (v\d+),(r\d+),(r\d+)', c)
            if not m:
                continue
            v, regs_l = m.group(1), {m.group(2), m.group(3)} - {'r0'}
            for j in range(i + 1, min(i + 40, len(bl))):
                d = bl[j][0] or ''
                n = re.fullmatch(r'stvrx128 (v\d+),(r\d+),(r\d+)', d)
                if n and n.group(1) == v:
                    break
                text = '\n'.join(bl[j][1])
                if (bl[j][0] is None or 'REX_' in text or '(ctx, base)' in text or 'goto' in text or 'return' in text
                        or d.startswith(('stv', 'lv', 'b', 'dcb')) or
                        writes(text, v)):
                    j = None
                    break
            else:
                j = None
            if j is None:
                continue
            ea_l = [l for l in bl[i][1] if l.strip().startswith('ea = ')]
            ea_r = [l for l in bl[j][1] if l.strip().startswith('ea = ')]
            if len(ea_l) != 1 or len(ea_r) != 1:
                continue
            a_l, a_r = ea_l[0].strip()[5:-1], ea_r[0].strip()[5:-1]
            body_l = [l.replace(ea_l[0], '\tea = pair_eal;') for l in bl[i][1][1:]]
            body_r = bl[j][1][1:]
            bl[i][1] = [bl[i][1][0] + '  (stored with its stvrx128 below)', f'\tpair_eal = {a_l};']
            bl[j][1] = [bl[j][1][0] + '  (with the stvlx128 above)',
                        f'\t{{ const uint32_t eal = pair_eal, ear = {a_r};',
                        f'\tif (ear == eal + 16) {{ ea = eal; StoreReversed16(base, ea, ctx.{v}); }} else {{'] + \
                body_l + body_r + ['\t} }']
            bl[i][0] = bl[j][0] = '#paired'
    for b in bl:
        c = b[0] or ''
        if c == '#paired':
            continue
        m = re.fullmatch(r'stvlx128 (v\d+),r0,(r\d+)', c)
        if os.environ.get('JNX_HAND_NO_PAIR') == '1':
            continue
        if m:
            pending[(m.group(1), m.group(2))] = b
            b[1] = [b[1][0], f'\tea = ctx.{m.group(2)}.u32;', f'\tStoreReversed16(base, ea, ctx.{m.group(1)});']
            continue
        m = re.fullmatch(r'stvrx128 (v\d+),(r\d+),r31', c)
        if m:
            if (m.group(1), m.group(2)) not in pending:
                raise SystemExit(f'hand_from_generated: an stvrx128 with no stvlx128 before it: {c}')
            del pending[(m.group(1), m.group(2))]
            b[1] = [b[1][0] + '  (with the stvlx128 above: one 16-byte store)']
            continue
        if c.startswith(('stvlx', 'stvrx')) and os.environ.get('JNX_HAND_PAIR_ADJ') == '1':
            continue  # left as the generated byte loops
        if c.startswith(('stvlx', 'stvrx')):
            raise SystemExit(f'hand_from_generated: an unpaired store this tool does not know: {c}')
        if any(w in c for w in ('stvlx', 'stvrx')) or (c and c.split()[0] in ('stvewx', 'stvewx128')):
            raise SystemExit(f'hand_from_generated: {c}')
        # a register written between the pair would break it
        for (v, r) in list(pending):
            if c and re.match(rf'\S+ ({v}|{r}),', c) and not c.startswith('st'):
                raise SystemExit(f'hand_from_generated: {v} or {r} written between its stvlx128 and stvrx128: {c}')
    if pending:
        raise SystemExit(f'hand_from_generated: stvlx128 with no stvrx128: {list(pending)}')
    text = '\n'.join(l for b in bl for l in b[1])
    regs = sorted(set(lg.REG_RE.findall(text)), key=lambda r: (r[0], int(re.sub(r'\D', '', r) or 0)))
    fp_regs = [r for r in regs if r[0] in 'fv']
    lines = text.split('\n')
    out = []
    for line in lines:
        s = line.strip()
        if s.startswith('//') or not s:
            out.append(line)
            continue
        if SAVE_RE.match(line) and os.environ.get('JNX_HAND_FULL_SYNC') != '1':
            out.append(line.replace(s, f'/* {s} left out: the frame saves */'))
            continue
        m = lg.CALL_RE.match(line)
        if not m and 'REX_CALL_INDIRECT_FUNC(' in line:  # an indirect call (bctrl): a call like the others
            m = re.match(r'^(\s*)(.*)$', line)
        if m and 'REX_FUNC_PROLOGUE' not in line and 'StoreReversed16' not in line:
            indent, stmt = m.groups()
            # every volatile register both ways: the 360's whole-program build gives some callees conventions of
            # their own (a value kept in a volatile vector register across a call it knows, a result left in one)
            vol = [r for r in regs if volatile(r) or os.environ.get('JNX_HAND_FULL_SYNC') == '1']
            out.append(f'{indent}{{ ctx.r1 = L_r1; ' + ' '.join(f'ctx.{r} = L_{r};' for r in vol) + ' }')
            out.append(f'{indent}{stmt}')
            out.append(f'{indent}{{ ' + ' '.join(f'L_{r} = ctx.{r};' for r in vol) + ' }')
            continue
        line = lg.REG_RE.sub(lambda mm: f'L_{mm.group(1)}', line)
        fm = lg.FLUSH_RE.match(line)
        if fm:  # one mode (the Switch build): no switch to keep values from crossing; otherwise localize_guest's pins
            out.append('#if defined(REX_FPCR_ONE_MODE)')
            out.append(line)
            out.append('#else')
            out.append(lg.flush_switch(fm, [r for r in fp_regs if r[0] == 'f']))  # vectors: no pin (clang: no tied memory)
            out.append('#endif')
            continue
        if re.fullmatch(r'\s*return;\s*', line):
            indent = line[:len(line) - len(line.lstrip())]
            if os.environ.get('JNX_HAND_FULL_SYNC') == '1':
                out.append(f'{indent}' + ' '.join(f'ctx.{r} = L_{r};' for r in regs) + ' ctx.lr = lr0;')
            else:
                out.append(f'{indent}ctx.r1 = L_r1; ctx.r3 = L_r3; ctx.lr = lr0;')
        if re.search(r'\bctx\b(?!\.(fpscr|lr)\b)', line) and 'REX_FUNC_PROLOGUE' not in line:
            raise SystemExit(f'hand_from_generated: ctx in a form this tool does not know: {s}')
        out.append(line)
    decl = '\n'.join(f'\tauto L_{r} = ctx.{r};' for r in regs)
    callees = sorted(set(re.findall(r'\b(\w+)\(ctx, base\)', body)) - {c for c in re.findall(r'\b(__(?:save|rest)\w+)\(', body)})
    if os.environ.get('JNX_HAND_FULL_SYNC') == '1':
        callees = sorted(set(re.findall(r'\b(\w+)\(ctx, base\)', body)))
    print(f'// From {a.function} by tools/native/hand_from_generated.py: {len(regs)} registers in locals.')
    for c in callees:
        print(f'DECLARE_REX_FUNC({c});')
    print(f'extern "C" REX_FUNC({a.name}) {{')
    print('\tconst uint64_t lr0 = ctx.lr;')
    if 'pair_eal' in text:
        print('\tuint32_t pair_eal = 0;')
    print(decl)
    print('\n'.join(out))
    print('}')


if __name__ == '__main__':
    main()
