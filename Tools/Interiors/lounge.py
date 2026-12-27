"""Build the waiting-area dressing of the pier shop as .phm bundles.

Usage: python3 lounge.py --surfaces Resources/PalmDetail/Coast --haven models --scans textures --out Resources/PalmDetail/Arcade
Requires numpy and Pillow. The inputs are CC0 files from Poly Haven, listed in
docs/pier-interior.zh.md. All other geometry and every painted map is made here.

Coordinates are those of the shop fittings: R to the right, U up, O out towards
the street, in cm. A mesh stores (O, -R, U), like FPalmModel.
"""
import argparse
import io
import json
import struct
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

from pier import expect, field, surface, to_unreal, unit

RNG = np.random.default_rng(41)
SIDE = 1024


def smooth(shape, step, seed):
    """Tileable noise of about -1..1 with features `step` pixels apart."""
    rng = np.random.default_rng(seed)
    f = np.fft.fft2(rng.standard_normal((shape, shape)))
    k = np.hypot(*np.meshgrid(np.fft.fftfreq(shape), np.fft.fftfreq(shape)))
    out = np.fft.ifft2(f * np.exp(-(k * step) ** 2 * 6.)).real
    return out / (out.std() * 2. + 1.e-12)


def relief(height, gain):
    """OpenGL-style tangent normals of a tileable height field."""
    dx = (np.roll(height, 1, 1) - np.roll(height, -1, 1)) * gain
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * gain
    n = np.dstack((dx, dy, np.ones_like(dx)))
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return n


def bytes_of(a):
    return np.clip(a + .5, 0, 255).astype(np.uint8)


def jpeg(a, quality=90, side=None):
    im = a if isinstance(a, Image.Image) else Image.fromarray(bytes_of(a))
    im = im.convert('RGB')
    if side and im.size != (side, side):
        im = im.resize((side, side), Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, 'JPEG', quality=quality, subsampling=0, optimize=True)
    return buf.getvalue()


def arm(occlusion, rough, metal=0.):
    shape = np.shape(rough)
    return np.dstack([np.broadcast_to(np.asarray(v, float), shape) * 255. for v in (occlusion, rough, metal)])


def load(path, side=SIDE):
    im = Image.open(path).convert('RGB')
    if im.size != (side, side):
        im = im.resize((side, side), Image.LANCZOS)
    return np.asarray(im, float)


class Mesh:
    """Triangles that own their corners. Points are (R, U, O)."""

    def __init__(self):
        self.p, self.n, self.uv, self.t, self.count = [], [], [], [], 0

    def add(self, p, n, uv, tri):
        self.p.append(np.asarray(p, float))
        self.n.append(unit(np.asarray(n, float)))
        self.uv.append(np.asarray(uv, float))
        self.t.append(np.asarray(tri, int) + self.count)
        self.count += len(p)

    def grid(self, p, uv, back=False, flip=False):
        """A sheet of points [rows, columns, 3], with normals from its own slope."""
        h, w = p.shape[:2]
        n = np.cross(np.gradient(p, axis=1).reshape(-1, 3), np.gradient(p, axis=0).reshape(-1, 3))
        n = unit(n) * (-1. if flip else 1.)
        i = np.arange(h * w).reshape(h, w)
        a, b, c, d = (x.ravel() for x in (i[:-1, :-1], i[:-1, 1:], i[1:, 1:], i[1:, :-1]))
        tri = np.concatenate((np.column_stack((a, b, c)), np.column_stack((a, c, d))))
        self.add(p.reshape(-1, 3), n, uv.reshape(-1, 2), tri)
        if back:
            self.add(p.reshape(-1, 3), -n, uv.reshape(-1, 2), tri)

    def quad(self, a, b, c, d, n, uv):
        self.add([a, b, c, d], [n] * 4, uv, [[0, 1, 2], [0, 2, 3]])

    def box(self, mid, half, tile, bevel=0., grain=1, skip=()):
        """Chamfered box. `grain`: the axis the wood runs along. `skip`: faces (axis, sign) nobody sees."""
        mid, half = np.asarray(mid, float), np.asarray(half, float)
        bevel = min(bevel, .45 * half.min())
        shift = RNG.random(2)

        def uv(pts, axis):
            rest = [k for k in range(3) if k != axis]
            along = grain if grain in rest else rest[1]
            across, = [k for k in rest if k != along]
            q = np.asarray(pts) - mid
            return np.column_stack((q[:, across] / tile + shift[0], q[:, along] / tile + shift[1]))

        for axis in range(3):
            b, c = [k for k in range(3) if k != axis]
            for sign in (-1., 1.):
                if (axis, sign) in skip:
                    continue
                pts = np.repeat(mid[None], 4, 0)
                pts[:, axis] += sign * half[axis]
                pts[:, b] += np.array((-1, 1, 1, -1)) * (half[b] - bevel)
                pts[:, c] += np.array((-1, -1, 1, 1)) * (half[c] - bevel)
                n = np.zeros(3)
                n[axis] = sign
                self.quad(*pts, n, uv(pts, axis))
        if bevel <= 0:
            return
        for axis in range(3):
            b, c = [k for k in range(3) if k != axis]
            for sb in (-1., 1.):
                for sc in (-1., 1.):
                    if (b, sb) in skip or (c, sc) in skip:
                        continue
                    pts = np.repeat(mid[None], 4, 0)
                    pts[:, axis] += np.array((-1, 1, 1, -1)) * (half[axis] - bevel)
                    pts[:, b] += sb * (half[b] - bevel * np.array((0, 0, 1, 1)))
                    pts[:, c] += sc * (half[c] - bevel * np.array((1, 1, 0, 0)))
                    n = np.zeros(3)
                    n[b], n[c] = sb, sc
                    self.quad(*pts, n, uv(pts, b))

    def lathe(self, foot, outline, sides, tile, flip=False):
        o = np.asarray(outline, float)
        turn = np.linspace(0, 2 * np.pi, sides + 1)
        r, u = o[:, None, 0], o[:, None, 1]
        p = np.dstack((foot[0] + r * np.cos(turn), foot[1] + np.broadcast_to(u, (len(o), sides + 1)), foot[2] + r * np.sin(turn)))
        length = np.concatenate(([0], np.cumsum(np.linalg.norm(np.diff(o, axis=0), axis=1))))
        around = max(1, round(2 * np.pi * o[:, 0].max() / tile))
        uv = np.dstack(np.broadcast_arrays(turn / (2 * np.pi) * around, -length[:, None] / tile))
        self.grid(p, uv, flip=flip)

    def pack(self, maps, limit=60000):
        p, n, uv = (np.concatenate(x) for x in (self.p, self.n, self.uv))
        tri = np.concatenate(self.t)
        p, n = (np.column_stack((v[:, 2], -v[:, 0], v[:, 1])) for v in (p, n))
        return bundle(p, n, uv, tri, maps, limit)


