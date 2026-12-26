"""Meteora. A rounded long-tail GT with inset side scoops and quad exhaust."""

import numpy as np
from bake import (
    AMBER,
    ALLOY,
    BLOOD,
    CARBON,
    CHROME,
    DEEP,
    EDGE,
    IVORY,
    LIGHT,
    RED,
    SATIN,
    SEAL,
    TAIL,
    curve,
    oval,
    sample_path,
    vec,
)
from fittings import (
    Slope,
    light_box,
    bridge,
    flange,
    flanks,
    glass,
    grille,
    handles,
    mirrors,
    panel,
    pipe,
    rim_cell,
    sill,
    strip,
    tailpipe,
)

HONEY = (0.54, 0.247, 0.029, 0.181, 0.38)


def coach_trim(car):
    b = car.body
    top, side, rear = [car.views[n] for n in ("top", "left", "rear")]

    # On the driver's flank the flush circular filler turns away sharply
    # at the shoulder. Fit each concentric return to the quarter itself.
    def ring(profile, paint):
        loop = oval(46)
        layers = []
        for radius, step in profile:
            uv = loop * [radius, 0.91 * radius] + [-77.5, 78.9]
            layers.append(side.skin(uv, step))
        b.grid(layers, paint, side.normal)

    ring([(7.32, -0.8), (7.31, 0.22), (7.14, 0.44), (5.63, 0.37), (5.56, 0.09)], SEAL)
    ring([(7.0, 0.42), (6.76, 0.64), (5.96, 0.67), (5.8, 0.35)], ALLOY)
    ring([(5.7, 0.3), (5.59, 0.62), (5.36, 0.74), (4.82, 0.75), (1.0, 0.74), (0.08, 0.74)], SATIN)
    for i in range(6):
        a = 2.0 * np.pi * (i + 0.5) / 6.0
        o = side.skin(vec(-77.5 + 6.39 * np.cos(a), 78.9 + 5.81 * np.sin(a)), 0.68)
        b.turned(o, [0.0, -1.0, 0.28], [(-0.29, 0.26), (0.09, 0.26), (0.14, 0.2), (0.14, 0.01)], DEEP, 6)
    strip(b, side, [(-81.0, 78.9), (-77.0, 78.8), (-74.0, 78.9)], ALLOY, 1.17, 0.99, pitch=0.43)

    # A thin swept return on the end of the painted spoiler, with an
    # uninterrupted top skin and a satin underside visible from behind.
    def front(y):
        return -224.7 + 0.00229 * y * y + 0.0108 * np.maximum(abs(y) - 57.0, 0.0) ** 2

    y = np.linspace(-74.0, 74.0, 55)
    h = 92.89 - 0.00043 * y * y
    r = []
    for x, z in (
        (3.65, -1.48),
        (1.38, -0.17),
        (-0.39, 0.46),
        (-1.1, 0.39),
        (-1.32, -0.31),
        (-0.58, -0.86),
        (6.8, -4.73),
    ):
        r.append(vec(front(y) + x, y, h + z))
    b.grid(r[:4], CARBON, [-0.5, 0, 1])
    b.grid(r[3:], SATIN, [-1, 0, -0.3])
    b.tube(r[3], 0.13, EDGE, n=6)
    for j, d in [(0, -1), (-1, 1)]:
        cap = np.stack(r)[:, j]
        b.cap(np.vstack((cap, cap[0])), CARBON, [0, d, 0])
    # Recessed buttresses carry the lip over a clear centre tunnel.
    for s in (-1.0, 1.0):

        def xof(y, z):
            return 211.3 - 0.0037 * (abs(y) - 40.0) ** 2 - 0.148 * (z - 79.0)

        uv = sample_path(
            [
                (s * 42.41, 77.4),
                (s * 45.2, 80.9),
                (s * 49.5, 84.53),
                (s * 59.1, 85.2),
                (s * 71.1, 84.44),
                (s * 76.7, 82.82),
                (s * 78.4, 78.4),
                (s * 74.0, 76.5),
                (s * 48.42, 75.4),
            ],
            1.42,
            True,
        )
        support = panel(b, rear, uv, CARBON, 0.26, xof, 6)
        b.grid([support + [11.0, 0.0, 0.0], support], SEAL, support - support.mean(0))
        pipe(b, rear, uv, SEAL, 0.41, 0.89, xof)
        for y0 in (51.22, 71.0):
            axis = [-1.0, 0.12 * s, 0]
            stud = rear.xyz(y0 * s, 80.63, xof(y0 * s, 80.63) + 0.44)
            b.turned(stud, axis, [(-0.55, 0.69), (0.14, 0.69), (0.21, 0.52), (0.21, 0.001)], EDGE, 8)
        # Satin sill on the gauge glass where it meets the bonnet.
        line = [
            (119.0, 0.0),
            (118.0, s * 16.0),
            (114.0, s * 32.0),
            (108.0, s * 46.0),
            (97.0, s * 57.0),
            (80.25, s * 65.8),
        ]
        strip(b, top, line, SEAL, 2.32, 0.36, pitch=1.13)
        # A tiny winged comet, machined into a separate enamel escutcheon.
        path = [(198.0, s * 1.33), (197.0, s * 3.41), (195.65, s * 6.0), (195.0, s * 8.94)]
        strip(b, top, path, SEAL, 1.98, 0.31, pitch=0.45)
        strip(b, top, path, CHROME, 0.81, 0.52, pitch=0.44)
    jewel = oval(24, 0.68) * [2.67, 2.1] + [198.0, 0.0]
    panel(b, top, jewel, SEAL, 0.47, steps=3)
    pipe(b, top, jewel, ALLOY, 0.58, 0.42)
    pipe(b, top, oval(16) * [0.68, 0.68] + [198.0, 0.0], HONEY, 0.78, 0.79)


