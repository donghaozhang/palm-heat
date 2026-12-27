"""Cinder R. Central ram-air spine, multi-plane floor and sprint brake ducts."""

import numpy as np
import scythe
from bake import ALLOY, AMBER, BLOOD, CARBON, EDGE, LIGHT, RED, SATIN, SEAL, TAIL, oval, vec, curve
from fittings import Slope, bridge, flange, flanks, grille, light_box, pipe, rim_cell, strip, tailpipe
from racecraft import blade, diffuser, half_span, ladder, scoop, slab

COPPER = (0.78, 0.22, 0.043, 0.24, 0.71)
VERMILION = (0.56, 0.025, 0.009, 0.18, 0.39)


def spine(car):
    b, front = car.body, car.views["nose"]
    # Seal the base against the original ram duct, with a narrow keel winding
    # down to the centre of the engine cover. It ends before the air brake.
    x, base, rise, span = curve(
        [
            (2.0, 105.0, 119.0, 14.0),
            (-2.0, 104.0, 120.0, 14.6),
            (-20.0, 104.0, 119.7, 14.4),
            (-39.0, 100.0, 116.4, 11.4),
            (-62.0, 95.0, 111.0, 8.9),
            (-88.0, 89.0, 103.0, 6.1),
            (-115.0, 81.0, 93.0, 4.6),
            (-132.0, 77.0, 81.0, 2.71),
        ],
        4,
    ).T
    u, v = oval(32, 0.5).T
    pts = vec(
        x[:, None], span[:, None] * u, (base + rise)[:, None] * 0.5 + (rise - base)[:, None] * v * 0.5
    )
    b.grid(pts, CARBON, pts - pts.mean(1, keepdims=True))
    b.cap(pts[-1], CARBON, [-1.0, 0.0, 0.0])
    b.cap(pts[0], SEAL, [1.0, 0.0, 0.0])
    grille(b, front, (0.0, 112.9), (12.95, 5.45), 0.42, lambda y, z: 2.24 - 0.0074 * y * y, 8, 1, 0.89)
    # A centre-plane fin has no lateral offset. Two slim metallic rivet lines
    # follow the foot where it joins the bodywork.
    slab(
        b,
        car.views["right"],
        [
            (-61.0, 107.0),
            (-68.0, 111.8),
            (-90.0, 114.6),
            (-122.0, 116.6),
            (-151.0, 114.4),
            (-161.0, 105.0),
            (-178.0, 77.0),
            (-177.0, 69.0),
            (-138.0, 76.0),
            (-109.0, 85.0),
        ],
        0.0,
        2.75,
        CARBON,
        pitch=2.65,
    )
    for s, _, side in flanks(car):
        strip(
            b,
            side,
            [(-73.0, 111.58), (-107.0, 114.0), (-143.0, 113.82), (-155.0, 109.55), (-169.0, 87.0)],
            VERMILION,
            2.11,
            0.21,
            lambda x, z: 1.38,
        )
        for i in range(3):
            a = -109.0 - i * 11.3
            strip(b, side, [(a, 108.5), (a - 8.0, 94.0)], COPPER, 3.0, 0.26, lambda x, z: 1.38)
        b.tube(
            np.stack([x, s * span * 0.82, 0.24 * base + 0.76 * rise], axis=1), 0.65, EDGE, 7, up=[0, 0, 1]
        )