def bundle(p, n, uv, tri, maps, limit=60000):
    a, b, c = tri.T
    cross = np.cross(p[c] - p[a], p[b] - p[a])
    keep = np.linalg.norm(cross, axis=1) > 1.e-6
    keep &= (a != b) & (b != c) & (c != a)
    tri, cross = tri[keep].copy(), cross[keep]
    # The first corner's side decides; every authored sheet is consistent.
    turned = np.sum(cross * n[tri].sum(axis=1), axis=1) < 0
    tri[turned] = tri[turned][:, ::-1]
    used, tri = np.unique(tri, return_inverse=True)
    tri = tri.reshape(-1, 3).astype('<u4')
    p, n, uv = p[used], n[used], uv[used]
    expect(len(p) < limit and tri.size <= 300000, f'too large: {len(p)} points, {len(tri)} triangles')
    v = surface(p, n, uv, tri)
    expect(np.abs(np.linalg.norm(v[:, 3:6], axis=1) - 1).max() < 1.e-3, 'normals')      # the game turns the whole file away for one of them
    expect(np.isfinite(v).all() and np.abs(np.linalg.norm(v[:, 6:9], axis=1) - 1).max() < 1.e-3, 'tangents')
    payload = struct.pack('<5I', len(v), tri.size, *map(len, maps)) + v.tobytes() + tri.tobytes() + b''.join(maps)
    return struct.pack('<4sI', b'PHM1', zlib.crc32(payload)) + payload, len(tri), p.min(0).round(1), p.max(0).round(1)


# ---- rooms ---------------------------------------------------------------
WALL = 690.          # inner face of the right-hand wall
FRONT = -25.         # inner face of the wall below the window
END, START = -300., -26.