def fit(car):
    coach_trim(car)
    b = car.body
    nose, rear, top = [car.views[n] for n in ("nose", "rear", "top")]
    car.line(
        0,
        [
            (-37.7, 81),
            (-37.7, 72),
            (-37.6, 49),
            (-37, 34),
            (-31, 28),
            (-8, 27),
            (42, 27),
            (70, 27.7),
            (75, 32),
            (76, 53),
            (76.6, 69),
            (76.6, 78),
        ],
    )
    car.line(3, [(-38.0, 74), (-37, 81), (-36, 90)])
    car.line(0, [(-92, 44), (-84, 60), (-75, 69), (-59, 72), (-39, 71)])
    car.line(0, [(-217.0, 55), (-205, 55), (-183.0, 55), (-171.6, 53.3)])
    car.line(0, [(159.45, 52.0), (174, 46.4), (189, 44.3), (200, 43.2), (211, 42.65)])
    car.line(3, [(212, 0), (209, 28), (200, 43), (179, 50), (142, 54), (103, 59), (87, 62)])
    car.line(3, [(102, 57), (119, 36), (123, 14), (123, 0)])
    car.line(3, [(-193, 0), (-191, 33), (-183, 52), (-151, 56), (-95, 52), (-60, 45), (-50, 37)])
    car.line(3, [(-196, 82), (-188, 70), (-176, 64), (-152, 62), (-124, 61)])
    car.line(4, [(0, 43.1), (19, 42.8), (39, 42.1), (55, 41.9), (72, 43), (88, 45)])
    car.line(5, [(0, 54), (26, 54), (53, 54), (74, 54), (86, 54)])
    mirrors(car, (58.0, 89.2, 74.2, 52.0, 102.6, 87.9, 10.1, 5.1, 10.6, 0.92), HONEY)
    handles(car, -24.0, 70.65, 7.0, ALLOY, 0.18)
    glass(
        car,
        [
            [
                (-36, 85.5),
                (-35, 94.1),
                (-32.5, 107.1),
                (-21, 109.15),
                (4, 109),
                (23, 104.8),
                (42, 96.7),
                (57, 86.2),
                (60, 82.3),
                (34, 80.55),
                (-3, 81),
                (-32, 84),
                (-36, 85.5),
            ]
        ],
        (45.0, 74.0),
        1.52,
    )
    sill(
        car,
        [
            (-92.0, 94.3, 20.0),
            (-84.0, 95.6, 16.5),
            (-58.0, 95.3, 14.7),
            (8.0, 94.7, 14.1),
            (54.0, 95.0, 14.8),
            (77.5, 96.0, 16.5),
            (81.0, 95.0, 18.8),
        ],
        EDGE,
        3.1,
    )

    # The front registration sits off the bumper. A thin supporting bar
    # stops the front plate floating in front of the radiator.
    bridge(b, [[206.0, 0, 22.1, 14.0, 3.0], [216.0, 0, 21.2, 14.0, 3.2], [223.5, 0, 20.9, 15.3, 3.6]], SEAL)

    def rad(y, z):
        return 211.0 - 0.0029 * y * y - 0.058 * (z - 29.0) ** 2

    grille(b, nose, (0.0, 29.0), (44.8, 6.01), 0.85, rad, 31, 3, 0.88)
    pipe(b, nose, oval(32, 0.24) * [16.3, 8.52] + [0.0, 21.0], CARBON, 0.80, 1.21, lambda y, z: 224.5)
    pipe(b, rear, oval(40, 0.19) * [16.5, 8.71] + [0.0, 46.48], SATIN, 1.21, 1.32, lambda y, z: 219.95)

    # The dark transom is shielded below the upper lip by a continuous grille.
    def stern(y, z):
        return (
            218.45
            - 0.0013 * y * y
            - 0.024 * np.maximum(abs(y) - 58.0, 0.0) ** 2
            - 0.26 * (z - 75.0)
            + 4.2 * np.exp(-np.square(y / 27.0))
        )

    belt = sample_path(
        [
            (-80.3, 68.2),
            (-78.0, 76.6),
            (-57.0, 79.3),
            (-23.0, 79.0),
            (0.0, 78.8),
            (23.0, 79.0),
            (57.0, 79.3),
            (78.0, 76.6),
            (80.3, 68.2),
            (39.0, 67.5),
            (0.0, 69.42),
            (-39.0, 67.5),
        ],
        1.5,
        True,
    )
    border = panel(b, rear, belt, SEAL, 0.43, stern, 7)
    b.grid([border + [9.0, 0.0, 0.0], border], SEAL, border - border.mean(0))
    pipe(b, rear, belt, CARBON, 0.57, 1.23, stern)
    for j in range(3):
        z = 71.8 + j * 1.69
        strip(
            b,
            rear,
            [(-72.0, z - 1.1), (-48.0, z + 0.06), (0.0, z), (48.0, z + 0.06), (72.0, z - 1.1)],
            SATIN,
            0.66,
            0.91,
            stern,
        )
    # A central raised brake light, in the lip rather than on the glass.
    guide = [(-17.0, 74.4), (0.0, 74.5), (17.0, 74.4)]
    strip(b, rear, guide, BLOOD, 1.79, 1.25, stern)
    strip(car.lamps, rear, guide, TAIL, 0.97, 1.47, stern, slot=1)
    # A continuous valance behind the four tail pipes returns around the
    # spare wheel well. Slim vertical ribs break up the broad expanse below.
    apron = sample_path(
        [
            (-31.0, 18.3),
            (-33.0, 26.78),
            (-27.0, 34.1),
            (-17.0, 36.42),
            (0.0, 36.54),
            (17.0, 36.42),
            (27.0, 34.1),
            (33.0, 26.78),
            (31.0, 18.3),
            (16.0, 16.27),
            (0.0, 15.34),
            (-16.0, 16.27),
        ],
        1.89,
        True,
    )

    def base(y, z):
        return 218.1 - 0.014 * y * y - 0.028 * (z - 32.0) ** 2

    corners = panel(b, rear, apron, CARBON, 0.4, base, 7)
    b.grid([corners + [12.0, 0.0, 0.0], corners], CARBON, corners - corners.mean(0))
    pipe(b, rear, apron, SATIN, 0.72, 1.1, base)
    for y in (-18.0, -8.0, 8.0, 18.0):
        strip(b, rear, [(y, 17.61), (y, 26.5), (y, 34.28)], EDGE, 0.64, 1.14, base)
    for s, door, side in flanks(car):
        flange(b, side, 121.54, 36.38, 16, 156, SEAL, -0.38, 1.93)
        flange(b, side, -135.31, 36.38, 15, 159, SEAL, -0.53, 1.93)
        # The return of the scoop remains on the body when the door opens.
        # Its leading edge is behind x=-38.1 even with the door fully open.
        blade = sample_path(
            [
                (-39.7, 39.1),
                (-39.6, 52),
                (-39.8, 64.5),
                (-44.1, 68.45),
                (-53.6, 68.7),
                (-57.0, 65.8),
                (-56.2, 57.6),
                (-52, 49.5),
                (-46.0, 42.5),
            ],
            1.4,
            True,
        )

        def duct(x, z):
            return 86.5 + 0.17 * (x + 40) + 0.04 * (z - 50)

        panel(b, side, blade, DEEP, 0.7, duct, 6)
        pipe(b, side, blade, CARBON, 1.18, 1.45, duct)
        for i in range(6):
            z = 44.1 + i * 4.0
            x0 = np.interp(z, [44, 49, 56, 65, 68], [-46.2, -50.6, -54.7, -54.9, -53.0])
            knots = [(x0, z + 0.6), (0.5 * (x0 - 40), z + 0.18), (-40.0, z - 0.35)]
            strip(b, side, knots, SATIN, 1.31, 1.07, duct)
            strip(b, side, knots, EDGE, 0.26, 1.33, duct)
        rim = sample_path(
            [
                (-38.9, 34.9),
                (-48.2, 40.45),
                (-56.9, 52),
                (-59.3, 63),
                (-57.6, 68.25),
                (-51.1, 70.1),
                (-40.7, 70.15),
            ],
            1.0,
        )
        pipe(b, side, rim, CARBON, 0.25, 1.86, lambda x, z: 94.65 - 0.14 * (x + 57.0))
        pipe(b, side, rim, EDGE, 1.08, 0.34, lambda x, z: 94.65 - 0.14 * (x + 57.0))

        # Rounded side coolers and a slim graphite air dam.
        def wing(y, z):
            return (
                206.2
                - 0.735 * (abs(y) - 65.0)
                - 0.015 * (abs(y) - 65.0) ** 2
                + 0.138 * (z - 30.0)
                - 0.004 * (z - 30.0) ** 2
            )

        grille(b, nose, (s * 65.8, 29.85), (10.63, 5.48), 0.69, wing, 4, 3, 0.80)
        lip = curve(
            [
                (s * 0.01, 224.8, 13.1),
                (s * 24.0, 224.5, 12.8),
                (s * 42.0, 218.8, 12.55),
                (s * 62.0, 208.5, 12.6),
                (s * 79.0, 191.3, 13.5),
                (s * 90.0, 167.6, 15.0),
            ],
            5,
        )
        points = []
        for dx, dy, dz in [
            (-9, 0, 2.3),
            (-1.6, 0, 1.7),
            (-0.07, 0, 0.56),
            (0, 0, -0.15),
            (-0.82, 0, -1.63),
            (-8.0, 0, -2.2),
        ]:
            y, x, z = lip.T
            points.append(vec(x + dx, y + s * dy, z + dz))
        b.grid(points, CARBON, vec(np.ones(len(lip)), s * abs(y) / 80.0, 0.0))
        b.tube(points[2], 0.225, EDGE, 6, up=[0, 0, 1])

        # Rebuild the lamp pocket over the blank plated reflector. Separate
        # projector and high beam, white light guide and an amber corner.
        view = Slope(181.0, 61.0, 35.0, s)
        eye = [
            (21.55, 53.8),
            (14.2, 50.75),
            (4.0, 53.55),
            (-10.4, 61.98),
            (-18.04, 70.46),
            (-20.7, 80.1),
            (-17.85, 84.38),
            (-8.0, 84.3),
            (4.5, 80.63),
            (14.9, 72.85),
            (20.86, 61.47),
        ]

        def lens(u, v):
            return (
                3.47
                - 0.167 * (v - 65.0)
                - 0.0121 * (v - 65.0) ** 2
                - 0.0045 * u * u
                - 0.0086 * u * (v - 68.0)
                + 0.021 * u
            )

        light_box(b, view, eye, lens, EDGE)
        for u, v, r, lift in [
            (-1.95, 69.23, 7.46, 2.64),
            (12.1, 59.16, 4.17, 0.98),
            (-12.52, 78.03, 3.33, 0.64),
        ]:
            p = view.xyz(u, v, lens(u, v) + lift)
            rim_cell(car, p, view.normal + [0.041, 0.19 * s, 0.02], r, CHROME, n=32 if r > 6 else 20)
        brow = [(18.73, 54.7), (13.3, 53.59), (6.58, 55.5), (-4.3, 61.08), (-11.3, 66.33), (-17.21, 75.56)]
        strip(b, view, brow, IVORY, 1.26, 1.21, lens)
        strip(car.lamps, view, brow, LIGHT, 0.83, 1.41, lens, slot=0)
        strip(b, view, [(-6.9, 82.0), (-0.33, 80.0), (5.61, 77.1)], AMBER, 1.59, 1.14, lens)
        strip(b, view, [(4.66, 76.11), (13.91, 69.7), (18.33, 62.02)], ALLOY, 0.68, 1.13, lens)

        # A dark arch in the tail, two recessed round lenses and a slim high
        # filament. The registration remains stock and legible.
        def tail(y, z):
            t = abs(y)
            return (
                225.44
                - 0.00169 * t * t
                - 0.011 * np.maximum(t - 60.0, 0.0) ** 2
                - 0.037 * np.maximum(t - 72.0, 0.0) ** 2
                - 0.023 * (z - 60.0) ** 2
            )

        out = sample_path(
            [
                (s * 36.1, 58.7),
                (s * 38.8, 69.3),
                (s * 49.8, 71.9),
                (s * 76.7, 72.8),
                (s * 84.4, 71.6),
                (s * 86.15, 63.0),
                (s * 83.2, 56.1),
                (s * 63.0, 55.3),
                (s * 42.8, 55.3),
            ],
            1.35,
            True,
        )
        lip = panel(b, rear, out, BLOOD, 0.71, tail, 10)
        # Turn the ruby cover around the rear shoulder. Even the very oblique
        # view along the wing sees a rim before it sees the outer reflector.
        sidewall = lip.copy()
        sidewall[:, 0] += 13.0
        sidewall[:, 1] -= s * 0.67
        b.grid([sidewall, lip], SEAL, lip - lip.mean(0))
        q = out - out.mean(0)
        pipe(b, rear, out - 0.069 * q, RED, 1.21, 0.32, tail)
        pipe(b, rear, out, SEAL, 1.22, 1.58, tail)
        for y, r in [(49.9, 6.3), (68.75, 6.71)]:
            rim_cell(
                car,
                [-tail(y, 63.6) - 2.09, y * s, 63.6],
                [-1.0, s * (0.12 if y < 55 else 0.55), 0.073],
                r,
                ALLOY,
                red=True,
                n=32,
            )
        guide = [(s * 38.6, 69.35), (s * 54.0, 70.82), (s * 69.2, 71.45), (s * 80.0, 71.53)]
        strip(b, rear, guide, RED, 1.23, 1.68, tail)
        strip(car.lamps, rear, guide, TAIL, 0.77, 1.93, tail, slot=1)
        for dy in [0.0, 2.4]:
            strip(
                b,
                rear,
                [(s * (79.0 + dy), 58.2), (s * (79.4 + dy), 61.95), (s * (79.4 + dy), 66.1)],
                AMBER,
                0.96,
                1.4,
                tail,
            )

        # Formed backplate behind two stepped rolled outlets per bank.
        def diffuser(y, z):
            return 211.21 + 1.05 * (z - 34) - 0.00518 * (abs(y) - 35.0) ** 2

        outline = sample_path(
            [
                (s * 24.0, 23.0),
                (s * 30.0, 37.0),
                (s * 45.0, 39.8),
                (s * 67.0, 38.8),
                (s * 79.5, 33.0),
                (s * 78.5, 25.0),
                (s * 62.0, 21.5),
                (s * 32.0, 20.1),
            ],
            1.95,
            True,
        )
        ret = panel(b, rear, outline, CARBON, 1.17, diffuser, 7)
        b.grid([ret + [13.0, 0.0, 0.0], ret], SATIN, ret - ret.mean(0))
        pipe(b, rear, outline, SATIN, 1.26, 1.22, diffuser)
        for y in [45.6, 57.8]:
            tailpipe(b, [-216.3 + 0.192 * (y - 45.6), s * y, 31.1], [-1.0, s * 0.085, 0.0], 5.66, 0.89)
        b.turned(
            [-222.0, s * 13.86, 53.12],
            [-1.0, 0.0, 0.0],
            [(-1.85, 0.48), (0.11, 0.48), (0.19, 0.36), (0.19, 0.001)],
            ALLOY,
            8,
        )
        # Four swept pressure relief slits flanking the glass engine cover.
        for j in range(4):
            x = -122.0 - j * 7.6
            uv = [(x, s * 58.8), (x - 1.45, s * 63.1), (x - 4.2, s * 68.0)]
            strip(b, top, uv, SEAL, 2.16, 0.32)
            strip(b, top, uv, EDGE, 0.48, 0.58)
