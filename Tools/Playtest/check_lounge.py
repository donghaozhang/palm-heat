#!/usr/bin/env python3
"""Verify paired furniture placement and the two deliberate collision tests on foot."""
from pathlib import Path
import argparse
import json
import math
import re


def require(test, msg):
    if not test:
        raise ValueError(msg)


def capture(folder, installed):
    report = json.loads((folder / 'run.json').read_bytes())
    require(report['exit_code'] == 0 and not report.get('fatal_message'), str(folder))
    text = (folder / 'game.log').read_text(errors='replace')
    require('PALM_PLAYTEST done, step ' in text and 'PALM_PLAYTEST wrong' not in text,
            'incomplete run')
    require(not re.search(r': (Error|Fatal):|Assertion failed|Ensure condition failed', text),
            'engine error in ' + str(folder))
    ident = re.findall(r'PALM_LOUNGE installed=3 art=1 chair=6148 table=952 details=(\d+) '
                        r'maps=6 mip=11 floor=([0-9.]+)', text)
    require(len(ident) == int(installed), 'unexpected furniture state')
    if installed:
        require(int(ident[0][0]) > 150, 'missing wall art or tabletop details')
        deck = float(re.search(r'PALM_STORE built .*floor=([0-9.]+)', text)[1])
        require(abs(float(ident[0][1]) - deck - .22) < .075, 'not seated on the terrazzo')
    else:
        require('-NoPierLounge' in report['command_line'], 'baseline flag not found')
    for image in re.findall(r'^shot (\w+)', folder.with_suffix('.txt').read_text(), re.M):
        require((folder / (image + '.png')).stat().st_size > 50000, 'missing view ' + image)
    rows = re.findall(r'PALM_PLAYTEST drive line=(\d+) (there|late) after=([.\d]+) '
                      r'at=V\(X=([.\d-]+), Y=([.\d-]+), Z=([.\d-]+)\) kmh=0', text)
    return [(int(n), status, *map(float, (elapsed, x, y, z))) for n, status, elapsed, x, y, z in rows]


def verify(root, suffix=''):
    # The furniture switch changes only the dressing. Use two matching scripts.

    require((root / ('lounge'+suffix+'.txt')).read_bytes() == (root / ('baseline'+suffix+'.txt')).read_bytes(),
            'different scripts')
    for key in ('lounge', 'baseline', 'cross'):
        rows = capture(root / (key+suffix), key != 'baseline')
        print(key, rows)
        require(len(rows) == (6 if key == 'cross' else 2), 'incomplete motion samples')
        require(all(163 < z < 172 for i, status, elapsed, x, y, z in rows),
                'player did not stay on the shop floor')
        require(rows[0][1] == rows[1][1] == 'there' and rows[0][3] < 3241 and rows[1][3] > 3619,
                'did not get through both ways')
        require(all(abs(r[4] - 4375) < 11. for r in rows[:2]), 'deflected in the aisle')
        if key == 'cross':
            # Two routes aim through solid furniture. Each timeout is deliberate.
            require([r[1] for r in rows[2:]] == ['late', 'there', 'late', 'there'],
                    'could pass through a solid or failed to leave')
            # The 38 cm player capsule touches the 64 cm table across its short axis.
            require(abs(rows[2][3]-3305) < 1. and abs((4290.-32.)-rows[2][4]-38.) < 1., 'table contact')
            # The nearest chair faces seven degrees off the aisle. The capsule can slide
            # along the cushion, so measure the normal distance in the chair's frame.
            dx, dy = rows[4][3]-3263., rows[4][4]-4480.
            yaw = math.radians(180.+97.)
            forward = dx*math.cos(yaw)+dy*math.sin(yaw)
            side = dy*math.cos(yaw)-dx*math.sin(yaw)
            require(abs(forward-50.-38.) < 1. and abs(side) < 34., 'seat cushion contact')
            require(rows[3][4] < 4080. and rows[5][3] > 3550., 'could not back out')
            print(f'Table and cushion centreline distances {4258.-rows[2][4]:.2f} and {forward-50.:.2f} cm')
    print('Lounge paired cameras, ground height, four clear passages, two stops and exits OK')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('root', type=Path)
    p.add_argument('--suffix', default='')
    args = p.parse_args()
    verify(args.root, args.suffix)
