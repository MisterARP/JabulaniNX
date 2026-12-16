#!/usr/bin/env python3
"""The Xenos shader containers of 2010 FIFA World Cup South Africa, for Renut's shader cache (RENUT_SHADER_DUMP_DIR).

Renut's translator builds its cache from <out>/{vs,ps}_<XXH3-64 of the container>.bin: the container as
D3DDevice_Create*Shader receives it (header and physical block), the name the renderer looks it up by. FIFA keeps
its shaders in EA BIG4 archives: data/fifarna/shader.big and shaderboot.big inside data0.big, each a "chunkzip"
(zlib chunks) of a BIG4 of shader files. Sources:
  - those archives in the game's data*.big (--all: every entry of every archive, slower);
  - the game DLL's image (--image, out/jabulani_image.fifadllzf.bin), for containers compiled into the code;
  - folders of containers a run captured (--dumps: the renderer's shader_capture/), copied as they are.

  python -I tools/renut_port/fifa_shader_dump.py --game ../assets/game_root --image ../out/jabulani_image.fifadllzf.bin
         --dumps ../out/pc/shader_capture --out ../out/renut_shader_dump

Needs the xxhash module. The scan is the base's tools/renut_shader_dump.py (find_shader_headers), repeated here.
"""
import argparse
import os
import re
import struct
import sys
import zlib

import xxhash

SHADER_MAGIC = re.compile(rb"\x10\x2a[\x0e\x10\x11]", re.S)


def find_shader_headers(data):
    """Offsets of the shader containers in data (4-byte aligned, magic 0x102A11xx, sizes and offsets consistent)."""
    found = []
    for m in SHADER_MAGIC.finditer(data):
        o = m.start()
        if o % 4 or o + 0x24 > len(data):
            continue
        virt, phys = struct.unpack_from(">II", data, o + 4)
        ct, dt, so = struct.unpack_from(">III", data, o + 0x10)
        if not (0x24 <= virt < 0x10000 and 0 < phys < 0x100000 and o + virt + phys <= len(data)):
            continue
        if ct >= virt or dt >= virt or not (0x24 <= so < virt - 8):
            continue
        poff, psize = struct.unpack_from(">II", data, o + so)
        if poff + psize != phys:
            continue
        found.append(o)
    return found


def big_entries(data):
    """(name, payload) of an EA BIG4 / BIGF archive (big-endian count, header size, offset/size pairs)."""
    if data[:4] not in (b"BIG4", b"BIGF"):
        return []
    count, header = struct.unpack_from(">II", data, 8)
    entries, o = [], 16
    for _ in range(count):
        off, size = struct.unpack_from(">II", data, o)
        end = data.index(b"\0", o + 8)
        entries.append((data[o + 8:end].decode("latin-1"), data[off:off + size]))
        o = end + 1
    return entries


def unchunkzip(data):
    """EA's chunkzip: 'chunkzip', the total size (big-endian), the chunk size, then zlib streams with their sizes."""
    if data[:8] != b"chunkzip":
        return data
    total = struct.unpack_from(">I", data, 8)[0]
    out, o = bytearray(), 12
    while len(out) < total:
        i = data.find(b"\x78\xda", o)
        if i < 0:
            raise ValueError("chunkzip: data ends before its size")
        d = zlib.decompressobj()
        out += d.decompress(data[i:])
        o = len(data) - len(d.unused_data)
    return bytes(out[:total])


def walk(name, data, everything, found, depth=0):
    """Containers of an archive's entry: archives inside archives, chunkzip undone."""
    data = unchunkzip(data)
    inner = big_entries(data)
    if inner:
        for sub, payload in inner:
            if everything or depth > 0 or "shader" in sub.lower():
                walk(name + "/" + sub, payload, everything, found, depth + 1)
        return
    if depth > 0:
        found.append((name, data))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", required=True, help="the game's folder (data*.big)")
    ap.add_argument("--image", action="append", default=[], help="a module image to scan too")
    ap.add_argument("--dumps", nargs="*", default=[], help="folders of captured containers")
    ap.add_argument("--out", required=True)
    ap.add_argument("--all", action="store_true", help="every archive entry, not only the shader archives")
    a = ap.parse_args()

    sources = []
    for big in sorted(f for f in os.listdir(a.game) if re.fullmatch(r"data\d+\.big", f, re.I)):
        with open(os.path.join(a.game, big), "rb") as f:
            walk(big, f.read(), a.all, sources)
    for image in a.image:
        with open(image, "rb") as f:
            sources.append((os.path.basename(image), f.read()))

    os.makedirs(a.out, exist_ok=True)
    written, seen, per_source = 0, set(), {}
    manifest = []
    for name, data in sources:
        for o in find_shader_headers(data):
            virt, phys = struct.unpack_from(">II", data, o + 4)
            blob = data[o:o + virt + phys]
            kind = "vs" if data[o + 3] & 1 else "ps"
            h = xxhash.xxh3_64_hexdigest(blob)
            if h in seen:
                continue
            seen.add(h)
            per_source[name] = per_source.get(name, 0) + 1
            path = os.path.join(a.out, "%s_%s.bin" % (kind, h))
            if not os.path.exists(path):
                with open(path, "wb") as f:
                    f.write(blob)
                written += 1
            manifest.append("%s_%s.bin,%s,0x%X" % (kind, h, name, o))
    for folder in a.dumps:
        for f in sorted(os.listdir(folder)):
            m = re.fullmatch(r"(vs|ps)_([0-9a-f]{16})\.bin", f)
            if not m or m.group(2) in seen:
                continue
            seen.add(m.group(2))
            with open(os.path.join(folder, f), "rb") as src:
                blob = src.read()
            if xxhash.xxh3_64_hexdigest(blob) != m.group(2):
                print("skipped %s: its hash is not its name" % f, file=sys.stderr)
                continue
            with open(os.path.join(a.out, f), "wb") as dst:
                dst.write(blob)
            written += 1
            per_source[folder] = per_source.get(folder, 0) + 1
            manifest.append("%s,%s," % (f, folder))
    with open(os.path.join(a.out, "manifest.csv"), "w", encoding="utf-8") as f:
        f.write("file,source,offset\n" + "\n".join(manifest) + "\n")
    for name, n in sorted(per_source.items()):
        print("%5d  %s" % (n, name))
    print("%d shaders, %d new files in %s" % (len(seen), written, a.out))


if __name__ == "__main__":
    main()
