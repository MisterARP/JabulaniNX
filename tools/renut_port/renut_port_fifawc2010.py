#!/usr/bin/env python3
"""Moves Renut's renderer (renut_nx_ultimate_base, laid out for Beautiful Katamari, XDK 2.0.5632) to FIFA World Cup
2010's game DLL (fifadllzf, XDK 2.0.9328): hook addresses, device offsets and guest data addresses (JabulaniNX,
2026-12-16).

Works on a copy: SRC is the base's app/src/renut_engine/gpu, OUT a folder this script fills (generated/renut_gpu, not
versioned). The base itself is left as it is.

  1. Hooks: every BANJO_RENUT_HOOK* line of d3d/hooks/*.cpp at a Katamari address takes our address from
     renut_hook_map_fifawc2010.txt (`-`: BANJO_RENUT_UNHOOKED_*); Set/GetRenderStateHook<N> and
     Set/GetSamplerStateHook<N> take index N's setter or getter from the state tables (d3d_state_map.txt, written by
     d3d_state_tables.py). A hook address the map does not know is left unhooked and reported.
  2. Device offsets: literals on the lines renut_offset_sites.py lists (Katamari values >= 10944) move by ZONES below.
  3. Guest data: DATA below, anywhere in code.

Every zone and address was read in the recompiled DLL (generated/fifadll); the evidence is next to each entry.

  python -I tools/renut_port/renut_port_fifawc2010.py SRC OUT STATE_MAP SITES [--report FILE]
"""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
NUM = re.compile(r'(?<![0-9A-Za-z_.])(0x[0-9A-Fa-f]+|\d+)((?:u|U)?)(?![0-9A-Za-z_.])')

# Beautiful Katamari's device offset -> FIFA World Cup 2010's: (first, last, displacement, evidence).
ZONES = [
    (10944, 11763, 12, 'tentative, one pair: BlockUntilIdle sub_82733840 reads +11012 where XDK 2.0.5632 reads +11000; '
                       'Renut only has diagnostic chunk boundaries here'),
    (11764, 11812, 180, 'VertexDeclaration 11812 -> 11992 (SetVertexDeclaration sub_82728B78); the private render state '
                        'block starts with it (one word more after it in 9328)'),
    (11813, 13183, 184, 'qword 11816 -> 12000 (XenonGpu_Initialize), blend 11840/44 -> 12024/28, ColorWriteEnable '
                        '11852.. -> 12036.., ZEnable 11868 -> 12052, StencilEnable 11872 -> 12056, MinMipLevel 11968 -> '
                        '12152, ZFilter 11994 -> 12178, own declaration 12184 -> 12368 (InitializeApiState), byte 12179 -> '
                        '12363 (BeginVertices), IndexBuffer 0x308C -> 0x3144, RenderTargets 0x3090.., DepthStencil, '
                        'streams, textures, viewport 0x3160 -> 12824, ScissorRect, shaders 0x318C/90 -> 12868/72, '
                        'Predication 0x319C -> 12884 (SetPredication), 0x31A0..0x31AC, TilingSurfaces 0x31B0 -> 12904, '
                        'TileCount 0x31C4 -> 12924, TileRects 12928, TileOrigins 0x32B8 -> 13168 (BeginTiling, '
                        'Resolve), 0x336C/70/74/7C -> 13348/52/56/64 (BeginTiling, EndTiling)'),
    (13184, 13247, 192, 'clear color 0x3380 -> 13376 (16-byte aligned: 8 bytes of padding), ClearZ 0x3390 -> 13392, '
                        'ClearStencil 0x3394 -> 13396 (BeginTiling), InKickOff 13216 -> 13408 (KickOffSegment, '
                        'BlockOnFence), 13220 -> 13412 (RingBufferDeviceAllocate)'),
    (13248, 13470, 224, 'VerticesRingEnd 13428 -> 13652, 13440 -> 13664 (BeginVertices, DrawVerticesUP)'),
    (13471, 16800, 232, 'CommandBuffer 13492 -> 13724 and 13512/16 -> 13744/48 (KickOffSegment), display copy 13520 '
                        '-> 13752, 13584 -> 13816 (InitializePresentationParameters, Swap), PresentInterval 13572 -> 13804 '
                        '(InitializeApiState, SynchronizeToPresentationInterval), 13616 -> 13848 and ScalerParameters '
                        '13700 -> 13932 (Swap), auto surfaces 14800/04/08 -> 15032/36/40 (InitializePresentationParameters), '
                        'ring allocator 14888.. -> 15120.. (RingBufferDeviceAllocate), PresentFenceTag 14916 -> 15148 '
                        '(Swap), critical sections 14920/48 -> 15152/80 (device init), gamma ramp 14980 -> 15212 '
                        '(SetGammaRamp), SwapCount 16536 -> 16768 (Swap), GammaUpdateFlags 16684 -> 16916 (SetGammaRamp), '
                        'SideBuffer 16704 -> 16936 (Uninitialize)'),
    (21500, 21511, 232, 'FenceNoWrite 21508 -> 21740 (Swap)'),
    (21512, 21591, 236, 'display mode 21516.. -> 21752.. (InitializePresentationParameters), the -1 words 21532/36 -> '
                        '21768/72 and perf frequency 21560/64 -> 21796/21800 (device init sub_82736658)'),
    (21592, 21639, 240, '21592..21600 -> 21832..21840 (Swap)'),
    (21640, 22259, 1920, '21640 -> 23560 (Swap), the 41 -1 words 21672 -> 23592 (sub_8273FAC0: li r11,41), gamma '
                         'pending 22244/48 -> 24164/68 (SetGammaRamp)'),
    (22260, 22299, 1928, '22260 -> 24188 (Swap), BehaviorFlags 22264 -> 24192 (CreateDevice, InitializeApiState, '
                         'XenonGpu_Initialize)'),
]
EXPLICIT = {0x5700: 0x5F00}  # kDeviceAllocSize: CreateDevice allocates 24320 bytes (li r3,24320)
NOT_OFFSETS = {0x3FFF, 0x4000, 0x3C00, 0x2B00, 16383, 16384, 11776, 12000, 15000, 20000, 21119}
SKIP_FILES = {'shaders/host/ffx/ffx_a.h', 'banjo_renut_tuning.cpp', 'banjo_renut_record.cpp', 'render/pipeline.cpp', 'render/surfaces.cpp'}

