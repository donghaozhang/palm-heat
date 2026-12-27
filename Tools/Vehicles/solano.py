"""Solano LM. Long-distance sports coupe built on the glazed mid-engine platform."""

import numpy as np

import meteora
from bake import ALLOY, AMBER, BLOOD, CARBON, EDGE, IVORY, LIGHT, RED, SATIN, SEAL, TAIL, oval
from fittings import (
    Slope,
    bridge,
    flange,
    flanks,
    grille,
    light_box,
    panel,
    pipe,
    rim_cell,
    strip,
    tailpipe,
)
from coachpanels import formed
from racecraft import blade, diffuser, half_span, ladder, scoop, slab

ORANGE = (0.98, 0.161, 0.007, 0.22, 0.28)
PEARL = (0.86, 0.898, 0.89, 0.16, 0.29)


def number(door, side, sign):
    """Race roundel on the moving leaf. Keep the strokes readable on both sides."""
    x, z = 21.0, 49.0
    for radius, ink, d in [(17.3, SEAL, 0.33), (16.5, PEARL, 0.52)]:
        panel(door, side, oval(56) * radius + [x, z], ink, d, steps=12)
    pipe(door, side, oval(52) * 15.2 + [x, z], CARBON, 0.75, 0.39, sides=5)
    for points in [
        [(-10, 5), (-5.55, 8.4), (-5.1, 3.55), (-6.35, -9.5)],
        [(-1.7, 8.2), (9.4, 8.2), (7.3, 4.3), (0.2, -9.6)],
    ]:
        # Bevel the two ends of each stroke while avoiding oversized mitres.
        for a, c in zip(points, points[1:]):
            strip(door, side, [(x + sign * u, z + v) for u, v in [a, c]], CARBON, 3.55, 1.01, pitch=0.94)
    strip(door, side, [(x - sign * 8, z - 11.3), (x + sign * 6.4, z - 11.3)], ORANGE, 1.13, 1.04)


def wing(car):
    b = car.body
    _, trailing = blade(
        b,
        half_span(
            [
                [0.0, -191.0, -226.0, 119.7, 4.4, 3.3],
                [32.0, -191.0, -225.0, 119.8, 4.5, 3.54],
                [58.0, -195.0, -225.0, 120.5, 4.7, 3.25],
                [84.0, -196.0, -224.0, 122.3, 4.9, 3.0],
            ]
        ),
    )
    b.tube(trailing + [0.0, 0.0, 0.24], 0.4, ORANGE, 7)
    for s, _, side in flanks(car):
        # Real mounting plates on the shoulder of the engine hatch, two
        # independent swan necks. The window between the uprights stays clear.
        slab(
            b,
            car.views["top"],
            [
                (-185, s * 39),
                (-184, s * 46),
                (-203, s * 47),
                (-211, s * 44),
                (-209, s * 40),
                (-198, s * 38),
            ],
            88.0,
            4.1,
            SATIN,
        )
        slab(
            b,
            side,
            [(-206.0, 87), (-191, 86), (-183, 103), (-183, 118), (-190, 118), (-194, 104)],
            42.6,
            2.1,
        )
        slab(
            b,
            side,
            [
                (-190.0, 114.0),
                (-183, 116),
                (-184, 122),
                (-189, 125),
                (-202, 124.8),
                (-204, 122),
                (-197, 119),
            ],
            42.6,
            2.0,
        )
        bridge(
            b,
            [
                [-202.0, s * 42.6, 121.7, 3.7, 1.5],
                [-197.0, s * 42.6, 123.0, 3.7, 1.63],
                [-191.0, s * 42.6, 123.0, 3.2, 1.44],
            ],
            SATIN,
        )
        slab(
            b,
            side,
            [
                (-227.0, 117),
                (-208, 114),
                (-193, 117),
                (-191, 124.5),
                (-195.0, 129),
                (-213, 131.8),
                (-226.0, 132.8),
                (-228.0, 130),
            ],
            84.1,
            1.62,
        )
        strip(
            b,
            side,
            [(-225.0, 129.6), (-203.0, 127.5), (-194.0, 124.7)],
            ORANGE,
            2.0,
            0.25,
            lambda x, z: 84.97,
        )
        for x in (-200.0, -219.0):
            b.turned(
                [x, s * 85.0, 123.0],
                side.normal,
                [(0.0, 0.74), (0.22, 0.72), (0.24, 0.25), (0.09, 0.22)],
                ALLOY,
                10,
            )


