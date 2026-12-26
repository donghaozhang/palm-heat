"""Regression checks for the three packaged fittings. No Unreal installation required."""

from pathlib import Path
import struct
import unittest
import zlib

import numpy as np

from bake import Surface
from coach import LAYOUT, MODELS, verify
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
            old[:4] = b"PHK1" if car == "Meteora" else b"PHK2"
            self.assertEqual(verify(repaired(old), car), verify(data, car))
            old[:4] = b"PHK3"
            with self.assertRaisesRegex(ValueError, "missing street"):
                verify(repaired(old), car)

    def test_travel_of_lids_and_brake(self):
        # A pitch in the model's reversed assembly frame. Neither movement
        # changes the transverse position or stretches a painted surface.
        for car, origin, angle in (
            ("Vespera", [153.0, 0.0, 65.36], 19.7),
            ("Scythe", [-215.0, 0.0, 105.7], 32.0),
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
        # Body, both hinged doors and the two guides, plus enamel or moving panel.
        for car, sections in zip(MODELS, [7, 6, 8]):
            with self.subTest(car=car):
                data = (RESOURCES / (car + ".phc")).read_bytes()
                v, triangles, draws = verify(data, car)
                self.assertGreater(v, 0)
                self.assertGreater(triangles, 0)
                self.assertEqual(draws, sections)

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
