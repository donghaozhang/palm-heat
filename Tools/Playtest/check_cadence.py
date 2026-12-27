"""Check rounds and range receipts for an ordinary real-time Palm Heat run.

Use the development build with the full loadout. Do not pass a fixed timestep.
A slow machine can miss a deadline: report that separately from a wrong gun,
a missing round, or an empty magazine.
"""
import argparse
import datetime
import json
import re
from pathlib import Path


def check(ok, message):
    if not ok:
        raise SystemExit(message)


def stamp(line):
    return datetime.datetime.strptime(line.split(']')[0][1:], '%Y.%m.%d-%H.%M.%S:%f')


def verify(p, expected):
    raw = p.read_text(errors='replace')
    check(re.search(r'PALM_PLAYTEST done, step (\d+) of \1,', raw), 'Unfinished test')
    check(not re.search(r'PALM_PLAYTEST wrong|Fatal error|Assertion failed|Ensure condition failed|: Error:', raw),
          'Playtest or engine error')
    check('-UseFixedTimeStep' not in raw, 'Run in real time')
    active = None
    seen = set()
    result = []
    for line in raw.splitlines():
        if 'PALM_PLAYTEST say start' in line:
            check(not active, 'Overlapping tests')
            active = line.partition('PALM_PLAYTEST say start')[2].strip()
            tag = re.fullmatch(r'(smg|rifle)(30|45|60)r(\d+)', active)
            check(tag and active not in seen, 'Bad or repeated burst name: ' + active)
            seen.add(active)
            gun, cap = tag[1], int(tag[2])
            start, sample, rounds, attempts = stamp(line), None, [], []
        if not active:
            continue
        if 'PALM_PLAYTEST measure ' in line:
            sample = json.loads(line.partition('PALM_PLAYTEST measure ')[2])
        if 'PALM_SHOT gun=' in line:
            check(f'PALM_SHOT gun={gun} ' in line, f'Weapon changed in {active}')
            rounds.append(stamp(line))
        if 'PALM_STORE range row=' in line:
            row = int(line.partition('PALM_STORE range row=')[2].split()[0])
            check(row == (2 if gun == 'smg' else 3), f'Wrong range lane in {active}')
            attempts.append(int(line.partition(' attempts=')[2].split()[0]))
        if 'PALM_PLAYTEST say stop' not in line:
            continue
        check(line.endswith('stop' + active), 'Mismatched release')
        check(sample and sample['name'] == active, 'No frame measurements')
        length = (stamp(line) - start).total_seconds()
        check(attempts and attempts == list(range(attempts[0], attempts[0] + len(rounds))),
              'Shot and range receipts differ: ' + active)
        check(not any(a == b for a, b in zip(rounds, rounds[1:])), 'Duplicate shot: ' + active)
        status = 'ok'
        if length < 1.96 or length > 2.10 or sample['fps'] < cap * .93 or sample['fps'] > cap * 1.06:
            status = 'timing'
        elif len(rounds) != (19 if gun == 'smg' else 14):
            status = 'count'
        print(f"{active:<12} {length:.3f}s cap={cap} measured={sample['fps']} "
              f"fired={len(rounds)} received={len(attempts)} {status}")
        result.append((gun, cap, status))
        active = None
    check(active is None and result, 'Missing or unfinished burst')
    check({(g, fps) for g, fps, _ in result} ==
          {(g, cap) for g in ('smg', 'rifle') for cap in expected}, 'Missing rate or weapon')
    check(all(s == 'ok' for _, _, s in result), 'Review timing and counts above')
    print(len(result), 'two-second bursts verified')


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('log', type=Path)
    ap.add_argument('--caps', type=int, nargs='+', default=[30, 45, 60])
    args = ap.parse_args()
    verify(args.log, args.caps)
