"""Distinctive silhouette of the inert Mantis: sloping cheek plates,
inspection hatches, roof optics, storage basket and an elevated dummy tube.
"""

from math import pi

import numpy as np

from mantis_body import scuff
from mantis_metal import (
    AXLE, BONE, BOTH, CHAIN, COAL, DAWN, FIELD, GLASS, GUM, INK, MINT,
    MOSS, NUT, RIM, SHADE, SUN, TEAL, UP, X, Y, tint, unit,
)


def stencil(g, origin, u, v, n, scale=1., colour=BONE):
    # The two breaks in the zero are intentional paint-mask bridges.
    shapes = [
        [(-11,1), (-11,7), (-8,10), (-4,10), (-4,7), (-6,7), (-7,6), (-7,1)],
        [(-3,10), (-1,10), (1,8), (1,1), (-2,1), (-2,6), (-3,7)],
        [(-11,-1), (-7,-1), (-7,-6), (-6,-7), (-4,-7), (-4,-10), (-8,-10), (-11,-7)],
        [(-3,-10), (-1,-10), (1,-8), (1,-1), (-2,-1), (-2,-6), (-3,-7)],
        [(3,10), (15,10), (15,7), (3,7)],
        [(11,6), (15,6), (8,-10), (4,-10)],
    ]
    for j, poly in enumerate(shapes):
        pts = [origin + (u*a+v*b)*scale for a,b in poly]
        if j in (0, 2):
            g.poly([pts[k] for k in (0, 1, 6, 7)], colour, n)
            g.poly([pts[k] for k in (1, 2, 3, 4, 5, 6)], colour, n)
        else:
            g.poly(pts, colour, n)


def hatch(g, c, large):
    r = 39. if large else 31.
    m = 36 if g.near else 17
    g.turned(c, UP, [(-1.,r), (2.,r), (4.,r-2.), (4.,r-6.), (6.,r-7.)], MOSS, m)
    g.turned(c, UP, [(5.,r-6.), (8.,r-6.), (10.,r-8.), (10.,0.)], FIELD, m)
    if g.near:
        g.turned(c, UP, [(7.2,r-5.8), (8.3,r-5.8), (9.,r-6.6)], NUT, m)
        g.turned(c, UP, [(9.9,r-13.), (10.6,r-13.), (10.6,r-14.)], SHADE, m)
        for j in range(16):
            a = 2.*pi*j/16.
            g.pin(c+(np.cos(a)*X+np.sin(a)*Y)*(r-4.)+UP*4., UP, 1.28, 1., NUT)
        for i in BOTH:
            g.block(c+Y*i*10.-X*(r-5.)+UP*6., (7., 4., 4.), SHADE)
            g.turned(c+Y*(i*10.-4.)-X*(r-2.)+UP*10., Y, [(0.,2.55),(9.,2.55)], NUT, 9)
        g.handle(c+UP*10.-Y*7., c+UP*10.+Y*7., UP, 4.4, 1.2)
    if not large:
        return
    g.plate(c+UP*15.+X*16., X, Y, UP, (8., 17., 6.), 3., 1.6, SHADE)
    g.block(c+UP*16.+X*24., (1., 14., 3.), GLASS)
    g.block(c+UP*20.+X*20., (8., 16., 1.5), SUN)
    for i in range(3):
        g.block(c+UP*16.+X*25.2+Y*((i-1)*9.), (.34, 2., .71), MINT)


def tube(g):
    o = X*149.+UP*185.
    a = unit(X+.056*UP)
    b = unit(UP-.056*X)

    def shell(seq, paint):
        g.turned(o, a, seq, paint, 32 if g.near else 14)

    g.plate(o-X*7., Y, UP, X, (41., 24., 17.), 9., 4., SHADE, FIELD)
    shell([(2.,23.), (19.,23.), (26.,21.), (47.,20.), (50.,17.)], GUM)
    shell([(18.,18.), (52.,18.), (64.,15.4), (143.,14.2), (153.,12.),
           (368.,9.6), (387.,9.6)], FIELD)
    for t in (21., 26., 31., 36., 41., 46.):
        rad = 22.8-t*.045
        shell([(t-1.,rad-1.), (t,rad), (t+1.,rad), (t+2.,rad-1.)], AXLE)
    for t, d, radius, paint in [
            (50.,7.,18.2, NUT), (68.,4.,15.9, SHADE), (97.,14.,15.5, MOSS),
            (104.,4.,15.8, SUN), (137.,6.,15.3, CHAIN), (155.,4.,12.4, NUT),
            (192.,45.,15.2, SHADE), (199.,5.,15.6, FIELD), (228.,5.,15.6, FIELD),
            (245.,5.,12.2, AXLE), (307.,5.,11.2, NUT), (329.,9.,11., DAWN),
            (341.,3.,10.9, BONE), (361.,5.,11.2, NUT)]:
        shell([(t-2.,radius-2.), (t,radius), (t+d,radius), (t+d+2.,radius-2.)], paint)
    shell([(373.,10.), (378.,14.), (401.,14.), (405.,12.), (405.,8.), (389.,8.)], CHAIN)
    shell([(401.,14.08), (404.,12.65), (405.14,11.), (405.14,8.)], RIM)
    # Solid dark cap in the display tube.
    g.pin(o+a*391., a, 8.2, .7, COAL, 24)
    if g.near:
        for i in BOTH:
            g.block(o+a*214.+Y*i*15., (15., .88, 1.2), NUT, (a, Y, b))
            for j in range(5):
                g.block(o+a*(381.+j*4.)+Y*i*14., (1.13, .15, 3.), INK, (a, Y, b))
        for j in range(12):
            ang = 2*pi*j/12
            g.pin(o+a*11.+(np.cos(ang)*b+np.sin(ang)*Y)*25., a, 1.5, 2., NUT)


