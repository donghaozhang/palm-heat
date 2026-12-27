"""Build the compact mesh stream used exclusively by the Calima vehicle.
Requires Python 3.11+, NumPy, Pillow, the named source and a local meshoptimizer library.
Usage and attribution are in docs/calima.zh.md.
"""
import argparse
import collections
import hashlib
import struct
import zlib
from pathlib import Path

import numpy as np

import calima_finish as finish
from calima_lod import Levels
from calima_source import Concept, CREDIT


def stream(car, levels):
    pieces = [collections.defaultdict(list) for _ in car.origins]
    for i, k, m, p, n, t, hand, uv, shade, tri in car.primitives():
        # Drop zero area and degenerate faces from coincident seams.
        a, b, c = tri.T
        keep = np.linalg.norm(np.cross(p[b]-p[a], p[c]-p[a]), axis=1) > 1.e-7
        u = finish.coords(m, uv, shade, p+car.origins[k])
        # Palm's wheel, door and body components all start with yaw 180 degrees.
        reverse = np.array([-1., -1., 1.])
        vt = np.column_stack((p*reverse, n*reverse, t*reverse, hand, u)).astype('<f4')
        if not np.isfinite(vt).all() or np.abs(vt).max() > 500:
            raise ValueError('Out of range streams')
        pieces[k][m].append((vt, tri[keep]))
    body = bytearray(CREDIT.encode('ascii').ljust(384, b'\0'))
    if len(body) != 384:
        raise ValueError('Credit does not fit')
    maps = list(finish.maps(car))
    body.extend(struct.pack('<III', len(maps), len(finish.FINISHES), len(pieces)))
    for i, x in maps:
        h, w, _ = x.shape
        body.extend(struct.pack('<III', i, w, h))
        body.extend(x.tobytes())
    for m in sorted(finish.FINISHES):
        colour, normal, data = finish.material(m)
        body.extend(struct.pack('<III8f', m, colour, normal, *data))
    totals = np.zeros(3, dtype=int)
    for k, materials in enumerate(pieces):
        body.extend(struct.pack('<3fI', *car.origins[k], len(materials)))
        for m, fragments in sorted(materials.items()):
            indices = []
            vertices = []
            used = 0
            for v, ind in fragments:
                vertices.append(v)
                indices.append(ind+used)
                used += len(v)
            vt = np.concatenate(vertices).astype('<f4')
            idx = np.concatenate(indices).astype('<u4')
            lods = levels.build(vt, idx, m in finish.TEXTURED, k, m)
            counts = np.array([len(a) for a in lods])
            totals += counts//3
            if len(vt) > 65535 or counts.min() == 0 or counts.max() != counts[0]:
                raise ValueError((k, m, len(vt), counts))
            body.extend(struct.pack('<II3I', m, len(vt), *counts))
            body.extend(vt.tobytes())
            for lvl in lods:
                body.extend(lvl.astype('<u2').tobytes())
    print('triangles at three distances:', *totals)
    packed = zlib.compress(body, 8)
    return struct.pack('<4sII', b'PHV1', len(body), zlib.crc32(body)) + packed


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('glb', type=Path)
    cli.add_argument('lib', type=Path)
    cli.add_argument('out', type=Path)
    cli.add_argument('--check', action='store_true')
    args = cli.parse_args()
    car = Concept(args.glb)
    data = stream(car, Levels(args.lib))
    print(len(data), hashlib.sha256(data).hexdigest())
    if args.check:
        if args.out.read_bytes() != data:
            raise SystemExit('Compiled asset mismatch')
    else:
        tmp = args.out.with_suffix('.tmp')
        tmp.write_bytes(data)
        tmp.replace(args.out)


if __name__ == '__main__':
    main()
