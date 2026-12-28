"""Original small hardware of the Calima, seen from a step away: what is behind the covers of its lamps, brakes, and the seam of rim and tyre.
The lamps are fitted into the openings of Calima.phv, so run it again whenever the body is rebuilt.
Usage: python3 calima_jewel.py Calima.phv CalimaJewel.pht        (Python 3.11+ and NumPy)

PJW1: magic, raw size, CRC-32, then zlib data: number of parts; for each its middle (x, y, z) and its number of sections; for each section the
slot, the number of vertices, three index counts, 12 floats a vertex as in PHV1, then three lists of indices, one for each distance.
"""
import argparse
import struct
import zlib
from pathlib import Path

import numpy as np

TURN = np.array([-1., -1., 1.])         # the space of the car (ahead +X, right +Y) and that of its meshes
(BEZEL, LINING, CHROME, GUIDE, GUIDEFAR, LENS, BEAM, COVER, CUP, CHIP, RUN, TAILFAR, REFLEX, RUBY, DISC, IRON, HAT, STEEL, PAD, CALIPER, LETTER,
 RUBBER, SEAM, POLISH, PATCH) = range(25)
NEAR, MID, FAR = (0,), (0, 1), (0, 1, 2)
PEN = {'C': [[(1, .85), (.75, 1), (.25, 1), (0, .8), (0, .2), (.25, 0), (.75, 0), (1, .15)]],
       'A': [[(0, 0), (.5, 1), (1, 0)], [(.2, .34), (.8, .34)]], 'L': [[(0, 1), (0, 0), (.9, 0)]], 'I': [[(.5, 1), (.5, 0)]],
       'M': [[(0, 0), (.08, 1), (.5, .3), (.92, 1), (1, 0)]], 'R': [[(0, 0), (0, 1), (.8, 1), (1, .8), (.8, .52), (0, .52)], [(.5, .52), (1, 0)]],
       '0': [[(.3, 1), (.7, 1), (1, .75), (1, .25), (.7, 0), (.3, 0), (0, .25), (0, .75), (.3, 1)]], '1': [[(.2, .8), (.55, 1), (.55, 0)]],
       '2': [[(0, .8), (.25, 1), (.75, 1), (1, .8), (1, .6), (0, 0), (1, 0)]], '3': [[(0, .9), (.3, 1), (.8, 1), (1, .8), (.8, .52), (.4, .52)], [(.8, .52), (1, .25), (.75, 0), (.25, 0), (0, .12)]],
       '5': [[(1, 1), (.1, 1), (0, .55), (.6, .6), (1, .4), (1, .2), (.7, 0), (.2, 0), (0, .12)]], 'Z': [[(0, 1), (1, 1), (0, 0), (1, 0)]], '/': [[(.1, -.1), (.9, 1.1)]], ' ': []}


def read(path):
    """Of each part: its middle and its sections (finish, vertices, faces of the finest form)."""
    raw = zlib.decompress(Path(path).read_bytes()[12:])
    pictures, finishes, parts = struct.unpack_from('<III', raw, 384)
    at = 396
    for _ in range(pictures):
        _, w, h = struct.unpack_from('<III', raw, at)
        at += 12+3*w*h
    at += 44*finishes
    out = []
    for _ in range(parts):
        *pivot, sections = struct.unpack_from('<3fI', raw, at)
        at += 16
        mine = []
        for _ in range(sections):
            finish, count, a, b, c = struct.unpack_from('<II3I', raw, at)
            at += 20
            v = np.frombuffer(raw, '<f4', count*12, at).reshape(-1, 12).astype(float)
            at += count*48
            mine.append((finish, v, np.frombuffer(raw, '<u2', a, at).reshape(-1, 3).astype(int)))
            at += 2*(a+b+c)
        out.append((np.array(pivot), mine))
    return out


class Part:
    def __init__(self, pivot=(0, 0, 0), turn=TURN):
        self.pivot, self.turn, self.sections = np.array(pivot, float), turn, {}

    def grid(self, slot, points, out, lods=NEAR, uv=None):
        """A sheet of rows and columns, smooth all over. out: somewhere on the side it is seen from, for the whole or for each point."""
        points = np.asarray(points, float)
        r, c = points.shape[:2]
        down, over = np.gradient(points, axis=0), np.gradient(points, axis=1)
        if np.linalg.norm(points[:, 0]-points[:, -1]) < 1.e-6*r and c > 3:       # goes round and closes
            over[:, 0] = over[:, -1] = (points[:, 1]-points[:, -2])/2
        n = np.cross(down, over)
        size = np.linalg.norm(n, axis=2)
        lost = size < 1.e-9
        if lost.all():
            return
        if lost.any():
            n[lost] = (n[~lost]/size[~lost][:, None]).mean(0)
        n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1.e-12)
        if (n*out).sum() < 0:
            n = -n
        flat = np.linalg.norm(over, axis=2) < 1.e-9
        over[flat] = down[flat]
        t = over-(over*n).sum(2, keepdims=True)*n
        weak = np.linalg.norm(t, axis=2) < 1.e-9
        t[weak] = np.cross(n[weak], [.31, .57, .76])
        t /= np.linalg.norm(t, axis=2, keepdims=True)
        k = np.arange(r*c).reshape(r, c)
        tri = np.concatenate([np.stack([k[:-1, :-1], k[:-1, 1:], k[1:, :-1]], 2).reshape(-1, 3), np.stack([k[:-1, 1:], k[1:, 1:], k[1:, :-1]], 2).reshape(-1, 3)])
        self.add(slot, points.reshape(-1, 3), n.reshape(-1, 3), tri, lods, t.reshape(-1, 3), None if uv is None else np.asarray(uv, float).reshape(-1, 2))

    def add(self, slot, p, n, tri, lods, t=None, uv=None, hand=1.):
        g = np.cross(p[tri[:, 1]]-p[tri[:, 0]], p[tri[:, 2]]-p[tri[:, 0]])
        keep = np.linalg.norm(g, axis=1) > 1.e-7
        flip = (g*n[tri].mean(1)).sum(1) > 0                   # the engine takes the other hand
        tri = tri.copy()
        tri[flip] = tri[flip][:, [0, 2, 1]]
        tri = tri[keep]
        if t is None:
            t = np.cross(n, [.31, .57, .76])
            t /= np.linalg.norm(t, axis=1, keepdims=True)
        if uv is None:
            uv = np.full((len(p), 2), .5)
        verts, faces = self.sections.setdefault(slot, ([], ([], [], [])))
        first = sum(map(len, verts))
        verts.append(np.column_stack((p*self.turn-self.pivot, n*self.turn, t*self.turn, np.broadcast_to(hand, len(p)), uv)))
        for lod in lods:
            faces[lod].append(tri+first)

    def bytes(self, name):
        raw = bytearray(struct.pack('<3fI', *self.pivot, len(self.sections)))
        total = [0, 0, 0]
        for slot, (v, faces) in sorted(self.sections.items()):
            v = np.concatenate(v).astype('<f4')
            f = [np.concatenate(x).astype('<u2') if x else np.zeros((0, 3), '<u2') for x in faces]
            if len(v) > 60000 or not np.isfinite(v).all():
                raise ValueError((name, slot, len(v)))
            raw += struct.pack('<II3I', slot, len(v), *(3*len(x) for x in f))+v.tobytes()+b''.join(x.tobytes() for x in f)
            total = [a+len(b) for a, b in zip(total, f)]
        print(f'{name:12} sections {len(self.sections):2} faces', *total)
        return bytes(raw)