def dam(car):
    b, front, top = car.body, car.views["nose"], car.views["top"]

    def keel(y, z):
        return 232.8 - 0.00825 * y * y - 0.064 * (z - 34.0)

    # Splitter follows the broken planform of the two corner dams. Unlike a
    # paint line, both tiers cast and receive shadows on the duct floor.
    edge, _ = blade(
        b,
        half_span(
            [
                [0.0, 241.0, 213.0, 13.4, 4.4, 2.6],
                [28.0, 236.0, 196.0, 12.0, 2.9, 2.6],
                [49.0, 228.0, 191.0, 10.1, 2.6, 2.9],
                [73.0, 218.0, 176.0, 9.5, 3.1, 2.5],
                [93.0, 199.0, 166.0, 11.0, 5.0, 2.8],
                [101.0, 184.0, 167.0, 14.8, 4.6, 2.0],
            ]
        ),
    )
    b.tube(edge, 0.45, COPPER, 6)
    scoop(
        b,
        front,
        [
            (-33.0, 18.7),
            (-30.0, 29.9),
            (-11.0, 34.0),
            (11.0, 34.0),
            (30.0, 29.9),
            (33.0, 18.7),
            (0.0, 17.3),
        ],
        keel,
        reach=44.0,
        lip=2.25,
        pitch=2.35,
    )
    ladder(
        b,
        front,
        keel,
        [(-w, w, z, 0.0) for w, z in [(29.0, 21.0), (28.0, 24.0), (26.0, 27.0), (14.0, 30.0)]],
    )
    bridge(
        b,
        [[193.0, 0.0, 29.0, 1.3, 13.0], [229.0, 0.0, 26.0, 1.44, 10.3], [234.0, 0.0, 25.0, 0.87, 9.2]],
        CARBON,
        n=10,
    )
    for s, _, side in flanks(car):

        def cheeks(y, z):
            return 224.52 - 0.65 * (abs(y) - 48.0) - 0.005 * (abs(y) - 57.0) ** 2 + 0.03 * (z - 27.0)

        scoop(
            b,
            front,
            [
                (s * y, z)
                for y, z in [
                    (43.0, 22.7),
                    (49.0, 32.6),
                    (76.0, 38.0),
                    (84.0, 34.0),
                    (78.0, 20.0),
                    (61.0, 16.7),
                    (48.0, 17.9),
                ]
            ],
            cheeks,
            reach=lambda y, z: np.minimum(42.0, cheeks(y, z) - 165.8),
            pitch=2.77,
            lip=2.33,
            slot=1,
        )
        for j in range(6):
            y = 51.0 + j * 4.89
            strip(
                b,
                front,
                [(s * (y - 2.0), 20.1), (s * (y + 2.0), 31.3 + j * 0.65)],
                SATIN,
                1.26,
                1.14,
                cheeks,
            )
        for z in (21.0, 29.5):
            bridge(
                b,
                [
                    [165.0, s * 99.0, z + 12.5, 1.45, 0.72],
                    [175.0, s * 99.7, z + 7.4, 5.66, 0.97],
                    [192.0, s * 93.0, z + 2.73, 6.1, 0.92],
                    [208.0, s * 81.0, z - 1.0, 2.9, 0.81],
                ],
                CARBON,
                n=10,
            )
        slab(
            b,
            side,
            [(164.0, 23.0), (165.0, 39.0), (173.0, 39.0), (190.0, 29.0), (194.0, 15.1), (174.0, 15.0)],
            99.75,
            1.56,
        )
        strip(
            b, side, [(166.0, 35.5), (178.0, 31.2), (190.0, 24.6)], COPPER, 1.15, 0.6, lambda x, z: 100.58
        )

        # The extractor ramps bridge a hole in the side of the old headlight
        # bucket. The rails follow the fender; the throat below is closed.
        def arch(x, y):
            # Bound both shoulders at full lock by the outer corner sphere
            # plus a margin for rounding and chords in the street mesh.
            cross = (x - 125.523) ** 2 + (abs(y) - 82.574) ** 2
            return 36.0 + np.sqrt(np.maximum(0.0, 38.85**2 - cross))

        def shoulder(x, y):
            back = 74.89 - 0.139 * (x - 101.0) - 0.00212 * (x - 104.0) ** 2 + 0.099 * (abs(y) - 56.0)
            seam = 71.67 - 0.15 * (x - 130.0) - 0.0009 * (x - 130.0) ** 2 - 0.16 * (abs(y) - 42.0)
            profile = np.maximum(back, seam - 0.225 * np.maximum(0.0, 134.0 - x))
            return np.maximum(profile, arch(x, y) + 0.87)

        scoop(
            b,
            top,
            [
                (x, s * y)
                for x, y in [
                    (87.0, 58.0),
                    (104.0, 50.0),
                    (130.0, 43.0),
                    (159.0, 34.7),
                    (177.0, 38.5),
                    (164.0, 49.7),
                    (149.0, 60.0),
                    (132.0, 67.6),
                    (121.0, 69.0),
                    (105.0, 69.0),
                    (91.0, 65.0),
                ]
            ],
            shoulder,
            reach=lambda x, y: np.minimum(13.5, shoulder(x, y) - arch(x, y)),
            pitch=3.09,
            lip=2.1,
            slot=1,
        )
        for j in range(6):
            u = 99.0 + j * 9.38
            strip(
                b,
                top,
                [
                    (u + 4.6, s * (55.5 - j * 1.84)),
                    (u, s * (63.0 + min(3.0, j * 2.0) - max(0.0, (j - 3) * 4.37))),
                ],
                EDGE,
                1.28,
                1.3,
                shoulder,
                pitch=1.5,
            )
        # Sweep two luminous blades up the fenders, with twin inset square
        # projectors tucked behind each return.
        view = Slope(181.0, 57.0, 33.0, s)

        def lens(u, v):
            return 4.69 - 0.192 * (v - 65.0) + 0.02 * u - 0.004 * u * u - 0.0038 * u * (v - 74.0)

        light_box(
            b,
            view,
            [
                (19.0, 51.0),
                (12.0, 52.0),
                (1.0, 62.0),
                (-14.0, 77.0),
                (-20.0, 87.0),
                (-12.0, 89.0),
                (2.0, 86.0),
                (14.0, 80.0),
                (19.0, 67.0),
            ],
            lens,
            EDGE,
        )
        for u, v, r in [(9.8, 68.9, 3.54), (2.4, 78.3, 3.65)]:
            rim_cell(
                car,
                view.xyz(u, v, lens(u, v) + 1.21),
                view.normal + [0.08, 0.12 * s, 0.02],
                r,
                SATIN,
                ratio=0.81,
                power=0.47,
                n=16,
            )
        for guide in [
            [(15.6, 55.7), (7.9, 61.6), (-4.2, 73.6), (-14.8, 85.6)],
            [(15.6, 55.7), (16.2, 63.8), (15.7, 70.7), (11.8, 78.4), (6.0, 82.1)],
        ]:
            strip(b, view, guide, ALLOY, 1.9, 1.18, lens)
            strip(car.lamps, view, guide, LIGHT, 0.84, 1.48, lens)
        for k in range(3):
            x = -2.0 - k * 2.6
            strip(b, view, [(x, 81.0 + k), (x + 0.57, 85.34 + k * 0.3)], AMBER, 1.16, 1.26, lens)


