#!/usr/bin/env python3
"""Differential test: the C Durak engine (apps/durak/durakcli) against the Python oracle
(games/durak/durak_engine.py, imported unchanged).

    python3 apps/durak/test_diff.py [--quick] [--games N] [--first SEED] [--cli PATH]

For every seeded AI-vs-AI game (both seats DurakAI, played exactly as durak_engine.selftest() plays its
matches) the deal, every move (who, what, card, pair, accepted), the full state after the move, the status
text in English and Russian, and the winner must match line for line. Also runs selftest() in both and
compares its result line. Exit 0 = no mismatch.
"""
import argparse
import contextlib
import io
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, 'games', 'durak'))
sys.dont_write_bytecode = True

import durak_engine as de  # noqa: E402  (the oracle)

MAX_MOVES = 500


def cards(lst):
    return ','.join(c.to_str() for c in lst) if lst else '-'


def status_line(g):
    return 'S %s|%s' % (g.format_status('en'), g.format_status('ru'))


def state_line(g):
    t = ','.join('%s/%s' % (p[0].to_str(), p[1].to_str() if p[1] is not None else '-') for p in g.table) or '-'
    return 'X P=%s B=%s T=%s d=%d x=%d a=%d t=%d b=%d' % (
        cards(g.hands[0]), cards(g.hands[1]), t, len(g.deck), len(g.discard_pile), g.attacker,
        1 if g.defender_taking else 0, g.bout_count)


def py_trace(seed):
    """The oracle's trace of one game (same format as durakcli trace)."""
    out = []
    g = de.DurakGame(seed=seed)
    out.append('G %d' % seed)
    out.append('I trump=%s att=%d P=%s B=%s K=%s' % (g.trump_card.to_str(), g.attacker, cards(g.hands[0]),
                                                   cards(g.hands[1]), cards(g.deck)))
    out.append(status_line(g))
    ai = {0: de.DurakAI(bot_id=de.DurakGame.PLAYER), 1: de.DurakAI(bot_id=de.DurakGame.BOT)}
    moves = 0
    while not g.game_over and moves < MAX_MOVES:
        moves += 1
        act = g.active_player()
        t = ai[0 if act == de.DurakGame.PLAYER else 1].decide_move(g)
        kind = t[0]
        card, pair = '-', '-'
        if kind == 'attack':
            card = t[1].to_str()
            ok = g.attack(act, t[1])
        elif kind == 'defend':
            card, pair = t[1].to_str(), str(t[2])
            ok = g.defend(act, t[1], t[2])
        elif kind == 'take':
            ok = g.take(act)
        elif kind == 'pass':
            ok = g.pass_turn(act)
        else:
            ok = False
        out.append('M %d %d %s %s %s %d' % (moves, act, kind, card, pair, 1 if ok else 0))
        out.append(state_line(g))
        out.append(status_line(g))
        if not ok:
            break
    out.append('E over=%d winner=%s moves=%d bout=%d' % (1 if g.game_over else 0, g.winner, moves, g.bout_count))
    return out


def run_selftests(cli):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        de.selftest()
    py = [l for l in buf.getvalue().splitlines() if l.startswith('Simulated 20 games')]
    r = subprocess.run([cli, 'selftest'], capture_output=True, text=True)
    c = [l for l in r.stdout.splitlines() if l.startswith('Simulated 20 games')]
    print('selftest python: %s' % (py[0] if py else '?'))
    print('selftest C     : %s (exit %d)' % (c[0] if c else '?', r.returncode))
    return r.returncode == 0 and py and py == c


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--quick', action='store_true', help='500 games')
    ap.add_argument('--games', type=int, default=10000)
    ap.add_argument('--first', type=int, default=1)
    ap.add_argument('--cli', default=os.path.join(REPO, 'apps', 'build', 'host', 'durak', 'durakcli'))
    a = ap.parse_args()
    n = 500 if a.quick else a.games

    ok_self = run_selftests(a.cli)

    proc = subprocess.Popen([a.cli, 'trace', str(a.first), str(n)], stdout=subprocess.PIPE, text=True,
                            encoding='utf-8')
    games = moves = mismatches = 0
    wins = {0: 0, 1: 0, -1: 0, None: 0}
    first_bad = None
    cur = []

    def check(block):
        nonlocal games, moves, mismatches, first_bad
        seed = int(block[0].split()[1])
        exp = py_trace(seed)
        games += 1
        moves += sum(1 for l in exp if l.startswith('M '))
        w = exp[-1].split()[2].split('=')[1]
        wins[None if w == 'None' else int(w)] += 1
        if block != exp:
            mismatches += 1
            if first_bad is None:
                for i in range(max(len(block), len(exp))):
                    c = block[i] if i < len(block) else '<missing>'
                    p = exp[i] if i < len(exp) else '<missing>'
                    if c != p:
                        first_bad = (seed, i, p, c, exp[max(0, i - 3):i])
                        break

    for line in proc.stdout:
        line = line.rstrip('\n')
        if line.startswith('G ') and cur:
            check(cur)
            cur = []
        cur.append(line)
    if cur:
        check(cur)
    rc = proc.wait()

    print('games: %d  moves compared: %d  mismatches: %d  (python wins P0=%d P1=%d draws=%d unfinished=%d)' % (
        games, moves, mismatches, wins[0], wins[1], wins[-1], wins[None]))
    if first_bad:
        seed, i, p, c, ctx = first_bad
        print('first mismatch: seed %d, trace line %d' % (seed, i))
        for l in ctx:
            print('    ' + l)
        print('  python: %s' % p)
        print('  C     : %s' % c)
    good = rc == 0 and games == n and mismatches == 0 and ok_self
    print('RESULT: %s' % ('PASS' if good else 'FAIL'))
    return 0 if good else 1


if __name__ == '__main__':
    sys.exit(main())