# ---------------------------------------------------------------- lamps

def frame(a, b, out):
    """Along the lamp, up across it and out of it."""
    along = (b-a)/np.linalg.norm(b-a)
    out = out-(out@along)*along
    out /= np.linalg.norm(out)
    up = np.cross(out, along)
    return along, up if up[2] > 0 else -up, out


def depth(tris, origin, axes, box, cell):
    """A picture of how far out the outermost skin lies at each place of the plane along and up."""
    q = tris-origin
    u, v, w = (q@a for a in axes)
    nu, nv = int((box[1]-box[0])/cell)+1, int((box[3]-box[2])/cell)+1
    d = np.full((nv, nu), -1.e9)
    k = (u.max(1) > box[0]) & (u.min(1) < box[1]) & (v.max(1) > box[2]) & (v.min(1) < box[3]) & (w.max(1) > -60)
    for a, b, c in zip((u[k]-box[0])/cell, (v[k]-box[2])/cell, w[k]):
        lo, hi = np.maximum(np.ceil([a.min(), b.min()]).astype(int), 0), np.minimum(np.floor([a.max(), b.max()]).astype(int), [nu-1, nv-1])
        area = (a[1]-a[0])*(b[2]-b[0])-(a[2]-a[0])*(b[1]-b[0])
        if (hi < lo).any() or abs(area) < 1.e-9:
            continue
        x, y = np.meshgrid(np.arange(lo[0], hi[0]+1), np.arange(lo[1], hi[1]+1))
        p = ((x-a[0])*(b[2]-b[0])-(a[2]-a[0])*(y-b[0]))/area
        r = ((a[1]-a[0])*(y-b[0])-(x-a[0])*(b[1]-b[0]))/area
        inside = (p >= -1.e-6) & (r >= -1.e-6) & (p+r <= 1+1.e-6)
        s = d[lo[1]:hi[1]+1, lo[0]:hi[0]+1]
        s[inside] = np.maximum(s[inside], ((1-p-r)*c[0]+p*c[1]+r*c[2])[inside])
    return d


def smooth(x, y, order=5):
    return np.polynomial.Polynomial.fit(x, y, order)(x)


class Opening:
    """The hole in the skin that a lamp of the model lies in: its lower and its upper rim, station by station."""
    def __init__(self, skin, lamp, a, b, out, ends, lens=False, stations=45):
        a, b = np.array(a, float), np.array(b, float)
        self.at, self.axes = a, frame(a, b, np.array(out, float))
        long, cell = np.linalg.norm(b-a), .1
        box = (-4, long+4, -8, 8)
        s, q = depth(skin, a, self.axes, box, cell), depth(lamp, a, self.axes, box, cell)
        vs = box[2]+cell*np.arange(s.shape[0])
        rows = []
        for i in range(s.shape[1]):
            u = box[0]+cell*i
            own = q[:, i] > -1.e8
            if u < ends[0]-.3 or u > ends[1]+.3 or not own.any():
                continue
            mid = int(round(np.nonzero(own)[0].mean()))
            level = np.median(q[own, i])
            if lens:                                              # it fills its hole: take its own rim
                lo, hi = np.nonzero(own)[0][[0, -1]]
                rows.append((u, vs[lo], vs[hi], q[lo:lo+2, i].max(), q[hi-1:hi+1, i].max()))
                continue
            free = s[:, i] < level-1.9
            lo = hi = mid
            while lo > 0 and free[lo-1]:
                lo -= 1
            while hi < len(vs)-1 and free[hi+1]:
                hi += 1
            rows.append((u, vs[lo], vs[hi], s[max(lo-2, 0), i], s[min(hi+2, len(vs)-1), i]))
        rows = np.array(rows)
        u = np.linspace(ends[0], ends[1], stations)
        self.u = u
        self.low, self.high, self.lowout, self.highout = (smooth(u, np.interp(u, rows[:, 0], rows[:, k]), 6) for k in (1, 2, 3, 4))
        thin = self.high-self.low < .5
        mid = (self.low+self.high)/2
        self.low[thin], self.high[thin] = mid[thin]-.25, mid[thin]+.25

    def place(self, u, v, w, side=1):
        p = self.at+np.multiply.outer(u, self.axes[0])+np.multiply.outer(v, self.axes[1])+np.multiply.outer(w, self.axes[2])
        return p*[1, side, 1]

    def out(self, side, away=1.):
        return self.axes[2]*[1, side, 1]*away

    def dot(self, u, name):
        return np.interp(u, self.u, getattr(self, name))