def rear(car):
    b, back = car.body, car.views["rear"]

    def cross(y, z):
        return 223.38 - 0.00265 * y * y + 0.0041 * np.maximum(0.0, abs(y) - 56.0) ** 2 - 0.26 * (z - 55.0)

    scoop(
        b,
        back,
        [(-18.0, 50.0), (-15.0, 64.1), (0.0, 65.6), (15.0, 64.1), (18.0, 50.0), (0.0, 47.0)],
        lambda y, z: 224.21 - 0.012 * y * y,
        reach=18.0,
        lip=2.6,
    )
    # Three independent titanium stubs at the centre of the car.
    for y, z, r in [(-10.0, 56.17, 5.06), (0.0, 56.9, 4.24), (10.0, 56.17, 5.06)]:
        tailpipe(b, [-229.15, y, z], [-1.0, y * 0.003, 0.072], r, 1.05, True)
    pipe(b, back, oval(40, 0.23) * [16.68, 8.91] + [0.0, 33.0], SATIN, 0.9, 1.29, lambda y, z: 226.76)
    for s, _, side in flanks(car):

        def arc(y, z):
            return 218.32 - 0.00152 * y * y + 0.021 * np.maximum(abs(y) - 69.0, 0.0) ** 2

        scoop(
            b,
            back,
            [
                (s * y, z)
                for y, z in [
                    (19.0, 61.0),
                    (32.0, 65.9),
                    (58.0, 67.9),
                    (82.0, 74.86),
                    (86.0, 70.9),
                    (84.0, 62.0),
                    (63.0, 59.8),
                    (31.0, 60.1),
                ]
            ],
            arc,
            reach=19.0,
            lip=2.08,
            roll=0.938,
        )
        for j in range(6):
            y = 29.0 + j * 9.45
            a = [(s * (y - 5.0), 61.7), (s * (y + 1.65), 62.4), (s * (y + 5.32), 64.2 + 0.275 * j * j)]
            strip(b, back, a, RED, 2.16, 1.01, arc)
            strip(car.lamps, back, a, TAIL, 1.06, 1.38, arc, slot=1)
        grille(b, back, (s * 48.0, 52.7), (24.4, 4.36), 0.46, cross, 11, 1, 0.74)
        # A small marker tucked under the brake fence with a bright red stem.
        strip(b, back, [(s * 67.0, 43.0), (s * 74.0, 42.0), (s * 79.0, 39.0)], BLOOD, 2.13, 0.79, cross)
        strip(
            car.lamps,
            back,
            [(s * 67.0, 43.0), (s * 74.0, 42.0), (s * 79.0, 39.0)],
            TAIL,
            0.76,
            0.98,
            cross,
            slot=1,
        )
        bridge(
            b,
            [
                [-202.0, s * 64.0, 23.0, 6.0, 2.5],
                [-211.0, s * 49.0, 19.0, 5.0, 2.11],
                [-221.0, s * 24.0, 17.0, 3.0, 1.21],
            ],
            CARBON,
            n=10,
        )
    diffuser(b, car, [20.0, 29.8, 40.0, 51.2], -179.0, lambda y: -230.65 + 0.39 * y, 9.4, 26.0)


