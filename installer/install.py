#!/usr/bin/env python3
"""JabulaniNX: the local installer's page, over installer/build.py. It is served to this PC only (127.0.0.1), with a
random token that every request must carry.

    python installer/install.py            opens the page
"""
import http.server
import json
import os
import secrets
import sys
import threading
import webbrowser

HERE = os.path.dirname(os.path.abspath(__file__))
if sys.version_info < (3, 10):
    sys.exit('Python 3.10 or newer is needed: https://www.python.org/downloads/')
sys.path.insert(0, HERE)
import build  # noqa: E402

TOKEN = secrets.token_urlsafe(24)
LOCK = threading.Lock()
STATE = {'running': False, 'step': None, 'done': 0, 'total': 0, 'finished': False, 'error': None, 'log': []}


class Report(build.Report):
    def step(self, name, title):
        super().step(name, title)
        STATE.update(step=name, done=0, total=0)

    def progress(self, done, total):
        STATE.update(done=done, total=total)

    def line(self, text):
        super().line(text)
        STATE['log'] = (STATE['log'] + [text])[-50:]


def work(source, output, lto):
    try:
        jobs = max(1, (os.cpu_count() or 4) - 1)
        build.Builder(source, output, jobs, lto, Report()).all()
        STATE['finished'] = True
    except build.Problem as e:
        STATE['error'] = str(e)
    except Exception as e:  # the page must say that it stopped, whatever it was
        STATE['error'] = f'{type(e).__name__}: {e}'
    if STATE['error']:
        print('\n' + STATE['error'], flush=True)
    STATE['running'] = False


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def answer(self, code, body, kind='application/json'):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(code)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Frame-Options', 'DENY')
        self.end_headers()
        self.wfile.write(body)

    def allowed(self):
        host = self.headers.get('Host', '')
        good = host == f'127.0.0.1:{self.server.server_port}' and \
            secrets.compare_digest(self.headers.get('X-Token', ''), TOKEN)
        if not good:
            self.answer(403, {'error': 'Reload the page the installer opened.'})
        return good

    def do_GET(self):
        path = self.path.split('?')[0]
        if path == '/':
            page = open(os.path.join(HERE, 'ui.html'), encoding='utf-8').read()
            steps = json.dumps([list(s) for s in build.STEPS]).replace('<', '\\u003c')
            self.answer(200, page.replace('"{{STEPS}}"', steps).encode(), 'text/html; charset=utf-8')
        elif path == '/state' and self.allowed():
            self.answer(200, STATE)
        elif path != '/state':
            self.answer(404, {'error': 'not found'})

    def do_POST(self):
        if not self.allowed():
            return
        if self.path != '/start':
            self.answer(404, {'error': 'not found'})
            return
        try:
            data = json.loads(self.rfile.read(min(int(self.headers.get('Content-Length') or 0), 1 << 16)))
            source = str(data['source']).strip().strip('"')
        except (ValueError, KeyError, TypeError):
            self.answer(400, {'error': 'Type the path of your ISO.'})
            return
        if not source or not os.path.exists(source):
            self.answer(400, {'error': 'There is no file or folder at that path.'})
            return
        with LOCK:
            if STATE['running']:
                self.answer(409, {'error': 'It is already working.'})
                return
            STATE.update(running=True, step=None, done=0, total=0, finished=False, error=None, log=[])
        threading.Thread(target=work, args=(source, os.path.join(build.ROOT, 'output'), not data.get('quick')),
                         daemon=True).start()
        self.answer(200, {})


def main():
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
    # the token goes after #, which browsers never send or log
    url = f'http://127.0.0.1:{server.server_port}/#{TOKEN}'
    print(f'JabulaniNX installer: {url}\nKeep this window open while it works. Close it to stop; the next start goes on '
          'where it was.', flush=True)
    if '--no-browser' not in sys.argv:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
