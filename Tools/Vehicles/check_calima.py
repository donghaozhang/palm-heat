"""Validate a packed car independently of the GLB import tool."""
import argparse
import hashlib
import struct
import zlib
from pathlib import Path

import numpy as np


def require(test, reason):
    if not test:
        raise ValueError(reason)


def decode(car):
    raw = Path(car).read_bytes()
    mark, count, crc = struct.unpack_from('<4sII', raw)
    require(mark == b'PHV1' and 0 < count <= 20*1024**2, 'Unknown vehicle')
    body = zlib.decompress(raw[12:])
    require(count == len(body) and crc == zlib.crc32(body), 'Corrupt data')
    pos = 384

    def take(fmt):
        nonlocal pos
        out = struct.unpack_from('<'+fmt, body, pos)
        pos += struct.calcsize('<'+fmt)
        return out

    def data(dtype, size, dim):
        nonlocal pos
        out = np.frombuffer(body, dtype, count=size, offset=pos)
        pos += out.nbytes
        return out.reshape(-1, dim)

    require(b'CC BY 4.0' in body[:384] and b'Eric Chadwick' in body[:384], 'Credit missing')
    maps, surfaces, parts = take('3I')
    require(maps in (9, 10) and (surfaces, parts) == (23, 12), 'Unexpected counts')
    images = {}
    for _ in range(maps):
        i, w, h = take('3I')
        require(i == len(images) and 8 <= w <= 1024 and 8 <= h <= 1024, 'Image shape')
        images[i] = data('u1', w*h*3, 3).reshape(h, w, 3)
    materials = {}
    for _ in range(surfaces):
        i, d, n, *params = take('3I8f')
        require(i not in materials and d in images and (n in images or n == 255), 'Bad finish')
        require(np.isfinite(params).all() and min(params) >= 0 and max(params) <= 2, 'Bad material')
        materials[i] = (d, n, params)
    pieces = []
    for _ in range(parts):
        x, y, z, groups = take('3fI')
        sections = {}
        for _ in range(groups):
            i, points, *lengths = take('5I')
            require(i in materials and i not in sections, 'Slot mapping')
            vs = data('<f4', points*12, 12)
            require(np.isfinite(vs).all() and np.abs(vs).max() < 500, 'Coordinate range')
            require(np.allclose(np.linalg.norm(vs[:, 3:6], axis=1), 1.), 'Normals')
            require(np.allclose(np.linalg.norm(vs[:, 6:9], axis=1), 1.), 'Tangents')
            require(abs((vs[:, 3:6]*vs[:, 6:9]).sum(1)).max() < 1.e-4, 'Frame')
            lods = []
            for n in lengths:
                ix = data('<u2', n, 3)
                require(ix.max() < points and not ((np.diff(np.sort(ix, axis=1)) == 0).any()), 'Indices')
                lods.append(ix)
            sections[i] = (vs, lods)
        pieces.append((np.array([x, y, z]), sections))
    require(pos == count, 'Excess bytes')
    return pieces, materials, images


def check(car):
    pieces, materials, images = decode(car)
    if len(images) == 10:
        require(materials[17][:2] == (5, 9), 'Wrong disc maps')
        base, detail = images[5], images[9]
        require(np.array_equal(base[:, :, 0], base[:, :, 2]), 'Disc albedo is not grey')
        require(np.mean(detail[:, :, 2]) > 220, 'Disc normal data missing')
    totals = np.zeros(3, int)
    for k, (origin, slots) in enumerate(pieces):
        if k < 3:
            require({1, 10, 11} <= set(slots), 'Doors, glass and paint')
        if k == 0:
            require({8, 9, 12, 13, 14} <= set(slots), 'Instrument panel, plate or lamps')
        if 3 <= k <= 6:
            require(set(slots) == {17, 18, 19, 20, 21}, 'Wheel construction')
            require(pieces[k+5][1].keys() == {16} and np.array_equal(origin, pieces[k+5][0]), 'Caliper')
            tyre = slots[19][0][:, :3]
            for deg in range(0, 360):
                r = np.radians(deg)
                bottom = (tyre[:, 0]*np.sin(r)+tyre[:, 2]*np.cos(r)).min()+origin[2]
                require(abs(bottom) < .4, (k, deg, bottom))
            require(abs(tyre[:, 1]).max() < 15., 'Front wheels are not straight')
        for vertices, lods in slots.values():
            totals += np.array(list(map(len, lods)))
    require(210000 < totals[0] < 215000 and 0 < totals[2] < 13000 < totals[1] < 55000, 'Triangle budget')
    print('Calima passed: 12 pivots, 4 wheel sweeps, 3 distances', *totals,
          hashlib.sha256(Path(car).read_bytes()).hexdigest())


if __name__ == '__main__':
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('car', type=Path)
    check(args.parse_args().car)
