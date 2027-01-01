#!/usr/bin/env python3
"""JabulaniNX: the program that does the installer page's work on the player's PC: it takes the files the page hands over,
runs installer/build.py and copies the result to the microSD card. It answers this PC only (127.0.0.1), and only the
project's page or its own copy of it (web/).

    python installer/install.py            waits for the page; if none calls, it opens its own copy
"""
import http.server
import json
import os
import re
import shutil
import sys
import threading
import time
import urllib.parse
import urllib.request
import webbrowser

HERE = os.path.dirname(os.path.abspath(__file__))
if sys.version_info < (3, 10):
    sys.exit('Python 3.10 or newer is needed: https://www.python.org/downloads/')
sys.path.insert(0, HERE)
import build  # noqa: E402

PORT = 20100
PAGE = 'https://misterarp.github.io'
WEB = os.path.join(build.ROOT, 'web')
CARD_FOLDER = os.path.join(build.ROOT, 'output', 'switch', 'jabulaninx')
KINDS = {'.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css', '.json': 'application/json',
         '.svg': 'image/svg+xml', '.woff2': 'font/woff2'}
LOCK = threading.Lock()
STATE = {'job': None, 'step': None, 'done': 0, 'total': 0, 'finished': None, 'error': None, 'since': 0}
CALLED = threading.Event()


class Report(build.Report):
    def step(self, name, title):
        super().step(name, title)
        STATE.update(step=name, done=0, total=0)

    def progress(self, done, total):
        STATE.update(done=done, total=total)


def stay_awake(on):
    """Windows must not go to sleep in the middle of a build. It forgets this when the program ends."""
    if os.name == 'nt':
        import ctypes
        ctypes.windll.kernel32.SetThreadExecutionState(0x80000001 if on else 0x80000000)


def work(job, run):
    stay_awake(True)
    try:
        run()
        STATE['finished'] = job
    except build.Problem as e:
        STATE['error'] = str(e)
    except Exception as e:  # the page must say that it stopped, whatever it was
        STATE['error'] = f'{type(e).__name__}: {e}'
    if STATE['error']:
        print('\n' + STATE['error'], flush=True)
    stay_awake(False)
    STATE['job'] = None


def begin(job, run):
    with LOCK:
        if STATE['job']:
            return False
        STATE.update(job=job, step=None, done=0, total=0, finished=None, error=None, since=time.time())
    threading.Thread(target=work, args=(job, run), daemon=True).start()
    return True


def port(source=None):
    """Builds the port. source: for an update, the folder that has the disc's files, which are not copied again."""
    memory = build.memory_gb()
    build.Builder(source or os.path.join(CARD_FOLDER, 'game_root'), os.path.join(build.ROOT, 'output'), max(1, (os.cpu_count() or 4) - 1),
                  not memory or memory > 11, Report(), bool(source)).all()  # the last optimisation, at link time, needs about 9 GB


# --- the files the page hands over: the disc's own, by name and size, and the packages for the dlc folder

def place(name, size):
    """Where a file of the page goes, or None when it is not one the port uses."""
    if name.startswith('game_root/') and build.GAME['disc'].get(name[10:]) == size:
        return os.path.join(CARD_FOLDER, *name.split('/'))
    if re.fullmatch(r'dlc/[\w][\w .()\[\]-]{0,120}', name) and 0 < size < 4 << 30 and not name.endswith(('.', ' ')):
        return os.path.join(CARD_FOLDER, *name.split('/'))
    return None


def has(path, size):
    return os.path.isfile(path) and os.path.getsize(path) == size


def missing(folder=None):
    """The disc's files that a jabulaninx folder lacks."""
    return [n for n, s in build.GAME['disc'].items() if not has(os.path.join(folder or CARD_FOLDER, 'game_root', *n.split('/')), s)]


def kept():
    """The few files of the disc that a build reads, when this PC still has them from another one."""
    return build.XEX if all(has(os.path.join(build.XEX, n), build.GAME['disc'][n]) for n in build.NEEDED) else None