# Beautiful Katamari's guest data -> FIFA World Cup 2010's (fifadllzf image, base 0x82300000).
DATA = {
    0x82AD93F8: 0x838EFAC8,  # the XDK build qword: 0x0002000024704000 (2.0.9328.0)
    0x82000750: 0x82300820,  # VdGlobalDevice's import record (0xFFCAE000); 0x8230081C is the system process's
    0x820FC1F8: 0x82326AF8,  # D3DCAPS9: GetDeviceCaps sub_82724B68 copies 304 bytes
    0x820FAEB4: 0x82326960,  # the full viewport: SetSurfaceInfo sub_82720020 passes it to SetViewport
    0x8315DFE0: 0x839B031C,  # XPhysicalAlloc's (sub_828265B8) no-large-pages flag
    0x820FA9D0: 0x82325BF8,  # the format table, u16 x 64 (bits per pixel in the low byte), texture layout functions
    0x8315E830: 0x839AE288,  # the HiZ owner: CreateSurface sub_82723BC0, D3DResource_Destroy sub_82721588
    0x82AD8E48: 0x838EF4B0,  # the render state table {getter, setter, default} x 101 (d3d_state_tables.py)
    0x82AD9308: 0x838EF96C,  # the sampler state table right after it, {default, getter, setter} x 20
}
SUBS = {
    'sub_824CAB98': 'sub_826566B8',  # XMemFree: device Release frees with lis r4,0xB180 / 0x2480 and bl to it
}

HOOK = re.compile(r'^(\s*)BANJO_RENUT_(UNHOOKED_)?(HOOK|HOOK_SHARED|HOOK_RAW|HOOK_RAW_SHARED)\((sub_[0-9A-F]{8})([,)])(.*)$')
STATE = re.compile(r'(Set|Get)(Render|Sampler)StateHook<(\d+)>')


def zone(v):
    if v in EXPLICIT:
        return EXPLICIT[v]
    for lo, hi, delta, _ in ZONES:
        if lo <= v <= hi:
            return v + delta
    return None


def load_hook_map():
    m = {}
    for line in open(os.path.join(HERE, 'renut_hook_map_fifawc2010.txt'), encoding='utf-8'):
        p = line.split(None, 2)
        if len(p) >= 2 and p[0].startswith('sub_'):
            m[p[0]] = None if p[1] == '-' else 'sub_' + p[1]
    return m


