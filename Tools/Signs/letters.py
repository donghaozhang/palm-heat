"""Letters for the signs, as outlines a program can give a depth to. Every letter is drawn here, stroke by stroke; no typeface is read.
Usage: python3 letters.py path/to/Resources/PalmDetail/Signs     (needs numpy)
Writes Letters.phl (outlines, faces and tubes of A to Z in two weights) and Letters_glow.png (how bright the floor of an open letter is round its tube).
All measures are in heights of a capital, from the foot of its left edge.
"""
import struct, sys, zlib
from pathlib import Path
import numpy as np

OPEN, SOLID = 0, 1                      # a channel with a tube in it; a slab for a board
HALF = {OPEN: .108, SOLID: .088}        # half a stroke
WALL = {OPEN: .017, SOLID: .012}        # the lip of the channel; the bevel of the slab
WIDE = {OPEN: 1., SOLID: .84}
STEP = 1 / 176
CELL, ACROSS, DOWN = 128, 8, 4          # of the picture
PAD = .06                               # round a letter in its cell
SPAN = 1. + 2 * PAD

# Between the middles of the outer strokes; then how much closer the neighbours may come on the left and on the right.
WIDTH = dict(A=(.70, .10, .10), B=(.50, 0, .02), C=(.62, .02, .05), D=(.55, 0, .03), E=(.43, 0, .03), F=(.41, 0, .08), G=(.64, .02, .02), H=(.54, 0, 0), I=(0, 0, 0),
             J=(.40, .05, 0), K=(.53, 0, .06), L=(.41, 0, .11), M=(.72, 0, 0), N=(.56, 0, 0), O=(.66, .03, .03), P=(.47, 0, .08), Q=(.66, .03, .03), R=(.50, 0, .03),
             S=(.49, .02, .02), T=(.54, .08, .08), U=(.54, 0, 0), V=(.68, .10, .10), W=(1.02, .08, .08), X=(.60, .05, .05), Y=(.62, .10, .10), Z=(.50, .02, .02))


def bend(cx, cy, rx, ry, a, b, n=40):
    t = np.radians(np.linspace(a, b, n))
    return np.stack([cx + rx * np.cos(t), cy + ry * np.sin(t)], 1)


def curve(*knots, n=16):
    """Through knots (x, y, dx, dy): each with the way the pen goes there."""
    out = [np.array([knots[0][:2]])]
    for p, q in zip(knots, knots[1:]):
        a, da, b, db = map(np.array, (p[:2], p[2:], q[:2], q[2:]))
        far = np.linalg.norm(b - a) * .39
        u = np.linspace(0, 1, n + 1)[1:, None]
        c, d = a + da / np.linalg.norm(da) * far * 1.32, b - db / np.linalg.norm(db) * far * 1.32
        out.append((1 - u) ** 3 * a + 3 * (1 - u) ** 2 * u * c + 3 * (1 - u) * u * u * d + u ** 3 * b)
    return np.concatenate(out)


