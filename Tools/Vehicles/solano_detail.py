"""Real depth for Solano LM: lamp wells, ducts, honeycomb, vanes and light bars. Dimensions in cm.

The donor shell cannot be cut. Where it is closed, the body colour swells up to
the rim and the well sinks behind it. Where the shell has an opening of its own,
the duct goes into that, down to a core one can still see.
"""

import numpy as np

from bake import (
    ALLOY,
    AMBER,
    BLOOD,
    CARBON,
    EDGE,
    IVORY,
    LIGHT,
    RED,
    SATIN,
    SEAL,
    TAIL,
    Part,
    Surface,
    mix,
    sample_path,
    smooth,
    unit,
    vec,
)
from distance_mesh import shaded, stations
from fittings import Slope, place, strip

GRAPHITE = (0.046, 0.052, 0.062, 0.33, 0.66)
DUCT = (0.0105, 0.0120, 0.0145, 0.62, 0.10)
WELL = (0.0125, 0.0145, 0.0185, 0.46, 0.32)
CORE = (0.105, 0.112, 0.120, 0.43, 0.68)
GLASS = (0.040, 0.066, 0.098, 0.062, 0.62)
CLEAR = (0.135, 0.172, 0.205, 0.055, 0.70)
REFLECT = (0.60, 0.635, 0.67, 0.115, 0.96)


class Near:
    """Adds to the close mesh of a body only. The street level never needs a screw."""

    def __init__(self, body):
        self.body = body

    def grid(self, *a, **k):
        Part.grid(self.body, *a, **k)

    tube, cap, turned = Part.tube, Part.cap, Part.turned


class Street(Part):
    """The body from across the street. Slack, in cm, thins a sheet once more before it is kept."""

    slack = 0.0
    bay = 0.0
    bend = 0.0

    def grid(self, points, paint, out, slot=0, normals=None):
        if self.slack:
            p = np.asarray(points, float)
            q = shaded(p, normals, self.bend)
            pick = np.ix_(stations(q, self.slack), stations(q.swapaxes(0, 1), self.slack))
            points, normals = p[pick], np.asarray(normals)[pick]
            paint, out = np.broadcast_to(paint, (*p.shape[:2], 5))[pick], normals
        super().grid(points, paint, out, slot, normals)


def weld(body, turn=6.0):
    """Corners that share their place and pigment, and nearly their direction, become one in both levels."""
    parts = [body, body.far]
    rows = [np.vstack(p.vertices) for p in parts]
    keys = []
    for p, v in zip(parts, rows):
        slot = np.zeros(len(v))
        if p.indices[1]:
            slot[np.vstack(p.indices[1]).ravel()] = 1.0
        ink = np.clip(v[:, 6:], 0.0, 1.0)
        ink[:, :3] = np.sqrt(ink[:, :3])
        packed = [np.rint(v[:, :3] * 100), np.rint(ink * 255), slot, np.rint(v[:, 3:6] * 32767)]
        keys.append(np.column_stack(packed).astype(np.int32))
    old = rows[0][:, 3:6].copy()
    new = old.copy()
    group = np.unique(keys[0][:, :9], axis=0, return_inverse=True)[1].ravel()
    order = np.argsort(group, kind="stable")
    for ids in np.split(order, np.flatnonzero(np.diff(group[order])) + 1):
        while len(ids) > 1:
            same = old[ids] @ old[ids[0]] >= np.cos(np.radians(turn))
            new[ids[same]] = unit(old[ids[same]].mean(0))
            ids = ids[~same]
    # The street level wears corners of the close one. They have to turn together.
    _, first, at = np.unique(np.vstack(keys), axis=0, return_index=True, return_inverse=True)
    source = first[at.ravel()[len(old) :]]
    if source.max() >= len(old):
        raise ValueError("street corner missing from the close body")
    rows[0][:, 3:6], rows[1][:, 3:6] = new, new[source]
    for p, v in zip(parts, rows):
        p.vertices = [v]


def thin(b, points, ink, out, slot, slack):
    """All of a smooth sheet close to. The street body keeps only the stations that slack, in cm, asks for."""
    p = np.asarray(points, float)
    Part.grid(b, p, ink, out, slot)
    rows, cols = stations(p, slack), stations(p.swapaxes(0, 1), slack)
    v = b.vertices[-1].reshape(*p.shape[:2], -1)[np.ix_(rows, cols)]
    b.far.grid(v[..., :3], v[..., 6:], v[..., 3:6], slot, v[..., 3:6])


def finely(reach):
    """All that a function lays on the body of the car keeps this close to its near form from across the street, too."""

    def wrap(build):
        def built(car, *a, **k):
            with car.body.finer(reach):
                return build(car, *a, **k)

        return built

    return wrap


def dim(ink, *shades):
    """One row of pigment per ring, darker the deeper it lies."""
    k = np.array(shades, float)[:, None]
    row = np.array(ink, float)[None]
    return np.concatenate([row[:, :3] * k, np.repeat(row[:, 3:], len(k), 0)], axis=1)[:, None]


