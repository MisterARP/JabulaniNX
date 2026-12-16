"""Boot to a quick match on the virtual pad and play the first half: the route found on 2026-12-16 (language, title,
autosave notice, main menu START = quick match, CPU vs CPU by default: no side picked, Yes on the warning; --human
puts the controller on the home side and presses Play Match). Logs the frame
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
ap.add_argument('minutes', type=float, nargs='?', default=2)
ap.add_argument('--human', action='store_true',
                help='pick the home side; the default is CPU vs CPU: no side picked, Up + A (Yes) on the warning')
ap.add_argument('--stadium', type=int, default=0, help='RIGHT presses on STADIUM in the pre-match menu')
ap.add_argument('--weather', type=int, default=0, help='RIGHT presses on WEATHER')
ap.add_argument('--stop-at-prematch', action='store_true')
ap.add_argument('--resume', action='store_true', help='the game is already on Play Match in the pre-match menu: press A from there')
ap.add_argument('--extra', default='', help='more runtime options, space separated')
A = ap.parse_args()
A.cpu = not A.human  # the owner's rule for test runs (2026-12-16): the machine plays both sides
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


def shot(name, full=False):
    _, pid = state()
    h = find_window(pid)
    img = capture(h) if h else None
    if img:
        (img if full else img.resize((960, 540))).save(os.path.join(out, name + '.png'))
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


if not A.resume:
    py('start', run, '--log_fps_seconds=10', *A.extra.split())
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
if A.resume:
    py('press', 'A')
else:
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
def green(img):
    px = img.convert('RGB').resize((32, 18)).getdata()
    return sum(1 for r, g, b in px if g > r + 15 and g > b + 15) * 100 // 576


# The load: a shot every 2 s; the first picture with the pitch ends the load, a long run of pitch (the intro over,
# play under way) ends the watch.
first_pitch, pitch_run, load_t0 = None, 0, time.time()
for k in range(120):
    time.sleep(2)
    img = shot(f'load_{k:03d}', full=True)
    g = green(img) if img else 0
    if g > 20 and first_pitch is None:
        first_pitch = time.time() - load_t0
        mark(f'pitch on screen: load took {first_pitch:.0f} s')
    pitch_run = pitch_run + 1 if g > 85 else 0
    if pitch_run >= 8:
        break
mark('load watch done')
intro = [f'load_{i:03d}' for i in range(k + 1)]  # the shots from the pitch's first frame to the match camera
rng = random.Random(7)
end = time.time() + minutes * 60
n, live = 0, True
while time.time() < end:
    lx, ly = rng.randint(-32000, 32000), rng.randint(-32000, 32000)
    r = rng.random()
    # Pass and shoot only while the wide match camera is up (mostly pitch on screen). A or X during a goal
    # celebration, a replay or a cut-scene skips it, and those are what the test should see.
    b = BITS['A'] if r < 0.25 else BITS['X'] if r < 0.35 else 0
    if A.cpu or not live:
        b = 0
    if A.cpu:
        lx = ly = 0
    for k in range(4):
        write(b if k == 0 else 0, lx, ly)
        time.sleep(0.5)
    n += 1
    img = shot(f'play_{int(time.time() - t0):04d}', full=True) if n % 5 == 0 else shot('_live')
    live = bool(img) and green(img) > 85
write()
mark('played')


def keep_key_shots():
    """The owner's rule (2026-12-16): every test match keeps 2 shots of the walk-out, 2 of the line-up and 5 of play,
    in out/soak/<run>/key, to compare with the emulated reference. The intro's shots (pitch on screen up to the match
    camera) are split in halves: the walk-out first, the line-up after; play's are spread over the half."""
    import shutil
    key = os.path.join(out, 'key')
    os.makedirs(key, exist_ok=True)
    have = lambda n: os.path.exists(os.path.join(out, n + '.png'))
    seen = [n for n in intro if have(n)]
    if first_pitch is not None:
        start = int(first_pitch // 2)
        seen = seen[start:] or seen
    half = len(seen) // 2
    pick = lambda lst, m: [lst[(i + 1) * len(lst) // (m + 1)] for i in range(m)] if len(lst) >= m else lst
    plays = sorted(f[:-4] for f in os.listdir(out) if f.startswith('play_') and f.endswith('.png'))
    groups = [('walkout', pick(seen[:half], 2)), ('lineup', pick(seen[half:], 2)), ('gameplay', pick(plays, 5))]
    for label, names in groups:
        for i, n in enumerate(names, 1):
            shutil.copy(os.path.join(out, n + '.png'), os.path.join(key, f'{label}_{i}.png'))
    mark('key shots: ' + ', '.join(f'{label} {len(names)}' for label, names in groups) + f' in {key}')


keep_key_shots()
py('stop')
mark('stopped')
