"""Plays a match on the virtual pad (input_live_file) for --minutes: the left stick wanders, A (pass) / X (shoot) /
B now and then, and START is never pressed (no pause). A screenshot every --shot seconds goes to out/soak/<run>/.
Stops early if the game process ends."""
import argparse
import os
import random
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from pad import BITS, write, state, ROOT
from soak import capture, find_window


def alive(pid):
    q = subprocess.run(['tasklist', '/FI', f'PID eq {pid}', '/NH'], capture_output=True, text=True).stdout
    return str(pid) in q


ap = argparse.ArgumentParser()
ap.add_argument('--minutes', type=float, default=20)
ap.add_argument('--shot', type=int, default=30)
a = ap.parse_args()
run, pid = state()
out = os.path.join(ROOT, 'out', 'soak', run)
rng = random.Random(7)
t0 = time.time()
next_shot = 0
log = open(os.path.join(out, 'match_driver.txt'), 'w')
while time.time() - t0 < a.minutes * 60:
    if not alive(pid):
        log.write(f'{time.time() - t0:.0f}s process gone\n')
        break
    lx, ly = rng.randint(-32000, 32000), rng.randint(-32000, 32000)
    r = rng.random()
    b = BITS['A'] if r < 0.25 else BITS['X'] if r < 0.35 else BITS['B'] if r < 0.40 else 0
    for k in range(4):  # 2 s with this direction; a button held 0.5 s at the start
        write(b if k == 0 else 0, lx, ly)
        time.sleep(0.5)
    el = time.time() - t0
    if el >= next_shot:
        hwnd = find_window(pid)
        img = capture(hwnd) if hwnd else None
        if img:
            img.resize((960, 540)).save(os.path.join(out, f'match_{int(el):04d}.png'))
        next_shot += a.shot
    log.flush()
write()
log.write(f'{time.time() - t0:.0f}s done\n')
