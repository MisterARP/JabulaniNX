"""Turns sampler.exe output into a function profile: symbolizes module+rva with llvm-symbolizer (PDBs next to the
DLLs in out/pc) and prints the top functions overall and per busy thread.
  python -P profile_report.py samples.txt [top=40]
"""
import collections
import os
import subprocess
import sys

PC = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'out', 'pc')
SYM = r'C:\Program Files\LLVM\bin\llvm-symbolizer.exe'
lines = [l.split() for l in open(sys.argv[1]) if l[0].isdigit()]
top = int(sys.argv[2]) if len(sys.argv) > 2 else 40
by_mod = collections.defaultdict(set)
def split(where):
    tag = where[:3] if where[:3] in ('C1:', 'C2:') else ''
    mod, rva = where[len(tag):].split('+')
    return tag, mod, rva


for count, tid, where in lines:
    tag, mod, rva = split(where)
    by_mod[mod].add(rva)
names = {}
for mod, rvas in by_mod.items():
    path = os.path.join(PC, mod)
    if not os.path.exists(path):
        path = os.path.join(r'C:\Windows\System32', mod)
    if not os.path.exists(path):
        continue
    rvas = sorted(rvas)
    # llvm-symbolizer takes addresses relative to the image base for PE files with --relative-address
    out = subprocess.run([SYM, '--obj=' + path, '--relative-address', '--functions=short', '--no-inlines'],
                         input='\n'.join(rvas), capture_output=True, text=True).stdout.split('\n\n')
    for rva, block in zip(rvas, out):
        fn = block.strip().split('\n')[0] if block.strip() else '??'
        names[f'{mod}+{rva}'] = f'{mod}!{fn}'
total = collections.Counter()
threads = collections.defaultdict(collections.Counter)
callers = collections.Counter()
for count, tid, where in lines:
    tag, mod, rva = split(where)
    n = names.get(f'{mod}+{rva}', mod + '!?')
    if tag:
        if tag == 'C1:':
            callers[n] += int(count)
        continue
    total[n] += int(count)
    threads[tid][n] += int(count)
allc = sum(total.values())
print(f'{allc} samples')
for n, c in total.most_common(top):
    print(f'{100 * c / allc:5.1f}%  {n}')
if callers:
    c_all = sum(callers.values())
    print('\n-- where threads outside our code (waits, the driver) were called from (first return address in our code)')
    for n, c in callers.most_common(top):
        print(f'{100 * c / c_all:5.1f}%  {n}')
busy = sorted(threads.items(), key=lambda kv: -sum(c for n, c in kv[1].items() if 'Wait' not in n and 'ntdll' not in n))
for tid, ctr in busy[:6]:
    s = sum(ctr.values())
    print(f'\n-- thread {tid}: {s} samples')
    for n, c in ctr.most_common(12):
        print(f'{100 * c / s:5.1f}%  {n}')
