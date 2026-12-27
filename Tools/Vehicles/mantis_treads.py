"""Segmented tracks, dished wheels and broken end plates for Mantis 07."""

from math import pi

import numpy as np

from mantis_metal import (
    AXLE, BOTH, CHAIN, COAL, FIELD, GUM, INK, MOSS, NUT, RIM, SHADE,
    UP, WELD, X, Y, unit, wheel_frame, tint,
)


def axle(g, c, s, drive=False, front=False):
    n = s*Y
    r = 34. if drive else 32.
    detail = 30 if g.near else 14

    def drum(seq, paint, seg=detail):
        g.turned(c, n, seq, paint, seg)

    drum([(-26., r-1.), (-23., r), (12., r), (15., r-1.),
          (16., r-4.), (14., r-7.)], CHAIN if drive else GUM)
    drum([(12., r-5.), (16., r-5.), (17., r-5.9), (17., r-8.),
          (14., r-10.), (12., r-12.), (12., 1.)], SHADE if drive else FIELD)
    drum([(11., 12.), (14., 12.8), (17., 11.8), (18., 8.2), (21., 7.),
          (21.7, 6.), (21.7, 0.)], MOSS if drive else SHADE, 22 if g.near else 10)
    if not g.near:
        return
    if not drive:
        for y in (-14., 2.):
            drum([(y, r+.14), (y+2.6, r+.14)], INK)
        drum([(15.43, r-2.), (15.79, r-3.2)], tint(GUM, 1.7))
    drum([(16.41, r-5.25), (17.2, r-6.4)], NUT)
    drum([(17.81, 9.6), (18.49, 8.1)], NUT, 24)
    drum([(21.5, 6.5), (22.2, 5.4), (22.2, 0.)], CHAIN, 10)
    g.pin(c+n*22.1, n, 3.4, 1.2, NUT, 8)
    count = 12 if drive else 8
    for i in range(count):
        a, b = wheel_frame(i*2*pi/count)
        g.pin(c+n*17.34+a*10.9, n, 1.31, 1.32, RIM, 6)
        # Recessed inspection wells in the dished steel, with a stepped rim.
        loc = c + (r-13.5)*a + n*12.
        g.turned(loc, n, [(0., 3.86), (1.12, 3.86), (1.32, 3.14),
                          (.15, 2.85), (.15, 0.)], AXLE if drive else INK, 8)
        if drive and front:
            g.block(c+a*32.8+n*7., (4.1, 3.25, 4.6), NUT, (a, b, n), skip=(-1,))


def running_gear(cut):
    p = cut.track
    k, v = cut.sign, cut.into
    for s in BOTH:
        n = s*Y
        p.block(v*126.+n*107.+UP*59., (114., 3.8, 32.), INK)
        for i in range(3):
            x = 39.+i*70.
            loc = v*x+n*131.+UP*39.
            if p.near:
                p.hose([loc-n*17., loc-n*25.+v*18.+UP*28.], 7.1, AXLE)
            axle(p, loc, s)
        axle(p, v*251.+n*131.+UP*49., s, drive=True, front=k>0)

        # Each return loop is built around an identical path. The first
        # and last link stop at the cut rather than stretching across it.
        a = np.linspace(-1.24, np.pi/2, 26 if p.near else 10)
        around = np.stack([251.+40.*np.cos(a), 49.+40.*np.sin(a)], axis=1)
        pts = np.vstack([[0., 4.], [216., 4.], around, [219., 89.], [0., 89.]])
        length = np.r_[0., np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))]
        marks = np.linspace(0., length[-1], 46 if p.near else 26)
        x, z = (np.interp(marks, length, col) for col in pts.T)
        line = x[:, None]*v + z[:, None]*UP + n*130.
        tangent = unit(np.gradient(line, axis=0))
        out = np.cross(tangent, Y)*(-k)
        for d in BOTH:
            inner = line+out*(2.85*d)
            p.band(inner+n*24., inner-n*24., GUM, d*out)
            side = line+n*24.*d
            p.band(side+out*2.85, side-out*2.85, CHAIN, n*d)
        for i in (0, -1):
            p.card(line[i], n*24., out[i]*2.85, NUT, -v)
        if not p.near:
            continue

        for i, (a, b) in enumerate(zip(line, line[1:])):
            along = unit(b-a)
            normal = np.cross(along, Y)*(-k)
            mid = (a+b)*.5
            l = np.linalg.norm(b-a)*.48
            tone = tint(CHAIN, .78+.14*((i*7)%4))
            p.block(mid, (l, 23.65, 3.35), tone, (along, n, normal), skip=(-2, -3))
            p.block(mid+normal*3.5, (1.75, 22., .49), NUT, (along, n, normal), skip=(-3,))
            p.block(mid+n*24.45, (4.95, 1.26, 2.62), AXLE, (along, n, normal), skip=(-2,))
            p.pin(a+n*24., n, 2.18, 2.3, NUT, 8)
            if i < 16 or 17 < i < 29:
                p.pin(a+n*26.31, n, 1.26, .32, WELD, 6)
        # New shear marks on the separated ends of the upper and lower run.
        for z in (4., 89.):
            tail = n*130.+UP*z
            cut.open.card(tail, n*24.2, UP*3.45, RIM, -v)
            for j in (-18., -6., 6., 18.):
                pos = tail+n*j
                cut.open.block(pos-v*1.65, (1.65, 3.4, 2.7), CHAIN)
                cut.open.pin(pos-v*3.29, -v, 1.89, .7, NUT, 7)
        # A short spark on the edge of the exposed shoe. No glowing links
        # across the wheel openings.
        cut.lines[0].card(n*155.8+UP*4.+v*1.4, v*1.3, UP*3.5,
                          (1., 1., 1., .5, .5), n)
