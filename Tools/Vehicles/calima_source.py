"""Read the one audited Car Concept GLB. Geometry and texture license is CC BY 4.0.
See docs/calima.zh.md for attribution, the original file and the conversions.
This is not a general glTF reader. Only selected, unbranded channels are loaded.
"""
import hashlib
import json
import struct
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image


DIGEST = 'c272098089d78c5cd9fd9f24ff50ee8acf8d932c55f2d55fc10adb6c8998966b'
CREDIT = ('Car Concept by Eric Chadwick, (c) 2024 Darmstadt Graphics Group GmbH. '
          'CC BY 4.0 https://creativecommons.org/licenses/by/4.0/ '
          'https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/CarConcept '
          'Calima conversion for Palm Heat: marks removed, shell, livery, interior, rig, lamps, LODs modified.')
AXLES = (80, 85, 90, 95)
# glTF left door points to +X. Our driver looks along +X with +Y on the right.
TO_CAR = np.array([[0, 0, 1, 0], [-1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 0, 1.]])
SCALE = np.array([1.066, .945, 1.066])
ORIGIN = np.array([23.846, 0., -.0241])
DOORS = (65, 50)
# Clockwise rotations in the map's XY plane, not mathematical Y-up Euler angles.
def turn(theta):
    s, c = np.sin(np.radians(theta)), np.cos(np.radians(theta))
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1.]])


def unit(a):
    norm = np.linalg.norm(a, axis=1)[:, None]
    if np.any(norm < 1.e-7):
        raise ValueError('Degenerate tangent frame')
    return a / norm


def coach(p):
    """Retain round wheels. Ease the canopy up above the beltline for head clearance."""
    xyz = (p-ORIGIN)*SCALE
    u = np.clip((p[:, 2]-77.)/35., 0., 1.)
    xyz[:, 2] += 13.5*u*u*(3.-2.*u)
    derivative = np.tile(SCALE, (len(p), 1))
    derivative[:, 2] += (81./35.)*u*(1.-u)
    return xyz, derivative


def fairing(xyz):
    """Make vertical clearance inside the two wheel wells. All dimensions are cm."""
    x,y,z = xyz.T

    def ramp(u):
        t = np.clip(u, 0., 1.)
        return t*t*(3.-2.*t)

    strength = 0.
    for axle, high in [(132.86, 6.4), (-165.50, 5.0)]:
        strength += high*ramp((88.-abs(x-axle))/54.)
    return strength*ramp((abs(y)-32.)/35.)*ramp((z-9.)/42.)*ramp((133.-z)/36.)


def arch(xyz, n, t):
    # For f(p) = p + Z*h(p), transform the normal by the inverse transpose
    # and the tangent by the Jacobian. The determinant is 1+dh/dz.
    grad = np.stack([(fairing(xyz+d)-fairing(xyz-d))/.02 for d in np.eye(3)*.01], axis=1)
    det = 1.+grad[:, 2]
    if np.any(det < .42):
        raise ValueError('Overlapping arch surface')
    n = unit(n - grad * (n[:, 2]/det)[:, None])
    t[:, 2] += (t*grad).sum(axis=1)
    t = unit(t - n*(t*n).sum(axis=1, keepdims=True))
    xyz[:, 2] += fairing(xyz)
    return xyz, n, t

def part(i):
    if 50 <= i < 80:
        return 1 if i >= 65 else 2
    if 80 <= i < 100:
        k = (i-80)//5
        return (8 if i in (82, 87, 92, 97) else 3)+k
    if 22 <= i <= 27:
        return 7
    return 0


