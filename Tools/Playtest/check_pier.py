#!/usr/bin/env python3
"""Inspect actual PALM_PLAYTEST game logs. Do not use screenshots as gameplay assertions."""
from __future__ import annotations

import argparse
from collections import Counter
from itertools import groupby
from pathlib import Path
import re

FIREARMS = ('pistol', 'revolver', 'smg', 'rifle', 'shotgun', 'tern', 'palma', 'twins', 'breaker', 'dusk')
CAPS = (12, 6, 24, 30, 5, 8, 21, 2, 60, 15)
ROWS = (0, 1, 2, 3, 4, 9, 10, 11, 12, 13)
SCENARIOS = ('westfield', 'westlate', 'allTen', 'newFive', 'marlin', 'rapid', 'throw',
             'pocket', 'sharps', 'squadKit', 'heavyKit', 'wheelCase', 'rack', 'hands', 'dart',
             'masonry', 'lobFail', 'railSun', 'railGun')
SALES = {
    'pocket': [(14, 'acquire', 12), (13, 'acquire', 38), (11, 'acquire', 40), (6, 'refill', 10),
               (9, 'short', 0), (10, 'short', 0), (14, 'full', 0)],
    'sharps': [(9, 'acquire', 94), (9, 'refill', 9), (14, 'acquire', 12), (12, 'short', 0), (9, 'short', 0)],
    'squadKit': [(10, 'acquire', 68), (11, 'acquire', 40), (10, 'refill', 7)],
    'heavyKit': [(12, 'acquire', 112), (14, 'short', 0), (12, 'short', 0)]
}


def require(passed, description):
    if not passed:
        raise SystemExit('Failed: ' + description)


