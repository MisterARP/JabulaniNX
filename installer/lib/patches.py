"""Applies the port's patches to a clean copy of the base, so the installer does not need git. Line ends are kept as
each file has them (some of the base's files are CRLF)."""
import os
import re

HUNK = re.compile(r'^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@')


def apply(patch, root):
    lines = open(patch, encoding='utf-8', newline='').read().split('\n')
    name, i, results = os.path.basename(patch), 0, {}
    while i < len(lines):
        if not lines[i].startswith('--- '):
            i += 1
            continue
        old, new = lines[i][4:].rstrip('\r'), lines[i + 1][4:].rstrip('\r')
        i += 2
        rel = new[2:].split('\t')[0]
        path = os.path.normpath(os.path.join(root, rel))
        if not path.startswith(os.path.normpath(root) + os.sep):
            raise SystemExit(f'{name}: a path outside the base: {rel}')
        source = [] if old == '/dev/null' else open(path, encoding='utf-8', newline='').read().split('\n')
        eol = '\r' if source and source[0].endswith('\r') else ''
        out, at, last_newline = [], 0, None
        while i < len(lines) and (m := HUNK.match(lines[i])):
            start, n_old, n_new = int(m[1]), int(m[2] or 1), int(m[4] or 1)
            i += 1
            begin = start - 1 if n_old else start
            out += source[at:begin]
            at = begin
            while n_old or n_new:
                tag, text = lines[i][:1], lines[i][1:].rstrip('\r')
                i += 1
                if tag == '\\':
                    continue
                if tag != '+':
                    if at >= len(source) or source[at].rstrip('\r') != text:
                        raise SystemExit(f'{name}: {rel} line {at + 1} is not what the patch expects')
                    n_old -= 1
                    if tag != '-':
                        out.append(source[at])
                        n_new -= 1
                    at += 1
                else:
                    out.append(text + eol)
                    n_new -= 1
            if i < len(lines) and lines[i].startswith('\\'):
                last_newline = False
                i += 1
        rest = [] if last_newline is False else source[at:] if source else ['']
        results[path] = '\n'.join(out + rest)
    for path, text in results.items():
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', encoding='utf-8', newline='') as f:
            f.write(text)
    return len(results)
