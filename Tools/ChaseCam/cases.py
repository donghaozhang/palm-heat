#!/usr/bin/env python3
"""cases.py out.txt name=game.log@hh.mm.ss[:slack] ...   What stood behind the car, frame by frame, out of a game.log.

With palm.DriveCam.Trace 1 the log has the boom of every frame. The boom of before hangs on a spring of 18/s, so what was asked of it can be worked out
backwards. Without the trace there is one PALM_CHASECAM line a second: how far the largest step was, and how near the lens came. A step that fits
one of the four looks ahead (.15, .3, .5, .8 s) gives the depth, the nearest point gives how long it lasted. 'blow:name=game.log@time' takes the blows there."""
import math, re, sys
SOON = (.15, .3, .5, .8)
num = re.compile(r'(\w+)=(-?[\d.]+)')
def lines(path):
    k, last = 0, None
    for l in open(path, errors='replace'):
        m = re.match(r'^\[[\d.]+-([\d.:]+)\]\[ *(\d+)\]', l)
        if not m: continue
        f = int(m.group(2)); k += 1000 if last is not None and f < last else 0; last = f
        yield k + f, m.group(1), l
def spring(x, v, g, r, dt):
    e = math.exp(-r * dt); d = x - g; q = v + r * d
    return g + (d + q * dt) * e, (v - q * r * dt) * e
def back(x, v, x1, dt, r=18.):
    e = math.exp(-r * dt); a = (1 + r * dt) * e
    return (x1 - x * a - v * dt * e) / (1 - a)
def level(want, i): return want - 1. - 3. * (SOON[i] - .15)
def boom(name, path, at):
    P = [(f, t, dict(num.findall(l))) for f, t, l in lines(path) if 'PALM_DRIVECAM mode=chase' in l]
    i = next((n for n, p in enumerate(P) if p[1] >= at), None)
    if i is None or i + 1 >= len(P) or P[i + 1][0] - P[i][0] > 1: return second(name, path, at)       # some frames share a number
    while float(P[i][2]['wanted']) - float(P[i][2]['boom']) < .02: i += 1
    w0 = float(P[i][2]['wanted']); rows, x, v, first = [(w0, w0, 0., -1, -1.)], 0., 0., None          # the frame before: nothing in its way
    dt = float(P[i][2]['dt']); kmh = float(P[i][2]['kmh'])
    for n in range(i, len(P)):
        f, t, d = P[n]
        if n > i and f - P[n - 1][0] > 1: break
        want, b = float(d['wanted']), float(d['boom']); x1 = want - b
        if n - i > 150 or (n - i > 8 and x1 < .02): break
        g = back(x, v, x1, dt); must = -1.; look = 0
        if abs(x1 - x) < .012: g, v1 = x1, 0.                     # the log knows centimetres only: standing still is standing still
        elif g > want - .9 or x1 - x > .24 * max(.1, want - 1. - x): must, g, v1 = x1, x1, 0.   # nothing pulls like that: the thing itself was there
        elif g < x - .02: g, look, v1 = 0., -1, (x1 - x) / dt
        else: _, v1 = spring(x, v, g, 18., dt)
        if look == 0 and must < 0:
            if first is None: first = next((k for k in (3, 2, 1) if kmh > 20. and abs(g - level(want, k)) < .13), 0)       # slowly it is simply there
            left = SOON[first] - (n - i) * dt
            look = next(k for k in range(4) if SOON[k] >= left - .5 * dt) if first else 0
        rows.append((want, b, max(0., g), look, must)); x, v = x1, v1
    return kmh, dt, rows
def second(name, path, at):
    C = [(t, dict(re.findall(r'(\w+)=([^\s]+)', l.split('PALM_CHASECAM', 1)[1]))) for _, t, l in lines(path) if 'PALM_CHASECAM' in l]
    i = next((n for n, c in enumerate(C) if c[0].startswith(at)), None)
    if i is None: sys.exit(f'{name}: nothing at {at}')
    d = C[i][1]; dt = 1. / int(d['frames'])
    near, far = (float(x) / 100 for x in d['far_cm'].split('..')); step = float(d['step_cm']) / 100; want = far
    def largest(k):
        x = v = m = 0.
        for _ in range(12): x1, v = spring(x, v, level(want, k), 18., dt); m = max(m, x1 - x); x = x1
        return m
    k = min((1, 2, 3), key=lambda n: abs(largest(n) - step)); print(f'  {name}: by the second, look {SOON[k]} s would step {largest(k)*100:.0f} cm, the log says {step*100:.0f}')
    rows, x, v = [(want, want, 0., -1, -1.)], 0., 0.
    for n in range(40):
        left = SOON[k] - n * dt; j = next(q for q in range(4) if SOON[q] >= left - .5 * dt); g = level(want, j)
        x, v = spring(x, v, g, 18., dt); rows.append((want, -1., g, j, -1.))
        if x >= want - near - .05: break
    return float(d['kmh']), dt, rows
def blow(name, path, at):
    H, end, v0 = [], {}, None; L = [(f, t, l) for f, t, l in lines(path) if 'PALM_DRIVERIDE blow' in l or 'PALM_CR end' in l or 'PALM_CS crash' in l]
    i = next(n for n, x in enumerate(L) if x[1] >= at and 'DRIVERIDE blow' in x[2]); f0 = L[i][0]
    dt = 1 / 30.; last = f0
    for f, t, l in L:
        if f < f0 - 1: continue
        if f - last > 60: break
        if 'PALM_CS crash' in l and v0 is None: v0 = float(re.search(r' kmh=([\d.]+)', l).group(1))
        if 'DRIVERIDE blow' in l: H.append([(f - f0) * dt, float(re.search(r'into_kmh=([\d.]+)', l).group(1)), int('face=nose' in l), None]); last = f
        if 'PALM_CR end' in l and H: H[-1][3] = float(re.search(r'kmh_now=([\d.]+)', l).group(1))
    v0 = v0 or H[0][1]; v = v0
    for h in H: h[3] = v if h[3] is None else h[3]; v = h[3]
    return dt, H[-1][0] + 3.5, v0, H
out = open(sys.argv[1], 'w')
for a in sys.argv[2:]:
    name, rest = a.split('=', 1); path, at = rest.rsplit('@', 1)
    if name.startswith('blow:'):
        dt, sec, v0, H = blow(name[5:], path, at); out.write(f'blow {name[5:]} {dt:.5f} {sec:.2f} {v0:.1f} {len(H)}\n' + ''.join(f'{t:.3f} {k:.1f} {n} {e:.1f}\n' for t, k, n, e in H))
    else:
        kmh, dt, R = boom(name, path, at); out.write(f'boom {name} {kmh:.0f} {dt:.5f} {len(R)}\n' + ''.join(f'{w:.2f} {b:.2f} {g:.3f} {k} {m:.2f}\n' for w, b, g, k, m in R))
