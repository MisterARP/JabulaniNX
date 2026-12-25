#!/usr/bin/env python3
"""JabulaniNX: builds the port on this PC from the player's own copy of the game.

    python installer/build.py <your ISO, or its extracted folder> [--output <folder>] [--jobs N] [--no-lto]

What it makes contains the game's code: it is for your console only. Everything stays in out/ and output/. Each step
is skipped when its result is already there, so a stopped build goes on where it was. See docs/building.md.
"""
import argparse
import glob
import hashlib
import json
import lzma
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
import venv
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(HERE, 'lib'))
import patches  # noqa: E402
import xiso  # noqa: E402

GAME = json.load(open(os.path.join(HERE, 'game.json'), encoding='utf-8'))
BASE = os.path.join(ROOT, 'third_party', 'renut_nx_ultimate_base')
OUT = os.path.join(ROOT, 'out')
GEN = os.path.join(ROOT, 'generated')
XEX = os.path.join(ROOT, 'game')
TOOLS = os.path.join(OUT, 'host_tools')
SWITCH = os.path.join(OUT, 'switch')
SHADERS = os.path.join(OUT, 'renut_shader_dump')
EXE = '.exe' if os.name == 'nt' else ''
REQUIREMENTS = ['cmake==3.31.6', 'ninja==1.13.2', 'xxhash==4.1.0', 'backports.zstd==1.9.0']
STEPS = [('check', 'Check the game and this PC'), ('base', 'Get the base and apply the patches'),
         ('tools', 'Get the build tools'), ('codegen', 'Translate the game code to C++'),
         ('shaders', 'Translate the shaders'), ('cache', 'Compile the shader cache'),
         ('build', 'Build jabulaninx.nro'), ('package', 'Prepare the microSD folder')]
SHADER_COUNT = 357


class Problem(Exception):
    """Something the player can fix: the message says what."""


class Report:
    """Where the progress goes: the console here, the installer's page in install.py."""

    def step(self, name, title):
        print(f'\n== {title}', flush=True)

    def progress(self, done, total):
        pass

    def line(self, text):
        print(text, flush=True)


def sha256(blocks):
    h = hashlib.sha256()
    for b in blocks:
        h.update(b)
    return h.hexdigest()


def digest(*paths):
    """One hash of these files' contents, so a step runs again when what it reads changed."""
    h = hashlib.sha256()
    for p in sorted(paths):
        h.update(os.path.basename(p).encode() + b'\0')
        h.update(open(p, 'rb').read().replace(b'\r\n', b'\n'))
    return h.hexdigest()


