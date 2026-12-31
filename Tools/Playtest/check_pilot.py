"""Validate pilot-kerb.txt, pilot-walk.txt (--walk) or a private --recovery replay.

The extended run adds pilot_escape, pilot_boxed and pilot_override sections.
Their starting poses depend on local parked vehicles and are not distributed.
"""
import re
import sys
from pathlib import Path


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def check(text, recovery=False, walk=False):
    done = re.findall(r'PALM_PLAYTEST done, step (\d+) of (\d+)', text)
    require(len(done) == 1 and done[0][0] == done[0][1], 'incomplete run')
    require(not re.search(r'PALM_PLAYTEST (?:script line|wrong|until .* late)|: (?:Error|Fatal):|'
                          r'Assertion failed|Ensure condition failed', text), 'runtime failure')
    cases = re.split(r'PALM_PLAYTEST say pilot_(\w+)', text)
    if walk:
        require(cases[1::2] == ['near', 'clinic', 'drive'], 'missing or repeated walking cases')
        near, clinic, drive = cases[2::2]
        for case in (near, clinic):
            cue = re.findall(r'PALM_PLACES walk here drive_m=(\d+) direct_m=([\d.]+)', case)
            require(len(cue) == 1, 'missing or repeated walking cue')
            metres, direct = map(float, cue[0])
            require(0 < direct <= 30 and metres > direct + 100, 'unexpected walking alternative')
            require(not re.search(r'PALM_(?:PILOT_INPUT|RECOVER|GPS set|PLAYTEST go )|'
                                  r'state=(?:PILOT|TAKE OVER|REVERSE)', case), 'walk started a drive')
        require('state=MANUAL cause=walk' in near, 'pilot did not respect the walking choice')
        require('PALM_PLACES navigate=clinic assist=0' in clinic, 'wrong walking destination')
        preview = re.search(r'PALM_PREVIEW id=clinic drive_m=(\d+) walk_m=[\d.]+ stop=([-\d,]+)', drive)
        actual = re.findall(r'PALM_GPS set car=1 length=(\d+) samples=\d+ stop=([-\d,]+)', drive)
        require(preview and actual == [(preview[1], preview[2])], 'drive changed the preview')
        require('PALM_PLACES navigate=clinic assist=1' in drive and 'cause=start route=MAP PIN' in drive and
                'state=MANUAL cause=toggle' in drive and 'PALM_PLACES walk here' not in drive and
                'state=TAKE OVER' not in drive, 'explicit drive or cancellation failed')
        print('PASS: nearby map pin, clinic walk and explicit drive with manual cancellation')
        return
    expected = ['short_route'] + (['escape', 'boxed', 'override'] if recovery else [])
    require(cases[1::2] == expected, 'missing or repeated cases')
    short = cases[2]
    for section in cases[2::2]:
        # A test setup may position the car before confirming the trip, never during the drive.
        drives = section.split('cause=start route=MAP PIN')
        require(len(drives) == 2 and 'PALM_PLAYTEST go ' not in drives[1], 'unexpected start or reposition')
        damage = [float(d) for d in re.findall(r'PALM_(?:PILOT_INPUT|RECOVER).*?damage=([\d.]+)', section)]
        require(damage and max(damage) == 0., 'missing telemetry or damage')
        preview = re.search(r'PALM_PREVIEW id=armory drive_m=(\d+) walk_m=([\d.]+) stop=([-\d,]+)', section)
        plans = re.findall(r'PALM_GPS set car=1 length=(\d+) samples=\d+ stop=([-\d,]+)', section)
        require(preview and plans == [(preview[1], preview[3])], 'preview differs from selected stop')
        for target in re.findall(r'PALM_GPS replan .*?stop=([-\d,]+)', section):
            require(target == preview[3], 'replan changed kerb')
    for section in cases[2:5:2]:
        require('PALM_GPS arrived' in section and 'state=ARRIVED cause=stop' in section and
                'arrived there' in section and 'state=TAKE OVER' not in section, 'failed to arrive')
    require('PALM_PREVIEW id=clinic' in short and 'PALM_RECOVER' not in short, 'browse or normal drive failed')
    distance = int(re.search(r'PALM_GPS set car=1 length=(\d+)', short)[1])
    require(45 <= distance <= 85, 'unexpected route from home')
    if not recovery:
        print(f'PASS: {distance} m route; cancelled preview preserved the selected destination')
        return
    escape, boxed, override = cases[4::2]
    require(escape.count('state=REVERSE cause=rear-clear') == 1 and
            'state=PILOT cause=recovered' in escape, 'failed to recover in one attempt')
    reverse = re.findall(r'PALM_RECOVER .*?backed_cm=([-\d.]+) rear_cm=([\d.]+) v_cm_s=([-\d.]+) '
                         r'pedal=([-\d.]+) brake=(\d)', escape)
    samples = [list(map(float, row)) for row in reverse]
    require(samples and 450 <= max(s[0] for s in samples) <= 700, 'wrong reverse distance')
    require(any(v < -60 and pedal < 0 and not brake for _, _, v, pedal, brake in samples), 'no reverse motion')
    require(all(v >= -250 and (pedal >= 0 or rear > 125) for _, rear, v, pedal, _ in samples), 'unsafe reverse')
    require('cause=rear-blocked' in boxed and 'state=REVERSE' not in boxed, 'failed to protect rear')
    held = re.findall(r'PALM_RECOVER .*?backed_cm=([-\d.]+) .*?pedal=([-\d.]+) brake=(\d)', boxed)
    require(held and all(abs(float(d)) < 5 and float(p) == 0 and b == '1' for d, p, b in held), 'boxed car moved')
    after = override.split('state=MANUAL cause=player')
    require(len(after) == 2 and 'state=REVERSE' in after[0] and 'PALM_RECOVER' not in after[1], 'brake override failed')
    print(f'PASS: {distance} m route, {max(s[0] for s in samples):.0f} cm reverse, rear guard, driver override')


if __name__ == '__main__':
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] not in ('--recovery', '--walk')):
        sys.exit('Usage: python3 check_pilot.py game.log [--recovery | --walk]')
    check(Path(sys.argv[1]).read_text(encoding='utf-8', errors='replace'), recovery='--recovery' in sys.argv[2:], walk='--walk' in sys.argv[2:])
