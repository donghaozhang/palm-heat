"""Meteora. A rounded long-tail GT with inset side scoops and quad exhaust."""

import numpy as np
from bake import (
    arc_basis,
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
from coachpanels import formed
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


def glazed_lid(car):
    # Inner bead against the glass, outside lip against the buttress. The
    # reveal grows from a shallow channel at the tail to an upright wall
    # next to the cabin. Both rails stay continuous around the front corners.
    half = np.array(
        [
            (-183.1, 34.4, 86.74, -185.4, 39.33, 88.2),
            (-181.8, 43.56, 82.6, -182.0, 46.12, 87.90),
            (-177.92, 43.76, 77.91, -178.1, 51.49, 87.99),
            (-171.8, 45.82, 78.5, -172.53, 56.64, 87.34),
            (-164.0, 47.81, 79.91, -163.99, 55.84, 84.41),
            (-157.8, 48.07, 80.77, -157.8, 54.73, 84.44),
            (-149.0, 48.45, 82.64, -149.0, 54.74, 86.73),
            (-140.1, 48.22, 87.56, -140.1, 54.09, 89.72),
            (-123.2, 47.57, 88.18, -123.2, 53.65, 94.64),
            (-104.0, 46.79, 87.99, -104.0, 52.42, 99.9),
            (-89.0, 45.65, 87.51, -89.0, 50.76, 103.83),
            (-75.0, 43.08, 87.09, -75.0, 47.57, 106.99),
            (-65.5, 40.14, 86.76, -65.5, 45.86, 109.14),
            (-59.62, 36.81, 86.1, -58.65, 43.13, 110.65),
            (-55.66, 33.25, 85.77, -53.17, 40.48, 112.27),
            (-54.22, 25.74, 85.63, -49.79, 35.91, 113.65),
            (-54.0, 14.44, 85.44, -48.21, 24.43, 114.61),
            (-54.0, 0.0, 85.51, -48.14, 0.0, 115.39),
        ]
    )
    route = sample_path(np.vstack((half, half[-2::-1] * [1, -1, 1, 1, -1, 1])), 3.62)
    low, high = route[:, :3], route[:, 3:]
    normal = vec(-np.gradient(high[:, 1]), np.gradient(high[:, 0]), 0.0)
    normal /= np.maximum(0.001, np.linalg.norm(normal, axis=1)[:, None])
    # The exterior of this U is toward positive X at the firewall.
    inset = np.interp(high[:, 0], [-176.0, -156.0, -105.0, -85.0, -48.0], [0.46, 0.67, 1.15, 1.76, 2.02])[
        :, None
    ]
    rise = np.interp(
        high[:, 0], [-180.0, -157.0, -122.0, -87.0, -69.0, -48.0], [0.28, 0.45, 0.64, 0.77, 0.77, 0.48]
    )
    crown = high + vec(0, 0, rise)
    inside = crown - normal * (1.31 + inset)
    outer = crown + normal * 0.48
    step = low + normal * 0.28 + [0, 0, 0.31]
    b = car.body
    # Extend the reveal below the glass to screen the cabin and close
    # oblique sightlines between the wheel tub and each support.
    skirt = low - [0, 0, 29.37]
    b.grid([skirt, low + [0, 0, -1.44], low, step], SEAL, -normal + [0, 0, 0.16])
    # A recessed wall also closes the far end under the extractor.
    y = np.linspace(-52.0, 52.0, 16)
    b.grid([vec(-174.26, y, z) for z in (42.32, 80.55)], SEAL, [1.0, 0.0, 0.0])
    b.grid([step, inside, crown], CARBON, -normal + [0, 0, 0.51])
    # Close the return all the way to the deep corner of the folded hem.
    b.grid([crown, outer, outer - [0.0, 0.0, 6.32]], SEAL, normal + [0, 0, 0.32])
    b.tube(crown, 0.195, SATIN, 5)
    # Wrap the return in plan where the glass meets the outer blade.
    for side in (-1, 1):
        formed(
            b,
            car.views["top"],
            [
                (-184.3, 38.8, 44.6),
                (-181.2, 38.7, 49.73),
                (-177.2, 40.1, 52.68),
                (-172.8, 42.8, 57.77),
                (-169.0, 44.1, 56.94),
                (-165.62, 46.77, 53.56),
                (-161.4, 48.04, 51.59),
            ],
            SEAL,
            side=side,
            limits=(75.0, 94.0),
            lift=0.57,
            beneath=3.0,
            span=6,
            pitch=2.51,
            rounds=16,
        )
    # Roll the inside edge of the louvre frame into the side seals.
    # Seen through the glass, this is also the last wall of the bay.
    y = np.linspace(-49.95, 49.95, 29)
    arch = np.minimum(1.0, np.abs(y / 42.39) ** 3)
    line = vec(-175.51 + 0.77 * arch, y, 87.54 + 0.54 * arch)
    b.grid(
        [line - [0.0, 0.0, 12.02], line, line + [-6.26, 0.0, 0.53], line + [-6.26, 0.0, -3.28]],
        CARBON,
        np.array([[1.0, 0.0, 0.0], [0.55, 0.0, 1.0], [0.0, 0.0, 1.0], [-1.0, 0.0, 0.11]])[:, None, :],
    )
    # Finish the roof of the air passage below the fixed aero lip. Recess
    # the bottom of this panel behind the central brake-light strip.
    y = np.linspace(-48.3, 48.3, 33)

    def row(x, z):
        return vec(x + 0.00113 * y * y, y, z - 0.00017 * y * y)

    back = [
        row(x, z)
        for x, z in [(-215.5, 76.39), (-216.65, 79.51), (-215.6, 82.78), (-216.74, 85.28), (-217.6, 86.97)]
    ]
    b.grid(back, DEEP, [-1.0, 0.0, -0.29])
    b.tube(back[2], 0.32, SATIN, 6)
    for k in range(3, 31, 3):
        r = np.array([q[k] for q in back[:4]])
        b.grid(
            [r, r + [-2.48, 0, 0], r + [-2.48, 0.52, 0], r + [0, 0.52, 0]],
            SATIN,
            np.array([[0, -1.0, 0], [-1.0, -0.76, 0], [-1.0, 0.76, 0], [0, 1.0, 0]])[:, None, :],
        )


def engine_bay(car):
    """A mid-mounted V10 under the original, unbroken glass panel.

    Coordinates are centimetres in the chassis frame. The firewall is
    behind the seat backs. Keep the edge of the tray inside the wheel tubs.
    """
    b = car.body
    slack = getattr(b.far, "slack", 0.0)
    b.far.slack = getattr(b.far, "bay", slack)
    start = len(b.vertices)
    plenum = (0.54, 0.019, 0.009, 0.27, 0.38)
    mill = (0.55, 0.55, 0.49, 0.29, 0.68)
    copper = (0.59, 0.229, 0.051, 0.26, 0.61)

    def housing(x0, x1, y, z, width, height, ink):
        d = min(1.78, width * 0.27, (x1 - x0) * 0.19)
        bridge(
            b,
            [
                [x0, y, z, 0.86 * width, 0.74 * height],
                [x0 + d, y, z, width, height],
                [x1 - d, y, z, width, height],
                [x1, y, z, 0.86 * width, 0.74 * height],
            ],
            ink,
            n=16,
            power=0.40,
        )

    # Undertray, bulkheads and a tapered block. Deep sides close the view
    # through the quarter glass without reaching either seat back.
    housing(-171.5, -58.9, 0, 41.3, 46.25, 4.72, DEEP)
    for x, top in [(-169.1, 77.2), (-61.44, 81.22)]:
        z = (top + 39.0) * 0.5
        housing(x - 2.38, x + 2.38, 0, z, 46.2, top - z, CARBON)
    housing(-152.56, -78.04, 0, 54.11, 31.26, 9.4, SATIN)
    housing(-155.9, -72.76, 0, 71.77, 11.6, 7.4, CARBON)
    housing(-148.11, -80.1, 0, 78.7, 7.42, 1.35, EDGE)
    housing(-147.9, -80.44, 0, 79.82, 5.22, 0.86, SEAL)
    for y in (-3.16, 3.16):
        b.tube([[-144, y, 80.66], [-84.4, y, 80.66]], 0.40, copper, 6)

    for s in (-1.0, 1.0):
        # Two red cast covers with machined lands. Each bank carries five
        # individual bent intake runners and five plug wells.
        housing(-155.7, -73.6, s * 39.56, 58.44, 6.98, 9.10, SEAL)
        housing(-151.76, -76.76, s * 29.21, 64.16, 8.95, 6.38, CARBON)
        housing(-150.11, -77.92, s * 29.21, 69.72, 8.56, 3.71, plenum)
        for j in (25.5, 32.9, 34.55):
            b.tube([[-147.72, s * j, 73.28], [-80.31, s * j, 73.28]], 0.38, mill, 6)
        for j in range(5):
            x = -140.40 + j * 13.15 + 1.20 * s
            arc = curve(
                [
                    [x + 1.33, s * 7.7, 74.03],
                    [x + 1.3, s * 12.1, 75.41],
                    [x, s * 16.04, 74.45],
                    [x - 1.27, s * 19.08, 70.43],
                    [x - 1.46, s * 20.74, 61.81],
                ],
                3,
            )
            b.tube(arc, 3.82, mill, 10, up=(1.0, 0.0, 0.0))
            b.tube(arc[1:5], 4.19, SATIN, 10, up=(1.0, 0.0, 0.0))
            b.tube(arc[8:10], 4.18, copper, 10, up=(1.0, 0.0, 0.0))
            stud = [x, s * 29.12, 73.21]
            b.turned(
                stud, [0.0, 0.0, 1.0], [(-0.89, 2.36), (0.15, 2.32), (0.4, 1.88), (0.4, 0.15)], SEAL, 10
            )
            b.turned(stud, [0.0, 0.0, 1.0], [(0.18, 1.4), (0.6, 1.28), (0.76, 0.012)], EDGE, 6)
            # Feed hose on the outboard side of each cover.
            b.tube(
                [[x, 40.6 * s, 65.5], [x + 1.07, 38.3 * s, 67.86], [x + 1.62, 35.69 * s, 67.72]],
                1.67,
                SATIN,
                8,
                up=(1.0, 0.0, 0.0),
            )
        housing(-159.07, -144.74, s * 31.12, 59.27, 11.24, 6.53, CARBON)
        b.turned(
            [-157.95, 31.4 * s, 64.7],
            [0, 0, 1],
            [(-2.1, 5.1), (2.44, 5.1), (3.06, 4.6), (3.06, 0.02)],
            EDGE,
            14,
        )
        b.turned(
            [-157.95, 31.4 * s, 67.51], [0, 0, 1], [(-0.4, 3.75), (0.66, 3.63), (0.81, 0.02)], SATIN, 12
        )
        # Two triangulated stays bolt straight to the crossmember at the
        # cabin end. They sit under the glass and above the outer ducts.
        p = [[-67.3, s * 5.8, 79.21], [-72.64, s * 16.32, 78.5], [-89.2, s * 43.55, 76.56]]
        b.tube(p, 1.92, ALLOY, 10)
        b.tube(p[1:], 1.99, CHROME, 10)
        for x, y, z in [p[0], p[-1]]:
            b.turned(
                [x, y, z],
                [0.0, 0.0, 1.0],
                [(-13.86, 3.3), (0.56, 3.3), (1.06, 2.75), (1.06, 0.04)],
                SATIN,
                12,
            )
            b.turned([x, y, z], [0.0, 0.0, 1.0], [(0.7, 1.61), (1.3, 1.61), (1.7, 0.05)], mill, 6)
        for j in range(3):
            u = -121.5 + j * 5.83
            b.tube([[u, 0, 80.6], [u + 2.71, s * 2.72, 80.66]], 0.52, copper, 6)

    # Reject a refit onto a closed or shallower bay before writing a kit.
    x, y, z = np.vstack(b.vertices[start:])[:, :3].T
    if np.min(car.views["top"].at(x, y, lo=72.0, hi=127.0) - z) < 2.0:
        raise ValueError("engine bay requires 2 cm clearance under the glass")
    # The trailing edge of the glazed hatch ends in a recessed extractor.
    # Wrap it above the crossmember, leaving the spoiler tunnel open.
    top = car.views["top"]
    edge = formed(
        b,
        top,
        [
            (-55.14, -198.51, -194.42),
            (-51.73, -203.31, -185.73),
            (-43.35, -205.04, -178.3),
            (-24, -205.8, -177.9),
            (0, -206.51, -178.6),
            (24, -205.8, -177.9),
            (43.35, -205.04, -178.3),
            (51.73, -203.31, -185.73),
            (55.14, -198.51, -194.42),
        ],
        CARBON,
        cross=True,
        span=12,
        pitch=1.92,
        limits=(74.0, 95.0),
        beneath=2.73,
        lift=0.58,
        rounds=11,
    )
    b.tube(edge[:, -1], 0.39, SEAL, 7)
    for i in [3, 6, 9]:
        rail = edge[5:-5, i] + [0.0, 0.0, 0.38]
        b.tube(rail, 0.88, SATIN, 7)
        b.tube(rail + [0.47, 0.0, 0.67], 0.18, EDGE, 5)
    b.far.slack = slack


def coach_trim(car):
    b = car.body
    top, side, rear = [car.views[n] for n in ("top", "left", "rear")]

    # An inclined circular filler on a fitted seat. The bolt circle and
    # locking bar are machined in one plane. Drape only the outer seal.
    centre = np.array([-81.3, -94.96, 76.3])
    u, v, w = arc_basis([0.055, -1.0, 0.254])
    arc = oval(40)
    rim = centre + 6.53 * (arc[:, :1] * u + arc[:, 1:] * v)
    base = side.skin(rim[:, [0, 2]], -0.53)
    b.grid([base, rim, rim + 0.26 * w], SEAL, rim - centre)
    b.turned(centre, w, [(0.19, 6.54), (0.37, 6.42), (0.38, 5.13), (0.16, 5.02), (0.16, 0.02)], SEAL, 40)
    b.turned(centre, w, [(0.31, 6.32), (0.48, 6.18), (0.50, 5.41), (0.37, 5.19)], ALLOY, 40)
    b.turned(centre, w, [(0.1, 5.07), (0.53, 5.06), (0.61, 4.68), (0.62, 0.025)], SATIN, 40)
    for i in range(6):
        a = 2.0 * np.pi * (i + 0.5) / 6.0
        o = centre + 5.79 * (np.cos(a) * u + np.sin(a) * v) + 0.51 * w
        b.turned(o, w, [(-0.22, 0.236), (0.085, 0.236), (0.13, 0.167), (0.13, 0.009)], DEEP, 6)
    b.tube(
        [
            centre + 0.42 * w - 3.42 * u,
            centre + 0.88 * w - 3.19 * u,
            centre + 0.965 * w + 3.19 * u,
            centre + 0.43 * w + 3.42 * u,
        ],
        0.45,
        ALLOY,
        8,
        up=v,
    )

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


def chassis(car, caps=HONEY):
    """Re-use the door, glass and sill datums without prescribing a bumper or side treatment."""
    glazed_lid(car)
    engine_bay(car)
    coach_trim(car)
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
    # Follow the tumblehome into the glass. The side and plan seam maps
    # meet at the shoulder. Stop at that junction to avoid a second stroke.
    car.line(3, [(-38.42, 70.34), (-38.39, 75.9), (-38.2, 81.3), (-37.9, 85.85)])
    # Meet the folded arch just above axle height. Leave no free end
    # below the fuel cap, or gap at the back of the door.
    car.line(0, [(-98.25, 41.5), (-89.4, 55.7), (-77.0, 68.7), (-61.2, 72.0), (-37.6, 71.25)])
    car.line(0, [(-217.0, 55), (-205, 55), (-183.0, 55), (-171.6, 53.3)])
    car.line(0, [(156.15, 52.45), (174, 46.4), (189, 44.3), (200, 43.2), (211, 42.65)])
    car.line(3, [(212, 0), (209, 28), (200, 43), (179, 50), (142, 54), (103, 59), (87, 62)])
    car.line(3, [(102, 57), (119, 36), (123, 14), (123, 0)])
    car.line(3, [(-193, 0), (-191, 33), (-183, 52), (-151, 56), (-95, 52), (-60, 45), (-50, 37)])
    car.line(3, [(-196, 82), (-188, 70), (-176, 64), (-152, 62), (-124, 61)])
    car.line(4, [(0, 43.1), (19, 42.8), (39, 42.1), (55, 41.9), (72, 43), (88, 45)])
    car.line(5, [(0, 54), (26, 54), (53, 54), (74, 54), (86, 54)])
    mirrors(car, (58.0, 89.2, 74.2, 52.0, 102.6, 87.9, 10.1, 5.1, 10.6, 0.92), caps)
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


def fit(car):
    chassis(car)
    b = car.body
    nose, rear, top = [car.views[n] for n in ("nose", "rear", "top")]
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
        flange(b, side, 121.54, 36.38, 16, 156, SEAL, -0.38, 1.93, (15.2, 14.6, 12.65))
        flange(b, side, -135.31, 36.38, 15, 159, SEAL, -0.53, 1.93, (14.2, 23.0, 0.0))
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
