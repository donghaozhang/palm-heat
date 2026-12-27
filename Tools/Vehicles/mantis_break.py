"""One common fracture surface, hand-directed at the large scale.

Every crossing of a panel with the cut is sampled on *both* halves. Only
the fresh layer is hidden before contact. The open channel itself is empty
space between the actual skirt, deck, turret and the severed track links.
"""

import numpy as np

from mantis_metal import (
    AXLE, BOTH, CABLE, CHAIN, COAL, COPPER, FIRE, GUM, INK, NUT,
    RIM, SHADE, SHEAR, UP, WELD, X, Y, Steel, sample, tint, unit,
)

# A changing direction at the ring gear reads much better at street
# distance than uncorrelated noise. The toothed lip adds two finer scales.
WAY = np.array([
    (0, 0), (9, 1), (18, -3), (38, 3), (53, -2), (68, 2),
    (76, 6), (83, 2), (87, 4), (92, -2), (97, -1), (103, -6.5),
    (107, -3.5), (116, 5.6), (119, 4.3), (124, 7.6), (129, .8),
    (136, 2.9), (144, -5.5), (151, -4.8), (158, .5), (165, 4.2),
    (174, -.8), (179, 2.5), (187, 6.), (196, -3.7), (199, -2.1),
    (206, -7.1), (213, -.6), (221, 2.3), (224, -.1), (231, 4.),
])


def tooth(y, z):
    w = np.asarray(y, float)
    h = np.asarray(z, float)
    return (np.interp(h, WAY[:, 0], WAY[:, 1])
            + 2.55*np.sin(w*.107+h*.013) + 1.15*np.sin(.338*w+.794*h)
            + .82*np.cos(.781*w-.456*h) + .51*np.cos(2.517*w+1.425*h))


def matching(path):
    c = np.asarray(path, float).copy()
    c[:, 0] = tooth(c[:, 1], c[:, 2])
    return c


