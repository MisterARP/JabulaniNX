#!/usr/bin/env python3
"""Keeps generated/renut_app/src the ported copy of the reNut base's app/src (JabulaniNX, 2026-12-18).

The base's renderer is the only source: edits go to <base>/app/src, never to the copy. CMake runs this at configure
(cmake/JabulaniRenut.cmake), and again whenever a file of the base's app/src or of tools/renut_port changes. It lists
the base's device-offset sites afresh (<base>/tools/renut_offset_sites.py: their line numbers move with every edit of
the base), ports app/src into a scratch folder (renut_port_fifawc2010.py), and copies into OUT only the files whose
contents changed, deleting the ones the port no longer makes: an unchanged file keeps its time stamp, so the build
recompiles only what the edit touched.
  python -I tools/renut_port/sync_renut_app.py BASE OUT STATE_MAP
"""
import filecmp
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def files_under(root):
    out = set()
    for dirpath, _, names in os.walk(root):
        for name in names:
            out.add(os.path.relpath(os.path.join(dirpath, name), root))
    return out


def link_thirdparty(base, out):
    """The base's app/thirdparty next to the copy's src: its sources and shaders include it by relative paths."""
    target, link = os.path.join(base, 'app', 'thirdparty'), os.path.join(os.path.dirname(out), 'thirdparty')
    if os.path.lexists(link):
        if os.path.exists(link) and os.path.samefile(link, target):
            return
        if os.path.isdir(link) and not os.path.islink(link) and not getattr(os.path, 'isjunction', lambda p: True)(link):
            raise SystemExit(f'sync_renut_app: {link} is a folder of its own: remove it')
        os.rmdir(link) if os.name == 'nt' else os.remove(link)
    os.makedirs(os.path.dirname(link), exist_ok=True)
    if os.name == 'nt':
        import _winapi
        _winapi.CreateJunction(target, link)  # needs no administrator rights, unlike a symbolic link
    else:
        os.symlink(target, link, target_is_directory=True)


def main():
    base, out, state_map = (os.path.abspath(p) for p in sys.argv[1:4])
    with tempfile.TemporaryDirectory(prefix='renut_port_') as scratch:
        sites = os.path.join(scratch, 'offset_sites.txt')
        ported = os.path.join(scratch, 'src')
        subprocess.run([sys.executable, '-I', os.path.join(base, 'tools', 'renut_offset_sites.py'), '--out', sites],
                       check=True, stdout=subprocess.DEVNULL)
        subprocess.run([sys.executable, '-I', os.path.join(HERE, 'renut_port_fifawc2010.py'),
                        os.path.join(base, 'app'), ported, state_map, sites], check=True, stdout=subprocess.DEVNULL)
        new, old = files_under(ported), files_under(out) if os.path.isdir(out) else set()
        changed = 0
        for rel in sorted(new):
            src, dst = os.path.join(ported, rel), os.path.join(out, rel)
            if rel in old and filecmp.cmp(src, dst, shallow=False):
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
            changed += 1
        for rel in sorted(old - new):
            os.remove(os.path.join(out, rel))
        link_thirdparty(base, out)
        print(f'sync_renut_app: {len(new)} files, {changed} written, {len(old - new)} removed')


if __name__ == '__main__':
    main()
