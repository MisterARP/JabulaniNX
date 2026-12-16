"""Names every render- and sampler-state function of the game DLL from Direct3D's own static state tables (JabulaniNX,
2026-12-16).

XDK 2.0.9328 keeps a table of {getter, setter, default} per render state (index = D3DRS value / 4, 0-9 unused) and,
right after it, {default, getter, setter} per sampler state. CreateDevice copies the setters and getters into the
device's call tables (+0x40 m_SetRenderStateCall ...; tools/debug/devscan.c dumps a running game's device). The index
order is Renut's kRenderStateFns / kSamplerStateFns (app/src/renut_engine/gpu/d3d/d3d_native_state.cpp) up to
HiStencilRef (93); 94-100 are states of this XDK that Katamari's list does not name.
Found the table by searching the image for the {GetZFunc, SetZFunc} pair that xdk_sigmatch's leads gave.

  python -I tools/renut_port/d3d_state_tables.py IMAGE STATE_CPP TABLE_ADDR [--base 82300000] > d3d_state_map.txt
"""
import re, struct, sys

image, cpp, table = sys.argv[1], sys.argv[2], int(sys.argv[3], 16)
base = int(sys.argv[sys.argv.index('--base') + 1], 16) if '--base' in sys.argv else 0x82300000
src = open(cpp).read().splitlines()


def split_top(code):
    """Splits on the commas outside template brackets (RsDepthControlField<11, 0x800 | 0x20000> is one entry)."""
    out, depth, cur = [], 0, ''
    for ch in code:
        depth += (ch == '<') - (ch == '>')
        if ch == ',' and depth == 0:
            out.append(cur)
            cur = ''
        else:
            cur += ch
    return out + [cur]


def parse(start):
    names = []
    for l in src[start:start + 200]:
        if l.strip().startswith('};'):
            break
        code, _, com = l.partition('//')
        toks = [t.strip() for t in split_top(code) if t.strip() and '{' not in t]
        if len(toks) == 1 and toks[0].startswith('RsDepthControlField') and com.strip():
            toks = ['Rs' + com.split()[-1]]
        names += toks
    return names


rs = parse([k for k, l in enumerate(src) if 'kRenderStateFns[' in l and '=' in l][0] + 1)
ss = parse([k for k, l in enumerate(src) if 'kSamplerStateFns' in l and '=' in l][0] + 1)
d = open(image, 'rb').read()
word3 = lambda i: struct.unpack('>III', d[table + 12 * i - base:table + 12 * i - base + 12])
for k in range(10, 101):
    g, s, df = word3(k)
    n = re.sub(r'<(\d+)>', r'\1', rs[k])[2:] if k < len(rs) and rs[k] != 'RsNone' else f'9328_{k}'
    print(f'{k:3} SetRenderState_{n:30} {s:08X}  GetRenderState_{n:30} {g:08X}  default {df:08X}')
for k in range(20):
    df, g, s = word3(101 + k)
    n = re.sub(r'<.*>', '', ss[k])[2:]
    print(f'S{k:2} SetSamplerState_{n:28} {s:08X}  GetSamplerState_{n:28} {g:08X}  default {df:08X}')
