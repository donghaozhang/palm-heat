"""Scythe. Twin roof intake, carbon tunnels, double light blades and hot titanium."""

import numpy as np
from coachpanels import formed, rib
from bake import (
    AMBER,
    ALLOY,
    CARBON,
    DEEP,
    EDGE,
    IVORY,
    LIGHT,
    RED,
    SATIN,
    SEAL,
    TAIL,
    oval,
    sample_path,
    vec,
)
from fittings import (
    Slope,
    light_box,
    flange,
    flanks,
    glass,
    handles,
    louvres,
    mirrors,
    panel,
    pipe,
    rim_cell,
    sill,
    strip,
    tailpipe,
)

LIME = (0.151, 0.392, 0.022, 0.215, 0.21)


def rear_wing(car):
    # Fixed beam carries two bearings. The blade rotates about the transverse
    # line x=-215, z=105.7; its lower skin clears the old trailing edge.
    b = car.body
    m = car.moving
    for side in [-1, 1]:
        for y in [42.0, 78.0]:
            at = [-215.0, side * y, 105.7]
            b.turned(
                at, [0.0, side, 0.0], [(-2.56, 1.24), (2.57, 1.24), (2.78, 0.98), (2.78, 0.008)], CARBON, 16
            )
            b.turned(at, [0.0, side, 0.0], [(2.72, 0.63), (2.93, 0.63), (3.02, 0.016)], EDGE, 12)
            # Thin vertical bracket seated in the existing main plane.
            points = [
                [-211.0, 101.4],
                [-212.0, 104.12],
                [-214.25, 106.01],
                [-216.0, 105.88],
                [-218.1, 101.4],
                [-218.0, 99.64],
                [-211.0, 99.6],
            ]
            x, z = np.array(points + [points[0]]).T
            a = vec(x, side * (y + 0.92), z)
            c = vec(x, side * (y - 0.92), z)
            b.cap(a, SATIN, [0, side, 0])
            b.cap(c, SATIN, [0, -side, 0])
            b.grid([a, c], CARBON, a - a.mean(0))
    y = np.linspace(-82.0, 82.0, 39)
    sweep = 0.00062 * y * y

    def edge(x, z):
        return vec(x + sweep * (x + 215.0) / (-21.0), y, z - 0.000054 * y * y)

    # Rounded nose, concave underside, knife edge and two flush index marks.
    ring = [
        (-214.12, 105.7),
        (-214.21, 106.5),
        (-215.0, 106.94),
        (-219.0, 107.34),
        (-226.0, 109.57),
        (-232.0, 111.63),
        (-236.0, 112.61),
        (-236.0, 111.88),
        (-232.0, 110.95),
        (-226.0, 109.0),
        (-219.0, 106.25),
        (-215.0, 104.91),
        (-214.12, 105.7),
    ]
    pts = np.stack([edge(x, z) for x, z in ring])
    m.grid(pts, CARBON, pts - pts[:-1].mean(0))
    for i in [0, -1]:
        m.cap(pts[:, i], EDGE, [0, np.sign(y[i]), 0.0])
    m.tube(pts[6], 0.27, LIME, 7, up=(0.0, 0.0, 1.0))
    for d in [-1, 1]:
        for mark in [62.0, 64.4]:
            a = pts[3:7, 19]
            factor = mark / 82.0
            c = a + (pts[3:7, -1] - a) * factor
            c[:, 1] *= d
            m.grid([c + [0, -0.44, 0.07], c + [0, 0.44, 0.07]], LIME, [0, 0, 1])


