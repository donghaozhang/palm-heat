"""Vehicle-scale hardware. Fittings are generated per side, not scaled from a mirrored mesh."""

import numpy as np
from bake import (
    AMBER,
    ALLOY,
    BOWL,
    BLOOD,
    CARBON,
    CHROME,
    DEEP,
    EDGE,
    IVORY,
    LIGHT,
    MIRROR,
    RED,
    SATIN,
    SEAL,
    TAIL,
    arc_basis,
    curve,
    mix,
    oval,
    sample_path,
    smooth,
    unit,
    vec,
)


def flanks(car):
    return [(-1, car.left, car.views["left"]), (1, car.right, car.views["right"])]


def panel(part, view, outline, colour, lift=0.42, depth=None, steps=6, slot=0, inner=0.002):
    """A formed skin between two contours. Coordinates on the projected datum."""
    outline = np.asarray(outline)
    mid = outline[:-1].mean(0)
    uv = mid + (outline - mid) * np.linspace(inner, 1.0, steps + 1)[:, None, None]
    xyz = place(view, uv, lift, depth)
    part.grid(xyz, colour, view.normal, slot)
    return xyz[-1]


def place(view, uv, lift, depth):
    if depth is None:
        return view.skin(uv, lift)
    u, v = uv[..., 0], uv[..., 1]
    return view.xyz(u, v, depth(u, v) + lift)


def pipe(part, view, uv, colour, lift, diameter, depth=None, slot=0, sides=7):
    xyz = place(view, np.array(uv), lift, depth)
    part.tube(xyz, diameter / 2, colour, n=sides, up=view.normal, slot=slot)


def strip(part, view, knots, colour, width, lift=0.4, depth=None, pitch=1.75, slot=0):
    uv = sample_path(knots, pitch)
    delta = unit(np.gradient(uv, axis=0))
    normal = vec(-delta[:, 1], delta[:, 0])
    s = np.array([-0.5, -0.41, 0.41, 0.5])
    ends = np.minimum(1.0, 0.38 + np.minimum(np.arange(len(uv)), np.arange(len(uv))[::-1]))
    shape = uv[:, None] + (width * ends)[:, None, None] * normal[:, None] * s[None, :, None]
    pts = place(view, shape, lift + np.array([-0.13, 0, 0, -0.13]), depth)
    part.grid(pts, colour, view.normal, slot)


def vent(part, view, knots, depth=None, trim=SATIN, width=0.6, lift=0.7, steps=6, pitch=1.6):
    outline = sample_path(knots, pitch, True)
    panel(part, view, outline, DEEP, lift, depth, steps)
    pipe(part, view, outline, trim, lift + 0.1, width, depth)
    return outline


def rim_cell(
    car, centre, axis, radius, accent=CHROME, ratio=1.0, power=1.0, red=False, live=True, n=24, moving=False
):
    """Stack real lens seats, an inner bowl, a domed optic and a fine light guide."""
    body = car.moving if moving else car.body

    def ring(profile, col, lamp=False):
        part = car.lamps if lamp else body
        part.turned(centre, axis, np.array(profile) * radius, col, n, ratio, power, int(lamp and red))

    ring([(-0.75, 1.06), (-0.04, 1.06), (0.08, 1.01), (0.11, 0.94), (0.04, 0.84)], SEAL)
    ring([(0.065, 0.98), (0.127, 0.94), (0.13, 0.87), (0.02, 0.80)], accent)
    ring([(0.09, 0.855), (0.015, 0.72), (-0.02, 0.54), (-0.03, 0.01)], BLOOD if red else BOWL)
    ring([(0.04, 0.82), (0.08, 0.80), (0.085, 0.70), (0.045, 0.67)], RED if red else ALLOY)
    if live:
        ring([(0.106, 0.796), (0.108, 0.714)], TAIL if red else LIGHT, True)
    ring(
        [(0.0, 0.64), (0.051, 0.57), (0.106, 0.41), (0.13, 0.24), (0.137, 0.001)],
        RED if red else (0.068, 0.102, 0.145, 0.071, 0.67),
    )
    ring([(0.12, 0.33), (0.125, 0.305)], BLOOD if red else EDGE)
    if not red:
        ring([(0.13, 0.255), (0.16, 0.147), (0.165, 0.002)], MIRROR)
        if live:
            ring([(0.17, 0.224), (0.18, 0.002)], LIGHT, True)


