"""Service bay. Build beside service.py and lounge.py from verified maps.

The three CC0 texture sets are identified in service-sources.json. The shutter
is the CC0 set already in Resources/PalmDetail/Coast. The sign sheet is the
first JPEG in BaySigns.phm. No external fetches.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

import numpy as np

from lounge import Mesh
from pier import expect
from service import jpeg


def family(base, coast, key, used):
    def read(name):
        data = name.read_bytes()
        used[name.name] = hashlib.sha256(data).hexdigest()
        return data

    if key == 'rusty_metal_shutter_02':
        files = [coast/(key+'_'+s+'_1k.jpg') for s in ('diff', 'nor_dx', 'arm')]
        last = ''
    else:
        files = [base/('T_'+key+'_'+s+'.jpg') for s in ('BaseColor', 'NormalDX', 'Roughness')]
        # Red AO is unoccluded, G roughness, B a metal with a weathered finish.
        last = ',lutrgb=r=255:b=' + ('130' if key == 'corrugated_iron' else '0')
    # The importer reads OpenGL normals. These inputs were supplied in DX.
    return [jpeg(read(f), dim, q, adjust) for f, dim, q, adjust in
            zip(files, (1024, 512, 512), (94, 95, 92), ('', ',lutrgb=g=negval', last))]


def slab():
    m = Mesh()
    # Individual pours and real chamfered edges, top at the walking surface.
    for i in range(4):
        for j in range(2):
            m.box((-303. + i*202., -2., 106. + j*212.), (100.95, 2., 105.96), 208., .34, 2)
    return m


def wall():
    m = Mesh()
    # Skin on the showroom and gallery. No replacement of either wall.
    m.box((0., 143., -.45), (404., 145., 3.8), 257., .46, 1, ((2, -1),))
    m.box((-405., 143., 210.), (4., 145., 211.), 257., .46, 1, ((0, -1),))
    return m


def roll():
    m = Mesh()
    # Modelled ridges catch a moving highlight even when seen almost edge on.
    v, u = np.meshgrid(np.linspace(0., 1., 2), np.linspace(0., 1., 161))
    wave = .68*np.sin(2.*np.pi*32.*u)
    pts = np.dstack((120.+258.*v, 5.+225.*u, 7.5+wave))
    m.grid(pts, np.dstack((v*.996+.002, .998-u*.996)))
    return m


def awning():
    m = Mesh()
    # Top and underside with a shallow fall to the front gutter.
    u, v = np.meshgrid(np.linspace(0., 1., 451), np.linspace(0., 1., 3))
    z = 294.-13.*v + 1.1*np.sin(2.*np.pi*90.*u)
    for sign in (-1, 1):
        p = np.dstack((-409.+818.*u, z + sign*.17, -6.+354.*v))
        m.grid(p, np.dstack((u*3.5, v*1.55)), flip=sign > 0)
    return m


def plates():
    m = Mesh()
    # Plane fronts sit just proud of the folded rims in the fitout.
    def plate(i, r, z, x, w, h, side=False):
        l, t = (i % 2)*.5, (i//2)/3.
        uv = [(l+.002, t+.002), (l+.498, t+.002),
              (l+.498, t+1./3.-.002), (l+.002, t+1./3.-.002)]
        def p(a, b):
            return (r, z+b*h, x-a*w) if side else (r+a*w, z+b*h, x)
        m.quad(p(-1, 1), p(1, 1), p(1, -1), p(-1, -1), (1, 0, 0) if side else (0, 0, 1), uv)

    plate(0, -120., 205., 6.1, 72., 47.6)
    plate(1, -398.2, 183., 141., 40., 26.2, True)
    plate(2, -398.2, 184., 356., 49., 32.4, True)
    plate(3, 248., 256., 15.2, 32., 21.)
    plate(4, -398.2, 119., 140., 33., 21.8, True)
    plate(5, 392., 167., 333., 15., 9.8)
    return m


def enamel(raw):
    # Flat tangent normal and varnish data, no light baked into the image.
    return [raw, jpeg(raw, 512, 94, ',lutrgb=r=128:g=128:b=255'),
            jpeg(raw, 512, 94, ',lutrgb=r=255:g=111:b=43')]


def build(base, coast, raw, output, used):
    output.mkdir(parents=True, exist_ok=True)
    for tag, geometry, key in [('Slab', slab, 'concrete_floor_worn_001'),
                               ('Wall', wall, 'concrete_wall_004'),
                               ('Shutter', roll, 'rusty_metal_shutter_02'),
                               ('Awning', awning, 'corrugated_iron'),
                               ('Signs', plates, None)]:
        maps = family(base, coast, key, used) if key else enamel(raw)
        data, n, lo, hi = geometry().pack(maps)
        (output/('Bay'+tag+'.phm')).write_bytes(data)
        print(tag, n, lo, hi)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path)
    parser.add_argument('coast', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    raw = (args.coast.parent/'Arcade'/'BaySigns.phm').read_bytes()
    n, k, size = struct.unpack_from('<3I', raw, 8)
    offset = 28 + 48*n + 4*k
    art = raw[offset:offset+size]
    manifest = json.loads(Path(__file__).with_name('service-sources.json').read_text())
    expect(hashlib.sha256(art).hexdigest() == manifest['enamel'], 'unexpected plate artwork')
    used = {}
    build(args.base, args.coast, art, args.output, used)
    expect(used == manifest['surfaces'], 'unexpected surface source')


if __name__ == '__main__':
    main()
