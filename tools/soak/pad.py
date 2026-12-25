"""Step-by-step virtual pad for the PC build (runtime option input_live_file), with no real keyboard.

  python -P tools/soak/pad.py start <run>          start the game (out/soak/<run>/), logging per-frame perf to perf.csv
  python -P tools/soak/pad.py press A [A DOWN ...]  press buttons one after another (0.2 s each, 0.8 s apart)
  python -P tools/soak/pad.py hold LX LY [secs]     push the left stick (-32767..32767) for secs
  python -P tools/soak/pad.py shot <name>           save the game window to out/soak/<run>/<name>.png
  python -P tools/soak/pad.py stop                  close the game started by start

Buttons: UP DOWN LEFT RIGHT START BACK LB RB A B X Y.
"""
import os
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from soak import ROOT, capture, find_window  # noqa: E402

LIVE = os.path.join(tempfile.gettempdir(), 'jnx_live.txt')  # no spaces: the cvar layer cuts a value at a space
STATE = os.path.join(ROOT, 'out', 'soak', 'current.txt')
BITS = {'UP': 0x1, 'DOWN': 0x2, 'LEFT': 0x4, 'RIGHT': 0x8, 'START': 0x10, 'BACK': 0x20, 'LB': 0x100, 'RB': 0x200,
        'A': 0x1000, 'B': 0x2000, 'X': 0x4000, 'Y': 0x8000}


def write(buttons=0, lx=0, ly=0):
    tmp = LIVE + '.tmp'
    with open(tmp, 'w') as f:
        f.write(f'{buttons:x} {lx} {ly} 0 0 0 0\n')
    for _ in range(50):  # the game opens the file every 20 ms; a replace at that moment is refused
        try:
            os.replace(tmp, LIVE)
            return
        except PermissionError:
            time.sleep(0.005)


def state():
    run, pid = open(STATE).read().split()
    return run, int(pid)


def main():
    cmd, args = sys.argv[1], sys.argv[2:]
    if cmd == 'start':
        run = args[0]
        out = os.path.join(ROOT, 'out', 'soak', run)
        os.makedirs(out, exist_ok=True)
        write()
        fwd = lambda p: p.replace('\\', '/')
        si = subprocess.STARTUPINFO()
        si.dwFlags = subprocess.STARTF_USESHOWWINDOW
        si.wShowWindow = 4
        p = subprocess.Popen([os.path.join(ROOT, 'out', 'pc', 'jabulaninx.exe'), '--gpu_plugin=xenos',
                              '--game_data_root=' + fwd(os.path.join(ROOT, 'assets', 'game_root')),
                              '--log_file=' + fwd(os.path.join(out, 'game.log')),
                              '--perf_log_csv=' + fwd(os.path.join(out, 'perf.csv')),
                              '--input_script=99999:Y', '--input_live_file=' + fwd(LIVE)] + args[1:],
                             cwd=os.path.join(ROOT, 'out', 'pc'), startupinfo=si,
                             stdout=open(os.path.join(out, 'stdout.txt'), 'w'), stderr=subprocess.STDOUT)
        open(STATE, 'w').write(f'{run} {p.pid}')
        print('started', p.pid)
    elif cmd == 'press':  # held 0.5 s: menus at a low frame rate read the pad seldom
        for b in args:
            write(BITS[b])
            time.sleep(0.5)
            write()
            time.sleep(0.8)
    elif cmd == 'hold':
        write(0, int(args[0]), int(args[1]))
        time.sleep(float(args[2]) if len(args) > 2 else 0.3)
        write()
    elif cmd == 'shot':
        run, pid = state()
        hwnd = find_window(pid)
        img = capture(hwnd) if hwnd else None
        if img is None:
            print('no window (process gone?)')
            return
        path = os.path.join(ROOT, 'out', 'soak', run, args[0] + '.png')
        img.resize((960, 540)).save(path)
        print(path)
    elif cmd == 'stop':
        run, pid = state()
        # A normal close first (WM_CLOSE), so the runtime finishes writing the shader and pipeline caches.
        subprocess.run(['taskkill', '/PID', str(pid)], capture_output=True)
        for _ in range(20):
            if str(pid) not in subprocess.run(['tasklist', '/FI', f'PID eq {pid}', '/NH'], capture_output=True,
                                              text=True).stdout:
                break
            time.sleep(0.5)
        else:
            subprocess.run(['taskkill', '/PID', str(pid), '/F'], capture_output=True)
        print('stopped', pid)


if __name__ == '__main__':
    main()