def fit(car):
    scythe.chassis(car, COPPER)
    b = car.body
    for s, door, side in flanks(car):
        flange(b, side, 125.52, 36, 17, 159, CARBON, 0.25, 2.4, (14.6, 15.2, 13.2))
        flange(b, side, -138.33, 36, 8, 169, CARBON, 0.35, 2.75)

        def shoulder_intake(x, y):
            return 75.04 - 0.284 * (x + 20.0) - 0.37 * (abs(y) - 76.0) - 0.0095 * (x + 27.0) ** 2

        scoop(
            b,
            car.views["top"],
            [
                (x, y * s)
                for x, y in [(-46, 77), (-41, 70), (-24, 67), (-14, 70), (-16, 80), (-29, 86), (-42, 84)]
            ],
            shoulder_intake,
            reach=11.0,
            pitch=3.0,
            lip=1.5,
        )
        for u in (-35.0, -28.0, -21.0):
            strip(
                b,
                car.views["top"],
                [(u - 2.0, 71.0 * s), (u + 1.0, 81.0 * s)],
                SATIN,
                1.78,
                0.9,
                shoulder_intake,
            )

        def duct(x, z):
            return 89.88 - 0.114 * (x + 23.0) + 0.35 * np.maximum(z - 38.0, 0.0)

        scoop(
            b,
            side,
            [
                (-52.0, 30.0),
                (-49.0, 41.0),
                (-35.0, 44.0),
                (-16.0, 42.0),
                (-6.0, 37.0),
                (-8.0, 32.0),
                (-22.0, 28.0),
                (-43.0, 28.0),
            ],
            duct,
            reach=11.0,
            lip=2.8,
        )
        for j in range(5):
            u = -46.0 + j * 6.89
            strip(b, side, [(u, 31.45), (u + 4.9, 40.0)], EDGE, 1.26, 1.14, duct)
        bridge(
            b,
            [
                [-88.0, s * 96.0, 30.0, 0.72, 5.1],
                [-66.0, s * 95.0, 24.0, 1.3, 6.31],
                [-45.0, s * 95.0, 20.0, 1.06, 4.69],
                [-21.0, s * 96.0, 17.4, 0.64, 1.85],
            ],
            CARBON,
        )
        for j in range(3):
            x = -32.0 - j * 7.2
            strip(b, side, [(x, 56.0), (x - 8.2, 72.0)], SATIN, 3.55, 0.55)
        strip(door, side, [(10.0, 55.1), (25.0, 57.2), (49.0, 67.5)], COPPER, 1.24, 0.52)
    spine(car)
    dam(car)
    rear(car)
