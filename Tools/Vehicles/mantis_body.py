"""Mantis hull, layered side skirts, fenders, access lids and end fittings."""

import numpy as np

from mantis_metal import (
    AXLE, BONE, BOTH, CHAIN, COAL, DAWN, FIELD, GLASS, GUM, INK,
    MINT, MOSS, NUT, RIM, SHADE, SUN, UP, WELD, X, Y, tint, unit,
)


def scuff(g, o, u, v, n, width, height, rng):
    """Scalloped chipped paint and a few secondary scratches near exposed corners."""
    if not g.near:
        return
    for k in range(24):
        side = rng.choice(BOTH)
        long = k % 3 != 1
        along, across, limit, distance = (u, v, width, height) if long else (v, u, height, width)
        c = o + along*rng.uniform(-limit*.82, limit*.82) + side*across*(distance-rng.exponential(1.77))
        d = along*rng.uniform(.4, 2.6)
        b = side*across*rng.uniform(.10, .57)
        g.poly([c-d, c+d, c+.38*d+b, c-.57*d+.48*b], AXLE if k%4 else WELD, n)
        if k%3==0:
            a = c+n*.065
            g.poly([a-d, a+.79*d, a+.38*d-b*.34], RIM, n)


def side_skirt(cut, side):
    g, k, u = cut.skin, cut.sign, cut.into
    n = side*Y
    rng = np.random.default_rng(1975+18*k+side)
    # The middle panel is one continuous plate before the hit. Both
    # skirt rails and the heavy rubber bottom lip have their own torn ends.
    for z, h, y, a, length, c, depth in [
            (64., 76., 161., 162., 55., GUM, 4.),
            (76., 79., 162., 166., 55., NUT, 8.),
            (79., 129., 166., 166., 55., FIELD, 11.),
            (129., 135., 166., 159., 55., SUN, 8.),
            (135., 138., 159., 159., 55., SHADE, 7.)]:
        normal = unit(n*(h-z)+UP*(y-a))
        cut.trace(g, [0., side*y, z], [0., side*a, h], length, normal,
                  c, depth, pitch=1.46)
    cut.trace(g, [0., side*159., 138.], [0., side*133., 138.], 55.,
              UP, FIELD, 5., pitch=1.89)
    cut.trace(g, [0., side*161., 64.], [0., side*151., 64.], 55.,
              -UP, INK, 3., lit=False)
    g.card(u*55.+n*160.+UP*104., n*6., UP*30., AXLE, u)
    g.card(u*27.5+n*153.3+UP*105., u*27.5, UP*29., CHAIN, -n)
    g.block(u*154.+n*154.+UP*107., (142., 4.35, 28.), AXLE)
    for z in (88., 121.):
        for x in (22., 48.):
            g.pin(u*x+n*166.+UP*z, n, 1.95, 1.4, CHAIN)
            g.pin(u*x+n*167.4+UP*z, n, 1.02, .8, RIM)
    scuff(g, u*29.+n*166.09+UP*104., u, UP, n, 22.5, 21., rng)
    # Solid signal bars frame the impact without painting over the fracture.
    for dx, w, colour in ((33., 3., DAWN), (41., 1.1, BONE)):
        o = u*dx+n*166.19+UP*104.
        g.card(o, u*w, UP*24.-u*5., colour, n)
    for j in range(4):
        a, b = [(56.3, 116.), (117.6, 177.), (178.6, 237.4), (239., 293.)][j]
        mid, w = .5*(a+b), .5*(b-a)
        z0 = (73., 68., 69., 85.)[j]
        if k < 0 and j == 3:
            z0 = 78.
        top, y = 134.5, (166., 165.5, 165.5, 162.4)[j]
        h = .5*(top-z0)
        o = u*mid+n*(y-5.5)+UP*(top-h)
        paint = (tint(FIELD, .90), FIELD, SHADE, FIELD)[j]
        g.plate(o, u, UP, n, (w, h, 5.5), 3.5 if j<3 else 9., 1.46, paint, SUN, back=True)
        front = o+n*5.61
        # Fragmented low-contrast paint fields sit under the fasteners.
        if j in (0, 2, 3):
            region = [(-.9, .2), (-.46, .01), (-.25, .24), (.30, .26),
                      (.51, .53), (.68, .90), (-.8, .90)]
            if j==3:
                region = [(x*.78, .8*y) for x,y in region]
            q = [front+u*(x*w)+UP*(y*h) for x,y in region]
            for i in range(1, len(q)-1):
                g.poly([q[0], q[i], q[i+1]], SHADE if j!=2 else MOSS, n)
        if j != 3:
            g.block(u*mid+n*158.+UP*(z0-3.2), (w-.7, 2.9, 5.1), GUM)
            g.block(u*mid+n*160.7+UP*(z0-2.2), (w-1., .75, .89), CHAIN)
        if not g.near:
            continue
        scuff(g,front+n*.19,u,UP,n,w-2.7,h-3.,rng)
        for dx in BOTH:
            for dz in BOTH:
                p = front+u*(w-6.)*dx+UP*(h-6.5)*dz
                g.pin(p, n, 2.16, 1.1, MOSS, 8)
                g.pin(p+n*1.1, n, 1.4, .75, NUT)
        if j==1 or j==2:
            g.handle(front-u*7.+UP*9., front+u*7.+UP*9., n, 3., .88, RIM)
            for i in range(3):
                g.card(front+n*.21-UP*(6.+i*2.8), u*(8.-i*2.), UP*.38, BONE, n)
        # Top hinge, lug and dirt collection above the skirt.
        for dx in BOTH:
            loc = u*(mid+dx*16.)+n*152.+UP*135.
            g.plate(loc, u, n, UP, (6., 7., 2.1), 1.8, .7, SHADE)
            g.turned(loc-u*4.8+UP*2., u, [(-.1, 2.25), (10., 2.25)], CHAIN, 9)
            g.pin(loc+u*5.2+UP*2., u, 1.81, .6, NUT)
    if g.near:
        for x in (51., 91., 141., 201., 252.):
            g.plate(u*x+n*144.+UP*137., u, n, UP, (14., 6.5, 1.3), 2.1, .61, SHADE)
            g.pin(u*x+n*144.+UP*138.3, UP, 1.82, 1., RIM)