def tube(part, slot, o, side, u, v, w, radius, lods, sides=8, whole=False):
    """A round bar that runs along the lamp; only the half of it that one sees, unless whole."""
    a = np.linspace(0, 2*np.pi, sides+1) if whole else np.linspace(-.15*np.pi, 1.15*np.pi, sides+1)
    p = np.stack([o.place(u, v+radius*np.cos(k), w+radius*np.sin(k), side) for k in a])
    c = o.place(u, v, w, side)
    part.grid(slot, p, p-c, lods)


def bowl(part, slot, o, side, u, v, w, rings, sides, lods, seen=1):
    """Round about an axis that points out of the lamp: smooth over all the rings (radius, out)."""
    a = np.linspace(0, 2*np.pi, sides+1)
    p = np.stack([o.place(u+r*np.cos(a), v+r*np.sin(a), np.full(len(a), w+h), side) for r, h in rings])
    c = o.place(np.full(len(a), u), np.full(len(a), v), np.full(len(a), w+rings[0][1]-3.*seen), side)
    part.grid(slot, p, (p-c)*seen, lods)


def cells(part, o, side, us, v0, v1, w, deep, lods, chip=.3):
    """Reflectors like little pyramids that open towards one, each with a lamp of its own at the bottom."""
    for a, b in zip(us, us[1:]):
        g = .09
        m = (a+b)/2
        lo, hi = float(v0(m)), float(v1(m))
        if hi-lo < .7:
            continue
        k = min(chip*(hi-lo), .3*(b-a), .34)
        c = (lo+hi)/2
        f = float(w(m))
        rim = [(a+g, lo+g), (b-g, lo+g), (b-g, hi-g), (a+g, hi-g)]
        eye = [(m-k, c-k), (m+k, c-k), (m+k, c+k), (m-k, c+k)]
        if 0 in lods:
            for i in range(4):
                j = (i+1) % 4
                q = np.array([[o.place(*rim[i], f, side), o.place(*rim[j], f, side)], [o.place(*eye[i], f-deep, side), o.place(*eye[j], f-deep, side)]])
                part.grid(CUP, q, o.place(m, c, f+1., side)-q, NEAR)
        z = f-deep+.04
        part.grid(CHIP, np.array([[o.place(*eye[0], z, side), o.place(*eye[1], z, side)], [o.place(*eye[3], z, side), o.place(*eye[2], z, side)]]), o.out(side), NEAR)
        # From some way off one sees no cup any more, only that it is lit over all.
        big = [(m-(m-a)*.86, c-(c-lo)*.86), (m+(b-m)*.86, c+(hi-c)*.86)]
        q = np.array([[o.place(big[0][0], big[0][1], f-.1, side), o.place(big[1][0], big[0][1], f-.1, side)], [o.place(big[0][0], big[1][1], f-.1, side), o.place(big[1][0], big[1][1], f-.1, side)]])
        part.grid(PATCH, q, o.out(side), (1,))


def cover(part, slot, o, side, sink, bulge, over, lods, rows=7):
    k = np.linspace(-over, 1+over, rows)
    high = o.high-o.low
    p = np.stack([o.place(o.u, o.low+high*t, o.lowout+(o.highout-o.lowout)*np.clip(t, 0, 1)-sink+bulge*(1-(2*np.clip(t, 0, 1)-1)**2)*np.clip(high/3., 0, 1), side) for t in k])
    part.grid(slot, p, o.out(side), lods)


def rim(part, o, side, sink, wide, wall, lods, slot=BEZEL):
    """The frame inside the hole: a flat edge and the thickness behind it."""
    for edge, out, sign in ((o.low, o.lowout, 1), (o.high, o.highout, -1)):
        w = np.minimum(wide, .32*(o.high-o.low))*sign
        rows = [(-.5*sign, -sink), (w*.8, -sink-.02), (w, -sink-.12)]
        p = np.stack([o.place(o.u, edge+dv, out+dw, side) for dv, dw in rows])
        part.grid(slot, p, o.out(side), lods)
        p = np.stack([o.place(o.u, edge+w, out-sink-.12, side), o.place(o.u, edge+w*1.05, out-sink-wall, side)])
        mid = o.place(o.u, (o.low+o.high)/2, out-sink-wall/2, side)
        part.grid(slot, p, mid-p, lods)