def load_states(path):
    rs, ss = {}, {}
    for line in open(path, encoding='utf-8'):
        a = re.findall(r'\b([0-9A-F]{8})\b', line)
        m = re.match(r'\s*(\d+) SetRenderState_', line)
        if m and len(a) >= 2:
            rs[int(m.group(1))] = ('sub_' + a[0], 'sub_' + a[1])  # set, get
        m = re.match(r'S\s*(\d+) SetSamplerState_', line)
        if m and len(a) >= 2:
            ss[int(m.group(1))] = ('sub_' + a[0], 'sub_' + a[1])
    return rs, ss


def main():
    src, out, state_map, sites_path = sys.argv[1:5]
    report_path = sys.argv[sys.argv.index('--report') + 1] if '--report' in sys.argv else None
    if os.path.exists(out):
        shutil.rmtree(out)
    shutil.copytree(src, out)
    hooks = load_hook_map()
    rs, ss = load_states(state_map)
    sites = {}
    for line in open(sites_path, encoding='utf-8'):
        rel, num = line.split(':', 2)[:2]
        sites.setdefault(rel, set()).add(int(num))
    report, problems = [], []
    for dirpath, _, files in os.walk(out):
        for name in files:
            if not name.endswith(('.cpp', '.h', '.inc')):
                continue
            path = os.path.join(dirpath, name)
            rel = os.path.relpath(path, out).replace('\\', '/')
            raw = open(path, encoding='utf-8', newline='').read()
            nl = '\r\n' if '\r\n' in raw else '\n'
            lines = raw.split(nl)
            changed = False
            for i, line in enumerate(lines):
                cut = line.find('//')
                head, tail = (line, '') if cut < 0 else (line[:cut], line[cut:])
                new, what = head, []
                m = HOOK.match(head)
                if m:
                    indent, unhooked, kind, sub, sep, rest = m.groups()
                    sm = STATE.search(rest)
                    if not rel.startswith('d3d/hooks/'):
                        target = None  # Beautiful Katamari's own code (guest/widescreen.cpp, photo_capture.cpp)
                    elif sm:
                        table = rs if sm.group(2) == 'Render' else ss
                        pair = table.get(int(sm.group(3)))
                        target = (pair[0] if sm.group(1) == 'Set' else pair[1]) if pair else None
                    elif sub in hooks:
                        target = hooks[sub]
                    else:
                        target = None
                        if not unhooked:
                            problems.append(f'{rel}:{i + 1}: {sub} not in the hook map, left unhooked')
                    if target:
                        new = f'{indent}BANJO_RENUT_{kind}({target}{sep}{rest}'
                        what.append(f'{sub}->{target}')
                    elif not unhooked:
                        new = f'{indent}BANJO_RENUT_UNHOOKED_{kind}({sub}{sep}{rest}'
                        what.append(f'{sub} unhooked')
                for old, new_va in DATA.items():
                    for s in ('0x%08X' % old, '0x%08x' % old):
                        if s in new:
                            new = new.replace(s, '0x%08X' % new_va)
                            what.append(f'{s}->0x{new_va:08X}')
                for old, new_sub in SUBS.items():
                    if old in new:
                        new = new.replace(old, new_sub)
                        what.append(f'{old}->{new_sub}')
                if (i + 1) in sites.get(rel, ()) and rel not in SKIP_FILES:
                    def sub_num(mm):
                        s, suffix = mm.group(1), mm.group(2)
                        hexa = s.lower().startswith('0x')
                        v = int(s, 16) if hexa else int(s)
                        if v in NOT_OFFSETS or not (10944 <= v < 22300 or v in EXPLICIT):
                            return mm.group(0)
                        k = zone(v)
                        if k is None:
                            problems.append(f'{rel}:{i + 1}: {s} has no zone: {line.strip()[:120]}')
                            return mm.group(0)
                        what.append(f'{s}->{("0x%X" % k) if hexa else k}')
                        return (('0x%X' % k) if hexa else str(k)) + suffix
                    new = NUM.sub(sub_num, new)
                if new != head:
                    lines[i] = new + (tail + ' ' if tail else '// ') + '(jabulaninx: ' + ', '.join(what) + ')'
                    changed = True
                    report.append(f'{rel}:{i + 1}: {", ".join(what)}')
            if changed:
                open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
    text = '\n'.join(report + ['', '# problems:'] + problems) + '\n'
    if report_path:
        open(report_path, 'w', encoding='utf-8').write(text)
    print(f'{len(report)} lines rewritten, {len(problems)} problems')
    for p in problems:
        print('  ' + p)


if __name__ == '__main__':
    main()