def prow(car):
    b = car.body
    top, nose = car.views["top"], car.views["nose"]

    def rad(y, z):
        return 224.3 - 0.00395 * y * y - 0.019 * (z - 32.0) ** 2

    scoop(
        b,
        nose,
        [
            (-46.0, 34.0),
            (-40.0, 37.5),
            (0.0, 38.5),
            (40.0, 37.5),
            (46.0, 34.0),
            (40.0, 23.0),
            (29.0, 19.0),
            (-29.0, 19.0),
            (-40.0, 23.0),
        ],
        rad,
        CARBON,
        reach=14.0,
        lip=2.2,
    )
    for d in (1.0, -1.0):
        ladder(
            b,
            nose,
            rad,
            [
                (d * a, d * c, z, 0.0)
                for a, c, z in [
                    (16.0, 32.0, 23.0),
                    (16.0, 37.0, 26.8),
                    (16.0, 40.0, 30.0),
                    (0.0, 41.0, 33.2),
                ]
            ],
        )
    bridge(
        b,
        [[201.0, 0.0, 22.0, 11.0, 3.4], [216.0, 0.0, 21.0, 14.0, 3.8], [224.0, 0.0, 21.0, 15.5, 4.5]],
        SEAL,
    )
    pipe(b, nose, oval(36, 0.19) * [16.49, 8.69] + [0.0, 21.0], CARBON, 0.63, 1.19, lambda y, z: 224.6)
    lead, lower = blade(
        b,
        half_span(
            [
                [0.0, 236.0, 205.0, 10.8, 3.5, 2.9],
                [27.0, 231.0, 201.0, 11.6, 3.0, 2.6],
                [55.0, 218.0, 188.0, 11.7, 3.6, 2.65],
                [76.0, 202.0, 172.0, 12.9, 3.8, 2.75],
                [89.0, 182.0, 164.0, 15.2, 3.0, 2.56],
            ]
        ),
    )
    # A painted leading edge and a pair of mechanical stays.
    b.tube(lower, 0.27, EDGE, 5)
    b.tube(lead, 0.59, ORANGE, 7)
    for s, _, side in flanks(car):
        b.tube(
            [[229.0, s * 26.0, 11.9], [222.7, s * 28.0, 22.2], [217.5, s * 29.7, 38.1]],
            0.39,
            ALLOY,
            7,
            up=[0, 1, 0],
        )

        def cheek(y, z):
            t = abs(y) - 62.0
            return 210.52 - 0.76 * t - 0.018 * t * t - 0.009 * (z - 37.0) ** 2

        scoop(
            b,
            nose,
            [
                (s * y, z)
                for y, z in [
                    (53, 21),
                    (51, 34),
                    (54, 39.4),
                    (75, 42.4),
                    (81, 39.6),
                    (81, 26.0),
                    (76, 19.6),
                    (59, 18.9),
                ]
            ],
            cheek,
            reach=11.0,
            lip=3.33,
            slot=1,
        )
        ladder(
            b,
            nose,
            cheek,
            [(s * 55.0, s * 77.0, z, 2.3) for z in (23.3, 27.1, 30.9, 34.6)],
            step=1.51,
            span=2.0,
        )
        for h in (18.0, 26.8):
            bridge(
                b,
                [
                    [162.0, s * 90.0, h + 8.4, 0.8, 0.48],
                    [174.0, s * 89.9, h + 3.0, 4.15, 0.82],
                    [188.0, s * 84.0, h, 4.6, 0.67],
                    [201.0, s * 74.0, h - 2.0, 1.15, 0.66],
                ],
                CARBON,
                n=10,
            )
        # Twin white bonnet stripes separated from their contrasting fine keyline.
        for start, end in [(123.0, 215.0), (-39.0, 20.0)]:
            for a, c, ink in [(1.5, 10.0, PEARL), (11.4, 12.9, ORANGE)]:
                formed(
                    b,
                    top,
                    [(start, a, c), ((start + end) * 0.5, a, c), (end, a, c)],
                    ink,
                    side=s,
                    span=3,
                    rounds=1,
                    pitch=2.4,
                    lift=0.19,
                    beneath=0.18,
                )
        # Top exit slots for the cooler, inset within the closed bonnet.
        scoop(
            b,
            top,
            [(x, s * y) for x, y in [(134, 19), (132, 42), (136, 46), (155, 42), (170, 31), (168, 24)]],
            lambda x, y: 78.76 - 0.200 * (x - 130.0) - 0.0019 * (x - 130.0) ** 2,
            lip=1.15,
            reach=3.0,
        )
        for j in range(4):
            x = 138.0 + j * 6.0
            strip(
                b, top, [(x, 22.1 * s + j * 0.9 * s), (x + 2.2, s * (42.0 - j * 1.61))], SATIN, 2.8, 1.35
            )
        # Reuse only the mounting datum of the stock shell, seal the old lens
        # under a smoked wraparound housing, then mount a triple LED stack.
        view = Slope(181.0, 61.0, 35.0, s)

        def plane(u, v):
            return (
                4.03
                - 0.167 * (v - 65.0)
                - 0.0121 * (v - 65.0) ** 2
                - 0.0045 * u * u
                - 0.0086 * u * (v - 68.0)
                + 0.021 * u
            )

        light_box(
            b,
            view,
            [
                (22.0, 52.0),
                (19.0, 50.0),
                (4.0, 51.0),
                (-14.0, 60.0),
                (-21.0, 71.0),
                (-22.0, 82.8),
                (-17.0, 85.0),
                (1.0, 81.8),
                (15.0, 73.0),
                (21.0, 63.0),
            ],
            plane,
            SATIN,
        )
        for u, v, r in [(11.0, 59.5, 4.17), (0.1, 67.2, 4.66), (-10.9, 75.8, 4.1)]:
            p = view.xyz(u, v, plane(u, v) + 1.48)
            rim_cell(car, p, view.normal + [0.02, 0.15 * s, 0.06], r, PEARL, ratio=0.72, power=0.58, n=18)
        for path in [
            [(13.0, 54.1), (6.0, 54.6), (-8.0, 61.0), (-16.0, 68.6), (-18.0, 74.3)],
            [(18.0, 57.0), (17.6, 64.0), (9.1, 72.4), (-4.1, 79.3)],
        ]:
            strip(b, view, path, IVORY, 1.7, 1.09, plane)
            strip(car.lamps, view, path, LIGHT, 0.87, 1.32, plane)
        strip(b, view, [(-18.0, 81.7), (-11.0, 81.2), (-7.0, 80.3)], AMBER, 1.49, 1.25, plane)


