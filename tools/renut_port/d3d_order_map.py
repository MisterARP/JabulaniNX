"""Maps the XDK's Direct3D functions onto FIFA World Cup 2010's DLL by link order (JabulaniNX, 2026-12-16).

The base's per-XDK signature tables (tools/xdk_2.0.NNNN_renut_sigs.json) give each hooked D3D function's address and
instruction count in a reference game. xdk_sigmatch's exact hits across XDKs ("leads") anchor the two lists; the
library is linked in the same order in every game, so between two anchors the reference functions are aligned with
ours by instruction count (Needleman-Wunsch, gaps allowed). Prints one line per reference function: name, our
address, our size against the reference's, and how it was found (lead / aligned / none).

  python -I tools/renut_port/d3d_order_map.py GEN TABLE.json LEADS.txt LO HI
"""
import glob, json, os, re, sys

gen, table_path, leads_path, lo, hi = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4], 16), int(sys.argv[5], 16)
FUNC = re.compile(r'^DEFINE_REX_FUNC\(sub_([0-9A-F]{8})\)')
ours = {}
for f in glob.glob(os.path.join(gen, '*.cpp')):
    cur = None
    for line in open(f, errors='replace'):
        m = FUNC.match(line)
        if m:
            a = int(m.group(1), 16)
            cur = a if lo <= a < hi else None
            if cur is not None:
                ours[cur] = 0
        elif cur is not None and line.startswith('\t// ') and not line.startswith('\t// ='):
            ours[cur] += 1
our_list = sorted(ours)
table = {k: v for k, v in json.load(open(table_path)).items() if isinstance(v, dict) and 'address' in v}
ref = sorted(table, key=lambda k: int(table[k]['address'], 16))
leads = {}
for line in open(leads_path):
    p = line.split()
    if len(p) > 2 and 'lead' in line and re.fullmatch(r'[0-9A-F]{8}', p[1]):
        leads[p[0]] = int(p[1], 16)
# Anchors in increasing order on both sides.
anchors, last = [], -1
for name in ref:
    if name in leads and leads[name] in ours and leads[name] > last:
        anchors.append((ref.index(name), our_list.index(leads[name])))
        last = leads[name]
result = {}
for name, a in leads.items():
    if a in ours:
        result[name] = (a, 'lead')


def align(rs, os_):
    n, m = len(rs), len(os_)
    if not n or not m:
        return {}
    def sc(i, j):
        x, y = table[rs[i]]['instructions'], ours[os_[j]]
        return 1.0 - abs(x - y) / max(x, y)
    S = [[0.0] * (m + 1) for _ in range(n + 1)]
    for i in range(1, n + 1):
        for j in range(1, m + 1):
            S[i][j] = max(S[i - 1][j], S[i][j - 1], S[i - 1][j - 1] + sc(i - 1, j - 1))
    out, i, j = {}, n, m
    while i and j:
        if S[i][j] == S[i - 1][j - 1] + sc(i - 1, j - 1):
            out[rs[i - 1]] = (os_[j - 1], sc(i - 1, j - 1)); i -= 1; j -= 1
        elif S[i][j] == S[i - 1][j]:
            i -= 1
        else:
            j -= 1
    return out


bounds = [(-1, -1)] + anchors + [(len(ref), len(our_list))]
for (ri, oi), (rj, oj) in zip(bounds, bounds[1:]):
    seg = align(ref[ri + 1:rj], our_list[oi + 1:oj])
    for name, (a, s) in seg.items():
        if s >= 0.85:
            result[name] = (a, f'aligned {s:.2f}')
for name in ref:
    a, how = result.get(name, (None, 'none'))
    rs = table[name]['instructions']
    print(f"{name:48} {('%08X' % a) if a else '-':9} {ours.get(a, 0):5}/{rs:<5} {how}")
print(f'# {sum(1 for v in result.values() if v[1] == "lead")} leads, '
      f'{sum(1 for v in result.values() if v[1] != "lead")} aligned, {len(ref) - len(result)} none', file=sys.stderr)