def tailpipe(part, centre, axis, size, ratio=1.0, hot=False):
    def face(profile, col):
        part.turned(centre, axis, np.array(profile) * size, col, 32, ratio)

    face([(-2.8, 0.91), (-0.45, 1.0), (-0.12, 1.0)], (0.071, 0.078, 0.095, 0.36, 0.78))
    face([(-0.16, 1.0), (0.05, 0.99), (0.09, 0.97), (0.09, 0.91), (0.055, 0.895)], CHROME)
    face([(0.055, 0.895), (-0.09, 0.88), (-0.22, 0.875)], (0.16, 0.137, 0.27, 0.35, 0.9) if hot else SATIN)
    face([(-0.215, 0.875), (-0.6, 0.86), (-0.64, 0.001)], DEEP)
    face([(-0.055, 0.798), (-0.02, 0.775), (-0.04, 0.751)], EDGE)


def bridge(part, stations, colour, up=(0.0, 0.0, 1.0), n=14, power=0.68):
    """Tapered stalk between mounting pads. Stations: x y z and two radii."""
    a = np.array(stations)
    p = a[:, :3]
    axis = unit(np.gradient(p, axis=0))
    u = unit(np.cross(up, axis))
    v = np.cross(axis, u)
    shape = oval(n, power)
    q = (
        a[:, None, 3:4] * shape[None, :, 0:1] * u[:, None]
        + a[:, None, 4:5] * shape[None, :, 1:2] * v[:, None]
    )
    ring = p[:, None] + q
    part.grid(ring, colour, q)
    part.cap(ring[0], colour, -axis[0])
    part.cap(ring[-1], colour, axis[-1])


def mirrors(car, spec, paint):
    """Rearward-facing, slightly inboard-aimed glass and a separate black gasket.
    The feet, arms and pods all live on the actual opening door.
    """
    x, base, z, ex, ey, ez, half, h, travel, power = spec
    for d, door, view in flanks(car):
        mount = np.array([x, d * base, z], float)
        head = np.array([ex, d * ey, ez], float)
        end = head + np.array([2.4, -d * half * 0.54, -h * 0.54])
        for col, stations in [
            (SEAL, [(0, 4.3, 2.7), (0.12, 4.22, 2.4), (0.21, 2.82, 1.65)]),
            (
                CARBON,
                [
                    (0.14, 3.05, 1.78),
                    (0.34, 2.32, 1.23),
                    (0.69, 2.12, 0.99),
                    (0.92, 2.3, 1.27),
                    (1.1, 2.9, 1.54),
                ],
            ),
        ]:
            path = []
            for t, w, r in stations:
                p = mix(mount, end, t)
                p[2] -= np.sin(t * np.pi) * 1.75
                path.append([*p, w, r])
            bridge(door, path, col)
        u, v, n = arc_basis([-1.0, -0.18 * d, 0.015])
        # Lens local horizontal always grows outward on each side.
        u *= -d
        shape = oval(32, power)

        def loop(t, scale):
            a, b = shape.T
            return (
                head
                + travel * t * n
                + (half * scale * a)[:, None] * u
                + (h * scale * (b + 0.115 * a - 0.12 * a * a))[:, None] * v
                - (travel * 0.155 * a * a)[:, None] * n
            )

        def layer(profile, col):
            rings = np.stack([loop(t, k) for t, k in profile])
            ray = rings - head
            door.grid(rings, col, ray)
            return rings

        hood = layer(
            [
                (-0.75, 0.012),
                (-0.73, 0.22),
                (-0.58, 0.59),
                (-0.32, 0.884),
                (-0.12, 1.0),
                (0.05, 1.03),
                (0.16, 1.02),
            ],
            paint,
        )
        door.cap(hood[0], paint, -n)
        layer([(0.153, 1.027), (0.23, 1.011), (0.298, 0.963), (0.31, 0.88), (0.24, 0.84)], SEAL)
        layer([(0.26, 0.87), (0.27, 0.812), (0.284, 0.56), (0.302, 0.23), (0.304, 0.001)], MIRROR)
        # A subtle ridge along the lower edge and a small repeater on the outer half.
        door.tube(loop(0.092, 1.035), 0.134, SATIN, n=6, up=n)
        door.tube(loop(-0.197, 0.978)[-8:-1], 0.265, IVORY if power > 0.52 else AMBER, n=8, up=n)


def handles(car, x, z, half, colour, slant=0.0):
    for d, door, view in flanks(car):
        a, b = oval(28, 0.68).T
        outline = vec(x + half * a, z + 1.65 * b + slant * a)
        panel(door, view, outline, DEEP, 0.55, steps=5)
        pipe(door, view, outline, SEAL, 0.49, 0.5)
        strip(
            door,
            view,
            [
                (x - half * 0.89, z - slant * 0.89 + 0.45),
                (x, z + 0.43),
                (x + half * 0.86, z + slant * 0.86 + 0.45),
            ],
            colour,
            1.34,
            1.08,
            pitch=0.93,
        )
        strip(
            door,
            view,
            [
                (x - half * 0.75, z - slant * 0.75 + 0.9),
                (x, z + 0.88),
                (x + half * 0.78, z + slant * 0.78 + 0.9),
            ],
            EDGE,
            0.27,
            1.21,
            pitch=1.1,
        )


