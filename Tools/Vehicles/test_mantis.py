"""Geometry and loader invariants for the paired practice tank."""

import struct
import unittest
import zlib

import numpy as np

from mantis import ASSET, bake, unpack, verify
from mantis_break import tooth


class Fracture(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.buf = ASSET.read_bytes()
        cls.chunks = unpack(cls.buf)
        cls.xyz = [v["position"].astype(float)/50. for v, _ in cls.chunks]

    def test_rebuild(self):
        # Compare shape independently of sub-LSB differences when a
        # different BLAS computes the offline visibility map.
        new = bake()
        verify(new)
        for (v, t), (v0, t0) in zip(unpack(new), self.chunks):
            np.testing.assert_array_equal(v["position"], v0["position"])
            np.testing.assert_array_equal(t, t0)
            self.assertLess(np.mean(np.abs(v["surface"].astype(float)-v0["surface"])), .08)

    def test_matching_contours(self):
        for i, minimum in ((1,470), (20,110)):
            p, q = (set(map(tuple, self.xyz[j])) for j in (i,i+1))
            same = np.array(sorted(p & q))
            self.assertGreater(len(same), minimum)
            for side in (-1, 1):
                skirt = same[(same[:,1]*side>165.) & (same[:,2]>79.) & (same[:,2]<129.)]
                self.assertGreaterEqual(len(skirt), 3)
                self.assertGreater(np.ptp(skirt[:, 0]), 5.)
                self.assertGreater(len(same[same[:,1]*side>120.]), 9)
            self.assertGreater(len(same[(same[:, 2]>226.) & (abs(same[:,1])<90.)]), 10)
            # Every shared sample lies on the same irregular saw profile,
            # within the endpoint/coordinate quantization error.
            err = abs(tooth(same[:,1],same[:,2])-same[:,0])
            self.assertGreater(np.mean(err<.10), .91)

    def test_separation(self):
        verify(self.buf)
        # Broadside, reverse side, nose and tail transfers.
        for a, b in [(19.,24.), (0.,43.), (43.,0.)]:
            for left, right in [(1,2), (3,4), (5,6), (20,21), (22,23)]:
                clearance = self.xyz[right][:,0].min()+b - self.xyz[left][:,0].max()+a
                self.assertGreater(clearance,10.)
        self.assertLess(self.xyz[1][:,0].min(), -300.)
        self.assertGreater(self.xyz[2][:,0].max(), 530.)

    def test_shoes_and_steps(self):
        p = self.xyz[0]
        for i in range(4):
            h = p[abs(p[:,2]+13.*i)<.01]
            self.assertAlmostEqual(h[:,0].max(), 377.+16.*i)
            self.assertAlmostEqual(h[:,1].max(), 242.+16.*i)
        for i in (3,4):
            for side in (-1,1):
                feet = self.xyz[i]
                touch = feet[(feet[:,1]*side>100.) & (abs(feet[:,2])<.3)]
                self.assertGreater(np.ptp(touch[:,0]), 185.)
                self.assertGreater(np.ptp(touch[:,1]), 33.)

    def test_bands_and_interior(self):
        edges = [0.,69.,100.,135.,160.,199.,231.]
        for side in range(2):
            self.assertGreater(len(self.chunks[5+side][1]), 12500)
            for j in range(6):
                p = self.xyz[8+2*j+side]
                self.assertLess(np.max(abs(p[:,0])), 40.)
                self.assertGreater(np.ptp(p[:,1]), 175.)
                self.assertLess(p[:,2].max(), edges[j+1]+6.)
                self.assertGreater(p[:,2].min(), edges[j]-7.)
                self.assertGreater(np.ptp(p[:,2]), .68*(edges[j+1]-edges[j]))

    def test_budget(self):
        n = [len(t) for _, t in self.chunks]
        self.assertLess(sum(n[:5]), 108000)
        self.assertLess(n[0]+sum(n[-4:]), sum(n[:5])*.36)
        self.assertLess(sum(n[:20]), 178000)
        self.assertLess(len(self.buf), 6500000)

    def test_reject_damage(self):
        with self.assertRaises(ValueError):
            verify(self.buf[:51])
        for offset, data in [(0,b"PHR0"), (4,struct.pack("<I",23)), (12,b"\0"*4),
                             (20,b"\1"*4), (24,b"\xff\x7f"), (30,b"\0"*6),
                             (24+17*len(self.xyz[0]),b"\xff\xff"), (len(self.buf),b"!")]:
            bad = bytearray(self.buf)
            bad[offset:offset+len(data)] = data
            struct.pack_into("<I",bad,8,zlib.crc32(bad[12:]))
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                verify(bad)


if __name__=="__main__":
    unittest.main()
