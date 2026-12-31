#!/usr/bin/env python3
"""JabulaniNX: writes the optimised game functions that are made from the recompiled code into generated/native/hand.

These sources hold the game's own statements, so they are never in the repository: each player's build makes them from
the code generated from their own copy. The hand edits on top come from recipes (recipe.py), which hold only the lines
written for this project. The result is byte for byte what the beta was built from.

    python hand_sources.py --gen generated/fifadll --out generated/native/hand
"""
import argparse
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import recipe  # noqa: E402

# file, function, JNX_HAND_PAIR_ADJ
RECIPES = [('jnx_hand_matrices', 'sub_82A81E50', False),
           ('jnx_hand_mixer', 'sub_82F97B98', True),
           ('jnx_hand_mix_8fc98', 'sub_82F8FC98', False),
           ('jnx_hand_mix_94838', 'sub_82F94838', False)]
SCRIPTS = [('jnx_hand_mix_callers', 'mix_callers_from_generated.py'),
           ('jnx_hand_mix_round2', 'mix_round2_from_generated.py')]


def run(args, pair=False):
    env = {k: v for k, v in os.environ.items() if not k.startswith('JNX_')}
    env.update(PYTHONHASHSEED='0', PYTHONUTF8='1')
    if pair:
        env['JNX_HAND_PAIR_ADJ'] = '1'
    r = subprocess.run([sys.executable] + args, capture_output=True, text=True, encoding='utf-8', env=env)
    if r.returncode != 0:
        raise SystemExit(f'hand_sources: {os.path.basename(args[0])} failed: {(r.stderr or r.stdout).strip()}')
    return r.stdout


def older_exp(text):
    """vexptefp as the generator wrote it when the recipes were made: the newer one adds the limits of its input range."""
    return re.sub(r'rex::ppc::vmx_expte_range_ps\(x, (simde_mm_mul_ps\(p, simde_mm_castsi128_ps\(exp_bits\)\))\)', r'\1',
                  text)


def write(path, text):
    """Only when it changed, so an unchanged file is not compiled again."""
    if os.path.isfile(path) and recipe.read(path) == text:
        return
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', required=True)
    ap.add_argument('--out', required=True)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    for name, fn, pair in RECIPES:
        base = older_exp(run([os.path.join(HERE, 'hand_from_generated.py'), '--gen', a.gen,
                    '--name', f'JNX_HAND_NAME({fn})', fn], pair))
        try:
            text = recipe.apply(base, recipe.read(os.path.join(HERE, 'recipes', f'{name}.recipe')))
        except SystemExit as e:
            raise SystemExit(f'{name}: {e}')
        write(os.path.join(a.out, f'{name}.cpp'), text)
    for name, script in SCRIPTS:
        tmp = os.path.join(a.out, f'{name}.tmp')
        run([os.path.join(HERE, script), '--gen', a.gen, '--out', tmp])
        write(os.path.join(a.out, f'{name}.cpp'), recipe.read(tmp))
        os.remove(tmp)
    print(f'hand_sources: {len(RECIPES) + len(SCRIPTS)} files')


if __name__ == '__main__':
    main()
