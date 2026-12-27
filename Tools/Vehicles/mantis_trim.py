"""Small physical fittings and wear locked to the folded panels."""

import numpy as np

from mantis_metal import (
    AXLE, BOTH, BONE, CHAIN, DAWN, FIELD, GUM, INK, MOSS, NUT, RIM, SHADE,
    SUN, UP, WELD, X, Y, unit, tint,
)


def scratches(g, rng, centre, a, b, n, width, height, count, depth=.05):
    # Scratches travel in small parallel groups, broken by patches of primer.
    for i in range(count):
        c = centre + a*width*rng.uniform(-.9, .9) + b*height*rng.uniform(-.9, .9) + n*depth
        u = a + b*rng.uniform(-.52, .38)
        direction = a if i%3 else b
        reach = rng.uniform(.42, min(width,height)*.22)
        paint = CHAIN if i%4 else WELD
        for j in range(1+i%3):
            e = c + direction*rng.uniform(-.42,.42)
            l = u*reach*rng.uniform(.31,1.)
            r = b*rng.uniform(.05,.24)
            g.poly([e-l, e+.18*l-r, e+l*.6, e+.38*l+r*.39], paint, n)
            if j==1:
                g.poly([e-l, e-l*.25-r, e+.21*l-r], RIM, n)


def fender(g, k, side):
    v, n = X*k, Y*side
    across = unit(36.*n-15.*UP)
    normal = unit(15.*n+36.*UP)
    p = n*131.+UP*143.75
    # Shallow stowage lids follow the slope, including the small return
    # at their edges. Only the tail carries the long recovery cable.
    for i, (x, length) in enumerate([(58.,35.), (134.,38.), (211.,35.)]):
        middle = p+v*x
        g.plate(middle, v, across, normal, (length, 12.1, 1.4), 2., .5, MOSS)
        g.plate(middle+normal*1.24, v, across, normal, (length-1.,11.,.91), 2., .32,
                FIELD if i%2 else SHADE, SUN)
        for end in BOTH:
            for edge in BOTH:
                b = middle + v*(length-4.)*end+normal*2.1+across*7.5*edge
                g.pin(b,normal,1.19,.69,NUT)
        if k==1:
            g.handle(middle-v*7.+normal*2.1, middle+v*7.+normal*2.1, normal, 3.6, .96, NUT)
            for j in range(4):
                g.card(middle+normal*2.26+v*(14.+2.1*j),v*.55,across*(5.-.55*j), MOSS, normal)
    if k>0:
        return
    # The two visible runs end in small thimbles, kept well outside
    # the actual break plane.
    t = np.linspace(0.,1.,43)
    for strand in (-1.,1.):
        path = (p+v*(48.+t[:, None]*175.)+across*(strand*2.33+1.7*np.sin(t[:, None]*2.*np.pi))
                +normal*(4.15+.37*np.cos(t[:, None]*4.*np.pi)))
        g.hose(path, 1.43, CHAIN if strand<0 else AXLE, 8)
        g.hose(path+normal*1.28, .26, NUT, 4)
    for end, sign in ((48.,-1.),(223.,1.)):
        c = p + normal*4.28 + v*(end+sign*7.)
        arc = np.linspace(-2.46,2.46,17)
        loop = c + v*sign*8.1*np.cos(arc[:,None])+across*5.6*np.sin(arc[:,None])
        g.hose(loop, 1.44, NUT, 8)
        g.pin(c, normal, 2.88, 3.6, MOSS, 8)
        g.block(p+v*end+normal*4.,(4.5,4.4,2.1),CHAIN,(v,across,normal))
        for j in BOTH:
            g.block(p+v*(end+j*3.)+normal*4.13,(.55,4.6,2.2),NUT,(v,across,normal))
    for x in (81.,153.,183.):
        anchor = p+v*x+normal*3.65
        g.block(anchor,(2.4,8.6,2.62),SHADE,(v,across,normal))
        for j in BOTH:
            g.pin(anchor+normal*2.55+across*6.7*j,normal,1.2,.67,NUT)


def livery(cut):
    g = cut.skin
    if not g.near:
        return
    k, u = cut.sign, cut.into
    rng = np.random.default_rng(558+k)
    for side in BOTH:
        n = side*Y
        fender(g,k,side)
        for j, (x, z, y) in enumerate([(30.,104.,166.),(86.,104.,166.),
                                         (147.,101.,165.5),(208.,101.,165.5),(266.,110.,162.4)]):
            scratches(g,rng,u*x+UP*z+n*(y+.24),u,UP,n,21.,16.,29)
            # Dust washes down from seams and lower row fasteners.
            if j in (1,2,3):
                for i in range(17):
                    c = u*(x+rng.uniform(-24.,24.))+n*(y+.18)+UP*127.
                    d = UP*rng.uniform(2.,16.)
                    g.poly([c, c+u*.24, c-d], tint(SHADE,.79), n)
        # Access strip on the turret's raked top shoulder.
        across = unit(26.*n-18.*UP)
        norm = unit(n*18.+UP*26.)
        for xx in (37., 69.):
            p = u*xx+n*104.+UP*(227.-180./26.)
            g.plate(p,u,across,norm,(14.5,5.1,.51),1.11,.29,SHADE)
            g.card(p+norm*.68,u*12.,across*3.6,FIELD,norm)
            for j in BOTH:
                g.pin(p+u*j*11.+norm*.74,norm,.92,.6,NUT)
        if k>0:
            p = X*192.+n*76.+UP*150.
            g.plate(p,X,n,UP,(28.,24.,.96),3.,.47,MOSS)
            g.plate(p+UP*.84,X,n,UP,(26.,22.,.83),2.3,.43,SHADE,FIELD)
            for j in range(8):
                g.block(p+UP*2.+X*(5.1*j-18.),(1.27,17.,.9),AXLE)
            g.card(p+UP*2.+n*19.,X*18.,n*.96,DAWN,UP)
            for x in (116.,133.,150.):
                g.pin(X*x+n*107.+UP*150., UP,1.76,1.,RIM)
    if k>0:
        n = unit(UP*2.+X)
        v = unit(UP-2.*X)
        o = X*290.+UP*142.5
        for s in BOTH:
            a = s*Y
            g.plate(o+a*55.,a,v,n,(28.,13.,1.2),2.,.5,SHADE,SUN)
            g.card(o+a*55.+n*1.26,a*23.,v*10.,MOSS,n)
            for x in (-1,1):
                for y in (-1,1):
                    g.pin(o+a*(55.+x*21.)+v*y*8.+n*1.25,n,1.4,1.3,NUT)
            # Broken chevron across the centre of the nose.
            for stripe, col in [(-4., BONE),(4., DAWN)]:
                g.card(o+a*11.+v*stripe+n*.24, a*9.+v*4., v*2.41, col, n)
        scratches(g,rng,o,Y,v,n,22.,11.,17,.36)
    # Sand-blasted hatch edges and lock bolts along the roof flange.
    for y in (-84.,-72.,-58.,-42.,-26.,-10.,11.,27.,43.,59.,75.,85.):
        g.pin(u*15.+UP*227.+Y*y,UP,.95,.57,CHAIN)
    scratches(g,rng,u*22.+UP*227.,Y,u,UP,72.,8.,36,.08)
