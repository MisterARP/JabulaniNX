#!/usr/bin/env python3
"""JabulaniNX: "localized" native copies of recompiled guest functions (the base's tools/localize_native.py idea, in a
small form for a module's generated code).

A copy runs the recompiled function's own statements, word for word, with one difference: the guest registers it
mentions (rN, fN, vN, crN, ctr, xer) live in C++ locals instead of the PPCContext. The generated code reaches every
register through `ctx`, and since a guest store through `base` may alias `ctx` (the code is built with
-fno-strict-aliasing), GCC reloads registers from memory after every store. In locals they stay in machine registers.

Exactness: the statements are the same, so every value is computed the same way. The locals are copied from ctx at
entry, written back to ctx before every call and every return, and read again after every call: the PPCContext and
guest memory are, at each call and at the return, exactly what the original leaves. fpscr, lr and the context's other
fields stay in ctx.

The copy is the strong definition of sub_<addr>, which replaces the generated weak alias at link time; the original
stays reachable as __imp__sub_<addr> (validation, tools/native/harness).

    python localize_guest.py --gen JabulaniNX/generated/fifadll --out <file.cpp> sub_82F95048 [sub_... ...]
    python localize_guest.py ... --prefix local_ --no-override       (the harness: a differently named copy)
"""
import argparse
import os
import re
import sys

REG_RE = re.compile(r'\bctx\.((?:r|f|v)\d+|cr\d|ctr|xer)\b')
# Vector registers stay in the context unless asked: there are 128 of them and the host has 32, so a function that
# uses many (the per-voice DSP: 60+) became a wall of spills in locals; in the context they are loaded and stored
# where they are used, as the generated code does. JNX_LOCALIZE_VECTORS=1: vectors in locals too.
if os.environ.get('JNX_LOCALIZE_VECTORS', '0') != '1':
    REG_RE = re.compile(r'\bctx\.((?:r|f)\d+|cr\d|ctr|xer)\b')
CALL_RE = re.compile(r'^(\s*)([^;\n]*\bctx\s*,\s*base\b[^;\n]*;)\s*$')


def find_function(gen, name):
    pat = f'DEFINE_REX_FUNC({name})'
    for fn in sorted(os.listdir(gen)):
        if not re.fullmatch(r'\w+_recomp\.\d+\.cpp', fn):
            continue
        src = open(os.path.join(gen, fn), encoding='utf-8').read()
        k = src.find(pat + ' {')
        if k < 0:
            continue
        # the body: from the opening brace to its matching closing brace (the generated code has no braces in strings)
        i = src.index('{', k)
        depth = 0
        for j in range(i, len(src)):
            if src[j] == '{':
                depth += 1
            elif src[j] == '}':
                depth -= 1
                if depth == 0:
                    return fn, src[i + 1:j]
    raise SystemExit(f'localize_guest: {name} not found in {gen}')


FLUSH_RE = re.compile(r'^(\s*)ctx\.fpscr\.(enable|disable)FlushMode(Unconditional)?\(\);\s*$')


def pins(fp_regs):
    """An empty asm that takes every floating-point local (in a register: "+w" on AArch64, "+x" on x86) and every
    vector local (through memory: the generated code reaches them by address anyway), and memory itself: the compiler
    cannot move a computation of these registers, or a guest load, across it."""
    ops = [f'"+" REX_PIN_FP(L_{r}.f64)' if r[0] == 'f' else f'"+" REX_PIN_FP(L_{r})' for r in fp_regs]
    out = []
    for k in range(0, len(ops), 14):  # GCC: at most 30 operands, and a "+" counts twice
        out.append(f'__asm__ __volatile__("" : {", ".join(ops[k:k + 14])} : : "memory");')
    return ' '.join(out) or '__asm__ __volatile__("" : : : "memory");'


def flush_switch(m, fp_regs):
    """A switch of the host's flush-to-zero mode. The floating-point registers live in locals here, and a compiler
    moves arithmetic across a write of the FPCR / MXCSR freely (it is not a memory access): a product computed before
    the switch in the guest could be computed after it, in the other mode (a denormal flushed, or not). The original
    statement runs unchanged, in a branch taken only when it changes the mode, between two pins of every
    floating-point and vector local: on that path every value is complete before the switch, and nothing after it is
    computed earlier."""
    indent, kind, uncond = m.groups()
    call = f'ctx.fpscr.{kind}FlushMode{uncond or ""}();'
    pin = pins(fp_regs)
    if uncond:
        return f'{indent}{{ {pin} {call} {pin} }}'
    cond = '!ctx.fpscr.flushModeIsOn()' if kind == 'enable' else '!ctx.fpscr.flushModeIsOff()'
    return f'{indent}if ({cond}) [[unlikely]] {{ {pin} {call} {pin} }}'


