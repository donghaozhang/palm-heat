"""Sable 88. Fixed quad optics, smooth wedge bonnet, sunset bands and a low Kamm tail."""

import numpy as np
import vespera
from bake import ALLOY, AMBER, BLOOD, CARBON, EDGE, RED, SATIN, SEAL, TAIL, oval, vec
from fittings import bridge, flange, flanks, grille, panel, pipe, rim_cell, strip, tailpipe
from racecraft import blade, diffuser, half_span, ladder, scoop, slab

BRONZE = (0.55, 0.264, 0.093, 0.21, 0.75)
SUN = (0.98, 0.44, 0.083, 0.2, 0.27)
FLARE = (0.96, 0.089, 0.048, 0.21, 0.26)
PINK = (0.575, 0.026, 0.153, 0.21, 0.26)


def lamps(car):
    """The registration remains between the two independent light clusters.
    A fixed lens array eliminates the need for a bonnet actuator."""
    b, nose, top = car.body, car.views["nose"], car.views["top"]

    def face(y, z):
        return (
            221.46
            - 0.00036 * y * y
            - 0.0122 * np.maximum(0.0, 35.0 - z) ** 2
            - 0.036 * np.maximum(0.0, z - 39.0) ** 2
        )

    pipe(
        b,
        nose,
        oval(32, 0.2) * [17.98, 6.09] + [0.0, 33.54],
        CARBON,
        0.9,
        1.17,
        lambda y, z: 218.84 + 0.188 * (z - 34.0),
    )
    # A folded undertray with ends that turn up the sides of the nose.
    tip, _ = blade(
        b,
        half_span(
            [
                [0.0, 229.0, 196.0, 15.8, 1.33, 3.72],
                [29.0, 227.0, 193.0, 16.0, 1.2, 3.52],
                [62.0, 224.0, 187.0, 16.1, 1.6, 3.52],
                [73.0, 217.0, 170.0, 16.5, 2.22, 3.65],
                [83.0, 188.0, 155.0, 18.9, 2.2, 3.6],
            ]
        ),
    )
    b.tube(tip, 0.54, BRONZE, 6)
    grille(
        b,
        nose,
        (0.0, 22.01),
        (31.0, 4.14),
        0.38,
        lambda y, z: 217.0 - 0.0058 * y * y + 0.22 * (z - 22.0),
        11,
        2,
        0.8,
    )
    for s, _, side in flanks(car):
        scoop(
            b,
            nose,
            [
                (s * y, z)
                for y, z in [
                    (20.1, 29.5),
                    (20.6, 40.5),
                    (25.0, 42.6),
                    (66.5, 42.0),
                    (71.4, 38.8),
                    (70.8, 28.2),
                    (65.0, 26.9),
                    (24.4, 27.0),
                ]
            ],
            face,
            SEAL,
            reach=14.0,
            lip=2.42,
        )
        # Deep rectangular glass units with inset chrome bezels and fine
        # moulded ribs. The guides themselves are on the running-light bus.
        for y in (32.4, 51.9):
            p = nose.xyz(s * y, 34.47, face(s * y, 34.47) + 1.37)
            rim_cell(car, p, [1.0, s * 0.019, 0.055], 8.61, ALLOY, ratio=0.573, power=0.32, n=24)
            for dy in (-3.1, 0.0, 3.1):
                v = s * (y + dy)
                strip(b, nose, [(v, 31.93), (v, 37.0)], BRONZE, 0.28, 2.68, face, pitch=1.28)
        for j in range(4):
            u = s * (62.7 + j * 1.39)
            strip(b, nose, [(u, 30.42), (u, 38.8)], AMBER, 1.14, 1.22, face)
        grille(
            b,
            nose,
            (s * 52.0, 21.39),
            (14.4, 3.86),
            0.31,
            lambda y, z: 214.89 + 0.24 * (z - 22.0),
            4,
            2,
            0.67,
        )
        bridge(
            b,
            [
                [179.0, s * 78.0, 20.5, 1.4, 4.8],
                [196.0, s * 75.0, 21.7, 2.75, 5.7],
                [212.0, s * 70.0, 23.0, 3.4, 6.1],
                [219.5, s * 66.0, 23.0, 1.9, 5.01],
            ],
            CARBON,
            n=10,
        )
        # The long quarter-light bevel ends ahead of the wheel arch.
        strip(
            b,
            top,
            [(117.0, s * 71.9), (148.0, s * 70.4), (176.0, s * 69.38), (199.0, s * 67.26)],
            BRONZE,
            0.81,
            0.34,
        )
        # Two banks of thin, period-correct cooling slots run inboard.
        for k in range(5):
            x = 125.0 + 5.16 * k
            strip(
                b,
                top,
                [(x, s * (15.0 + k * 1.03)), (x + 0.72, s * 32.5), (x + 1.8, s * 45.0)],
                SEAL,
                2.45,
                0.39,
                pitch=2.0,
            )
            strip(
                b,
                top,
                [(x + 0.4, s * (16.2 + k)), (x + 1.0, s * 32.0), (x + 1.94, s * 43.8)],
                EDGE,
                0.51,
                0.57,
                pitch=2.15,
            )
    # A small faceted bonnet badge sits exactly on the measured centreline.
    panel(b, top, oval(22, 0.28) * [3.1, 2.46] + [197.0, 0.0], BRONZE, 0.39, steps=3)
    strip(b, top, [(195.1, -1.59), (198.51, 0.0), (195.1, 1.59)], SEAL, 0.93, 0.66, pitch=0.47)


