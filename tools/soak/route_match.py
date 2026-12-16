"""Boot to a quick match on the virtual pad and play the first half: the route found on 2026-12-16 (language, title,
autosave notice, main menu START = quick match CRC vs HON, controller to the home side, Play Match). Logs the frame
rate every 10 s (log_fps_seconds) and the time of each step to out/soak/<run>/timeline.txt.

  python -P tools/soak/route_match.py <run> [minutes of play]
"""
import os
import random
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pad import BITS, ROOT, state, write  # noqa: E402
from soak import capture, find_window  # noqa: E402

import argparse
ap = argparse.ArgumentParser()
ap.add_argument('run')
ap.add_argument('minutes', type=float, nargs='?', default=6)
ap.add_argument('--cpu', action='store_true', help='CPU vs CPU: no side picked, Yes on the warning')
ap.add_argument('--stadium', type=int, default=0, help='RIGHT presses on STADIUM in the pre-match menu')
ap.add_argument('--weather', type=int, default=0, help='RIGHT presses on WEATHER')
ap.add_argument('--stop-at-prematch', action='store_true')
A = ap.parse_args()
run, minutes = A.run, A.minutes
out = os.path.join(ROOT, 'out', 'soak', run)
t0 = time.time()
tl = open(os.path.join(out if os.path.isdir(out) else ROOT, 'timeline.txt') if False else os.devnull, 'w')


def py(*args):
    subprocess.run([sys.executable, '-P', os.path.join(ROOT, 'tools', 'soak', 'pad.py'), *args], check=True,
                   capture_output=True)


def mark(what):
    line = f'{time.time() - t0:7.1f}s {what}'
    print(line, flush=True)
    tl.write(line + '\n')
    tl.flush()


def shot(name):
    _, pid = state()
    h = find_window(pid)
    img = capture(h) if h else None
    if img:
        img.resize((960, 540)).save(os.path.join(out, name + '.png'))
    return img


def wait_change(name, timeout, every=2.0):
    """Shots until the picture differs from the first one for the screens being loaded; returns seconds waited."""
    start = time.time()
    first = shot(name)
    while time.time() - start < timeout:
        time.sleep(every)
        img = shot(name)
        if img and first and sum(abs(a - b) for a, b in zip(img.resize((32, 18)).convert('L').getdata(),
                                                            first.resize((32, 18)).convert('L').getdata())) > 2000:
            return time.time() - start
    return None


py('start', run, '--log_fps_seconds=10')
os.makedirs(out, exist_ok=True)
tl = open(os.path.join(out, 'timeline.txt'), 'w')
mark('launched')
REF = os.path.join(ROOT, 'tools', 'soak', 'ref')


def small(img):
    return list(img.convert('L').resize((32, 18)).getdata())


def near(img, ref_name, limit=6000):
    from PIL import Image
    ref = small(Image.open(os.path.join(REF, ref_name + '.png')))
    return sum(abs(a - b) for a, b in zip(small(img), ref)) < limit


# Language screen (A confirms), title (START), autosave notice (A), main menu: each recognised from a reference shot
# (tools/soak/ref), checked every second from 10 s on.
time.sleep(10)
k = 0
while time.time() - t0 < 300:
    img = shot('boot')
    if img is None:
        time.sleep(1)
        continue
    if near(img, 'main_menu', 10000):
        break
    if near(img, 'language'):
        py('press', 'A')
        mark('language: A')
    elif near(img, 'autosave'):
        py('press', 'A')
        mark('autosave notice: A')
    elif near(img, 'title', 8000):
        py('press', 'START')
        mark('title: START')
    k += 1
    time.sleep(1)
mark('main menu')
py('press', 'START')  # quick match
time.sleep(8)
# The pre-match menu (stadium, weather) only comes after picking a side; for CPU vs CPU with settings, pick the home
# side, set them, back out with B and put the controller back in the middle.
settings = A.stadium or A.weather
if not A.cpu or settings:
    py('hold', '-32000', '0', '0.6')  # controller to the home side
    time.sleep(2)
py('press', 'A')
time.sleep(5)
shot('prematch')
mark('pre-match')
if settings:
    py('press', *(['DOWN'] * 5), *(['RIGHT'] * A.stadium), 'DOWN', *(['RIGHT'] * A.weather))
    time.sleep(1)
    shot('prematch_set')
    mark(f'stadium +{A.stadium}, weather +{A.weather}')
    if A.cpu:
        py('press', 'B')
        time.sleep(4)
        py('hold', '32000', '0', '0.6')  # controller back to the middle
        time.sleep(2)
        shot('sides_cpu')
        py('press', 'A')
        time.sleep(4)
    else:
        py('press', *(['UP'] * 6))
        time.sleep(1)
if A.cpu:  # "You have not selected a side... advance?" with No selected: Yes, then straight to loading
    shot('noside')
    py('press', 'UP', 'A')
    mark('CPU vs CPU: Yes')
if A.stop_at_prematch:
    sys.exit(0)
if not A.cpu:
    py('press', 'A')  # Play Match
mark('match loading')
for k in range(90):  # a shot every 2 s while the match loads and its intro plays
    time.sleep(2)
    shot(f'load_{k:02d}')
mark('load watch done')
rng = random.Random(7)
end = time.time() + minutes * 60
n = 0
while time.time() < end:
    lx, ly = rng.randint(-32000, 32000), rng.randint(-32000, 32000)
    r = rng.random()
    b = 0 if A.cpu else BITS['A'] if r < 0.25 else BITS['X'] if r < 0.35 else 0
    if A.cpu:
        lx = ly = 0
    for k in range(4):
        write(b if k == 0 else 0, lx, ly)
        time.sleep(0.5)
    n += 1
    if n % 15 == 0:
        shot(f'play_{int(time.time() - t0):04d}')
write()
mark('played')
py('stop')
mark('stopped')
