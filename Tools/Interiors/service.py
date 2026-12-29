"""Build the Palm Heat service bay from local CC0 glTF models, without downloads.

Run beside pier.py with the parent of the verified Poly Haven folders and an
output directory. Requires NumPy, ffmpeg and cjpeg. Coordinates are centimetres.
The input provenance and hashes are in service-sources.json.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import zlib

import numpy as np

from pier import expect, field, surface, to_unreal, unit


# Stable package names. Select a single prop, not its whole variants sheet.
# Output, source, colour side, roots (None means the active scene), unit scale.
STOCK = [
    ('Rack', 'steel_frame_shelves_01', 1024, None, .1),
    ('ToolChest', 'metal_tool_chest', 1024, None, 1.),
    ('Toolbox', 'metal_toolbox', 512, None, 1.),
    ('Trolley', 'tool_cart', 1024, None, 1.),
    ('FieldBox', 'old_military_crate', 1024, range(5), 1.),
    ('Tube', 'mounted_fluorescent_lights', 512, [1], 1.),
    ('Can', 'plastic_jerrycan', 512, None, 1.),
    ('Basket', 'plastic_crate_02', 512, None, 1.),
    ('Switch', 'power_box_01', 512, None, 1.),
    ('Alarm', 'fire_alarm', 512, None, 1.),
    ('Power', 'portable_generator', 1024, None, 1.),
    ('Drum', 'Barrel_01', 512, None, 1.),
    ('Dolly', 'industrial_storage_cart', 512, None, 1.),
    ('Ladder', 'ladder_sectioned_01', 512, None, 1.),
]


def transform(node):
    if 'matrix' in node:
        return np.array(node['matrix'], dtype=np.float64).reshape(4, 4).T
    xyz = np.asarray(node.get('translation', (0., 0., 0.)))
    q = np.asarray(node.get('rotation', (0., 0., 0., 1.)), dtype=np.float64)
    expect(abs(np.linalg.norm(q)-1.) < .0001, 'rotation')
    x, y, z, w = q / np.linalg.norm(q)
    cross = np.array([[0., -z, y], [z, 0., -x], [-y, x, 0.]])
    m = np.eye(4)
    m[:3, :3] = (np.eye(3) + 2.*(w*cross + cross @ cross)) @ np.diag(node.get('scale', (1., 1., 1.)))
    m[:3, 3] = xyz
    return m


def jpeg(buf, side, quality, tint):
    # Read all three maps as raw RGB. ARM and the tangent normal are data.
    ppm = subprocess.run(['ffmpeg', '-v', 'error', '-filter_threads', '1', '-threads', '1',
                          '-i', 'pipe:0', '-vf', f'scale={side}:{side}:flags=lanczos,format=rgb24' + tint,
                          '-pix_fmt', 'rgb24', '-frames:v', '1', '-c:v', 'ppm', '-threads', '1',
                          '-f', 'image2pipe', 'pipe:1'], check=True, input=buf, stdout=subprocess.PIPE)
    blob = subprocess.check_output(['cjpeg', '-quality', str(quality), '-sample', '1x1',
                                    '-optimize'], input=ppm.stdout)
    expect(blob.startswith(b'\xff\xd8') and len(blob) < 4194304, 'JPEG')
    return blob


def pack(base, key, side, roots, scale, used, density="2k"):
    path = (base / key).resolve(strict=True)

    def read(name):
        file = (path / name).resolve(strict=True)
        expect(file.is_relative_to(path) and file.is_file(), 'local files only')
        buf = file.read_bytes()
        used[key + '/' + name] = hashlib.sha256(buf).hexdigest()
        return buf

    expect(density in ('1k','2k'), 'source resolution')
    scene = json.loads(read(key+'_'+density+'.gltf'))
    stream, = scene['buffers']
    blob = read(stream['uri'])
    expect(len(blob) == stream['byteLength'], 'truncated geometry')
    pos, normal, coords, triangles, materials, visited = [], [], [], [], set(), set()

    def walk(index, parent):
        expect(index not in visited, 'node cycle')
        visited.add(index)
        node = scene['nodes'][index]
        m = parent @ transform(node)
        for child in node.get('children', []):
            walk(child, m)
        if 'mesh' not in node:
            return
        for part in scene['meshes'][node['mesh']]['primitives']:
            mat = scene['materials'][part['material']]
            # The inspection window is transmissive. Leave its gauge visible
            # instead of putting an opaque copy of the pane in front of it.
            # The crate's diffuse is opaque JPEG with unit alpha. Its open
            # sides are geometry. Keep the authored orange factor below.
            if mat.get('alphaMode', 'OPAQUE') == 'BLEND' and key != 'plastic_crate_02':
                expect(key == 'portable_generator' and 'glass' in mat['name'], 'blended face')
                continue
            expect(part.get('mode', 4) == 4, 'triangles only')
            p, n, uv = [field(scene, blob, part['attributes'][a]).astype(np.float64)
                        for a in ('POSITION', 'NORMAL', 'TEXCOORD_0')]
            tri = field(scene, blob, part['indices']).reshape((-1, 3)).astype(np.int64)
            expect(tri.max() < len(p) and len(n) == len(p) == len(uv), 'streams')
            if np.linalg.det(m[:3, :3]) < 0.:
                tri = tri[:, ::-1]
            triangles.append(tri + sum(map(len, pos)))
            pos.append(to_unreal(p @ m[:3, :3].T + m[:3, 3]) * (100.*scale))
            normal.append(unit(to_unreal(n @ np.linalg.inv(m[:3, :3]))))
            coords.append(uv)
            paint = mat['pbrMetallicRoughness']
            sources = (paint['baseColorTexture'], mat['normalTexture'], paint['metallicRoughnessTexture'])
            materials.add(tuple(scene['images'][scene['textures'][item['index']]['source']]['uri']
                                for item in sources))

    initial = scene['scenes'][scene.get('scene', 0)]['nodes']
    for index in initial if roots is None else roots:
        expect(index in initial, 'expected scene root')
        walk(index, np.eye(4))
    p, n, uv, tri = map(np.concatenate, (pos, normal, coords, triangles))
    # Place on its lowest point, centred in plan. Preserve the authored
    # alignment of handles, latches, lids and individual drawer slides.
    p[:, :2] -= (p[:, :2].max(0) + p[:, :2].min(0)) * .5
    p[:, 2] -= p[:, 2].min()
    a, b, c = tri.T
    face = np.cross(p[c]-p[a], p[b]-p[a])
    good = np.linalg.norm(face, axis=1) > 1.e-6
    agree = np.sum(unit(face[good]) * unit(n[tri[good]].sum(axis=1)), axis=1)
    expect((agree > 0).mean() > .98, (key, 'winding', (agree > 0).mean()))
    tri = tri[good].astype('<u4')
    v = surface(p, n, uv, tri)
    expect(len(v) < 65536 and tri.size <= 300000 and np.isfinite(v).all() and
           np.abs(v).max() < 1000 and np.allclose(np.linalg.norm(n, axis=1), 1.), 'mesh limits')
    images, = materials
    expect(all(t in f for t, f in zip(('_diff_', '_nor_gl_', '_arm_'), images)), images)
    # Bake the plastic factors into the delivered RGB maps. Metallic
    # occupies B. The green tint was specified in linear light.
    adjustments = ['', '', '']
    if key in ('plastic_jerrycan', 'plastic_crate_02'):
        adjustments[2] = ',lutrgb=b=0'
    if key == 'plastic_crate_02':
        factor = scene['materials'][0]['pbrMetallicRoughness']['baseColorFactor']
        expect(factor[0] == factor[3] == 1 and factor[2] == 0, 'crate colour')
        adjustments[0] = f',lutrgb=g=val*{factor[1]**(1./2.2)}:b=0'
    maps = [jpeg(read(image), side if i == 0 else 512, quality, adjustments[i])
            for i, (image, quality) in enumerate(zip(images, (93, 94, 91)))]
    payload = struct.pack('<5I', len(v), tri.size, *map(len, maps)) + v.tobytes() + tri.tobytes() + b''.join(maps)
    data = struct.pack('<4sI', b'PHM1', zlib.crc32(payload)) + payload
    expect(len(data) < 17*1024*1024, 'bundle size limit')
    print(key, len(tri), np.ptp(p, axis=0).round(2), len(data), flush=True)
    return data


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('source', type=Path)
    args.add_argument('output', type=Path)
    a = args.parse_args()
    hashes = json.loads(Path(__file__).with_name('service-sources.json').read_text())['inputs']
    a.output.mkdir(parents=True, exist_ok=True)
    for name, key, side, roots, scale in STOCK:
        used = {}
        bundle = pack(a.source, key, side, roots, scale, used)
        expect(used and all(hashes.get(k) == v for k, v in used.items()), 'unexpected source')
        (a.output/('Bay'+name+'.phm')).write_bytes(bundle)


if __name__ == '__main__':
    main()