def extras():
    """The packages in the dlc folder: name, type (2 = downloadable content, 1 = squads) and ID, from their headers."""
    folder, out = os.path.join(CARD_FOLDER, 'dlc'), []
    for n in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
        with open(os.path.join(folder, n), 'rb') as f:
            head = f.read(0x364)
        if len(head) == 0x364 and head[:4] in (b'CON ', b'LIVE', b'PIRS') and not n.endswith('.part'):
            out.append({'name': n, 'type': int.from_bytes(head[0x344:0x348], 'big'), 'id': head[0x32C:0x340].hex()})
    return out


def ready():
    """This version is built. Without the disc's files in its folder it is an update, for a card that has them."""
    return (all(os.path.isfile(os.path.join(CARD_FOLDER, n)) for n in ('jabulaninx.nro', 'deko3d_shaders.bin'))
            and build.Builder.stamp(None, 'version') == build.GAME['version'])


# --- the microSD card

def cards():
    """The PC's removable drives, the ones that look like a Switch's first."""
    if os.name != 'nt':
        return []
    import ctypes
    kernel, out = ctypes.windll.kernel32, []
    for i in range(26):
        root = f'{chr(65 + i)}:\\'
        if kernel.GetLogicalDrives() >> i & 1 and kernel.GetDriveTypeW(root) == 2:
            try:
                usage = shutil.disk_usage(root)
            except OSError:  # a reader without a card
                continue
            out.append({'drive': root[:2], 'size': usage.total, 'free': usage.free,
                        'game': not missing(os.path.join(root, 'switch', 'jabulaninx')),
                        'switch': any(os.path.isdir(root + n) for n in ('Nintendo', 'atmosphere', 'switch'))})
    return sorted(out, key=lambda c: not c['switch'])


KEY = re.compile(r'(\w+)[ \t]*=[ \t]*("[^"\n]*"|[^#\s]+)')


def settings(old, new):
    """The new settings with what the player changed in the old ones: each version wrote all its defaults in the file, and
    those would keep this one from running with its own."""
    base = 'v0.9.9.toml' if 'jnx_unlock_match_types' in old else 'beta1.toml'
    was = dict(KEY.findall(open(os.path.join(HERE, base), encoding='utf-8').read()))
    mine = {k: v for k, v in (m.groups() for m in map(KEY.match, old.splitlines()) if m) if was.get(k) != v}
    for place in ('handheld', 'docked'):  # a picture size the player fixed stays fixed
        if f'banjo_renut_render_height_{place}' in mine:
            mine.setdefault(f'banjo_renut_dynamic_resolution_{place}', 'false')
    return '\n'.join(KEY.sub(lambda m: f'{m[1]} = {mine[m[1]]}' if m[1] in mine else m[0], line, count=1)
                     if KEY.match(line) else line for line in new.split('\n'))


def merge(card):
    """An older version's settings on the card become this one's. The old file stays beside it."""
    path, fresh = os.path.join(card, 'jabulaninx.toml'), os.path.join(CARD_FOLDER, 'jabulaninx.toml')
    if not os.path.isfile(path) or not os.path.isfile(fresh):
        return
    old, new = (open(p, encoding='utf-8', errors='replace').read() for p in (path, fresh))
    if 'jnx_upscaler' in old:  # 0.9.99's or later
        return
    with open(path + '.part', 'w', encoding='utf-8', newline='\n') as f:
        f.write(settings(old, new))
    os.replace(path, os.path.join(card, 'jabulaninx.old.toml'))
    os.replace(path + '.part', path)


