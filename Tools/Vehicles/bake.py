"""Form independent coachwork parts on a vehicle in car coordinates.

One unit is one cm. The fitted shell supplies mounting clearances only. It
is never included in the output. The common batches are body hardware,
each hinged door and a pair of additive lamp sections. A fifth batch is
optional for moving hardware. Bake with Python + NumPy.
"""

import struct
import zlib

import numpy as np

# All hardware colours are linear reflectance, followed by roughness and metallic.
SEAL = (0.007, 0.009, 0.012, 0.58, 0.03)
DEEP = (0.0025, 0.003, 0.004, 0.82, 0.0)
CARBON = (0.017, 0.022, 0.029, 0.30, 0.43)
SATIN = (0.038, 0.046, 0.055, 0.36, 0.72)
EDGE = (0.153, 0.172, 0.197, 0.28, 0.82)
ALLOY = (0.38, 0.412, 0.436, 0.26, 0.89)
CHROME = (0.68, 0.71, 0.745, 0.13, 0.98)
MIRROR = (0.49, 0.56, 0.63, 0.072, 0.92)
BOWL = (0.034, 0.058, 0.093, 0.15, 0.52)
RED = (0.36, 0.003, 0.005, 0.21, 0.11)
BLOOD = (0.083, 0.0015, 0.004, 0.235, 0.16)
IVORY = (0.90, 0.88, 0.79, 0.18, 0.25)
AMBER = (0.78, 0.17, 0.012, 0.21, 0.17)
# UVs for the two lamp filaments pick a point in the soft spot material.
LIGHT = (1.0, 1.0, 1.0, 0.54, 0.5)
TAIL = (1.0, 1.0, 1.0, 0.68, 0.5)


def unit(x):
    return x / np.maximum(np.linalg.norm(x, axis=-1, keepdims=True), 1.0e-9)


def span(n):
    return np.linspace(0.0, 1.0, n + 1)


def mix(a, b, t):
    return a + (b - a) * t


def smooth(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def vec(*a):
    return np.stack(np.broadcast_arrays(*a), axis=-1)


def signed_pow(a, power):
    return np.sign(a) * abs(a) ** power


def oval(n=32, power=1.0, sweep=0.0):
    phase = span(n) * (2 * np.pi)
    return vec(signed_pow(np.cos(phase), power), signed_pow(np.sin(phase), power) + sweep * np.cos(phase))


def curve(knots, samples=5, closed=False):
    """Interpolating spline with a common tangent through each station."""
    p = np.array(knots, float)
    if closed:
        p = np.vstack([p[-1], p, p[0], p[1]])
    else:
        p = np.vstack([p[0], p, p[-1]])
    a, b, c, d = (p[i : len(p) - 3 + i, None] for i in range(4))
    t = np.arange(samples)[None, :, None] / samples
    q = b + 0.5 * t * ((c - a) + t * ((2 * a - 5 * b + 4 * c - d) + t * (3 * (b - c) + d - a)))
    return np.vstack([q.reshape(-1, p.shape[-1]), p[-2]])


def sample_path(knots, pitch=2.0, closed=False):
    p = curve(knots, 8, closed)
    dist = np.r_[0.0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=-1))]
    u = span(max(3, int(np.ceil(dist[-1] / pitch)))) * dist[-1]
    return np.stack([np.interp(u, dist, col) for col in p.T], axis=-1)


def arc_basis(direction):
    n = unit(np.asarray(direction, float))
    u = unit(np.cross(np.array([0.0, 0.0, 1.0]) if abs(n[2]) < 0.98 else np.array([0.0, 1.0, 0.0]), n))
    return u, np.cross(n, u), n


