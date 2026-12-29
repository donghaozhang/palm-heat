"""Verify a recorded Palm Heat Calima run and optional empty-bay control.

Read the real application log, not the replay specification. Does not grade image quality.
"""
import argparse
import hashlib
from pathlib import Path
import math
import re


# Which model the car was built from is told by its two files, not by what the log says. A new model is one new line here, with the counts its own first log shows;
# the lines before it stay for older trees. Counts that belong to another line are refused, and so is a file that has no line.
# The first 16 digits of the SHA-256 of Calima.phv and CalimaTail.pht: vertices and faces with the tail, then without it.
ARCADE = Path(__file__).resolve().parents[2] / 'Resources/PalmDetail/Arcade'
MODELS = {
    ('cec2eb27519acd8c', '1bb3f691c4cd3f37'): ('vertices=169885 faces=219931,58915,17664 ', 'vertices=162694 faces=213223,52207,12868 '),
    ('e5d87a79258ca871', '1bb3f691c4cd3f37'): ('vertices=166121 faces=216807,61687,17690 ', 'vertices=158930 faces=210099,54979,12894 '),
}


def model(arcade):
    names = tuple(hashlib.sha256((arcade / f).read_bytes()).hexdigest()[:16] for f in ('Calima.phv', 'CalimaTail.pht'))
    expect(names in MODELS, f'no counts on record for this model {names}')
    return MODELS[names]


def expect(ok, reason):
    if not ok:
        raise ValueError(reason)


def complete(log):
    for s in ('PALM_PLAYTEST wrong', 'PALM_CLIPS lost', ': Error:', ': Fatal:', 'Fatal error',
              'Ensure condition failed', 'Assertion failed', 'PALM_BOARDABORT id=Calima',
              'PALM_FLEET_ERROR', 'PALM_BOARDBREAK id=Calima', 'PALM_DRIVERIDE blow id=Calima'):
        expect(s not in log, s)
    done = re.findall(r'PALM_PLAYTEST done, step (\d+) of (\d+)', log)
    expect(len(done) == 1 and done[0][0] == done[0][1], 'incomplete playtest')


def fleet(log, active):
    complete(log)
    vehicles = re.findall(r'PALM_GRID86 parked=(\w+) at=(-?\d+),(-?\d+),(-?\d+) super=(\d+)', log)
    bays = {name: tuple(map(int, coords)) for name, *coords in vehicles}
    expect(len(bays) == len(vehicles) and {'Sable', 'Cinder', 'Solano', 'Vespera', 'Scythe',
           'Meteora', 'Brisa', 'ThresherGT', 'Pico'} <= bays.keys(), 'original meet not intact')
    if not active:
        expect('Calima' not in bays and 'PALM_CALIMA ready' not in log and
               'PALM_FLEET_VEHICLE id=Calima ' not in log, 'empty bay contains added car')
        return bays
    expect(log.count('PALM_CALIMA ready parts=12 ') == 1, 'car was not prepared exactly once')
    # With the tail that is built for it, or, with palm.Calima.Tail 0 or without its file, the model alone.
    tail, bare = model(ARCADE)
    counts = tail if re.search(r'PALM_CALIMA_SKIN .*\btail=1', log) else bare
    expect(f'PALM_CALIMA ready parts=12 {counts}' in log, 'unexpected LOD revision')
    expect('Calima' in bays and bays['Calima'][3] == 1, 'missing Calima R')
    x, y, z, _ = bays['Calima']
    expect(abs(z + 18) <= 2, 'bay wrong height')
    nearest = min(math.hypot(x-a, y-b) for name, (a,b,_,_) in bays.items() if name != 'Calima')
    expect(nearest >= 580, f'crowded bay {nearest} cm')
    models = [line for line in log.splitlines() if 'PALM_FLEET_VEHICLE id=Calima ' in line]
    expect(models, 'no assembled vehicle')
    for row in models:
        for key in ('body=old:Calima ', 'mode=native ', 'class=super ', 'doors=2 wheels=4 ',
                    'extras=5 ', 'cabin=old:Calima'):
            expect(key in row, f'incomplete vehicle {key}')
        parts = re.search(r' lods=(\S+) ', row)
        expect(parts and len(re.findall(r':3(?:,|$)', parts[1])) >= 7, 'LOD count')
        wheels = re.search(r' drawnwheels=(.+?) drawnwheelbase=([\d.]+)', row)
        expect(wheels and 297 < float(wheels[2]) < 300, 'wheelbase')
        pts = [tuple(map(float, xyz.split(','))) for xyz in re.findall(r'\(([^)]+)\)', wheels[1])]
        expect(len(pts) == 4 and all(abs(pt[2]-40.934) < .3 for pt in pts), 'wheel heights')
        expect(all(pt[0]*sign > 115 for pt,sign in zip(pts,[1,1,-1,-1])) and
               all(pt[1]*sign > 85 for pt,sign in zip(pts,[-1,1,-1,1])), 'wheel order')
    tuning = [r for r in log.splitlines() if 'PALM_FLEET_HANDLING id=Calima ' in r]
    expect(any('mass=1465 ' in r and 'top=5480 ' in r and 'motor=897 ' in r for r in tuning),
           'handling preset')
    return bays