def wood(src):
    m = Mesh()
    # Slatted screen behind the three prints.
    count, low, high = 50, 105., 245.
    pitch = 260. / count
    for k in range(count):
        o = -296. + pitch * (k + .5)
        m.box((WALL - 5.3, (low + high) / 2, o), (1.55, (high - low) / 2, 1.75), 118., .32, 1, {(0, 1.), (1, -1.), (1, 1.)})
    length, mid = (START - END) / 2, (START + END) / 2
    m.box((WALL - 4.2, 101.6, mid), (4.7, 1.7, length), 118., .7, 2, {(0, 1.)})
    m.box((WALL - 3.6, 97.8, mid), (3., 2.1, length), 118., .6, 2, {(0, 1.)})
    m.box((WALL - 3.4, 7., mid), (3.1, 6.6, length), 118., .9, 2, {(0, 1.), (1, -1.)})
    m.box((WALL - 3.9, 248., mid), (4.2, 2.6, length), 118., .8, 2, {(0, 1.)})
    m.box((WALL - 4.6, 164., END - 3.), (5.2, 163.6, 4.), 118., .9, 1, {(0, 1.), (1, -1.)})
    # Window board with a rounded nose, and the skirting under it.
    m.box((349., 111.4, -20.5), (318., 1.35, 9.6), 118., .7, 0)
    m.box((349., 7., FRONT - 2.4), (318., 6.6, 1.9), 118., .8, 0, {(1, -1.)})
    m.box((349., 96.4, FRONT - 1.9), (318., 2.4, 1.6), 118., .6, 0)
    # A shallow console between the table and the near seat.
    r0, r1, o0, o1 = 448., 544., -50., -28.4
    rm, om, rh, oh = (r0 + r1) / 2, (o0 + o1) / 2, (r1 - r0) / 2, (o1 - o0) / 2
    m.box((rm, 63.4, om), (rh + 1.6, 1.5, oh + .8), 118., .55, 0)
    m.box((rm, 24., om), (rh - 2., 1.1, oh - .5), 118., .4, 0)
    m.box((rm, 57.2, o0 + 1.4), (rh - 3.2, 4.4, 1.1), 118., .4, 0)
    for r in (r0 + 2.1, r1 - 2.1):
        for o in (o0 + 2.1, o1 - 2.1):
            m.box((r, 31., o), (1.9, 31., 1.9), 118., .4, 1)
    colour = load(src / 'fine_grained_wood_col_1k.jpg')
    normal = load(src / 'fine_grained_wood_nor_dx_1k.jpg')
    normal[..., 1] = 255. - normal[..., 1]
    n = (normal - 127.5) * (1.1, 1.1, 1.)
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    a = load(src / 'fine_grained_wood_arm_1k.jpg')
    lum = colour.mean(axis=2, keepdims=True) / colour.mean()
    # Oiled walnut, close to the shells of the two seats.
    tint = np.array((142., 90., 55.)) * np.clip(lum, .45, 1.6) ** .62
    return m, (jpeg(tint * .92 + colour * .08, 88), jpeg(127.5 + n * 127.5, 88),
               jpeg(arm(a[..., 0] / 255., np.clip(.42 + (a[..., 1] - a[..., 1].mean()) / 255. * .9, .24, .8)), 86))


def panelling(src):
    """Painted boards with a bead between them, in the green of the shop."""
    m = Mesh()

    def run(at, u0, u1, count, wide):
        half = wide / 2
        out = np.array((0., 0., .75, 1.15, 1.15, .75, 0.))
        for k in range(count):
            x = np.array((0., .012, .03, .075, .925, .97, .988)) * wide + wide * k
            rows = []
            for u in (u0, u1):
                rows.append([at(q, u, z) for q, z in zip(x, out)])
            p = np.array(rows)
            uv = np.dstack(np.meshgrid(x / 128. + .131 * k, np.array((-u0, -u1)) / 128.))
            for j in range(len(x) - 1):
                q = p[:, j:j + 2]
                n = np.cross(q[0, 1] - q[0, 0], q[1, 0] - q[0, 0])
                n = n * np.sign(n @ (np.array(at(0, 0, 1)) - np.array(at(0, 0, 0))))
                m.quad(q[0, 0], q[0, 1], q[1, 1], q[1, 0], n, [uv[0, j], uv[0, j + 1], uv[1, j + 1], uv[1, j]])

    boards = 24
    run(lambda q, u, z: (WALL - 2.2 - z, u, START - q), 13.4, 96., boards, (START - END) / boards)
    boards = 56
    run(lambda q, u, z: (31. + q, u, FRONT - .2 - z), 13.4, 94.2, boards, 636. / boards)
    wood_n = load(src / 'fine_grained_wood_nor_dx_1k.jpg', 512)
    wood_c = load(src / 'fine_grained_wood_col_1k.jpg', 512).mean(axis=2)
    wood_n[..., 1] = 255. - wood_n[..., 1]
    n = (wood_n - 127.5) * (.9, .9, 1.)
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    tone = 1. + .10 * (wood_c / wood_c.mean() - 1.) + .035 * smooth(512, 60, 3)
    colour = np.array((22., 92., 70.)) * tone[..., None]
    rough = np.clip(.43 + .05 * smooth(512, 34, 5), .3, .6)
    return m, (jpeg(colour, 90), jpeg(127.5 + n * 127.5, 90), jpeg(arm(1., rough), 86))