def basket(g):
    for i in BOTH:
        n = Y*i
        g.plate(-X*156.+n*51.+UP*191., n, UP, -X, (52., 20., 29.), 6., 2., MOSS, FIELD, True)
        g.plate(-X*156.+n*51.+UP*211., X, n, UP, (28., 51., 2.), 5., 1., FIELD)
        for j in range(9):
            g.block(-X*185.6+n*(11.+j*10.)+UP*192., (1.2, 2., 13.), AXLE)
        for h in (174., 203.):
            g.hose([(-134., i*108., h), (-186., i*108., h), (-193.,i*102., h),
                    (-193., 0., h)], 1.65, NUT)
        for j in range(5):
            g.hose([(-193.,i*(10.+22.*j),173.),(-193.,i*(10.+22.*j),204.)], 1.23, CHAIN)
        if g.near:
            for j in range(6):
                g.block(-X*153.+n*(12.+j*15.)+UP*214., (21., 3., 1.), AXLE)
            g.handle(-X*175.+n*104.+UP*188.,-X*156.+n*105.+UP*188.,n,4.2)
        loc = -X*104.+n*67.+UP*224.
        g.turned(loc, UP, [(-4.,6.), (4.,6.), (7.,4.), (15.,3.7), (17.,1.)], AXLE, 12)
        # Slight natural set in the flexible antenna.
        h = 91. if i<0 else 57.
        points = [loc+UP*(t*h+15.)-X*11.*t*t for t in np.linspace(0., 1., 9)]
        g.hose(points, np.linspace(.93,.45,len(points)), CHAIN, 6)
        g.pin(points[-1], UP, .87, 1.8, DAWN)


def cheeks(cut, s):
    g = cut.skin
    n, u = Y*s, cut.into
    rng = np.random.default_rng(107+5*cut.sign+s)
    if cut.sign<0:
        loc = -X*67.+UP*188.+n*126.
        g.plate(loc, X, UP, n, (44., 15.8, 2.45), 3.2, .81, MOSS, SHADE)
        # Mirror the writing frame, never the characters themselves.
        stencil(g, loc+n*2.66-X*s*3., X*s, UP, n, 1.21)
        for i in BOTH:
            for j in BOTH:
                g.pin(loc+X*i*39.+UP*j*11.+n*2.5, n, 1.19, .94, NUT)
        scuff(g,loc+n*2.79,X,UP,n,41.,14.,rng)
        for i in range(3):
            g.card(loc+n*2.76+X*s*(18.+4.33*i), X*1.2, UP*9.-X*s*3., DAWN, n)
    else:
        # Two stacked angular skirts cover the sloping cheek.
        loc = X*59.+n*125.+UP*187.
        g.plate(loc, X, UP, n, (37., 15.6, 3.9), 4., 1.1, FIELD, SUN)
        for j in range(6):
            p = loc+X*(j*10.85-27.)+n*4.+UP*2.
            g.plate(p, X, UP, n, (4.6, 9., 2.6), 1.6, .72,
                    SHADE if j in [1, 4] else MOSS, FIELD)
            g.pin(p+UP*5.+n*2.6, n, 1.08, .82, NUT)
        g.card(loc+n*4.1-UP*11., X*24., UP*1.6, DAWN, n)
    for j in range(3):
        a = u*(32.+j*23.)+UP*214.+n*114.
        g.handle(a-u*6., a+u*6., n, 5.4, 1.26, NUT)
        g.block(a+n*.35, (8.3, 2., 1.8), MOSS)


def crown(cut):
    g, front = cut.skin, cut.sign>0
    end = 153. if front else 145.
    cut.course([(149., 91., 108., 21., 32.), (154., 99., 116., 32., 40.),
                (161., 99., 116., 32., 40.)], [CHAIN, INK], NUT, depth=6., top=False)
    cut.course([(158., 98., 112., 31., 23.), (171., 125., end, 46., 51.),
                (201., 125., end, 46., 51.), (209., 120., end-8., 43., 46.),
                (227., 94., end-29., 37., 33.)],
               [SHADE, FIELD, SUN, FIELD], SUN, depth=10.)
    for side in BOTH:
        cheeks(cut, side)
    if front:
        tube(g)
        for s in BOTH:
            n = Y*s
            p = X*74.+n*54.+UP*232.
            g.plate(p, X, n, UP, (26., 18., 6.), 4., 1.3, SHADE, FIELD)
            g.plate(p+UP*10., n, UP, X, (16., 9., 19.), 2., 1.5, MOSS, SUN, True)
            g.block(p+X*19.2+UP*10., (.8, 11.2, 4.8), GLASS)
            g.block(p+X*20.2+UP*12., (.35, 10., .63), MINT)
            g.block(p+X*6.+UP*20., (19., 15., 1.3), FIELD)
            if g.near:
                g.handle(X*47.+n*79.+UP*227., X*86.+n*79.+UP*227., UP, 13., 1.14, CHAIN)
        for j in range(6):
            g.block(X*(41.+9.*j)+UP*228., (2., 23., 1.39), SHADE)
    else:
        basket(g)
        hatch(g, -X*56.-Y*42.+UP*227., True)
        hatch(g, -X*53.+Y*41.+UP*227., False)
