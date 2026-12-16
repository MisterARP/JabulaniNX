"""Lists the kernel/XAM imports of a XEX and checks each against the ReXGlue SDK of the reNut base:
implemented (REX_EXPORT), stub (REX_EXPORT_STUB*) or missing (no entry at all).

Usage: python -I imports_vs_sdk.py <sdk folder> <xex> <unpacked image .pe>
"""
import os
import re
import struct
import sys


def sdk_tables(sdk):
    ordinals = {}
    for mod in ('xboxkrnl', 'xam'):
        for line in open(os.path.join(sdk, 'src', 'kernel', mod, 'export_table.inc'), encoding='utf-8'):
            m = re.match(r'XE_EXPORT\(\s*(\w+),\s*(0x[0-9A-Fa-f]+),\s*(\w+),\s*(\w+)\)', line)
            if m:
                ordinals[(mod, int(m.group(2), 16))] = (m.group(3), m.group(4))
    impl, stub = set(), set()
    for root, _, files in os.walk(os.path.join(sdk, 'src')):
        for f in files:
            if not f.endswith(('.cpp', '.h', '.inc')):
                continue
            text = open(os.path.join(root, f), encoding='utf-8', errors='replace').read()
            impl.update(re.findall(r'REX_EXPORT\(\s*__imp__(\w+)', text))
            # Hand-written raw hooks register themselves with PPCFuncRegistrar.
            impl.update(re.findall(r'PPCFuncRegistrar\s+\w+\(\s*"__imp__(\w+)"', text))
            impl.update(re.findall(r'REX_HOOK_RAW\(\s*__imp__(\w+)', text))
            stub.update(re.findall(r'REX_EXPORT_STUB(?:_RETURN(?:_IF)?)?\(\s*__imp__(\w+)', text))
    return ordinals, impl, stub


def xex_imports(xex, image, base):
    d = open(xex, 'rb').read()
    nhdr = struct.unpack_from('>I', d, 20)[0]
    off = None
    for i in range(nhdr):
        key, val = struct.unpack_from('>II', d, 0x18 + i * 8)
        if key == 0x000103FF:
            off = val
    size, str_size, nlibs = struct.unpack_from('>III', d, off)
    names = [s.decode() for s in d[off + 12:off + 12 + str_size].split(b'\0') if s]
    p = off + 12 + str_size
    out = []
    for _ in range(nlibs):
        lib_size = struct.unpack_from('>I', d, p)[0]
        name_idx, count = struct.unpack_from('>HH', d, p + 0x24)
        lib = names[name_idx].split('.')[0].lower()
        for r in range(count):
            addr = struct.unpack_from('>I', d, p + 0x28 + r * 4)[0]
            val = struct.unpack_from('>I', image, addr - base)[0]
            kind = val >> 24
            if kind == 0:  # variable, or the record that heads a function thunk
                out.append((lib, val & 0xFFFF, 'var'))
            # kind 1 = the thunk of the function just listed
        p += lib_size
    return out


def main(sdk, xex, pe):
    ordinals, impl, stub = sdk_tables(sdk)
    image = open(pe, 'rb').read()
    base = 0x82000000 if 'default' in os.path.basename(xex) else 0x82300000
    rows = {'implemented': [], 'stub': [], 'missing': [], 'unknown ordinal': []}
    for lib, ordinal, _ in xex_imports(xex, image, base):
        ent = ordinals.get((lib, ordinal))
        if not ent:
            rows['unknown ordinal'].append(f'{lib}:{ordinal:#05x}')
            continue
        name, typ = ent
        if typ == 'kVariable':
            rows['implemented'].append(f'{lib}:{name} (variable)')
        elif name in impl:
            rows['implemented'].append(f'{lib}:{name}')
        elif name in stub:
            rows['stub'].append(f'{lib}:{name}')
        else:
            rows['missing'].append(f'{lib}:{name}')
    print(f'{os.path.basename(xex)}: ' + ', '.join(f'{k} {len(v)}' for k, v in rows.items()))
    for k in ('missing', 'unknown ordinal', 'stub'):
        for r in sorted(rows[k]):
            print(f'  {k:16s} {r}')


if __name__ == '__main__':
    main(*sys.argv[1:4])