def stern(g):
    g.plate(-X*302.+UP*107., Y, UP, -X, (113., 28., 6.9), 5., 2., SHADE)
    for s in BOTH:
        n = s*Y
        aft = -X*309.+n*53.+UP*110.
        g.plate(aft, Y, UP, -X, (45., 18., 1.), 2., .5, INK)
        for i in range(7 if g.near else 4):
            g.block(aft+UP*((i-3)*4.6)-X*2., (2.1, 42., .9), CHAIN)
        # Stacked insulated exhaust surrounds and a hollow dark return.
        a = -X*299.+n*125.+UP*106.
        g.turned(a, -X, [(0., 13.), (16., 13.), (18., 12.), (18., 9.), (6., 9.)], NUT, 18)
        g.pin(a-X*6., -X, 9.2, .3, INK, 14)
        g.block(-X*299.+n*139.+UP*84., (3.8, 18., 14.), GUM)
        g.block(-X*303.+n*139.+UP*85., (1., 10., 3.), (.41,.02,.005,.27,.28))
        if g.near:
            g.handle(-X*306.+n*65.+UP*83., -X*306.+n*84.+UP*83., -X, 12., 2.4, NUT)
            for h in (84., 131.):
                for j in range(8):
                    g.pin(-X*308.8+n*(17.+j*11.)+UP*h, -X, 1.6, 1.4, NUT)

        deck = -X*231.+n*53.+UP*150.6
        g.plate(deck, X, Y, UP, (42., 46., 2.), 5., 1., SHADE, NUT)
        g.plate(deck+UP*2., X, Y, UP, (39., 43., 1.), 4., .5, INK)
        if g.near:
            rotor = deck+UP*3.1
            g.turned(rotor, UP, [(0.,33.), (2.,33.), (2.,30.7), (0.,30.7)], NUT, 32)
            for j in range(13):
                d = np.pi*j/6.5
                a = X*np.cos(d)+Y*np.sin(d)
                b = -X*np.sin(d)+Y*np.cos(d)
                g.card(rotor+UP*.41+a*17., a*11., b*3.1+UP*.71, AXLE, UP)
            g.pin(rotor, UP, 7., 1.8, NUT, 12)
        for j in range(15 if g.near else 7):
            i = j-7 if g.near else (j-3)*2
            g.block(deck+X*(i*4.99)+UP*6.2, (.74, 41., .86), MOSS)


def prow(g):
    for s in BOTH:
        n = s*Y
        p = X*301.+n*121.+UP*126.
        g.plate(p, n, UP, X, (22., 9., 5.4), 3., 1., SHADE, FIELD, True)
        for i in BOTH:
            c = p+n*(i*8.4)
            g.turned(c, X, [(4., 6.8), (7., 6.8), (8., 5.6), (7., 4.8)], CHAIN, 12)
            g.pin(c+X*6., X, 5., 1.4, GLASS if i==1 else MINT, 12)
        if g.near:
            for j in range(7):
                p1 = p+n*(j-3)*5.5
                g.hose([p1+X*4.-UP*7.3, p1+X*12.-UP*6.4, p1+X*12.+UP*6.4,
                        p1+X*4.+UP*7.5], .69, NUT, 6)
        g.handle(X*291.+n*53.+UP*89., X*291.+n*72.+UP*89., X, 17., 3.6, CHAIN)
        g.plate(X*265.+n*68.+UP*148., X, n, UP, (23., 25., 2.9), 6., 1., SHADE)
        if g.near:
            for i in range(5):
                g.block(X*(247.+8.*i)+n*68.+UP*151.3, (1.57, 21., .88), MOSS)
            for i in range(6):
                g.pin(X*317.5+n*(10.+i*14.)+UP*119., X, 1.9, 1., NUT)
    g.plate(X*201.+UP*151., X, Y, UP, (35., 42., 4.2), 8., 1.3, FIELD)
    g.plate(X*209.+UP*155., X, Y, UP, (11., 29., 3.), 2., .9, MOSS)
    for i in (-1, 0, 1):
        g.block(X*219.7+UP*156.+Y*(14.*i), (1., 6., 1.75), GLASS)


def hull(cut):
    fore = cut.sign==1
    g = cut.skin
    cut.course([(34., 87., 231., 25., 21.), (53., 101., 266., 23., 19.),
                (89., 103., 296., 28., 21.)], AXLE, MOSS, bottom=True, top=False)
    cut.course([(85., 109., 288., 23., 15.), (99., 143., 313. if fore else 302., 18., 27.),
                (120., 152., 318. if fore else 303., 28., 37.),
                (135., 152., 305. if fore else 301., 26., 33.),
                (150., 116., 275. if fore else 283., 22., 29.)],
               [SHADE, FIELD, SHADE, FIELD], FIELD, depth=11.)
    for s in BOTH:
        side_skirt(cut, s)
    (prow if fore else stern)(g)
