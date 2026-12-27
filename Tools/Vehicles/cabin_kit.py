"""Seams, vents, switches, grilles, mats and light strips of the Calima cabin, laid on the surfaces of Calima.phv.
Usage: cabin_kit.py Calima.phv CalimaCabin.phk   (Python 3, NumPy)
Everything lies within 1.2 cm of what is there. On the seats, the doors and the wheel it stays under 2 mm: a print, not a bump.
"""
import struct
import sys
import zlib

import numpy as np

import cabin_mesh as mesh

SHEET = 25
CELL = dict(grille=(0, 0), mat=(1, 0), blade=(2, 0), metal=(3, 0), belt=(0, 1), buckle=(1, 1), thread=(2, 1), light=(3, 1),
            rubber=(0, 2), switches=(1, 2), pad=(3, 2))


def unit(v):
    return v/np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


class Pile:
    """Triangles in the frame of the car, x ahead, y right, z up."""
    def __init__(self):
        self.p, self.n, self.t, self.u, self.i, self.far = [], [], [], [], [], []

    def add(self, p, n, t, u, tri, far=True):
        base = len(self.p)
        self.p += list(p); self.n += list(n); self.t += list(t); self.u += list(u)
        tri = np.asarray(tri).reshape(-1, 3)
        P, M = np.asarray(p), np.asarray(n)
        # The engine's winding: the cross product of a face looks against its normal.
        c = np.cross(P[tri[:, 1]]-P[tri[:, 0]], P[tri[:, 2]]-P[tri[:, 0]])
        turn = (c*M[tri].sum(1)).sum(1) > 0
        tri = np.where(turn[:, None], tri[:, [0, 2, 1]], tri)
        self.i += (tri+base).tolist()
        if far:
            self.far += (tri+base).tolist()

    def quad(self, a, b, c, d, n, cell, r=(0, 0, 1, 1), far=True):
        """Corners in order round it: a to b runs along u, a to d along v."""
        n = np.broadcast_to(np.asarray(n, float), (4, 3))
        t = unit(np.asarray(b)-a)
        self.add([a, b, c, d], n, [unit(t-m*(t@m)) for m in n], [spot(cell, x, y) for x, y in ((r[0], r[1]), (r[2], r[1]), (r[2], r[3]), (r[0], r[3]))],
                 [[0, 1, 2], [0, 2, 3]], far)


def spot(cell, x, y):
    i, j = CELL[cell]
    wide = 2 if cell == 'switches' else 1
    return ((i+(.02+.96*x)*wide)/4, (j+.02+.96*y)/4)


def edges(car, part, fin, pick=lambda lo, hi: True):
    """Open borders of the shells of one finish, as closed or open lines, with the direction into the shell."""
    out = []
    for s in car:
        if s['part'] != part or s['fin'] != fin:
            continue
        P = mesh.car(s); I = s['L'][0]
        key = np.round(P/.03).astype(int)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        T = inv.ravel()[I]; Q = P[first]
        lab = mesh.shells(P, I)
        for l in np.unique(lab):
            t = T[lab == l]; t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
            if not len(t) or not pick(Q[t].min((0, 1)), Q[t].max((0, 1))):
                continue
            e = np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]); mid = np.concatenate([Q[t].mean(1)]*3)
            k = np.sort(e, 1); _, idx, cnt = np.unique(k, axis=0, return_index=True, return_counts=True)
            nxt = {}
            for a in idx[cnt == 1]:
                nxt.setdefault(e[a, 0], []).append((e[a, 1], mid[a]))
            while nxt:
                start = next(iter(nxt)); at = start; line, into = [], []
                while at in nxt:
                    b, m = nxt[at].pop()
                    if not nxt[at]:
                        del nxt[at]
                    d = unit(Q[b]-Q[at]); w = m-Q[at]
                    line.append(Q[at]); into.append(unit(w-d*(w@d))); at = b
                line.append(Q[at]); into.append(into[-1])
                out.append((np.array(line), np.array(into)))
    return out


def trace(line, into, off, ground, slack=.75, step=.25):
    """The line moved sideways by off (above nought: into its shell) and laid on the ground. Runs of points with their normals."""
    pts, side = [], []
    for a in range(len(line)-1):
        n = max(1, int(np.linalg.norm(line[a+1]-line[a])/step))
        for k in range(n):
            pts.append(line[a]+(line[a+1]-line[a])*k/n); side.append(into[a])
    if len(pts) < 12:
        return []
    side = np.array(side); w = np.exp(-(np.arange(-6, 7)/3.)**2)
    side = unit(np.stack([np.convolve(np.pad(side[:, c], 6, mode='wrap'), w, 'valid') for c in range(3)], 1))
    runs, run = [], []
    for p, s in zip(pts, side):
        d, q, n, _ = ground.close(p+s*off)
        good = d < abs(off)*slack and np.linalg.norm(q-p) > abs(off)*.4
        if run and (not good or np.linalg.norm(q-run[-1][0]) > .9):
            runs.append(run); run = []
        if good and (not run or np.linalg.norm(q-run[-1][0]) > .05):
            run.append((q, n))
    runs.append(run)
    good = []
    for r in runs:
        if len(r) < 8:
            continue
        q = np.array([a for a, _ in r]); n = np.array([a for _, a in r])
        for _ in range(2):
            q[1:-1] = (q[:-2]+q[1:-1]*2+q[2:])/4
        good.append((q, unit(n)))
    return good