class Builder:
    def __init__(self, source, output, jobs, lto, report):
        self.source = os.path.abspath(source)
        self.output = os.path.abspath(output)
        self.jobs = jobs
        self.lto = lto
        self.report = report
        self.python = sys.executable
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(('JNX_', 'BANJO_', 'PYTHON'))}
        self.env.update(PYTHONUTF8='1', PYTHONPATH=os.path.join(HERE, 'lib') if sys.version_info < (3, 14) else '')
        self.disc = None

    # --- helpers

    def run(self, args, cwd=None, env=None, watch=None):
        """Runs a command, its output into out/install.log and the report; the last lines go with an error."""
        tail = []
        os.makedirs(OUT, exist_ok=True)
        with open(os.path.join(OUT, 'install.log'), 'a', encoding='utf-8') as log:
            log.write('\n> ' + ' '.join(map(str, args)) + '\n')
            p = subprocess.Popen([str(a) for a in args], cwd=cwd, env={**self.env, **(env or {})}, text=True,
                                 encoding='utf-8', errors='replace', stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            for line in p.stdout:
                log.write(line)
                line = line.rstrip()
                tail = (tail + [line])[-15:]
                if watch:
                    watch(line)
            if p.wait() != 0:
                raise Problem(f'{os.path.basename(str(args[0]))} failed. The details are in out/install.log.\n'
                              + '\n'.join(tail))

    def stamp(self, name, value=None):
        path = os.path.join(OUT, 'stamps', name)
        if value is None:
            return open(path, encoding='utf-8').read() if os.path.isfile(path) else ''
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', encoding='utf-8') as f:
            f.write(value)

    def tool(self, name):
        return os.path.join(TOOLS, name + EXE)

    def names(self):
        if self.disc:
            return dict((n, s) for n, (_, s) in self.disc.files.items())
        out = {}
        for folder, _, files in os.walk(self.source):
            for f in files:
                path = os.path.join(folder, f)
                out[os.path.relpath(path, self.source).replace(os.sep, '/')] = os.path.getsize(path)
        return out

    # --- steps

    def check(self):
        if not os.path.exists(self.source):
            raise Problem(f'{self.source} does not exist. Check the path.')
        if os.path.isfile(self.source):
            try:
                self.disc = xiso.Xiso(self.source)
            except xiso.NotAnXboxDisc:
                raise Problem('This file is not an Xbox 360 disc image.')
        have = self.names()
        absent = [n for n in GAME['disc'] if n not in have]
        if any(n in absent for n in GAME['sha256']):
            raise Problem('This is not 2010 FIFA World Cup South Africa: default.xex or fifadllzf.xex is missing.')
        os.makedirs(XEX, exist_ok=True)
        for name, want in GAME['sha256'].items():
            data = b''.join(self.disc.blocks(name)) if self.disc else open(os.path.join(self.source, name), 'rb').read()
            if sha256([data]) != want:
                raise Problem(f'{name} is not the supported version (Title ID {GAME["title_id"]}, version 0.0.0.1, with '
                              'English and French). Another edition or a damaged copy does not work.')
            for_codegen = os.path.join(XEX, name)
            if not os.path.isfile(for_codegen) or open(for_codegen, 'rb').read() != data:
                open(for_codegen, 'wb').write(data)
        wrong = absent + [n for n, s in GAME['disc'].items() if n in have and have[n] != s]
        if wrong:
            raise Problem(f'This copy is incomplete or changed: {", ".join(wrong[:3])}'
                          + (f' and {len(wrong) - 3} more' if len(wrong) > 3 else '') + '.')
        for name in ('data0.big', 'data0.bh'):
            dest = os.path.join(XEX, name)
            if self.disc and (not os.path.isfile(dest) or os.path.getsize(dest) != have[name]):
                self.disc.extract(name, dest)
            elif not self.disc and os.path.abspath(dest) != os.path.join(self.source, name):
                shutil.copyfile(os.path.join(self.source, name), dest)
        self.report.line('Your copy is the supported version.')

        self.devkitpro = self.find_devkitpro()
        gcc = os.path.join(self.devkitpro, 'devkitA64', 'bin', 'aarch64-none-elf-g++' + EXE)
        version = subprocess.run([gcc, '-dumpversion'], capture_output=True, text=True).stdout.strip()
        self.report.line(f'devkitA64 GCC {version}' + ('' if version.startswith(('15.', '16.')) else
                         ' (GCC 16.1 and 15.2 build it; another version is not tested)'))
        free = shutil.disk_usage(ROOT).free
        if free < 15 << 30 and not os.path.isfile(os.path.join(SWITCH, 'jabulaninx.nro')):
            raise Problem(f'The build needs about 15 GB free and this drive has {free >> 30} GB.')
        if os.name == 'nt' and len(ROOT) > 70:
            raise Problem('This folder\'s path is too long for the compiler. Move it somewhere like C:\\JabulaniNX.')

    @staticmethod
    def find_devkitpro():
        places = [os.environ.get('DEVKITPRO', ''), 'C:/devkitPro', '/opt/devkitpro']
        for p in places:
            if p and os.path.isfile(os.path.join(p, 'devkitA64', 'bin', 'aarch64-none-elf-g++' + EXE)):
                for need, package in (('libnx/include/switch.h', 'switch-dev'), ('libnx/include/deko3d.h', 'deko3d')):
                    if not os.path.isfile(os.path.join(p, need)):
                        raise Problem(f'devkitPro is installed without {package}. In its MSYS2 terminal run: '
                                      f'pacman -S {package}')
                return os.path.abspath(p).replace('\\', '/')
        raise Problem('devkitPro is missing. Install it from devkitpro.org with its "Switch Development" option.')

    def base(self):
        files = glob.glob(os.path.join(ROOT, 'patches', 'renut_base', '*.patch'))
        want = GAME['base']['commit'] + ' ' + digest(*files)
        mark = os.path.join(BASE, '.jabulaninx_patches')
        if os.path.isfile(mark) and open(mark, encoding='utf-8').read() == want:
            return
        if os.path.exists(os.path.join(BASE, '.git')):
            raise Problem('third_party/renut_nx_ultimate_base is a git checkout, which this program does not change. '
                          'Apply patches/renut_base there (docs/building.md) and write this line to its '
                          f'.jabulaninx_patches file: {want}')
        url = f'https://codeload.github.com/{GAME["base"]["repository"]}/zip/{GAME["base"]["commit"]}'
        archive = os.path.join(OUT, 'downloads', f'base-{GAME["base"]["commit"][:12]}.zip')
        self.download(url, archive)
        fresh = BASE + '.new'
        for old in (fresh, BASE):
            if os.path.isdir(old):
                shutil.rmtree(old)
        with zipfile.ZipFile(archive) as z:
            top = z.namelist()[0].split('/')[0]
            if z.comment.decode() != GAME['base']['commit']:
                raise Problem('The downloaded base is not the expected version. Try again later.')
            items = z.infolist()
            for i, info in enumerate(items):
                rel = info.filename[len(top) + 1:]
                if rel and not info.is_dir():
                    path = os.path.normpath(os.path.join(fresh, rel))
                    if not path.startswith(fresh + os.sep):
                        raise Problem('The downloaded base has an unexpected path.')
                    os.makedirs(os.path.dirname(path), exist_ok=True)
                    with z.open(info) as src, open(path, 'wb') as dst:
                        shutil.copyfileobj(src, dst)
                self.report.progress(i + 1, len(items))
        for p in sorted(files):
            patches.apply(p, fresh)
        open(os.path.join(fresh, '.jabulaninx_patches'), 'w', encoding='utf-8').write(want)
        os.replace(fresh, BASE)

    def download(self, url, dest, expected=None):
        if os.path.isfile(dest) and (expected is None or sha256([open(dest, 'rb').read()]) == expected):
            return
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'JabulaniNX-installer'}),
                                        timeout=60) as r, open(dest + '.part', 'wb') as f:
                total, done = int(r.headers.get('Content-Length') or 0), 0
                while block := r.read(1 << 20):
                    f.write(block)
                    done += len(block)
                    self.report.progress(done, total)
        except OSError as e:
            raise Problem(f'A download failed ({e}). Check your connection and try again.')
        if expected and sha256([open(dest + '.part', 'rb').read()]) != expected:
            raise Problem(f'The download of {os.path.basename(dest)} is damaged. Try again.')
        os.replace(dest + '.part', dest)

    def tools(self):
        # Python packages, in a folder of their own
        folder = os.path.join(OUT, 'python')
        self.python = os.path.join(folder, 'Scripts' if os.name == 'nt' else 'bin', 'python' + EXE)
        want = ' '.join(REQUIREMENTS) + sys.version
        if self.stamp('python') != want or not os.path.isfile(self.python):
            venv.create(folder, with_pip=True, clear=True)
            self.run([self.python, '-m', 'pip', 'install', '--disable-pip-version-check', '--only-binary', ':all:',
                      *(r for r in REQUIREMENTS if sys.version_info < (3, 14) or 'zstd' not in r)])
            self.stamp('python', want)
        self.bin = os.path.dirname(self.python)
        self.env['PATH'] = self.bin + os.pathsep + self.env.get('PATH', '')
        # The programs that run on this PC. They hold nothing from the game: the project's CI builds them.
        names = ('rexglue', 'XenosRecomp', 'spirv-cross', 'uam', 'dxc')
        pack = GAME.get('host_tools', {}).get('windows' if os.name == 'nt' else sys.platform)
        if (not all(os.path.isfile(self.tool(n)) for n in names)
                or pack and self.stamp('host_tools') != pack['sha256']):
            if not pack and os.name == 'nt':
                raise Problem('The build tools for Windows are not published yet: they are still being tested. '
                              'See https://github.com/MisterARP/JabulaniNX for the current state.')
            if not pack:
                raise Problem('There are no ready-made build tools for this system: build them (docs/building.md) '
                              f'and put {", ".join(names)} in out/host_tools.')
            archive = os.path.join(OUT, 'downloads', os.path.basename(pack['url']))
            self.download(pack['url'], archive, pack['sha256'])
            with zipfile.ZipFile(archive) as z:
                z.extractall(TOOLS)
            self.stamp('host_tools', pack['sha256'])
        # where the base's build looks for them
        deko = os.path.join(BASE, 'out', 'deko3d_tools')
        dxc = os.path.join(BASE, 'app', 'thirdparty', 'reblue-XenosRecomp', 'thirdparty', 'dxc-bin')
        places = {self.tool('spirv-cross'): os.path.join(deko, 'spirv-cross-build', 'spirv-cross' + EXE),
                  self.tool('uam'): os.path.join(deko, 'uam-build', 'uam' + EXE)}
        if os.name == 'nt':
            places[self.tool('dxc')] = os.path.join(dxc, 'bin', 'x64', 'dxc.exe')
            places[os.path.join(TOOLS, 'dxcompiler.dll')] = os.path.join(dxc, 'bin', 'x64', 'dxcompiler.dll')
        else:
            places[self.tool('dxc')] = os.path.join(dxc, 'bin', 'x64', 'dxc-linux')
            places[os.path.join(TOOLS, 'libdxcompiler.so')] = os.path.join(dxc, 'lib', 'x64', 'libdxcompiler.so')
        for source, dest in places.items():
            if not os.path.isfile(dest) or digest(dest) != digest(source):
                os.makedirs(os.path.dirname(dest), exist_ok=True)
                shutil.copy2(source, dest)

    def codegen(self):
        config = os.path.join(ROOT, 'config', 'codegen')
        want = digest(self.tool('rexglue'), os.path.join(config, 'jabulani_manifest.toml'),
                      *glob.glob(os.path.join(config, 'overrides', '*.toml')), *(os.path.join(XEX, n) for n in GAME['sha256']))
        if self.stamp('codegen') == want and os.path.isfile(os.path.join(GEN, 'fifadll', 'sources.cmake')):
            return
        self.run([self.tool('rexglue'), 'codegen', '--ignore-stamp', 'jabulani_manifest.toml'], cwd=config)
        # a first check that the generated code is the one the optimised functions were made for
        self.run([self.python, os.path.join(ROOT, 'tools', 'native', 'hand_sources.py'), '--gen',
                  os.path.join(GEN, 'fifadll'), '--out', os.path.join(GEN, 'native', 'hand')])
        self.stamp('codegen', want)

    def shaders(self):
        work = os.path.join(BASE, 'out', 'deko3d_shaders')
        package = os.path.join(BASE, 'app', 'out', 'renut_switch')
        base_tools = os.path.join(BASE, 'tools')
        want = digest(self.tool('XenosRecomp'), self.tool('spirv-cross'), os.path.join(XEX, 'data0.big'),
                      *glob.glob(os.path.join(base_tools, '*.py')), os.path.join(HERE, 'lib', 'package_glsl.py'))
        if self.stamp('shaders') == want and os.path.isfile(os.path.join(package, 'deko3d_glsl.bin')):
            return
        for folder in (SHADERS, work):
            if os.path.isdir(folder):
                shutil.rmtree(folder)
        self.run([self.python, os.path.join(ROOT, 'tools', 'renut_port', 'fifa_shader_dump.py'), '--game', XEX, '--out',
                  SHADERS])
        found = len(glob.glob(os.path.join(SHADERS, '*.bin')))
        if found != SHADER_COUNT:
            raise Problem(f'{found} shaders found in data0.big instead of {SHADER_COUNT}: the copy may be damaged.')
        self.report.progress(1, 8)
        recomp = self.tool('XenosRecomp')
        common = os.path.join(BASE, 'app', 'thirdparty', 'reblue-XenosRecomp', 'XenosRecomp', 'shader_common.h')
        hlsl, spirv = os.path.join(work, 'early_alpha_hlsl'), os.path.join(work, 'spirv')
        table = os.path.join(OUT, 'shader_table', 'renut_gpu')
        for folder in (hlsl, spirv, package, table):
            os.makedirs(folder, exist_ok=True)
        # the pixel shaders' HLSL, its early alpha copies, then the table of all shaders with their SPIR-V
        self.run([recomp, SHADERS, os.path.join(work, 'pass1.cpp'), common, hlsl], env={'BANJO_HLSL_DUMP_ONLY': '1'})
        self.run([self.python, os.path.join(base_tools, 'renut_early_alpha.py'), hlsl])
        self.report.progress(2, 8)
        self.run([recomp, SHADERS, os.path.join(table, 'shader_cache.cpp'), common], env={'BANJO_HLSL_OVERRIDE': hlsl})
        self.report.progress(3, 8)
        # deko3d's own form: SPIR-V to GLSL for uam, optimised and packed
        self.run([self.python, os.path.join(base_tools, 'pgr3_no_fallthrough.py'), hlsl, '--hash-file',
                  os.path.join(base_tools, 'pgr3_no_fallthrough_hashes.txt')])
        self.run([recomp, SHADERS, os.path.join(work, 'shader_cache_deko3d.cpp'), common],
                 env={'BANJO_HLSL_OVERRIDE': hlsl, 'BANJO_DEKO3D_SPIRV_DIR': spirv})
        self.report.progress(4, 8)
        jobs = ['--jobs', self.jobs]
        self.run([self.python, 'tools/deko3d_shaders.py', '--spirv', spirv, '--out', work, '--no-uam', *jobs], cwd=BASE)
        self.report.progress(5, 8)
        self.run([self.python, 'tools/deko3d_glsl_opt.py', '--in', os.path.join(work, 'glsl'), '--out',
                  os.path.join(work, 'glsl_opt'), *jobs], cwd=BASE)
        self.report.progress(6, 8)
        self.run([self.python, os.path.join(HERE, 'lib', 'package_glsl.py'), 'tools/deko3d_shader_package.py', '--glsl',
                  os.path.join(work, 'glsl_opt'), '--out', package], cwd=BASE)
        self.report.progress(7, 8)
        self.run([self.python, 'tools/renut_switch_shader_cache.py', '--pc', os.path.join(OUT, 'shader_table')], cwd=BASE)
        self.stamp('shaders', want)

    def cache(self):
        packed = os.path.join(ROOT, 'config', 'shaders', 'pipeline_list.bin.xz')
        dest = os.path.join(OUT, 'deko3d_shaders.bin')
        want = self.stamp('shaders') + digest(packed, self.tool('uam'))
        if self.stamp('cache') == want and os.path.isfile(dest):
            return
        pipelines = os.path.join(OUT, 'pipeline_list.bin')
        open(pipelines, 'wb').write(lzma.open(packed).read())
        plain, trained = os.path.join(OUT, 'deko3d_shaders_v1.bin'), os.path.join(OUT, 'deko3d_shaders.dict')
        make = [self.python, 'tools/deko3d_variant_cache.py', '--generic', '--res-copies', '--list', pipelines,
                '--jobs', self.jobs]
        self.run([*make, '--out', plain], cwd=BASE)
        # the same cache again, compressed against a dictionary trained on it
        self.run([self.python, 'tools/deko3d_dksh_dict.py', plain, trained], cwd=BASE)
        self.run([*make, '--merge', plain, '--dksh-dict', trained, '--out', dest], cwd=BASE)
        self.stamp('cache', want)

    def build(self):
        cmake = os.path.join(self.bin, 'cmake' + EXE)
        if not os.path.isfile(os.path.join(SWITCH, 'build.ninja')) or self.stamp('build') != str(self.lto):
            self.run([cmake, '-S', ROOT, '-B', SWITCH, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
                      '-DCMAKE_TOOLCHAIN_FILE=' + os.path.join(BASE, 'tools', 'switch', 'cmake', 'switch-devkitA64.cmake'),
                      '-DDEVKITPRO=' + self.devkitpro, '-DJNX_USE_RENUT_BASE=ON', '-DJNX_RENUT_RENDERER=ON',
                      '-DREXGLUE_SWITCH_NVK=OFF', '-DREX_SWITCH_OPUS=OFF', '-DREXGLUE_SWITCH_LINK_MODULES=ON',
                      '-DJNX_RECOMP_DEBUG_INFO=none', f'-DJNX_SWITCH_LTO={"ON" if self.lto else "OFF"}',
                      f'-DJNX_SWITCH_LTO_JOBS={min(self.jobs, 4)}', '-DPython3_EXECUTABLE=' + self.python,
                      '-DPYTHON_EXECUTABLE=' + self.python], env={'DEVKITPRO': self.devkitpro})
            self.stamp('build', str(self.lto))
        count = re.compile(r'^\[(\d+)/(\d+)\]')

        def watch(line):
            if m := count.match(line):
                self.report.progress(int(m[1]), int(m[2]))
        self.run([cmake, '--build', SWITCH, '-j', self.jobs], env={'DEVKITPRO': self.devkitpro}, watch=watch)
        if not self.nro():
            raise Problem('The build ended without jabulaninx.nro. The details are in out/install.log.')

    @staticmethod
    def nro():
        found = glob.glob(os.path.join(SWITCH, '**', 'jabulaninx.nro'), recursive=True)
        return max(found, key=os.path.getmtime) if found else None

    def package(self):
        dest = os.path.join(self.output, 'switch', 'jabulaninx')
        os.makedirs(dest, exist_ok=True)
        shutil.copyfile(self.nro(), os.path.join(dest, 'jabulaninx.nro'))
        shutil.copyfile(os.path.join(OUT, 'deko3d_shaders.bin'), os.path.join(dest, 'deko3d_shaders.bin'))
        toml = os.path.join(dest, 'jabulaninx.toml')
        if not os.path.isfile(toml):  # never over the player's own settings
            source = open(os.path.join(ROOT, 'src', 'app', 'jnx_default_toml.h'), encoding='utf-8').read()
            with open(toml, 'w', encoding='utf-8', newline='\n') as f:  # the one the port writes itself
                f.write(re.search(r'R"JNXTOML\((.*?)\)JNXTOML"', source, re.S)[1])
        # Only the disc's own files, by name: a folder someone played from can also hold saves, a profile or logs.
        have = GAME['disc']
        missing = [n for n, s in have.items() if not os.path.isfile(os.path.join(dest, 'game_root', n))
                   or os.path.getsize(os.path.join(dest, 'game_root', n)) != s]
        need = sum(have[n] for n in missing)
        if shutil.disk_usage(dest).free < need + (1 << 28):
            raise Problem(f'The game data needs {need >> 30} GB more in {self.output}. The .nro is already there.')
        done = 0
        for name in missing:
            target = os.path.join(dest, 'game_root', *name.split('/'))
            if self.disc:
                self.disc.extract(name, target)
            else:
                os.makedirs(os.path.dirname(target), exist_ok=True)
                shutil.copyfile(os.path.join(self.source, *name.split('/')), target)
            done += have[name]
            self.report.progress(done, need)
        self.report.line(f'Ready: copy {os.path.join(self.output, "switch")} to the root of your microSD card. It holds '
                         'the game: do not share it.')

    def all(self, only=None):
        for name, title in STEPS:
            self.report.step(name, title)
            start = time.time()
            getattr(self, name)()
            self.report.line(f'done ({time.time() - start:.0f} s)')
            if name == only:
                break


def main():
    ap = argparse.ArgumentParser(description='Builds JabulaniNX from your own copy of the game.')
    ap.add_argument('source', help='your ISO, or the folder you extracted it to')
    ap.add_argument('--output', default=os.path.join(ROOT, 'output'))
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 4) - 1))
    ap.add_argument('--no-lto', action='store_true', help='a faster build that needs less memory and runs slower')
    ap.add_argument('--until', choices=[s[0] for s in STEPS], help='stop after this step')
    a = ap.parse_args()
    if sys.version_info < (3, 10):
        sys.exit('Python 3.10 or newer is needed.')
    try:
        Builder(a.source, a.output, a.jobs, not a.no_lto, Report()).all(a.until)
    except Problem as e:
        sys.exit(f'\n{e}')


if __name__ == '__main__':
    main()
