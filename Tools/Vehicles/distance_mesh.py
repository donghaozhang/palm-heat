"""A second fixed-body mesh for distant street views.

Reduce each grid before its rails disappear into an index buffer. Never weld
parts, average across a finish, or decimate the doors, emitters or actuators.
Keep the original coordinates, pigment, normals and material of each sample.
"""

import struct
import zlib

import numpy as np

from bake import Part


def stations(q, tolerance=0.19):
    """Keep a section wherever a rail would move more than tolerance in cm.

    Use the worst rail across the entire patch. All columns thus join matching
    rows, including the hidden returns of a panel. A loop always has at least
    four sectors, even for a tube narrower than a pixel in the distant view.
    """
    n = len(q)
    if n <= 2:
        return np.arange(n)
    loop = np.max(np.abs(q[0] - q[-1])) < 0.001
    seed = np.rint(np.linspace(0, n - 1, min(n, 5) if loop else 2)).astype(int)
    keep = np.zeros(n, dtype=bool)
    keep[seed] = True
    pending = list(zip(seed, seed[1:]))
    while pending:
        a, b = pending.pop()
        if b <= a + 1:
            continue
        line = q[b] - q[a]
        delta = q[a + 1 : b] - q[a]
        along = (delta * line).sum(-1) / np.maximum(1.0e-12, (line * line).sum(-1))
        diff = delta - np.clip(along, 0.0, 1.0)[..., None] * line
        error = (diff * diff).sum(-1).max(1)
        k = int(np.argmax(error))
        if error[k] > tolerance**2:
            mid = a + 1 + k
            keep[mid] = True
            pending.extend(((a, mid), (mid, b)))
    return np.flatnonzero(keep)


class Body(Part):
    def __init__(self):
        super().__init__()
        self.far = Part()

    def grid(self, points, paint, out, slot=0, normals=None):
        before = self.cursor
        super().grid(points, paint, out, slot, normals)
        if before == self.cursor:
            return
        xyz = np.asarray(points, float)
        height, width = xyz.shape[:2]
        rows = stations(xyz)
        cols = stations(xyz.swapaxes(0, 1))
        v = self.vertices[-1].reshape(height, width, -1)[np.ix_(rows, cols)]
        n = v[..., 3:6]
        self.far.grid(v[..., :3], v[..., 6:], n, slot, n)

    def append_to(self, encoded):
        """PHK3 contains the same near batches as before, then a street body."""
        magic, index = struct.unpack_from("<4sI", encoded)
        if magic not in (b"PHK1", b"PHK2"):
            raise ValueError("expected a single near model")
        payload = encoded[12:] + self.far.finish()
        return struct.pack("<4sII", b"PHK3", index, zlib.crc32(payload)) + payload