def transom(car):
    b, rear = car.body, car.views["rear"]

    def stern(y, z):
        t = abs(y)
        return (
            225.62
            - 0.00129 * t * t
            - 0.017 * np.maximum(t - 56.0, 0.0) ** 2
            - 0.016 * np.maximum(t - 74.0, 0.0) ** 2
            - 0.103 * (z - 63.0)
        )

    def skirt(y, z):
        return 217.48 - 0.0032 * y * y - 0.015 * (z - 35.0) ** 2

    scoop(
        b,
        rear,
        [
            (-83.0, 58.0),
            (-82.0, 75.0),
            (-71.0, 77.0),
            (0.0, 78.0),
            (71.0, 77.0),
            (82.0, 75.0),
            (83.0, 58.0),
            (68.0, 55.7),
            (0.0, 56.4),
            (-68.0, 55.7),
        ],
        stern,
        SEAL,
        reach=13.0,
        lip=2.1,
        pitch=2.65,
        roll=0.953,
    )
    for z in (60.0, 64.0, 68.0, 72.2):
        strip(b, rear, [(-29.0, z), (0.0, z + 0.2), (29.0, z)], SATIN, 1.63, 0.72, stern)
    strip(b, rear, [(-17.0, 73.9), (0.0, 74.2), (17.0, 73.9)], BLOOD, 2.21, 1.0, stern)
    strip(car.lamps, rear, [(-17.0, 73.9), (0.0, 74.2), (17.0, 73.9)], TAIL, 1.16, 1.26, stern, slot=1)
    pipe(b, rear, oval(40, 0.19) * [16.63, 8.79] + [0.0, 46.48], SATIN, 1.22, 1.31, lambda y, z: 219.95)
    scoop(
        b,
        rear,
        [
            (-78.0, 26.0),
            (-71.0, 35.0),
            (-33.0, 36.1),
            (0.0, 34.0),
            (33.0, 36.1),
            (71.0, 35.0),
            (78.0, 26.0),
            (73.0, 18.0),
            (0.0, 15.0),
            (-73.0, 18.0),
        ],
        skirt,
        # Stop aft of the rear tread even at the outer corners.
        reach=lambda y, z: np.minimum(37.0, skirt(y, z) - 174.7),
        lip=2.1,
        pitch=3.1,
    )
    diffuser(b, car, [10.0, 22.0, 60.0], -177.0, lambda y: -225.0 + 0.0032 * y * y, 11.8, 28.0)
    for s, _, side in flanks(car):
        for j in range(3):
            y = 40.0 + j * 14.4
            guide = [(s * (y - 7.8), 60.0), (s * (y - 5.7), 65.1), (s * y, 72.0), (s * (y + 9.0), 72.4)]
            strip(b, rear, guide, BLOOD, 5.2, 0.97, stern)
            strip(b, rear, guide, RED, 3.52, 1.26, stern)
            strip(car.lamps, rear, guide, TAIL, 1.73, 1.52, stern, slot=1)
        for y in (34.0, 45.8):
            tailpipe(b, [-221.0 + 0.0032 * y * y, s * y, 25.4], [-1.0, s * 0.06, 0.08], 5.34, hot=True)
        grille(
            b, rear, [s * 55.0, 45.8], [20.0, 5.8], 0.42, lambda y, z: 220.7 - 0.00152 * y * y, 7, 2, 0.67
        )


