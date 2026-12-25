#!/usr/bin/env python3
"""Re-encode the game's VP6 movies for the Switch's hardware video decoder (NVDEC).

The game keeps reading its own .vp6 files (their EA container interleaves the audio, SCHl/SCDl, with the video,
MV0K/MV0F, and the game's movie player times everything from them). Only the picture is replaced: the NRO's video hook
(src/native/jnx_video.cpp, jnx_video_backend = "nvdec") decodes frame N of the matching .jnxv file instead of the
game's VP6 frame N. So each .jnxv has exactly the frame count and frame rate of its .vp6.

The .jnxv file (little endian):
  header, 64 bytes: magic "JNXV0001", codec (1 = HEVC, 2 = H.264), width, height, frame count, fps numerator,
                    fps denominator, offset of the frame table, 16 bytes: the first VP6 key frame's first 16 bytes
                    (how the NRO recognises which video the game opened), 12 bytes reserved
  frame table, 16 bytes a frame: offset of the frame's access unit (u64), its size (u32), the size of the game's VP6
                    frame at the same index (u32; the NRO keeps its frame index in step with the game by it)
  the access units: Annex B, one a frame, no B-frames (decode order = display order), a key frame every 30 frames

Usage (reads the user's own copy of the game, writes only to --out, never into the repository):
  py -3 reencode_movies.py --movies <game_root>/data/movies --out <folder for the SD card> [--lang eng_us]
                           [--codec hevc|h264] [--crf 24] [--only NAME] [--max-frames N]
  --max-frames: a short sample (the first N frames) to check the tool; its .jnxv is not complete and says so.

The output goes to sdmc:/switch/jabulaninx/movies_hw/ on the SD card.
"""
from __future__ import annotations

import argparse
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

MAGIC = b"JNXV0001"
CODECS = {"hevc": 1, "h264": 2}


def parse_ea(path: Path):
    """The video frames of an EA movie: (width, height, fps_num, fps_den, [payload sizes], first key frame payload)."""
    data = path.read_bytes()
    off = 0
    sizes: list[int] = []
    first_key = b""
    width = height = 0
    fps_num, fps_den = 0, 1
    while off + 8 <= len(data):
        tag = data[off:off + 4]
        size = struct.unpack_from("<I", data, off + 4)[0]
        if size < 8 or off + size > len(data):
            raise ValueError(f"{path.name}: bad chunk {tag!r} at {off} (size {size})")
        payload = data[off + 8:off + size]
        if tag == b"MVhd":
            # "vp60", width u16, height u16, frame count u32, largest frame u32, fps numerator u32, denominator u32
            width, height = struct.unpack_from("<HH", payload, 4)
            fps_num, fps_den = struct.unpack_from("<II", payload, 16)
        elif tag in (b"MV0K", b"MV0F"):
            if tag == b"MV0K" and not first_key:
                first_key = payload[:16]
            sizes.append(len(payload))
        off += size
    if not sizes or not first_key or not width:
        raise ValueError(f"{path.name}: no VP6 video found")
    return width, height, fps_num, fps_den, sizes, first_key


def split_annexb(stream: bytes, codec: str) -> list[bytes]:
    """Access units of an Annex B stream, split at its access unit delimiters (the encoder writes one a frame)."""
    aud = (lambda h: (h >> 1) & 0x3F == 35) if codec == "hevc" else (lambda h: h & 0x1F == 9)
    starts = []
    i = 0
    n = len(stream)
    while True:
        i = stream.find(b"\x00\x00\x01", i)
        if i < 0 or i + 3 >= n:
            break
        if aud(stream[i + 3]):
            starts.append(i - 1 if i > 0 and stream[i - 1] == 0 else i)
        i += 3
    if not starts or starts[0] != 0:
        starts.insert(0, 0)
    return [stream[a:b] for a, b in zip(starts, starts[1:] + [n])]


