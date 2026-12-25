#!/usr/bin/env python3
"""JabulaniNX: src/native/jnx_hand_mix_callers.cpp from the recompiled code (NRO big6, 2026-12-22).

Six of the EA mixer's functions end in the same loop (and sub_82FA90E8 runs two cascades of two biquads): every channel of a buffer through one biquad (sub_82F941E8 per
channel). Each hand-written copy is the generated function's own statements, with that loop replaced by a call to
jnx::mix::BiquadChannels (src/native/jnx_hand_mix.cpp: four channels at once where they can go), and the loop's
registers left as the loop leaves them. The script checks the loop's every statement against the pattern below and
stops on anything else.

    python mix_callers_from_generated.py --gen JabulaniNX/generated/fifadll --out JabulaniNX/src/native/jnx_hand_mix_callers.cpp
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import localize_guest as lg  # noqa: E402

FUNCS = ['sub_82FA0160', 'sub_82F9E470', 'sub_82FA0A50', 'sub_82FA02B8', 'sub_82FA0BA8', 'sub_82FABA20']

R = r'ctx\.r(\d+)'
LOOP = re.compile(
    r'(?P<label>loc_[0-9A-F]+):\n'
    r'\tctx\.r11\.u64 = REX_LOAD_U16\(ctx\.r(?P<ind>\d+)\.u32 \+ 14\);\n'
    r'\tctx\.r7\.s64 = 256;\n'
    r'\tctx\.r10\.u64 = REX_LOAD_U16\(ctx\.r(?P<outd>\d+)\.u32 \+ 14\);\n'
    r'\tctx\.r6\.u64 = ctx\.r(?P<co>\d+)\.u64;\n'
    r'\tctx\.r8\.s64 = int64_t\(ctx\.r11\.s32\) \* int64_t\(ctx\.r31\.s32\);\n'
    r'\tctx\.r11\.u64 = REX_LOAD_U32\(ctx\.r(?P=ind)\.u32 \+ 4\);\n'
    r'\tctx\.r9\.u64 = REX_LOAD_U32\(ctx\.r(?P=outd)\.u32 \+ 4\);\n'
    r'\tctx\.r5\.s64 = int64_t\(ctx\.r10\.s32\) \* int64_t\(ctx\.r31\.s32\);\n'
    r'\tctx\.r10\.u64 = __builtin_rotateleft64\(ctx\.r8\.u32 \| \(ctx\.r8\.u64 << 32\), 2\) & 0xFFFFFFFC;\n'
    r'\tctx\.r8\.u64 = __builtin_rotateleft64\(ctx\.r5\.u32 \| \(ctx\.r5\.u64 << 32\), 2\) & 0xFFFFFFFC;\n'
    r'\tctx\.r5\.u64 = ctx\.r10\.u64 \+ ctx\.r11\.u64;\n'
    r'\tctx\.r4\.u64 = ctx\.r8\.u64 \+ ctx\.r9\.u64;\n'
    r'\tctx\.r3\.u64 = ctx\.r(?P<st>\d+)\.u64;\n'
    r'\tctx\.lr = (?P<ret>0x[0-9A-F]+);\n'
    r'\tsub_82F941E8\(ctx, base\);\n'
    r'\tctx\.r11\.u64 = REX_LOAD_U8\(ctx\.r(?P<obj>\d+)\.u32 \+ 42\);\n'
    r'\tctx\.r31\.s64 = ctx\.r31\.s64 \+ 1;\n'
    r'\tctx\.r(?P=st)\.s64 = ctx\.r(?P=st)\.s64 \+ 16;\n'
    r'\tctx\.cr6\.compare<uint32_t>\(ctx\.r31\.u32, ctx\.r11\.u32, ctx\.xer\);\n'
    r'\tif \(ctx\.cr6\.lt\) goto (?P=label);\n')
# before the loop: the counter at 0 and the count checked (the loop is a do-while behind it)
PRE = re.compile(r'\tctx\.r31\.s64 = 0;\n(?:.*\n){0,4}?\tctx\.cr0\.compare<uint32_t>\(ctx\.r11\.u32, 0, ctx\.xer\);\n'
                 r'\tif \(ctx\.cr0\.eq\) goto loc_[0-9A-F]+;\n(?:.*\n){0,3}?$', re.M)


def strip_comments(body):
    return '\n'.join(l for l in body.split('\n') if not l.strip().startswith('//')) + '\n'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', required=True)
    ap.add_argument('--out', required=True)
    a = ap.parse_args()
    out = ['''// JabulaniNX (NRO big6, 2026-12-22): written by tools/native/mix_callers_from_generated.py from the recompiled code;
// do not edit by hand (run the script again). Six EA mixer functions whose last loop sends every channel of a buffer
// through one biquad: each the generated function's own statements, that loop replaced by jnx::mix::BiquadChannels
// (jnx_hand_mix.cpp: four channels at once, interleaved, where no channel writes what another reads or writes; else
// sub_82F941E8 per channel as the loop calls it), the loop's registers left as it leaves them (r31 the count, the state
// pointer past the last channel, r11 the count). Switched by jnx_hand_mix_callers (jnx_hand.cpp); checked against the
// originals on the PC harness.
#include "fifadll_pch.h"

#include "native/jnx_native_prelude.h"

#ifndef JNX_HAND_NAME
#define JNX_HAND_NAME(name) jnxh_##name
#endif

namespace jnx::mix {
uint32_t BiquadChannels(PPCContext& ctx, uint8_t* base, uint32_t inDesc, uint32_t outDesc, uint32_t countEa,
                        uint32_t fixedCount, uint32_t states, uint32_t co, uint32_t n, uint32_t retLr);
void BiquadCascade(PPCContext& ctx, uint8_t* base, uint32_t states, uint32_t in, uint32_t b1, uint32_t b2, uint32_t b3,
                   uint32_t co, uint32_t n);
}  // namespace jnx::mix
''']
    decls = set()
    bodies = []
    for fn in FUNCS:
        _, body = lg.find_function(a.gen, fn)
        body = strip_comments(body)
        ms = list(LOOP.finditer(body))
        if len(ms) != 1:
            raise SystemExit(f'{fn}: {len(ms)} biquad loops of the known form (want 1)')
        m = ms[0]
        if not PRE.search(body[:m.start()]):
            raise SystemExit(f'{fn}: no "r31 = 0, count == 0 skips" before the loop')
        label = m.group('label')
        rest = body[:m.start()] + body[m.end():]
        if re.search(r'\b' + label + r'\b', rest):
            raise SystemExit(f'{fn}: {label} reached from outside the loop')
        g = m.groupdict()
        rep = (f'\t{{\n'
               f'\t\tconst uint32_t count = jnx::mix::BiquadChannels(ctx, base, ctx.r{g["ind"]}.u32, ctx.r{g["outd"]}.u32, '
               f'ctx.r{g["obj"]}.u32 + 42, 0, ctx.r{g["st"]}.u32, ctx.r{g["co"]}.u32, 256, {g["ret"]});\n'
               f'\t\tctx.r{g["st"]}.u64 = ctx.r{g["st"]}.u32 + 16 * count;\n'
               f'\t\tctx.r31.u64 = count;\n'
               f'\t\tctx.r11.u64 = count;\n'
               f'\t}}\n')
        body = body[:m.start()] + rep + body[m.end():]
        for callee in re.findall(r'\b((?:sub_[0-9A-F]+|__\w+))\(ctx, base\)', body):
            decls.add(callee)
        bodies.append(f'// {fn}: the loop at {label}, sub_82F941E8 called from {g["ret"]}\n'
                      f'extern "C" REX_FUNC(JNX_HAND_NAME({fn})) {{{body}}}\n')
    # sub_82FA90E8: two cascades of two biquads over one input (A: input -> b1, B: b1 -> b2, C: input -> b1, D: b1 -> b3),
    # the four calls back to back with only their arguments between them: the first three calls dropped (their
    # arguments still set, so every register ends as after the fourth), the fourth replaced by jnx::mix::BiquadCascade
    fn = 'sub_82FA90E8'
    _, body = lg.find_function(a.gen, fn)
    body = strip_comments(body)
    calls = ['0x82FA91E8', '0x82FA9204', '0x82FA9220', '0x82FA923C']
    expect = (
        '\tctx.r6.s64 = ctx.r10.s64 + -28760;\n\tctx.r3.s64 = ctx.r31.s64 + 56;\n',
        '\tctx.r30.s64 = ctx.r26.s64 + -3072;\n', '\tctx.r29.s64 = ctx.r30.s64 + 1024;\n',
        '\tctx.r27.s64 = ctx.r29.s64 + 1024;\n', '\tctx.r5.u64 = ctx.r25.u64;\n\tctx.r26.u64',
        '\tctx.r10.s64 = -2087452672;\n',
        '\tctx.r5.u64 = ctx.r30.u64;\n\tctx.r6.s64 = ctx.r11.s64 + -28740;\n\tctx.r7.s64 = 256;\n\tctx.r4.u64 = ctx.r29.u64;\n\tctx.r3.s64 = ctx.r31.s64 + 72;\n',
        '\tctx.r4.u64 = ctx.r30.u64;\n\tctx.r6.s64 = ctx.r11.s64 + -28720;\n\tctx.r7.s64 = 256;\n\tctx.r5.u64 = ctx.r25.u64;\n\tctx.r3.s64 = ctx.r31.s64 + 88;\n',
        '\tctx.r7.s64 = 256;\n\tctx.r6.s64 = ctx.r11.s64 + -28700;\n\tctx.r5.u64 = ctx.r30.u64;\n\tctx.r4.u64 = ctx.r27.u64;\n\tctx.r3.s64 = ctx.r31.s64 + 104;\n')
    for e in expect:
        if body.count(e) != 1:
            raise SystemExit(f'{fn}: expected once: {e!r}')
    for i, ret in enumerate(calls):
        call = f'\tctx.lr = {ret};\n\tsub_82F941E8(ctx, base);\n'
        if body.count(call) != 1:
            raise SystemExit(f'{fn}: the call returning to {ret} not found once')
        if i < 3:
            body = body.replace(call, '')
        else:
            body = body.replace(call, '\tjnx::mix::BiquadCascade(ctx, base, ctx.r31.u32 + 56, ctx.r25.u32, ctx.r30.u32, '
                                      'ctx.r29.u32, ctx.r27.u32, uint32_t(ctx.r11.s64 + -28760), 256);\n')
    for callee in re.findall(r'\b((?:sub_[0-9A-F]+|__\w+))\(ctx, base\)', body):
        decls.add(callee)
    bodies.append(f'// {fn}: its four biquad calls (from 0x82FA91E8, 0x82FA9204, 0x82FA9220, 0x82FA923C) as one cascade\n'
                  f'extern "C" REX_FUNC(JNX_HAND_NAME({fn})) {{{body}}}\n')
    out += [f'DECLARE_REX_FUNC({d});' for d in sorted(decls)]
    out.append('')
    out += bodies
    open(a.out, 'w', encoding='utf-8', newline='\n').write('\n'.join(out))
    print(f'mix_callers_from_generated: {len(bodies)} functions')


if __name__ == '__main__':
    main()