def head(part, o, side):
    """A shallow leaf of clear plastic; behind it four projectors in a stepped dark case, and a bar of light along the upper rim."""
    cover(part, COVER, o, side, .34, .5, .1, MID)
    rim(part, o, side, .75, .42, 1.1, FAR)
    high = o.high-o.low
    # The case: steps that go back and close in.
    for edge, out, sign in ((o.low, o.lowout, 1), (o.high, o.highout, -1)):
        steps = []
        for n in range(6):
            inset, back = .42+.17*n, 1.7+.55*n
            steps += [(inset, back), (inset+.17, back)]
        for (i0, b0), (i1, b1) in zip(steps, steps[1:]):
            p = np.stack([o.place(o.u, edge+sign*np.minimum(i, .45*high), out-b, side) for i, b in ((i0, b0), (i1, b1))])
            mid = o.place(o.u, (o.low+o.high)/2, out-b1+2., side)
            part.grid(LINING, p, mid-p, NEAR)
    back = np.stack([o.place(o.u, o.low+high*t, o.lowout+(o.highout-o.lowout)*t-4.6, side) for t in (0, 1)])
    part.grid(LINING, back, o.out(side), NEAR)
    # What closes the hole from farther off.
    flat = np.stack([o.place(o.u, o.low+high*t, o.lowout+(o.highout-o.lowout)*t-2.6, side) for t in (-.1, 1.1)])
    part.grid(LINING, flat, o.out(side), (1,))
    flat = np.stack([o.place(o.u, o.low+high*t, o.lowout+(o.highout-o.lowout)*t-.7, side) for t in (-.1, 1.1)])
    part.grid(LINING, flat, o.out(side), (2,))
    # The bar of light.
    u = np.linspace(o.u[0]+2.2, o.u[-1]-1.6, 39)
    v, w = o.dot(u, 'high')-.86, o.dot(u, 'highout')-1.25
    fade = np.clip(np.minimum(u-u[0], u[-1]-u)/2.5, .35, 1)
    tube(part, GUIDE, o, side, u, v, w, .31*fade, (0,), 8)
    tube(part, GUIDE, o, side, u[::3], v[::3], w[::3], .355*fade[::3], (1,), 4)
    p = np.stack([o.place(u, v+k, w+.8, side) for k in (-.55, .4)])
    part.grid(GUIDEFAR, p, o.out(side), (2,))
    tube(part, CHROME, o, side, u, v+.02, w-.28, .42*fade, NEAR, 6)
    # The projectors get smaller towards the wing.
    for u0, r in ((9.6, 1.42), (15.4, 1.5), (21.2, 1.42), (26.8, 1.26)):
        lo, hi, w0 = o.dot(u0, 'low')+.55, o.dot(u0, 'high')-1.45, min(o.dot(u0, 'lowout'), o.dot(u0, 'highout'))-1.75
        r = min(r, (hi-lo)/2-.04)
        v0 = (lo+hi)/2
        bowl(part, CHROME, o, side, u0, v0, w0, [(r+.12, -.5), (r+.12, .06), (r+.03, .14), (r-.1, .08), (r-.14, -.2)], 24, NEAR)
        bowl(part, LENS, o, side, u0, v0, w0-.18, [(r-.1, 0), (r*.86, r*.27), (r*.62, r*.5), (r*.32, r*.63), (1.e-4, r*.67)], 24, NEAR)
        bowl(part, LENS, o, side, u0, v0, w0-.18, [(r+.05, 0), (r*.6, r*.5), (1.e-4, r*.67)], 10, (1,))
        bowl(part, BEAM, o, side, u0, v0, w0-.15, [(r*.6, r*.51), (r*.32, r*.635), (1.e-4, r*.675)], 20, NEAR)
        bowl(part, BEAM, o, side, u0, v0, w0-.1, [(r*.6, r*.51), (1.e-4, r*.69)], 8, (1,))
        # A shroud on both sides of it, as if it could turn.
        for k in (-1, 1):
            x = u0+k*(r+.72)
            a, b = o.dot(x, 'low')+.4, o.dot(x, 'high')-1.3
            e = min(o.dot(x, 'lowout'), o.dot(x, 'highout'))
            q = np.array([[o.place(x-.14, a, e-1.6, side), o.place(x+.14, a, e-1.6, side)], [o.place(x-.14, b, e-1.6, side), o.place(x+.14, b, e-1.6, side)]])
            part.grid(BEZEL, q, o.out(side), NEAR)
            for s in (-1, 1):
                q = np.array([[o.place(x+.14*s, a, e-1.6, side), o.place(x+.14*s, a, e-4.4, side)], [o.place(x+.14*s, b, e-1.6, side), o.place(x+.14*s, b, e-4.4, side)]])
                part.grid(LINING, q, o.axes[0]*[1, side, 1]*s, NEAR)


def fin(part, o, side):
    """The upper tail lamp: two rows of brake lamps in cups, and a thin line under them that burns while one drives."""
    cover(part, RUBY, o, side, .06, .12, .02, MID, 5)
    rim(part, o, side, .3, .3, .8, FAR)
    high = o.high-o.low
    back = np.stack([o.place(o.u, o.low+high*t, o.lowout+(o.highout-o.lowout)*t-1.15, side) for t in (-.05, 1.05)])
    part.grid(LINING, back, o.out(side), MID)
    back = np.stack([o.place(o.u, o.low+high*t, o.lowout+(o.highout-o.lowout)*t-.36, side) for t in (-.05, 1.05)])
    part.grid(LINING, back, o.out(side), (2,))
    u = np.linspace(o.u[0]+1.3, o.u[-1]-1.6, 25)
    v, w = o.dot(u, 'low')+.72, o.dot(u, 'lowout')-.72
    tube(part, RUN, o, side, u, v, w, np.full(len(u), .2), (0,), 6)
    tube(part, RUN, o, side, u[::4], v[::4], w[::4], np.full(len(u[::4]), .22), (1,), 3)
    face = lambda x: (o.dot(x, 'lowout')+o.dot(x, 'highout'))/2-.52
    us = np.linspace(o.u[0]+2.2, o.u[-1]-2.4, 13)
    half = lambda x, k: (o.dot(x, 'low')+1.05)*(1-k)+(o.dot(x, 'high')-.36)*k
    split = lambda x: o.dot(x, 'high')-o.dot(x, 'low') > 3.1
    for a, b in zip(us, us[1:]):
        m = (a+b)/2
        if split(m):
            cells(part, o, side, (a, b), lambda x: half(x, 0), lambda x: half(x, .5), face, .5, MID)
            cells(part, o, side, (a, b), lambda x: half(x, .5), lambda x: half(x, 1), face, .5, MID)
        else:
            cells(part, o, side, (a, b), lambda x: half(x, 0), lambda x: half(x, 1), face, .5, MID)
    p = np.stack([o.place(u, o.dot(u, 'low')*(1-k)+o.dot(u, 'high')*k, (o.dot(u, 'lowout')+o.dot(u, 'highout'))/2-.2, side) for k in (.12, .9)])
    part.grid(TAILFAR, p, o.out(side), (2,))


class Tail:
    """How far back the tail reaches at a place (y, z); for the bar across it and the marks at its corners."""
    def __init__(self, tris):
        self.d = depth(tris[(tris[:, :, 0] < -150).all(1)], np.zeros(3), (np.array([0, 1., 0]), np.array([0, 0, 1.]), np.array([-1., 0, 0])), (-110, 110, 40, 110), .5)

    def __call__(self, y, z):
        u, v = (np.asarray(y, float)+110)/.5, (np.asarray(z, float)-40)/.5
        i, j = np.floor(u).astype(int), np.floor(v).astype(int)
        a, b, d = u-i, v-j, self.d
        return (1-b)*((1-a)*d[j, i]+a*d[j, i+1])+b*((1-a)*d[j+1, i]+a*d[j+1, i+1])


