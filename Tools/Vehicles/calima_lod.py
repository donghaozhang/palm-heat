"""Build three mesh distances with meshoptimizer 0.25. No native module is used at runtime."""
import ctypes as ct
from pathlib import Path
import numpy as np


class Levels:
    def __init__(self, library):
        self.lib = ct.CDLL(str(Path(library).resolve()))
        self.reduce = self.lib.meshopt_simplifyWithAttributes
        ptr, size, f32 = ct.c_void_p, ct.c_size_t, ct.c_float
        self.reduce.argtypes = [ptr, ptr, size, ptr, size, size, ptr, size, ptr, size,
                                ptr, size, f32, ct.c_uint, ct.POINTER(f32)]
        self.reduce.restype = size

    def index(self, points, index, ratio, textured, lock):
        src = np.ascontiguousarray(index, dtype='<u4').ravel()
        if len(src) <= 108 or ratio == 1.:
            return src
        dst = np.empty_like(src)
        xyz = np.ascontiguousarray(points[:, :3], dtype='<f4')
        weights = np.array([.18, .18, .18, .025, .025] if textured else [.18]*3, dtype='<f4')
        terms = np.ascontiguousarray(np.column_stack((points[:, 3:6], points[:, 10:12]))[:, :len(weights)], dtype='<f4')
        err = ct.c_float(0.)
        goal = max(72, int(len(src)*ratio/3)*3)
        count = self.reduce(dst.ctypes.data, src.ctypes.data, len(src), xyz.ctypes.data,
                            len(xyz), 12, terms.ctypes.data, terms.strides[0], weights.ctypes.data,
                            len(weights), lock.ctypes.data if lock is not None else None, goal, .55 if ratio < .1 else .17, 32, ct.byref(err))
        if not 0 < count <= len(src) or count % 3 != 0 or int(dst[:count].max()) >= len(xyz):
            raise ValueError('Broken simplification')
        return dst[:count].copy()

    def build(self, points, indices, textured, piece=-1, material=-1):
        body = piece == 0
        # A reduced sidewall can bridge clear across the centre, fouling the
        # hub. Preserve the complete annuli and all tread contact points.
        if material in (18, 19):
            src = np.ascontiguousarray(indices, dtype='<u4').ravel()
            return (src, src, src)
        far = .049
        if piece in (1, 2) and material == 0:
            far = .235
        if body:
            if material == 28:
                far = .19
            elif material == 10:
                far = .024
        if material in (16, 20, 21):
            far = .018
        lock = None
        if body and material in (0, 2, 3, 11):
            # Wheel-well edges must survive simplification. A cheap chord through
            # an arch would pass through the tyre when a distant car brakes.
            x, y, z = points[:, 0]*-1., abs(points[:, 1]), points[:, 2]
            dx = np.minimum(abs(x-132.86), abs(x+165.5))
            r = np.hypot(dx, z-44.)
            mask = (y > 52) & (r < 58.) & (r > 34.)
            if material == 0:
                mask |= (y > 49) & (r < 70)
            if material == 2:
                mask = (y > 52) & (np.hypot(dx, z-48.) < 48.) & (z > 31)
            if material == 11:
                mask = (y > 98) & (np.hypot(dx, z-48.) < 49.8) & (z > 65)
                # Keep two short vertical supports under the front door jamb.
                mask |= (y > 98) & (x > 65) & (x < 85) & ((abs(z - 45) < 3) | (abs(z - 71) < 2))
            lock = np.ascontiguousarray(mask, dtype=np.uint8)
        return tuple(self.index(points, indices, ratio, textured, lock) for ratio in (1., .235, far))