def plaster(src):
    m = Mesh()
    s = 150.

    def sheet(a, b, c, d, n, w, h):
        k = RNG.random(2)
        m.quad(a, b, c, d, n, [(k[0], k[1]), (k[0] + w / s, k[1]), (k[0] + w / s, k[1] + h / s), (k[0], k[1] + h / s)])

    r = WALL - .5
    sheet((r, 330, START), (r, 330, END), (r, 0, END), (r, 0, START), (-1, 0, 0), START - END, 330)
    o = -24.6
    sheet((28, 330, o), (670, 330, o), (670, 283, o), (28, 283, o), (0, 0, -1), 642, 47)
    o = -26.5
    sheet((669, 330, o), (690, 330, o), (690, 0, o), (669, 0, o), (0, 0, -1), 21, 330)
    r = 669.6
    sheet((r, 330, -26.5), (r, 330, -14.), (r, 112, -14.), (r, 112, -26.5), (-1, 0, 0), 12.5, 218)
    # Cast planter in the window corner and a smaller one on the console.
    big = [(9.5, .3), (11.6, .5), (12.4, 1.6), (15.2, 27.), (15.9, 32.6), (15.7, 34.), (14.9, 34.6), (13.9, 34.), (13.4, 29.5)]
    m.lathe((669.5, .3, -53.), big, 36, 48.)
    small = [(5.6, 0.), (6.7, .2), (7.3, .9), (8.7, 11.4), (8.8, 13.2), (8.3, 13.8), (7.7, 13.3), (7.3, 11.)]
    m.lathe((527., 64.9, -39.6), small, 28, 48.)
    vase = [(3.1, 0.), (4.2, .3), (5.9, 4.2), (6.2, 8.4), (5., 13.4), (2.6, 17.4), (2.1, 21.6), (2.7, 24.2), (2.3, 24.4), (1.7, 21.6)]
    m.lathe((459., 64.9, -40.), vase, 28, 48.)
    raw = load(src / 'preconcrete_wall_001_diff_1k.jpg')
    cast = load(src / 'preconcrete_wall_001_nor_dx_1k.jpg')
    lum = raw.mean(axis=2)
    lum = (lum - lum.mean()) / lum.std()
    n = relief(lum + .8 * smooth(SIDE, 26, 7) * 2., .16)
    n[..., 0] += (cast[..., 0] - 127.5) / 127.5 * .35
    n[..., 1] -= (cast[..., 1] - 127.5) / 127.5 * .35
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    colour = np.array((206., 190., 160.)) * (1. + .038 * np.clip(lum, -3, 3) + .03 * smooth(SIDE, 170, 9))[..., None]
    return m, (jpeg(colour, 88), jpeg(127.5 + n * 127.5, 82), jpeg(arm(np.clip(1. + .06 * lum, .6, 1.), np.clip(.84 - .04 * lum, .6, 1.)), 80))


def terrazzo():
    """Poured slabs of 160 cm between brass strips. Each is turned another way."""
    m = Mesh()
    s = 160.
    r0, r1, o0, o1, up = -686., 687., -759., 8., .44
    for i in range(9):
        for k in range(5):
            a, b = max(r0, r0 + i * s), min(r1, r0 + (i + 1) * s)
            d, c = min(o1, o1 - k * s), max(o0, o1 - (k + 1) * s)
            if b - a < 1 or d - c < 1:
                continue
            uv = np.array([((x - r0) / s - i, (o1 - y) / s - k) for x, y in ((a, d), (b, d), (b, c), (a, c))])
            turn = RNG.integers(8)
            if turn & 1:
                uv[:, 0] = 1 - uv[:, 0]
            if turn & 2:
                uv[:, 1] = 1 - uv[:, 1]
            if turn & 4:
                uv = uv[:, ::-1]
            m.quad((a, up, d), (b, up, d), (b, up, c), (a, up, c), (0, 1, 0), uv)
    rng = np.random.default_rng(17)
    yy, xx = np.mgrid[:SIDE, :SIDE].astype(float)
    colour = np.array((205., 196., 178.)) * (1. + .022 * smooth(SIDE, 90, 1) + .02 * smooth(SIDE, 3, 2))[..., None]
    chips = np.array(((156, 74, 56), (74, 92, 84), (238, 234, 226), (170, 136, 82), (62, 62, 68), (188, 176, 158), (126, 112, 98)), float)
    shine = np.zeros((SIDE, SIDE))
    edge = np.zeros((SIDE, SIDE))
    for k in range(5200):
        size = rng.choice((2.4, 4.2, 7.5, 13.), p=(.62, .25, .1, .03)) * rng.uniform(.75, 1.3)
        cx, cy = rng.uniform(0, SIDE, 2)
        w = int(size * 1.8) + 2
        x0, x1, y0, y1 = max(0, int(cx) - w), min(SIDE, int(cx) + w), max(0, int(cy) - w), min(SIDE, int(cy) + w)
        dx, dy = xx[y0:y1, x0:x1] - cx, yy[y0:y1, x0:x1] - cy
        # Broken stone: the overlap of five half planes.
        dist = np.full(dx.shape, -1.e9)
        for q in np.sort(rng.uniform(0, 2 * np.pi, 3)).tolist() + (np.arange(4) * 1.57 + rng.uniform(0, 1.5)).tolist():
            dist = np.maximum(dist, dx * np.cos(q) + dy * np.sin(q) - size * rng.uniform(.62, 1.05))
        cover = np.clip(.5 - dist, 0, 1)[..., None]
        ink = chips[rng.choice(7, p=(.1, .11, .27, .1, .09, .2, .13))] * rng.uniform(.86, 1.1)
        colour[y0:y1, x0:x1] = colour[y0:y1, x0:x1] * (1 - cover) + ink * cover
        shine[y0:y1, x0:x1] = np.maximum(shine[y0:y1, x0:x1] * (1 - cover[..., 0]), cover[..., 0] * rng.uniform(.3, 1.))
    wear = smooth(SIDE, 120, 4)
    rough = np.clip(.27 - .07 * shine + .05 * wear + .025 * smooth(SIDE, 12, 6), .12, .5)
    strip = np.clip(3.6 - np.minimum.reduce((xx, yy, SIDE - 1 - xx, SIDE - 1 - yy)), 0, 1)
    colour = colour * (1 - strip[..., None]) + np.array((196., 152., 82.)) * strip[..., None]
    rough = rough * (1 - strip) + .3 * strip
    n = relief(smooth(SIDE, 60, 8) * 2.2 + smooth(SIDE, 5, 10) * .10, .05)
    return m, (jpeg(colour, 88), jpeg(127.5 + n * 127.5, 86), jpeg(arm(1. - .25 * strip, rough, strip), 84))