def edges(knots, pitch):
    """A closed polygon at even steps, without the overshoot of a spline."""
    p = np.asarray(knots, float)
    p = np.vstack([p, p[0]])
    dist = np.r_[0.0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
    u = np.linspace(0.0, dist[-1], int(np.ceil(dist[-1] / pitch)) + 1)
    return np.stack([np.interp(u, dist, c) for c in p.T], axis=-1)


def through(ray, aims):
    """A closed star with extra points where it is crossed on the way to each aim."""
    cross = lambda p, q: p[..., 0] * q[..., 1] - p[..., 1] * q[..., 0]
    for a in aims:
        p, d = ray[:-1], np.diff(ray, axis=0)
        low = cross(a, d)
        low = np.where(abs(low) < 1e-9, 1e-9, low)
        t, w = cross(p, a) / low, cross(p, d) / low
        k = int(np.argmax((t >= 0.0) & (t < 1.0) & (w > 0.0)))
        if 0.04 < t[k] < 0.96:
            ray = np.insert(ray, k + 1, a * w[k], axis=0)
    return ray


class Mouth:
    """A star-shaped opening. Offsets run along its rays, heights from the datum."""

    def __init__(self, view, knots, datum, pitch=2.0, centre=None, spline=True, aim=None):
        loop = sample_path(knots, pitch, True) if spline else edges(knots, pitch)
        self.view, self.datum = view, datum
        self.mid = loop[:-1].mean(0) if centre is None else np.asarray(centre, float)
        self.ray = loop - self.mid
        if aim is not None:
            # Else the plate round this hole would cut the corners of its outline.
            self.ray = through(self.ray, np.asarray(aim, float) - self.mid)
        self.far = np.linalg.norm(self.ray, axis=1)[:, None]
        flat = view.xyz(*self.ray.T, 0.0) - view.xyz(0.0, 0.0, 0.0)
        self.out = unit(flat)

    def uv(self, off=0.0, scale=1.0):
        return self.mid + self.ray * (scale + np.asarray(off) / self.far)

    def put(self, uv, d):
        return place(self.view, uv, d, self.datum)

    def ring(self, off, d, scale=1.0):
        return self.put(self.uv(off, scale), d)

    def across(self, loop):
        """Where another outline meets the same rays."""
        p = np.asarray(loop, float)
        t = np.linspace(0.0, 1.0, 24, endpoint=False)[:, None]
        q = np.vstack([a + (b - a) * t for a, b in zip(p, np.roll(p, -1, axis=0))]) - self.mid
        far = np.interp(
            np.arctan2(self.ray[:, 1], self.ray[:, 0]),
            np.arctan2(q[:, 1], q[:, 0]),
            np.hypot(*q.T),
            period=2 * np.pi,
        )
        return self.mid + self.ray / self.far * far[:, None]


def over(view, uv, d, datum, gap=0.35, reach=0.9):
    """The wanted depth, or just clear of the highest metal near each point."""
    step = np.array([-1.0, 0.0, 1.0]) * reach
    u, v = uv[..., 0], uv[..., 1]
    skin = np.max([view.at(u + a, v + b) for a in step for b in step], axis=0)
    return np.maximum(d, skin + gap - datum(u, v))


def proud(m, uv, d, corner):
    """Lifts a frame over metal that stands higher than it does, but only out at the corners."""
    up = np.clip(over(m.view, uv, d, m.datum, 0.15, 0.5) - d, 0.0, 1.4)
    return d + up * smooth((abs(uv[..., 0]) - corner) / 6.0)


def lip(b, m, height, reach, ink=CARBON, roll=0.885, slot=0, corner=None, flare=0.0):
    """The rolled frame of an intake with a return into the donor skin. Flare: how much wider its foot is."""
    if callable(reach):
        reach = reach(*m.uv(scale=0.98).T)
        if np.any(reach <= 0.0):
            raise ValueError("intake return turned inside out")

    def ring(k, d):
        lift = corner is not None and not np.any(np.less(d, 0.0))
        return m.ring(0.0, proud(m, m.uv(scale=k), d, corner) if lift else d, k)

    crest = 0.978 + 0.2 * flare
    rows = [(0.98 + flare, -reach), (1.008 + flare, 0.18 * height), (1.006 + flare, 0.5 * height),
        (0.9975 + 0.6 * flare, 0.82 * height)]
    rows += [(crest, height), (crest + 0.3 * (roll - crest), 0.992 * height), (roll, 0.92 * height)]
    if flare:
        rows.insert(1, (1.008 + flare, -2.2))
    b.grid([ring(k, d) for k, d in rows], ink, m.out + 0.53 * m.view.normal, slot)


def floor(b, m, uv, d, ink, rows=(1.0, 0.62, 0.28, 0.0), gap=0.35):
    """The far end of a duct. It never dips under the shell, and it closes in the middle."""
    q = m.mid + (uv - m.mid) * np.array(rows)[:, None, None]
    b.grid(m.put(q, over(m.view, q, d, m.datum, gap)), ink, m.view.normal)


def vane(part, view, path, datum, front, back, thick, ink, *, rake=0.0, pitch=2.6, raw=False):
    """A blade on edge with a round nose. Its chord runs down into the duct."""
    uv = np.asarray(path, float) if raw else sample_path(path, pitch)
    along = unit(np.gradient(uv, axis=0))
    side = vec(-along[:, 1], along[:, 0])
    rows = []
    # The fins at the end of a duct are too dark and too deep to need the round nose.
    nose = [(-0.5, 0.0), (0.5, 0.0)] if raw else [(-0.5, 0.17), (-0.27, 0.0), (0.27, 0.0), (0.5, 0.17)]
    for a, t in [(-0.5, 1.0), *nose, (0.5, 1.0)]:
        q = uv + side * (a * thick + rake * t)
        rows.append(place(view, q, front + (back - front) * t, datum))
    rows = np.array(rows)
    part.grid(rows, ink, rows - rows[[0, -1]].mean(0))


def bar(part, view, path, datum, front, back, thick, ink, *, pitch=2.0, crown=0.42, slot=0):
    """A closed light guide or its holder, with visible sides and rounded ends."""
    uv = sample_path(path, pitch)
    a, z = unit(uv[0] - uv[1]), unit(uv[-1] - uv[-2])
    uv = np.vstack([uv[0] + a * 0.4 * thick, uv, uv[-1] + z * 0.4 * thick])
    wide = np.ones(len(uv))
    wide[[0, -1]], wide[[1, -2]] = 0.05, 0.84
    fall = np.zeros(len(uv))
    fall[[0, -1]] = 0.45 * (front - back)
    along = unit(np.gradient(uv, axis=0))
    side = vec(-along[:, 1], along[:, 0])
    roll = min(crown * thick, 0.6 * (front - back))
    rows = []
    for s, d in [(-0.5, back), (-0.5, front - roll), (-0.3, front - 0.2 * roll), (0.0, front)]:
        rows.append(place(view, uv + side * (s * thick * wide)[:, None], d - fall * (d > back), datum))
    for s, d in [(0.3, front - 0.2 * roll), (0.5, front - roll), (0.5, back)]:
        rows.append(place(view, uv + side * (s * thick * wide)[:, None], d - fall * (d > back), datum))
    rows = np.array(rows)
    part.grid(rows, ink, rows - rows[[0, -1]].mean(0), slot)


def blade_lens(part, view, path, datum, front, back, thick, pitch=2.4):
    """A red light blade: flat crown, square flanks, and a groove where the guide sits."""
    uv = sample_path(path, pitch)
    a, z = unit(uv[0] - uv[1]), unit(uv[-1] - uv[-2])
    uv = np.vstack([uv[0] + a * 0.3, uv, uv[-1] + z * 0.3])
    wide = np.ones(len(uv))
    wide[[0, -1]] = 0.8
    along = unit(np.gradient(uv, axis=0))
    side = vec(-along[:, 1], along[:, 0])
    end = np.zeros(len(uv))
    end[[0, -1]] = front - back - 0.05

    def row(s, d):
        return place(view, uv + side * (s * thick * wide)[:, None], np.maximum(back, d - end), datum)

    for x in (-1.0, 1.0):
        part.grid([row(0.5 * x, back), row(0.5 * x, front - 0.3), row(0.43 * x, front),
            row(0.17 * x, front), row(0.12 * x,
            front - 0.75)], RED, view.normal + 0.4 * x * unit(row(0.5, 0.0) - row(-0.5, 0.0)))
    part.grid([row(-0.13, front - 0.74), row(0.13, front - 0.74)], BLOOD, view.normal)


def comb(part, view, loop, mid, datum, front, back, cell, wall, ink):
    """Honeycomb with thickness: zigzag ribbons and the short webs between them."""
    ray = np.asarray(loop, float) - mid
    turn = np.arctan2(ray[:, 1], ray[:, 0])
    rim = np.hypot(*ray.T)

    def keep(p):
        r = p - mid
        far = np.hypot(*r.T)
        most = np.interp(np.arctan2(r[:, 1], r[:, 0]), turn, rim, period=2 * np.pi)
        return mid + r * np.minimum(1.0, most / np.maximum(far, 1e-6))[:, None], far < most

    side = cell / np.sqrt(3.0)
    span = rim.max() + cell
    for row in range(-int(span / (1.5 * side)) - 1, int(span / (1.5 * side)) + 2):
        n = int(span / cell) + 1
        shift = 0.5 * cell * (row & 1)
        k = np.arange(-2 * n, 2 * n + 1)
        zig = np.stack([0.5 * cell * k + shift, 1.5 * side * row + 0.25 * side * (1 - 2 * (k & 1))],
            axis=-1)
        lines = [zig + mid]
        for i in k[(k & 1) == 0]:
            foot = np.array([0.5 * cell * i + shift, 1.5 * side * row + 0.25 * side]) + mid
            lines.append(np.array([foot, foot + [0.0, side]]))
        for line in lines:
            q, inside = keep(line)
            at = np.flatnonzero(inside)
            if not len(at):
                continue
            q = q[max(0, at[0] - 1) : at[-1] + 2]
            if len(q) < 2 or np.linalg.norm(np.diff(q, axis=0), axis=1).min() < 0.12:
                q = q[np.r_[True, np.linalg.norm(np.diff(q, axis=0), axis=1) >= 0.12]]
            if len(q) < 2:
                continue
            along = unit(np.gradient(q, axis=0))
            across = vec(-along[:, 1], along[:, 0])
            rows = np.array(
                [place(view, q + across * a * wall, d, datum) for a,
                    d in [(-0.5, back), (-0.42, front), (0.42, front), (0.5, back)]]
            )
            part.grid(rows, ink, rows - rows[[0, -1]].mean(0))


def wing_skin(view, top):
    """The donor skin as the lamp sees it, along its own pitched normal."""
    triangles = np.stack([top.a, top.a + top.b, top.a + top.c], axis=1)
    near = (triangles[:, :, 0].max(1) > 130.0) & ((triangles[:, :, 1] * view.side).max(1) > 20.0)
    axes = np.stack([view.u, [0.0, view.side, 0.0], view.normal])
    skin = Surface((triangles[near] - view.o) @ axes.T + 100.0, "top")

    def height(uv):
        h = skin.at(uv[..., 0] + 100.0, uv[..., 1] + 100.0) - 100.0
        return np.where(h < -60.0, -14.0, h)

    return height


def projector(b, lamps, centre, axis, r, deep, n=24):
    """Barrel, polished lip, a deep reflector and a glass ball at its end."""

    def ring(part, rows, ink, sides=n):
        part.turned(centre, axis, rows, ink, sides)

    ring(b, [(-deep - 0.5, r * 1.07), (-0.4, r * 1.06), (-0.06, r * 1.02), (0.0, r * 0.97)], GRAPHITE)
    ring(b, [(-0.05, r * 0.985), (0.13, r * 0.95), (0.13, r * 0.895), (-0.12, r * 0.86)], ALLOY)
    ring(
        b,
        [(-0.1, r * 0.87), (-0.42 * deep, r * 0.80), (-0.76 * deep, r * 0.62), (-0.93 * deep, r * 0.44)],
        dim(REFLECT, 1.0, 0.72, 0.42, 0.2),
    )
    ring(b, [(-0.95 * deep, r * 0.50), (-0.70 * deep, r * 0.46), (-0.53 * deep, r * 0.28),
        (-0.48 * deep, 0.001)], GLASS)
    ring(lamps, [(0.15, r * 0.945), (0.15, r * 0.89)], LIGHT, 40)
    ring(lamps, [(-0.45 * deep, r * 0.30), (-0.44 * deep, 0.002)], LIGHT)


def settle(q, d, skin, seen, gap=0.3, most=1.55):
    """Raises the corners of a coarse floor until no old metal stands up between them."""
    d = d.copy()
    share = np.linspace(0.0, 1.0, 6)
    corners = [(slice(None, -1), slice(None, -1)), (slice(1, None), slice(None, -1)),
        (slice(None, -1), slice(1, None)), (slice(1, None), slice(1, None))]
    for a in share:
        for c in share:
            part = [(1.0 - a) * (1.0 - c), a * (1.0 - c), (1.0 - a) * c, a * c]
            p = sum(t * q[k] for t, k in zip(part, corners))
            wanted = np.where(seen(p), np.minimum(skin(p) + gap, most), -99.0)
            short = np.maximum(wanted - sum(t * d[k] for t, k in zip(part, corners)), 0.0)
            for t, k in zip(part, corners):
                if t > 0.0:
                    d[k] += short
            d[:, 0] = d[:, -1] = np.maximum(d[:, 0], d[:, -1])
    return d


@finely(0.05)
def headlamp(car, s, outline, lens):
    """A well sunk behind a body-colour swell. Glass edge, terraces, three projectors, light bars."""
    b = car.body
    view = Slope(181.0, 61.0, 35.0, s)
    seat = wing_skin(view, car.views["top"])
    m = Mouth(view, outline, lens, 1.35)
    rim, base = 1.9, -2.25

    # The wing rises to the lamp in its own paint.
    rows = []
    for off in (6.3, 5.5, 4.6, 3.6, 2.6, 1.7, 1.0, 0.45):
        q = m.uv(off)
        skin = seat(q) + (0.08 if off < 6.0 else -0.5)
        rows.append(view.xyz(q[:, 0], q[:, 1], mix(skin, lens(q[:, 0], q[:, 1]) + rim - 0.1,
            smooth((5.9 - off) / 5.3))))
    thin(b, rows, ALLOY, view.normal, 1, 0.1)
    ink = [(0.62, -0.45), (0.5, 0.04), (0.18, 0.2), (-0.22, 0.2), (-0.5, -0.02), (-0.6, -0.4)]
    b.grid([m.ring(o, rim + d) for o, d in ink], SEAL, view.normal)
    # The cut edge of the clear cover, screwed down on the land.
    b.grid([m.ring(-0.5, rim - 0.26), m.ring(-1.6, rim - 0.16), m.ring(-1.78, rim - 0.42)], CLEAR,
        view.normal)
    for k in np.linspace(0, len(m.ray) - 1, 10)[:-1].astype(int):
        q = m.uv(-1.05)[k]
        b.turned(
            view.xyz(q[0], q[1], lens(q[0], q[1]) + rim - 0.2), view.normal, [(0.0, 0.46), (0.17, 0.43),
                (0.24, 0.26), (0.13, 0.002)], ALLOY, 6
        )

    # The floor runs in under the tall barrel. Where the donor lamp rises it goes over that.
    hub = np.array([-1.95, 69.3])
    rim_foot = m.uv(-3.7)
    ways = np.array([0.0, 0.16, 0.34, 0.54, 0.76, 1.0])[:, None, None]
    q = mix(rim_foot, hub + 7.85 * unit(rim_foot - hub), ways)
    metal = lambda q: seat(q) - lens(q[..., 0], q[..., 1])
    away = lambda q: np.hypot(*np.moveaxis(q - hub, -1, 0))
    deep = np.where(away(q) < 7.9, base, np.clip(metal(q) + 0.42, base, 1.55))
    deep = settle(q, deep, metal, lambda q: away(q) > 8.2)

    # Two terraces, then the floor. Neighbours share their edge to the last digit.
    foot = deep[0]
    step = np.maximum(0.12, foot + 0.35)
    b.grid([m.ring(-1.72, rim - 0.4), m.ring(-2.05, step)], dim(GRAPHITE, 1.0, 0.7), -m.out)
    b.grid([m.ring(-2.05, step), m.ring(-2.95, step - 0.05)], GRAPHITE, view.normal)
    b.grid([m.ring(-2.95, step - 0.05), m.ring(-3.7, foot)], dim(GRAPHITE, 0.8, 0.4), -m.out)
    b.grid(m.put(q, deep), WELL, view.normal)

    # The donor's own dome stands here. A tall barrel and a stepped lens go round it.
    axis = view.normal + [0.041, 0.19 * s, 0.02]
    eye = view.xyz(-1.95, 69.3, lens(-1.95, 69.3) + 2.95)
    b.turned(eye, axis, [(-5.3, 10.6), (-4.6, 10.0), (-3.5, 8.9), (-2.3, 8.15), (-0.55, 7.95), (-0.12,
        7.72), (0.0, 7.36), (-0.1, 7.1)], GRAPHITE, 34)
    b.turned(eye, axis, [(-0.08, 7.5), (0.14, 7.32), (0.14, 6.98), (-0.2, 6.78)], ALLOY, 34)
    b.turned(eye, axis, [(-0.15, 6.85), (-0.8, 6.5), (-1.3, 5.75)], dim(REFLECT, 1.0, 0.62, 0.3), 34)
    steps = [(-1.3, 5.75), (-0.64, 5.15), (-0.8, 4.85), (-0.36, 3.95), (-0.5, 3.65), (-0.08, 2.5),
        (-0.1, 2.2), (0.2, 1), (0.24, 0.001)]
    b.turned(eye, axis, steps, GLASS, 34)
    car.lamps.turned(eye, axis, [(0.16, 7.26), (0.16, 6.98)], LIGHT, 64)
    # Lit, the crests of the stepped lens show as thin rings.
    for d, r in (steps[1], steps[3]):
        car.lamps.turned(eye, axis, [(d + 0.06, r + 0.06), (d + 0.06, r - 0.06)], LIGHT, 64)
    car.lamps.turned(eye, axis, [(0.29, 1.7), (0.31, 0.002)], LIGHT, 32)
    for u, v, r, d, deep in [(11.4, 59.7, 4.75, 1.3, 3.35), (-15.3, 78.7, 3.5, 1.5, 2.0)]:
        projector(b, car.lamps, view.xyz(u, v, lens(u, v) + d), view.normal + [0.02, 0.15 * s, 0.06], r,
            deep)

    # A moulded block hides the shoulder of the donor dome between the two lenses.
    u, v = np.meshgrid(np.linspace(3.0, 9.0, 9), np.linspace(61.6, 66.2, 9))
    tall = np.where(np.hypot(u + 1.95, v - 69.3) > 8.1, seat(np.stack([u, v], -1)) - lens(u, v), 0.0)
    bar(b, view, [(3.4, 65.0), (8.6, 62.2)], lens, float(np.clip(tall.max(), 0.4, 2.2)) + 0.12, -2.0,
        4.4, GRAPHITE, pitch=3.0, crown=0.2)

    # Light guides stand on black holders, clear of the floor and the walls.
    for path in [
        [(15.6, 53.9), (18.0, 60.0), (14.2, 69.0), (6.6, 75.0), (-1.2, 78.2)],
        [(6.8, 53.6), (-4.0, 56.5), (-12.6, 62.8), (-17.0, 70.4)],
    ]:
        bar(b, view, path, lens, 0.2, -2.2, 1.95, SEAL)
        bar(b, view, path, lens, 1.2, 0.0, 1.45, IVORY)
        strip(car.lamps, view, path, LIGHT, 0.87, 1.28, lens)
    bar(b, view, [(-10.6, 81.0), (-4.0, 79.9)], lens, 1.15, -1.2, 1.7, AMBER)


def halves(m, roll, height):
    """Left and right half of the opening behind a lip, for a plate with one hole each."""
    inner = m.uv(scale=roll)
    for s in (-1.0, 1.0):
        half = inner[inner[:, 0] * s > 0.05]
        # Start the run at the centre line, whichever way the loop goes.
        cut = int(np.argmax(np.linalg.norm(np.diff(half, axis=0, append=half[:1]), axis=1)))
        half = np.roll(half, -cut - 1, axis=0)
        ends = [[-0.12 * s, half[-1, 1]], [-0.12 * s, half[0, 1]]]
        yield s, np.vstack([half, ends]), (half[0, 1], half[-1, 1])


def plate(b, m, hole, outline, ends, high, low, ink, gap=0.3, drop=1.0, spread=(), steps=(1.0, 3.2),
    corner=None):
    """The face behind a lip with one opening in it. Drop: how wide its slope is."""
    outer = hole.across(outline)
    # On the centre line the two plates simply meet. Everywhere else they hang from the lip.
    middle = np.clip(np.min([abs(outer[:, 1] - z) for z in ends], axis=0) / 1.6, 0.0, 1.0)
    hang = np.where(abs(outer[:, 0]) < 0.2, 1.0 - smooth(middle), 1.0)
    gone = hole.uv() - outer
    wide = np.linalg.norm(gone, axis=1)[:, None]
    share = drop / np.maximum(wide, 1e-6)
    # Many rows must not fall together where the face is narrow.
    rows = [outer + gone * (0.42 * -np.expm1(-x * share / 0.42) if spread else np.minimum(x * share,
        0.42)) for x in steps]
    rows += [mix(rows[-1], hole.uv(), t) for t in spread]
    inner = [hole.put(q, over(m.view, q, low(q), m.datum, gap,
        0.7) if m.view.k != 0 or spread else low(q)) for q in rows]
    top = high if corner is None else proud(m, outer, high, corner)
    b.grid([hole.put(outer, mix(low(outer), top, hang)), *inner, hole.put(hole.uv(), low(hole.uv()))],
        ink, m.view.normal)


@finely(0.05)
def nose_intake(car, outline, datum):
    """The donor has a mouth 20 cm deep behind this frame. Use it."""
    b, near, view = car.body, Near(car.body), car.views["nose"]
    m = Mouth(view, outline, datum, 2.2)
    lip(b, m, 2.5, 14.0)
    for s, half, ends in halves(m, 0.885, 2.3):
        knots = [(1.1, 30.3), (1.1, 35.0), (18.0, 35.0), (22.0, 34.3), (39.5, 33.1), (44.4, 31.0),
            (44.4, 29.1), (41.4, 27.1), (35.6, 26.0), (33.4, 24.9), (18.4, 24.9), (18.0, 30.1)]
        hole = Mouth(view, [(s * y, z) for y, z in knots], datum, 1.75, (s * 24.0, 30.5), False,
            half[-2:])
        # The registration stands in front of this face. Everything else must cover the bumper.
        face = lambda q: np.where(
            (abs(q[:, 0]) < 17.6) & (q[:, 1] < 30.4), -0.5, np.maximum(0.35,
                view.at(q[:, 0], q[:, 1]) + 0.3 - datum(q[:, 0], q[:, 1]))
        )
        plate(b, m, hole, half, ends, 2.3, face, SATIN)
        b.grid([hole.put(hole.uv(), face(hole.uv())), hole.ring(-0.25, -0.6), hole.ring(-0.45, -4.5),
            hole.ring(-0.6, -9.6)], dim(GRAPHITE, 1.0, 0.8, 0.42, 0.25), -hole.out)
        floor(b, hole, hole.uv(-0.6), -9.5, dim(CORE, 0.42, 0.42, 0.42), (1.0, 0.5, 0.0))
        for y in np.arange(2.6, 44.0, 2.05):
            low, high = 30.5 if y < 18.6 else 25.2 + max(0.0, y - 34.0) * 0.42, 34.6 - max(0.0,
                y - 20.0) * 0.12
            vane(near, view, [(s * y, low), (s * y, high)], datum, -8.2, -9.6, 0.62, CORE, raw=True)
        for z, start, end, fall in [(27.3, 18.9, 41.0, 0.2), (29.95, 18.3, 44.6, 0.5),
            (32.6, 1.0, 43.2, 1.1)]:
            path = [(s * mix(start, end, t), z - fall * t * t) for t in (0.0, 0.33, 0.67, 1.0)]
            vane(b, view, path, datum, 1.75, -1.9, 0.78, GRAPHITE, pitch=3.6)


@finely(0.05)
def cheek_intake(car, s, outline, datum):
    """Closed metal behind it: the frame stands proud and the honeycomb floats over the floor."""
    b, view = car.body, car.views["nose"]
    m = Mouth(view, outline, datum, 2.1)
    lip(b, m, 3.6, 11.0, CARBON, 0.885, 1)
    a, c = m.uv(scale=0.875), m.uv(scale=0.845)
    b.grid([m.ring(0.0, 3.32, 0.885), m.put(a, 2.7), m.put(c, over(view, c, -3.2, datum))],
        dim(GRAPHITE, 1.0, 0.85, 0.3), -m.out)
    floor(b, m, c, -3.2, dim(CORE, 0.2, 0.26, 0.3, 0.3))
    comb(b, view, m.uv(scale=0.885), m.mid, datum, 1.9, 0.2, 3.9, 0.46, GRAPHITE)


@finely(0.05)
def side_intake(car, s, side, outline, datum):
    """The opening behind the door is real. Turning vanes lead into it."""
    b = car.body
    m = Mouth(side, outline, datum, 2.0)
    lip(b, m, 3.35, 10.0)
    knots = [(-42.0, 41.6), (-42.0, 62.5), (-44.2, 66.6), (-54.6, 67.6), (-56.6, 65.6), (-56.9, 60.0),
        (-54.8, 54.2), (-52.2, 49.0), (-48.2, 44.0), (-45.4, 40.9)]
    hole = Mouth(side, knots, datum, 1.8, (-48.5, 57.5), False)
    # Tucked up under the lip, where no light comes round its edge.
    outer = hole.across(m.uv(scale=0.925))
    half = mix(outer, hole.uv(), 0.55)
    b.grid([hole.put(outer, 3.2), hole.put(half, over(side, half, 1.5, datum, 0.3, 0.4)),
        hole.ring(0.0, 0.4)], dim(DUCT, 1.0, 0.8, 0.6), side.normal)
    b.grid([hole.ring(0.0, 0.4), hole.ring(-0.3, -0.2), hole.ring(-0.6, -4.0), hole.ring(-0.8, -7.6)],
        dim(DUCT, 0.6, 0.5, 0.35, 0.24), -hole.out)
    floor(b, hole, hole.uv(-0.8), -7.4, dim(CORE, 0.3, 0.36, 0.36), (1.0, 0.5, 0.0), 0.4)
    for j in range(4):
        z = 45.2 + j * 6.1
        path = [(-41.6, z - 1.0), (-46.0, z + 0.7), (-50.6 - j * 2.3, z + 3.4)]
        vane(b, side, path, datum, 2.5, -4.6, 0.85, GRAPHITE, rake=0.8, pitch=2.8)


@finely(0.05)
def tail_band(car, outline, stern):
    """Lamp bars float over a sunk black panel. Above it two slots breathe out of the engine bay."""
    b, near, rear = car.body, Near(car.body), car.views["rear"]
    m = Mouth(rear, outline, stern, 2.65)
    lip(b, m, 3.0, 13.0, SEAL, 0.957, corner=60.0, flare=0.012)

    def low(q):
        return -1.55 + 1.75 * smooth((abs(q[..., 0]) - 60.0) / 9.0)

    back = -1.65
    for s, half, ends in halves(m, 0.967, 2.85):
        knots = [(20.8, 70.0), (20.8, 76.0), (69.6, 75.6), (70.8, 74.0), (70.8, 70.6)]
        hole = Mouth(rear, [(s * y, z) for y, z in knots], stern, 1.9, (s * 46.0, 73.0), False,
            half[-2:])
        plate(b, m, hole, half, ends, 2.85, low, WELL, drop=0.7, spread=(0.3, 0.66),
            steps=(0.45, 1.0, 1.9, 3.2), corner=60.0, gap=0.55)
        b.grid([hole.put(hole.uv(), low(hole.uv())), hole.ring(-0.3, -2.0), hole.ring(-0.5, -7.2)],
            dim(GRAPHITE, 1.0, 0.7, 0.3), -hole.out)
        floor(b, hole, hole.uv(-0.5), -7.2, dim(CORE, 0.34, 0.4), (1.0, 0.0))
        for y in np.arange(23.2, 70.0, 2.3):
            vane(near, rear, [(s * y, 70.6), (s * y, 75.3)], stern, -5.9, -7.3, 0.6, CORE, raw=True)
        for j in range(3):
            y = 40.0 + j * 14.4
            guide = [(s * (y - 7.8), 60.0), (s * (y - 5.7), 65.1), (s * y, 72.0), (s * (y + 9.0), 72.4)]
            bar(b, rear, guide, stern, 0.55, back, 4.9, SEAL, pitch=2.6, crown=0.1)
            blade_lens(b, rear, guide, stern, 2.2, 0.35, 3.9)
            strip(car.lamps, rear, guide, TAIL, 1.73, 2.24, stern, slot=1)
    for z in (59.6, 63.4, 67.2):
        vane(b, rear, [(-29.4, z), (0.0, z + 0.2), (29.4, z)], stern, 1.9, back, 0.85, GRAPHITE,
            pitch=4.2)
    high = [(-17.0, 73.4), (0.0, 73.7), (17.0, 73.4)]
    bar(b, rear, high, stern, 0.6, back, 3.4, SEAL, pitch=4.0)
    bar(b, rear, high, stern, 1.7, 0.4, 2.2, BLOOD, pitch=4.0)
    strip(car.lamps, rear, high, TAIL, 1.16, 1.8, stern, slot=1)


def chords(loop, y):
    """The lowest and the highest point of a closed outline at each station across it."""
    p, run = loop[:-1], np.diff(loop, axis=0)
    t = (y[:, None] - p[:, 0]) / np.where(abs(run[:, 0]) < 1e-9, 1e-9, run[:, 0])
    z = np.where((t >= 0.0) & (t <= 1.0), p[:, 1] + t * run[:, 1], np.nan)
    return np.nanmin(z, axis=1), np.nanmax(z, axis=1)


@finely(0.05)
def tunnel(car, outline, skirt, reach):
    """The diffuser opens up to the donor's own ramp instead of ending at a wall."""
    b, rear = car.body, car.views["rear"]
    m = Mouth(rear, outline, skirt, 3.1)
    lip(b, m, 2.3, reach, corner=30.0)
    roll = m.uv(scale=0.885)

    def ramp(q):
        # Nothing goes further forward than the back of the tyres.
        return np.maximum(over(rear, q, -60.0, skirt, 0.7, 2.2), 177.2 - skirt(q[..., 0], q[..., 1]))

    edge = m.uv(scale=0.872)
    # The donor's flat undertray ends in this mouth, higher than the lower lip. The new floor covers it.
    x = np.arange(-222.0, -205.0, 0.1)
    tray = car.views["top"].at(x[:, None], edge[:, 0], 12.0, 22.0)
    low, laid = edge[:, 1] < 26.0, tray > 0.0
    level, end = np.median(tray[laid]) + 0.35, 0.35 - x[laid.any(1)].min()
    on = low & laid.any(0)
    on |= low & (np.roll(on, 1) | np.roll(on, -1))
    sill = edge.copy()
    sill[on, 1] = np.maximum(sill[on, 1], level)
    # The walls run on through the ramp behind them.
    deep = np.min([ramp(m.mid + (sill - m.mid) * k) for k in (1.0, 0.97, 0.93, 0.88)], axis=0) - 0.5
    first = np.where(on, end - skirt(*sill.T), mix(2.0, deep, 0.35))
    # A step up to the new floor below, a slope inwards everywhere else. Each faces its own way.
    b.grid([m.put(roll, proud(m, roll, 2.1, 30.0)), m.put(sill, first)], dim(SEAL, 1.0, 1.5),
        rear.normal - m.out)
    b.grid([m.put(sill, first), m.put(sill, deep)], dim(SEAL, 1.5, 1.2), -m.out)
    y = np.linspace(edge[:, 0].min() + 0.3, edge[:, 0].max() - 0.3, 45)
    bottom, top = chords(edge, y)
    bottom = np.where(abs(y) < abs(edge[on, 0]).max(), np.maximum(bottom, level - 0.4), bottom)
    q = vec(y, bottom + (top - bottom) * np.linspace(0.0, 1.0, 11)[:, None])
    d = ramp(q)
    q[0, :, 1] -= 0.9
    q[-1, :, 1] += 0.9
    q[:, 0, 0] -= 0.9
    q[:, -1, 0] += 0.9
    thin(b, m.put(q, d), dim(SEAL, *([1.5] * 11)), rear.normal, 0, 0.6)


def rear_vent(car, s):
    """A framed outlet on closed metal, with fins that stand clear of its floor."""
    b, near, rear = car.body, Near(car.body), car.views["rear"]
    y, z = np.meshgrid(np.linspace(36.0, 74.0, 12), np.linspace(40.4, 51.4, 7))
    x = rear.at(s * y, z)
    terms = lambda y, z: np.stack(np.broadcast_arrays(1.0, abs(y), y * y, z, z * z, abs(y) * z), axis=-1)
    fit = np.linalg.lstsq(terms(y.ravel(), z.ravel()), x.ravel(), rcond=None)[0]
    datum = lambda y, z: terms(y, z) @ fit
    t = np.linspace(0.0, 2.0 * np.pi, 45)
    loop = np.stack([np.sign(np.cos(t)) * abs(np.cos(t)) ** 0.42 * 20.2,
        np.sign(np.sin(t)) * abs(np.sin(t)) ** 0.42 * 6.1], -1)
    m = Mouth(rear, loop[:-1] + [s * 55.0, 45.8], datum, 2.2, spline=False)
    b.grid([m.ring(0.35, -1.6), m.ring(0.4, 1.4), m.ring(0.05, 2.7), m.ring(-0.55, 3.1),
        m.ring(-1.15, 2.8)], CARBON, m.out + 0.6 * rear.normal)
    foot = m.uv(-1.7)
    b.grid([m.ring(-1.15, 2.8), m.ring(-1.45, 1.6), m.put(foot, over(rear, foot, 0.0, datum, 0.3))],
        dim(GRAPHITE, 1.0, 0.7, 0.35), -m.out)
    floor(b, m, foot, 0.0, dim(CORE, 0.26, 0.3, 0.3), (1.0, 0.55, 0.0), 0.3)
    for k in range(9):
        y = s * (55.0 + (k - 4) * 4.05)
        tall = 4.3 if 0 < k < 8 else 3.7
        vane(b, rear, [(y - 0.7 * s, 45.8 - tall), (y, 45.8), (y + 0.7 * s, 45.8 + tall)], datum, 2.2,
            0.35, 0.8, GRAPHITE, rake=1.0 * s, pitch=4.4)