def drive(log):
    bays = fleet(log, True)
    expect(re.search(r'PALM_SIGNALS_CAR start [^\n]*body=old:Calima [^\n]*lens=1\b', log),
           'lamps defaulted to the bumper')
    expect(re.search(r'PALM_RIDE car id=Calima build=sports [^\n]*travel_cm=6\.4 heft=1\b', log),
           'Calima suspension was not selected')
    stop = re.findall(r'PALM_RIDE stop id=Calima from_kmh=(\d+) braked_s=([\d.]+) '
                      r'dive_deg=([-\d.]+) back_deg=([-\d.]+) swings=(\d+) at_rest_after_s=([\d.]+)', log)
    expect(any(float(speed) >= 70 and abs(float(dive)) < 3.5 and float(settle) < 2.
               for speed, _, dive, _, _, settle in stop), f'brake travel or recovery {stop}')
    arrival = re.findall(r'PALM_CALIMA visit door=1 at=X=([-\d.]+) Y=([-\d.]+) Z=([-\d.]+)', log)
    expect(log.count('PALM_DRIVERIDE in id=Calima ') == 1, 'wrong car on entry')
    expect('PALM_DRIVERFIT body=old:Calima ' in log, 'seat adaptation missing')
    seams = re.findall(r'PALM_BOARD_SEAM id=Calima out=([01]) hip=([\d.]+) head=([\d.]+) '
                       r'foot_l=([\d.]+) foot_r=([\d.]+) yaw=([\d.]+) hands=([\d.]+)/([\d.]+)', log)
    expect([row[0] for row in seams] == ['0', '1'], 'missing transition')
    for row, bound in zip(seams, (5., 8.)):
        expect(float(row[5]) <= 5. and max(map(float, (*row[1:5], *row[6:]))) <= bound,
               f'large boarding discontinuity {row}')
    expect(len(arrival) == 1, 'missing driver door start')
    ax, ay, az = map(float, arrival[0])
    x,y,z,_ = bays['Calima']
    expect(140 <= ax-x <= 270 and abs(ay-y) < 150 and 85 <= az-z < 145, 'unsafe door start')
    expect(log.count('PALM_DRIVERIDE out id=Calima ') == 1, 'wrong car on exit')
    expect(re.findall(r'PALM_PLAYTEST until line=\d+ (\w+) (there|late)', log) ==
           [('seated','there'),('still','there'),('out','there')], 'seating, stopping or exit')
    runs = re.findall(r'PALM_PLAYTEST drive line=\d+ (there|late) after=[\d.]+ at=V\(X=([-\d.]+), '
                      r'Y=([-\d.]+), Z=([-\d.]+)\) kmh=(-?\d+)', log)
    expect(len(runs) == 7 and all(step[0] == 'there' for step in runs), 'missed route checkpoint')
    xyzh = [tuple(map(float, row[1:])) for row in runs]
    top = max(row[-1] for row in xyzh)
    dist = sum(math.hypot(ax-bx, ay-by) for (ax,ay,*_), (bx,by,*_) in
               zip([(x,y)] + xyzh[:-1], xyzh)) / 100
    expect(75 <= top < 123 and 160 < dist < 186, 'route speed or distance')
    expect(all(-450 < a < 350 and 10 < c < 92 for a,b,c,k in xyzh), 'unexpected lane or height')
    expect(all(a[1] < b[1] for a,b in zip(xyzh,xyzh[1:])), 'backward route')
    order = [log.index(key) for key in (' seated there ', 'PALM_PLAYTEST drive line=', ' still there ',
                                         'PALM_DRIVERIDE out id=Calima ', ' out there ')]
    expect(order == sorted(order), 'out-of-order driving events')
    print(f'Calima R · parked {x},{y},{z} · {len(xyzh)} gates · {dist:.1f} m · '
          f'fastest checkpoint {top:.0f} km/h · stopped and exited')
    return bays


def compare(on, off):
    left, right = fleet(on, True), fleet(off, False)
    left.pop('Calima')
    expect(left == right, 'neighbouring cars changed')
    print(f'control verified · {len(right)} other cars in identical bays')


def rain(log):
    fleet(log, True)
    for flag in ['PALM_WEATHER phase=dusk', 'PALM_WEATHER sky=raining ',
                 'PALM_RAIN start', 'PALM_CALIMA visit door=1 ', 'PALM_DRIVERIDE in id=Calima ']:
        expect(flag in log, flag)
    expect(re.search(r'PALM_SIGNALS_CAR start .*?body=old:Calima .*?lens=1\b', log), 'light mounts')
    until = re.findall(r'PALM_PLAYTEST until line=\d+ (\w+) (there|late)', log)
    expect(until == [('seated','there'),('still','there')], 'boarding and braking')
    route = re.findall(r'PALM_PLAYTEST drive line=\d+ (there|late) .*?kmh=(\d+)', log)
    expect(len(route)==7 and all(gate=='there' for gate,_ in route)
           and int(route[-1][1]) >= 80, 'rain route or speed')
    stops = re.findall(r'PALM_RIDE stop id=Calima from_kmh=(\d+) .*?dive_deg=(-?[\d.]+)'
                       r'.*?at_rest_after_s=([\d.]+)',log)
    expect(len(stops)==1 and int(stops[0][0])>=75 and abs(float(stops[0][1]))<3.5 and
           float(stops[0][2])<2., 'rain stop')
    print(f'Rain · 7 gates · stop from {stops[0][0]} km/h · dive {stops[0][1]}° · recovery {stops[0][2]} s')


def read(f):
    return f.read_text(encoding='utf-8', errors='replace')


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('drive', type=Path)
    cli.add_argument('--compare', type=Path, nargs=2, metavar=('WITH','WITHOUT'))
    cli.add_argument('--rain', type=Path, help='additional wet road playtest log')
    args = cli.parse_args()
    drive(read(args.drive))
    if args.compare:
        compare(*map(read,args.compare))
    if args.rain:
        rain(read(args.rain))