def walk(q, n):
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))])
    def at(x):
        return (np.array([np.interp(x, s, q[:, c]) for c in range(3)]), unit(np.array([np.interp(x, s, n[:, c]) for c in range(3)])))
    return s[-1], at


def sew(pile, runs, lift=.05, long=.62, gap=.30, wide=.17):
    made = 0
    for q, n in runs:
        total, at = walk(q, n); x = .2
        while x+long < total:
            (a, na), (b, nb) = at(x), at(x+long)
            x += long+gap
            d = unit(b-a); m = unit(na+nb); s = np.cross(m, d)*wide/2; h = m*lift
            tilt = unit(s)*.55
            pile.add([a-s+h, a+h*1.2, a+s+h, b-s+h, b+h*1.2, b+s+h], unit(np.array([m-tilt, m, m+tilt]*2)), [d]*6,
                     [spot('thread', u, v) for u in (.1, .9) for v in (.1, .5, .9)], [[0, 1, 4], [0, 4, 3], [1, 2, 5], [1, 5, 4]], False)
            made += 1
    return made


def ribbon(pile, runs, cell, wide=.5, lift=.06, step=.9):
    for q, n in runs:
        total, at = walk(q, n); m = max(2, int(total/step))
        last = None
        for k in range(m+1):
            a, na = at(total*k/m); b, _ = at(min(total, total*k/m+.3)); c, _ = at(max(0, total*k/m-.3))
            s = unit(np.cross(na, b-c))*wide/2
            now = (a-s+na*lift, a+s+na*lift, na)
            if last:
                pile.quad(last[0], now[0], now[1], last[1], unit(last[2]+na), cell, (.2, .2, .8, .8))
            last = now


def lay(pile, ground, eye, middle, up, w, h, cell, lift, step=1., fins=None, round_=False, tile=None, grow=None):
    """A print on whatever is seen from eye round middle."""
    d = unit(middle-eye); r = unit(np.cross(up, d)); v = np.cross(d, r)      # r: right as seen by the eye, in this left-handed frame
    nx, ny = max(2, int(w/step)), max(2, int(h/step))
    P = np.full((ny+1, nx+1, 3), np.nan); M = P.copy()
    for j in range(ny+1):
        for i in range(nx+1):
            x, y = i/nx*2-1, j/ny*2-1
            if round_:
                k = max(abs(x), abs(y)); s = np.hypot(x, y)
                if s: x, y = x*k/s, y*k/s
            hit = ground.cast(eye, unit(middle+r*x*w/2-v*y*h/2-eye))
            if hit and abs((hit[1]-middle)@d) < max(w, h)*.6 and (fins is None or hit[3] in fins):
                P[j, i], M[j, i] = hit[1], hit[2]
    n = 0
    U = lambda i, j: ((i/nx*2-1), (j/ny*2-1))
    def uv(i, j):
        x, y = U(i, j)
        if round_:
            k = max(abs(x), abs(y)); s = np.hypot(x, y)
            if s: x, y = x*k/s, y*k/s
        return spot(cell, x/2+.5, y/2+.5)
    size = max(w/nx, h/ny)*2.6
    good = {}
    pts, nor, tan, tex, tri = [], [], [], [], []
    def vertex(i, j):
        if (i, j) not in good:
            good[i, j] = len(pts); m = M[j, i]
            pts.append(P[j, i]+m*lift); nor.append(m); tan.append(unit(r-m*(r@m))); tex.append(uv(i, j))
        return good[i, j]
    for j in range(ny):
        for i in range(nx):
            c = [(i, j), (i+1, j), (i+1, j+1), (i, j+1)]
            q = np.array([P[b, a] for a, b in c])
            if np.isnan(q).any() or np.linalg.norm(q-np.roll(q, 1, 0), axis=1).max() > size:
                continue
            k = [vertex(*a) for a in c]; tri += [[k[0], k[1], k[2]], [k[0], k[2], k[3]]]; n += 1
    if tri:
        pile.add(pts, nor, tan, tex, tri)
    return n/(nx*ny), P, M, r, v