RUG = (512., 150., 122.)    # its middle to the right, half its length, half its width
RUG_OUT = -168.


def rug(scans):
    """One quarter is painted; the other three mirror it."""
    m = Mesh()
    rm, hr, ho = RUG
    for a in (-1., 1.):
        for b in (-1., 1.):
            r = rm + a * hr * np.array(((0, 1), (0, 1)), float)
            o = RUG_OUT + b * ho * np.array(((0, 0), (1, 1)), float)
            uv = np.dstack(((r - rm) * a / 152., (o - RUG_OUT) * b / 152.)) * .994 + .003
            q = np.dstack((r, np.full((2, 2), 1.05), o))
            m.quad(q[0, 0], q[0, 1], q[1, 1], q[1, 0], (0, 1, 0), [uv[0, 0], uv[0, 1], uv[1, 1], uv[1, 0]])
            # Bound edge down to the tile.
            for (p, w, n) in (((rm + a * hr, None), None, (a, .3, 0)), ((None, RUG_OUT + b * ho), None, (0, .3, b))):
                if p[1] is None:
                    x = [(p[0], 1.05, RUG_OUT), (p[0], 1.05, RUG_OUT + b * ho), (p[0] + a * .5, .3, RUG_OUT + b * ho), (p[0] + a * .5, .3, RUG_OUT)]
                    t = [(.975, .01), (.975, .8), (.985, .8), (.985, .01)]
                else:
                    x = [(rm, 1.05, p[1]), (rm + a * hr, 1.05, p[1]), (rm + a * hr, .3, p[1] + b * .5), (rm, .3, p[1] + b * .5)]
                    t = [(.01, .79), (.98, .79), (.98, .8), (.01, .8)]
                m.quad(*x, n, t)
        # Knotted fringe at the two short ends.
        for k in range(162):
            o = RUG_OUT + (k - 80.5) * 1.5
            x0, x1 = rm + a * hr, rm + a * (hr + RNG.uniform(5.2, 6.6))
            bend, w = RNG.uniform(-.7, .7), .46
            y0, y1 = .9, .62
            v = .9 + .05 * RNG.random()
            m.quad((x0, y0, o - w), (x0, y0, o + w), (x1, y1, o + w * .6 + bend), (x1, y1, o - w * .6 + bend), (0, 1, 0),
                   [(.02, v), (.02, v + .01), (.11, v + .01), (.11, v)])
    c = 152. / SIDE
    y, x = np.mgrid[:SIDE, :SIDE] * c
    # Nothing under ten centimetres is drawn finer than the knots.
    knot = .62
    xk, yk = np.floor(x / knot) * knot, np.floor(y / knot) * knot
    sand, navy, rust, teal, gold = (np.array(v, float) for v in ((190, 172, 142), (34, 45, 60), (124, 62, 46), (38, 84, 78), (168, 128, 70)))
    ink = np.broadcast_to(navy, (SIDE, SIDE, 3)).copy()

    def lay(mask, colour):
        ink[mask] = colour

    edge = np.minimum(hr - xk, ho - yk)
    lay(edge < 23.5, sand)
    lay(edge < 21.5, rust)
    lay(edge < 7.6, gold)
    lay(edge < 6.2, navy)
    # Stepped lozenges along the border.
    along = np.where(hr - xk < ho - yk, yk, xk)
    band = np.abs(edge - 14.6)
    step = np.abs((along + 7.5) % 15. - 7.5)
    lay((edge < 21.5) & (edge > 7.6) & (band + step < 6.2), sand)
    lay((edge < 21.5) & (edge > 7.6) & (band + step < 3.3), teal)
    # Fans of the promenade: three rows of arches in the field.
    field_ = edge > 23.5
    cell = 25.2
    row = np.floor(yk / cell)
    fx = (xk + (row % 2) * cell * .5 + cell / 2) % cell - cell / 2
    fy = yk - row * cell
    rad = np.hypot(fx, fy)
    deep = navy * .55 + teal * .45
    lay(field_ & (rad < 12.4), deep)
    lay(field_ & (rad < 9.9), navy)
    lay(field_ & (rad > 11.7) & (rad < 12.4), gold * .82)
    lay(field_ & (rad < 6.2), deep)
    lay(field_ & (rad < 3.1), rust * .9)
    lay(y > 128., sand * 1.04)          # the threads of the fringe
    rng = np.random.default_rng(23)
    speck = rng.normal(1., .07, (int(152 / knot) + 2,) * 2)[(y / knot).astype(int), (x / knot).astype(int)]
    fade = 1. + .05 * smooth(SIDE, 160, 12) + .035 * np.sin(y / knot * 2 * np.pi / 7.)
    pile = np.abs(np.sin(np.pi * x / knot)) * np.abs(np.sin(np.pi * y / knot))
    colour = ink * (speck * fade * (.74 + .34 * pile))[..., None]
    linen = load(scans / 'T_rough_linen_NormalDX.jpg')
    n = relief(pile + .5 * smooth(SIDE, 3, 13), .85)
    n[..., 0] += (linen[..., 0] - 127.5) / 127.5 * .5
    n[..., 1] -= (linen[..., 1] - 127.5) / 127.5 * .5
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return m, (jpeg(colour, 88), jpeg(127.5 + n * 127.5, 80), jpeg(arm(.62 + .38 * pile, np.full((SIDE, SIDE), .95)), 78))


