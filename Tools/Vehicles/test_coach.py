"""Regression checks for the six packaged fittings. No Unreal installation required."""

from pathlib import Path
import struct
import unittest
import zlib

import numpy as np

from bake import ALLOY, Part, Surface
from coach import LAYOUT, MODELS, SHELLS, verify
from distance_mesh import stations
from coachpanels import fair_envelope

RESOURCES = Path(__file__).resolve().parents[2] / "Resources/PalmDetail"


def repaired(data):
    """Exercise the parser beyond its cheap checksum guard."""
    copy = bytearray(data)
    struct.pack_into("<I", copy, 8, zlib.crc32(copy[12:]))
    return copy


def pieces(data):
    at = 16 + 2 * struct.unpack_from("<I", data, 12)[0]
    result = []
    while at < len(data):
        count, a, b = struct.unpack_from("<III", data, at)
        at += 12
        vertices = np.frombuffer(data, LAYOUT, count, at)
        at += count * LAYOUT.itemsize
        idx = np.frombuffer(data, "<u2", a + b, at)
        at += 2 * (a + b)
        result.append((vertices, (idx[:a], idx[a:])))
    return result


class Parts(unittest.TestCase):
    def test_folding_repeated_corners_has_no_16_bit_wrap(self):
        # A grid can cross 65k during construction. Its closed rails may
        # still pack into a small mesh, provided all attributes agree.
        p = Part()
        q = np.array([[[0.0, 0.0, 1.0], [0.0, 1.0, 1.0]], [[1.0, 0.0, 1.0], [1.0, 1.0, 1.0]]])
        p.grid(np.tile(q, (16385, 1, 1)), ALLOY, [0, 0, 1], normals=[0, 0, 1])
        p.grid(q, ALLOY, [0, 0, -1], normals=[0, 0, -1])
        p.grid(q, ALLOY, [0, 0, 1], slot=1, normals=[0, 0, 1])
        self.assertGreater(p.cursor, 65535)
        vertices, (main, trim) = pieces(bytes(16) + p.finish())[0]
        self.assertEqual(len(vertices), 12)
        self.assertTrue(set(main).isdisjoint(trim))
        self.assertTrue((vertices["normal"][main[-6:], 2] < 0).all())
        self.assertTrue((vertices["normal"][trim, 2] > 0).all())

        # The same count of distinct, live vertices has to fail safely.
        p = Part()
        x, y = np.meshgrid(np.arange(256), np.arange(256))
        p.grid(np.stack([x, y, 0 * x], axis=2), ALLOY, [0, 0, 1])
        with self.assertRaisesRegex(ValueError, "65535"):
            p.finish()

    def test_indices_keep_shading_boundaries(self):
        for car in MODELS:
            for vertices, sections in pieces((RESOURCES / (car + ".phc")).read_bytes()):
                seen = set()
                for idx in sections:
                    used = np.unique(idx)
                    self.assertTrue(seen.isdisjoint(used))
                    self.assertEqual(len(used), len(np.unique(vertices[used])))
                    seen.update(used)
                self.assertEqual(len(seen), len(vertices))

    def test_street_uses_only_original_vertices(self):
        for car in MODELS:
            data = (RESOURCES / (car + ".phc")).read_bytes()
            self.assertEqual(data[:4], b"PHK3")
            blocks = pieces(data)
            near, street = blocks[0], blocks[-1]
            n, indices = near
            s, coarse = street
            self.assertLess(len(s), len(n) * 0.5)
            self.assertLess(sum(map(len, coarse)), sum(map(len, indices)) * 0.45)
            # Each exact packed position, normal, pigment and finish in
            # the distant mesh must exist in its original material slot.
            for slot in (0, 1):
                rows = {row.tobytes() for row in n[np.unique(indices[slot])]}
                self.assertTrue(all(row.tobytes() in rows for row in s[np.unique(coarse[slot])]))
            old = bytearray(data[: -12 - len(s) * LAYOUT.itemsize - 2 * sum(map(len, coarse))])
            old[:4] = b"PHK1" if car in ("Meteora", "Solano", "Sable") else b"PHK2"
            self.assertEqual(verify(repaired(old), car), verify(data, car))
            old[:4] = b"PHK3"
            with self.assertRaisesRegex(ValueError, "missing street"):
                verify(repaired(old), car)

    def test_air_brake_leaves_the_fixed_fences_clear(self):
        verts, slots = pieces((RESOURCES / "Scythe.phc").read_bytes())[4]
        ys = verts["position"][:, 1].astype(float) * 0.01
        lo, hi = (
            np.minimum.reduce(ys[slots[0].reshape(-1, 3)], axis=1),
            np.maximum.reduce(ys[slots[0].reshape(-1, 3)], axis=1),
        )
        # All pitches share the Y coordinate. A triangle crossing a slot
        # is invalid even if all its vertices are outside the slot.
        for s in (-1.0, 1.0):
            start, end = sorted([s * 38.6, s * 43.54])
            self.assertFalse(np.any((lo < end) & (hi > start)))
        for a, b in [(-81.4, -44.0), (-38.1, 38.1), (44.0, 81.4)]:
            self.assertGreater(np.sum((lo >= a) & (hi <= b)), 100)

    def test_travel_of_lids_and_brake(self):
        # A pitch in the model's reversed assembly frame. Neither movement
        # changes the transverse position or stretches a painted surface.
        for car, origin, angle in (
            ("Vespera", [153.0, 0.0, 65.36], 19.7),
            ("Scythe", [-215.0, 0.0, 105.7], 32.0),
            ("Cinder", [-215.0, 0.0, 105.7], 32.0),
        ):
            data = (RESOURCES / (car + ".phc")).read_bytes()
            block, _ = pieces(data)[4]
            p = block["position"].astype("f8") * 0.01
            x, y, z = (p - origin).T
            a = np.deg2rad(angle)
            q = (
                np.stack([x * np.cos(a) + z * np.sin(a), y, -x * np.sin(a) + z * np.cos(a)], axis=-1)
                + origin
            )
            self.assertTrue(np.allclose(q[:, 1], p[:, 1]))
            self.assertTrue(
                np.allclose(np.linalg.norm(q - origin, axis=1), np.linalg.norm(p - origin, axis=1))
            )
            for sign in (-1, 1):
                if car == "Vespera":
                    lamp = (p[:, 0] > 187.0) & (sign * p[:, 1] > 30.0)
                    self.assertGreater(lamp.sum(), 12)
                    self.assertGreater((p[lamp, 2] - q[lamp, 2]).min(), 10.0)
                    self.assertLess(q[lamp, 2].max(), 56.0)
                else:
                    blade = (p[:, 0] < -232.0) & (sign * p[:, 1] > 40.0)
                    self.assertGreater(blade.sum(), 12)
                    self.assertGreater((q[blade, 2] - p[blade, 2]).min(), 7.0)
                    self.assertGreater(q[blade, 2].max(), 120.0)

    def test_arch_returns_clear_the_steering_envelope(self):
        # Measured wheel datums and half-widths in cm. Steering a tyre
        # about its hub keeps even the sharp outer corners in this sphere.
        # The inner shield can fold back only beyond the inboard shoulder.
        from bake import SEAL
        from distance_mesh import Body
        from fittings import flange

        for x, z, track, half, back in [
            (121.54, 36.38, 81.48, 12.65, 14.6),
            (-135.31, 36.38, 83.175, 14.35, 23.0),
            (113.78, 33.22, 76.397, 12.60, 18.3),
            (-135.60, 33.22, 81.63, 14.10, 27.1),
        ]:
            steer = half if x > 0 else 0.0
            limit = np.hypot(z, steer)
            side_limit = limit if x > 0 else half
            # A synthetic slab stops the check from depending on cooked
            # assets. Include the far triangles after simplifying the arc.
            plane = np.array([[x - 72, 95, 0], [x + 72, 95, 0], [x + 72, 95, 95], [x - 72, 95, 95]])
            view = Surface(plane[[[0, 1, 2], [2, 3, 0]]], "right")
            body = Body()
            flange(body, view, x, z, 0, 180, SEAL, feet=(18.5, back, steer))
            for shell in (body, body.far):
                v, idx = pieces(bytes(16) + shell.finish())[0]
                p = v["position"].astype(float) * 0.01
                self.assertLessEqual(p[:, 2].min(), 18.51)
                q = p[np.concatenate(idx).reshape(-1, 3)]
                outer = np.max(q[:, :, 1], axis=1) > track - side_limit
                self.assertTrue(np.any(~outer), "missing inner shield")
                # Closest point to the hub on every projected edge. Merely
                # checking the vertices misses a chord crossing the tyre.
                a = q[outer][:, :, [0, 2]] - [x, z]
                b = np.roll(a, -1, axis=1)
                cross = a[:, :, 0] * b[:, :, 1] - a[:, :, 1] * b[:, :, 0]
                self.assertFalse(np.any((cross > 0).all(1) | (cross < 0).all(1)))
                e = b - a
                t = np.clip(-(a * e).sum(2) / np.maximum(1e-12, (e * e).sum(2)), 0, 1)
                self.assertGreater(np.linalg.norm(a + e * t[:, :, None], axis=2).min(), limit)

    def test_station_errors_and_closed_rails(self):
        x = np.linspace(0.0, 10.0, 31)
        a = np.stack([x, x * 0.0, x * 0.2], axis=-1)
        rail = np.stack((a, a + [0.0, 2.0, 0.0]), axis=1)
        self.assertEqual(list(stations(rail)), [0, 30])
        rail[12, 1, 2] += 0.75
        self.assertIn(12, stations(rail))
        t = np.linspace(0.0, 2.0 * np.pi, 13)
        tube = np.stack((np.cos(t), np.sin(t), t * 0.0), axis=-1)[:, None] * 0.06
        self.assertGreaterEqual(len(stations(tube)), 5)
        h = np.array([[3.0, 4.0, 5.0], [3.0, 0.0, 5.0], [3.0, 4.0, 5.0]])
        fair = fair_envelope(h)
        self.assertTrue(np.all(fair >= h))
        self.assertGreater(fair[1, 1], 3.8)

    def test_fitted_parts(self):
        # Each door with an enamel return needs a second section which
        # must share the original door's paint and impact displacement.
        for car, sections in zip(MODELS, [9, 6, 10, 6, 9, 8], strict=True):
            with self.subTest(car=car):
                data = (RESOURCES / (car + ".phc")).read_bytes()
                v, triangles, draws = verify(data, car)
                self.assertGreater(v, 0)
                self.assertGreater(triangles, 0)
                self.assertEqual(draws, sections)
                for _, (_, enamel) in pieces(data)[1:3]:
                    self.assertEqual(bool(len(enamel)), car in ("Vespera", "Scythe", "Cinder", "Sable"))

    def test_competition_bodies_have_independent_geometry(self):
        # Check XYZ rather than colour, file length or the header model ID.
        def vertices(mesh, part):
            return mesh[part][0]["position"]

        for variant, shell in SHELLS.items():
            with self.subTest(variant=variant):
                body = pieces((RESOURCES / (variant + ".phc")).read_bytes())
                donor = pieces((RESOURCES / (shell + ".phc")).read_bytes())
                for part in [0, 1, 2, 3, -1]:
                    self.assertFalse(np.array_equal(vertices(body, part), vertices(donor, part)))
                # Both ends must change even in the simplified street mesh.
                for part in [0, -1]:
                    a, b = vertices(body, part), vertices(donor, part)
                    for sign in [1, -1]:
                        old = {p.tobytes() for p in b[sign * b[:, 0] > 17600]}
                        new = {p.tobytes() for p in a[sign * a[:, 0] > 17600]}
                        self.assertGreater(len(new - old), 500)
                lamps, guides = body[3]
                for train, sign in zip(guides, [1, -1], strict=True):
                    self.assertTrue(np.all(sign * lamps["position"][train, 0] > 13400))
                if variant == "Cinder":
                    # Stock hinge slots, new paint. The dorsal fin must never
                    # intrude into the swept air brake (all three blades).
                    self.assertTrue(np.array_equal(vertices(body, 4), vertices(donor, 4)))
                    xyz = vertices(body, 0).astype(float) * 0.01
                    fin = xyz[(abs(xyz[:, 1]) < 2.0) & (xyz[:, 0] < -100) & (xyz[:, 2] > 108)]
                    self.assertGreater(len(fin), 20)
                    self.assertGreater(fin[:, 0].min(), -180.0)
                elif variant == "Solano":
                    self.assertGreater(vertices(body, 0)[:, 2].max(), 13000)
                else:
                    self.assertEqual(len(body), 5, "fixed lamps should not carry a pop-up assembly")

    def test_full_club_panels_clear_swept_tyres(self):
        # The returns of a new inlet can intersect a turned wheel even
        # when its opening and the arch itself are well clear. Work on ALL
        # triangles of the installed panels at neutral suspension height.
        # Centres are in PalmVehicleData.inl. Half widths are in PalmWheels.cpp.
        hubs = {
            "Solano": [(121.541, 81.480, 36.375, 12.65), (-135.315, 83.175, 36.375, 14.35)],
            "Cinder": [(125.523, 82.574, 36.0, 13.2), (-138.331, 84.034, 36.0, 15.2)],
            "Sable": [(113.779, 76.397, 33.225, 12.6), (-135.602, 81.630, 33.225, 14.1)],
        }

        def distance(triangles, plane=False):
            # First project the hub onto each line segment. Endpoints
            # cover vertices. A projection inside a face takes precedence.
            a = triangles[:, :, [0, 2]] if plane else triangles
            b = np.roll(a, -1, axis=1)
            edge = b - a

            def dot(x, y):
                return np.einsum("...i,...i->...", x, y)

            t = np.clip(-dot(a, edge) / np.maximum(1e-14, dot(edge, edge)), 0, 1)
            nearest = a + t[:, :, None] * edge
            d = dot(nearest, nearest).min(1)
            if plane:
                sides = a[:, :, 0] * b[:, :, 1] - a[:, :, 1] * b[:, :, 0]
                d[(sides > 0).all(1) | (sides < 0).all(1)] = 0.0
            else:
                normal = np.cross(edge[:, 0], edge[:, 1])
                nn = dot(normal, normal)
                inside = (dot(np.cross(a, b), normal[:, None, :]) >= 0).all(1) & (nn > 1e-14)
                d[inside] = dot(normal[inside], a[inside, 0]) ** 2 / nn[inside]
            return np.sqrt(d)

        for name, wheels in hubs.items():
            kit = pieces((RESOURCES / (name + ".phc")).read_bytes())
            for lod in (0, -1):
                v, sections = kit[lod]
                tri = v["position"][np.concatenate(sections).reshape(-1, 3)].astype(float) * 0.01
                for x, y, radius, half in wheels:
                    for side in (-1, 1):
                        with self.subTest(name=name, lod=lod, axle=x, side=side):
                            q = tri - [x, y * side, radius]
                            sphere = np.hypot(radius, half)
                            bound = np.maximum(q.min(1), -q.max(1)).clip(min=0.0)
                            p = q[np.linalg.norm(bound, axis=1) <= sphere + 5.0]
                            self.assertGreater(len(p), 0)
                            if x > 0:
                                # All steering angles fit inside this sphere.
                                gap = distance(p) - sphere
                            else:
                                # A rear wheel tracks straight. Prove separation
                                # either across the axle or in the radial plane.
                                lateral = np.maximum(p[:, :, 1].min(1), -p[:, :, 1].max(1)) - half
                                gap = np.maximum(lateral, distance(p, True) - radius)
                            self.assertGreater(gap.min(), 0.1, "less than 1 mm between kit and tread")

    def test_fail_closed(self):
        car = MODELS[0]
        data = (RESOURCES / (car + ".phc")).read_bytes()
        with self.assertRaisesRegex(ValueError, "wrong model"):
            verify(data, MODELS[1])
        with self.assertRaisesRegex(ValueError, "checksum"):
            verify(data[:-1], car)
        with self.assertRaisesRegex(ValueError, "truncated"):
            verify(repaired(data[:-7]), car)
        with self.assertRaisesRegex(ValueError, "trailing"):
            verify(repaired(data + b"\x01"), car)
        bad = bytearray(data)
        struct.pack_into("<h", bad, 16, 6)
        with self.assertRaisesRegex(ValueError, "bad seam"):
            verify(repaired(bad), car)
        at = 16 + 2 * struct.unpack_from("<I", data, 12)[0]
        n = struct.unpack_from("<I", data, at)[0]
        bad = bytearray(data)
        struct.pack_into("<H", bad, at + 12 + n * 17, n)
        with self.assertRaisesRegex(ValueError, "vertex index"):
            verify(repaired(bad), car)
        bad = bytearray(data)
        struct.pack_into("<hhh", bad, at + 12 + 6, 0, 0, 0)
        with self.assertRaisesRegex(ValueError, "normal"):
            verify(repaired(bad), car)

    def test_first_hit_and_recess(self):
        # Overlapping surfaces: the outer skin, the glass behind it, and
        # the opposite flank, which must not win a query from this side.
        triangles = np.array([[[0, y, 0], [4, y, 0], [4, y, 4]] for y in (-91.0, -80.0, 88.0)])
        side = Surface(triangles, "left")
        self.assertEqual(side.at(2.0, 1.0), 91.0)
        self.assertEqual(side.at(2.0, 1.0, hi=85.0), 80.0)
        self.assertEqual(Surface(triangles, "right").at(2.0, 1.0), 88.0)
        with self.assertRaisesRegex(ValueError, "Off surface"):
            side.skin(np.array([[3.0, 1.0], [2.0, 3.0]]))


if __name__ == "__main__":
    unittest.main()