def fill(root):
    """Copies the port to a card. What is already there with the same size stays, and so do the player's settings."""
    target, todo = os.path.join(root, 'switch', 'jabulaninx'), []
    for folder, _, names in os.walk(CARD_FOLDER):
        for n in names:
            source = os.path.join(folder, n)
            rel = os.path.relpath(source, CARD_FOLDER)
            dest, size = os.path.join(target, rel), os.path.getsize(source)
            keep = has(dest, size) if rel.startswith(('game_root', 'dlc')) else n == 'jabulaninx.toml' and os.path.isfile(dest)
            if not keep and not n.endswith('.part'):
                todo.append((source, dest, size))
    total, done = sum(t[2] for t in todo), 0
    STATE.update(step='card', done=0, total=total)
    if shutil.disk_usage(root).free < total + (64 << 20):
        raise build.Problem(f'The card needs {total / (1 << 30):.1f} GB free.')
    for source, dest, size in todo:
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(source, 'rb') as src, open(dest + '.part', 'wb') as dst:
            while block := src.read(4 << 20):
                dst.write(block)
                done += len(block)
                STATE['done'] = done
            dst.flush()
            os.fsync(dst.fileno())
        os.replace(dest + '.part', dest)
    # an older version's shaders would be used instead of this one's, and its index is of the replaced cache
    for name in ('deko3d_glsl.bin', 'deko3d_shaders.bin.idx'):
        if os.path.isfile(os.path.join(target, name)):
            os.remove(os.path.join(target, name))
    merge(target)


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *a):
        pass

    def head(self, code, kind, size):
        self.send_response(code)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(size))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Frame-Options', 'DENY')
        self.send_header('X-Content-Type-Options', 'nosniff')
        if self.headers.get('Origin') == PAGE:
            self.send_header('Access-Control-Allow-Origin', PAGE)
            self.send_header('Vary', 'Origin')
        self.end_headers()

    def answer(self, code, body):
        body = json.dumps(body).encode()
        self.head(code, 'application/json', len(body))
        self.wfile.write(body)

    def allowed(self):
        """No other site may use this: the host's name stops a renamed address, and the page's own header makes the
        browser ask first (do_OPTIONS) when the request comes from another site."""
        here = f'127.0.0.1:{self.server.server_port}'
        good = (self.headers.get('Host') == here and self.headers.get('X-JNX') == '1'
                and self.headers.get('Origin') in (None, PAGE, 'http://' + here))
        if good:
            CALLED.set()
        else:
            self.close_connection = True
            self.answer(403, {'error': 'not allowed'})
        return good

    def do_OPTIONS(self):
        good = self.headers.get('Origin') == PAGE and self.headers.get('Host') == f'127.0.0.1:{self.server.server_port}'
        self.send_response(204 if good else 403)
        if good:
            self.send_header('Access-Control-Allow-Origin', PAGE)
            self.send_header('Access-Control-Allow-Methods', 'GET, POST')
            self.send_header('Access-Control-Allow-Headers', 'X-JNX, Content-Type')
            self.send_header('Access-Control-Max-Age', '7200')
            self.send_header('Vary', 'Origin')
        self.send_header('Content-Length', '0')
        self.end_headers()

    def do_GET(self):
        path = self.path.split('?')[0]
        if path == '/state':
            if self.allowed():
                self.answer(200, {**STATE, 'now': time.time()})
        elif path == '/have':
            if self.allowed():
                self.answer(200, {'app': 'jabulaninx', 'missing': missing(), 'dlc': extras(), 'ready': ready(), 'kept': bool(kept()),
                                  'folder': os.path.join(build.ROOT, 'output', 'switch'),
                                  'free': shutil.disk_usage(build.ROOT).free})
        elif path == '/cards':
            if self.allowed():
                self.answer(200, cards())
        else:
            name = path.lstrip('/') or 'index.html'
            file = os.path.join(WEB, *name.split('/'))
            kind = KINDS.get(os.path.splitext(name)[1])
            if not kind or not re.fullmatch(r'[\w-]+(/[\w-]+)?\.\w+', name) or not os.path.isfile(file):
                self.answer(404, {'error': 'not found'})
                return
            data = open(file, 'rb').read()
            self.head(200, kind, len(data))
            self.wfile.write(data)

    def do_POST(self):
        if not self.allowed():
            return
        path, _, query = self.path.partition('?')
        try:
            length = int(self.headers.get('Content-Length') or 0)
            args = dict(urllib.parse.parse_qsl(query))
            if path == '/put':
                self.put(args['name'], int(args['at']), int(args['size']), length)
                return
            data = json.loads(self.rfile.read(min(length, 1 << 16)) or b'{}')
            if path == '/start':
                if data.get('update'):
                    drive = next((c['drive'] for c in cards() if c['game'] and c['drive'] == data.get('drive')), None)
                    source = kept() or drive and os.path.join(drive + '\\', 'switch', 'jabulaninx', 'game_root')
                    if not source:
                        self.answer(409, {'error': 'No card with the whole port was found.'})
                    else:
                        self.answer(*((200, {}) if begin('build', lambda: port(source)) else (409, {'error': 'It is already working.'})))
                elif absent := missing():
                    self.answer(409, {'error': f'{len(absent)} files of the disc are missing.'})
                else:
                    self.answer(*((200, {}) if begin('build', port) else (409, {'error': 'It is already working.'})))
            elif path == '/card':
                drive = str(data['drive'])
                card = next((c for c in cards() if c['drive'] == drive), None)
                if not card or not ready():
                    self.answer(409, {'error': 'That card is not there any more.'})
                elif missing() and not card['game']:
                    self.answer(409, {'error': 'This is only the update, and that card does not have the whole game.'})
                else:
                    self.answer(*((200, {}) if begin('card', lambda: fill(drive + '\\')) else (409, {'error': 'It is already working.'})))
            else:
                self.answer(404, {'error': 'not found'})
        except (ValueError, KeyError, TypeError):
            self.close_connection = True
            self.answer(400, {'error': 'bad request'})
        except OSError as e:
            self.close_connection = True
            self.answer(500, {'error': str(e)})

    def put(self, name, at, size, length):
        """One piece of a file, in order; the page may send a piece again when the connection dropped. The file gets its name
        when its last piece is in."""
        dest = place(name, size)
        if not dest or STATE['job'] or not 0 <= at <= at + length <= size:
            raise ValueError(name)
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        part = dest + '.part'
        if at and not os.path.isfile(part) and at + length == size and os.path.isfile(dest) and os.path.getsize(dest) == size:
            os.replace(dest, part)  # the last piece again: only its answer was lost
        if at and (not os.path.isfile(part) or os.path.getsize(part) < at):
            raise ValueError(name)
        with open(part, 'r+b' if at else 'wb') as f:
            f.seek(at)
            f.truncate()
            left = length
            while left:
                block = self.rfile.read(min(left, 1 << 20))
                if not block:
                    raise OSError('the page stopped sending')
                f.write(block)
                left -= len(block)
        if at + length == size:
            os.replace(part, dest)
        self.answer(200, {})


class Server(http.server.ThreadingHTTPServer):
    allow_reuse_address = os.name != 'nt'  # on Windows it would let two copies share the port


def main():
    url = f'http://127.0.0.1:{PORT}/'
    try:
        server = Server(('127.0.0.1', PORT), Handler)
    except OSError:
        try:  # another copy of this window
            with urllib.request.urlopen(urllib.request.Request(url + 'have', headers={'X-JNX': '1'}), timeout=5) as r:
                if json.load(r).get('app') == 'jabulaninx':
                    webbrowser.open(url)
                    return
        except (OSError, ValueError):
            pass
        sys.exit(f'Another program uses the port {PORT} of this PC. Close it and start again.')
    print('JabulaniNX: this window does the work. Keep it open and go back to the installer page.\n'
          'If you close it, open the same file again: it goes on where it was.\n', flush=True)

    def call():
        if not CALLED.wait(12):  # no page is waiting, or its browser does not let it talk to this PC
            webbrowser.open(url)
    if '--no-browser' not in sys.argv:
        threading.Thread(target=call, daemon=True).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