PIN_ALL = os.environ.get('JNX_LOCALIZE_PIN_REGIONS', '0') != '1'  # region pin sets: see flush_pin_sets
LABEL_RE = re.compile(r'^\s*loc_\w+:')


def flush_pin_sets(lines, fp_regs):
    """For each flush-mode switch (by line), the floating-point and vector registers its pins must hold: those the code
    since the previous switch mentions (a value computed there cannot sink past this one) and those the code up to the
    next switch mentions (a computation there cannot rise above it: its inputs come out of the pin). A label since the
    previous switch is a way in from anywhere: then every register. Pinning all of them at every switch made the
    per-voice DSP (231 switches) five times its size."""
    switches = [i for i, l in enumerate(lines) if FLUSH_RE.match(l)]
    bounds = [-1] + switches + [len(lines)]
    mentioned, labelled = [], []
    for a, b in zip(bounds, bounds[1:]):
        seg = lines[a + 1:b]
        mentioned.append({r for l in seg if not l.strip().startswith('//') for r in REG_RE.findall(l) if r[0] in 'fv'})
        labelled.append(any(LABEL_RE.match(l) for l in seg))
    out = {}
    for k, ln in enumerate(switches):
        before = set(fp_regs) if labelled[k] else mentioned[k]
        chosen = before | mentioned[k + 1]
        out[ln] = [r for r in fp_regs if r in chosen]
    return out


def localize(name, body, out_name, override):
    regs = sorted(set(REG_RE.findall(body)), key=lambda r: (r[0], int(re.sub(r'\D', '', r) or 0)))
    sync_out = ' '.join(f'ctx.{r} = L_{r};' for r in regs)
    sync_in = ' '.join(f'L_{r} = ctx.{r};' for r in regs)
    fp_regs = [r for r in regs if r[0] in 'fv']
    lines = body.split('\n')
    pin_sets = flush_pin_sets(lines, fp_regs)
    out = []
    calls = 0
    for ln, line in enumerate(lines):
        stripped = line.strip()
        if stripped.startswith('//') or not stripped:
            out.append(line)
            continue
        m = CALL_RE.match(line)
        if m and 'REX_FUNC_PROLOGUE' not in line:
            indent, stmt = m.groups()
            stmt = REG_RE.sub(lambda mm: f'L_{mm.group(1)}', stmt)  # register arguments of a call (none in practice)
            out.append(f'{indent}{{ {sync_out} }}')
            out.append(f'{indent}{stmt}')
            out.append(f'{indent}{{ {sync_in} }}')
            calls += 1
            continue
        if re.search(r'\bctx\b(?!\.)', line) and 'REX_FUNC_PROLOGUE' not in line:
            raise SystemExit(f'localize_guest: {name}: ctx used in a form this tool does not know: {stripped}')
        line = REG_RE.sub(lambda mm: f'L_{mm.group(1)}', line)
        fm = FLUSH_RE.match(line)
        if fm:
            out.append(flush_switch(fm, fp_regs if PIN_ALL else pin_sets[ln]))
            continue
        if re.fullmatch(r'\s*return;\s*', line):
            indent = line[:len(line) - len(line.lstrip())]
            out.append(f'{indent}{{ {sync_out} }}')
        out.append(line)
    decl = '\n'.join(f'\tauto L_{r} = ctx.{r};' for r in regs)
    text = '\n'.join(out)
    # the body falls off its end only after a return or a tail call followed by return: add the sync anyway when the
    # last statement is not a return
    if not re.search(r'return;\s*$', text):
        text += f'\n\t{{ {sync_out} }}\n'
    callees = sorted(set(re.findall(r'\b(\w+)\(ctx, base\)', body)))
    head = ''.join(f'DECLARE_REX_FUNC({c});\n' for c in callees)
    if override:
        head += f'// The localized copy of {name}: replaces the generated weak alias.\n'
    head += f'extern "C" REX_FUNC({out_name}) {{\n'
    return head + decl + '\n' + text + '\n}\n', len(regs), calls


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--prefix', default='')
    ap.add_argument('--no-override', action='store_true')
    ap.add_argument('functions', nargs='+')
    a = ap.parse_args()
    parts = ['// Generated by JabulaniNX/tools/native/localize_guest.py from the recompiled code: not committed.\n'
             '#include "fifadll_pch.h"\n'
             '#include "native/jnx_native_prelude.h"\n']
    for name in a.functions:
        fn, body = find_function(a.gen, name)
        out_name = (a.prefix + name) if a.prefix else name
        text, nregs, ncalls = localize(name, body, out_name, not a.no_override)
        parts.append(f'// {name} (from {fn}): {nregs} registers in locals, {ncalls} calls synchronised\n' + text)
        print(f'localize_guest: {name}: {nregs} registers, {ncalls} calls ({fn})')
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    open(a.out, 'w', encoding='utf-8', newline='\n').write('\n'.join(parts))


if __name__ == '__main__':
    main()
