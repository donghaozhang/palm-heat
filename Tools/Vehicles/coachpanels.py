"""Loft replacement surrounds through cross sections of a measured car.

Tangential surfaces (gutter to screen, quarter to haunch) benefit from a
regular lattice instead of a fan of triangles. A one-sided fairing pass
can bridge the recesses between old ribs without following the ditches.
"""

import numpy as np

from bake import CARBON, SEAL, sample_path


def fair_envelope(h, rounds=5):
    """Smooth, but never cut back through the measured shoulder."""

    def fair(q):
        lead = 2 * q[:1] - q[1:2]
        trail = 2 * q[-1:] - q[-2:-1]
        padded = np.concatenate((lead, q, trail))
        return 0.25 * padded[:-2] + 0.50 * q + 0.25 * padded[2:]

    values = h.copy()
    for _ in range(rounds):
        values = np.maximum(h, fair(fair(values).T).T)
    return values


def formed(
    part,
    view,
    sections,
    colour=CARBON,
    *,
    side=1,
    cross=False,
    span=8,
    pitch=1.3,
    lift=0.48,
    beneath=2.0,
    bead=0.0,
    slot=0,
    limits=(0.0, 300.0),
    datum=None,
    crown=0.0,
    rounds=6,
):
    """Mould a closed panel with recessed returns. Each station gives
    (along, inner, outer), in cm, either across or along this view.
    """
    a, b, c = sample_path(sections, pitch).T
    if (c <= b).any():
        raise ValueError("crossed panel rails")
    t = np.linspace(0.0, 1.0, span + 1)[None, :]
    across = b[:, None] + (c - b)[:, None] * t
    along = np.broadcast_to(a[:, None], across.shape)
    x, y = (across, along) if cross else (along, across)
    y = side * y
    if datum is None:
        h = view.at(x, y, *limits)
        good = h >= limits[0]
        # Small gaps between adjoining panels are normal. Never span an
        # unsupported panel by extrapolating from a remote point.
        if not good.all():
            if not good.any(axis=1).all() or good.mean() < 0.81:
                raise ValueError(f"unseated fairing at {sections[0]}")
            for row, ok in zip(h, good):
                if not ok.all():
                    row[~ok] = np.interp(np.flatnonzero(~ok), np.flatnonzero(ok), row[ok])
        h = fair_envelope(h, rounds)
    else:
        h = datum(x, y)
    q = view.xyz(x, y, h + lift + 4.0 * crown * t * (1.0 - t))
    part.grid(q, colour, view.normal, slot)
    rim = np.concatenate([q[:, 0], q[-1, 1:], q[-2::-1, -1], q[0, -2::-1]])
    if beneath:
        direction = rim - rim.mean(0)
        planar = direction - (direction @ view.normal)[:, None] * view.normal
        part.grid([rim - beneath * view.normal, rim], colour, planar, slot)
    if bead:
        part.tube(rim + 0.06 * view.normal, bead, SEAL, 6, up=view.normal)
    return q


def rib(part, points, depth, width, colour, highlight=None):
    """Draw a folded, tapered horizontal blade through a pair of rails."""
    front = np.asarray(points)
    edge = np.asarray(depth)
    lip = np.asarray(width)
    rows = [
        front - edge,
        front - 0.12 * edge + 0.025 * lip,
        front + 0.085 * lip,
        front + lip,
        front + 1.07 * lip - 0.16 * edge,
        front + lip - edge,
    ]
    centre = np.mean(rows, axis=0)
    part.grid(rows, colour, np.asarray(rows) - centre)
    if highlight is not None:
        part.tube(rows[3], 0.088, highlight, 5)
    for i, s in [(0, -1), (-1, 1)]:
        ring = np.stack(rows)[:, i]
        part.cap(np.vstack((ring, ring[0])), colour, s * (front[-1] - front[0]))