def bar(pile, a, b, n, wide, high, cell):
    """A strip with a flat top on a surface, from a to b."""
    d = unit(b-a); s = unit(np.cross(n, d))*wide/2; t = n*high; e = s*.72
    pile.quad(a-e+t, b-e+t, b+e+t, a+e+t, n, cell, (.1, .3, .9, .4))
    pile.quad(a-s, b-s, b-e+t, a-e+t, unit(-s*2/wide+n*.5), cell, (.1, .1, .9, .3))
    pile.quad(a+e+t, b+e+t, b+s, a+s, unit(s*2/wide+n*.5), cell, (.1, .4, .9, .6))
    pile.quad(a-s, a-e+t, a+e+t, a+s, -d, cell, (.1, .1, .2, .3)); pile.quad(b+s, b+e+t, b-e+t, b-s, d, cell, (.1, .1, .2, .3))


def vent(pile, ground, eye, middle, w, h):
    share, P, M, r, v = lay(pile, ground, eye, middle, np.array([0, 0, 1.]), w, h, 'blade', .08, .8)
    ny, nx = P.shape[0]-1, P.shape[1]-1
    if share < .98:
        raise ValueError(('vent off the panel', share))
    m = unit(M.reshape(-1, 3).mean(0)); edge = lambda x, y: P[int(round(y*ny)), int(round(x*nx))]
    for a, b in (((0, 0), (1, 0)), ((1, 0), (1, 1)), ((1, 1), (0, 1)), ((0, 1), (0, 0))):
        bar(pile, edge(*a), edge(*b), m, .55, .9, 'metal')
    for k in range(1, 6):                       # leaves that look down a little, with a pale lip
        a, b = edge(0, k/6), edge(1, k/6); up = np.cross(unit(b-a), m); up = up if up[2] > 0 else -up
        f = m*.75; g = m*.12+up*.42
        pile.quad(a+g, b+g, b+f, a+f, unit(up+m*.6), 'blade'); pile.quad(a+f, b+f, b+f-up*.12, a+f-up*.12, m, 'metal', (.1, .4, .9, .5))
    c0, c1 = edge(.5, 0), edge(.5, 1); bar(pile, c0, c1, m, .35, .84, 'blade')