class Concept:
    def __init__(self, src):
        d = Path(src).read_bytes()
        if hashlib.sha256(d).hexdigest() != DIGEST:
            raise ValueError('Expected the exact credited CarConcept.glb')
        size = struct.unpack_from('<I', d, 12)[0]
        self.scene = json.loads(d[20:20+size])
        self.data = d[size+28:]
        self.nodes = self.scene['nodes']
        self.matrices = {}

        def walk(i, parent):
            n = self.nodes[i]
            if 'matrix' in n:
                local = np.reshape(n['matrix'], (4, 4)).T
            else:
                # Both hinges are exported with identity as the negated unit quaternion.
                if n.get('rotation', [0, 0, 0, -1]) != [0, 0, 0, -1]:
                    raise ValueError('Unexpected node rotation')
                local = np.diag([*n.get('scale', [1]*3), 1.])
                local[:3, 3] = n.get('translation', [0]*3)
            t = self.matrices[i] = parent @ local
            for j in n.get('children', []):
                walk(j, t)
        walk(0, TO_CAR)
        centers = [self.matrices[i][:3, 3]*100. for i in (*DOORS, *AXLES)]
        self.centers = np.array(centers)
        self.origins = np.zeros((12, 3))
        self.origins[1:7] = coach(self.centers)[0]
        self.origins[1:3, 2] += fairing(self.origins[1:3])
        self.origins[7] = coach(np.array([[95.85, -.04, 63.37]]))[0][0]
        self.origins[8:] = self.origins[3:7]
        self.occlusion = self.texture(2)[:, :, 0]/255.

    def texture(self, i):
        # No trademark plate, wheel sidewall print, or embossed logo detail.
        # Select by image buffer, not by material or sampler index.
        if i not in (0, 1, 2, 4, 5, 6, 7, 8, 9, 12):
            raise ValueError('Unapproved channel')
        idx = self.scene['images'][i]['bufferView']
        v = self.scene['bufferViews'][idx]
        p = v.get('byteOffset', 0)
        with Image.open(BytesIO(self.data[p:p+v['byteLength']])) as img:
            return np.asarray(img.convert('RGB'))

    def array(self, index):
        a = self.scene['accessors'][index]
        b = self.scene['bufferViews'][a['bufferView']]
        dtype = np.dtype({5121:'u1', 5123:'<u2', 5125:'<u4', 5126:'<f4'}[a['componentType']])
        n = {'SCALAR':1, 'VEC2':2, 'VEC3':3, 'VEC4':4}[a['type']]
        return np.ndarray((a['count'], n), dtype=dtype, buffer=self.data,
                          offset=b.get('byteOffset', 0)+a.get('byteOffset', 0),
                          strides=(b.get('byteStride', n*dtype.itemsize), dtype.itemsize))

    def shade(self, uv):
        h, w = self.occlusion.shape
        xy = np.clip(uv*[w, h]-.5, 0, [w-1.001, h-1.001])
        x, y = xy.astype(int).T
        dx, dy = (xy-np.floor(xy)).T
        m = self.occlusion
        return (1.-dy)*(m[y, x]*(1.-dx)+m[y, x+1]*dx)+dy*(m[y+1, x]*(1.-dx)+m[y+1, x+1]*dx)

    def primitives(self):
        for i, n in enumerate(self.nodes):
            if 'mesh' not in n or i == 23:  # omit the badge on the steering wheel
                continue
            t = self.matrices[i]
            k = part(i)
            rot = np.eye(3)
            if 80 <= i < 90:
                # Strip the posed front steering angle but preserve the hub's original roll.
                rot = turn(-30.)
            for surface in self.scene['meshes'][n['mesh']]['primitives']:
                idx = self.array(surface['indices']).reshape(-1, 3).astype('<u4')
                attr = {key: self.array(j) for key, j in surface['attributes'].items()}
                p = (attr['POSITION'] @ t[:3, :3].T + t[:3, 3])*100.
                normal = attr['NORMAL'] @ np.linalg.inv(t[:3, :3])
                if 80 <= i < 90:
                    hub = self.centers[2+(i-80)//5]
                    p = (p-hub) @ rot.T + hub
                    normal = normal @ rot.T
                xyz, changes = coach(p)
                normal = unit(normal/changes)
                sign = np.ones(len(p))
                if 'TANGENT' in attr:
                    tau = attr['TANGENT']
                    tan = tau[:, :3] @ t[:3, :3].T @ rot.T * changes
                    tan = unit(tan - (normal*tan).sum(1, keepdims=True)*normal)
                    sign = -tau[:, 3]
                else:
                    tan = unit(np.cross(np.where((abs(normal[:, 2]) < .9)[:, None],
                                                 [0, 0, 1.], [0, 1., 0]), normal))
                if k < 3:
                    xyz, normal, tan = arch(xyz, normal, tan)
                uv = attr.get('TEXCOORD_0', np.zeros((len(p), 2)))
                shade = self.shade(attr['TEXCOORD_1']) if 'TEXCOORD_1' in attr else np.ones(len(p))
                yield i, k, surface['material'], xyz-self.origins[k], normal, tan, sign, uv, shade, idx
