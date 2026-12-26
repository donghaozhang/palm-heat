"""Vespera. Four square sealed beams, louvred engine lid and a full-width ruby tail."""

import numpy as np
from coachpanels import formed
from bake import (
    ALLOY,
    AMBER,
    BLOOD,
    CARBON,
    DEEP,
    EDGE,
    IVORY,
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

PEARL = (0.69, 0.69, 0.63, 0.24, 0.21)


def pod(car, s):
    # Form a gently crowned metal lid, rolled leading edge and tapered side
    # cheeks right down into the bonnet. Each cell has its own recessed seat.
    b = car.moving
    t = np.linspace(-1.0, 1.0, 31)
    top = car.views["top"]

    # Fit the outer skin in its *closed* position and apply the inverse
    # of the in-game 19.7 degree hinge stroke before exporting. The clearance
    # stays within a few millimetres even at the compound nose curvature.
    def lid(x, half, gap):
        u = x - 0.33 * t * t
        v = s * (52.0 + half * t)
        z = top.at(u, v)
        a = np.deg2rad(19.7)
        c, d = np.cos(a), np.sin(a)
        return vec(
            153.0 + c * (u - 153.0) - d * (z + gap - 65.36),
            v,
            65.36 + d * (u - 153.0) + c * (z + gap - 65.36),
        )

    brow = [lid(x, 16.03 + 0.019 * (x - 153.0), 0.249) for x in np.linspace(153.17, 187.92, 15)]
    front = brow[-1]
    brow.extend([front + [0.22, 0.0, -0.18], front + [0.25, 0.0, -0.61], front + [-0.34, 0.0, -0.95]])

    def section(x, y, z):
        return vec(x - 0.3 * t * t, s * (52.0 + y * t), z - 0.39 * t * t - 0.29 * t)

    b.grid(brow, PEARL, [0, 0, 1], 1)
    b.tube(front, 0.121, ALLOY, n=6, up=(1, 0, 0))
    b.grid([brow[-1], section(190.48, 16.71, 54.1), section(188.0, 16.69, 50.6)], SEAL, [1, 0, 0])
    for i, d in [(0, -1), (-1, 1)]:
        a = np.stack(brow[:-3])[:, i]
        b.grid([a, a + [0, -0.33 * d * s, -0.83], a + [0, -0.32 * d * s, -16.0]], CARBON, [0, d * s, 0])
    for y in [44.54, 59.25]:
        rim_cell(
            car, [190.87, s * y, 60.1], [1.0, s * 0.025, 0.058], 6.36, ALLOY, 0.697, 0.37, n=32, moving=True
        )
    b.tube(section(191.0, 16.69, 54.93), 0.42, SEAL, n=6, up=(1, 0, 0))
    # The surround stays bolted to the wing. The lid closes on a slim seal.
    outline = oval(52, 0.18) * [17.84, 16.68] + [170.46, s * 52.0]
    pipe(car.body, top, outline, SEAL, 0.21, 0.76)
    for edge in (-1.0, 1.0):
        b.tube(np.stack(brow[:-3])[:, 0 if edge < 0 else -1], 0.148, SEAL, 6)


def quarter(car):
    """One bank of inset cooling vanes on each buttress, parallel with the
    window line. The second row on the horizontal shoulder drains the duct.
    """
    b = car.body
    top = car.views["top"]
    for s, door, side in flanks(car):

        def web(x, y):
            u = x + 55.0
            v = abs(y) - 50.0
            return 104.4 + 0.135 * u + u * u * 0.00006 - 0.382 * v - 0.0164 * v * v - 0.0059 * v * u

        formed(
            b,
            top,
            [
                (-109.86, 54.3, 64.51),
                (-109.0, 51.12, 66.56),
                (-107.55, 50.64, 67.1),
                (-94, 50.37, 67.16),
                (-75.35, 49.81, 66.89),
                (-65.7, 49.0, 66.04),
                (-64.01, 49.81, 63.6),
                (-63.9, 52.37, 60.86),
            ],
            DEEP,
            side=s,
            span=28,
            lift=0.55,
            beneath=6.0,
            bead=0.32,
            datum=web,
            pitch=1.23,
        )
        # Separate rolled blades, each with a return into the black opening.
        # Use the body white on the cap, satin alloy where the lip turns over.
        for j in range(5):
            y = 51.54 + 3.09 * j
            x = np.linspace(-108.41 + j * 0.22, -65.44 - j * 0.22, 22)
            v = y + 0.026 * np.abs(x + 66.0)
            h = web(x, s * v)
            r = vec(x, v * s, h)
            back = vec(0.0, -1.51 * s, 1.42 - 0.15 * j)
            edge = vec(0.0, 0.39 * s, 1.41)
            points = [
                r + back - [0.0, 0.0, 1.4],
                r + back,
                r + edge + [0.0, 0.0, 0.14],
                r + edge,
                r + edge - [0.0, 0.0, 0.38],
                r + edge - [0.0, 0.0, 2.58],
            ]
            b.grid(points[:4], PEARL, [0, s * 0.34, 1], 1)
            b.grid(points[3:], SATIN, [0, s, 0.23])
            b.tube(points[3], 0.104, ALLOY, 5)
            for i, d in [(0, -1), (-1, 1)]:
                ring = np.stack(points)[:, i]
                b.cap(np.vstack([ring, ring[0]]), SATIN, [d, 0, 0])

        # A painted service panel closes the raw edges of the old stamping.
        def pad(x, y):
            return 85.74 - 0.061 * (x + 92.0) - 0.14 * (abs(y) - 79.25) + 0.006 * (abs(y) - 79.0) ** 2

        formed(
            b,
            top,
            [
                (-96.0, 76.72, 84.4),
                (-95.0, 73.78, 87.57),
                (-91.0, 72.56, 89.01),
                (-71.04, 72.51, 88.5),
                (-68.0, 73.3, 87.91),
                (-67.39, 76.83, 85.41),
            ],
            PEARL,
            side=s,
            span=13,
            lift=0.69,
            beneath=4.1,
            slot=1,
            datum=pad,
            crown=0.32,
        )
        for j in range(5):
            x = -92.43 + j * 5.34
            bars = [(x - 1.39, 74.2 * s), (x, 80.01 * s), (x + 0.2, 87.14 * s)]
            strip(b, top, bars, CARBON, 2.19, 1.31, pad)
            strip(b, top, np.asarray(bars) + [0.94, 0], EDGE, 0.29, 1.45, pad)
        # Swept upper A-pillar seal. The door keeps its own lower weatherstrip.
        surround = formed(
            b,
            top,
            [
                (27.9, 54.1, 56.2),
                (32.0, 53.7, 58.3),
                (43.9, 56.5, 61.12),
                (58.0, 60.71, 64.8),
                (69.0, 63.75, 68.84),
                (77.14, 65.21, 72.67),
                (82.1, 65.16, 73.2),
                (86.24, 62.72, 72.1),
                (90.21, 61.37, 70.14),
                (94.93, 62.5, 68.64),
                (99.0, 63.92, 66.41),
            ],
            SEAL,
            side=s,
            lift=0.34,
            span=9,
            limits=(67.0, 111.0),
            beneath=1.43,
            pitch=1.16,
        )
        b.tube(surround[:, -1], 0.21, SATIN, 6)
        # Taper the wiper well into the seal and close the gap to the hood.
        wrap = formed(
            b,
            top,
            [
                (0.0, 107.24, 119.49),
                (34.0, 107.82, 119.26),
                (57.0, 107.09, 117.42),
                (63.2, 104.1, 116.3),
                (65.4, 98.46, 114.21),
                (68.12, 84.49, 110.85),
                (70.9, 82.0, 103.0),
                (73.27, 80.41, 95.9),
                (74.21, 82.63, 89.26),
            ],
            PEARL,
            side=s,
            cross=True,
            span=10,
            pitch=1.21,
            slot=1,
            lift=0.49,
            limits=(67.0, 86.0),
            beneath=1.62,
            crown=0.13,
        )
        b.tube(wrap[:, 0], 0.245, SEAL, 6)


def fit(car):
    quarter(car)
    b = car.body
    nose, rear, top = [car.views[n] for n in ("nose", "rear", "top")]
    car.line(
        0,
        [
            (-32.0, 82.5),
            (-32.4, 75),
            (-32.3, 50),
            (-31.3, 41.2),
            (-21, 39.8),
            (18, 39.8),
            (57, 39.8),
            (64.5, 43.5),
            (65.0, 60.0),
            (64.8, 79.2),
            (63.4, 82.5),
        ],
    )
    car.line(0, [(86.0, 61.7), (79, 72.8), (65.0, 77.8), (54.0, 78.4)])
    car.line(
        0,
        [
            (-92.0, 44.0),
            (-95.0, 36.0),
            (-91.0, 30.6),
            (-82.0, 30.5),
            (-38.0, 30.5),
            (-22.0, 30.5),
            (60.0, 30.5),
            (75.0, 31.3),
        ],
    )
    car.line(0, [(154, 46), (167, 43), (190, 42.3), (215, 42.1)])
    car.line(0, [(-217.0, 51.0), (-201.0, 51.2), (-176.0, 51.3), (-169.0, 51.0)])
    car.line(3, [(196, 0), (196, 20), (195, 28.6), (178, 29.2), (134, 33.0), (97, 37.1), (86.0, 42.7)])
    car.line(3, [(90, 0), (90, 29), (85, 52), (78, 65)])
    car.line(3, [(-66, 34), (-117, 38), (-169.0, 38.0), (-190.0, 36.0), (-200.0, 28.0), (-200.0, 0.0)])
    car.line(3, [(-159, 56), (-177, 58), (-201, 59), (-213, 60)])
    car.line(4, [(0, 42.7), (32, 42.7), (68, 42.7), (74, 42.7)])
    car.line(5, [(0, 67.3), (35.0, 67.3), (76.0, 67.3), (86, 67.3)])
    mirrors(car, (49.0, 85.8, 72.0, 46.0, 102.0, 86.0, 10.0, 4.75, 9.7, 0.4), CARBON)
    handles(car, -20.0, 72.5, 7.4, SATIN, 0.13)
    glass(
        car,
        [
            [
                (-31.3, 84),
                (-31, 95),
                (-28.5, 102),
                (-1, 102.3),
                (14, 101.1),
                (32.0, 96),
                (55.0, 87.0),
                (62, 83.8),
                (45, 82.5),
                (11, 82.8),
                (-14, 83.2),
                (-31.3, 84),
            ]
        ],
        (54, 78),
        1.29,
    )
    sill(
        car,
        [
            (-96, 85.7, 22.2),
            (-90, 87.4, 17.3),
            (-42, 87.1, 16.3),
            (12, 86.1, 16.6),
            (59, 85.4, 16.9),
            (72, 85.1, 17.35),
            (75.0, 83.8, 21.4),
        ],
        ALLOY,
        2.7,
    )
    # Recessed engine opening. Each slat has its own underside, blade and rolled edge.
    line = oval(64, 0.17) * [47.2, 34.15] + [-130.0, 0.0]
    panel(b, top, line, DEEP, 0.53, steps=10)
    pipe(b, top, line, SEAL, 0.88, 1.23)
    for j in range(10):
        x = -88.0 - j * 9.07
        y = np.linspace(-32.0, 32.0, 17)
        lip = []
        for dx, dz in [(2.8, 0.67), (2.88, 0.96), (1.69, 1.34), (-2.9, 2.87), (-3.48, 2.66), (-3.51, 2.34)]:
            lip.append(top.skin(vec(x + dx, y), dz))
        b.grid(lip, SATIN, [-0.34, 0.0, 1.0])
        b.tube(lip[3], 0.159, EDGE, 6, up=(0, 0, 1))
    # Central registration stays uncovered. Frame returns into the rear panel.
    pipe(b, rear, oval(40, 0.21) * [16.46, 8.6] + [0.0, 51.0], CARBON, 0.94, 1.14, lambda y, z: 220.55)
    pipe(
        b,
        nose,
        oval(40, 0.20) * [17.93, 6.02] + [0.0, 33.54],
        SATIN,
        0.91,
        1.08,
        lambda y, z: 218.8 + 0.188 * (z - 34.0),
    )

    def deck(y, z):
        return 220.75 - 0.000164 * y * y

    strip(b, rear, [(-84.0, 63.5), (0.0, 63.5), (84.0, 63.5)], BLOOD, 3.63, 0.73, deck)
    strip(b, rear, [(-84.0, 63.5), (0.0, 63.5), (84.0, 63.5)], RED, 1.15, 1.26, deck)
    strip(car.lamps, rear, [(-84.0, 63.5), (0.0, 63.5), (84.0, 63.5)], TAIL, 0.68, 1.48, deck, slot=1)

    def under(y, z):
        return 208.9 + 1.27 * (z - 38.0) - 0.002 * y * y

    grille(b, rear, (0.0, 37.4), (24.0, 7.0), 0.45, under, 0, 0, 0.72)
    for s, door, side in flanks(car):
        flange(b, side, 113.78, 33.22, 16, 161, SEAL, -0.39, 1.92)
        flange(b, side, -135.60, 33.22, 12, 164, SEAL, -0.33, 1.92)

        def flank(x, z):
            return 93.33 - 0.049 * (x + 35.0) - 0.0065 * (z - 54.0) ** 2

        port = oval(40, 0.23) * [24.38, 9.68] + [-62.0, 51.1]
        panel(b, side, port, DEEP, 0.32, flank, 5)
        pipe(b, side, port, SATIN, 0.61, 0.76, flank)
        for j in range(4):
            z = 44.11 + 4.65 * j
            u = vec(np.linspace(-85.85, -38.48, 12), z)
            slat = [
                side.xyz(*u.T, flank(*u.T) + 0.38),
                side.xyz(*(u + [0.0, 1.28]).T, flank(*u.T) + 1.51),
                side.xyz(*(u + [0.0, 0.91]).T, flank(*u.T) + 1.89),
                side.xyz(*(u - [0.0, 0.32]).T, flank(*u.T) + 1.89),
                side.xyz(*(u - [0.0, 0.72]).T, flank(*u.T) + 1.56),
                side.xyz(*(u - [0.0, 0.72]).T, flank(*u.T) + 0.5),
            ]
            b.grid(slat, PEARL, side.normal, 1)
            b.tube(slat[2], 0.167, ALLOY, 6, up=side.normal)
        # A solid metal extractor bridges the original deep slots. Its
        # clipped lower corner leaves room for the front wheel opening.
        wedge = sample_path(
            [
                (66.19, 57.5),
                (69.91, 55.7),
                (79.43, 55.33),
                (87.01, 64.3),
                (88.3, 70.6),
                (84.53, 72.0),
                (67.6, 72.16),
                (66.13, 69.01),
            ],
            1.06,
            True,
        )

        def extractor(x, z):
            return 88.6 - 0.08 * (x - 68.0) - 0.021 * (z - 61.0) + 0.0032 * (x - 76.0) ** 2

        panel(b, side, wedge, PEARL, 0.16, extractor, 6, slot=1)
        ring = side.xyz(*wedge.T, extractor(*wedge.T) + 0.16)
        b.grid([ring - 4.0 * side.normal, ring], PEARL, ring - ring.mean(0), 1)
        for j in range(4):
            z = 58.65 + j * 3.35
            slit = [(68.12, z), (74.54, z), (80.41 + j * 1.79, z)]
            strip(b, side, slit, SEAL, 1.45, 0.69, extractor)
            strip(b, side, np.asarray(slit) + [0, -0.85], ALLOY, 0.28, 0.91, extractor)

        def aft(x, z):
            return 87.58 + 0.155 * (x + 218.0) - 0.001 * (x + 195.0) ** 2 - 0.013 * (z - 59.0)

        panel_uv = sample_path(
            [
                (-218.2, 51.36),
                (-184.0, 51.36),
                (-168.5, 51.7),
                (-164.0, 57.3),
                (-159.0, 64.1),
                (-181.0, 65.62),
                (-216.42, 65.62),
            ],
            1.34,
            True,
        )
        panel(b, side, panel_uv, PEARL, 0.66, aft, 7, slot=1)
        ring = side.xyz(*panel_uv.T, aft(*panel_uv.T) + 0.66)
        b.grid([ring - 3.69 * side.normal, ring], PEARL, ring - ring.mean(0), 1)
        for j in range(3):
            z = 54.5 + 4.04 * j
            line = [(-217.24, z), (-199.0, z + 0.08), (-182.0, z + 0.08), (-169.5 + j * 3.7, z)]
            strip(b, side, line, SATIN, 1.51, 0.86, aft)
            strip(b, side, np.array(line) + [0.0, 0.69], EDGE, 0.33, 1.11, aft)
        strip(b, side, [(164.0, 46.55), (171.0, 46.55), (178.0, 46.55)], SEAL, 3.35, 0.54)
        strip(b, side, [(165.0, 46.55), (171.0, 46.55), (177.0, 46.55)], AMBER, 2.0, 0.97)
        pod(car, s)

        def front(y, z):
            return 219.7 - 0.00022 * y * y + 0.19 * (z - 36.0)

        grille(b, nose, (s * 44.6, 34.61), (25.4, 4.61), 0.23, front, 15, 2, 0.73)
        strip(b, nose, [(s * 59.0, 34.63), (s * 66.6, 34.63), (s * 69.0, 34.63)], AMBER, 5.1, 1.51, front)
        # Recessed auxiliary driving lamps below the bumper.
        for w, d, col in [(1.0, 0.0, SEAL), (0.89, 0.69, ALLOY), (0.75, 1.0, IVORY)]:
            dline = oval(32, 0.37) * [11.4 * w, 3.8 * w] + [s * 42.0, 23.65]
            panel(b, nose, dline, col, d, lambda y, z: 206.0 + 0.86 * (z - 24.0), 3)
        path = curve(
            [
                (0.0, 205.0, 17.2),
                (s * 27.0, 204.0, 17.16),
                (s * 56.0, 201.0, 17.25),
                (s * 69.0, 194.6, 17.5),
                (s * 78.0, 170.0, 19.6),
                (s * 79.8, 156.0, 20.9),
            ],
            6,
        )
        y, x, z = path.T
        shelf = [
            vec(x + dx, y, z + dz)
            for dx, dz in [(-6.0, 0.9), (0.9, 0.52), (1.0, -0.6), (-0.82, -1.94), (-18.0, -1.75)]
        ]
        b.grid(shelf, CARBON, vec(1.0, y / 80.0, -0.1))
        b.tube(shelf[1], 0.22, ALLOY, 6)
        # A row of individual optics separated by fine black dividers.
        casing = oval(48, 0.26) * [32.75, 4.55] + [s * 51.4, 57.57]
        panel(b, rear, casing, BLOOD, 0.53, deck, 5)
        pipe(b, rear, casing, SEAL, 0.87, 1.13, deck)
        for j in range(10):
            u = 22.6 + 6.45 * j
            profile = oval(20, 0.28) * [2.89, 3.68] + [s * u, 57.52]
            panel(b, rear, profile, AMBER if j == 9 else RED, 0.94, deck, 3)
            pipe(b, rear, profile, BLOOD, 1.27, 0.4, deck, sides=5)
        for j in range(2):
            z = 56.08 + j * 2.88
            guide = [(s * 20.0, z), (s * 51.0, z), (s * 76.9, z)]
            strip(b, rear, guide, BLOOD, 0.7, 1.36, deck)
            strip(car.lamps, rear, guide, TAIL, 0.64, 1.51, deck, slot=1)
        # Two banked diffusers below the broad rear lamp strip.
        exit_box = oval(44, 0.37) * [24.5, 4.57] + [s * 52.0, 34.66]

        def fair(y, z):
            return 205.3 + 2.39 * (z - 38.0) - 0.007 * (abs(y) - 53.0) ** 2

        panel(b, rear, exit_box, SEAL, 0.29, fair, 6)
        pipe(b, rear, exit_box, CARBON, 0.55, 0.89, fair)
        for j in range(2):
            z = 33.55 + j * 2.77
            guide = [(s * 29.9, z), (s * 48.0, z), (s * 68.0, z), (s * 74.56, z)]
            strip(b, rear, guide, EDGE, 0.63, 0.96, fair)
        for y in [5.14, 15.34]:
            tailpipe(b, [-213.21, s * y, 37.5], [-1.0, s * 0.022, 0.0], 4.62)