def tail(car):
    b, top, back = car.body, car.views["top"], car.views["rear"]
    # An enclosed tray with folded horizontal blades; terminate it just
    # in front of the two foam pads carrying the full-width lip.
    opening = oval(52, 0.25) * [48.0, 34.3] + [-131.0, 0.0]
    panel(b, top, opening, SEAL, 0.47, steps=9)
    pipe(b, top, opening, CARBON, 0.74, 1.01)
    for j in range(8):
        x = -89.2 - 11.66 * j
        y = np.linspace(-32.8, 32.8, 14)
        profile = []
        for dx, dz in [(4.0, 0.6), (4.4, 1.2), (-2.36, 4.11), (-3.76, 4.19), (-4.35, 3.6), (-4.53, 0.8)]:
            profile.append(top.skin(vec(x + dx, y), dz))
        b.grid(profile, SATIN, [-0.16, 0.0, 1.0])
        b.tube(profile[3], 0.24, EDGE, n=5)
    for y in (-29.0, 0.0, 29.0):
        bridge(
            b,
            [[-178.0, y, 83.2, 1.13, 3.6], [-131.0, y, 84.0, 1.31, 4.65], [-85.0, y, 84.4, 0.98, 4.01]],
            CARBON,
            n=10,
        )
    # Continuous deck lip. The underside spans the shadow gap between pads.
    _, hem = blade(
        b,
        half_span(
            [
                [0.0, -189.0, -234.0, 82.1, 10.3, 6.6],
                [39.0, -189.0, -234.0, 82.3, 10.1, 6.7],
                [73.0, -184.0, -228.0, 84.0, 8.75, 6.4],
                [86.0, -183.0, -217.0, 82.3, 7.45, 5.09],
            ]
        ),
        CARBON,
        slot=1,
        camber=0.03,
    )
    b.tube(hem, 0.74, SEAL, 7)
    for s, _, side in flanks(car):
        slab(
            b,
            side,
            [(-184.0, 81.0), (-203.0, 77.0), (-216.0, 77.6), (-216.0, 86.0), (-198.0, 87.0)],
            67.1,
            12.6,
            CARBON,
        )

        def datum(y, z):
            return 221.26 - 0.000136 * y * y

        scoop(
            b,
            back,
            [
                (s * y, z)
                for y, z in [
                    (17.8, 48.5),
                    (18.1, 66.0),
                    (23.0, 68.0),
                    (83.0, 68.0),
                    (87.0, 65.0),
                    (87.0, 51.0),
                    (83.0, 48.0),
                    (24.0, 47.8),
                ]
            ],
            datum,
            CARBON,
            lip=1.82,
            pitch=2.7,
        )
        for k in range(3):
            y = 30.2 + k * 19.44
            uv = oval(24, 0.29) * [9.12, 6.79] + [s * y, 58.1]
            panel(b, back, uv, BLOOD, 0.51, datum, steps=3)
            pipe(b, back, uv, SATIN, 0.91, 0.44, datum, sides=5)
            for z in (54.65, 58.04, 61.43):
                rail = [(s * (y - 7.64), z), (s * y, z + 0.07), (s * (y + 7.64), z)]
                strip(b, back, rail, RED, 2.37, 0.91, datum, pitch=2.2)
                strip(car.lamps, back, rail, TAIL, 0.82, 1.15, datum, pitch=2.1, slot=1)
        for z, ink in [(54.71, ALLOY), (58.1, AMBER), (61.49, AMBER)]:
            strip(b, back, [(s * 79.0, z), (s * 84.6, z)], ink, 2.29, 1.0, datum)
        bridge(
            b,
            [
                [-205.0, s * 83.0, 42.3, 3.62, 2.55],
                [-220.0, s * 82.0, 41.6, 3.75, 2.07],
                [-224.0, s * 72.0, 41.2, 2.61, 1.8],
                [-223.0, s * 19.0, 41.21, 2.75, 1.82],
            ],
            SEAL,
            n=10,
        )
        for y in (52.0, 64.8):
            tailpipe(b, [-218.0, s * y, 30.7], [-1.0, s * 0.047, 0.026], 5.84, 0.82, True)
    pipe(b, back, oval(32, 0.21) * [16.46, 8.64] + [0.0, 51.0], CARBON, 0.94, 1.2, lambda y, z: 220.55)
    rail = [(-17.6, 64.9), (0.0, 65.3), (17.6, 64.9)]
    strip(b, back, rail, BLOOD, 2.72, 1.37, lambda y, z: 220.16)
    strip(car.lamps, back, rail, TAIL, 1.31, 1.68, lambda y, z: 220.16, slot=1)

    def base(y, z):
        return 213.25 + 0.82 * (z - 35.0) - 0.00093 * y * y

    scoop(
        b,
        back,
        [
            (-73.0, 27.0),
            (-69.0, 37.0),
            (0.0, 39.0),
            (69.0, 37.0),
            (73.0, 27.0),
            (61.0, 21.0),
            (0.0, 21.0),
            (-61.0, 21.0),
        ],
        base,
        reach=20.0,
        lip=2.34,
        pitch=3.6,
    )
    ladder(b, back, base, [(-41.0, 41.0, z, 0.0) for z in (26.4, 30.0, 33.6)])
    diffuser(b, car, [15.0, 34.0], -173.0, lambda y: -214.0, 16.0, 28.0)