class Band:
    """A lamp that follows a line on the tail, with the same words as an Opening: along it, across it, out of the skin."""
    def __init__(self, tail, path, half):
        self.path = np.asarray(path, float)
        way = np.gradient(self.path, axis=0)
        run = np.linalg.norm(way, axis=1)
        self.u = np.concatenate(([0], np.cumsum(np.linalg.norm(np.diff(self.path, axis=0), axis=1))))
        way /= run[:, None]
        self.side, self.tail = np.column_stack((-way[:, 1], way[:, 0])), tail
        if self.side[len(way)//2, 1] < 0:
            self.side = -self.side
        self.high, self.low = np.broadcast_to(half, len(path)).copy(), -np.broadcast_to(half, len(path)).copy()
        self.lowout = self.highout = np.zeros(len(path))

    def place(self, u, v, w, side=1):
        u, v, w = np.broadcast_arrays(np.asarray(u, float), np.asarray(v, float), np.asarray(w, float))
        at = np.stack([np.interp(u, self.u, self.path[:, k])+v*np.interp(u, self.u, self.side[:, k]) for k in (0, 1)], -1)
        x = -(self.tail(at[..., 0], at[..., 1])+w)
        return np.stack((x, at[..., 0], at[..., 1]), -1)

    def out(self, side, away=1.):
        return np.array([-1., 0, .1])*away

    def dot(self, u, name):
        return np.interp(u, self.u, getattr(self, name))


def bar(part, tail):
    """The light blade from shoulder to shoulder: cups in a row, a line of light over them, a rail on each side and a cover."""
    y = np.linspace(-85, 85, 85)
    path = np.column_stack((y, 86.5+4.6*(abs(y)/85)**3))[2:-2]
    b = Band(tail, path, 1.95-.72*(abs(path[:, 0])/85)**4)
    u = b.u
    for s in (-1, 1):                                             # the rails: outside, top, inside
        e = s*b.high
        for (v0, w0), (v1, w1), look in (((.5, .3), (.42, 1.45), (0, 1)), ((.42, 1.45), (.3, 1.56), (.7, .7)), ((.3, 1.56), (.08, 1.56), (1, 0)), ((.08, 1.56), (0, 1.45), (.7, -.7)), ((0, 1.45), (.02, .3), (0, -1))):
            p = np.stack([b.place(u, e+s*v0, np.full(len(u), w0)), b.place(u, e+s*v1, np.full(len(u), w1))])
            n = np.zeros_like(p)
            n[..., 0] = -look[0]-.01
            n[..., 1:] = b.side*s*look[1]
            part.grid(BEZEL, p, n, FAR if look != (.7, .7) and look != (.7, -.7) else NEAR)
    for k, s in ((0, -1), (-1, 1)):                               # and their ends
        h = b.high[k]+.45
        v = np.linspace(-h, h, 5)
        uu = np.full(5, u[k])
        q = np.stack([b.place(uu, v, np.full(5, .3)), b.place(uu, v, np.full(5, 1.5))])
        part.grid(BEZEL, q, np.array([0, s, 0.]), FAR)
        q = np.stack([b.place(uu, v, np.full(5, 1.5)), b.place(uu-s*.3, v, np.full(5, 1.55))])
        part.grid(BEZEL, q, np.array([-1, 0, 0.]), MID)
    k = np.linspace(-1, 1, 7)
    part.grid(RUBY, np.stack([b.place(u, b.high*t*1.02, np.full(len(u), 1.22+.2*(1-t*t))) for t in k]), np.array([-1, 0, 0.]), MID)
    part.grid(LINING, np.stack([b.place(u, b.high*t, np.full(len(u), .42)) for t in (-1, 1)]), np.array([-1, 0, 0.]), FAR)
    fine = np.linspace(u[0]+.8, u[-1]-.8, 121)
    tube(part, RUN, b, 1, fine, b.dot(fine, 'high')*.62, np.full(len(fine), .72), np.full(len(fine), .2), (0,), 6)
    tube(part, RUN, b, 1, fine[::4], b.dot(fine[::4], 'high')*.62, np.full(len(fine[::4]), .72), np.full(len(fine[::4]), .22), (1,), 3)
    us = np.linspace(u[0]+.9, u[-1]-.9, 82)
    cells(part, b, 1, us, lambda x: -b.dot(x, 'high')+.1, lambda x: b.dot(x, 'high')*.36, lambda x: 1.02, .5, MID)
    part.grid(TAILFAR, np.stack([b.place(u[1:-1], b.high[1:-1]*t, np.full(len(u)-2, 1.3)) for t in (-.72, .72)]), np.array([-1, 0, 0.]), (2,))
    for s in (-1, 1):                                             # reflectors at the corners of the bumper
        z = np.linspace(53.6, 66.4, 9)
        m = Band(tail, np.column_stack((np.full(9, s*88.), z)), .98)
        for e in (-1, 1):
            for (v0, w0), (v1, w1), look in (((.36, .2), (.3, .95), (0, 1)), ((.3, .95), (0, .95), (1, 0)), ((0, .95), (0, .3), (0, -1))):
                p = np.stack([m.place(m.u, e*(m.high+v0), np.full(9, w0)), m.place(m.u, e*(m.high+v1), np.full(9, w1))])
                n = np.zeros_like(p)
                n[..., 0], n[..., 1:] = -look[0]-.01, m.side*e*look[1]
                part.grid(BEZEL, p, n, FAR)
        for k, e in ((0, -1), (-1, 1)):
            v = np.array([-1.28, 1.28])
            uu = np.full(2, m.u[k])
            part.grid(BEZEL, np.stack([m.place(uu, v, [.2, .2]), m.place(uu, v, [.95, .95])]), np.array([0, 0, e*1.]), FAR)
        # Prisms that throw a light back.
        a, c = np.linspace(m.u[0], m.u[-1], 25), np.linspace(-.98, .98, 5)
        p = np.stack([m.place(a, np.full(25, v), .55+.16*((np.arange(25)+j) % 2)) for j, v in enumerate(c)])
        for i in range(4):
            for j in range(24):
                part.grid(REFLEX, p[i:i+2, j:j+2], np.array([-1, 0, 0.]), NEAR)
        part.grid(REFLEX, np.stack([m.place(m.u, np.full(9, v), np.full(9, .7)) for v in (-.98, .98)]), np.array([-1, 0, 0.]), (1, 2))
        part.grid(RUBY, np.stack([m.place(m.u, np.full(9, v), np.full(9, .82+.1*(1-v*v))) for v in (-.98, 0, .98)]), np.array([-1, 0, 0.]), MID)


# ---------------------------------------------------------------- wheels: the axle along Y, the left one with its outside at +Y

def spin(a, r, y):
    a, r, y = np.broadcast_arrays(np.asarray(a, float), np.asarray(r, float), np.asarray(y, float))
    return np.stack((r*np.cos(a), y, r*np.sin(a)), -1)


def lathe(part, slot, hand, profile, sides, lods, look, a0=0., a1=2*np.pi):
    """Between each two points of (radius, y) a band of its own with a sharp edge. look: (outward, along the axle) for each."""
    a = np.linspace(a0, a1, sides+1)
    for (r0, y0), (r1, y1), (o, l) in zip(profile, profile[1:], look):
        p = np.stack([spin(a, r0, y0*hand), spin(a, r1, y1*hand)])
        part.grid(slot, p, np.stack([spin(a, o, l*hand)]*2), lods)


def face(part, slot, hand, y, r0, r1, look, sides, lods, wide):
    a = np.linspace(0, 2*np.pi, sides+1)
    p = np.concatenate([spin(a, r0, y*hand), spin(a, r1, y*hand)])
    n = np.zeros_like(p)
    n[:, 1] = look*hand
    t = np.tile([1., 0, 0], (len(p), 1))
    k = np.arange(sides)
    m = sides+1
    tri = np.concatenate([np.column_stack((k, k+1, k+m)), np.column_stack((k+1, k+m+1, k+m))])
    part.add(slot, p, n, tri, lods, t, np.column_stack((.5+p[:, 0]/(2*wide), .5+p[:, 2]/(2*wide))), -look*hand)


def button(part, slot, hand, a, r, y, rings, sides, lods):
    """Something round that sits on a face: rings of (radius, how far it stands out)."""
    m = spin(a, r, 0.)
    k = np.linspace(0, 2*np.pi, sides+1)
    p = np.stack([m+np.column_stack((q*np.cos(k), np.full(len(k), (y+h)*hand), q*np.sin(k))) for q, h in rings])
    for i in range(len(rings)-1):
        n = p[i:i+2]-(m+np.array([0, (y+min(rings[i][1], rings[i+1][1])-.35)*hand, 0]))
        part.grid(slot, p[i:i+2], n, lods)


def word(part, slot, hand, text, a, radius, tall, broad, gap, pen, y, lods, off=.05):
    """Letters round about, read from outside, drawn with one pen. y: how far out the ground lies there."""
    step = broad+gap
    for i, letter in enumerate(text):
        left = (i-(len(text)-1)/2)*step-broad/2
        for stroke in PEN[letter]:
            for p, q in zip(stroke, stroke[1:]):
                p, q = np.array(p)*[broad, tall], np.array(q)*[broad, tall]
                way = (q-p)/np.linalg.norm(q-p)
                side = np.array([-way[1], way[0]])*pen/2
                c = np.array([[p-way*pen*.4-side, q+way*pen*.4-side], [p-way*pen*.4+side, q+way*pen*.4+side]])
                r = radius+c[..., 1]
                ang = a-hand*(left+c[..., 0])/radius
                part.grid(slot, spin(ang, r, 0)+np.stack((0*r, (y(r)+off)*hand, 0*r), -1), np.array([0, hand, 0.]), lods)


PLANE = -4.55                             # where the brake runs, seen from the middle of the wheel
RING, HOLE = 21.9, 13.1                   # the ring that the pads touch
WIDE = 22.4                               # half of the picture on it


def rotor(hand):
    part = Part(turn=np.ones(3))
    out, back = PLANE+1.6, PLANE-1.6
    for lods, sides in ((NEAR, 96), ((1,), 48), ((2,), 28)):
        face(part, DISC, hand, out, HOLE, RING-.18, 1, sides, lods, WIDE)
        if lods != (2,):
            face(part, DISC, hand, back, HOLE, RING-.18, -1, sides, lods, WIDE)
        edge = [(RING-.18, out), (RING, out-.18), (RING, PLANE+.62), (RING-1.7, PLANE+.62), (RING-1.7, PLANE-.62), (RING, PLANE-.62), (RING, back+.18), (RING-.18, back)]
        look = [(.7, .7), (1, 0), (0, -1), (1, 0), (0, 1), (1, 0), (.7, -.7)]
        if lods == (2,):
            edge, look = [(RING-.18, out), (RING, back)], [(1, .3)]
        lathe(part, IRON, hand, edge, sides, lods, look)
        # The inner rim of the ring and the bell that carries it.
        lathe(part, IRON, hand, [(HOLE, out), (HOLE, back)], sides, NEAR if lods == NEAR else (), [(-1, 0)])
        bell = [(HOLE-.35, PLANE-.7), (HOLE-.35, 1.9), (HOLE-1.2, 2.7), (6.6, 3.1)]
        lathe(part, HAT, hand, bell, sides//2 if lods != NEAR else 72, lods, [(1, 0), (.7, .7), (.1, 1)])
    for a in np.arange(44)*2*np.pi/44:                             # webs between the two plates: air is thrown out there
        lean = .1
        for s in (-1, 1):
            q = np.stack([spin(a+s*.0085+np.array([-lean, 0]), np.array([RING-1.7, RING-.12]), (PLANE+k)*hand) for k in (-.62, .62)])
            part.grid(IRON, q, spin(a+np.pi/2, 1., 0.)*s, NEAR)
        q = np.stack([spin(a+np.array([-.0085, .0085]), RING-.12, (PLANE+k)*hand) for k in (-.62, .62)])
        part.grid(IRON, q, spin(a, 1., 0.), NEAR)
    for a in np.arange(10)*2*np.pi/10:                             # the ring floats on these
        button(part, STEEL, hand, a+.1, HOLE+.02, out-.05, [(.82, 0), (.82, .26), (.66, .36), (.4, .36), (.34, .16), (1.e-3, .16)], 14, NEAR)
        button(part, HAT, hand, a+.1, HOLE-1.5, 2.45, [(.62, -.1), (.55, .06), (1.e-3, .06)], 10, NEAR)
    for a in np.arange(5)*2*np.pi/5:
        button(part, SEAM, hand, a+.3, 9.4, 2.93, [(1.05, .06), (1.e-3, .05)], 14, NEAR)
    return part


def arc(part, slot, hand, middle, a0, a1, contour, steps, lods, shape=None, caps=True):
    """A closed contour of (radius, y) carried along a piece of a circle. Its edges are sharp unless a point says how round it is (third number)."""
    a = np.linspace(a0, a1, steps+1)
    c = [(p[0], p[1]) for p in contour]
    mid = np.mean(c, 0)
    ring = lambda k: spin(middle+hand*0+a, c[k][0], (c[k][1]+(shape(a, *c[k]) if shape else 0*a))*hand)
    rows = [ring(k) for k in range(len(c))]
    for k in range(len(c)):
        j = (k+1) % len(c)
        n = np.array([c[j][1]-c[k][1], -(c[j][0]-c[k][0])])          # across the edge, in (radius, y)
        if n@((np.array(c[k])+c[j])/2-mid) < 0:
            n = -n
        p = np.stack([rows[k], rows[j]])
        part.grid(slot, p, np.stack([spin(middle+a, n[0], n[1]*hand)]*2), lods)
    if caps:
        for e, s in ((0, -1), (-1, 1)):
            q = np.array([r[e] for r in rows])
            m = np.tile(q.mean(0), (len(q)+1, 1))
            part.grid(slot, np.stack([np.vstack((q, q[:1])), m]), spin(middle+a[e]+s*np.pi/2, 1., 0.), lods)


def grip(hand, middle):
    """Six pistons, two halves and three bridges. The windows between them show the pads and the pins that hold them."""
    part = Part(turn=np.ones(3))
    deg = np.pi/180
    if hand < 0:
        pass
    seats = np.array([-20., 0., 20.])*deg
    def swell(a, r, y):
        if y < .5:
            return 0*a
        k = sum(np.exp(-((a-s)*17.8/1.75)**4) for s in seats)
        return .62*k*np.exp(-((r-17.6)/2.5)**4)
    e = 35*deg
    outer = [(14.6, -2.75), (14.3, -.2), (14.9, .62), (16.2, .86), (17.6, .9), (19., .86), (20.2, .8), (22.3, .72), (23.6, .1), (24.3, -1.1), (24.3, -2.75)]
    inner = [(14.6, 2*PLANE+2.75), (14.4, -8.1), (15.4, -8.7), (22.4, -8.7), (24., -7.6), (24.3, 2*PLANE+2.75)]
    arc(part, CALIPER, hand, middle, -e, e, outer, 42, NEAR, swell)
    arc(part, CALIPER, hand, middle, -e, e, outer[::2]+[outer[-1]], 12, (1,), swell)
    arc(part, CALIPER, hand, middle, -e, e, [(14.4, -8.4), (14.4, .7), (22.6, .75), (24.3, -1.), (24.3, -8.4)], 5, (2,))
    arc(part, CALIPER, hand, middle, -e, e, inner, 14, MID)
    for a0, a1 in ((-35, -24.5), (-3.2, 3.2), (24.5, 35)):
        arc(part, CALIPER, hand, middle, a0*deg, a1*deg, [(22.7, -6.4), (24.6, -6.5), (24.95, -5.6), (24.95, -3.4), (24.6, -2.6), (22.7, -2.7)], 6, MID)
    # The pads and what they are glued to.
    for y0, y1, slot in ((-2.93, -2.35, PAD), (-2.35, -1.75, IRON), (2*PLANE+2.35, 2*PLANE+2.93, PAD), (2*PLANE+1.75, 2*PLANE+2.35, IRON)):
        arc(part, slot, hand, middle, -23.5*deg, 23.5*deg, [(15.2, y0), (15.2, y1), (23.3, y1), (23.3, y0)], 10, NEAR)
    for d in (-17, -9, 9, 17):                                  # the pins
        m = spin(middle+d*deg, 23.75, 0.)
        k = np.linspace(0, 2*np.pi, 9)
        rad, tan = spin(middle+d*deg, 1., 0.), spin(middle+d*deg+np.pi/2, 1., 0.)
        p = np.stack([m+np.outer(np.cos(k), rad)*.2+np.outer(np.sin(k), tan)*.2+[0, y*hand, 0] for y in (-7.6, -1.4)])
        part.grid(STEEL, p, p-m-[0, 0, 0], NEAR)
    # The pipe that joins the halves, the nipples to bleed them, bolts through the bridges.
    k = np.linspace(0, 2*np.pi, 9)
    way = np.array([[14.1, .25], [13.5, -.2], [13.25, -1.4], [13.2, -4.5], [13.25, -7.4], [13.6, -8.3], [14.3, -8.6]])
    line = np.column_stack([np.interp(np.linspace(0, 6, 25), np.arange(7), way[:, i]) for i in (0, 1)])
    p = []
    at = middle+33.5*deg
    rad, tan = spin(at, 1., 0.), spin(at+np.pi/2, 1., 0.)
    for (r, y), (dr, dy) in zip(line, np.gradient(line, axis=0)/np.linalg.norm(np.gradient(line, axis=0), axis=1)[:, None]):
        c = rad*(r+1.1)+np.array([0, y*hand, 0])+tan*2.1
        p.append(c+np.outer(np.cos(k), rad*dy-np.array([0, dr*hand, 0]))*.24+np.outer(np.sin(k), tan)*.24)
    p = np.array(p)
    part.grid(STEEL, p, p-p.mean(1, keepdims=True), NEAR)
    for d in (-32.2, 32.2):
        button(part, STEEL, hand, middle+d*deg, 21.6, .74, [(.5, 0), (.5, .42), (.36, .5), (.2, .5), (.2, .95), (1.e-3, .95)], 10, NEAR)
        button(part, STEEL, hand, middle+d*deg, 16.2, .82, [(.66, 0), (.66, .3), (.5, .38), (.36, .38), (.34, .12), (1.e-3, .12)], 12, NEAR)
    word(part, LETTER, hand, 'CALIMA', middle, 20.35, 1.45, 1.22, .62, .3, lambda r: np.interp(r, [19., 20.2, 22.3], [.86, .8, .72]), MID)
    return part


def trim(hand, phase):
    """What the wheel of the model lacks: the gap between the rim and the rubber, its bead, letters, a cut edge, the valve, a badge."""
    part = Part(turn=np.ones(3))
    wall = lambda r: np.interp(r, [29., 34.9, 38.4], [11.5, 13.2, 12.6])
    for lods, sides in ((NEAR, 120), ((1,), 60), ((2,), 32)):
        lathe(part, SEAM, hand, [(31.9, 12.7), (32.75, 12.72)], sides, lods, [(0, 1)])
        a = np.linspace(0, 2*np.pi, sides+1)
        bead = [(32.7, 12.45), (32.8, 12.95), (33.1, 13.22), (33.5, 13.26), (33.9, 13.12), (34.15, 12.95)] if lods != (2,) else [(32.7, 12.6), (33.3, 13.2), (34.1, 12.95)]
        p = np.stack([spin(a, r, y*hand) for r, y in bead])
        part.grid(RUBBER, p, p-spin(a, 33.4, 12.3*hand), lods)
        lathe(part, POLISH, hand, [(31.05, 13.57), (31.45, 13.6), (31.8, 13.5)], sides, lods, [(0, 1), (.4, .9)])
    a = np.linspace(0, 2*np.pi, 121)
    for r in (34.85, 37.45):
        p = np.stack([spin(a, r+d, (wall(r+d)+h)*hand) for d, h in ((-.16, 0), (-.08, .1), (.08, .1), (.16, 0))])
        part.grid(RUBBER, p, np.array([0, hand, 0.]), NEAR)
    for n, text in enumerate(('CALIMA', '325/30 ZR 21', 'CALIMA', '325/30 ZR 21')):
        big = text == 'CALIMA'
        word(part, RUBBER, hand, text, np.pi/2-n*np.pi/2, 35.25, 1.9 if big else 1.1, 1.75 if big else .8, .9 if big else .36, .36 if big else .2, wall, NEAR, .07)
    # The valve, in a gap between two spokes, leaning towards the middle.
    at = phase
    k = np.linspace(0, 2*np.pi, 13)
    foot, way = spin(at, 27.4, 9.6*hand), spin(at, -.42, .91*hand)
    s0 = spin(at+np.pi/2, 1., 0.)
    s1 = np.cross(way, s0)
    for slot, rings in ((SEAM, [(.62, -.4), (.55, .3), (.42, .5), (.42, 1.5)]), (POLISH, [(.45, 1.5), (.45, 2.35), (.36, 2.5), (1.e-3, 2.5)])):
        for (r0, h0), (r1, h1) in zip(rings, rings[1:]):
            p = np.stack([foot+way*h+np.outer(np.cos(k), s0)*r+np.outer(np.sin(k), s1)*r for r, h in ((r0, h0), (r1, h1))])
            part.grid(slot, p, p-(foot+way*(min(h0, h1)-.6)), NEAR)
    # On the cap: a ring, and an open one in it for the C.
    for r0, r1, a0, a1, h in ((3.55, 3.85, 0, 2*np.pi, 8.5), (1.35, 1.95, .75, 2*np.pi-.75, 8.52)):
        lathe(part, POLISH, hand, [(r0, h-.1), (r0+.06, h+.05), (r1-.06, h+.05), (r1, h-.1)], 48, NEAR, [(-.6, .7), (0, 1), (.6, .7)], a0, a1)
    lathe(part, POLISH, hand, [(3.55, 8.54), (3.85, 8.54)], 24, (1,), [(0, 1)])
    return part


def build(path):
    parts = read(path)
    skin = lambda only=None, skip=(): np.concatenate([(v[:, :3]*TURN)[f] for finish, v, f in parts[0][1] if finish not in skip and (only is None or finish in only)])
    shell = skin(skip=(13, 14))
    out = []
    # The cover of the head lamps leaves out what lies ahead of the windscreen of the glass it is made of: so it is measured from the middle of the car.
    lamps = Part((-100., 0, 0))
    o = Opening(shell, skin((14,)), (216.1, 44.2, 66.6), (198.2, 76., 75.9), (.75, .47, .1), (.4, 37.2))
    print('head lamp', round(float((o.high-o.low).max()), 2), 'cm high')
    for side in (1, -1):
        head(lamps, o, side)
    out.append(lamps.bytes('head'))
    rear = Part()
    o = Opening(shell, skin((13,)), (-198., 29.5, 109.), (-188.6, 60.3, 115.8), (-.87, .17, .35), (.9, 32.2), True)
    print('tail lamp', round(float((o.high-o.low).max()), 2), 'cm high')
    for side in (1, -1):
        fin(rear, o, side)
    bar(rear, Tail(skin((10, 11))))
    out.append(rear.bytes('tail'))
    out += [rotor(h).bytes('rotor') for h in (1, -1)]
    # The front calipers sit behind the axle and the rear ones before it, both above its middle; behind is +X here.
    out += [grip(h, m*np.pi/180).bytes('caliper') for m in (40, 140) for h in (1, -1)]
    for k, hand in ((3, 1), (4, -1)):
        v = next(v for finish, v, f in parts[k][1] if finish == 21)
        r, a = np.hypot(v[:, 0], v[:, 2]), np.arctan2(v[:, 2], v[:, 0])
        near = abs(r-24) < 1
        gap = np.angle(np.exp(5j*a[near]).mean())/5+np.pi/5             # five pairs of spokes
        out.append(trim(hand, gap).bytes('trim'))
    raw = struct.pack('<I', len(out))+b''.join(out)
    return struct.pack('<4sII', b'PJW1', len(raw), zlib.crc32(raw))+zlib.compress(raw, 9)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_argument('body', type=Path)
    cli.add_argument('out', type=Path)
    args = cli.parse_args()
    args.out.write_bytes(build(args.body))
    print(args.out.stat().st_size, 'bytes')