class Surface:
    """Barycentric first-hit queries. A small tile index keeps fitting offline."""

    AXES = {
        "left": (0, 2, 1, -1),
        "right": (0, 2, 1, 1),
        "nose": (1, 2, 0, 1),
        "rear": (1, 2, 0, -1),
        "top": (0, 1, 2, 1),
    }

    def __init__(self, triangles, name):
        self.i, self.j, self.k, self.sign = self.AXES[name]
        self.normal = np.eye(3)[self.k] * self.sign
        p = triangles[:, :, [self.i, self.j, self.k]] * [1.0, 1.0, self.sign]
        # Only the half facing the query. The interior cannot be a fitting.
        p = p[p[:, :, 2].max(1) > 0.0]
        a, b, c = p[:, 0], p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]
        det = b[:, 0] * c[:, 1] - b[:, 1] * c[:, 0]
        keep = np.abs(det) > 1.0e-6
        self.a, self.b, self.c, self.det = (v[keep] for v in (a, b, c, det))
        self.grid = {}
        low = np.floor(p[keep, :, :2].min(1) / 8).astype(int)
        high = np.floor(p[keep, :, :2].max(1) / 8).astype(int)
        size = high - low + 1
        n = size[:, 0] * size[:, 1]
        ix = np.repeat(np.arange(len(low)), n)
        offset = np.arange(len(ix)) - np.repeat(np.cumsum(n) - n, n)
        key = low[ix, 0] + offset % size[ix, 0] + 512 * (low[ix, 1] + offset // size[ix, 0])
        order = np.argsort(key)
        bins, at = np.unique(key[order], return_index=True)
        self.grid = dict(zip(bins, np.split(ix[order], at[1:])))

    def at(self, u, v, lo=0.0, hi=300.0):
        u, v = np.broadcast_arrays(u, v)
        q = vec(u, v).reshape(-1, 2)
        x, y = np.floor(q.T / 8).astype(int)
        key = x + 512 * y
        depth = np.full(len(x), -1.0e3)
        for tile in np.unique(key):
            if tile not in self.grid:
                continue
            ids = self.grid[tile]
            pts = np.flatnonzero(key == tile)
            a, b, c, d = self.a[ids], self.b[ids], self.c[ids], self.det[ids]
            dx, dy = (q[pts, None] - a[:, :2]).transpose(2, 0, 1)
            alpha = (dx * c[:, 1] - dy * c[:, 0]) / d
            beta = (dy * b[:, 0] - dx * b[:, 1]) / d
            z = a[:, 2] + alpha * b[:, 2] + beta * c[:, 2]
            good = (
                (alpha >= -1.0e-5) & (beta >= -1.0e-5) & (alpha + beta <= 1.00001) & (z >= lo) & (z <= hi)
            )
            depth[pts] = np.where(good, z, -1.0e3).max(axis=1)
        return depth.reshape(u.shape)

    def xyz(self, u, v, height):
        a = [0.0, 0.0, 0.0]
        a[self.i], a[self.j], a[self.k] = u, v, height * self.sign
        return vec(*a)

    def skin(self, uv, lift=0.25, low=0.0, high=300.0):
        u, v = np.moveaxis(uv, -1, 0)
        h = self.at(u, v)
        if h.min() < low or h.max() > high:
            raise ValueError(
                f"Off surface: {uv.reshape(-1, 2)[h.argmin()]} at {h.min():.1f}..{h.max():.1f}"
            )
        return self.xyz(u, v, h + lift)


def derivative(pts, axis, cyclic=False):
    if not cyclic:
        return np.gradient(pts, axis=axis)
    v = np.moveaxis(pts, axis, 0)
    q = np.roll(v[:-1], -1, axis=0) - np.roll(v[:-1], 1, axis=0)
    return np.moveaxis(np.concatenate([q, q[:1]]), 0, axis)


class Part:
    """A batch of indexed bevels, lofts and insets. No coincident back faces."""

    def __init__(self):
        self.vertices = []
        self.indices = [[], []]
        self.cursor = 0

    def grid(self, points, paint, out, slot=0, normals=None):
        pts = np.asarray(points, float)
        rows, cols = pts.shape[:2]
        assert pts.shape == (rows, cols, 3) and min(rows, cols) > 1
        j = np.arange(rows * cols).reshape(rows, cols)[:-1, :-1].reshape(-1, 1, 1)
        faces = (j + np.array([[[0, cols, 1], [1, cols, cols + 1]]])).reshape(-1, 3)
        xyz = pts.reshape(-1, 3)
        points3 = xyz[faces]
        face = np.cross(points3[:, 2] - points3[:, 0], points3[:, 1] - points3[:, 0])
        valid = np.linalg.norm(face, axis=1) > 0.00028
        if not valid.any():
            return
        face, faces = face[valid], faces[valid]
        # Choose winding using the desired exterior, including both reflected sides.
        ref = np.broadcast_to(out, pts.shape)
        if normals is None:
            tangent = derivative(pts, 1, np.max(abs(pts[:, 0] - pts[:, -1])) < 0.0001)
            normals = unit(np.cross(derivative(pts, 0), tangent))
            normal_sign = np.sign((normals * ref).sum())
            normals *= normal_sign or 1.0
            zero = np.linalg.norm(normals, axis=-1) < 0.1
            if zero.any():
                normals[zero] = unit(ref[zero])
        norm = unit(np.broadcast_to(normals, pts.shape)).reshape(-1, 3)
        assert np.all(np.isfinite(pts)) and np.min(np.linalg.norm(norm, axis=1)) > 0.99
        flip = np.sum(face * norm[faces].sum(1), axis=1) < 0.0
        faces[flip] = faces[flip, ::-1]
        self.indices[slot].append(faces + self.cursor)
        cols5 = np.broadcast_to(paint, (*pts.shape[:2], 5)).reshape(-1, 5)
        self.vertices.append(np.column_stack([xyz, norm, cols5]))
        self.cursor += len(xyz)

    def tube(self, path, radius, ink, n=8, up=(0.0, 0.0, 1.0), slot=0):
        line = np.asarray(path, float)
        axis = unit(derivative(line, 0, np.linalg.norm(line[-1] - line[0]) < 1.0e-5))
        u = unit(np.cross(up, axis))
        assert np.linalg.norm(u, axis=-1).min() > 0.9
        v = np.cross(axis, u)
        cs = oval(n)
        normals = cs[None, :, 0, None] * u[:, None] + cs[None, :, 1, None] * v[:, None]
        self.grid(
            line[:, None] + np.asarray(radius)[..., None, None] * normals, ink, normals, slot, normals
        )

    def cap(self, ring, ink, out, slot=0, center=None):
        middle = np.mean(ring[:-1], axis=0) if center is None else center
        self.grid([np.broadcast_to(middle, ring.shape), ring], ink, out, slot, unit(np.asarray(out, float)))

    def turned(self, origin, axis, profile, ink, n=24, ratio=1.0, power=1.0, slot=0):
        """Lathe in a local frame. Each station is (axial distance, radius).
        Walk from the buried outside edge towards the centre of the bore.
        """
        u, v, w = arc_basis(axis)
        xy = oval(n, power)
        direction = xy[:, 0, None] * u + ratio * xy[:, 1, None] * v
        s = np.array(profile, float)
        rings = np.array(origin) + s[:, 0, None, None] * w + s[:, 1, None, None] * direction
        delta = np.gradient(s, axis=0)
        out = delta[:, 0, None, None] * direction - delta[:, 1, None, None] * w
        self.grid(rings, ink, out, slot)

    def finish(self):
        verts = np.vstack(self.vertices)
        # 0.01 cm positions, signed normal, perceptual colour, roughness and metallic.
        if np.max(abs(verts[:, :3])) >= 300.0 or not np.all(np.isfinite(verts)):
            raise ValueError("invalid detail coordinates")
        p = np.rint(verts[:, :3] * 100).astype("<i2")
        n = np.rint(verts[:, 3:6] * 32767).astype("<i2")
        c = np.clip(verts[:, 6:], 0.0, 1.0)
        c[:, :3] = np.sqrt(c[:, :3])
        c = np.rint(c * 255).astype("u1")
        v = np.column_stack([p.view("u1").reshape(-1, 6), n.view("u1").reshape(-1, 6), c])
        # Join closed rings only when every packed attribute is identical.
        # Keep material sections independent, preserve triangle order and
        # assign indices in source order for locality. Test the 16-bit limit
        # before narrowing any index, after removing unused and repeated rows.
        keys = np.ascontiguousarray(v).view("V17").ravel()
        rows, arrays, total = [], [], 0
        for batch in self.indices:
            if not batch:
                arrays.append(np.empty((0, 3), "<u2"))
                continue
            idx = np.vstack(batch)
            if (idx < 0).any() or (idx >= len(p)).any():
                raise ValueError("detail triangle outside batch")
            a, b, c2 = np.moveaxis(p[idx].astype("f8"), 1, 0)
            valid = np.linalg.norm(np.cross(b - a, c2 - a), axis=-1) > 2.0
            used, corners = np.unique(idx[valid].ravel(), return_inverse=True)
            _, first, groups = np.unique(keys[used], return_index=True, return_inverse=True)
            order = np.argsort(first)
            end = total + len(order)
            if end > 65535:
                raise ValueError("split detail batch, more than 65535 vertices")
            remap = np.empty(len(order), "<u2")
            remap[order] = np.arange(total, end)
            arrays.append(remap[groups[corners]].reshape(-1, 3))
            rows.append(v[used[first[order]]])
            total = end
        return (
            struct.pack("<III", total, *(x.size for x in arrays))
            + b"".join(r.tobytes() for r in rows)
            + b"".join(a.tobytes() for a in arrays)
        )


class Car:
    def __init__(self, vertices, indices):
        triangles = vertices[indices].astype(float)
        self.views = {k: Surface(triangles, k) for k in Surface.AXES}
        self.body, self.left, self.right, self.lamps = (Part() for _ in range(4))
        self.moving = Part()
        self.seams = []

    def line(self, plane, knots, closed=False, pitch=2.6):
        # 0 flank (both), 1/2 one side, 3 half bonnet, 4/5 nose and rear.
        points = sample_path(knots, pitch, closed)
        self.seams.extend([plane, len(points), *np.rint(points.ravel() * 10).astype(int)])

    def encode(self, kind):
        data = struct.pack("<I", len(self.seams)) + np.array(self.seams, dtype="<i2").tobytes()
        data += b"".join(part.finish() for part in (self.body, self.left, self.right, self.lamps))
        if self.moving.cursor:
            data += self.moving.finish()
        magic = b"PHK2" if self.moving.cursor else b"PHK1"
        return struct.pack("<4sII", magic, kind, zlib.crc32(data)) + data