def fit(car):
    vespera.chassis(car)
    b = car.body
    for s, door, side in flanks(car):
        flange(b, side, 113.78, 33.22, 16, 161, SEAL, -0.39, 1.92, (18.5, 18.3, 12.6))
        flange(b, side, -135.60, 33.22, 12, 164, SEAL, -0.33, 1.92, (18.3, 27.1, 0.0))

        def flank(x, z):
            return 94.23 - 0.051 * (x + 35.0) - 0.006 * (z - 54.0) ** 2

        scoop(
            b,
            side,
            [
                (-88.0, 44.0),
                (-86.0, 60.0),
                (-80.0, 63.0),
                (-41.0, 61.0),
                (-37.1, 58.0),
                (-37.3, 43.0),
                (-42.0, 40.0),
                (-82.0, 40.0),
            ],
            flank,
            lip=2.21,
        )
        # Extend the sunset bands onto the door as separate, moving pieces.
        for j, ink in enumerate((PINK, FLARE, SUN)):
            z = 45.72 + j * 5.18
            strip(b, side, [(-84.0, z + 0.9), (-63.0, z), (-37.46, z)], ink, 2.27, 1.76, flank)
            strip(
                door,
                side,
                [(-32.0, z), (3.0, z - 1.0), (32.0, z - 2.0), (59.0, z - 0.4)],
                ink,
                2.12,
                0.51,
                pitch=1.63,
            )

        # Wrap the tail lamp around the corner of the pressed quarter.
        # Finish the garnish above the wheel opening, away from the tread.
        def corner(x, z):
            return 88.86 + 0.147 * (x + 218.0) - 0.00099 * (x + 195.0) ** 2 - 0.012 * (z - 58.0)

        scoop(
            b,
            side,
            [
                (-218.0, 51.0),
                (-183.0, 51.0),
                (-168.7, 52.0),
                (-159.0, 63.9),
                (-169.0, 66.0),
                (-216.0, 65.85),
            ],
            corner,
            SEAL,
            reach=5.0,
            lip=1.12,
            pitch=3.05,
        )
        for j, ink in enumerate((RED, AMBER, AMBER)):
            z = 54.48 + 3.84 * j
            strip(
                b,
                side,
                [(-216.0, z), (-205.0, z), (-186.0, z), (-172.0 + j * 3.4, z)],
                ink,
                1.38,
                0.86,
                corner,
                pitch=2.2,
            )

        def port(x, z):
            return 89.7 - 0.024 * (x - 68.0) - 0.029 * (z - 61.0) - 0.0022 * (z - 61.0) ** 2

        scoop(
            b,
            side,
            [(66.8, 54.0), (77.0, 51.7), (84.0, 56.0), (90.0, 70.0), (85.0, 74.0), (67.0, 73.0)],
            port,
            reach=6.0,
            lip=1.4,
        )
        ladder(
            b,
            side,
            port,
            [(69.0, w, 55.4 + j * 3.72, 0.58) for j, w in enumerate([79.0, 82.0, 84.0, 86.0, 87.0])],
        )
    lamps(car)
    tail(car)