def linen(scans):
    m = Mesh()

    def curtain(r0, r1, folds, seed):
        rng = np.random.default_rng(seed)
        cols, rows = folds * 12 + 1, 15
        t = np.linspace(0, 1, cols)
        v = np.linspace(0, 1, rows)
        drift = np.cumsum(rng.normal(0, 1, folds + 1))
        drift = np.interp(t * folds, np.arange(folds + 1), drift - np.linspace(drift[0], drift[-1], folds + 1))
        phase = t * folds * 2 * np.pi + drift * .25
        depth = 1.8 + 1.5 * v ** .6
        p = np.zeros((rows, cols, 3))
        p[..., 0] = r0 + (r1 - r0) * t + np.outer(v, np.sin(phase * .5 + seed)) * .9
        p[..., 1] = (317. - 313.5 * v)[:, None]
        p[..., 2] = -34.4 + np.outer(depth, np.cos(phase)) - np.outer(v * .8, np.cos(phase * .37 + seed))
        run = np.concatenate(([0], np.cumsum(np.hypot(np.diff(t) * (r1 - r0), np.diff(2.8 * np.cos(phase))))))
        uv = np.dstack(np.meshgrid(run / 58., v * 313.5 / 58.))
        m.grid(p, uv, back=True)
        for u in (317.2,):
            m.box(((r0 + r1) / 2, u, -34.4), ((r1 - r0) / 2, 2.4, 2.2), 58., .5, 0)

    curtain(628., 687., 9, 2)
    curtain(296., 352., 8, 5)
    s = 512
    nor = load(scans / 'T_rough_linen_NormalDX.jpg', s)
    rough = load(scans / 'T_rough_linen_Roughness.jpg', s).mean(axis=2) / 255.
    y, x = np.mgrid[:s, :s]
    weave = .5 + .25 * np.sin(x * 2 * np.pi * 96 / s) + .25 * np.sin(y * 2 * np.pi * 96 / s)
    slub = np.repeat(smooth(s, 9, 31)[:1], s, 0) * .5 + np.repeat(smooth(s, 9, 32)[:, :1], s, 1) * .5
    lit = 1. + .10 * (weave - .5) + .05 * slub + (nor[..., 0] - 127.5) / 127.5 * .12
    colour = np.array((216., 204., 180.)) * lit[..., None]
    nor[..., 1] = 255. - nor[..., 1]
    return m, (jpeg(colour, 90), jpeg(nor, 88), jpeg(arm(1., np.clip(rough, .7, 1.)), 84))