def encode(ffmpeg: str, src: Path, codec: str, crf: int, max_frames: int, tmp: Path) -> bytes:
    out = tmp / ("v.hevc" if codec == "hevc" else "v.h264")
    cmd = [ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", str(src), "-map", "0:v:0", "-an",
           "-fps_mode", "passthrough", "-pix_fmt", "yuv420p"]
    if max_frames:
        cmd += ["-frames:v", str(max_frames)]
    if codec == "hevc":
        cmd += ["-c:v", "libx265", "-preset", "slow", "-crf", str(crf), "-profile:v", "main",
                "-x265-params", "bframes=0:aud=1:repeat-headers=1:keyint=30:min-keyint=30:scenecut=0:log-level=error"]
    else:
        cmd += ["-c:v", "libx264", "-preset", "slow", "-crf", str(crf), "-profile:v", "high", "-bf", "0",
                "-x264-params", "aud=1:repeat-headers=1:keyint=30:min-keyint=30:scenecut=0"]
    cmd += ["-f", codec if codec == "hevc" else "h264", str(out)]
    subprocess.run(cmd, check=True)
    return out.read_bytes()


def write_jnxv(dst: Path, codec: str, w: int, h: int, fps_num: int, fps_den: int, first_key: bytes,
               units: list[bytes], vp6_sizes: list[int]) -> None:
    count = len(units)
    table_off = 64
    data_off = table_off + 16 * count
    header = MAGIC + struct.pack("<7I", CODECS[codec], w, h, count, fps_num, fps_den, table_off)
    header += first_key.ljust(16, b"\0") + b"\0" * 12
    assert len(header) == 64
    table = bytearray()
    off = data_off
    for i, unit in enumerate(units):
        table += struct.pack("<QII", off, len(unit), vp6_sizes[i])
        off += len(unit)
    tmp = dst.with_suffix(".part")
    with tmp.open("wb") as f:
        f.write(header)
        f.write(table)
        for unit in units:
            f.write(unit)
    tmp.replace(dst)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--movies", required=True, type=Path, help="the game's data/movies folder (read only)")
    ap.add_argument("--out", required=True, type=Path, help="output folder (copy it to sdmc:/switch/jabulaninx/movies_hw)")
    ap.add_argument("--lang", default="eng_us", help="language suffix to keep (eng_us, fre_fr); 'all' for every file")
    ap.add_argument("--codec", choices=sorted(CODECS), default="hevc")
    ap.add_argument("--crf", type=int, default=24)
    ap.add_argument("--only", help="one movie, by its file name without .vp6")
    ap.add_argument("--max-frames", type=int, default=0, help="sample: only the first N frames")
    ap.add_argument("--ffmpeg", default=shutil.which("ffmpeg") or "ffmpeg")
    args = ap.parse_args()

    movies = args.movies.resolve()
    out = args.out.resolve()
    if out == movies or movies in out.parents:
        print("--out must not be inside the game's movies folder", file=sys.stderr)
        return 2
    files = sorted(movies.glob("*.vp6"))
    if args.only:
        files = [f for f in files if f.stem == args.only]
    elif args.lang != "all":
        files = [f for f in files if f.stem.endswith(args.lang) or not f.stem.endswith(("_eng_us", "_fre_fr"))]
    if not files:
        print("no movie selected", file=sys.stderr)
        return 2
    out.mkdir(parents=True, exist_ok=True)
    total_in = total_out = 0
    for src in files:
        w, h, fps_num, fps_den, sizes, first_key = parse_ea(src)
        with tempfile.TemporaryDirectory() as td:
            stream = encode(args.ffmpeg, src, args.codec, args.crf, args.max_frames, Path(td))
        units = split_annexb(stream, args.codec)
        want = min(len(sizes), args.max_frames) if args.max_frames else len(sizes)
        if len(units) != want:
            print(f"{src.name}: {len(units)} frames encoded, {want} expected: not written", file=sys.stderr)
            return 1
        dst = out / (src.stem + (".sample.jnxv" if args.max_frames else ".jnxv"))
        write_jnxv(dst, args.codec, w, h, fps_num, fps_den, first_key, units, sizes)
        size_in, size_out = src.stat().st_size, dst.stat().st_size
        total_in += size_in
        total_out += size_out
        print(f"{src.name}: {w}x{h}, {len(units)} frames at {fps_num}/{fps_den}, "
              f"{size_in / 1e6:.1f} MB -> {size_out / 1e6:.1f} MB ({dst.name})")
    print(f"{len(files)} movies: {total_in / 1e6:.1f} MB of .vp6 (video and audio) -> {total_out / 1e6:.1f} MB of .jnxv")
    return 0


if __name__ == "__main__":
    sys.exit(main())
