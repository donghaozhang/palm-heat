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
    t = np.linspace(-1.0, 1.0, 45)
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

    # Refine the compound curvature, then lift just the rolled lip by
    # 1.5 mm. Its visible edge must clear the crease at full closure.
    brow = [
        lid(x, 16.03 + 0.019 * (x - 153.0), 0.25 + 0.15 * np.exp((x - 187.92) / 2.0))
        for x in np.linspace(153.17, 187.92, 25)
    ]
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
            beneath=8.0,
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
            back = vec(0.0, -1.51 * s, 1.59 - 0.085 * j)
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


def waist(car):
    # The inner scraper follows the moving window. The padded rear corner
    # stays on the pillar and clears the path of the frameless glass.
    b, top = car.body, car.views["top"]
    for s, door, side in flanks(car):
        sash = formed(
            door,
            side,
            [
                (-31.48, 82.8, 85.9),
                (-29.44, 81.56, 85.74),
                (-19.4, 81.19, 85.02),
                (-5.0, 80.7, 84.51),
                (23.0, 80.2, 84.41),
                (40.0, 80.18, 84.95),
                (52.7, 80.21, 84.24),
                (57.4, 80.38, 83.49),
                (60.0, 80.75, 83.11),
                (62.12, 81.27, 82.8),
                (63.78, 81.84, 82.09),
            ],
            SEAL,
            lift=0.71,
            beneath=1.85,
            span=6,
            limits=(67.0, 88.0),
            rounds=9,
            pitch=1.22,
        )
        door.tube(sash[:, 0], 0.255, SATIN, 7, up=side.normal)
        door.tube(sash[:, 1] + 0.17 * side.normal, 0.138, EDGE, 5, up=side.normal)
        formed(
            b,
            side,
            [
                (82.35, -38.61, -33.1),
                (84.16, -39.1, -32.48),
                (90.3, -38.56, -32.69),
                (98.0, -35.77, -32.36),
                (101.21, -33.8, -30.65),
                (102.88, -31.3, -28.2),
            ],
            SEAL,
            cross=True,
            span=5,
            limits=(48.0, 87.0),
            pitch=1.14,
            lift=0.52,
            beneath=1.39,
        )
        # Return the fender into the screen base. The steering shroud
        # touches the cutout under the left pillar. Bridge the opening on
        # the fixed panel, stopping short of the moving door at X=65.
        formed(
            b,
            top,
            [
                (65.8, 76.38, 79.77),
                (66.44, 74.5, 83.5),
                (69.0, 73.08, 84.61),
                (73.1, 72.4, 84.85),
                (77.93, 72.68, 84.39),
                (82.6, 74.15, 82.05),
                (84.24, 76.0, 79.17),
            ],
            PEARL,
            side=s,
            span=12,
            pitch=0.65,
            slot=1,
            lift=0.245,
            beneath=1.46,
            rounds=22,
            limits=(70.0, 87.4),
        )
        # A folded door-top ledge sits over the old lower lip of the
        # glass. Keep its outside edge below the moving weatherstrip.
        formed(
            door,
            top,
            [
                (-31.49, 78.58, 81.78),
                (-30.07, 77.89, 86.5),
                (-16.47, 76.43, 86.0),
                (3.33, 75.69, 84.32),
                (28.0, 74.0, 83.6),
                (39.14, 73.53, 82.6),
                (50.9, 73.16, 81.53),
                (58.4, 73.0, 80.16),
                (63.27, 74.67, 77.14),
            ],
            PEARL,
            side=s,
            slot=1,
            span=10,
            pitch=1.27,
            lift=0.235,
            limits=(69.0, 87.7),
            rounds=10,
            beneath=1.26,
        )
        # Flush mirror gusset with a smaller supporting foot than the glass.
        formed(
            door,
            side,
            [
                (44.22, 71.54, 72.81),
                (46.95, 69.46, 74.53),
                (50.3, 69.84, 75.4),
                (53.17, 72.17, 75.61),
                (55.71, 74.91, 75.57),
            ],
            SEAL,
            lift=0.46,
            beneath=1.29,
            span=5,
            limits=(71.0, 90.0),
        )
        # A thin painted bolster under the main side opening closes the
        # corners cut into the original pressing behind the grille frame.
        formed(
            b,
            side,
            [
                (-89.68, 42.46, 58.6),
                (-87.28, 40.31, 61.87),
                (-78.0, 39.55, 62.13),
                (-52.0, 39.4, 62.32),
                (-35.24, 39.88, 62.14),
                (-33.1, 41.12, 60.71),
            ],
            PEARL,
            lift=0.15,
            beneath=2.8,
            span=10,
            slot=1,
            pitch=1.57,
            datum=lambda x, z: 93.39 - 0.049 * (x + 35.0) - 0.0061 * (z - 54.0) ** 2,
        )
        # A fixed seal along the roof rail runs into the leading pillar.
        # The window itself remains attached to the frameless door.
        formed(
            b,
            side,
            [
                (-34.22, 99.36, 101.29),
                (-31.81, 101.5, 103.64),
                (-25.02, 102.01, 104.18),
                (-7.0, 102.1, 104.06),
                (7.0, 101.72, 103.83),
                (15.0, 101.03, 103.37),
                (20.0, 99.66, 102.31),
                (26.73, 97.2, 100.71),
                (32.0, 95.44, 98.49),
                (43.5, 90.57, 93.94),
                (53.36, 86.34, 89.35),
                (61.3, 83.1, 85.12),
            ],
            SEAL,
            limits=(52, 77),
            span=5,
            pitch=1.28,
            lift=0.37,
            beneath=1.57,
            rounds=6,
        )
    # Continue the windscreen gasket smoothly across the top of the roof.
    lip = formed(
        b,
        top,
        [
            (-57.7, 27.66, 31.55),
            (-52.16, 27.13, 30.84),
            (-44.3, 28.29, 31.74),
            (-25.77, 29.1, 32.55),
            (0.0, 29.51, 32.67),
            (25.77, 29.1, 32.55),
            (44.3, 28.29, 31.74),
            (52.16, 27.13, 30.84),
            (57.7, 27.66, 31.55),
        ],
        SEAL,
        cross=True,
        span=4,
        pitch=1.4,
        limits=(94, 112),
        lift=0.29,
        beneath=1.53,
    )
    b.tube(lip[:, 0], 0.13, SATIN, 5)
    # A continuous recessed intake at the foot of the wiper. A separate
    # seal across the bonnet avoids notches from the original wiper recess.
    lip = formed(
        b,
        top,
        [
            (-60.7, 107.32, 109.16),
            (-52.0, 106.42, 111.2),
            (-28.0, 106.2, 112.6),
            (-15.0, 106.37, 113.34),
            (0.0, 106.66, 113.36),
            (15.0, 106.37, 113.34),
            (28.0, 106.2, 112.6),
            (52.0, 106.42, 111.2),
            (60.7, 107.32, 109.16),
        ],
        SEAL,
        lift=0.29,
        beneath=4.15,
        span=4,
        cross=True,
        pitch=2.3,
        datum=lambda x, y: 80.25 - 0.00012 * y * y - 0.097 * (x - 107.5),
    )
    b.tube(lip[:, -1], 0.195, SATIN, 6)