def sill(car, points, pin, deep=3.4):
    """Distinct rolled edge, rubber reveal and dark underside. Cross sections
    are x, outside width, top height; the leading/trailing corners draw in."""
    foot = curve(points, 5)
    for d, _, _ in flanks(car):
        lip = vec(foot[:, 0], d * foot[:, 1], foot[:, 2])
        sweep = np.array(
            [
                [-8.0, 2.8],
                [-3.4, 1.85],
                [-0.19, 0.1],
                [0.0, -0.22],
                [-0.22, -deep * 0.67],
                [-0.63, -deep * 0.88],
                [-3.0, -deep],
                [-15.0, -deep],
            ]
        )
        sections = lip[:, None] + vec(0.0, d * sweep[:, 0], sweep[:, 1])
        outside = sections - (lip + np.array([0, -d * 5, -1.5]))[:, None]
        car.body.grid(sections, CARBON, outside)
        car.body.tube(lip, 0.265, pin, 7, up=(0.0, 0.0, 1.0))


def glass(car, knots, bounds, width=1.38, fixed=False):
    """Moulded window surround. The metal can slope away steeply from the
    aperture, so follow the glass inner shoulder, not the wing in front."""
    for d, door, view in flanks(car):
        for seq in knots:
            uv = sample_path(seq, 1.9)
            h = view.at(*uv.T, lo=bounds[0], hi=bounds[1])
            ok = h > bounds[0]
            if ok.sum() < 3:
                continue
            h = np.interp(np.arange(len(h)), np.flatnonzero(ok), h[ok])
            h = np.convolve(np.pad(h, 1, mode="edge"), [0.18, 0.64, 0.18], mode="valid")
            line = view.xyz(*uv.T, h + 0.33)
            part = car.body if fixed else door
            part.tube(line, width * 0.5, SEAL, 8, up=view.normal)
            part.tube(line + view.normal * (width * 0.47), 0.132, EDGE, 6, up=view.normal)


def louvres(part, view, points, pitch, number, width, depth=None, lift=1.1, ink=SATIN):
    for j in range(number):
        line = np.array(points) + j * np.array(pitch)
        strip(part, view, line, ink, width, lift, depth)
        strip(part, view, line + [0, width * 0.30], EDGE, width * 0.19, lift + 0.19, depth)


def flange(part, view, x, z, begin, end, paint, offset=0.0, thick=2.75, feet=None):
    """Roll the arch from the shoulder down into a continuous inner shadow.
    The silhouette recedes rapidly above the tyre. Fit over the entire lip
    rather than sampling the inboard wheel well at a fixed offset.
    """
    t = np.radians(np.linspace(begin, end, 89))
    drop, clear = 0.0, 0.0
    # Axle height is the rolling radius. Keep a little space over the rubber.
    ri = z + (1.24 if z > 34 else 1.08)
    if feet is not None:
        # Continue tangentially below the axle until each return reaches
        # its bumper or sill. Keep the same number of samples on the metal.
        low, high, steer_half = feet
        t = np.r_[np.zeros(9), np.linspace(0.0, np.pi, 69), np.full(9, np.pi)]
        u = np.arange(1, 10) / 9.0
        drop = np.r_[u[::-1] * (z - low), np.zeros(69), u * (z - high)]
        # Even the square outer corner of a steered tyre must clear the
        # edge. The rear wheels track straight. Flare the lower tips away.
        corner = np.hypot(z, steer_half) + 0.31
        clear = max(0.0, corner - ri) + 1.13 * (drop / 21.0) ** 2
    dx, dz = np.cos(t), np.sin(t)
    f = smooth(np.minimum(np.arange(len(t)), np.arange(len(t))[::-1]) / 6.0)

    def uv(distance):
        return vec(x + dx * (ri + clear + distance), z + dz * (ri + clear + distance) - drop)

    q = uv(np.linspace(-0.61, 5.65, 29)[:, None])
    # A low nose turns in below the lamps. An upper-fender width here
    # would leave a painted tooth hanging below the original bumper.
    minimum = 64.0 if feet is not None else 81.0
    h = view.at(q[..., 0], q[..., 1], lo=minimum, hi=105.0).max(0)
    ok = h > minimum + 1.0
    if ok.sum() < 8:
        return
    h = np.interp(np.arange(len(h)), np.flatnonzero(ok), h[ok])

    def fair(v):
        return np.convolve(np.pad(v, 3, mode="edge"), [0.05, 0.1, 0.2, 0.3, 0.2, 0.1, 0.05], mode="valid")

    h = np.maximum(fair(fair(h)), h - 0.29) + 0.48
    h += 0.24 * offset - 0.61 * (1.0 - f)
    if feet is not None:
        # Both ends curl back into the skin as the panel meets the sill.
        h -= 1.38 * (1.0 - f) ** 2

    # Separate folding, painted rolled metal and inner rubber return.
    def station(dr, dd):
        return view.xyz(*uv(dr).T, h + dd)

    k = thick * 0.48
    lip = [
        station(dr, dd)
        for dr, dd in [
            (-0.05, -4.2),
            (-0.02, -0.19),
            (0.22, 0.39),
            (0.53, 0.55),
            (k, 0.49),
            (k + 0.22, 0.15),
        ]
    ]
    part.grid(lip, paint, view.normal)
    rim = [
        station(dr, dd)
        for dr, dd in [
            (k - 0.11, 0.10),
            (k + 0.06, 0.48),
            (k + 0.37, 0.77),
            (k + 0.76, 0.78),
            (k + 1.4, 0.56),
            (k + 2.3, 0.09),
            (k + 3.9, -1.82),
            (k + 6.1, -7.4),
        ]
    ]
    part.grid(rim, ALLOY, view.normal, 1)
    part.tube(lip[3], 0.106, SATIN, 5, up=view.normal)
    if feet is not None:
        # A dark splash shield returns into the well. Turn the shield
        # inboard of the swept tyre before folding it back toward the hub.
        inside = 36.0 if steer_half else 58.0
        for sign in (1, -1):
            edge = lip[0][::sign][:12]
            inner = edge.copy()
            inner[:, 1] = inside * view.sign
            skirt = inner.copy()
            skirt[:, 0] = x + sign * (z - 14.0)
            part.grid([edge, inner], DEEP, [-sign, 0.0, -0.1])
            part.grid([inner, skirt], DEEP, view.normal)