def canopy(car):
    """Carry the rear canopy into the tail with a pair of unbroken carbon rails."""
    b = car.body
    top = car.views["top"]
    # A moulded cowl under the wiper. Keep the centre low, above the paint
    # but clear of the arc of the arm itself. Both ends run into the ducts.
    profile = np.array(
        [
            (0, 116.0, 138.0, 76.91, 71.67),
            (12, 115.0, 137.3, 76.39, 71.35),
            (26, 110.0, 132.5, 77.81, 70.31),
            (34, 105.0, 127.8, 77.95, 70.51),
            (43, 100.0, 120.0, 77.16, 70.78),
            (50, 93.0, 111.0, 76.69, 71.6),
            (55, 86.5, 104.0, 76.22, 72.1),
            (58, 82.0, 98.0, 75.16, 72.41),
            (60.6, 78.6, 92.0, 74.96, 72.68),
            (62.6, 78.9, 85.0, 74.28, 73.5),
        ]
    )
    st = sample_path(np.vstack((profile[:0:-1] * [-1.0, 1.0, 1.0, 1.0, 1.0], profile)), 1.3)
    y, low, high, start, stop = st.T
    t = np.linspace(0, 1, 13)[None, :]
    u = low[:, None] * (1 - t) + high[:, None] * t
    h = start[:, None] * (1 - t) + stop[:, None] * t - 0.60 * np.sin(t * np.pi)
    p = vec(u, np.broadcast_to(y[:, None], u.shape), h)
    b.grid(p, CARBON, [0, 0, 1])
    for i in [0, -1]:
        b.grid([p[:, i] - [0.0, 0.0, 3.4], p[:, i]], SEAL, [-1 if i == 0 else 1, 0, 0.2])
        b.tube(p[:, i], 0.32, SEAL, n=6)
    for s, door, side in flanks(car):
        # Curved glazing channel. A separate polished sill on the door
        # follows the latch, while the fixed quarter is part of the roof.
        shoulder = formed(
            b,
            top,
            [
                (-92.0, 43.0, 45.2),
                (-74.0, 43.0, 48.7),
                (-54.0, 44.9, 53.3),
                (-38.0, 43.0, 56.0),
                (-29.0, 42.0, 58.6),
                (-21.7, 40.0, 62.2),
                (-15.6, 38.5, 63.1),
                (-11.4, 37.3, 60.2),
            ],
            CARBON,
            side=s,
            span=17,
            lift=0.45,
            beneath=2.3,
            limits=(74.0, 112.0),
            pitch=1.35,
        )
        b.tube(shoulder[:, -1], 0.23, SEAL, 6)
        formed(
            b,
            top,
            [
                (13.8, -23.6, -10.7),
                (25.0, -24.1, -10.6),
                (34.0, -27.0, -10.78),
                (39.0, -28.0, -11.14),
                (45.0, -25.0, -11.11),
                (49.0, -20.0, -11.32),
            ],
            CARBON,
            cross=True,
            side=s,
            lift=0.48,
            beneath=1.5,
            span=10,
            limits=(88, 114),
        )
        # A small sail reinforces the mirror mounting. It is attached to
        # the hinged door rather than the body or the wheel housing.
        pad = formed(
            door,
            side,
            [
                (37.2, 63.2, 64.8),
                (39.3, 61.5, 65.9),
                (44.3, 61.4, 67.9),
                (47.5, 62.4, 68.27),
                (49.8, 65.0, 68.3),
                (50.6, 67.0, 68.1),
            ],
            CARBON,
            pitch=0.93,
            span=6,
            lift=0.47,
            limits=(66, 89),
            beneath=1.42,
        )
        door.tube(pad[:, 0], 0.14, SEAL, 6, up=side.normal)
        # A wrap-around heat shield behind the tyre, with finned air outlets.
        # Its leading edge clears the outside of the arch at full droop.
        bank = formed(
            b,
            side,
            [
                (40.25, -198.6, -194.4),
                (42.0, -199.8, -190.3),
                (48.0, -201.8, -185.5),
                (55.0, -204.0, -181.28),
                (60.7, -205.43, -177.9),
                (65.7, -206.0, -170.57),
                (70.0, -207.5, -164.6),
                (72.9, -207.5, -160.6),
                (75.8, -203.2, -158.0),
                (78.15, -191.0, -157.39),
            ],
            CARBON,
            cross=True,
            lift=0.74,
            beneath=3.5,
            span=23,
            limits=(84.0, 103.0),
            pitch=1.21,
            rounds=12,
        )
        b.tube(bank[:, -1], 0.33, SATIN, 7, up=side.normal)
        b.tube(bank[2:-1, 0], 0.30, SEAL, 6, up=side.normal)
        for j in range(3):
            start = -201.1 - j * 0.65
            end = -187.9 + j * 5.15
            x = np.linspace(start, end, 14)
            z = 55.8 + 5.72 * j + 0.071 * (x - start)
            h = side.at(x, z, 84.0, 103.0)
            if (h < 84.0).any():
                raise ValueError("duct clearance")
            edge = side.xyz(x, z, h + 0.92)
            rib(b, edge + 0.56 * side.normal, 1.36 * side.normal, [0, 0, 1.46], SEAL, EDGE)
        # A slender highlight where the heat shield turns under the wing.
        b.tube(bank[-4, 4:-2] + side.normal * 0.11, 0.16, LIME, 6, up=side.normal)