def letter(ch, h, k):
    """Its strokes as (points, how far each end goes on), its width, and the ways of its tubes."""
    w = WIDTH[ch][0] * k
    l, r, W = h, h + w, w + 2 * h
    m, t, b, q = W / 2, 1 - h, h, .5
    s, u = [], []

    def line(*p, a=0., z=0.):
        s.append((np.array(p, float), a, z))

    def path(p, a=0., z=0.):
        s.append((np.asarray(p, float), a, z))

    def tube(*p):
        u.append(np.concatenate([np.atleast_2d(np.array(x, float)) for x in p]))
    e = h * .95                         # tubes end so far before the end of a stroke
    if ch in 'AV':
        f = (lambda y: y) if ch == 'A' else (lambda y: 1 - y)
        x0 = 1.12 * h
        at = lambda y: x0 + (m - x0) * y
        line((x0, f(0)), (m, f(1)), a=2 * h, z=2 * h)
        line((W - x0, f(0)), (m, f(1)), a=2 * h, z=2 * h)
        top = 1 - 1.75 * h
        tube((at(e), f(e)), (at(top), f(top)), (W - at(top), f(top)), (W - at(e), f(e)))
        if ch == 'A':
            y = .29
            line((at(y), y), (W - at(y), y))
            tube((at(y) + .05, y), (W - at(y) - .05, y))
    elif ch == 'B':
        c = .52
        line((l, 0), (l, 1))
        x1, x2 = l + w * .42, l + w * .46
        up, lo = bend(x1, (t + c) / 2, r - .035 - x1, (t - c) / 2, 90, -90, 28), bend(x2, (c + b) / 2, r - x2, (c - b) / 2, 90, -90, 28)
        path(np.concatenate([[(l, t)], up, [(l, c)]])); path(np.concatenate([[(l, c)], lo, [(l, b)]]))
        tube((l, c), (l, t), up, (l + .10, c)); tube((l + .10, c - .001), lo, (l, b), (l, c - .06))
    elif ch in 'CG':
        o = bend(m, q, w / 2, .5 - h, 47, 313 if ch == 'C' else 360, 72)
        path(o)
        if ch == 'C': tube(bend(m, q, w / 2, .5 - h, 59, 301, 64))
        else:
            y = .47
            line((m + .03, y), (r, y), z=h)
            tube(bend(m, q, w / 2, .5 - h, 59, 350, 72), (r, y), (m + .03 + e, y))
    elif ch == 'D':
        x = l + w * .36
        o = bend(x, q, r - x, .5 - h, 90, -90, 48)
        line((l, 0), (l, 1)); path(np.concatenate([[(l, t)], o, [(l, b)]]))
        tube((l, q), (l, t), o, (l, b), (l, q - .06))
    elif ch in 'EF':
        line((l, 0), (l, 1)); line((l, t), (W, t)); line((l, .51), (W - .05, .51))
        tube((l, e if ch == 'F' else b), (l, t), (W - e, t)); tube((l + .05, .51), (W - .05 - e, .51))
        if ch == 'E': line((l, b), (W, b)); tube((l + .05, b), (W - e, b))
    elif ch == 'H':
        line((l, 0), (l, 1)); line((r, 0), (r, 1)); line((l, .51), (r, .51))
        tube((l, e), (l, 1 - e)); tube((r, e), (r, 1 - e)); tube((l + .05, .51), (r - .05, .51))
    elif ch == 'I': line((l, 0), (l, 1)); tube((l, e), (l, 1 - e))
    elif ch in 'JU':
        rr = min(w / 2, .5 - h) * 1.04
        o = bend(m, b + rr, w / 2, rr, 0, -180, 48)
        if ch == 'U': path(np.concatenate([[(r, 1)], o, [(l, 1)]])); tube((r, 1 - e), o, (l, 1 - e))
        else: path(np.concatenate([[(r, 1)], o[:46]])); tube((r, 1 - e), o[:38])
    elif ch == 'K':
        line((l, 0), (l, 1)); line((l, .33), (r - .01, 1), a=0., z=2 * h); line((l + .33 * (r - l), .56), (r - .02, 0), z=2 * h)
        tube((l, e), (l, 1 - e))
        g = lambda y: l + (r - .01 - l) * (y - .33) / .67
        tube((g(.41), .41), (g(1 - e), 1 - e)); tube((l + .39 * (r - l), .50), (r + .02 - .17 * w, e))
    elif ch == 'L': line((l, 0), (l, 1)); line((l, b), (W, b)); tube((l, 1 - e), (l, b), (W - e, b))
    elif ch in 'MW':
        f = (lambda y: y) if ch == 'M' else (lambda y: 1 - y)
        if ch == 'M':
            line((l, 0), (l, 1)); line((r, 0), (r, 1))
            line((l + .01, 1), (m, 0), a=h, z=2 * h); line((r - .01, 1), (m, 0), a=h, z=2 * h)
            tube((l, e), (l, t - .02), (l + .035, t - .02), (m - .02, e + .03), (m + .02, e + .03), (r - .035, t - .02), (r, t - .02), (r, e))
        else:
            x0 = 1.08 * h
            a, c = (m + x0) / 2 - .01, (m + W - x0) / 2 + .01
            for p, o in (((x0, 1), (a, 0)), ((m, 1), (a, 0)), ((m, 1), (c, 0)), ((W - x0, 1), (c, 0))): line(p, o, a=2 * h, z=2 * h)
            y = 1.5 * h
            g = lambda x, z, v: x + (z - x) * (1 - v)
            tube((g(x0, a, 1 - e), 1 - e), (g(x0, a, y), y), (g(m, a, y), y), (g(m, a, 1 - y), 1 - y), (g(m, c, 1 - y), 1 - y), (g(m, c, y), y), (g(W - x0, c, y), y), (g(W - x0, c, 1 - e), 1 - e))
    elif ch == 'N':
        line((l, 0), (l, 1)); line((r, 0), (r, 1)); line((l, 1), (r, 0), a=2 * h, z=2 * h)
        tube((l, e), (l, t), (l + .02, t), (r - .02, b), (r, b), (r, 1 - e))
    elif ch in 'OQ':
        path(bend(m, q, w / 2, .5 - h, 0, 360, 96)); tube(bend(m, q, w / 2, .5 - h, -87, 264, 90))
        if ch == 'Q': line((m + .06, .30), (W - .02, -.02), z=h); tube((m + .08, .28), (m + .20, .165))
    elif ch in 'PR':
        c, x = .45 if ch == 'P' else .47, l + w * .45
        o = bend(x, (t + c) / 2, r - x, (t - c) / 2, 90, -90, 32)
        line((l, 0), (l, 1)); path(np.concatenate([[(l, t)], o, [(l, c)]]))
        tube((l, e), (l, t), o, (l + .05, c))
        if ch == 'R': line((x, c), (r - .02, 0), z=2 * h); tube((x + .02, c - .05), (x + (r - .02 - x) * (1 - e / c), e))
    elif ch == 'S':
        o = curve((r - .015, .745, -.42, .90), (m, t, -1, 0), (l + .012, .715, 0, -1), (m, .505, 1, -.42), (r - .004, .285, 0, -1), (m, b, -1, 0), (l + .01, .255, -.42, .90))
        path(o); tube(o[5:-5])
    elif ch == 'T': line((0, t), (W, t)); line((m, 0), (m, 1)); tube((e, t), (W - e, t)); tube((m, t - .06), (m, e))
    elif ch == 'X':
        x0 = 1.12 * h
        for a, c in ((x0, W - x0), (W - x0, x0)): line((a, 1), (c, 0), a=2 * h, z=2 * h)
        g = lambda y: x0 + (W - 2 * x0) * y
        tube((g(e), e), (g(1 - e), 1 - e)); tube((g(e), 1 - e), (g(.44), .56)); tube((g(.56), .44), (g(1 - e), e))
    elif ch == 'Y':
        x0, y = 1.12 * h, .44
        line((x0, 1), (m, y), a=2 * h); line((W - x0, 1), (m, y), a=2 * h); line((m, 0), (m, y + .04))
        g = lambda v: x0 + (m - x0) * (1 - v) / (1 - y)
        tube((g(1 - e), 1 - e), (m, y + .02), (W - g(1 - e), 1 - e)); tube((m, y - .05), (m, e))
    elif ch == 'Z':
        line((0, t), (W, t)); line((0, b), (W, b)); line((1.3 * h, b), (W - 1.3 * h, t))
        tube((e, t), (r - .01, t), (l + .01, b), (W - e, b))
    return s, W, u


