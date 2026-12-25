"""Runs the base's tools/deko3d_shader_package.py without a zstd program: its two zstd commands (train a dictionary,
compress files with it) are done here with Python's zstd module.

    python package_glsl.py <base>/tools/deko3d_shader_package.py [its arguments]
"""
import os
import runpy
import subprocess
import sys

from compression import zstd

real_run = subprocess.run


def run(args, *a, **kw):
    if args[0] != 'jnx-zstd':
        return real_run(args, *a, **kw)
    if args[1] == '--train':
        size = next(int(x.split('=')[1]) for x in args if x.startswith('--maxdict='))
        folder = args[args.index('-r') + 1]
        samples = [open(os.path.join(folder, n), 'rb').read() for n in sorted(os.listdir(folder))]
        # as the zstd program: samples of at most 128 KB
        samples = [s[i:i + 131072] for s in samples for i in range(0, len(s), 131072)]
        content = zstd.train_dict(samples, size).dict_content
        open(args[args.index('-o') + 1], 'wb').write(content)
    else:
        level = int(args[1][1:])
        zdict = zstd.ZstdDict(open(args[args.index('-D') + 1], 'rb').read())
        out = args[args.index('--output-dir-flat') + 1]
        for path in args[args.index('--output-dir-flat') + 2:]:
            data = zstd.compress(open(path, 'rb').read(), level=level, zstd_dict=zdict)
            open(os.path.join(out, os.path.basename(path) + '.zst'), 'wb').write(data)
    return subprocess.CompletedProcess(args, 0)


os.environ['ZSTD'] = 'jnx-zstd'
subprocess.run = run
script = sys.argv[1]
sys.argv = sys.argv[1:]
sys.path.insert(0, os.path.dirname(os.path.abspath(script)))
runpy.run_path(script, run_name='__main__')
