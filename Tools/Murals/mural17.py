#!/usr/bin/env python3
"""Paints Resources/PalmDetail/Mural17.png: sixteen wall paintings of our own, every line of them computed here.

    python3 Tools/Murals/mural17.py Resources/PalmDetail/Mural17.png

No photograph, font, brush set or other picture goes into it. The alpha is the paint: where nobody has
sprayed or rolled, the wall itself is seen. The pores, joints and flakes of the wall are not in here, for
they belong to the wall: PalmWallArt.cpp and PalmWallWear.h add them. Needs numpy and Pillow.
"""
import math
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

S = 10                      # dots a centimetre while it is painted
PIECE, FIGURE = (330, 113), {0: (150, 154), 1: (112, 154), 2: (150, 154), 3: (112, 154), 4: (112, 154), 5: (112, 154), 6: (150, 154), 7: (112, 154)}
CELL_P, CELL_F = (1024, 352), (512, 704)    # as the sheet of PalmWallArt has them, with three free dots round each


def rgb(h):
    return np.array([h >> 16 & 255, h >> 8 & 255, h & 255], np.float32) / 255


class Wall:
    """A piece of wall in centimetres: right and down."""

    def __init__(self, size, seed):
        self.w, self.h = size
        self.px = (self.w * S, self.h * S)
        self.rng = np.random.default_rng(seed)
        self.c = np.zeros((self.px[1], self.px[0], 3), np.float32)
        self.a = np.zeros((self.px[1], self.px[0]), np.float32)
        self.y, self.x = np.mgrid[0:self.px[1], 0:self.px[0]].astype(np.float32) / S

    # ---- noise

    def noise(self, sx, sy=None):
        sy = sy or sx
        n = (max(2, int(self.h / sy) + 3), max(2, int(self.w / sx) + 3))
        g = Image.fromarray(self.rng.random(n).astype(np.float32))
        big = g.resize((int(n[1] * sx * S), int(n[0] * sy * S)), Image.BICUBIC)
        return np.asarray(big)[:self.px[1], :self.px[0]]

    def clouds(self, s):
        return .55 * self.noise(s) + .3 * self.noise(s / 2.1) + .15 * self.noise(s / 4.3)

    # ---- shapes: masks from 0 to 1

    def poly(self, *many):
        im = Image.new('L', self.px)
        d = ImageDraw.Draw(im)
        for p in many:
            d.polygon([(x * S, y * S) for x, y in p], fill=255)
        return np.asarray(im, np.float32) / 255

    def stroke(self, pts, width, caps=(1, 1), im=None):
        """Along a curve; width: one number, or one for each point."""
        own = im is None
        if own:
            im = Image.new('L', self.px)
        d = ImageDraw.Draw(im)
        p = np.asarray(pts, float)
        w = np.broadcast_to(np.asarray(width, float), (len(p),))
        for i in range(len(p) - 1):
            a, b = p[i], p[i + 1]
            t = b - a
            n = np.array([-t[1], t[0]]) / (np.hypot(*t) + 1e-9)
            q = [a + n * w[i] / 2, b + n * w[i + 1] / 2, b - n * w[i + 1] / 2, a - n * w[i] / 2]
            d.polygon([tuple(v * S) for v in q], fill=255)
        for i in range(len(p)):
            if (i == 0 and not caps[0]) or (i == len(p) - 1 and not caps[1]):
                continue
            r = w[i] / 2
            d.ellipse([(p[i][0] - r) * S, (p[i][1] - r) * S, (p[i][0] + r) * S, (p[i][1] + r) * S], fill=255)
        return np.asarray(im, np.float32) / 255 if own else im

    def strokes(self, many):
        im = Image.new('L', self.px)
        for pts, w in many:
            self.stroke(pts, w, im=im)
        return np.asarray(im, np.float32) / 255

    def disc(self, x, y, rx, ry=None):
        ry = ry or rx
        return np.clip((1 - np.hypot((self.x - x) / rx, (self.y - y) / ry)) * min(rx, ry) * S + .5, 0, 1)

    @staticmethod
    def blur(m, cm):
        if cm * S < .3:
            return m
        im = Image.fromarray((np.clip(m, 0, 1) * 255).astype(np.uint8))
        # Wide ones on a small copy.
        k = max(1, int(cm * S / 6))
        if k > 1:
            small = im.resize((max(1, im.width // k), max(1, im.height // k)), Image.BOX).filter(ImageFilter.GaussianBlur(cm * S / k))
            im = small.resize(im.size, Image.BICUBIC)
        else:
            im = im.filter(ImageFilter.GaussianBlur(cm * S))
        return np.asarray(im, np.float32) / 255

    def grow(self, m, cm):
        """The same, so much wider all round."""
        im = Image.fromarray((m * 255).astype(np.uint8))
        left = int(round(cm * S))
        while left > 0:
            r = min(left, 6)
            im = im.filter(ImageFilter.MaxFilter(2 * r + 1)) if r > 2 else im.filter(ImageFilter.MaxFilter(3))
            left -= r if r > 2 else 1
        return np.clip((self.blur(np.asarray(im, np.float32) / 255, .35) - .5) * 3 + .5, 0, 1)

    @staticmethod
    def move(m, dx, dy):
        out = np.zeros_like(m)
        dx, dy = int(round(dx * S)), int(round(dy * S))
        h, w = m.shape
        ys, yd = (slice(0, h - dy), slice(dy, h)) if dy >= 0 else (slice(-dy, h), slice(0, h + dy))
        xs, xd = (slice(0, w - dx), slice(dx, w)) if dx >= 0 else (slice(-dx, w), slice(0, w + dx))
        out[yd, xd] = m[ys, xs]
        return out

    # ---- paint

    def over(self, ink, a):
        a = np.clip(a, 0, 1)
        ink = np.asarray(ink, np.float32)
        if ink.ndim == 1:
            ink = ink[None, None]
        all_ = a + self.a * (1 - a)
        k = np.where(all_ > 1e-5, a / np.maximum(all_, 1e-5), 0)[..., None]
        self.c = self.c * (1 - k) + ink * k
        self.a = all_

    def spray(self, m, ink, soft=.8, much=.96, dust=.5, dust_far=5.):
        """From a can: the edge is a mist, and single drops land farther out."""
        near = self.blur(m, soft)
        a = near * (.93 + .07 * self.noise(9))
        if dust:
            far = self.blur(m, dust_far)
            drops = self.noise(.32) * .75 + .25 * self.noise(.9)
            a = np.maximum(a, np.clip((far * .62 + drops - 1.) * 5, 0, 1) * dust)
        self.over(self.uneven(ink, .05), a * much)

    def roll(self, m, ink, much=.95, dry=.5, across=False, rough=.5):
        """With a roller or a broad brush: a hard edge that is not quite straight, laps, and dry ends."""
        wob = (self.clouds(3.2) - .5) * rough
        soft = self.blur(m, .5)
        a = np.clip((soft - .5 + wob * .35) * 5 + .5, 0, 1)
        lines = self.noise(14, .35) if not across else self.noise(.35, 14)
        edge = 1 - self.blur(m, 3.5)
        a = a * np.clip(1.25 - dry * np.clip(lines * 1.5 + edge * 1.3 - 1.15, 0, 1) * 3, 0, 1)
        lap = 1 + .035 * np.sign(np.sin((self.x if across else self.y) * 2 * math.pi / 19 + 3 * self.noise(40)))
        self.over(np.clip(self.uneven(ink, .06) * lap[..., None], 0, 1), np.clip(a, 0, 1) * much)

    def uneven(self, ink, k):
        ink = np.asarray(ink, np.float32)
        if ink.ndim == 1:
            ink = ink[None, None]
        return np.clip(ink * (1 + k * (self.clouds(16) - .5) * 2)[..., None], 0, 1)

    def fade(self, *stops, y0=0., y1=None, wave=0.):
        """Colours from the top down."""
        y1 = y1 or self.h
        t = np.clip((self.y - y0 + wave * (self.noise(18) - .5)) / (y1 - y0), 0, 1) * (len(stops) - 1)
        i = np.clip(t.astype(int), 0, len(stops) - 2)
        s = np.stack([rgb(c) for c in stops])
        k = (t - i)[..., None]
        k = k * k * (3 - 2 * k)
        return s[i] * (1 - k) + s[i + 1] * k

    def runs(self, m, ink, many, long=(5, 20), pen=.55):
        """Too much paint in one place."""
        cols = np.flatnonzero(m[:, ::1].max(0) > .8)
        if not len(cols):
            return
        for x in self.rng.choice(cols, many):
            rows = np.flatnonzero(m[:, x] > .8)
            y = rows[-1] / S - 1
            far = min(self.rng.uniform(*long), self.h - 3 - y)
            if far < 2:
                continue
            n = 8
            pts = [(x / S + .12 * math.sin(k * 1.7 + x), y + far * k / n) for k in range(n + 1)]
            w = [pen * (1.25 - .55 * k / n) for k in range(n)] + [pen * 1.45]
            self.spray(self.stroke(pts, w), ink, .06, .94, 0)

    def dots(self, x, y, r, many, ink, size=(.15, .7)):
        ps = []
        for _ in range(many):
            t, q = self.rng.uniform(0, 2 * math.pi), abs(self.rng.normal(0, r))
            s = self.rng.uniform(*size)
            ps.append(([(x + q * math.cos(t), y + q * math.sin(t))] * 2, s))
        self.over(rgb(ink), self.blur(self.strokes(ps), .06) * .9)

    def done(self, cell, small):
        """What is thinner than a breath is nothing, and the paint ends before the sheet does."""
        e = np.minimum(np.minimum(self.x, self.w - self.x), np.minimum(self.y, self.h - self.y))
        a = self.a * np.clip((e - .6) / 2.2, 0, 1)
        a = np.clip((a - .03) / .97, 0, 1)
        p = np.dstack([self.c * a[..., None], a])
        size = (cell[0] - 6, cell[1] - 6)
        ch = [np.asarray(Image.fromarray(p[..., k]).resize(size, Image.LANCZOS)) for k in range(4)]
        al = np.clip(ch[3], 0, 1)
        co = np.dstack([np.clip(ch[k] / np.maximum(al, 1e-3), 0, 1) for k in range(3)])
        out = np.zeros((cell[1], cell[0], 4), np.uint8)
        # The empty wall has the colour of the paint next to it, or a pale rim would show.
        wide = [np.asarray(Image.fromarray((p[..., k] * 255).clip(0, 255).astype(np.uint8)).resize(size, Image.BOX).filter(ImageFilter.GaussianBlur(9)), np.float32) for k in range(4)]
        near = np.dstack([wide[k] / np.maximum(wide[3], 1) for k in range(3)]).clip(0, 1)
        k = np.clip(al * 12, 0, 1)[..., None]
        out[3:-3, 3:-3, :3] = ((co * k + near * (1 - k)) * 255 + .5).astype(np.uint8)
        out[3:-3, 3:-3, 3] = (al * 255 + .5).astype(np.uint8)
        return out


def curve(pts, closed=False, n=10):
    p = np.asarray(pts, float)
    m = len(p)
    out = []
    at = (lambda i: p[i % m]) if closed else (lambda i: p[min(max(i, 0), m - 1)])
    for i in range(m if closed else m - 1):
        a, b, c, d = at(i - 1), at(i), at(i + 1), at(i + 2)
        for s in range(n):
            t = s / n
            out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    if not closed:
        out.append(p[-1])
    return np.array(out)


def spread(w, n):
    """Widths for the points a curve has."""
    return np.interp(np.linspace(0, 1, n), np.linspace(0, 1, len(w)), w)


# ---- letters of our own: strokes in a box from 0 to 1, each with its width at every point

LETTERS = {
    'S': [([(.98, .12), (.62, .03), (.2, .1), (.05, .3), (.3, .47), (.72, .54), (.95, .72), (.78, .93), (.36, .98), (.0, .86)], [1.25, .95, .9, 1, 1.05, 1.05, 1, .9, .95, 1.3], 1)],
    'A': [([(.0, 1.02), (.2, .52), (.44, .0)], [1.25, 1, .95], 0), ([(.44, .0), (.62, .02), (.84, .54), (1.04, 1.02)], [.9, 1, 1.05, 1.3], 0), ([(.27, .045), (.7, .045)], [.95, .95], 0), ([(.2, .7), (.86, .66)], [.62, .66], 0)],
    'L': [([(.12, -.03), (.08, .5), (.09, 1.02)], [1.25, 1, 1], 0), ([(.06, .93), (.5, .93), (.9, .84)], [.96, .95, 1.3], 0)],
    'T': [([(-.06, .16), (.4, .07), (1.06, .02)], [1.35, .95, 1.25], 0), ([(.5, .05), (.46, .5), (.54, 1.04)], [1, 1, 1.2], 0)],
    'I': [([(.5, -.03), (.45, .5), (.52, 1.03)], [1.3, 1, 1.25], 0)],
    'D': [([(.1, -.02), (.08, 1.0)], [1.1, 1.1], 0), ([(.0, .06), (.55, .07), (.95, .36), (.9, .7), (.5, .95), (-.02, .95)], [1, .95, 1.1, 1.1, .95, 1], 1)],
    'E': [([(.12, .0), (.08, 1.0)], [1.1, 1.1], 0), ([(.08, .02), (.98, -.03)], [.66, .86], 0), ([(.08, .5), (.8, .49)], [.54, .66], 0), ([(.08, .99), (1.02, .98)], [.68, .9], 0)],
    'M': [([(.02, 1.03), (.1, .02)], [1.2, 1], 0), ([(.1, .04), (.5, .66)], [.95, .85], 0), ([(.5, .66), (.88, .0)], [.85, .95], 0), ([(.88, .02), (1.0, 1.03)], [1, 1.25], 0)],
    'R': [([(.1, .0), (.08, 1.03)], [1, 1.2], 0), ([(.02, .07), (.6, .06), (.92, .28), (.6, .54), (.1, .56)], [.95, .95, 1.05, .95, .85], 1), ([(.46, .54), (1.02, 1.02)], [.9, 1.3], 0)],
}


def word(wall, text, x0, x1, y0, y1, pen, lean=.1, tilt=(), rise=0., gap=.86):
    """One mask for each letter, each a little over the one before."""
    n = len(text)
    wide = [{'I': .5, 'M': 1.14, 'L': .84}.get(t, 1.) for t in text]
    near = [.24 if text[i - 1:i + 1] == 'LT' else 0. for i in range(n)]      # a T reaches over the foot of an L
    unit = (x1 - x0) / (sum(wide) - sum(near))
    out, x = [], x0
    for i, t in enumerate(text):
        w, h = unit * wide[i] * gap, y1 - y0
        x -= unit * near[i]
        turn = tilt[i % len(tilt)] if tilt else 0.
        cx, cy = x + unit * wide[i] / 2, (y0 + y1) / 2 - rise * math.sin(math.pi * (i + .5) / n)
        m = Image.new('L', wall.px)
        for pts, ws, smooth in LETTERS[t]:
            q = curve(pts) if smooth else np.array(pts, float)
            v = spread(ws, len(q)) * pen
            px, py = (q[:, 0] - .5) * (w - pen), (q[:, 1] - .5) * (h - pen)
            px = px - py * lean
            c, s = math.cos(turn), math.sin(turn)
            wall.stroke(np.stack([cx + px * c - py * s, cy + px * s + py * c], 1), v, caps=(0, 0), im=m)
            # Where two stretches of a bent stroke meet there is no notch.
            for k in range(1, len(q) - 1):
                X, Y = cx + px[k] * c - py[k] * s, cy + px[k] * s + py[k] * c
                ImageDraw.Draw(m).ellipse([(X - v[k] / 2) * S, (Y - v[k] / 2) * S, (X + v[k] / 2) * S, (Y + v[k] / 2) * S], fill=255)
        out.append(np.asarray(m, np.float32) / 255)
        x += unit * wide[i]
    return out


# ---- the long ones

def salt():
    w = Wall(PIECE, 11)
    ms = word(w, 'SALT', 22, 306, 21, 90, 17.5, .16, (-.05, .03, -.03, .06), 3)
    allm = np.maximum.reduce(ms)
    # Puffs behind it, open here and there.
    puffs = [(38, 74, 20), (78, 88, 14), (118, 24, 19), (150, 88, 15), (206, 22, 17), (246, 90, 16), (292, 38, 20), (300, 80, 13), (24, 36, 13), (176, 54, 24)]
    c = np.maximum.reduce([w.disc(x, y, r, r * .8) for x, y, r in puffs])
    w.spray(c, w.fade(0x8fd3cf, 0xbfe3d2, 0xf2d9a8), 2.2, .86, .8, 7)
    w.dots(270, 24, 14, 60, 0x8fd3cf)
    w.dots(60, 96, 12, 50, 0xf2d9a8)
    out = w.grow(allm, 1.6)
    deep = out.copy()
    for k in range(1, 13):
        deep = np.maximum(deep, w.move(out, -.55 * k, .62 * k))
    w.runs(deep, rgb(0x5b3a63), 8, (6, 16))
    w.spray(deep, w.fade(0x7b4a7c, 0x4e3560), .28, .97, .25, 3)
    # Lit from the right: the under sides of the letters are darker than their left ones.
    side = np.clip(deep - np.maximum(out, w.move(deep, -3.2, 0)), 0, 1)
    w.spray(side, rgb(0x9a6793), .5, .5, 0)
    for i, m in enumerate(ms):
        o = w.grow(m, 1.5)
        w.spray(o, rgb(0x33234a), .16, .98, 0)
        ink = w.fade(0xfbe3a4, 0xf6a55c, 0xe5604f, 0xc23f62, y0=24, y1=88, wave=14)
        w.spray(m, ink, .22, .98, 0)
        # Bands left to right, as the arm goes.
        for k in range(3):
            y = 38 + 17 * k + 3 * i
            b = w.stroke(curve([(0, y + 4), (110, y - 3), (220, y + 3), (330, y - 4)]), 2.4) * m
            w.spray(b, rgb([0xfff2cf, 0xffc98a, 0x8f2f5a][k]), 1.1, .55, 0)
        lit = np.clip(m - w.move(m, -.9, 1.1), 0, 1) * w.blur(m, .2)
        w.spray(lit, rgb(0xfff6df), .14, .95, 0)
        low = np.clip(m - w.move(m, 1.6, -1.8), 0, 1)
        w.spray(low, rgb(0x8f2f5a), .5, .5, 0)
    rim = np.clip(w.grow(np.maximum(deep, out), 1.5) - w.grow(np.maximum(deep, out), .5), 0, 1)
    w.spray(rim, rgb(0xf7efd9), .22, .8, .15, 2)
    for x, y, r in ((44, 30, 5), (236, 33, 6), (299, 27, 4)):
        st = w.strokes([([(x - r, y), (x, y), (x + r, y)], [.1, .9, .1]), ([(x, y - r), (x, y), (x, y + r)], [.1, .9, .1])])
        w.spray(st, rgb(0xffffff), .16, .95, 0)
        w.spray(w.disc(x, y, 1.4), rgb(0xffffff), 1.3, .5, 0)
    return w


def shore():
    """Rolled and brushed: a low sun, long swells and three pelicans."""
    w = Wall(PIECE, 23)
    # The ground was rolled freehand; each stroke of the roller ends where it likes.
    bars = []
    for k in range(5):
        y = 14 + k * 21.5
        bars.append([(9 + w.rng.uniform(0, 11), y - 11.6), (321 - w.rng.uniform(0, 12), y - 11.6 + w.rng.uniform(-1.2, 1.2)), (321 - w.rng.uniform(0, 12), y + 11.6), (9 + w.rng.uniform(0, 11), y + 11.6)])
    ground = np.clip(w.poly(*bars), 0, 1)
    w.roll(ground, w.fade(0xf3d7a6, 0xf0b98c, 0xe39a82), .95, .55)
    sx, sy = 214, 61
    for r, c in ((49, 0xf0a878), (39, 0xec8d68), (29, 0xe56f55)):
        w.roll(w.disc(sx, sy, r) * w.blur(ground, .3), rgb(c), .93, .2, rough=.9)
    w.roll(w.disc(sx, sy, 19), w.fade(0xffe9a8, 0xfbd06e, y0=42, y1=80), .96, .1, rough=.7)
    # Far streaks of cloud.
    for x, y, l, t in ((50, 22, 58, 2.6), (74, 30, 40, 1.8), (118, 18, 30, 1.6), (272, 24, 36, 2.2), (290, 33, 24, 1.5)):
        w.roll(w.stroke(curve([(x - l / 2, y + .8), (x, y - .6), (x + l / 2, y + .5)]), spread([.3, t, .3], 21)), rgb(0xfbeccb), .8, .7)
    inks = [0x7fc0b6, 0x4fa3a4, 0x34818f, 0x2c6379, 0x335070]
    foam = rgb(0xf4ecd6)
    for k, c in enumerate(inks):
        base = 62 + k * 10.5
        xs = np.linspace(4, 326, 200)
        l, p, h = 92 - 9 * k, k * 41 + 10, 3.2 + 1.5 * k
        ph = ((xs + p) / l) % 1
        # A long back and a short steep front.
        up = np.where(ph < .72, np.sin(ph / .72 * math.pi / 2) ** 2, np.cos((ph - .72) / .28 * math.pi / 2) ** 2)
        ys = base - h * up + .8 * np.sin(xs / 23 + k)
        band = w.poly(list(zip(xs, ys)) + [(324, 113), (6, 113)]) * np.clip(w.blur(ground, .4) * 1.6, 0, 1)
        w.roll(band, rgb(c), .96, .25)
        crest = w.stroke(np.stack([xs, ys + .4], 1), .35 + 1.5 * up * (.6 + .4 * np.sin(xs / 7.7 + k * 2)) + .1)
        w.roll(crest * (w.a > .5), foam, .94, .3)
        for j in range(5):
            x = w.rng.uniform(20, 290)
            q = curve([(x, base + 6), (x + 10, base + 5), (x + 22, base + 6.4)])
            w.roll(w.stroke(q, spread([.1, .8, .1], len(q))) * band, rgb(c) * .5 + foam * .5, .7, .7)
    # The sun on the water.
    for j in range(9):
        y = 66 + j * 4.6
        l = 15 - j * .9 + 5 * math.sin(j * 2.1)
        w.roll(w.stroke([(sx - l, y), (sx, y - .3), (sx + l, y + .1)], [.2, 1.5, .2]), rgb(0xf8cf82), .82, .8)
    for x, y, s in ((92, 37, 1.), (119, 29, .84), (143, 35, .7)):
        wing = lambda f: [(x + f * a * s, y + b * s) for a, b in ((0, 0), (5, -4.6), (12, -6.8), (19, -4.8), (24, -.8), (16, -2.6), (9, -2), (3, 2.2))]
        body = [(x + a * s, y + b * s) for a, b in ((-3, 2.6), (0, -1.4), (4, -1.2), (6.5, -.4), (13.5, 2.5), (7, 2.4), (4, 3.6), (0, 4.2))]
        w.roll(w.poly(curve(wing(1)), curve(wing(-1)), curve(body, True)), rgb(0x3d4560), .95, .1, rough=.3)
    w.runs((w.a > .9).astype(np.float32) * (w.x > 60) * (w.x < 300), rgb(0x335070), 5, (2, 5), .5)
    return w


def school():
    """Fish along the wall, brushed on the bare plaster one by one."""
    w = Wall(PIECE, 37)
    path = curve([(-10, 78), (52, 42), (120, 66), (190, 36), (258, 62), (340, 34)], n=40)
    along = np.r_[0, np.cumsum(np.hypot(*np.diff(path, axis=0).T))]
    # The current: thin lines beside them.
    for k in range(9):
        off = (-1) ** k * w.rng.uniform(20, 40)
        a = int(w.rng.uniform(5, 110))
        q = path[a:a + int(w.rng.uniform(35, 70))] + [0, off]
        w.spray(w.stroke(q, spread([.15, 1.2, .15], len(q))), rgb([0x7fb9bd, 0x9ccfc5][k & 1]), .35, .7, .3, 2)
    pal = [(0xf0c65a, 0xd9683f, 0x4b3a5e), (0x6fb7b4, 0x2f7d8c, 0x34405f), (0xf1e4c3, 0xe08a6b, 0x6a3f56), (0xe5785c, 0xb8434f, 0x47304f)]
    fish = [(31, -9, 23), (34, 20, 25), (62, 2, 40), (78, -21, 24), (98, 18, 30), (116, -4, 44), (146, 20, 27), (152, -20, 29), (176, 1, 46), (204, 22, 26), (214, -20, 27), (238, 2, 42), (262, 21, 30), (276, -17, 26), (300, 3, 40), (326, 19, 22)]
    for n, (at, off, l) in enumerate(fish):
        i = min(np.searchsorted(along, at + 8), len(path) - 2)
        t = path[i + 1] - path[i]
        turn = math.atan2(t[1], t[0]) + w.rng.uniform(-.12, .12)
        c, s = math.cos(turn), math.sin(turn)
        X, Y = path[i][0] - s * off * .4, path[i][1] + off
        fat = w.rng.uniform(.9, 1.15)
        put = lambda q: [(X + (a * c - b * fat * s) * l, Y + (a * s + b * fat * c) * l) for a, b in q]
        light, dark, line = (rgb(v) for v in pal[(n * 3 + n // 4) % 4])
        body = curve([(.5, .01), (.34, -.13), (.08, -.2), (-.18, -.13), (-.34, -.035), (-.34, .04), (-.18, .14), (.08, .19), (.34, .12)], True)
        tail = curve([(-.3, 0), (-.42, -.09), (-.55, -.21), (-.49, 0), (-.55, .2), (-.42, .09)], True)
        fin = curve([(.12, -.17), (-.02, -.3), (-.2, -.25), (-.16, -.12)], True)
        fin2 = curve([(.05, .17), (-.06, .29), (-.15, .25), (-.12, .13)], True)
        mt, mf, mb = w.poly(put(tail)), w.poly(put(fin), put(fin2)), w.poly(put(body))
        whole = np.maximum.reduce([mt, mf, mb])
        w.roll(w.grow(whole, .55), line, .93, .25, rough=.5)
        w.roll(np.maximum(mt, mf), dark, .95, .5)
        w.roll(mb, light, .96, .2)
        back = mb * w.poly(put([(.6, -.4), (.5, -.02), (.2, -.05), (-.1, -.02), (-.4, .0), (-.6, -.4)]))
        w.roll(back, dark, .85, .5)
        for k in range(3 + n % 2):
            a = .2 - k * .13
            w.roll(w.stroke(put([(a, -.19), (a - .035, 0), (a, .18)]), [.06 * l * .55, .075 * l * .55, .02 * l]) * mb, line if n % 3 else dark, .82, .55, across=True)
        gill = w.stroke(put(curve([(.29, -.12), (.245, 0), (.29, .11)])), .022 * l)
        w.roll(gill * mb, line, .9, .2)
        for r, ink in ((.04, rgb(0xf7f0de)), (.021, rgb(0x2b2740))):
            ex, ey = put([(.375, -.035)])[0]
            w.over(ink, w.disc(ex, ey, r * l) * .97)
    for _ in range(26):
        x, y, r = w.rng.uniform(12, 318), w.rng.uniform(10, 100), w.rng.uniform(.6, 2.2)
        ring = np.clip(w.disc(x, y, r) - w.disc(x, y, r * .62), 0, 1)
        w.spray(ring, rgb(0x8cc7c4), .12, .8, 0)
    return w


def isla():
    """Round letters with the sea standing in them."""
    w = Wall(PIECE, 41)
    ms = word(w, 'ISLA', 24, 308, 17, 93, 17.5, 0., (.04, -.05, .03, -.04), -3, .93)
    ms = [np.clip((w.blur(m, 1.6) - .4) * 9, 0, 1) for m in ms]        # everything round
    allm = np.maximum.reduce(ms)
    out = w.grow(allm, 2.)
    # Spray that missed.
    for x, y, r, c in ((40, 22, 15, 0xf3b7a5), (120, 96, 17, 0xf3b7a5), (222, 18, 16, 0xf6d9a0), (300, 90, 17, 0xf6d9a0), (166, 26, 12, 0xf3b7a5)):
        w.spray(w.disc(x, y, r, r * .6), rgb(c), 4.2, .72, .9, 8)
    sh = w.move(out, 3.4, 3.6)
    for k in range(1, 6):
        sh = np.maximum(sh, w.move(out, 3.4 * k / 6, 3.6 * k / 6))
    w.runs(sh, rgb(0x9d4456), 7, (5, 15))
    w.spray(sh, rgb(0x9d4456), .3, .96, .3, 3)
    xs = np.linspace(0, 330, 260)
    for i, m in enumerate(ms):
        w.spray(w.grow(m, 1.9), rgb(0x2c4a63), .16, .98, 0)
        w.spray(m, w.fade(0xfdf3dc, 0xf7dcb4, y0=16, y1=62), .2, .98, 0)
        for k, (c, y) in enumerate(((0x9fd8cc, 50), (0x58b3b4, 60), (0x2f8b9c, 72), (0x2b6a86, 83))):
            ys = y + 3.4 * np.sin(xs / (15 + 2 * k) + k * 1.9 + i) + 1.4 * np.sin(xs / 6.1 + k)
            sea = w.poly(list(zip(xs, ys)) + [(330, 113), (0, 113)]) * m
            w.spray(sea, rgb(c), .2, .97, 0)
            w.spray(w.stroke(np.stack([xs, ys], 1), 1.0 - .15 * k) * m, rgb(0xfdf6e4), .16, .85 - .15 * k, 0)
        lit = np.clip(m - w.move(m, 1.4, 1.8), 0, 1) * (w.y < 60) * np.clip((w.noise(12) - .3) * 5, 0, 1)
        w.spray(lit, rgb(0xffffff), .3, .8, 0)
        w.spray(np.clip(m - w.move(m, -1.5, -2.), 0, 1), rgb(0x2c4a63), .7, .42, 0)
    rim = np.clip(w.grow(np.maximum(sh, out), 1.2) - w.grow(np.maximum(sh, out), .4), 0, 1)
    w.spray(rim, rgb(0xfbf0d8), .3, .75, .2, 2)
    w.dots(228, 98, 18, 70, 0x58b3b4)
    return w


def manatee():
    w = Wall(PIECE, 53)
    # A loose field, wiped on with a broad brush.
    many = []
    for k in range(13):
        y = 10 + k * 7.9
        lean = w.rng.uniform(-2, 2)
        a, b = 14 + 16 * abs(math.sin(k * 2.3)) + w.rng.uniform(0, 8), 316 - 20 * abs(math.sin(k * 1.7 + 1)) - w.rng.uniform(0, 8)
        many.append((curve([(a, y + lean), ((a + b) / 2, y + w.rng.uniform(-2, 2)), (b, y - lean)]), 9.4))
    field = w.strokes(many)
    w.roll(field, w.fade(0x9fd3c6, 0x6fb6b3, 0x4f96a0), .9, .8, rough=1.)
    for k in range(6):
        x = 40 + 48 * k + w.rng.uniform(-8, 8)
        ray = w.poly([(x, 4), (x + 12, 4), (x - 16, 100), (x - 44, 100)]) * w.blur(field, 1)
        w.spray(ray, rgb(0xd9eedd), 2.5, .26, 0)

    def animal(X, Y, l, tone):
        put = lambda q: [(X + a * l, Y + b * l) for a, b in q]
        line = rgb(0x37475a)
        body = curve([(-.5, .015), (-.485, -.05), (-.42, -.085), (-.35, -.09), (-.28, -.125), (-.12, -.18), (.08, -.175), (.24, -.1), (.335, -.045), (.34, .03), (.24, .075), (.06, .135), (-.12, .15), (-.27, .12), (-.35, .1), (-.43, .1), (-.49, .06)], True)
        tail = curve([(.3, -.05), (.38, -.075), (.47, -.115), (.545, -.08), (.565, 0), (.54, .075), (.46, .1), (.38, .055), (.3, .04)], True)
        arm = curve([(-.2, .09), (-.14, .13), (-.13, .22), (-.17, .285), (-.225, .27), (-.245, .18)], True)
        far = curve([(-.29, .09), (-.25, .13), (-.27, .2), (-.32, .225), (-.35, .17), (-.33, .1)], True)
        mb, mt, ma, mf = (w.poly(put(q)) for q in (body, tail, arm, far))
        w.roll(w.grow(np.maximum.reduce([mb, mt, mf, ma]), .8), line, .94, .15)
        w.roll(mf, rgb(tone) * .72, .95, .3)
        w.roll(mt, rgb(tone) * .88, .95, .4)
        w.roll(mb, rgb(tone), .97, .15)
        belly = mb * w.blur(w.poly(put([(-.5, .06), (-.3, .055), (0, .07), (.3, .0), (.36, .2), (-.5, .24)])), 1.6)
        w.roll(belly, rgb(tone) * .74 + rgb(0x37475a) * .1, .8, .8)
        lit = mb * w.stroke(put(curve([(-.36, -.075), (-.2, -.14), (.0, -.165), (.18, -.115)])), spread([.02 * l, .055 * l, .06 * l, .01 * l], 31))
        w.roll(lit, rgb(tone) * .55 + .45, .75, .9)
        w.roll(w.grow(ma, .5), line, .9, .1)
        w.roll(ma, rgb(tone) * .93, .96, .3)
        for k in range(3):
            q = put(curve([(-.315 + .022 * k, -.085 + .0 * k), (-.3 + .022 * k, -.02), (-.315 + .022 * k, .05)]))
            w.roll(w.stroke(q, spread([.1, .008 * l, .1], len(q))) * mb, line, .55, .5)
        # Its face.
        w.over(line, w.disc(*put([(-.392, -.022)])[0], .0135 * l) * .95)
        w.over(rgb(0xffffff), w.disc(*put([(-.396, -.027)])[0], .004 * l) * .9)
        w.roll(w.stroke(put(curve([(-.49, .035), (-.455, .055), (-.42, .045)])), .007 * l), line, .9, .1)
        for a, b in ((-.478, -.012), (-.462, -.03)):
            w.over(line, w.disc(*put([(a, b)])[0], .005 * l) * .9)
        for k in range(9):
            a, b = w.rng.uniform(-.488, -.44), w.rng.uniform(.0, .035)
            w.over(line, w.disc(*put([(a, b)])[0], .0022 * l) * .8)
        # Moss on its back.
        for k in range(16):
            a = w.rng.uniform(-.2, .22)
            b = -.17 + .5 * (a + .02) ** 2 + w.rng.uniform(.0, .05)
            w.roll(w.disc(*put([(a, b)])[0], w.rng.uniform(.006, .02) * l, w.rng.uniform(.004, .01) * l) * mb, rgb(0x7da081), .7, .6)

    animal(148, 47, 196, 0xb4aa9e)
    animal(238, 82, 84, 0xc7baa8)
    for k in range(46):
        x = w.rng.uniform(20, 312)
        h = w.rng.uniform(13, 34) * (1.25 if x < 70 or x > 280 else .8)
        b = w.rng.uniform(-8, 8)
        q = curve([(x, 109), (x + b * .3, 109 - h * .5), (x + b, 109 - h)])
        w.roll(w.stroke(q, spread([1.9, 1.7, .2], len(q))), rgb([0x3f7f6b, 0x5b9a72, 0x8db576, 0x2f6a66][k % 4]), .93, .12, across=True)
    for x, y, r in ((36, 40, 2.6), (30, 30, 1.7), (38, 22, 2.2), (31, 14, 1.3)):
        w.roll(np.clip(w.disc(x, y, r) - w.disc(x, y, r * .7), 0, 1), rgb(0xf3f3e2), .9, .1)
    return w


def mar():
    """Two colours and gone before anybody came."""
    w = Wall(PIECE, 67)
    ms = word(w, 'MAR', 30, 300, 16, 91, 20, .12, (-.06, .05, -.04), 2, .98)
    ms = [np.clip((w.blur(m, 1.7) - .42) * 9, 0, 1) for m in ms]
    allm = np.maximum.reduce(ms)
    # Filled with a slanting line to and fro that leaves the wall open between.
    lines = Image.new('L', w.px)
    for k in range(74):
        x = -30 + k * 5.3 + w.rng.uniform(-1.1, 1.1)
        w.stroke(curve([(x + 34, 8), (x + 17 + w.rng.uniform(-2, 2), 54), (x, 104)]), 4.1 + w.rng.uniform(-1., 1.), im=lines)
    lines = np.asarray(lines, np.float32) / 255
    inner = np.clip(w.blur(allm, 1.2) * 2.2 - 1.05, 0, 1)
    w.spray(lines * inner, w.fade(0xe3dfd3, 0xc9cbc6), .7, .93, .5, 4)
    ink = rgb(0x4a3348)
    for m in ms:
        g = w.grow(m, .1)
        ring = np.clip(w.grow(m, 1.5) - np.clip((w.blur(g, .8) - .62) * 5, 0, 1), 0, 1)
        w.spray(np.clip(m * .0 + ring, 0, 1), ink, .42, .97, .5, 3)
    sh = np.clip(w.move(w.grow(allm, 1.4), 3.2, 3.) - w.grow(allm, 1.4), 0, 1)
    w.spray(sh, ink, .4, .95, .3, 3)
    w.runs(np.maximum(sh, w.grow(allm, 1.4)), ink, 11, (6, 21), .65)
    for x, y, l in ((66, 33, 9), (152, 33, 8), (232, 31, 9)):
        w.spray(w.stroke(curve([(x, y + 7), (x + 1.4, y + 2), (x + l * .6, y)]), [1.5] * 21), rgb(0xffffff), .3, .9, 0)
    q = curve([(46, 103), (140, 99), (230, 103), (308, 96)])
    w.spray(w.stroke(q, spread([2.2, 1.6, 1.9, .4], len(q))), ink, .5, .93, .8, 3)
    return w


def tidal():
    """Tall letters out of tape and roller, and a swell that goes through all of them."""
    w = Wall(PIECE, 131)
    ms = word(w, 'TIDAL', 24, 308, 15, 95, 15, .0, (.02, -.02, .015, -.015), 0, .9)
    allm = np.maximum.reduce(ms)
    # What was rolled behind it: a leaning band, open at its ends.
    band = w.poly([(16, 70), (314, 34), (318, 66), (20, 102)])
    w.roll(band, w.fade(0xf2c14f, 0xec9a4e, y0=34, y1=100), .94, .9, rough=1.4)
    ink, teal = rgb(0x24455c), rgb(0x2f8f8d)
    w.roll(np.clip(w.move(w.grow(allm, .8), 3.4, 3.2) - allm, 0, 1), ink, .95, .2, rough=.3)
    xs = np.linspace(0, 330, 240)
    for i, m in enumerate(ms):
        w.roll(w.grow(m, .9), ink, .96, .1, rough=.3)
        w.roll(m, rgb(0xf3ead2), .97, .25, rough=.3)
        for k, c in enumerate((0x8cccbd, 0x2f8f8d, 0x24647a)):
            ys = 50 + 13 * k + (5.5 - k) * np.sin(xs / 25 + k * 1.3)
            w.roll(w.poly(list(zip(xs, ys)) + [(330, 113), (0, 113)]) * m, rgb(c), .95, .3, rough=.3)
            w.roll(w.stroke(np.stack([xs, ys], 1), .9) * m, rgb(0xf7efd9), .9, .3, rough=.2)
    w.runs(allm, teal, 5, (4, 10), .5)
    return w


def oranges():
    """A branch along the wall, heavy with fruit."""
    w = Wall(PIECE, 149)
    line, wood = rgb(0x3b4a3c), rgb(0x7a5640)
    main_ = curve([(8, 36), (60, 48), (120, 40), (184, 54), (250, 42), (322, 56)], n=24)
    twigs = [(main_[i], main_[i] + np.array([dx, dy])) for i, dx, dy in ((14, 16, 26), (30, 20, -24), (46, 14, 30), (62, 22, -22), (78, 16, 28), (94, 20, -22), (108, 14, 26))]
    for a, b in twigs:
        q = curve([a, (a + b) / 2 + [3, -2], b])
        w.roll(w.stroke(q, spread([2.6, 1.8, 1.], len(q))), wood, .95, .3, rough=.3)
    w.roll(w.stroke(main_, spread([5.4, 4.4, 3.4, 2.], len(main_))), wood, .96, .4, rough=.4)
    w.roll(w.stroke(main_ + [0, -.9], spread([1.3, 1., .5], len(main_))), rgb(0xb58a62), .8, .8, rough=.3)

    def leaf(x, y, l, turn, c):
        t = np.array([math.cos(turn), math.sin(turn)])
        n = np.array([-t[1], t[0]])
        o = np.array([x, y])
        shape = curve([o, o + t * l * .4 + n * l * .23, o + t * l, o + t * l * .4 - n * l * .23], True)
        m = w.poly(shape)
        w.roll(w.grow(m, .5), line, .94, .15, rough=.2)
        w.roll(m, rgb(c), .95, .4, rough=.2)
        half = w.poly(np.vstack([shape[:21], [o]])) * m
        w.roll(half, rgb(c) * .74, .75, .4, rough=.2)
        w.roll(w.stroke([o, o + t * l * .92], [.8, .2]), rgb(0xd9dca0), .85, .3, rough=.1)

    for k in range(46):
        i = int(w.rng.integers(4, len(main_) - 4))
        side = (-1) ** k
        leaf(*(main_[i] + [0, side * 1.5]), w.rng.uniform(15, 25), side * w.rng.uniform(.35, 1.35), (0x5f8f55, 0x7fa65a, 0x3f7a5b, 0x98b066)[k % 4])
    for k, (a, b) in enumerate(twigs):
        for j in range(3):
            leaf(*b, w.rng.uniform(13, 20), math.atan2(*(b - a)[::-1]) + (j - 1) * .95, (0x7fa65a, 0x5f8f55, 0x3f7a5b)[(j + k) % 3])
    fruit = [(38, 72, 12.5), (66, 78, 11), (96, 25, 10.5), (126, 72, 13.5), (152, 84, 11), (168, 28, 10), (208, 80, 13), (236, 24, 10.5), (262, 76, 12.5), (290, 86, 10.5)]
    for k, (x, y, r) in enumerate(fruit):
        if k in (4, 9):         # cut open
            w.roll(w.disc(x, y, r + .8), line, .95, .1, rough=.3)
            w.roll(w.disc(x, y, r), rgb(0xe9933d), .97, .1, rough=.2)
            w.roll(w.disc(x, y, r * .87), rgb(0xf8e6b8), .97, .1, rough=.2)
            for j in range(9):
                f = j * 2 * math.pi / 9 + .2
                q = [(x + r * d * math.cos(f + e), y + r * d * math.sin(f + e)) for d, e in ((.12, 0), (.74, -.27), (.8, 0), (.74, .27))]
                w.roll(w.poly(q), rgb(0xf2a94a), .96, .2, rough=.1)
            continue
        m = w.disc(x, y, r)
        w.roll(w.disc(x, y, r + .8), line, .95, .1, rough=.3)
        w.roll(m, rgb(0xe88a38), .97, .15, rough=.3)
        w.roll(np.clip(m - w.disc(x - r * .28, y - r * .3, r * 1.02), 0, 1), rgb(0xbd5a35), .85, .5, rough=.3)
        w.roll(w.disc(x - r * .36, y - r * .4, r * .27, r * .2), rgb(0xfbd48a), .9, .4, rough=.2)
        w.roll(w.disc(x + r * .1, y - r * .82, 1.1), line, .95, .1, rough=.1)
    return w


# ---- the tall ones

def octopus():
    w = Wall(FIGURE[0], 71)
    w.spray(np.maximum.reduce([w.disc(75, 62, 47, 44), w.disc(40, 104, 25, 19), w.disc(112, 108, 26, 18)]), w.fade(0xf4d8a2, 0xe9b98f), 5.5, .8, .9, 9)
    skin, dark, lite, line = rgb(0xd9654f), rgb(0xa83f4c), rgb(0xf5b08a), rgb(0x55304a)
    arms = [([(58, 82), (34, 88), (16, 108), (22, 130), (40, 128), (38, 115)], 0), ([(64, 88), (48, 106), (45, 130), (60, 145), (74, 137), (67, 127)], 0),
            ([(92, 82), (116, 86), (136, 100), (134, 124), (117, 126), (118, 113)], 0), ([(86, 88), (102, 106), (106, 128), (94, 145), (81, 139), (86, 129)], 0),
            ([(56, 76), (28, 72), (12, 54), (20, 34), (36, 38), (32, 50)], 1), ([(94, 76), (122, 72), (139, 56), (132, 36), (116, 38), (119, 50)], 1),
            ([(72, 90), (72, 108), (84, 118), (98, 118)], 1)]
    for pts, _ in sorted(arms, key=lambda a: -a[1]):
        q = curve(pts, n=16)
        wd = spread([17, 13.5, 10, 7, 4.2, 1.2], len(q))
        m = w.stroke(q, wd)
        w.spray(w.stroke(q, wd + 2.4), line, .16, .97, 0)
        w.spray(m, skin, .16, .98, 0)
        n = np.gradient(q, axis=0)
        n = np.stack([-n[:, 1], n[:, 0]], 1) / (np.hypot(*n.T)[:, None] + 1e-9)
        bend = 1 if pts[-1][0] < pts[2][0] - 1 or pts[0][0] > pts[2][0] else -1
        side = q + n * wd[:, None] * .27 * -bend
        w.spray(w.stroke(side, wd * .36) * m, dark, .9, .6, 0)
        # Suckers on its inner side, smaller towards the end.
        d, step = 0., 0.
        for i in range(8, len(q) - 3):
            d += np.hypot(*(q[i] - q[i - 1]))
            if d < step:
                continue
            step = d + wd[i] * .62
            p = q[i] + n[i] * wd[i] * .27 * bend
            r = wd[i] * .19
            w.over(lite, w.blur(w.disc(*p, r), .08) * .96)
            w.over(dark, w.blur(w.disc(*p, r * .45), .08) * .9)
    head = curve([(75, 12), (98, 18), (111, 39), (106, 60), (95, 75), (92, 88), (75, 93), (58, 88), (55, 75), (44, 60), (39, 39), (52, 18)], True)
    m = w.poly(head)
    w.spray(w.grow(m, 1.2), line, .16, .97, 0)
    w.spray(m, w.fade(0xec8a63, 0xd9654f, 0xc24f4f, y0=10, y1=95), .18, .98, 0)
    w.spray(np.clip(m - w.move(m, -7, -5), 0, 1), dark, 2.2, .75, 0)
    w.spray(w.stroke(curve([(52, 40), (57, 26), (70, 19)]), spread([1, 5, 1], 21)), rgb(0xfbd9b2), 1.3, .85, 0)
    for x, y, r in ((86, 26, 3.4), (95, 36, 2.6), (84, 37, 1.9), (92, 48, 2.1), (60, 47, 1.8), (70, 32, 1.6), (78, 47, 1.4), (100, 45, 1.3)):
        w.spray(w.disc(x, y, r, r * .8), lite, .3, .85, 0)
    for x in (59, 91):
        w.spray(w.disc(x, 66, 9.4, 8.2), line, .16, .96, 0)
        w.spray(w.disc(x, 66, 8, 6.9), rgb(0xfbf0d2), .12, .98, 0)
        w.spray(w.disc(x, 66.4, 5.4, 2.5), line, .12, .98, 0)
        w.spray(w.stroke(curve([(x - 9, 61), (x, 56.6), (x + 9, 61)]), 3), dark, .3, .95, 0)
        w.over(rgb(0xffffff), w.disc(x + 2.6, 63.8, 1.1) * .95)
    w.runs(w.stroke([(20, 131), (134, 125)], 3) * (w.a > .8), dark, 5, (6, 14), .6)
    w.dots(24, 20, 9, 34, 0xd9654f)
    w.dots(128, 20, 8, 26, 0xf4d8a2)
    return w


def heron():
    w = Wall(FIGURE[1], 83)
    w.roll(w.disc(60, 56, 41), w.fade(0xf5cf86, 0xeb9f72, y0=14, y1=98), .94, .45, rough=1.1)
    line, body, shade, deep = rgb(0x3c4a63), rgb(0xe9ebe4), rgb(0x9fb4be), rgb(0x5c7a90)
    # Reeds behind it.
    for k in range(20):
        x = w.rng.uniform(10, 102)
        h, b = w.rng.uniform(34, 82), w.rng.uniform(-9, 9)
        q = curve([(x, 150), (x + b * .2, 150 - h * .5), (x + b, 150 - h)])
        w.roll(w.stroke(q, spread([2.1, 1.7, .2], len(q))), rgb([0x7f9a63, 0x5f8661, 0xa7ab6a, 0x4c7466][k % 4]), .93, .15, across=True)
    legs = [[(58, 98), (57, 120), (59, 146)], [(67, 97), (73, 114), (66, 128), (69, 147)]]
    for q in legs:
        w.roll(w.stroke(q, [3.4, 2.6, 3.] if len(q) == 3 else [3.4, 3.2, 2.4, 3]), line, .95, .1)
        w.roll(w.stroke(q, [1.8, 1.2, 1.6] if len(q) == 3 else [1.8, 1.7, 1.1, 1.6]), rgb(0xd79a4b), .95, .1)
        x, y = q[-1]
        for a, b in ((-8, 1.5), (7, 2.2), (1, 3)):
            w.roll(w.stroke([(x, y - 1), (x + a, y + b)], [2, .6]), line, .95, .1)
    neck = curve([(54, 74), (42, 62), (46, 48), (58, 40), (57, 28), (47, 22)], n=14)
    nw = spread([15, 10, 7.5, 6.6, 6.6, 8], len(neck))
    trunk = curve([(44, 70), (52, 62), (68, 64), (84, 78), (97, 101), (82, 100), (64, 101), (50, 92), (43, 80)], True)
    mt, mn, mh = w.poly(trunk), w.stroke(neck, nw), w.disc(46, 21, 7.4, 5.6)
    al = np.maximum.reduce([mt, mn, mh])
    w.roll(w.grow(al, 1.1), line, .96, .1, rough=.4)
    beak = [(41, 18.6), (10, 25.4), (11, 26.8), (41, 25)]
    w.roll(w.grow(w.poly(beak), .8), line, .95, .05, rough=.2)
    w.roll(w.poly(beak), rgb(0xe8a53f), .96, .1, rough=.2)
    w.roll(w.poly([(41, 22.4), (12, 26.3), (41, 25)]), rgb(0xb56b35), .85, .2, rough=.2)
    w.roll(al, body, .97, .12)
    w.roll(np.clip(mn - w.move(mn, -2.6, -1), 0, 1), shade, .85, .6)
    # The wing: rows of feathers, each brushed in one go.
    for row, (n, y0, l, c) in enumerate(((7, 74, 27, deep), (6, 71, 20, shade), (5, 68, 13, body))):
        for k in range(n):
            t = k / (n - 1)
            x, y = 53 + 24 * t - row * 1.2, y0 + 9 * t
            q = curve([(x, y), (x + l * .55, y + l * .42 + 1.5 * (1 - t)), (x + l * (.98 + .06 * k), y + l * (.86 + .1 * (1 - t)))])
            keep = w.blur(w.grow(mt, 2.5), .3)
            w.roll(w.stroke(q, spread([2, 5.6, 4.6, .6], len(q))) * keep, line, .9, .1)
            w.roll(w.stroke(q, spread([1, 4.2, 3.2, .2], len(q))) * keep, c * (.94 + .1 * (k & 1)), .95, .6)
    for k in range(5):
        q = curve([(49 - k * .6, 76 + k * 3.4), (51 - k * .2, 86 + k * 3.4), (47 + k * 1.6, 95 + k * 2.4)])
        w.roll(w.stroke(q, spread([.4, 1.5, .1], len(q))), shade if k & 1 else body, .92, .5, across=True)
    plume = curve([(48, 17), (58, 14), (70, 18), (79, 26)])
    w.roll(w.stroke(plume, spread([4.6, 3.4, 1.6, .2], len(plume))), line, .96, .15)
    w.roll(w.stroke(curve([(39, 18.8), (46, 18), (53, 16)]), 2.2), line, .95, .1)
    w.over(rgb(0xf4c84e), w.disc(43.4, 21.4, 1.8) * .97)
    w.over(rgb(0x262338), w.disc(43.2, 21.4, .95) * .97)
    for k in range(9):
        x, h, b = w.rng.uniform(12, 100), w.rng.uniform(14, 36), w.rng.uniform(-7, 7)
        q = curve([(x, 151), (x + b * .2, 151 - h * .5), (x + b, 151 - h)])
        w.roll(w.stroke(q, spread([2.6, 2, .2], len(q))), rgb([0x8db06a, 0x4c7466, 0xb9b46c][k % 3]), .95, .1, across=True)
    for y, l in ((149, 44), (145, 30), (151.5, 26)):
        q = curve([(56 - l, y), (56, y - 1), (56 + l, y + .4)])
        w.roll(w.stroke(q, spread([.2, 2.2, .2], len(q))), rgb(0x7fb8b6), .85, .8)
    return w


def hibiscus():
    w = Wall(FIGURE[2], 97)
    cx, cy = 74, 68

    def leaf(x, y, l, turn, c0, c1):
        co, si = math.cos(turn), math.sin(turn)
        put = lambda q: [(x + (a * co - b * si) * l, y + (a * si + b * co) * l) for a, b in q]
        half = [(0, 0), (.14, -.15), (.36, -.235), (.6, -.2), (.82, -.1), (1, 0)]
        edge = curve(half) + np.c_[np.zeros(51), -.014 * np.abs(np.sin(np.arange(51) * .9))]
        m = w.poly(put(list(edge) + [(a, -b * .92) for a, b in edge[::-1]]))
        w.spray(w.grow(m, .9), rgb(0x2f4a4f), .16, .96, 0)
        w.spray(m, rgb(c0), .16, .98, 0)
        w.spray(m * w.poly(put([(0, 0), (1, 0), (1, .4), (0, .4)])), rgb(c1), .25, .92, 0)
        vein = [(put([(0, 0), (.97, 0)]), [.022 * l, .4])]
        for k in range(5):
            a = .16 + k * .15
            for f in (-1, 1):
                vein.append((put(curve([(a, 0), (a + .1, f * .09), (a + .17, f * (.17 - .02 * k))])), spread([.013 * l, .2], 21)))
        w.spray(w.strokes(vein) * m, rgb(0xcfdf9f), .12, .85, 0)

    for x, y, l, t, a, b in ((66, 84, 62, 2.62, 0x5f9f77, 0x3f7f6b), (84, 88, 62, .55, 0x78ae74, 0x4b8a6c), (58, 52, 54, 3.75, 0x6da878, 0x44836b), (92, 50, 54, -.62, 0x5f9f77, 0x3f7f6b), (74, 90, 60, 1.62, 0x83b478, 0x4b8a6c)):
        leaf(x, y, l, t, a, b)
    line = rgb(0x6a2744)
    for k in (0, 2, 4, 1, 3):
        t = -math.pi / 2 + k * 2 * math.pi / 5 + .16
        co, si = math.cos(t), math.sin(t)
        put = lambda q: [(cx + a * co - b * si, cy + a * si + b * co) for a, b in q]
        edge = [(3, -5), (16, -18), (32, -25), (45, -21), (52, -12), (50.5, -4), (54, 3), (50, 12), (43, 21), (30, 24), (15, 16), (3, 5)]
        r = np.random.default_rng(300 + k)
        out = curve([(a + r.uniform(-1.6, 1.6), b + r.uniform(-1.6, 1.6)) for a, b in edge], True)
        m = w.poly(put(out))
        w.spray(w.grow(m, 1.), line, .16, .97, 0)
        d = np.hypot(w.x - cx, w.y - cy)
        z = np.clip((d - 5) / 46, 0, 1)[..., None]
        ink = np.where(z < .4, rgb(0xa8285a) + (rgb(0xe2506e) - rgb(0xa8285a)) * z / .4, rgb(0xe2506e) + (rgb(0xf8a58c) - rgb(0xe2506e)) * (z - .4) / .6)
        w.spray(m, ink, .16, .98, 0)
        across = (-(w.x - cx) * si + (w.y - cy) * co)
        w.spray(m * np.clip((across - 3) / 14, 0, 1), rgb(0xb93a62), 1., .42, 0)
        vein = []
        for j in range(-3, 4):
            q = curve([(5, j * .9), (24, j * 4.4), (46 - abs(j) * 2, j * 5.6 + r.uniform(-1.5, 1.5))])
            vein.append((put(q), spread([1.1, .7, .12], len(q))))
        w.spray(w.strokes(vein) * m, rgb(0x9c2c58), .16, .6, 0)
        lit = np.clip(m - w.move(m, 1.1, 1.3), 0, 1)
        w.spray(lit, rgb(0xfde0c6), .2, .85, 0)
    w.spray(w.disc(cx, cy, 7), rgb(0x7a1f4a), 1.6, .92, 0)
    q = curve([(cx, cy), (cx + 11, cy - 11), (cx + 25, cy - 20), (cx + 36, cy - 33)])
    w.spray(w.stroke(q, spread([5.6, 4.4, 3.6], len(q))), line, .14, .97, 0)
    w.spray(w.stroke(q, spread([3.8, 2.8, 2.2], len(q))), rgb(0xfbd488), .14, .98, 0)
    r = np.random.default_rng(5)
    for k in range(26):
        i = int(r.uniform(.5, 1) * (len(q) - 1))
        t = r.uniform(0, 2 * math.pi)
        x, y = q[i] + np.array([math.cos(t), math.sin(t)]) * r.uniform(2.6, 5.4)
        w.over(line, w.disc(x, y, 1.35) * .95)
        w.over(rgb(0xffe08a), w.disc(x, y, .95) * .98)
    w.runs(w.a * (w.y > 100), rgb(0x3f7f6b), 5, (4, 12), .6)
    w.dots(20, 134, 11, 44, 0xe2506e)
    w.dots(130, 26, 9, 34, 0x78ae74)
    return w


def gecko():
    """Up the wall, as they do."""
    w = Wall(FIGURE[3], 101)
    w.spray(np.maximum(w.disc(60, 60, 26, 36), w.disc(50, 104, 22, 26)), rgb(0xf3cfa0), 6, .7, .9, 8)
    line, a_, b_, lite = rgb(0x2f4a55), rgb(0x7dbf8e), rgb(0x3f9a8b), rgb(0xe9efb4)
    spine = curve([(64, 14), (60, 28), (55, 44), (56, 62), (63, 80), (62, 98), (50, 114), (36, 126), (30, 139), (40, 147), (53, 143), (52, 135)], n=16)
    sw = spread([9, 19, 13, 20, 21, 15, 10, 7.4, 5.4, 3.8, 2.4, .8], len(spine))
    legs = [[(52, 46), (34, 41), (25, 27)], [(60, 45), (79, 49), (91, 37)], [(59, 86), (41, 84), (29, 96)], [(68, 84), (86, 80), (95, 95)]]
    parts = []
    for q in legs:
        c = curve(q)
        parts.append((c, spread([10, 7.4, 5.6], len(c))))
        d = np.array(q[2], float) - q[1]
        t = math.atan2(d[1], d[0])
        for k in range(5):
            f = t + (k - 2) * .52
            e = np.array(q[2]) + 10 * np.array([math.cos(f), math.sin(f)])
            parts.append(([q[2], tuple(e)], [3.4, 2.4]))
            parts.append(([tuple(e), tuple(e)], 4.2))
    limbs = w.strokes(parts)
    body = w.stroke(spine, sw)
    al = np.maximum(limbs, body)
    w.spray(w.grow(al, 1.2), line, .16, .97, .15, 2)
    w.spray(limbs, b_, .16, .98, 0)
    w.spray(body, w.fade(0x9bd08f, 0x62b290, 0x3f9a8b, 0x3a7f92, y0=8, y1=150), .16, .98, 0)
    n = np.gradient(spine, axis=0)
    n = np.stack([-n[:, 1], n[:, 0]], 1) / (np.hypot(*n.T)[:, None] + 1e-9)
    w.spray(w.stroke(spine + n * sw[:, None] * .36, sw * .26) * body, line, 1., .45, 0)
    # Bars and spots down its back.
    i, k = 26, 0
    while i < len(spine) - 14:
        p, d = spine[i], n[i] * sw[i] * .4
        t = np.array([n[i][1], -n[i][0]])
        q = curve([p - d, p + t * sw[i] * .16, p + d])
        w.spray(w.stroke(q, spread([.4, sw[i] * .2, .4], len(q))) * body, [rgb(0xf0a45e), lite][k & 1], .2, .93, 0)
        for f in (-1, 1):
            w.spray(w.disc(*(p + n[i] * f * sw[i] * .3 - t * sw[i] * .3), max(.4, sw[i] * .055)), line, .1, .8, 0)
        i += max(4, int(sw[i] * .5))
        k += 1
    for f in (-1, 1):
        e = np.array([62.4, 22.]) + np.array([f * 7.4, f * 1.6])
        w.spray(w.disc(*e, 4.3), line, .12, .97, 0)
        w.spray(w.disc(*e, 3.3), rgb(0xf5c65b), .1, .98, 0)
        w.over(rgb(0x262338), w.disc(*e, .8, 2.6) * .97)
        w.over(rgb(0x2f4a55), w.disc(64 + f * 1.8, 12.4, .55) * .9)
    w.spray(w.stroke(curve([(57, 30), (55.6, 38), (55, 46)]), 1.3), lite, .3, .8, 0)
    w.runs(limbs * (w.y > 85), b_, 3, (7, 18), .6)
    w.dots(92, 126, 9, 34, 0x3f9a8b)
    w.dots(20, 66, 7, 24, 0xf0a45e)
    return w


def seahorse():
    w = Wall(FIGURE[4], 157)
    w.spray(np.maximum(w.disc(54, 58, 33, 41), w.disc(60, 112, 24, 24)), w.fade(0xbfe0d6, 0x8fc6c9), 6, .8, .9, 8)
    line, gold, deep, lite = rgb(0x4a2f4f), rgb(0xe9b04c), rgb(0xc56a45), rgb(0xfbe7ae)
    spine = curve([(50, 26), (62, 36), (68, 54), (66, 74), (54, 92), (48, 108), (56, 124), (69, 126), (73, 115), (65, 109), (60, 115)], n=16)
    sw = spread([15, 17, 25, 28, 23, 16, 11, 8, 6, 4, 2], len(spine))
    n = np.gradient(spine, axis=0)
    n = np.stack([-n[:, 1], n[:, 0]], 1) / (np.hypot(*n.T)[:, None] + 1e-9)
    # The fin on its back, folded like a fan.
    for k in range(9):
        p = spine[38 + k * 3]
        q = [p, p + np.array([20 - abs(k - 4) * 1.6, -9 + k * 2.6])]
        w.spray(w.stroke(q, [2, 5.2]), line, .16, .96, 0)
        w.spray(w.stroke(q, [1, 3.6]), [rgb(0x5fb0ab), rgb(0x8fd0bf)][k & 1], .16, .97, 0)
    snout = w.stroke([(48, 27), (34, 33), (19, 37)], [12, 6.4, 7.6])
    head = np.maximum(w.disc(51, 25, 12.5, 11), snout)
    al = np.maximum(w.stroke(spine, sw), head)
    crest = w.poly([(44, 17), (42, 6), (49, 11), (54, 3), (57, 11), (65, 8), (62, 19)])
    w.spray(w.grow(np.maximum(al, crest), 1.2), line, .16, .97, .15, 2)
    w.spray(crest, deep, .16, .97, 0)
    w.spray(al, w.fade(0xf3c860, 0xe99a48, 0xd9704a, y0=12, y1=128), .16, .98, 0)
    body = w.stroke(spine, sw)
    w.spray(w.stroke(spine - n * sw[:, None] * .3, sw * .34) * body, lite, 1., .65, 0)
    w.spray(w.stroke(spine + n * sw[:, None] * .36, sw * .26) * body, deep, 1., .6, 0)
    # Rings, closer towards the tail.
    i = 20
    while i < len(spine) - 12:
        d = n[i] * sw[i] * .47
        t = np.array([n[i][1], -n[i][0]])
        w.spray(w.stroke(curve([spine[i] - d, spine[i] + t * sw[i] * .1, spine[i] + d]), .95) * body, line, .14, .85, 0)
        i += max(3, int(sw[i] * .26))
    w.over(lite, w.blur(w.disc(47, 24, 4.1), .08))
    w.over(line, w.blur(w.disc(46.4, 24.2, 2.5), .08))
    w.over(rgb(0xffffff), w.blur(w.disc(45.6, 23.2, .8), .06))
    for x, y, r in ((22, 22, 3), (16, 12, 2), (28, 9, 1.5), (30, 88, 2.4), (24, 100, 1.6), (33, 110, 3)):
        w.spray(np.clip(w.disc(x, y, r) - w.disc(x, y, r * .66), 0, 1), rgb(0x3c8f98), .12, .9, 0)
    return w


def lighthouse():
    """Rolled, with a tape along its edges."""
    w = Wall(FIGURE[5], 163)
    line, red, white = rgb(0x33405a), rgb(0xcf5648), rgb(0xf2ead8)
    sky = w.poly([(8, 34), (103, 28), (106, 128), (6, 130)])
    w.roll(sky, w.fade(0x6fa9b8, 0xa9cdbf, 0xf3d49a, y0=28, y1=124), .94, .8, rough=1.3)
    for f in (-1, 1):       # its beam, by day no more than a lighter paint
        w.roll(w.poly([(56 + f * 6, 30), (56 + f * 47, 17), (56 + f * 47, 42)]), rgb(0xf8e6a8), .8, .8, across=True, rough=.5)
    tower = [(44, 42), (68, 42), (76, 124), (36, 124)]
    m = w.poly(tower)
    w.roll(w.grow(m, 1.1), line, .96, .1, rough=.3)
    w.roll(m, white, .97, .2, rough=.2)
    for k in range(3):
        y = 52 + k * 26
        w.roll(w.poly([(0, y + 3), (112, y - 4), (112, y + 9), (0, y + 16)]) * m, red, .96, .35, rough=.3)
    w.roll(w.poly([(63, 42), (68, 42), (76, 124), (67, 124)]), line, .28, .6, rough=.3)
    for x, y in ((56, 66), (55, 92)):
        w.roll(w.poly([(x - 2.4, y + 5), (x - 2.4, y - 2), (x, y - 5), (x + 2.4, y - 2), (x + 2.4, y + 5)]), line, .95, .1, rough=.1)
    w.roll(w.poly([(39, 38), (73, 38), (71, 43.5), (41, 43.5)]), line, .96, .1, rough=.2)
    w.roll(w.poly([(47, 24), (65, 24), (65, 38), (47, 38)]), line, .96, .1, rough=.2)
    w.roll(w.poly([(49, 26), (63, 26), (63, 37), (49, 37)]), rgb(0xf9d36a), .97, .1, rough=.1)
    w.roll(w.stroke([(56, 25), (56, 38)], 1), line, .95, .1, rough=.1)
    w.roll(w.poly([(44, 25), (56, 12), (68, 25)]), red, .97, .2, rough=.2)
    w.roll(w.stroke([(56, 13), (56, 6)], [1.4, .8]), line, .95, .1, rough=.1)
    w.roll(w.poly(curve([(18, 132), (28, 121), (42, 117), (58, 121), (74, 116), (90, 123), (98, 133), (60, 140)], True)), rgb(0x6b5a62), .96, .5, rough=.8)
    xs = np.linspace(4, 108, 90)
    for k, c in enumerate((0x4f9aa3, 0x33788c, 0x2f5673)):
        ys = 127 + k * 7.5 + (2.8 - .4 * k) * np.sin(xs / (6.5 + k) + k * 2)
        w.roll(w.poly(list(zip(xs, ys)) + [(106 - k * 5, 149), (6 + k * 4, 149)]), rgb(c), .95, .5, rough=.6)
        w.roll(w.stroke(np.stack([xs, ys], 1), 1.3), rgb(0xf4ecd6), .9, .6, rough=.3)
    return w


def crab():
    w = Wall(FIGURE[6], 173)
    w.spray(np.maximum(w.disc(75, 92, 54, 34), w.disc(75, 48, 34, 24)), w.fade(0xf6dfa4, 0xf0c58d), 6, .75, .9, 9)
    line, shell, dark, lite = rgb(0x26394f), rgb(0x3f86a8), rgb(0x2a5c84), rgb(0x9fd3d2)
    for f in (-1, 1):
        put = lambda q: [(75 + f * x, y) for x, y in q]
        for k in range(4):
            q = put([(24, 96 + k * 4), (46 - k * 3, 86 + k * 11), (59 - k * 6, 108 + k * 10)])
            w.spray(w.stroke(q, [9.4, 7.4, 2.6]), line, .16, .97, 0)
            w.spray(w.stroke(q, [7, 5, .8]), [shell, dark][k & 1], .16, .98, 0)
        arm = put([(27, 82), (47, 74), (50, 56)])
        w.spray(w.stroke(arm, [12.4, 12.4, 11.4]), line, .16, .97, 0)
        w.spray(w.stroke(arm, [10, 10, 9]), shell, .16, .98, 0)
        claw = curve(put([(43, 56), (36, 40), (42, 20), (54, 9), (52, 24), (51, 33), (59, 24), (67, 14), (68, 32), (62, 48), (54, 57)]), True)
        m = w.poly(claw)
        w.spray(w.grow(m, 1.2), line, .16, .97, 0)
        w.spray(m, w.fade(0xe8674f, 0xe07f57, 0x3f86a8, y0=9, y1=60), .16, .98, 0)
        w.spray(np.clip(m - w.move(m, f * -2.4, -2), 0, 1), dark, .8, .45, 0)
        w.spray(w.disc(75 + f * 43, 35, 2.2, 6), rgb(0xf9cfa6), 1., .7, 0)
        w.spray(w.stroke(put([(9, 72), (11, 56)]), [3.6, 3]), line, .16, .97, 0)
        w.spray(w.disc(75 + f * 11, 54, 5.6), line, .16, .97, 0)
        w.spray(w.disc(75 + f * 11, 54, 4.4), rgb(0xf7f0dc), .14, .98, 0)
        w.spray(w.disc(75 + f * 10.2, 55, 2), line, .12, .98, 0)
    body = w.poly(curve([(75, 68), (99, 70), (117, 84), (105, 102), (90, 113), (75, 115), (60, 113), (45, 102), (33, 84), (51, 70)], True))
    w.spray(w.grow(body, 1.3), line, .16, .97, .15, 2)
    w.spray(body, w.fade(0x5aa6bb, 0x3f86a8, 0x2a5c84, y0=66, y1=118), .16, .98, 0)
    for x, y, r in ((75, 80, 4.5), (57, 84, 3), (93, 84, 3), (66, 93, 2.3), (84, 93, 2.3), (47, 86, 1.8), (103, 86, 1.8)):
        w.spray(w.disc(x, y, r, r * .8), lite, .3, .85, 0)
    w.spray(w.stroke(curve([(60, 103), (75, 108), (90, 103)]), 1.5), line, .14, .95, 0)
    w.runs(body, line, 3, (5, 12), .55)
    return w


def pineapple():
    w = Wall(FIGURE[7], 181)
    w.roll(w.poly([(14, 58), (97, 50), (101, 134), (11, 140)]), w.fade(0xe98f86, 0xd9707a, y0=50, y1=140), .93, .9, rough=1.6)
    line, gold = rgb(0x4d3a35), rgb(0xeeb043)
    for k, (t, l, c) in enumerate(((-1.15, 40, 0x3f7a5b), (1.15, 40, 0x3f7a5b), (-.8, 47, 0x5f9560), (.8, 47, 0x5f9560), (-.42, 52, 0x3f7a5b), (.42, 52, 0x4c8a62), (0, 55, 0x86ad66), (-.95, 27, 0x86ad66), (.95, 27, 0x86ad66), (-.4, 33, 0x5f9560), (.4, 33, 0x5f9560))):
        a = np.array([56 + t * 6, 64.])
        d = np.array([math.sin(t), -math.cos(t)])
        q = curve([a, a + d * l * .55 + [t * 1, -2], a + d * l + [t * 9, 6 * abs(t)]])
        w.roll(w.stroke(q, spread([9, 9.6, 1.4], len(q))), line, .95, .1, rough=.2)
        w.roll(w.stroke(q, spread([7, 7.4, .3], len(q))), rgb(c), .96, .35, rough=.2)
        w.roll(w.stroke(q, spread([.5, 1.2, .1], len(q))), rgb(0xd6dd9c), .75, .5, rough=.1)
    m = w.disc(56, 101, 29, 39)
    w.roll(w.grow(m, 1.2), line, .96, .1, rough=.4)
    w.roll(m, w.fade(0xf4c559, 0xe99a41, y0=62, y1=140), .97, .2, rough=.3)
    w.roll(np.clip(m - w.disc(49, 96, 29, 39), 0, 1), rgb(0xb8622f), .8, .6, rough=.4)
    nets = []
    for k in range(-7, 8):
        for f in (-1, 1):
            nets.append((curve([(56 + k * 11 - f * 40, 56), (56 + k * 11 + f * 3, 101), (56 + k * 11 + f * 40, 146)]), 1.25))
    w.roll(w.strokes(nets) * m, rgb(0x9a5630), .92, .25, rough=.15)
    for r in range(8):
        for c in range(-3, 4):
            x, y = 56 + c * 11 + (r & 1) * 5.5, 66 + r * 10.4
            if ((x - 56) / 25) ** 2 + ((y - 101) / 35) ** 2 < 1:
                w.roll(w.stroke([(x - 1.8, y + 1.2), (x, y - 1.2), (x + 1.8, y + 1.2)], [.4, 1.3, .4]), rgb(0xfbe3a0), .9, .2, rough=.1)
    return w


LONG = (salt, shore, school, isla, manatee, mar, tidal, oranges)
TALL = (octopus, heron, hibiscus, gecko, seahorse, lighthouse, crab, pineapple)
FREE = {6: 16, 7: 16}, {4: 16, 5: 16, 6: 16, 7: 16}     # these lie among the bills, so more is left free round them


def main(to, only=None):
    """The long ones two and two, below them the tall ones four and four."""
    sheet = np.zeros((4 * CELL_P[1] + 2 * CELL_F[1], 2 * CELL_P[0], 4), np.uint8)
    for many, across, cell, y0, free in ((LONG, 2, CELL_P, 0, FREE[0]), (TALL, 4, CELL_F, 4 * CELL_P[1], FREE[1])):
        for k, f in enumerate(many):
            if only and f.__name__ not in only:
                continue
            e = free.get(k, 0)
            x, y = k % across * cell[0], y0 + k // across * cell[1]
            sheet[y + e:y + cell[1] - e, x + e:x + cell[0] - e] = f().done((cell[0] - 2 * e, cell[1] - 2 * e), 0)
    Image.fromarray(sheet, 'RGBA').save(to, optimize=True)
    print(to, sheet.shape[1], 'x', sheet.shape[0])


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2:])