def check(kind: str, filename: Path):
    lines = filename.read_text(errors='replace').splitlines()
    require(any('PALM_PLAYTEST done,' in line for line in lines), 'unfinished run')
    require(not any(re.search(r'PALM_PLAYTEST (wrong|until .*late after)|Ensure condition failed|: (Fatal|Error):',
                              line) for line in lines), 'timed out or raised an engine error')

    def events(prefix):
        token = 'PALM_' + prefix
        return [dict(re.findall(r'(\w+)=([^ ]+)', line.split('PALM_', 1)[1]))
                for line in lines if token in line]

    shop = events('STORE built ')
    require(len(shop) == 1 and int(shop[0]['stock']) == 15 and int(shop[0]['targets']) == 3, 'store not ready')
    loaded = events('LOADOUT id=')
    require(all(a['mesh'] == '1' for a in loaded), 'equipped weapon without a mesh')
    shots = events('SHOT gun=')
    extra = events('EXTRA shot=')
    reloads = events('EXTRA reload=')
    launch = events('TOSS launch ')
    sales = events('STORE sale=')
    if kind in ('allTen', 'newFive'):
        start = 0 if kind == 'allTen' else 5
        ordered = [gun for gun, _ in groupby(e['gun'] for e in shots)]
        require(ordered == list(FIREARMS[start:]), f'incorrect fire sequence {ordered}')
        selected = [a['id'] for a in loaded]
        scores = events('STORE range ')
        require(len(scores) == len(shots), 'one range score expected per discharge')
        for i, (s, row) in enumerate(zip(shots, scores)):
            gun = s['gun']
            index = FIREARMS.index(gun)
            require(gun in selected and int(row['row']) == ROWS[index], f'weapon mismatch on {i+1} {gun}')
            require(int(s['pellets']) == {'twins': 10, 'shotgun': 8}.get(gun, 1), f'wrong pellets on {gun}')
        hit = {int(a['row']) for a in scores if 0 <= int(a['target']) < 3 and int(a['points']) > 0}
        print('Range hits by item', sorted(hit), 'bursts', Counter(s['gun'] for s in shots))
        require(hit == set(ROWS[start:]), 'no target hit with ' +
                ', '.join(g for g, r in zip(FIREARMS[start:], ROWS[start:]) if r not in hit))
        for i in range(5, 10):
            gun, cap = FIREARMS[i], CAPS[i]
            rounds = [e for e in extra if e['shot'] == gun]
            used = len(rounds)
            require(used > 0 and [int(e['left']) for e in rounds] == list(range(cap-1, cap-used-1, -1)),
                    f'incorrect ammunition change for {gun}')
            loads = [e for e in reloads if e['reload'] == gun]
            require(len(loads) == 1 and int(loads[0]['left']) == cap and int(loads[0]['moved']) == used,
                    f'{gun} failed to reload the exact cost of the volley')
            if gun == 'palma':
                require([int(e['tail']) for e in rounds] == [2, 1, 0], 'wrong burst length')
            if gun == 'breaker':
                require(used >= 10 and float(rounds[-1]['spread']) > float(rounds[0]['spread']), 'no sustained bloom')
            if gun == 'twins':
                require(used == 2, 'double barrel capacity')
        require(not launch and not sales, 'unexpected grenade or purchase on range')
    elif kind == 'masonry':
        directions = ('glass', 'sun', 'under', 'roof', 'clear', 'portal', 'walk', 'passage', 'lip', 'closed')
        blocked = {'glass', 'sun', 'roof', 'portal', 'lip', 'closed'}
        marked = [x.split('say barrier_', 1)[1] for x in lines if 'PALM_PLAYTEST say barrier_' in x]
        states = [x.split('rail ', 1)[1].split()[0] for x in lines if 'PALM_PLAYTEST rail ' in x]
        require(marked == list(directions) and len(states) == len(directions), 'missing probe')
        for side, result in zip(marked, states):
            require(result == ('blocked' if side in blocked else 'complete'), f'{side}: {result}')
    elif kind in ('railSun', 'railGun'):
        require(not events('PLAYTEST rail blocked '), 'camera obstruction')
        count = 5 if kind == 'railGun' else 9
        require(len(events('PLAYTEST rail complete ')) == count, 'missing rail')
    elif kind == 'lobFail':
        require(events('TOSS selected ') and events('TOSS blocked '), 'not obstructed')
        require(not shots and not launch and not events('TOSS burst '), 'grenade passed through cover')
        require(events('TOSS selected ')[0]['left'] == events('TOSS blocked ')[0]['left'], 'inventory loss')
    elif kind == 'rapid':
        tails = [int(a['tail']) for a in extra if a['shot'] == 'palma']
        require(tails == [2, 1, 0, 2, 2, 1, 0], f'uncancelled burst or hidden repeat {tails}')
        require(not reloads, 'reload completed on a different slot')
    elif kind in SALES:
        expected = SALES[kind]
        require(len(sales) == len(expected), f'wrong number of sales: {len(sales)}')
        cash, mask = 120, 1
        for e, (row, deal, price) in zip(sales, expected):
            require((int(e['row']), e['sale'], int(e['paid'])) == (row, deal, price), f'unexpected transaction {e}')
            if deal == 'acquire':
                mask |= 1 << row
            require(int(e['before']) == cash and int(e['mask']) == mask, 'ownership or cash out of sequence')
            cash -= price
            require(int(e['balance']) == cash, 'wrong running balance')
        require(not shots and not launch and not events('BLADE swing '), 'live fire at counter')
        print('Cash', cash, 'ownership mask', mask)
    elif kind == 'marlin':
        contact = events('BLADE contact ')
        require(events('BLADE equipped ') and all(e['mesh'] == '1' for e in events('BLADE equipped ')), 'blade mesh')
        require(any(e['hit'] == '1' for e in contact), 'no valid contact')
        require(any(e['solid'] == '1' for e in contact), 'no practice impact')
        require(events('BLADE cancelled '), 'no stow before contact')
        require(not shots and not launch, 'unexpected discharge in melee test')
    elif kind == 'throw':
        require(len(launch) == 2 and int(launch[0]['left']) == int(launch[1]['left']) + 1, 'two throws, two grenades')
        bounce, burst = events('TOSS bounce '), events('TOSS burst ')
        require(len(burst) == 2 and bounce, 'incomplete grenade path')
        for a, b in zip(launch, burst):
            require(0.5 < float(b['t'])-float(a['t']) < 4., 'wrong fuse length')
        require(not shots, 'fired a gun on the grenade wheel')
    elif kind == 'wheelCase':
        pages = [e['wheel'] for e in events('LOADOUT wheel=')]
        require(pages == ['classic', 'annex', 'annex'], f'wrong pages: {pages}')
        require(events('BLADE equipped ') and 'palma' in [e['id'] for e in loaded], 'second-page selection')
        require(not shots and not launch, 'wheel fired a weapon')
    elif kind == 'rack':
        offered = {int(s['row']) for s in events('STORE select ')}
        require(set(range(9, 15)) <= offered and not sales, f'incomplete preview {offered}')
    elif kind in ('hands', 'dart'):
        begins = events('CUFF begin ')
        require(begins and events('SQUAD gives_up=1'), 'no arrest attempt')
        arrests = events('CUFF taken ')
        if kind == 'hands':
            require(arrests and events('COAST phase=caught '), 'no arrest')
            require(float(arrests[0]['held']) >= 1.89, 'early arrest')
        else:
            require(not arrests and events('CUFF release '), 'could not break contact')
    else:
        built = events('BOARDWALK units=')
        require(len(built) == 1 and built[0]['units'] == '16' and int(built[0]['mask']) == 65535,
                'did not locate all the seafront units')
        require(events('FRONTAGE done '), 'building generation never finished')
    print(kind, 'verified')


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('kind', choices=SCENARIOS)
    ap.add_argument('log', type=Path)
    args = ap.parse_args()
    check(args.kind, args.log)
