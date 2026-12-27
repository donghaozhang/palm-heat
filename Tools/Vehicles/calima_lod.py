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

    def index(self, points, index, ratio, textured):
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
                            len(weights), None, goal, .55 if ratio < .1 else .17, 32, ct.byref(err))
        if not 0 < count <= len(src) or count % 3 != 0 or int(dst[:count].max()) >= len(xyz):
            raise ValueError('Broken simplification')
        return dst[:count].copy()

    def build(self, points, indices, textured):
        return tuple(self.index(points, indices, ratio, textured) for ratio in (1., .235, .049))
