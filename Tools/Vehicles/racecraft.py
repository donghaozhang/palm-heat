"""Lofted competition body parts in car coordinates. Dimensions in cm."""

import numpy as np
from bake import CARBON, DEEP, SATIN, SEAL, curve, sample_path, vec, unit
from fittings import panel, place


def scoop(
    b, view, knots, datum, rim=CARBON, throat=DEEP, *, reach=10.0, lip=2.5, pitch=2.2, roll=0.885, slot=0
):
    """Recess a dark floor behind a rolled intake, with returns into the donor skin."""
    loop = sample_path(knots, pitch, True)
    mid = loop[:-1].mean(0)
    ray = view.xyz(*(loop - mid).T, 0.0)

    def ring(scale, d):
        return place(view, mid + scale * (loop - mid), d, datum)

    # Wide skirts may pass over a wheel even though the visible lip
    # misses it. Let their inner edge follow a per-position stop.
    if callable(reach):
        reach = reach(*(mid + 0.98 * (loop - mid)).T)
        if np.any(reach <= 0.0):
            raise ValueError("intake return turned inside out")
    lower = ring(0.98, -reach)
    high = ring(1.0, lip * 0.72)
    b.grid(
        [lower, ring(1.008, 0.18 * lip), high, ring(0.978, lip), ring(roll, lip * 0.92)],
        rim,
        unit(ray) + 0.53 * view.normal,
        slot,
    )
    b.grid(
        [ring(roll, lip * 0.92), ring(roll * 0.95, lip * 0.72), ring(roll * 0.9, 0.05)],
        SATIN,
        -unit(ray) + 0.35 * view.normal,
    )
    panel(b, view, mid + (loop - mid) * roll, throat, 0.18, datum, steps=7)
    return high


def slab(b, view, knots, level, width, ink=CARBON, *, slot=0, pitch=2.4):
    """A two-sided, bevelled plate. Level measures to the middle of its thickness."""
    loop = sample_path(knots, pitch, True)
    mid = loop[:-1].mean(0)

    def ring(scale, h):
        return view.xyz(*(mid + scale * (loop - mid)).T, level + width * h)

    front, back = ring(0.966, 0.5), ring(0.966, -0.5)
    rim = view.xyz(*(loop - mid).T, 0.0)
    b.grid([back, ring(1.0, -0.27), ring(1.0, 0.27), front], ink, rim, slot)
    b.cap(front, ink, view.normal, slot)
    b.cap(back, ink, -view.normal, slot)


def blade(b, sections, colour=CARBON, *, slot=0, camber=0.12):
    """Swept wing from span sections [y, leading x, trailing x, z, rise, thickness].
    The leading edge is rounded, the lower face hollowed, the trailing edge blunt.
    """
    y, fore, aft, z, rise, height = curve(sections, 5).T
    if (np.diff(y) <= 0).any() or ((fore - aft) * (fore[0] - aft[0]) <= 0).any() or (height <= 0).any():
        raise ValueError("inverted aerofoil")
    t = (1 - np.cos(np.linspace(0.0, np.pi, 17))) * 0.5
    thick = 1.25 * (0.04 + 1.9 * np.sqrt(t) * (1.0 - t) + 0.05 * t)
    x = fore[:, None] + t * (aft - fore)[:, None]
    mid = z[:, None] + rise[:, None] * t - 4 * camber * height[:, None] * t * (1.0 - t)
    top = vec(x, y[:, None], mid + 0.5 * height[:, None] * thick)
    bottom = vec(x, y[:, None], mid - 0.5 * height[:, None] * thick)
    outline = np.concatenate([top, bottom[:, ::-1], top[:, :1]], axis=1)
    b.grid(top, colour, [0, 0, 1], slot)
    b.grid(bottom, colour, [0, 0, -1], slot)
    for i, d in [(0, 1), (-1, -1)]:
        b.grid([top[:, i], bottom[:, i]], colour, [np.sign(fore[0] - aft[0]) * d, 0.0, 0.0], slot)
    b.cap(outline[0], colour, [0, -1, 0], slot)
    b.cap(outline[-1], colour, [0, 1, 0], slot)
    return top[:, 0], top[:, -1]


def half_span(rows):
    return [[-row[0], *row[1:]] for row in rows[:0:-1]] + rows


def ladder(b, view, datum, bars, *, ink=SATIN, step=1.1, span=1.27):
    """Fold the leading edges of the cooling vanes over their dark cores."""
    for a, c, z, dz in bars:
        t = np.linspace(0.0, 1.0, max(4, int(abs(a - c) / 3.4)))
        u = a + t * (c - a)
        v = z + t * dz
        edge = view.xyz(u, v + span * 0.45, datum(u, v) + step)
        back = view.xyz(u, v - span * 0.52, datum(u, v) + 0.24)
        b.grid(
            [back, edge - [0.0, 0.0, 0.21], edge, edge - view.normal * 0.62],
            ink,
            view.normal + [0, 0, 0.25],
        )


def diffuser(b, car, rows, root, tail, bottom, top):
    """Vertical strakes run into the undertray, never below the sill line."""
    for s, side in [(-1, car.views["left"]), (1, car.views["right"])]:
        for y in rows:
            x = tail(y)
            plate = [
                (root, bottom + 2.0),
                (root + 1.0, bottom + 5.0),
                (x + 11.0, top),
                (x + 2.0, top - 0.65),
                (x, top - 4.0),
                (x + 1.0, bottom + 2.0),
                (x + 13.0, bottom),
            ]
            slab(b, side, plate, y, 1.14, SEAL, pitch=3.1)
            b.tube(
                [
                    [x + 12.0, s * y, bottom + 0.22],
                    [x + 3.0, s * y, bottom + 1.48],
                    [x + 1.35, s * y, bottom + 3.4],
                ],
                0.29,
                SATIN,
                5,
                up=side.normal,
            )
