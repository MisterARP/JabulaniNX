#!/usr/bin/env python3
"""Moves Renut's renderer (renut_nx_ultimate_base, laid out for Beautiful Katamari, XDK 2.0.5632) to FIFA World Cup
2010's game DLL (fifadllzf, XDK 2.0.9328): hook addresses, device offsets and guest data addresses (JabulaniNX,
2026-12-16).

Works on a copy: APP is the base's app/ folder, OUT a folder this script fills with a copy of app/src
(generated/renut_app/src, not versioned; the renderer's sources include each other from there). Only the renderer,
src/renut_engine/gpu, is rewritten; its gpu.cmake gets ${RENUT_APP_SRC_DIR} for the copy and ${RENUT_APP_DIR} for the
base's app/ (thirdparty, cmake, tools). The base itself is left as it is.

  1. Hooks: every BANJO_RENUT_HOOK* line of d3d/hooks/*.cpp at a Katamari address takes our address from
     renut_hook_map_fifawc2010.txt (`-`: BANJO_RENUT_UNHOOKED_*); Set/GetRenderStateHook<N> and
     Set/GetSamplerStateHook<N> take index N's setter or getter from the state tables (d3d_state_map.txt, written by
     d3d_state_tables.py). A hook address the map does not know is left unhooked and reported.
  2. Device offsets: literals on the lines renut_offset_sites.py lists (Katamari values >= 10944) move by ZONES below.
  3. Guest data: DATA below, anywhere in code.

Every zone and address was read in the recompiled DLL (generated/fifadll); the evidence is next to each entry.

  python -I tools/renut_port/renut_port_fifawc2010.py APP OUT STATE_MAP SITES [--report FILE]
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
    # The sampler state table, {getter, setter, default} x 20, 4 bytes after the render table's end: D3D_InitializeApiState
    # sub_82735EE8 walks it from 0x838EF970 (0x838EF96C made the device's SetSamplerState calls reach the getters,
    # so the game's filters never landed and every texture was point-sampled with 16:1 anisotropy)
    0x82AD9308: 0x838EF970,
}
# Hand-checked edits (file under renut_engine/gpu, the exact text, its replacement), applied after the rewrite.
FIXUPS = [
    # FIFA asks for D3DPRESENT_INTERVAL_ONE: 60 frames a second on the 360. Paced as "Off" it ran at the display's
    # refresh (144 on the owner's PC) and its simulation with it: the match clock ran more than twice as fast.
    ('../../katamari_keys.cpp',
     'const int fps = interval == 2 ? 30 :',
     'const int fps = interval == 1 ? 60 : interval == 2 ? 30 :'),
    # The Switch: libnx's default window, replaced here (its three functions), is in the game module, whose hidden
    # symbols rexglue_switch_link_module makes local: libnx's own default_window.o was linked as well, and the
    # renderer's nwindowGetDefault returned a window never created (dkSwapchainCreate failed at the first boot).
    # Default visibility keeps the three global. nwindowGetDefault is declared hidden first (switch.h), and a
    # redeclaration's attribute is ignored: it is defined under another C++ name with libnx's symbol name.
    ('../display_sync.cpp',
     'NWindow *nwindowGetDefault(void) { return &g_win; }',
     '__attribute__((visibility("default"))) NWindow *jnx_nwindow_get_default(void) __asm__("nwindowGetDefault");\n'
     'NWindow *jnx_nwindow_get_default(void) { return &g_win; }'),
    ('../display_sync.cpp', 'void __nx_win_init(void) {',
     '__attribute__((visibility("default"))) void __nx_win_init(void) {'),
    ('../display_sync.cpp', 'void __nx_win_exit(void) {',
     '__attribute__((visibility("default"))) void __nx_win_exit(void) {'),
    # The device's private words the render thread never reads end at the 64-byte boundary before the vertex
    # declaration: Katamari's 11776 (declaration at 11812) is 11968 here (declaration at 11992 = 0x2ED8). The count
    # of compared chunks follows from the layout (the snapshot's size differs too), so it is not pinned.
    ('backend/queued.cpp', 'kDeltaPrivateUnreadBegin = 10880, kDeltaPrivateUnreadEnd = 11776;',
     'kDeltaPrivateUnreadBegin = 10880, kDeltaPrivateUnreadEnd = 11968;  // (jabulaninx: 11776->11968)'),
    ('backend/queued.cpp', 'static_assert(kDeltaReadChunks.count == 39);',
     'static_assert(kDeltaReadChunks.count > 0 && kDeltaReadChunks.count < kDeltaAllChunks.count);  // (jabulaninx: 39 is Katamari\'s)'),
    # A RENUT_HOOK_BISECT build (JNX_RENUT_HOOK_BISECT) also logs each hook's first call: the order the game reaches
    # them, for a new game's first runs.
    ('banjo_renut_select.cpp', '''  if (!on)
    REXLOG_INFO("[renut] hook {} off: the game's own function runs (renut_hooks_off / renut_hooks_only)", name);''',
     '''  if (!on)
    REXLOG_INFO("[renut] hook {} off: the game's own function runs (renut_hooks_off / renut_hooks_only)", name);
  else
    REXLOG_INFO("[renut] hook {}: first call", name);  // (jabulaninx: the order of the first calls)'''),
    # ... and checks a guest pointer at each hook's entry (src/renut/jnx_renut_glue.cpp: jnx_renut_watch), logging the
    # hook at which it changed: which call corrupted a game object.
    ('banjo_renut_select.h', '''#if defined(RENUT_HOOK_BISECT)
#define BANJO_RENUT_HOOK_RUNS(subroutine)                                              \\
  ([] {''', '''#if defined(RENUT_HOOK_BISECT)
void JnxRenutWatch(const char *hook);  // (jabulaninx: src/renut/jnx_renut_glue.cpp)
#define BANJO_RENUT_HOOK_RUNS(subroutine)                                              \\
  (JnxRenutWatch(#subroutine), [] {'''),
    # XDK 2.0.9328 keeps the first release's unused second argument (r4, 64-bit) in D3D_LockResource, D3D_LockSurface
    # and D3D_Lock2DSurface, as ilomilo's 20209 (the base's note at LockResource_unused_hook): LockSurface passes its
    # r4 on to LockResource as r4 and the type as r5 (14), the flags and cache flags at +84 / +92; Lock2DSurface passes
    # r4-r6 through and its flags in r9. The two lock entry points that branch to Lock2DSurface keep it too:
    # D3DLineTexture_LockRect (r4 passed on, level r5) and D3DSurface_LockRect (r4 passed on, locked rect r5). Lock3D
    # and Volume_LockBox keep the base's form (Lock3D calls LockSurface with 0, 0).
    ('d3d/hooks/resource.cpp', 'BANJO_RENUT_HOOK(sub_827217A8, LockResource_hook);',
     'BANJO_RENUT_HOOK(sub_827217A8, LockResource_unused_hook);  // (jabulaninx: the unused r4 form)'),
    ('d3d/hooks/resource.cpp', 'BANJO_RENUT_HOOK(sub_827230A0, D3D_LockSurface_hook);',
     'BANJO_RENUT_HOOK(sub_827230A0, D3D_LockSurface_unused_hook);  // (jabulaninx: the unused r4 form)'),
    ('d3d/hooks/resource.cpp', 'BANJO_RENUT_HOOK(sub_82723178, D3D_Lock2DSurface_hook);',
     'BANJO_RENUT_HOOK(sub_82723178, D3D_Lock2DSurface_unused_hook);  // (jabulaninx: the unused r4 form)'),
    ('d3d/hooks/resource.cpp', 'BANJO_RENUT_HOOK(sub_82723908, D3DLineTexture_LockRect_hook);',
     'BANJO_RENUT_HOOK(sub_82723908, D3DLineTexture_LockRect_unused_hook);  // (jabulaninx: the unused r4 form)'),
    ('d3d/hooks/resource.cpp', 'BANJO_RENUT_HOOK(sub_82723DB8, D3DSurface_LockRect_hook);',
     'BANJO_RENUT_HOOK(sub_82723DB8, D3DSurface_LockRect_unused_hook);  // (jabulaninx: the unused r4 form)'),
    ('d3d/hooks/resource.cpp', '''// The lock entry points, which only pick the texture, slice and level.''',
     '''// jabulaninx: the two lock entry points of an XDK that keeps the unused argument (D3D_Lock2DSurface's r4, passed on).
void D3DLineTexture_LockRect_hook(u32 texture, u32 level, mapped_u32 locked_rect, mapped_u32 rect, u32 flags);
void D3DSurface_LockRect_hook(u32 surface, mapped_u32 locked_rect, mapped_u32 rect, u32 flags);
[[maybe_unused]] void D3DLineTexture_LockRect_unused_hook(u32 texture, u32 /*unused*/, u32 level,
                                                          mapped_u32 locked_rect, mapped_u32 rect, u32 flags) {
  D3DLineTexture_LockRect_hook(texture, level, locked_rect, rect, flags);
}
[[maybe_unused]] void D3DSurface_LockRect_unused_hook(u32 surface, u32 /*unused*/, mapped_u32 locked_rect,
                                                      mapped_u32 rect, u32 flags) {
  D3DSurface_LockRect_hook(surface, locked_rect, rect, flags);
}

// The lock entry points, which only pick the texture, slice and level.'''),
]

SUBS = {
    'sub_824C1C10': 'sub_82827470',  # GetCurrentThreadId (lwz r11,256(r13); lwz r3,332(r11); blr)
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
    app, out_src, state_map, sites_path = sys.argv[1:5]
    report_path = sys.argv[sys.argv.index('--report') + 1] if '--report' in sys.argv else None
    if os.path.exists(out_src):
        shutil.rmtree(out_src)
    shutil.copytree(os.path.join(app, 'src'), out_src)
    # Sources and shaders reach the base's vendored libraries by relative paths (../thirdparty): link that folder
    # next to the copy (a junction on Windows, which needs no privilege).
    third = os.path.join(os.path.dirname(os.path.abspath(out_src)), 'thirdparty')
    if not os.path.exists(third):
        target = os.path.abspath(os.path.join(app, 'thirdparty'))
        if os.name == 'nt':
            import subprocess
            subprocess.run(['cmd', '/c', 'mklink', '/J', third, target], check=True, stdout=subprocess.DEVNULL)
        else:
            os.symlink(target, third)
    out =os.path.join(out_src, 'renut_engine', 'gpu')
    # gpu.cmake: the copied sources, the base's other folders.
    cm = os.path.join(out, 'gpu.cmake')
    text = open(cm, encoding='utf-8').read()
    text = text.replace('${CMAKE_SOURCE_DIR}/src', '${RENUT_APP_SRC_DIR}').replace('${CMAKE_SOURCE_DIR}', '${RENUT_APP_DIR}')
    open(cm, 'w', encoding='utf-8').write(text)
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
    for rel, old, new in FIXUPS:
        path = os.path.join(out, rel)
        text = open(path, encoding='utf-8', newline='').read()
        if '\r\n' in text:
            old, new = old.replace('\n', '\r\n'), new.replace('\n', '\r\n')
        if text.count(old) != 1:
            problems.append(f'{rel}: fixup text found {text.count(old)} times: {old[:80]}')
            continue
        open(path, 'w', encoding='utf-8', newline='').write(text.replace(old, new))
        report.append(f'{rel}: fixup {old[:60]}')
    text = '\n'.join(report + ['', '# problems:'] + problems) + '\n'
    if report_path:
        open(report_path, 'w', encoding='utf-8').write(text)
    print(f'{len(report)} lines rewritten, {len(problems)} problems')
    for p in problems:
        print('  ' + p)


if __name__ == '__main__':
    main()