def leaves():
    """A bird-of-paradise plant for the window corner. Veins are in the maps."""
    m = Mesh()
    rng = np.random.default_rng(11)
    foot = np.array((669.5, 30.5, -53.))
    count = 15
    for k in range(count):
        young = k / (count - 1)
        # More leaves lean into the room than against the two walls.
        turn = np.pi * (1.02 + .46 * np.sin(k * 2.4) + .10 * rng.normal())
        lean = np.radians(9. + 25. * (1. - young) + rng.uniform(-3, 3))
        side = np.array((np.cos(turn), 0., np.sin(turn)))
        if side[2] > 0:
            side[2] *= .3
        side /= np.linalg.norm(side)
        stalk = 44. + 62. * young + rng.uniform(-5, 5)
        blade = 37. + 13. * (1. - abs(young - .5)) + rng.uniform(-3, 3)
        wide = 7.6 + rng.uniform(-.8, 1.4)
        steps = 22
        at, tilt = foot + side * 2.4 * rng.random(), lean * .25
        line, way = [at.copy()], []
        for j in range(steps):
            s = j / steps
            tilt += lean * (1.1 / steps) + (s > .6) * (.055 + .03 * (1. - young))
            step = (stalk if s < .5 else blade) / (steps / 2)
            d = side * np.sin(tilt) + np.array((0., 1., 0.)) * np.cos(tilt)
            at = at + d * step
            line.append(at.copy())
            way.append(d)
        line, way = np.array(line), np.array(way + way[-1:])
        across = np.cross(side, (0., 1., 0.))
        # Stalk: a tapering tube of six sides.
        half = steps // 2 + 1
        ring = np.linspace(0, 2 * np.pi, 7)
        up = unit(np.cross(way, across))
        rad = np.linspace(.95, .42, half)
        p = line[:half, None] + (np.cos(ring)[None, :, None] * across + np.sin(ring)[None, :, None] * up[:half, None]) * rad[:, None, None]
        m.grid(p, np.dstack(np.meshgrid(.84 + ring / 6.283 * .06, np.linspace(.6, .02, half))), flip=False)
        # Blade, folded along the rib, with a slow ripple at its edge.
        s = np.linspace(0, 1, steps - half + 2)
        s = np.concatenate((s[:1], s[1:]))
        mid = line[half - 1:]
        fine = np.linspace(0, 1, 19)
        mid = np.column_stack([np.interp(fine, s, mid[:, q]) for q in range(3)])
        lift = np.column_stack([np.interp(fine, s, up[half - 1:, q]) for q in range(3)])
        w = wide * np.sin(np.pi * np.clip(fine * .965 + .02, 0, 1) ** .74) ** .8
        c = np.linspace(-1, 1, 9)
        fold = .34 * np.abs(c)[None] * w[:, None]
        wave = .55 * np.sin(fine[:, None] * 15. + c[None] * 1.3 + k) * np.abs(c)[None] ** 2
        p = mid[:, None] + (c[None] * w[:, None])[..., None] * across * .94 + (fold + wave)[..., None] * -lift[:, None] * np.sign((-lift[0]) @ (0., 1., 0.) + 1.e-9)
        uv = np.dstack(np.broadcast_arrays(.4 + c[None] * .385, (.98 - fine * .96)[:, None]))
        m.grid(p, uv, back=True)
    turn = np.linspace(0, 2 * np.pi, 25)
    r = np.linspace(.05, 13.7, 4)[:, None]          # not from nought: a ring without a size has no side to face
    soil = np.dstack((foot[0] + r * np.cos(turn), np.full((4, 25), 30.4) + .5 * np.cos(turn * 5) * (r / 14.), foot[2] + r * np.sin(turn)))
    m.grid(soil, np.dstack(np.broadcast_arrays(.94 + r / 14. * .045 * np.cos(turn), .82 + r / 14. * .15 * np.sin(turn))), flip=True)
    s = 512
    y, x = np.mgrid[:s, :s] / float(s)
    a = np.abs(x - .4) / .385
    vein = (y * 58. + a * 9.) % 1.
    groove = np.exp(-((vein - .5) / .16) ** 2)
    rib = np.exp(-(a / .035) ** 2)
    height = -groove * .5 + rib * 2.2
    blade = np.array((46., 88., 38.)) * (1. + .12 * smooth(s, 70, 21) + .06 * smooth(s, 8, 22) - .10 * groove)[..., None]
    blade = blade * (1 - rib[..., None]) + np.array((126., 146., 78.)) * rib[..., None]
    tip = np.clip((a - .93) * 14., 0, 1)[..., None]
    blade = blade * (1 - tip * .5) + np.array((120., 106., 50.)) * tip * .5
    stem = x > .82
    blade[stem] = np.array((78., 104., 46.)) * (1. + .1 * smooth(s, 20, 23))[stem][:, None]
    earth = stem & (y > .64) & (x > .885)
    grit = smooth(s, 4, 24)
    blade[earth] = np.array((58., 43., 32.)) * (1. + .3 * grit)[earth][:, None]
    height[stem] = 0
    height[earth] = grit[earth] * 2.
    rough = np.where(earth, .97, np.clip(.4 + .07 * smooth(s, 40, 25) + .06 * groove, .3, .6))
    return m, (jpeg(blade, 91), jpeg(127.5 + relief(height, .5) * 127.5, 90), jpeg(arm(1. - .15 * groove * ~stem, rough), 86))


# ---- Poly Haven models ------------------------------------------------------
def gltf(folder, key, mesh, prim):
    data = json.loads((folder / key / (key + '_2k.gltf')).read_bytes())
    blob = (folder / key / data['buffers'][0]['uri']).read_bytes()
    q = data['meshes'][mesh]['primitives'][prim]
    p, n, uv = [field(data, blob, q['attributes'][k]) for k in ('POSITION', 'NORMAL', 'TEXCOORD_0')]
    tri = field(data, blob, q['indices']).reshape(-1, 3).astype(int)
    images = data['images']
    mat = data['materials'][q['material']]

    def get(slot):
        return folder / key / images[data['textures'][slot['index']]['source']]['uri']
    paint = mat['pbrMetallicRoughness']
    maps = [get(paint['baseColorTexture']), get(mat['normalTexture']), get(paint['metallicRoughnessTexture'])]
    return to_unreal(p) * 100., unit(to_unreal(n)), uv.astype(float), tri, maps


