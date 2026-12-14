#!/usr/bin/env python3
"""save.txt compatibility: the C reader/writer (test_durak stats <file>) against durak.py's own
DurakApp.load_stats / save_stats (games/durak/durak.py, imported unchanged; no GTK needed).

    python3 test_save.py [path to test_durak]
"""
import os
import subprocess
import sys
import tempfile
import types

HERE = os.path.dirname(os.path.abspath(__file__))
G80_LAB = os.environ.get('G80_LAB', '~/g80_retromod')
sys.path.insert(0, os.path.join(G80_LAB, 'games', 'durak'))
sys.dont_write_bytecode = True
import durak  # noqa: E402  (gtk/cairo are optional at import)

CASES = [
    "draws=1\nlosses=2\nwins=3\n",
    "wins=5\n",
    "",
    "  wins = 7 \r\nlosses=\n",
    "wins=4\nlosses=x\ndraws=9\n",          # bad number stops reading
    "foo=1\nwins=2=3\nwins=+8\n",
    "draws=-2\nwins=0012\n",
    "no equals here\nwins=1\n",
    "wins=1\nwins=2\n",
    "wins=12345678901234567890\nlosses=1\n",  # huge: Python keeps it, C refuses (documented)
]


def py_stats(text):
    with tempfile.NamedTemporaryFile('w', delete=False, suffix='.txt') as f:
        f.write(text)
        path = f.name
    durak.SAVEF = path
    o = types.SimpleNamespace(stats={'wins': 0, 'losses': 0, 'draws': 0})
    durak.DurakApp.load_stats(o)
    durak.SAVEF = path + '.out'
    durak.DurakApp.save_stats(o)
    with open(path + '.out') as f:
        written = f.read()
    os.unlink(path + '.out')
    return path, o.stats, written


def main():
    cli = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'build', 'host', 'durak', 'test_durak')
    bad = 0
    for text in CASES:
        path, st, written = py_stats(text)
        r = subprocess.run([cli, 'stats', path], capture_output=True, text=True)
        os.unlink(path)
        lines = r.stdout.split('\n', 1)
        cw, cl, cd = (int(x) for x in lines[0].split())
        c_written = lines[1] if len(lines) > 1 else ''
        same = (cw, cl, cd) == (st['wins'], st['losses'], st['draws']) and c_written == written
        huge = any(abs(v) > 10 ** 12 for v in st.values())
        if not same and not huge:
            bad += 1
            print('MISMATCH %r: python %r %r, C %r %r' % (text, st, written, (cw, cl, cd), c_written))
    print('save.txt cases: %d, mismatches: %d' % (len(CASES), bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