def field(strokes, W, h, x, y):
    """How far a point is from the edge of the letter: below 0 inside it."""
    all_ = np.full(x.shape, 9.)
    for p, a, z in strokes:
        d = np.full(x.shape, 9.)
        n = len(p) - 1
        legs = np.hypot(*(p[1:] - p[:-1]).T)
        gone, whole = np.concatenate([[0.], np.cumsum(legs)]), float(legs.sum())
        # At its ends a stroke is cut straight; between two pieces of a curve the pen is round.
        first, last = (p[1] - p[0]) / max(legs[0], 1e-9), (p[-1] - p[-2]) / max(legs[-1], 1e-9)
        lo = -((x - p[0][0]) * first[0] + (y - p[0][1]) * first[1]) - a
        hi = (x - p[-1][0]) * last[0] + (y - p[-1][1]) * last[1] - z
        shut = np.hypot(*(p[-1] - p[0])) < 1e-6
        for i in range(n):
            if legs[i] < 1e-9: continue
            o, v = p[i], (p[i + 1] - p[i]) / legs[i]
            along = (x - o[0]) * v[0] + (y - o[1]) * v[1]
            near = np.clip(along, -a if i == 0 else 0., legs[i] + (z if i == n - 1 else 0.))
            f = np.hypot(x - o[0] - near * v[0], y - o[1] - near * v[1]) - h
            if shut: pass
            elif gone[i] < 2.4 * h: f = np.maximum(f, lo)
            if not shut and whole - gone[i + 1] < 2.4 * h: f = np.maximum(f, hi)
            d = np.minimum(d, f)
        all_ = np.minimum(all_, d)
    return np.maximum.reduce([all_, -y, y - 1, -x, x - W])