def build(car):
    G = lambda part, *fins: mesh.Soup(car, lambda s: s['part'] == part and s['fin'] in fins)
    body, wheel, doors = Pile(), Pile(), {1: Pile(), 2: Pile()}
    leather = G(0, 6)
    cloth = G(0, 7)
    count = {}
    seats = edges(car, 0, 7, lambda lo, hi: hi[2]-lo[2] > 40)
    count['seats'] = sum(sew(body, trace(l, w, .95, cloth)) for l, w in seats)
    wings = edges(car, 0, 6, lambda lo, hi: lo[0] > 60 and hi[2] > 95)
    count['wings'] = sum(sew(body, trace(l, w, 1.1, leather)) for l, w in wings)
    for k in (1, 2):
        side = -1 if k == 1 else 1
        card = G(k, 3)
        rim = edges(car, k, 6)
        count[f'door{k}'] = sum(sew(doors[k], trace(l, w, -1.2, card)) for l, w in rim)
        # A strip of light on the card, a finger's breadth below the insert, from its front to its rear.
        whole = G(k, 3, 5, 6); under = []
        for x in np.arange(-48., 50., 1.5):
            low = None
            for z in np.arange(48., 84., .3):
                hit = whole.cast(np.array([x, side*40., z]), np.array([0., side, 0.]))
                if hit and hit[3] == 6:
                    low = z; break
            if low is not None:
                under.append((x, low))
        under = np.array(under); under[:, 1] = np.convolve(np.pad(under[:, 1], 3, mode='edge'), np.ones(7)/7, 'valid')-1.6
        run, runs = [], []
        for x, z in under:
            hit = whole.cast(np.array([x, side*40., z]), np.array([0., side, 0.]))
            good = hit and hit[3] == 3
            if run and (not good or np.linalg.norm(hit[1]-run[-1][0]) > 3.2):
                runs.append(run); run = []
            if good:
                run.append(hit[1:3])
        runs = [(np.array([p for p, _ in r]), np.array([n for _, n in r])) for r in runs+[run] if len(r) > 5]
        ribbon(doors[k], runs, 'light', .4)
        count[f'strip{k}'] = [(q[0].round().tolist(), q[-1].round().tolist()) for q, _ in runs]
        got = lay(doors[k], card, np.array([30., side*20, 40.]), np.array([33., side*78, 34.]), np.array([0, 0, 1.]), 15, 15, 'grille', .06, 1., (3,), True)
        count[f'speaker{k}'] = round(got[0], 2)
    count['wheel'] = sum(sew(wheel, trace(l, w, .45, G(7, 6), .9), .04, .42, .25, .12) for l, w in edges(car, 7, 6))
    dash = G(0, 3, 6, 28, 2)
    eye = np.array([12., 0, 108.])
    for side in (-1, 1):
        at = np.array([112., side*50.5, 78.])
        hit = dash.cast(eye, unit(at-eye)); vent(body, dash, eye, hit[1], 13, 5.6)
    # The flattest place for the switches on the panel to the right of the wheel.
    best = None
    for yaw in range(26, 52, 2):
        for pitch in range(-32, -17, 2):
            a, b = np.radians(yaw), np.radians(pitch)
            hit = dash.cast(eye, np.array([np.cos(a)*np.cos(b), np.sin(a)*np.cos(b), np.sin(b)]))
            if not hit or hit[3] != 6:
                continue
            trial = Pile(); share, _, M, _, _ = lay(trial, dash, eye, hit[1], np.array([0, 0, 1.]), 14, 7, 'switches', .08, 1.4, (6,))
            if share < 1:
                continue
            even = np.linalg.norm(M.reshape(-1, 3).mean(0))-abs(yaw-36)*.0006
            if best is None or even > best[0]:
                best = even, hit[1]
    if best is None:
        raise ValueError('No even place for the switches')
    count['switches'] = [round(best[0], 3), best[1].round().tolist(), round(lay(body, dash, eye, best[1], np.array([0, 0, 1.]), 14, 7, 'switches', .08, .8, (6,))[0], 2)]
    lit = 0
    for l, w in wings:
        for q, n in trace(l, w, .4, leather, 1.1):
            m = (q[:, 2] > 60) & (q[:, 0] > 92)
            cut = np.flatnonzero(np.diff(np.concatenate([[0], m.astype(int), [0]])))
            ribbon(body, [(q[a:b], n[a:b]) for a, b in zip(cut[::2], cut[1::2]) if b-a > 24], 'light', .36); lit += int(m.sum())
    count['strip'] = lit
    floor = G(0, 4)
    for name, x, y, w, h in (('mat', 114, 0, 40, 32), ('matl', 56, -49, 38, 42), ('matr', 56, 49, 38, 42), ('rearl', -90, -49, 38, 56), ('rearr', -90, 49, 38, 56)):
        # Seen from straight above, u across the car.
        got = lay(body, floor, np.array([x, y, 160.]), np.array([x, y, 11.]), np.array([1., 0, 0]), w, h, 'mat', .22, 2.5, (4,))
        count[name] = round(got[0], 2)
    pedal = mesh.Soup(car, lambda s: s['part'] == 0 and s['fin'] == 4, keep=lambda T: (T[..., 0].min(1) > 128) & (T[..., 2].max(1) > 15))
    for side in (-1, 1):
        count[f'pedal{side}'] = round(lay(body, pedal, np.array([60., side*7, 60.]), np.array([136., side*7, 23.]), np.array([0, 0, 1.]), 6, 14, 'rubber', .1, .7)[0], 2)
    print(count)
    return {0: body, 1: doors[1], 2: doors[2], 7: wheel}


def main():
    car = mesh.load(sys.argv[1])[1]
    piles = build(car)
    out = struct.pack('<I', len(piles))
    for part, p in piles.items():
        piv = [s['piv'] for s in car if s['part'] == part][0]
        P, N, T, U = (np.array(a, float) for a in (p.p, p.n, p.t, p.u))
        N = unit(N); T = unit(T-N*(T*N).sum(1, keepdims=True))
        turn = np.array([-1., -1., 1.])
        I = np.array(p.i, '<u2'); F = np.array(p.far or p.i[:1], '<u2')
        # As in the car itself the second tangent runs against v, so all pictures share one kind of green.
        a, b = P[I[:, 1]]-P[I[:, 0]], P[I[:, 2]]-P[I[:, 0]]; ua, ub = U[I[:, 1]]-U[I[:, 0]], U[I[:, 2]]-U[I[:, 0]]
        down = (b*ua[:, :1]-a*ub[:, :1])*np.sign(ua[:, :1]*ub[:, 1:]-ua[:, 1:]*ub[:, :1])
        sign = np.ones(len(P)); sign[I.ravel()] = -np.sign((np.cross(N, T)[I]*down[:, None]).sum(-1)+1e-12).ravel()
        v = np.concatenate([(P-piv)*turn, N*turn, T*turn, sign[:, None], U], 1).astype('<f4')
        if len(P) > 65000 or not np.isfinite(v).all():
            raise ValueError(part)
        out += struct.pack('<3f4I', *piv, SHEET, len(v), I.size, F.size)+v.tobytes()+I.tobytes()+F.tobytes()
        print('part', part, 'points', len(v), 'triangles', len(I), 'far', len(F))
    with open(sys.argv[2], 'wb') as f:
        f.write(struct.pack('<4sII', b'PHK1', len(out), zlib.crc32(out))+zlib.compress(out, 9))


if __name__ == '__main__':
    main()
