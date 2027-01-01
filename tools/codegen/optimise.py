#!/usr/bin/env python3
"""JabulaniNX: the reNut base's post-codegen passes (tools/post_codegen.py) over this game's generated code.

The passes know the base's own layout: an app folder with its sources (they read the hooks from them), its lists, and
generated files named renut_*. This makes that layout in a work folder, runs them, puts the fifadll_* names back, takes
back one rewrite that is wrong for two functions of this game, checks the result, and copies into OUT only the files
that changed, so the next build compiles only those.

    python tools/codegen/optimise.py --raw out/raw --app generated/renut_app/src --image out/raw/image.fifadllzf.bin
        --hand out/hand --xex game/fifadllzf.xex --work out/post_codegen --out generated

RAW holds fifadll/ and launcher/ as rexglue wrote them with config/codegen/jabulani_manifest_optimised.toml. APP is the
ported renderer (tools/renut_port/sync_renut_app.py), HAND the hand functions (tools/native/hand_sources.py). About 1 h 25 min on four cores of 2.5 GHz, 15 GB of memory.
"""
import argparse
import filecmp
import glob
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CONFIG = os.path.join(ROOT, 'config', 'codegen')
LAST_STEP = 'post_codegen: optimised codegen steps done'
SAVE_AT = (50, 75, 90, 100, 110, 120, 130)  # after these steps the tree is saved: the slow ones are the last sixty
WORDS = r'(recomp|pch|funcs|init|register)(?=\b|[._])'
EMPTY = ['src/cpu/hot/' + n + '.txt' for n in
         ('localized', 'hand', 'prefetch_ahead', 'prefetch_ab', 'silent_stores')]
EMPTY += [n + '.txt' for n in ('indirect_promotions', 'indirect_busy', 'indirect_no_cache', 'busy_calls', 'spin_waits')]
EMPTY += ['config/hot_functions.txt', 'config/locals_optout.txt']
EMPTY += ['config/' + n + '.toml' for n in ('renut_hooks', 'renut_gpu_funcs', 'renut_crt', 'renut_funcs')]


def renamed(source, dest, old, new):
    """A copy of the generated code with its files and their names in the code called new_* instead of old_*."""
    rx = re.compile((r'\b' + old + '_' + WORDS).encode())
    for folder, _, names in os.walk(source):
        out = os.path.join(dest, os.path.relpath(folder, source))
        os.makedirs(out, exist_ok=True)
        for n in names:
            data = open(os.path.join(folder, n), 'rb').read()
            if n.endswith(('.pch', '.tools')):
                open(os.path.join(out, n), 'wb').write(data)
            else:
                open(os.path.join(out, re.sub('^' + old + '_', new + '_', n)), 'wb').write(
                    rx.sub((new + r'_\1').encode(), data))


def link(target, path):
    if os.path.lexists(path):
        os.rmdir(path) if os.name == 'nt' else os.remove(path)
    if os.name == 'nt':
        import _winapi
        _winapi.CreateJunction(target, path)  # needs no administrator rights
    else:
        os.symlink(target, path, target_is_directory=True)