def fern(folder):
    """Cut the fronds along their mask, because the shop material has no cut-out."""
    p, n, uv, tri, maps = gltf(folder, 'fern_02', 2, 0)
    mask = np.asarray(Image.open(folder / 'fern_02' / 'textures' / 'fern_02_alpha_2k.png').convert('L').resize((1024, 1024), Image.BOX), float) / 255.

    def cover(q):
        x, y = np.clip(q[:, 0] * 1024 - .5, 0, 1022.99), np.clip(q[:, 1] * 1024 - .5, 0, 1022.99)
        i, j = x.astype(int), y.astype(int)
        f, g = x - i, y - j
        return (mask[j, i] * (1 - f) + mask[j, i + 1] * f) * (1 - g) + (mask[j + 1, i] * (1 - f) + mask[j + 1, i + 1] * f) * g

    corner = np.concatenate((p, n, uv), axis=1)[tri]        # [triangle, corner, value]
    while True:
        side = np.linalg.norm((corner - np.roll(corner, -1, axis=1))[..., 6:] * 1024, axis=2)
        long = side.max(axis=1) > 15.
        if not long.any():
            break
        big, which = corner[long], side[long].argmax(axis=1)
        idx = np.arange(len(big))
        a, b, c = big[idx, which], big[idx, (which + 1) % 3], big[idx, (which + 2) % 3]
        mid = (a + b) / 2
        corner = np.concatenate((corner[~long], np.stack((a, mid, c), 1), np.stack((mid, b, c), 1)))
    level = cover(corner[..., 6:].reshape(-1, 2)).reshape(-1, 3) - .42
    out = [corner[(level > 0).all(axis=1)]]
    for lone in (True, False):
        pick = (level > 0).sum(axis=1) == (1 if lone else 2)
        q, v = corner[pick], level[pick]
        k = ((v > 0) == lone).argmax(axis=1)
        idx = np.arange(len(q))
        a, b, c = (q[idx, (k + s) % 3] for s in range(3))
        va, vb, vc = (v[idx, (k + s) % 3] for s in range(3))
        ab = a + (b - a) * (va / (va - vb))[:, None]
        ac = a + (c - a) * (va / (va - vc))[:, None]
        if lone:
            out.append(np.stack((a, ab, ac), 1))
        else:
            out += [np.stack((ab, b, c), 1), np.stack((ab, c, ac), 1)]
    corner = np.concatenate(out).reshape(-1, 8)
    corner, tri = np.unique(corner.round(4), axis=0, return_inverse=True)
    tri = tri.reshape(-1, 3)
    p, n, uv = corner[:, :3], unit(corner[:, 3:6]), corner[:, 6:]
    # Pot-sized, spreading less than on a forest floor.
    p = p * (.60, .60, .92)
    p[:, 2] -= .5
    size = len(p)
    # Bend the plain shading normals upward: thin leaves pass light on.
    n = unit(n * np.sign(n[:, 2:3] + 1.e-6) + (0., 0., .5))
    both = np.concatenate((p, p)), np.concatenate((n, n * (.6, .6, -1.))), np.concatenate((uv, uv))
    colour = load(maps[0], 1024)
    green = np.asarray(Image.fromarray(bytes_of(colour)), float) * (1.12, 1.16, 1.0)
    return bundle(both[0], unit(both[1]), both[2], np.concatenate((tri, tri + size)),
                  (jpeg(green, 88, 512), jpeg(load(maps[1]), 88, 512), jpeg(load(maps[2]), 86, 512)))


def thing(folder, key, side=512):
    p, n, uv, tri, maps = gltf(folder, key, 0, 0)
    return bundle(p, n, uv, tri, [jpeg(load(f), 90, side) for f in maps])


def main():
    arg = argparse.ArgumentParser(description=__doc__)
    for name in ('surfaces', 'haven', 'scans', 'out'):
        arg.add_argument('--' + name, type=Path, required=True)
    arg.add_argument('--only')
    a = arg.parse_args()
    jobs = {
        'LoungeWood': lambda: wood(a.surfaces),
        'LoungePanel': lambda: panelling(a.surfaces),
        'LoungePlaster': lambda: plaster(a.surfaces),
        'LoungeFloor': terrazzo,
        'LoungeRug': lambda: rug(a.scans),
        'LoungeLinen': lambda: linen(a.scans),
        'LoungeLeaves': leaves,
        'LoungeFern': lambda: fern(a.haven),
        'LoungeExtinguisher': lambda: thing(a.haven, 'korean_fire_extinguisher_01'),
        'LoungeCamera': lambda: thing(a.haven, 'security_camera_01'),
    }
    a.out.mkdir(parents=True, exist_ok=True)
    total = 0
    for name, job in jobs.items():
        if a.only and name not in a.only.split(','):
            continue
        global RNG
        RNG = np.random.default_rng(41)
        got = job()
        if isinstance(got[0], Mesh):
            got = got[0].pack(got[1])
        data, tris, low, high = got
        expect(len(data) < 3 * 1024 * 1024, f'{name} is {len(data)} bytes')
        (a.out / (name + '.phm')).write_bytes(data)
        total += len(data)
        print(name, tris, 'triangles', len(data) // 1024, 'KB', low, high)
    print('total', total // 1024, 'KB')


if __name__ == '__main__':
    main()
