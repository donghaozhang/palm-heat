"""Shared panel tools for the fictional Mantis 07 practice sculpture.

Use car coordinates (+X nose, +Y sidewalk, +Z up), centimetres, linear
albedo followed by roughness and metallic. Only the final packing differs
in scale from the coachwork, to accommodate the whole silhouette.
"""

from math import cos, sin

import numpy as np

from bake import Part, arc_basis, unit

UP = np.array([0., 0., 1.])
X = np.array([1., 0., 0.])
Y = np.array([0., 1., 0.])
BOTH = (-1, 1)

# Faded khaki paint over green primer, blackened hardware, freshly exposed metal.
FIELD = (.246, .253, .145, .54, .27)
SUN = (.354, .342, .211, .52, .28)
SHADE = (.132, .151, .085, .60, .26)
MOSS = (.069, .084, .054, .57, .25)
TEAL = (.021, .264, .217, .43, .29)
INK = (.009, .013, .014, .69, .07)
GUM = (.026, .027, .024, .83, .02)
AXLE = (.048, .053, .050, .46, .72)
CHAIN = (.105, .102, .089, .55, .77)
NUT = (.204, .201, .174, .39, .78)
RIM = (.382, .367, .311, .34, .85)
SHEAR = (.61, .626, .61, .30, .79)
WELD = (.212, .118, .056, .63, .57)
CABLE = (.151, .047, .023, .46, .32)
COPPER = (.524, .237, .094, .33, .76)
DAWN = (.93, .24, .028, .42, .23)
BONE = (.787, .755, .594, .48, .18)
MINT = (.256, .738, .57, .34, .19)
GLASS = (.015, .126, .154, .12, .55)
COAL = (.003, .004, .005, .81, .09)
FIRE = (1., 1., 1., .5, .5)


def tint(paint, strength):
    return (*(np.array(paint[:3]) * strength), *paint[3:])


def sample(p, q, step=2.6):
    p, q = np.asarray(p), np.asarray(q)
    return np.linspace(p, q, 1 + max(1, int(np.ceil(np.linalg.norm(p-q) / step))))


def corners(a, b, cut):
    return np.asarray([[-a+cut, -b], [a-cut, -b], [a, -b+cut], [a, b-cut],
                       [a-cut, b], [-a+cut, b], [-a, b-cut], [-a, -b+cut]])


class Steel(Part):
    def __init__(self, near=True):
        super().__init__()
        self.near = near

    def finish(self):
        packed = Part()
        packed.vertices = [np.vstack(self.vertices).copy()]
        packed.vertices[0][:, :3] *= .5
        packed.indices = self.indices
        return packed.finish()

    def poly(self, ring, paint, out=None):
        """One flat, convex polygon. Facets stay hard along a folded edge."""
        p = np.asarray(ring, float)
        fac = np.cross(p[1]-p[0], p[2]-p[0])
        if np.dot(fac, fac) < .000001:
            return
        n = unit(fac)
        if out is not None and n @ out < 0.:
            n = -n
        idx = np.array([[0, j+1, j] for j in range(1, len(p)-1)])
        if n @ fac < 0.:
            idx = idx[:, ::-1]
        self.vertices.append(np.column_stack((p, np.broadcast_to(n, p.shape),
                                               np.broadcast_to(paint, (len(p), 5)))))
        self.indices[0].append(idx + self.cursor)
        self.cursor += len(p)

    def card(self, centre, u, v, paint, normal):
        o, a, b = map(np.asarray, (centre, u, v))
        self.poly((o-a-b, o+a-b, o+a+b, o-a+b), paint, normal)

    def band(self, left, right, paint, normal):
        self.grid(np.stack([left, right]), paint, normal)

    def block(self, centre, half, paint, axes=(X, Y, UP), skip=()):
        o = np.asarray(centre)
        axes = np.asarray(axes)
        for i in range(3):
            j, k = (i+1)%3, (i+2)%3
            for sign in BOTH:
                if sign*(i+1) in skip:
                    continue
                normal = axes[i] * sign
                self.card(o+normal*half[i], axes[j]*half[j], axes[k]*half[k], paint, normal)

    def plate(self, centre, u, v, n, half, cut, bevel, paint, edge=None, back=False):
        """Clipped corners and two actual edge loops, without a hidden mounting face."""
        a, b, h = half
        u, v, n, o = map(np.asarray, (u, v, n, centre))
        cut = min(cut, a*.9, b*.9)
        d = min(bevel, h, cut*.74) if self.near else 0.

        def ring(ax, by, c, z):
            p = corners(ax, by, c)
            return o + n*z + p[:, :1]*u + p[:, 1:]*v

        r = ring(a, b, cut, -h)
        s = ring(a, b, cut, h-d)
        t = ring(a-d, b-d, cut-d*.55, h)
        for i in range(8):
            out = r[i-1]+r[i]-2*(o-n*h)
            self.poly([r[i-1], r[i], s[i], s[i-1]], paint, out)
            if d:
                self.poly([s[i-1], s[i], t[i], t[i-1]], edge or tint(paint, 1.19), out+n*2)
        self.poly(t, paint, n)
        if back:
            self.poly(r, paint, -n)

    def pin(self, centre, normal, radius=1.35, deep=1.1, paint=NUT, n=6):
        """A hex head. Shade the front and barrel separately."""
        if not self.near and radius < 4.:
            return
        u, v, w = arc_basis(normal)
        p = np.asarray(centre)
        q = np.arange(n+1) * (2*np.pi/n)
        turn = np.cos(q)[:, None]*u + np.sin(q)[:, None]*v
        r = p + radius*turn
        f = r + deep*w
        self.grid([r, f], tint(paint, .72), turn, normals=turn)
        self.poly(f[:-1], paint, w)

    def hose(self, path, radius, paint, n=7):
        p = np.asarray(path, float)
        delta = unit(np.gradient(p, axis=0))
        up = np.eye(3)[np.argmin(np.max(abs(delta), axis=0))]
        self.tube(p, radius, paint, n=n, up=up)

    def handle(self, a, b, normal, reach=5., radius=1.05, paint=AXLE):
        u = unit(np.subtract(b, a))
        v = np.asarray(normal)
        self.hose([a, a+v*(reach-radius), a+v*reach+u*radius,
                   b+v*reach-u*radius, b+v*(reach-radius), b], radius, paint, 6)
        for p in (a, b):
            self.pin(p, normal, radius*1.83, radius*.88, NUT, 8)


def wheel_frame(angle):
    return X*cos(angle) + UP*sin(angle), -X*sin(angle) + UP*cos(angle)