def lay_out(a):
    """WORK as a base checkout: tools and sdk are the base's own, app is made here."""
    app = os.path.join(a.work, 'app')
    if os.path.isdir(app):
        shutil.rmtree(app)
    for d in ('src/cpu/hot', 'config'):
        os.makedirs(os.path.join(app, d))
    os.makedirs(os.path.join(a.work, 'out'), exist_ok=True)
    for d in ('tools', 'sdk'):
        link(os.path.join(a.base, d), os.path.join(a.work, d))
    # the sources whose hooks and whose calls into the game the passes must know: the ported renderer and ours
    for d in ('renut_engine', 'profiler'):
        shutil.copytree(os.path.join(a.app, d), os.path.join(app, 'src', d))
    for p in glob.glob(os.path.join(glob.escape(a.app), 'game_menu*.*')) + [os.path.join(a.app, 'katamari_keys.cpp')]:
        shutil.copy(p, os.path.join(app, 'src'))
    # the hot code's own headers and its shards: batch 9 (ideas 4101 and 842) reads them, the count of hooked functions
    # too, and without them it leaves those ideas out with no error
    for r, _, names in os.walk(os.path.join(a.app, 'cpu')):
        out = os.path.join(app, 'src', 'cpu', os.path.relpath(r, os.path.join(a.app, 'cpu')))
        os.makedirs(out, exist_ok=True)
        for n in names:
            if n.endswith('.h') or n == 'banjo_hot_guest.cpp' or re.fullmatch(r'banjo_hot_shard_\d+\.cpp', n):
                if n not in ('banjo_enhancements.h', 'movie_black_rule.h'):
                    shutil.copy(os.path.join(r, n), out)
    shutil.copy(os.path.join(a.base, 'app', 'CMakeLists.txt'), app)
    shutil.copytree(os.path.join(ROOT, 'src'), os.path.join(app, 'src', 'jnx'))
    for p in glob.glob(os.path.join(glob.escape(a.hand), 'jnx_hand_*.cpp')):
        shutil.copy(p, os.path.join(app, 'src', 'jnx', 'native'))
    # functions replaced by files that CMake makes; each is taken to read all the registers its original reads
    cmake = open(os.path.join(ROOT, 'cmake', 'JabulaniRexGlue.cmake'), encoding='utf-8').read()
    names = sorted(set(re.findall(r'sub_[0-9A-F]{8}', re.sub(r'#.*', '', cmake))))
    with open(os.path.join(app, 'src', 'jnx_cmake_hooks.cpp'), 'w', newline='\n') as f:
        f.write(''.join(f'REX_HOOK_RAW({n}) {{ __imp__{n}(ctx, base); }}\n' for n in names))
    for n in EMPTY:
        open(os.path.join(app, n), 'w').close()
    shutil.copy(os.path.join(CONFIG, 'hot_functions.txt'), os.path.join(app, 'src', 'cpu', 'hot', 'localized_bulk.txt'))
    shutil.copy(os.path.join(CONFIG, 'overrides', 'fifadll_overrides_optimised.toml'),
                os.path.join(app, 'renut_config.toml'))
    with open(os.path.join(app, 'renut_manifest.toml'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(f'file_path = "{a.xex.replace(os.sep, "/")}"\n')
    shutil.copy(a.image, os.path.join(a.work, 'out', 'renut_image.bin'))
    renamed(os.path.join(a.raw, 'fifadll'), os.path.join(app, 'generated'), 'fifadll', 'renut')
    os.utime(os.path.join(a.work, 'out', 'renut_image.bin'))


def passes(a, first, last):
    """The steps from FIRST to LAST (0: the end)."""
    env = {k: v for k, v in os.environ.items() if not k.startswith(('RENUT_', 'BANJO_', 'SSASR_'))}
    env.update(PYTHONHASHSEED='0', PYTHONUTF8='1', RENUT_POST_FRESH='1', RENUT_POST_FROM=str(first), RENUT_POST_TO=str(last))
    p = subprocess.Popen([sys.executable, '-u', os.path.join(a.work, 'tools', 'post_codegen.py')], cwd=a.work, env=env,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8',
                         errors='replace')
    done = missing = False
    with open(os.path.join(a.work, 'post_codegen.log'), 'a' if first else 'w', encoding='utf-8') as log:
        for line in p.stdout:
            if first and 'left out (RENUT_POST_FROM' in line:
                continue
            log.write(line)
            log.flush()
            done |= line.startswith(LAST_STEP)
            missing |= 'FileNotFoundError' in line
            if line.startswith('post_codegen:'):
                print(line.rstrip(), flush=True)
    if p.wait() != 0 or not (done or last):
        raise SystemExit(f'optimise: post_codegen.py failed ({p.returncode}): see {a.work}/post_codegen.log')
    if missing:
        raise SystemExit(f'optimise: a pass did not find one of its files: see FileNotFoundError in {a.work}/post_codegen.log')


def kept(a):
    """The step the saved tree of these same inputs is at, or 0."""
    try:
        step, key = open(os.path.join(a.work, 'saved', 'at'), encoding='utf-8').read().split()
        return int(step) if a.key and key == a.key else 0
    except (OSError, ValueError):
        return 0


def copy_tree(a, source, dest):
    """What the steps change: the code and their notes."""
    for n in ('app/generated', 'out'):
        if os.path.isdir(os.path.join(dest, *n.split('/'))):
            shutil.rmtree(os.path.join(dest, *n.split('/')))
        shutil.copytree(os.path.join(source, *n.split('/')), os.path.join(dest, *n.split('/')))


def save(a, step):
    """The tree after STEP, so that a stopped run goes on from there: its mark goes last."""
    saved = os.path.join(a.work, 'saved')
    if os.path.isfile(os.path.join(saved, 'at')):
        os.remove(os.path.join(saved, 'at'))
    copy_tree(a, a.work, saved)
    with open(os.path.join(saved, 'at'), 'w', encoding='utf-8') as f:
        f.write(f'{step} {a.key}')


def loop_store_back(hot):
    """Batch 10's idea 1790 moves a store of a loop behind it. In these two the loop still reads the slot through another
    name, so the store goes back to its place."""
    tail = re.compile(r'^\tif \(s\.Note\(\(u32\)\((?:l_)?r1\.u32\) \+ \((-\d+)\), 16\)\) .*// batch 10, idea 1790')
    for name in ('n_836AB0E8.h', 'n_836C57B0.h'):
        path = os.path.join(hot, name)
        lines = open(path, newline='').read().split('\n')
        for i, x in enumerate(lines):
            if 'idea 1790: this store stands behind the loop' not in x and 'idea 1790: stored behind the loop' not in x:
                continue
            j = i - 1
            while not (m := re.search(r'ea = REX_STACK_VEC_EA\([^,]*, (-\d+),', lines[j])):
                j -= 1
            if i - j > 2:
                raise SystemExit(f'optimise: {name}:{i + 1}: idea 1790 in a form not known')
            t = next(k for k in range(i, len(lines)) if (q := tail.match(lines[k])) and q[1] == m[1])
            s = lines[t].split('  // batch 10')[0] + '  // idea 1790 taken back: the loop reads the slot'
            lines[i] = x + '\n' + s if 'stored behind' in x and 'this store' not in x else s
        lines = ['\t;' if tail.match(x) else x for x in lines]
        open(path, 'w', newline='').write('\n'.join(lines))
    for path in glob.glob(os.path.join(glob.escape(hot), '*.h')):
        s = open(path, newline='').read()
        if 'REX_STACK_LANE_PLAIN_R(' in s:
            open(path, 'w', newline='').write(s.replace('REX_STACK_LANE_PLAIN_R(', 'REX_STACK_LANE_PLAIN('))


def check_picks(hot):
    """No load of a "picked arm" may go through a register that the pick itself has just set."""
    total = 0
    for path in sorted(glob.glob(os.path.join(glob.escape(hot), 'n_*.h'))):
        lines = open(path, encoding='utf-8').read().split('\n')
        for i, line in enumerate(lines):
            if 'const uint64_t pk' not in line and 'const uint32_t pk' not in line:
                continue
            total += 1
            made = set(re.findall(r'; ((?:l+_)?r\d+)\.u64 = pk', line))
            # the arm's original lines stand behind the pick as comments: a register set there and dead after it is not
            # set by the pick, and a load through it is as wrong (sub_82A8C330)
            for arm in lines[i + 1:]:
                if not arm.startswith('//'):
                    break
                if m := re.match(r'//\s*((?:l+_)?r\d+)\.[su]\d+ =', arm):
                    made.add(m[1])
            for m in re.finditer(r'const uint(?:64|32)_t (pk\w+) = \(uint64_t\)\(REX_LOAD_(?:D_)?\w+\('
                                 r'(?:REX_RQZ?\()?((?:l+_)?r\d+)[^;]*;', line):
                if m[2] in made:
                    raise SystemExit(f'optimise: {os.path.basename(path)}:{i + 1}: a load through a register its pick sets')
    print(f'optimise: {total} picked arms, all right')


def bring(source, dest):
    """DEST as SOURCE, touching only what differs."""
    new = {os.path.relpath(os.path.join(r, f), source) for r, _, fs in os.walk(source) for f in fs}
    old = {os.path.relpath(os.path.join(r, f), dest) for r, _, fs in os.walk(dest) for f in fs}
    changed = 0
    for f in sorted(new):
        s, d = os.path.join(source, f), os.path.join(dest, f)
        if not os.path.isfile(d) or not filecmp.cmp(s, d, shallow=False):
            os.makedirs(os.path.dirname(d), exist_ok=True)
            shutil.copy(s, d)
            changed += 1
    for f in old - new:
        os.remove(os.path.join(dest, f))
    print(f'optimise: {os.path.basename(dest)}: {len(new)} files, {changed} changed, {len(old - new)} removed')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--base', default=os.path.join(ROOT, 'third_party', 'renut_nx_ultimate_base'))
    for n in ('raw', 'app', 'hand', 'image', 'xex', 'work', 'out'):
        ap.add_argument('--' + n, required=True)
    ap.add_argument('--stop-after', type=int, default=0, help='debugging: stop after this step; nothing goes to OUT')
    ap.add_argument('--key', default='', help='names these inputs: with it a stopped run goes on from its last saved step')
    a = ap.parse_args()
    for n in ('base', 'raw', 'app', 'hand', 'image', 'xex', 'work', 'out'):
        setattr(a, n, os.path.abspath(getattr(a, n)))
    start = kept(a)
    lay_out(a)
    if start:
        copy_tree(a, os.path.join(a.work, 'saved'), a.work)
        print(f'optimise: goes on after step {start}', flush=True)
    if a.stop_after:
        passes(a, start and start + 1, a.stop_after)
        return
    for stop in (*(SAVE_AT if a.key else ()), 0):
        if stop and stop <= start:
            continue
        passes(a, start and start + 1, stop)
        if stop:
            save(a, stop)
            start = stop
    if os.path.isdir(os.path.join(a.work, 'saved')):
        shutil.rmtree(os.path.join(a.work, 'saved'))
    done, launcher = os.path.join(a.work, 'fifadll'), os.path.join(a.work, 'launcher')
    for d in (done, launcher):
        if os.path.isdir(d):
            shutil.rmtree(d)
    renamed(os.path.join(a.work, 'app', 'generated'), done, 'renut', 'fifadll')
    loop_store_back(os.path.join(done, 'hot'))
    check_picks(os.path.join(done, 'hot'))
    shutil.copytree(os.path.join(a.raw, 'launcher'), launcher)
    subprocess.run([sys.executable, os.path.join(a.base, 'tools', 'fixed_ctx.py'), '--gen', launcher], check=True)
    bring(done, os.path.join(a.out, 'fifadll'))
    bring(launcher, os.path.join(a.out, 'launcher'))


if __name__ == '__main__':
    main()