def loops(f, level, x0, y0):
    """The line where f is level, with what is inside to its left."""
    g = f - level
    g[g == 0] = 1e-9
    ny, nx = g.shape
    inside = g < 0
    follow = {}
    # Every edge of the lattice that is crossed is a point; every cell leads from one to the next.
    code = inside[:-1, :-1] * 1 + inside[:-1, 1:] * 2 + inside[1:, 1:] * 4 + inside[1:, :-1] * 8
    ys, xs = np.nonzero((code > 0) & (code < 15))
    ways = {1: ['WS'], 2: ['SE'], 3: ['WE'], 4: ['EN'], 6: ['SN'], 7: ['WN'], 8: ['NW'], 9: ['NS'], 11: ['NE'], 12: ['EW'], 13: ['ES'], 14: ['SW'], 5: ['WS', 'EN'], 10: ['SE', 'NW']}
    for j, i in zip(ys.tolist(), xs.tolist()):
        name = dict(S=('h', j, i), N=('h', j + 1, i), W=('v', j, i), E=('v', j, i + 1))
        for way in ways[int(code[j, i])]: follow[name[way[1]]] = name[way[0]]

    def spot(k):
        kind, j, i = k
        a, b = g[j, i], g[j, i + 1] if kind == 'h' else g[j + 1, i]
        t = a / (a - b)
        return (x0 + (i + t) * STEP, y0 + j * STEP) if kind == 'h' else (x0 + i * STEP, y0 + (j + t) * STEP)
    out = []
    while follow:
        first = k = next(iter(follow))
        ring = []
        while k in follow:
            ring.append(spot(k)); k = follow.pop(k)
        assert k == first, 'an open line'
        ring = np.array(ring)
        if len(ring) > 8: out.append(thin(ring))
    return out


def thin(p, tol=.00115):
    """Leaves out what a straight line says as well."""
    n = len(p)
    far = int(np.argmax(((p - p[0]) ** 2).sum(1)))
    keep = np.zeros(n + 1, bool); keep[[0, far, n]] = True
    q = np.concatenate([p, p[:1]])
    todo = [(0, far), (far, n)]
    while todo:
        a, b = todo.pop()
        if b - a < 2: continue
        v = q[b] - q[a]; long = np.hypot(*v)
        c = q[a + 1:b] - q[a]
        d = np.abs(c[:, 0] * v[1] - c[:, 1] * v[0]) / long if long > 1e-9 else np.hypot(c[:, 0], c[:, 1])
        i = int(np.argmax(d))
        if d[i] > tol: keep[a + 1 + i] = True; todo += [(a, a + 1 + i), (a + 1 + i, b)]
    return p[keep[:n]]


def area(p): return float((p[:, 0] * np.roll(p[:, 1], -1) - np.roll(p[:, 0], -1) * p[:, 1]).sum() / 2)


def within(p, q):
    """Whether the point p is inside the loop q."""
    a, b = q, np.roll(q, -1, 0)
    c = (a[:, 1] > p[1]) != (b[:, 1] > p[1])
    with np.errstate(divide='ignore', invalid='ignore'): x = (b[:, 0] - a[:, 0]) * (p[1] - a[:, 1]) / (b[:, 1] - a[:, 1]) + a[:, 0]
    return bool((c & (p[0] < x)).sum() % 2)