class Slope:
    """A headlight datum pitched into the nose. Positive U runs down the bonnet."""

    def __init__(self, x, z, pitch, side):
        a = np.deg2rad(pitch)
        self.side = side
        self.o = np.array([x, 0.0, z])
        self.normal = np.array([np.sin(a), 0.0, np.cos(a)])
        self.u = np.array([np.cos(a), 0.0, -np.sin(a)])

    def xyz(self, u, v, h):
        a, b, c = np.broadcast_arrays(u, v, h)
        return self.o + a[..., None] * self.u + vec(0.0, b * self.side, 0.0) + c[..., None] * self.normal


def light_box(b, view, outline, lens, bezel):
    """Dark lens tray. A recessed skirt returns beneath the surrounding metal
    all the way round the aperture, even viewed on the grazing side."""
    edge = sample_path(outline, 1.15, True)
    p = edge[:-1].mean(0)

    def trace(scale, d):
        return place(view, p + (edge - p) * scale, d, lens)

    ring = trace(1.0, 0.4)
    ray = ring - ring[:-1].mean(0)
    ray = ray - (ray @ view.normal)[:, None] * view.normal
    b.grid(
        [
            trace(0.998, -8.5),
            trace(1.014, -0.9),
            trace(1.01, -0.2),
            ring,
            trace(0.963, 0.55),
            trace(0.932, 0.21),
        ],
        SEAL,
        ray + view.normal * 0.35,
    )
    b.tube(trace(0.979, 0.53), 0.208, bezel, n=6, up=view.normal)
    panel(b, view, p + (edge - p) * 0.968, BOWL, 0.225, lens, 10)
    b.tube(trace(0.89, 0.41), 0.157, SATIN, n=6, up=view.normal)


def grille(part, view, mid, size, power, depth, bars, runs, lip=0.95):
    """Nested intake lip, recessed back, vertical fins and crossbars."""
    a, b = oval(48, power).T
    u, v = mid
    du, dv = size
    ring = vec(u + du * a, v + dv * b)
    panel(part, view, ring, DEEP, 0.24, depth, 6)
    pipe(part, view, ring, SATIN, 0.94, lip * 2, depth)
    pipe(part, view, vec(u + (du - 0.77 * lip) * a, v + (dv - 0.77 * lip) * b), EDGE, 1.34, 0.43, depth)
    for vertical, count in ((True, bars), (False, runs)):
        for x in np.linspace(-0.93, 0.93, count) if count > 1 else [0.0] if count else []:
            w = (1 - abs(x) ** (2 / power)) ** (power * 0.5)
            span1 = np.linspace(-w * 0.95, w * 0.95, 9)
            pts = vec(u + du * (x if vertical else span1), v + dv * (span1 if vertical else x))
            pipe(
                part,
                view,
                pts,
                SATIN if vertical else EDGE,
                0.51 if vertical else 0.64,
                0.39 if vertical else 0.43,
                depth,
                sides=5,
            )