def chassis(car):
    """Re-use the door, glass and sill datums without prescribing a bumper or side treatment."""
    waist(car)
    quarter(car)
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
    car.line(
        0,
        [
            # End both sill joints in the hem of the opening.
            (-101.9, 31.15),
            (-91.0, 30.6),
            (-82.0, 30.5),
            (-38.0, 30.5),
            (-22.0, 30.5),
            (60.0, 30.5),
            (79.2, 31.3),
        ],
    )
    car.line(0, [(146.45, 46.6), (167, 43), (190, 42.3), (215, 42.1)])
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


def fit(car):
    chassis(car)
    b = car.body
    nose, rear, top = [car.views[n] for n in ("nose", "rear", "top")]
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
        flange(b, side, 113.78, 33.22, 16, 161, SEAL, -0.39, 1.92, (18.5, 18.3, 12.6))
        flange(b, side, -135.60, 33.22, 12, 164, SEAL, -0.33, 1.92, (18.3, 27.1, 0.0))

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
                (65.89, 54.2),
                (67.0, 51.7),
                (76.43, 51.1),
                (83.34, 54.61),
                (86.76, 61.25),
                (90.08, 68.44),
                (90.57, 71.9),
                (87.61, 73.7),
                (68.11, 74.26),
                (65.93, 72.48),
            ],
            1.32,
            True,
        )

        def extractor(x, z):
            return 88.69 - 0.023 * (x - 68.0) - 0.029 * (z - 61.0) - 0.0022 * (z - 61.0) ** 2

        panel(b, side, wedge, PEARL, 0.18, extractor, 7, slot=1)
        ring = side.xyz(*wedge.T, extractor(*wedge.T) + 0.18)
        b.grid([ring - 5.3 * side.normal, ring], PEARL, ring - ring.mean(0), 1)
        for j in range(5):
            z = 54.4 + j * 3.93
            uv = oval(24, 0.58) * [4.33 + j * 1.22, 1.01] + [73.35 + 1.18 * j, z]
            panel(b, side, uv, SEAL, 0.53, extractor, 3)
            strip(
                b,
                side,
                [(69.64, z - 0.79), (73.61 + j, z - 0.94), (77.33 + j * 2.22, z - 0.81)],
                ALLOY,
                0.30,
                0.75,
                extractor,
            )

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