def ears(outer, holes):
    """Triangles of a loop with holes, as places in the points one after the other: first the loop, then the holes."""
    pts = np.concatenate([outer] + holes)
    ring, start = list(range(len(outer))), len(outer)
    if area(outer) < 0: ring.reverse()
    cross = lambda a, b, c: (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    P = [tuple(map(float, x)) for x in pts]
    todo = []
    for hole in holes:
        ids = list(range(start, start + len(hole))); start += len(hole)
        if area(hole) > 0: ids.reverse()
        todo.append(ids)
    todo.sort(key=lambda ids: -max(P[i][0] for i in ids))
    for ids in todo:
        k = max(range(len(ids)), key=lambda i: P[ids[i]][0]); ids = ids[k:] + ids[:k]
        a = P[ids[0]]
        # The nearest corner of the ring that sees it.
        order = sorted(range(len(ring)), key=lambda i: (P[ring[i]][0] - a[0]) ** 2 + (P[ring[i]][1] - a[1]) ** 2)
        for i in order:
            c = P[ring[i]]
            free = True
            for loop in (ring, ids):
                for j in range(len(loop)):
                    p, q = P[loop[j]], P[loop[(j + 1) % len(loop)]]
                    if p in (a, c) or q in (a, c): continue
                    if (cross(a, c, p) > 0) != (cross(a, c, q) > 0) and (cross(p, q, a) > 0) != (cross(p, q, c) > 0): free = False; break
                if not free: break
            prev, nxt = P[ring[i - 1]], P[ring[(i + 1) % len(ring)]]
            sees = (cross(prev, c, a) > 0 or cross(c, nxt, a) > 0) if cross(prev, c, nxt) < 0 else (cross(prev, c, a) > 0 and cross(c, nxt, a) > 0)
            if free and sees: ring = ring[:i + 1] + ids + [ids[0]] + ring[i:]; break
        else: raise RuntimeError('a hole that nothing sees')
    tris, stuck = [], 0
    while len(ring) > 3 and stuck < 2:
        best, pick = -1., None
        n = len(ring)
        loose = 1e-12 if not stuck else -1e-9
        arr = np.array([P[i] for i in ring])
        for i in range(n):
            a, b, c = arr[i - 1], arr[i], arr[(i + 1) % n]
            v = cross(a, b, c)
            if v <= loose: continue
            c1 = (b[0] - a[0]) * (arr[:, 1] - a[1]) - (b[1] - a[1]) * (arr[:, 0] - a[0])
            c2 = (c[0] - b[0]) * (arr[:, 1] - b[1]) - (c[1] - b[1]) * (arr[:, 0] - b[0])
            c3 = (a[0] - c[0]) * (arr[:, 1] - c[1]) - (a[1] - c[1]) * (arr[:, 0] - c[0])
            hit = (c1 > 1e-12) & (c2 > 1e-12) & (c3 > 1e-12)
            hit |= (c1 >= -1e-12) & (c2 >= -1e-12) & (c3 >= -1e-12) & ~((np.abs(arr - a).sum(1) < 1e-12) | (np.abs(arr - b).sum(1) < 1e-12) | (np.abs(arr - c).sum(1) < 1e-12))
            if hit.any(): continue
            # The roundest first: no slivers over the whole letter.
            size = v / (np.hypot(*(b - a)) * np.hypot(*(c - b)) + np.hypot(*(c - a)) ** 2)
            if size > best: best, pick = size, i
        if pick is None: stuck += 1; continue
        stuck = 0
        tris.append((ring[pick - 1], ring[pick], ring[(pick + 1) % n])); ring.pop(pick)
    if len(ring) == 3: tris.append(tuple(ring))
    return tris


def faces(rings):
    """All that lies inside these loops: those that turn left are edges, the others holes."""
    at = np.cumsum([0] + [len(r) for r in rings])
    out = []
    for i, r in enumerate(rings):
        if area(r) < 0: continue
        inner = [j for j, o in enumerate(rings) if area(o) < 0 and within(o[0], r)]
        where = np.concatenate([np.arange(at[j], at[j] + len(rings[j])) for j in [i] + inner])
        out += [tuple(int(where[k]) for k in t) for t in ears(r, [rings[j] for j in inner])]
    return out


def lip(outer, inner):
    """What lies between each loop and the one a wall's thickness inside the stroke."""
    at = np.cumsum([0] + [len(r) for r in outer + inner])
    out = []
    for i, a in enumerate(outer):
        same = [j for j, b in enumerate(inner) if area(a) * area(b) > 0]
        j = min(same, key=lambda j: np.abs(inner[j].min(0) - a.min(0)).sum() + np.abs(inner[j].max(0) - a.max(0)).sum())
        big, small = (i, len(outer) + j) if area(a) > 0 else (len(outer) + j, i)
        rings = outer + inner
        where = np.concatenate([np.arange(at[k], at[k] + len(rings[k])) for k in (big, small)])
        out += [tuple(int(where[k]) for k in t) for t in ears(rings[big], [rings[small]])]
    return out


def png(path, dots):
    h, w = dots.shape
    raw = b''.join(b'\0' + dots[y].tobytes() for y in range(h))
    part = lambda kind, data: struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    path.write_bytes(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 0, 0, 0, 0)) + part(b'IDAT', zlib.compress(raw, 9)) + part(b'IEND', b''))