def fit(car):
    canopy(car)
    rear_wing(car)
    b = car.body
    nose, rear, top = [car.views[n] for n in ("nose", "rear", "top")]
    car.line(
        0,
        [
            (-9.8, 73),
            (-10, 64),
            (-10, 51),
            (-8, 46.4),
            (14, 46.2),
            (42, 46.2),
            (55.5, 49),
            (56, 58),
            (56, 68),
            (55, 72.3),
        ],
    )
    car.line(0, [(-102, 55), (-79, 57), (-46, 55), (-11, 54)])
    car.line(0, [(55.85, 53), (56.2, 60), (56.17, 67.5), (55.94, 73)])
    car.line(3, [(207, 0), (206, 14), (200, 29), (180, 36), (150, 39), (130, 37), (119, 33)])
    car.line(3, [(188, 53), (171, 53), (148, 62), (115, 67), (83, 66), (58, 61)])
    car.line(3, [(-183, 54), (-167, 60), (-136, 61), (-94, 58), (-55, 59), (-36, 62)])
    car.line(3, [(58, 61), (31, 66), (10, 68), (-9, 66), (-18, 62)])
    car.line(3, [(-13, 0), (-14, 19), (-16, 34), (-16, 46)])
    car.line(4, [(6, 39), (24, 40), (47, 42), (68, 44), (83, 45)])
    car.line(5, [(15, 49), (23, 47), (48, 47), (64, 45), (81, 39)])
    # Stalk base is sunk into the shoulder of the door, not the fixed screen.
    mirrors(car, (43.0, 77.0, 63.0, 39.0, 101.6, 77.6, 9.4, 4.15, 9.6, 0.71), CARBON)
    handles(car, 3.3, 59.7, 6.85, SATIN, 0.25)
    glass(
        car,
        [
            [(-9.0, 77.4), (4, 76.45), (24, 75.79), (40, 75.34), (53, 75.5)],
            [(-9.0, 77.32), (-9.0, 84.0), (-9.0, 92.2), (-6, 95.26), (13, 95.67), (29, 94.9), (42.5, 93.1)],
        ],
        (45, 69),
        1.45,
    )
    sill(
        car,
        [
            (-99, 96.8, 16),
            (-91, 97.1, 14.6),
            (-58, 97, 13.9),
            (-12, 96.8, 13.3),
            (28, 96.9, 13.6),
            (65, 97.8, 14.9),
            (85, 98.9, 16),
        ],
        LIME,
        2.25,
    )

    for s, door, side in flanks(car):
        flange(b, side, 125.52, 36, 17, 159, CARBON, 0.25, 2.4)
        flange(b, side, -138.33, 36, 8, 169, CARBON, 0.35, 2.75)

        # A duct recessed between the side fence and the rear haunch. Its
        # upper shoulder joins the fixed tub just below the hinge cut.
        mouth = sample_path(
            [(-53, 31), (-51, 39), (-43, 44), (-26, 43), (-11, 39), (-7, 35), (-17, 31), (-36, 29)],
            1.75,
            True,
        )

        def side_depth(x, z):
            return 88.2 + 0.095 * (-x - 22) + np.clip(z - 40, 0.0, 9.0) * 0.85

        panel(b, side, mouth, DEEP, 0.15, side_depth, 5)
        pipe(b, side, mouth, CARBON, 0.56, 1.24, side_depth)
        louvres(b, side, [(-45, 32), (-43, 36), (-42, 42)], (4.0, -0.07), 7, 0.74, side_depth, 0.43)
        x = np.array([-99.0, -92, -81, -63, -50, -38, -28, -15, -10, 0, 12, 24, 34, 45, 56])
        h = np.array([46.0, 51, 51, 49.2, 49.0, 48.2, 47, 46.4, 45.4, 44.5, 43.4, 42.2, 40.7, 43.0, 47.0])
        extend = np.array(
            [98.7, 99.0, 98.0, 96.0, 94.4, 92.0, 91.7, 91.0, 90.5, 89.5, 88.0, 87.0, 87.0, 91.8, 94.0]
        )
        slab = []
        for dz, dh in [(1.2, -2.0), (0.55, 0.22), (0.08, 0.48), (-0.69, 0.6), (-1.32, 0.36), (-2.1, -2.5)]:
            slab.append(side.xyz(x, h + dz, extend + dh))
        b.grid(slab, CARBON, side.normal)
        b.tube(slab[2], 0.24, EDGE, 6, up=side.normal)

        # Exit ramps on the inboard shoulder. The upper panel has deep
        # skirts which close the rough opening behind the front wheels.
        def aero(x, y):
            return (
                73.72
                - 0.122 * (x - 102.0)
                - 0.0024 * (x - 102.0) ** 2
                + 0.117 * (abs(y) - 56.0)
                + 0.083 * np.maximum(x - 140.0, 0.0)
            )

        slot = sample_path(
            [
                (88.0, s * 59.0),
                (102.4, s * 51.44),
                (124.0, s * 48.8),
                (149.0, s * 42.4),
                (169.0, s * 40.35),
                (165.0, s * 46.6),
                (150.0, s * 55.4),
                (135.0, s * 64.08),
                (119.8, s * 68.69),
                (105.4, s * 68.5),
                (94.2, s * 65.4),
            ],
            1.79,
            True,
        )

        def ramp(d):
            return top.xyz(*slot.T, aero(*slot.T) + d)

        panel(b, top, slot, CARBON, 0.61, aero, 10)
        ring = ramp(0.6)
        b.grid([ramp(-8.0), ramp(-0.34), ring], SEAL, ring - ring.mean(0))
        pipe(b, top, slot, SATIN, 0.61, 1.24, aero)
        for j in range(6):
            u = 95.4 + j * 7.18
            v = [56.8, 53.4, 52.57, 51.6, 50.4, 48.8][j]
            w = [64.1, 66.0, 66.0, 65.3, 62.9, 58.6][j]
            line = [(u, s * v), (u + 3, s * (v + w) * 0.5), (u + 7.34, s * w)]
            strip(b, top, line, DEEP, 3.86, 0.83, aero)
            strip(b, top, line, SATIN, 1.58, 1.60, aero)
            strip(b, top, line, EDGE, 0.39, 1.79, aero)
        # Teardrop intake in the engine shoulder, entirely behind the opening door.
        wing = sample_path(
            [
                (-46.5, 76 * s),
                (-40.8, 70 * s),
                (-31.0, 67.3 * s),
                (-17.2, 68.6 * s),
                (-13.8, 73 * s),
                (-17.76, 79.2 * s),
                (-28.0, 85.9 * s),
                (-40.0, 84 * s),
            ],
            1.32,
            True,
        )

        def shoulder(x, y):
            return 74.51 - 0.285 * (x + 20.0) - 0.37 * (abs(y) - 76.0) - 0.0095 * (x + 27.0) ** 2

        panel(b, top, wing, DEEP, 0.26, shoulder, 6)
        edge = top.xyz(*wing.T, shoulder(*wing.T) + 0.33)
        b.grid([edge - [0.0, 0.0, 10.0], edge], CARBON, edge - edge.mean(0))
        pipe(b, top, wing, CARBON, 0.26, 1.84, shoulder)
        for j in range(3):
            u = -35.0 + 6.62 * j
            strip(
                b,
                top,
                [(u - 1.0, s * 70.0), (u, s * 77.0), (u + 1.7, s * (82.0 - j))],
                EDGE,
                0.68,
                1.14,
                shoulder,
            )
        # Twin light blades meet at the inboard tip. The optical plane is
        # pitched into the nose and the three projectors follow its crown.
        view = Slope(181.0, 57.0, 33.0, s)

        def lens(u, v):
            return 4.07 - 0.192 * (v - 65.0) + 0.02 * u - 0.004 * u * u - 0.0038 * u * (v - 74.0)

        outline = [
            (16.5, 52.55),
            (11.2, 54.7),
            (4.0, 61.0),
            (-3.1, 68.4),
            (-13.3, 77.0),
            (-19.42, 86.56),
            (-13.0, 87.89),
            (1.1, 86.0),
            (10.64, 81.42),
            (15.46, 75.12),
            (18.34, 64.8),
            (18.3, 56.56),
        ]
        light_box(b, view, outline, lens, SATIN)
        for i, lane in enumerate(
            [
                [(15.94, 56.0), (6.28, 62.83), (-3.4, 72.88), (-15.7, 85.65)],
                [(15.94, 56.0), (15.61, 65.0), (11.6, 75.67), (5.76, 80.45), (-4.8, 84.88)],
            ]
        ):
            strip(b, view, lane, IVORY if not i else ALLOY, 1.31, 1.11, lens)
            strip(car.lamps, view, lane, LIGHT, 0.86, 1.29, lens, slot=0)
        for j in range(3):
            u = 8.21 - j * 5.44
            v = 68.63 + j * 4.7
            rim_cell(
                car,
                view.xyz(u, v, lens(u, v) + 0.73),
                view.normal + [0.19, 0.132 * s, 0.0],
                2.43,
                EDGE,
                n=20,
            )
        strip(b, view, [(-10.8, 85.6), (-6.0, 84.2), (-0.81, 82.5)], AMBER, 1.23, 1.10, lens)

        # Two banks of dark cooling fins and a knife edge on the splitter.
        def outer(y, z):
            return 210.0 - 0.86 * (abs(y) - 45.0) + 0.11 * (z - 26)

        def inner(y, z):
            return 209.0 - 0.012 * (y * y) + 0.17 * (z - 25)

        for j in range(3):
            z = 21.5 + j * 4.25
            strip(b, nose, [(3 * s, z), (18 * s, z + 0.25), (33 * s, z + 0.68)], SATIN, 1.32, 0.72, inner)
            strip(b, nose, [(49 * s, z), (59 * s, z + 0.45), (69 * s, z + 0.95)], EDGE, 0.62, 0.52, outer)
        for v in [8.0, 17.0, 26.0]:
            strip(b, nose, [(v * s, 18), (v * s, 26), ((v + 1) * s, 31)], CARBON, 1.3, 0.86, inner)
        lip = sample_path(
            [(0, 16.6), (23 * s, 16.5), (37 * s, 15.6), (55 * s, 14.2), (75 * s, 13.5), (91 * s, 14.0)], 2.0
        )

        def lip_x(y, z):
            return 234.2 - 0.005 * y * y

        pipe(b, nose, lip, CARBON, 0, 2.27, lip_x)
        pipe(b, nose, lip + [0, 0.38], EDGE, 0.97, 0.34, lip_x)
        # The small canard is flanked by a dark fender return.
        fin = sample_path(
            [
                (163.68, 24.63),
                (164.56, 37.58),
                (168.23, 43.54),
                (176.55, 41.46),
                (184.53, 36.24),
                (192.32, 28.55),
                (193.24, 24.23),
                (185.4, 22.46),
                (172.56, 22.51),
            ],
            1.16,
            True,
        )

        def return_y(x, z):
            return (
                100.65 - 0.077 * (x - 164.0) - 0.0036 * (x - 177.0) ** 2 + 0.17 * np.maximum(z - 35.0, 0.0)
            )

        deflect = panel(b, side, fin, CARBON, 0.31, return_y, 5)
        b.grid([deflect - 16.0 * side.normal, deflect], CARBON, deflect - deflect.mean(0))
        pipe(b, side, fin, SATIN, 0.53, 1.03, return_y)
        strip(
            b,
            side,
            [(164.84, 39.7), (172.0, 37.3), (180.0, 33.69), (190.9, 26.58)],
            LIME,
            1.38,
            1.24,
            return_y,
        )
        strip(b, side, [(164.84, 34.4), (172.0, 32.83), (181.79, 28.94)], EDGE, 0.44, 1.02, return_y)
        # Anchored outlet below the endplate on the rear wing.
        extractor = sample_path(
            [
                (-181.55, 66.65 * s),
                (-167.56, 63.61 * s),
                (-145.66, 65.43 * s),
                (-126.26, 69.94 * s),
                (-112.4, 75.28 * s),
                (-125.0, 77.4 * s),
                (-152.0, 77.6 * s),
                (-174.0, 75.3 * s),
            ],
            1.82,
            True,
        )

        def deck(x, y):
            return 80.2 + 0.104 * (x + 149.0) + 0.27 * (abs(y) - 68.0) - 0.00117 * (x + 126.0) ** 2

        opening = panel(b, top, extractor, DEEP, 0.93, deck, 7)
        b.grid([opening - [0, 0, 6.0], opening], CARBON, opening - opening.mean(0))
        pipe(b, top, extractor, CARBON, 1.18, 1.16, deck)
        for j in range(5):
            u = -160.0 + 7.1 * j
            strip(
                b,
                top,
                [(u, s * (65.89 + j * 0.96)), (u + 2.0, s * 72.09), (u + 3.2, s * 76.8)],
                EDGE,
                0.67,
                1.54,
                deck,
            )

        # Rear light rail under the spoiler, halo and high titanium outlets.
        def line_x(y, z):
            return 216.5 - 0.0016 * y * y

        guide = [(s * 21.0, 62.4), (s * 36, 63.1), (s * 53, 63.4), (s * 71, 63.5), (s * 81, 64.1)]
        plate = sample_path(
            [
                (s * 20.0, 61.0),
                (s * 29.0, 65.0),
                (s * 53.0, 66.0),
                (s * 73.0, 71.87),
                (s * 84.0, 73.78),
                (s * 86.0, 65.0),
                (s * 80.0, 61.1),
                (s * 61.0, 61.37),
                (s * 40.0, 61.28),
            ],
            1.71,
            True,
        )
        panel(b, rear, plate, SEAL, 0.02, line_x, 6)
        pipe(b, rear, plate, CARBON, 0.16, 0.84, line_x)
        strip(b, rear, guide, SEAL, 3.48, 0.23, line_x)
        strip(b, rear, guide, RED, 1.66, 0.94, line_x)
        strip(car.lamps, rear, guide, TAIL, 1.07, 1.13, line_x, slot=1)
        rim_cell(car, [-212.7, s * 81.0, 69.4], [-1.0, s * 0.12, 0.06], 4.65, CARBON, red=True)
        tailpipe(b, [-224.0, s * 9.94, 57.6], [-1.0, s * 0.025, 0.019], 6.95, 0.79, True)
        for j in [0, 1, 2]:
            x = -221.0 + j * 6.4
            y = s * (23.0 + j * 12.0)
            pp = np.array(
                [
                    [x, y, 13],
                    [x + 2.0, y, 26],
                    [x + 21.0, y, 24],
                    [x + 33.0, y, 13],
                    [x + 28.0, y, 10.5],
                    [x + 2.0, y, 10.4],
                ]
            )
            b.cap(np.vstack([pp, pp[0]]), SATIN, [0.0, s, 0.0])
            b.tube(pp[[2, 1, 0, 5]], 0.58, EDGE, n=6, up=[0, 1, 0])
    # A recessed frame around the factory registration.
    bezel = oval(36, 0.25) * [16.63, 8.91] + [0.0, 33.0]
    pipe(b, rear, bezel, SATIN, 1.0, 1.48, lambda y, z: 226.75)
    for s in [-1, 1]:
        b.turned(
            [-227.4, 14.1 * s, 39.85],
            [-1.0, 0.0, 0.0],
            [(-0.44, 0.48), (0.11, 0.48), (0.19, 0.35), (0.19, 0.001)],
            ALLOY,
            8,
        )
