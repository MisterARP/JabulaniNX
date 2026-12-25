"""Menu soak test for the PC build, with no real keyboard: the presses go in through the runtime's input_script
(a virtual pad inside the game). The game window opens without taking the focus.

  python -P tools/soak/soak.py --name s2 --seconds 240 --seed 2

Output in out/soak/<name>/: game.log, exit.txt (crashcatch), script.txt, shot_*.png (the game window only, via
PrintWindow), stacks.txt if the picture stops changing for --freeze seconds (then the run ends).
"""
import argparse
import ctypes
import ctypes.wintypes as wt
import hashlib
import os
import random
import subprocess
import time

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32


def find_window(pid):
    found = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def cb(hwnd, _):
        p = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
        if p.value == pid and user32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    user32.EnumWindows(cb, 0)
    return found[0] if found else None


def capture(hwnd):
    r = wt.RECT()
    user32.GetClientRect(hwnd, ctypes.byref(r))
    w, h = r.right, r.bottom
    if w <= 0 or h <= 0:
        return None
    hdc = user32.GetDC(hwnd)
    mdc = gdi32.CreateCompatibleDC(hdc)
    bmp = gdi32.CreateCompatibleBitmap(hdc, w, h)
    gdi32.SelectObject(mdc, bmp)
    user32.PrintWindow(hwnd, mdc, 3)  # PW_CLIENTONLY | PW_RENDERFULLCONTENT

    class BIH(ctypes.Structure):
        _fields_ = [('biSize', wt.DWORD), ('biWidth', wt.LONG), ('biHeight', wt.LONG), ('biPlanes', wt.WORD),
                    ('biBitCount', wt.WORD), ('biCompression', wt.DWORD), ('biSizeImage', wt.DWORD),
                    ('biXPelsPerMeter', wt.LONG), ('biYPelsPerMeter', wt.LONG), ('biClrUsed', wt.DWORD),
                    ('biClrImportant', wt.DWORD)]
    bih = BIH(ctypes.sizeof(BIH), w, -h, 1, 32, 0, 0, 0, 0, 0, 0)
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(mdc, bmp, 0, h, buf, ctypes.byref(bih), 0)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(mdc)
    user32.ReleaseDC(hwnd, hdc)
    return Image.frombuffer('RGBA', (w, h), buf.raw, 'raw', 'BGRA', 0, 1).convert('RGB')


def make_script(seed, start, seconds):
    rng = random.Random(seed)
    # A moves into menus, the stick and the d-pad move in them, B backs out, the bumpers change tabs.
    weights = [('A', 30), ('LSUP', 10), ('LSDOWN', 12), ('LSLEFT', 7), ('LSRIGHT', 7), ('DOWN', 4), ('UP', 3),
               ('B', 12), ('LB', 3), ('RB', 3), ('START', 4), ('X', 1), ('Y', 1)]
    names = [w[0] for w in weights]
    ws = [w[1] for w in weights]
    t, out = start, []
    while t < start + seconds:
        out.append(f'{t:.1f}:{rng.choices(names, ws)[0]}')
        t += 0.6 + rng.random() * 0.9
    return ','.join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--name', required=True)
    ap.add_argument('--seconds', type=int, default=240)
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--boot', type=int, default=8, help='seconds after the first input poll before the first press')
    ap.add_argument('--shot', type=int, default=20)
    ap.add_argument('--freeze', type=int, default=45)
    ap.add_argument('--extra', default='')
    ap.add_argument('--no-cc', action='store_true', help='run without crashcatch, so stackdump can attach on a freeze')
    a = ap.parse_args()
    out = os.path.join(ROOT, 'out', 'soak', a.name)
    os.makedirs(out, exist_ok=True)
    script = make_script(a.seed, a.boot, a.seconds)
    open(os.path.join(out, 'script.txt'), 'w').write(script.replace(',', '\n'))
    fwd = lambda p: p.replace('\\', '/')
    cc_prefix = [] if a.no_cc else [os.path.join(ROOT, 'tools', 'crashcatch', 'crashcatch.exe'),
                                    os.path.join(out, 'crash.dmp')]
    cmd = cc_prefix + [os.path.join(ROOT, 'out', 'pc', 'jabulaninx.exe'), '--gpu_plugin=xenos',
           '--game_data_root=' + fwd(os.path.join(ROOT, 'assets', 'game_root')),
           '--log_file=' + fwd(os.path.join(out, 'game.log')), '--input_script=' + script] + a.extra.split()
    si = subprocess.STARTUPINFO()
    si.dwFlags = subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = 4  # SW_SHOWNOACTIVATE: shown, the focus stays where it is
    exitf = open(os.path.join(out, 'exit.txt'), 'w')
    cc = subprocess.Popen(cmd, cwd=os.path.join(ROOT, 'out', 'pc'), stdout=exitf, stderr=subprocess.STDOUT,
                          startupinfo=si)
    t0 = time.time()
    game_pid, hwnd = None, None
    last_hash, last_change, n = None, time.time(), 0
    verdict = 'alive at the end'
    while time.time() - t0 < a.seconds + a.boot + 40:
        time.sleep(a.shot)
        if cc.poll() is not None:
            verdict = 'process ended'
            break
        if not game_pid:
            q = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq jabulaninx.exe', '/FO', 'CSV', '/NH'],
                               capture_output=True, text=True).stdout.strip().split('\n')[0]
            game_pid = int(q.split('","')[1]) if '","' in q else None
        if game_pid and not hwnd:
            hwnd = find_window(game_pid)
        img = capture(hwnd) if hwnd else None
        if img:
            img.resize((640, 360)).save(os.path.join(out, f'shot_{n:03d}.png'))
            h = hashlib.md5(img.tobytes()).hexdigest()
            if h != last_hash:
                last_hash, last_change = h, time.time()
            elif time.time() - last_change > a.freeze:
                verdict = f'frozen: same picture for {int(time.time() - last_change)} s'
                with open(os.path.join(out, 'stacks.txt'), 'w') as f:
                    subprocess.run([os.path.join(ROOT, 'tools', 'crashcatch', 'stackdump.exe'), str(game_pid), '30'],
                                   stdout=f)
                break
        n += 1
    if cc.poll() is None and game_pid:
        subprocess.run(['taskkill', '/PID', str(game_pid), '/F'], capture_output=True)
        time.sleep(2)
    exitf.close()
    print(f'{a.name}: {verdict} after {int(time.time() - t0)} s')
    print(open(os.path.join(out, 'exit.txt')).read().strip()[:2000])


if __name__ == '__main__':
    main()
