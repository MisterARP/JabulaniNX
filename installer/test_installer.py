#!/usr/bin/env python3
"""Tests of the installer's parts that need neither the game nor a compiler.

    python installer/test_installer.py
"""
import io
import json
import os
import struct
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build  # noqa: E402
import install  # noqa: E402
import patches  # noqa: E402
import xiso  # noqa: E402

S = xiso.SECTOR


def make_iso(path, files, partition=0):
    """A small disc image: every folder's entries as a chain to the right."""
    tree, blobs, free = {}, [], [64]
    for name, data in files.items():
        node = tree
        *folders, last = name.split('/')
        for f in folders:
            node = node.setdefault(f, {})
        node[last] = data

    def put(data):
        sector, free[0] = free[0], free[0] + max(1, -(-len(data) // S))
        blobs.append((sector, data))
        return sector, len(data)

    def folder(node):
        entries = [(n, *(folder(v) + (0x10,) if isinstance(v, dict) else put(v) + (0x80,))) for n, v in node.items()]
        out = b''
        for i, (name, sector, size, kind) in enumerate(entries):
            length = (14 + len(name) + 3) & ~3
            right = (len(out) + length) // 4 if i + 1 < len(entries) else 0
            entry = struct.pack('<HHIIBB', 0, right, sector, size, kind, len(name)) + name.encode()
            out += entry.ljust(length, b'\xff')
        return put(out)

    root = folder(tree)
    with open(path, 'wb') as f:
        f.seek(partition + 32 * S)
        f.write((xiso.MAGIC + struct.pack('<II', *root)).ljust(S - 20, b'\0') + xiso.MAGIC)
        for sector, data in blobs:
            f.seek(partition + sector * S)
            f.write(data)


class Installer(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.dir = folder.name

    def path(self, *names):
        return os.path.join(self.dir, *names)

    def test_disc_image(self):
        files = {'default.xex': b'x' * 5000, 'data/movies/a.vp6': b'movie', 'empty': b''}
        for partition in xiso.PARTITIONS[:3]:
            make_iso(self.path('a.iso'), files, partition)
            disc = xiso.Xiso(self.path('a.iso'))
            self.assertEqual({n: b''.join(disc.blocks(n)) for n in disc.files}, files)
            disc.f.close()

    def test_other_files_are_not_discs(self):
        open(self.path('a.iso'), 'wb').write(b'\0' * 200000)
        self.assertRaises(xiso.NotAnXboxDisc, xiso.Xiso, self.path('a.iso'))

    def test_a_disc_cannot_write_outside_its_folder(self):
        make_iso(self.path('a.iso'), {'..': b'x'})
        self.assertRaises(xiso.NotAnXboxDisc, xiso.Xiso, self.path('a.iso'))

    def test_patch_keeps_line_ends(self):
        open(self.path('f.txt'), 'wb').write(b'one\r\ntwo\r\nthree\r\n')
        open(self.path('a.patch'), 'wb').write(b'--- a/f.txt\n+++ b/f.txt\n@@ -1,3 +1,4 @@\n one\n-two\n+2\n+2b\n three\n'
                                               b'--- /dev/null\n+++ b/new.txt\n@@ -0,0 +1 @@\n+new\n')
        self.assertEqual(patches.apply(self.path('a.patch'), self.dir), 2)
        self.assertEqual(open(self.path('f.txt'), 'rb').read(), b'one\r\n2\r\n2b\r\nthree\r\n')
        self.assertEqual(open(self.path('new.txt'), 'rb').read(), b'new\n')
        self.assertRaises(SystemExit, patches.apply, self.path('a.patch'), self.dir)  # not twice

    def test_the_card_folder_is_clean(self):
        """Only the disc's files reach the card, even from a folder with someone's saves, settings and logs in it."""
        source, sdcard = self.path('source'), self.path('output')
        disc = {'default.xex': 3, 'data/ant.cbac': 4}
        for name, data in {'default.xex': b'xex', 'data/ant.cbac': b'data', 'user/save.dat': b's', 'jabulaninx.toml': b't',
                           'logs/rex/a.log': b'l', '$SystemUpdate/su': b'u'}.items():
            os.makedirs(os.path.dirname(os.path.join(source, name)), exist_ok=True)
            open(os.path.join(source, name), 'wb').write(data)
        out = self.path('work')
        os.makedirs(os.path.join(out, 'switch'))
        open(os.path.join(out, 'switch', 'jabulaninx.nro'), 'wb').write(b'nro')
        open(os.path.join(out, 'deko3d_shaders.bin'), 'wb').write(b'cache')
        old = build.OUT, build.SWITCH, build.GAME
        self.addCleanup(lambda: (setattr(build, 'OUT', old[0]), setattr(build, 'SWITCH', old[1]),
                                 setattr(build, 'GAME', old[2])))
        build.OUT, build.SWITCH, build.GAME = out, os.path.join(out, 'switch'), {**build.GAME, 'disc': disc}
        build.Builder(source, sdcard, 1, True, build.Report()).package()
        found = sorted(os.path.relpath(os.path.join(d, f), sdcard).replace(os.sep, '/')
                       for d, _, names in os.walk(sdcard) for f in names)
        app = 'switch/jabulaninx/'
        self.assertEqual(found, sorted(app + n for n in (
            'jabulaninx.nro', 'jabulaninx.toml', 'deko3d_shaders.bin', 'game_root/default.xex', 'game_root/data/ant.cbac')))
        self.assertIn('frame_cap', open(os.path.join(sdcard, app, 'jabulaninx.toml'), encoding='utf-8').read())

    def test_an_update_leaves_the_game_out(self):
        source, output, out = self.path('source'), self.path('output'), self.path('work')
        os.makedirs(source)
        os.makedirs(os.path.join(out, 'switch'))
        for name in (os.path.join(out, 'switch', 'jabulaninx.nro'), os.path.join(out, 'deko3d_shaders.bin')):
            open(name, 'wb').write(b'x')
        with mock.patch.multiple(build, OUT=out, SWITCH=os.path.join(out, 'switch')):
            build.Builder(source, output, 1, True, build.Report(), update=True).package()
        self.assertEqual(sorted(os.listdir(os.path.join(output, 'switch', 'jabulaninx'))),
                         ['deko3d_shaders.bin', 'jabulaninx.nro', 'jabulaninx.toml'])

    def test_an_update_keeps_only_the_settings_the_player_changed(self):
        new = 'jnx_gpu_boost = true   # handheld\nframe_cap = "Off"\njnx_new = 1\n'
        old = 'jnx_gpu_boost = false\nframe_cap = "Game"  # mine\ngone = 3\n'  # the first is beta 1's own value
        self.assertEqual(install.settings(old, new), 'jnx_gpu_boost = true   # handheld\nframe_cap = "Game"\njnx_new = 1\n')

    def test_an_update_from_0_9_9_gets_the_new_defaults(self):
        text = open(os.path.join(build.ROOT, 'src', 'app', 'jnx_default_toml.h'), encoding='utf-8').read()
        new = text.split('JNXTOML(', 1)[1].split(')JNXTOML', 1)[0]
        old = open(os.path.join(build.HERE, 'v0.9.9.toml'), encoding='utf-8').read()
        self.assertEqual(install.settings(old, new), new)
        fixed = install.settings(old.replace('height_handheld = 720', 'height_handheld = 540'), new)
        self.assertIn('\nbanjo_renut_render_height_handheld = 540', fixed)
        self.assertIn('\nbanjo_renut_dynamic_resolution_handheld = false', fixed)

    def test_compile_jobs_fit_the_memory(self):
        self.assertEqual([build.compile_jobs(11, gb) for gb in (0, 4, 8, 16, 24, 64)], [11, 1, 1, 2, 4, 11])

    def test_page_and_builder_accept_the_same_disc(self):
        page = json.load(open(os.path.join(build.ROOT, 'web', 'game.json'), encoding='utf-8'))
        self.assertEqual(page, {k: build.GAME[k] for k in ('sha256', 'disc', 'packs')})


class Put(unittest.TestCase):
    def test_a_piece_may_come_again(self):
        """The page sends a piece again when the connection dropped, whether the piece had arrived, in part or not at all."""
        with tempfile.TemporaryDirectory() as d:
            dest = os.path.join(d, 'f')

            def put(at, data, length=None):
                request = mock.Mock(rfile=io.BytesIO(data))
                with mock.patch.object(install, 'place', return_value=dest):
                    install.Handler.put(request, 'f', at, 9, length or len(data))

            put(0, b'abcd')
            put(0, b'abcd')
            with self.assertRaises(OSError):
                put(4, b'ef', 3)
            put(4, b'efg')
            with self.assertRaises(ValueError):
                put(8, b'i')
            put(7, b'hi')
            put(7, b'hi')
            with open(dest, 'rb') as f:
                self.assertEqual(f.read(), b'abcdefghi')
            self.assertEqual(os.listdir(d), ['f'])


if __name__ == '__main__':
    unittest.main()