class Break:
    def __init__(self, sign, near=True):
        self.sign = sign
        self.into = X*sign
        self.skin = Steel(near)
        self.track = Steel(near)
        self.open = Steel(near)
        self.lines = [Steel() for _ in range(6)]
        self.random = np.random.default_rng(307+sign)
        self.mates = []

    def trace(self, part, start, stop, end, normal, paint, depth,
              *, lit=True, branch=True, pitch=2.2):
        """Draw a strip from a matched edge into the unbroken portion.
        The last column may itself be on a chamfer or a sloping end.
        """
        n = unit(np.asarray(normal, float))
        path = sample(start, stop, pitch if part.near else 12.)
        lip = matching(path)
        far = path.copy()
        far[:, 0] = self.sign*np.linspace(*np.broadcast_to(end, (2,)), len(path))
        part.band(lip, far, paint, n)
        self.mates.append(lip)
        if not part.near:
            return lip
        self.fray(lip, n, depth, lit, branch)
        return lip

    def fray(self, lip, n, depth, lit, branch):
        """Dark scorched primer, a bright peeled lip, a layered cross
        section and an uneven return into a recessed interior wall.
        """
        g, v, rng = self.open, self.into, self.random
        count = len(lip)
        d = np.arange(count)
        b = rng.uniform(.17, 1., (count, 1))
        wave = np.maximum(0., np.sin(d*1.79+lip[:, 2]*.385))[:, None]**3
        curl = wave*rng.uniform(.3, 2.8, (count, 1))
        face = lip + n*.16
        scored = face + v*(2.1+2.4*b+1.9*wave)
        burn = face + v*(1.+.98*b)
        peel = face + v*(.34+.66*b) + n*(.22+.4*curl)
        torn = face - v*(.35+curl) + n*(.52+.86*curl)
        # The oxide zone tapers to a dusting, with occasional folded
        # splinters where the face has peeled further back than the core.
        wide = scored+v*(.23+1.79*wave+.31*b)
        soot = np.broadcast_to(tint(WELD, .43), (count, 5)).copy()
        soot[:, :3] *= rng.uniform(.41, 1.41, (count, 1))
        g.band(wide, scored, soot, n)
        g.band(scored, burn, tint(AXLE, .52), n)
        for j in range(2, count-1, 5):
            p = lip[j]+n*.68
            u = unit(lip[j+1]-lip[j-1])
            r = p + v*rng.uniform(.8, 2.4)
            t = p - v*rng.uniform(1.4, 3.3) + n*rng.uniform(.2, 2.3)
            g.poly([r+u*.52, r-u*1.4, t], RIM, n)
            g.poly([r+u*.52, t, r-n*2.], CHAIN, -v)
            g.poly([r-u*1.4, r-n*2., t], WELD, -v)
        g.band(burn, peel, AXLE, n)
        g.band(peel, torn, RIM, n-v*.45)

        def rim(f, nick=0.):
            return lip-n*(depth*f) + v*(nick + rng.uniform(-.62, .62, (count, 1)))

        stages = [torn, rim(.16), rim(.25, .35), rim(.42, .95), rim(.51, .67),
                  rim(.81, 1.38), rim(1., 2.3)]
        for i, colour in enumerate((SHEAR, CHAIN, RIM, WELD, NUT, AXLE)):
            scale = rng.uniform(.34, 1.22, (count, 1))
            p = np.broadcast_to(colour, (count, 5)).copy()
            p[:, :3] *= scale
            g.band(stages[i], stages[i+1], p, -v)
        inside = lip-n*depth
        inside[:, 0] = 28.*self.sign
        g.band(stages[-1], inside, INK, -n)
        if not lit:
            return

        # These overlays cool off individually. Contact travels from
        # just below the top of a skirt panel to the shoes and the roof.
        zones = np.searchsorted([69., 100., 135., 160., 199.], .5*(lip[:-1, 2]+lip[1:, 2]))
        glow = face + n*(.85+.78*curl)
        for i in np.unique(zones):
            loc = np.where(zones==i)[0]
            sl = slice(loc[0], loc[-1]+2)
            self.lines[i].band((glow-v*(.12+curl))[sl], (glow+v*(.30+b*1.43))[sl], FIRE, n)
            self.lines[i].band((torn-v*.28)[sl], (stages[1]-v*.38)[sl], FIRE, -v)

        if not branch or count < 7:
            return
        # Fine tears have a wider soot bed and a branch that peters out.
        for j in range(4, count-2, 13):
            length = rng.uniform(10., 24.)
            t = np.array([0., .21, .29, .45, .48, .62, .66, .81, .84, .95, 1.])
            across = unit(lip[j+1]-lip[j-1])
            across = unit(across-v*(across@v))
            bend = rng.uniform(-1.3, 1.3, len(t)) + rng.uniform(-4.5, 4.5)*t
            bend[0] = 0.
            path = face[j]+v*(1.3+t[:, None]*length)+across*bend[:, None]+n*.23
            base = path-across*((1.-t[:, None])*.83)
            g.band(base, path+across*((1.-t[:, None])*.46), COAL, n)
            hot = self.lines[zones[j]]
            hot.band(path+n*.15, path+n*.15-across*((1.-t[:, None])*.37), FIRE, n)
            tip = path[3] + v*3.4 + across*3.2
            g.poly([path[3]-v*.38, path[3]+v*.38, tip], AXLE, n)

    def course(self, profile, paint, bevel, depth=10., top=True, bottom=False, branch=True):
        """Ring loft of a folded panel. A station is Z, half beam, distance
        to the end, corner run, corner inset. The terminal slope can differ
        between the two halves without moving a single matched vertex.
        """
        p = self.skin
        v = self.into
        for j, (lo, hi) in enumerate(zip(profile, profile[1:])):
            z, w, end, cut, inset = lo
            h, a, tip, trim, away = hi
            colour = paint[j] if isinstance(paint, list) else paint
            for s in BOTH:
                out = s*Y
                normal = unit(out*(h-z)+UP*(w-a))
                self.trace(p, [0, w*s, z], [0, a*s, h], (end-cut, tip-trim),
                           normal, colour, depth, branch=branch)
                p.poly([v*(end-cut)+out*w+UP*z, v*end+out*(w-inset)+UP*z,
                        v*tip+out*(a-away)+UP*h, v*(tip-trim)+out*a+UP*h], bevel, v+out)
            p.poly([v*end+Y*(w-inset)+UP*z, v*end-Y*(w-inset)+UP*z,
                    v*tip-Y*(a-away)+UP*h, v*tip+Y*(a-away)+UP*h], colour, v)

        for use, i, sign in ((top, -1, 1), (bottom, 0, -1)):
            if not use:
                continue
            z, w, end, cut, inset = profile[i]
            self.trace(p, [0, -w, z], [0, w, z], end-cut, UP*sign, bevel if sign>0 else INK,
                       min(depth, 8.), lit=sign>0, branch=False, pitch=3.8)
            p.poly([v*(end-cut)-w*Y+z*UP, v*end-(w-inset)*Y+z*UP,
                    v*end+(w-inset)*Y+z*UP, v*(end-cut)+w*Y+z*UP], bevel, sign*UP)

    def insides(self):
        """Deep negative space between exposed ribs, conduits and a broken loom."""
        g, v = self.open, self.into
        for h, w, half in ((77., 99., 39.), (119., 132., 15.), (188., 89., 32.)):
            g.card(v*26.+UP*h, Y*w, UP*half, COAL, -v)
            for y in np.arange(-w+4., w, 29.):
                g.block(v*21.+UP*h+Y*y, (5., 1.3, half), tint(CHAIN, .64))
                g.block(v*15.+UP*h+Y*y, (1., 3., half), AXLE)
                for a in BOTH:
                    g.pin(v*14.+UP*(h+a*(half-5.))+Y*y, -v, 1.45, 1.5, RIM)
            g.block(v*18.+UP*(h-half+5.), (5., w, 1.6), NUT)
        for side in BOTH:
            n = Y*side
            # The ribs are set back from torn exterior folds. Severed hoses
            # have a brass ferrule, a black bore and separate exposed wires.
            for y, z, radius in [(135, 125, 3.3), (92, 182, 4.), (81, 208, 2.4),
                                 (98, 88, 4.8), (67, 57, 3.)]:
                p = n*y+UP*z
                g.turned(p, -v, [(-28, radius*1.46), (-15, radius*1.46),
                         (-12, radius*1.19), (-8, radius), (-4, radius)], CHAIN, 12)
                g.turned(p, -v, [(-9, radius*1.24), (-6, radius*1.24),
                         (-5, radius*.64), (-15, radius*.54)], COPPER, 16)
                g.pin(p+v*12., -v, radius*.78, 1., INK, 8)
                g.hose([p+v*6., p+v*2.+n*1.1, p-v*4.+n*2.-UP*1.6,
                        p-v*6.+n*3.9-UP*5.1], radius*.44, GUM)
            for i in range(4):
                p = n*(90.+i*1.6)+UP*(169.-i*2.2)
                a = p-v*(2.+i)+n*(9.+i)+UP*(-8.-i*1.4)
                g.hose([p+v*24., p+v*11., p+v*5.+n*6., a], .83, CABLE if i%2 else INK, 6)
                for j in BOTH:
                    g.hose([a, a-v*1.4+n*j*.55, a-v*2.6+n*j-UP*2.], .23, COPPER, 5)
            for z in (84., 106., 126.):
                g.plate(v*12.+n*146.+UP*z, n, UP, -v, (6.1, 9.3, 2.), 2., .5, SHADE)
                g.pin(v*10.+n*146.+UP*z, -v, 2.15, 2., NUT)