def main(out):
    out = Path(out); out.mkdir(parents=True, exist_ok=True)
    body, sheet, total = b'', np.zeros((CELL * DOWN, CELL * ACROSS), np.float32), 0
    for weight in (OPEN, SOLID):
        h = HALF[weight]
        for place, ch in enumerate(sorted(WIDTH)):
            strokes, W, tubes = letter(ch, h, WIDE[weight])
            x0 = y0 = -4.5 * STEP
            xs, ys = np.arange(x0, W + 5 * STEP, STEP), np.arange(y0, 1 + 5 * STEP, STEP)
            f = field(strokes, W, h, *np.meshgrid(xs, ys))
            outer, inner = loops(f.copy(), 0., x0, y0), loops(f.copy(), -WALL[weight], x0, y0)
            assert len(outer) == len(inner) and [area(r) > 0 for r in outer].count(True) == [area(r) > 0 for r in inner].count(True), ch
            fill, back, ring = faces(inner), faces(outer), lip(outer, inner)
            got = sum(area(r) for r in inner)
            P = np.concatenate(inner); T = np.array(fill)
            made = float((((P[T[:, 1], 0] - P[T[:, 0], 0]) * (P[T[:, 2], 1] - P[T[:, 0], 1]) - (P[T[:, 1], 1] - P[T[:, 0], 1]) * (P[T[:, 2], 0] - P[T[:, 0], 0])) / 2).sum())
            assert abs(got - made) < 2e-3, (ch, got, made)
            tubes = tubes if weight == OPEN else []
            body += struct.pack('<IIfff5I', ord(ch), weight, W, WIDTH[ch][1], WIDTH[ch][2], len(outer), len(inner), len(tubes), len(fill) * 3, (len(back) + 0) * 3)
            body += struct.pack('<I', len(ring) * 3)
            for r in outer + inner + tubes: body += struct.pack('<I', len(r)) + r.astype('<f4').tobytes()
            for t in (fill, back, ring): body += np.array(t, '<u2').tobytes()
            total += len(fill) + len(back) + len(ring) + 2 * sum(map(len, outer + inner))
            if weight != OPEN: continue
            # Light falls off from the tube; what it leaves out of the corners of the channel is what makes it look deep.
            g = (np.arange(CELL) + .5) / CELL * SPAN - PAD
            gx, gy = np.meshgrid(g - (1 - min(W, 1.)) / 2 if W <= 1 else g * W, 1 - g)
            d = np.full(gx.shape, 9.)
            for p in tubes:
                for a, b in zip(p, p[1:]):
                    v = b - a; long = max(float(v @ v), 1e-12)
                    k = np.clip(((gx - a[0]) * v[0] + (gy - a[1]) * v[1]) / long, 0, 1)
                    d = np.minimum(d, np.hypot(gx - a[0] - k * v[0], gy - a[1] - k * v[1]))
            j, i = divmod(place, ACROSS)
            sheet[j * CELL:(j + 1) * CELL, i * CELL:(i + 1) * CELL] = np.clip(1.05 / (1 + (d / (h * .42)) ** 2), .06, 1.)
    body = struct.pack('<IffI', 2 * len(WIDTH), HALF[OPEN], WALL[OPEN], CELL) + body
    (out / 'Letters.phl').write_bytes(struct.pack('<II', 0x314C4850, zlib.crc32(body)) + body)
    png(out / 'Letters_glow.png', np.round(sheet * 255).astype(np.uint8))
    print('letters', 2 * len(WIDTH), 'triangles without tubes', total, 'bytes', (out / 'Letters.phl').stat().st_size, (out / 'Letters_glow.png').stat().st_size)


if __name__ == '__main__':
    main(sys.argv[-1])