def fit(car):
    meteora.chassis(car, ORANGE)
    b = car.body
    for s, door, side in flanks(car):
        flange(b, side, 121.54, 36.38, 16, 156, SEAL, -0.38, 1.93, (15.2, 14.6, 12.65))
        flange(b, side, -135.31, 36.38, 15, 159, SEAL, -0.53, 1.93, (14.2, 23.0, 0.0))
        number(door, side, s)

        def intake(x, z):
            return 94.58 - 0.087 * (x + 56.0) - 0.0031 * (z - 55.0) ** 2

        scoop(
            b,
            side,
            [
                (-40.0, 39.0),
                (-39.84, 63.0),
                (-43.0, 69.0),
                (-66.0, 71.0),
                (-68.0, 64.0),
                (-53.0, 44.0),
                (-45.0, 36.0),
            ],
            intake,
            reach=10.0,
            lip=3.6,
        )
        for j in range(4):
            z = 44.0 + j * 6.0
            strip(b, side, [(-42.3, z), (-49.0 - j * 4.2, z + 3.5)], SATIN, 2.84, 1.66, intake)
        strip(
            b,
            side,
            [(-40.5, 33.0), (-56.0, 44.0), (-67.0, 59.0), (-66.0, 69.0)],
            ORANGE,
            1.13,
            3.6,
            intake,
        )
        strip(
            b,
            side,
            [(-84.0, 20.6), (-45.0, 19.1), (32.0, 18.0), (77.4, 20.4)],
            PEARL,
            3.31,
            0.58,
            pitch=2.2,
        )
    prow(car)
    transom(car)
    wing(car)
