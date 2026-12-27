"""Build Palm Heat's small, non-cooked furniture bundles from CC0 glTF 2.0 models.
Usage: python3 pier.py path/to/verified-gltf-folders path/to/output
Requires numpy. See docs/pier-interior.zh.md for the exact sources.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zlib
import numpy as np

MODELS = {'mid_century_lounge_chair': 'Marina', 'WoodenTable_01': 'Inlet'}


def expect(test, issue):
    if not test:
        raise ValueError(issue)


def field(document, blob, index):
    accessor = document['accessors'][index]
    view = document['bufferViews'][accessor['bufferView']]
    expect(view['buffer'] == 0 and 'sparse' not in accessor, 'buffer layout')
    shape = {'VEC2': 2, 'VEC3': 3, 'SCALAR': 1}[accessor['type']]
    dtype = np.dtype({5123: '<u2', 5125: '<u4', 5126: '<f4'}[accessor['componentType']])
    size = shape * dtype.itemsize
    stride = view.get('byteStride', size)
    offset = accessor.get('byteOffset', 0)
    n = accessor['count']
    expect(0 < n <= 300000 and size <= stride and 0 <= offset and
           offset + stride * (n - 1) + size <= view['byteLength'], 'accessor bounds')
    return np.ndarray((n, shape), dtype=dtype, buffer=blob,
                      offset=view.get('byteOffset', 0) + offset,
                      strides=(stride, dtype.itemsize)).copy()


def unit(v):
    return v / np.maximum(1.e-14, np.linalg.norm(v, axis=1, keepdims=True))


def to_unreal(v):
    # Negative determinant also converts glTF winding to Unreal winding.
    return v[:, [2, 0, 1]].astype(np.float64) * (1., -1., 1.)


def surface(p, n, uv, tri):
    # UV islands and authored normal splits already have independent vertex
    # indices. Weight the tangent frame by the corner angle, including mirrored UVs.
    t, b = np.zeros_like(p), np.zeros_like(p)
    a, c, d = tri.T
    e1, e2 = p[c] - p[a], p[d] - p[a]
    u1, u2 = uv[c] - uv[a], uv[d] - uv[a]
    det = u1[:, 0] * u2[:, 1] - u1[:, 1] * u2[:, 0]
    direction = np.where(np.abs(det) > 1.e-12, np.sign(det), 0.)[:, None]
    face_t = unit((e1 * u2[:, 1:2] - e2 * u1[:, 1:2]) * direction)
    face_b = unit((e2 * u1[:, 0:1] - e1 * u2[:, 0:1]) * direction)
    for corner in range(3):
        center, prev, nxt = np.roll(tri, corner, axis=1).T
        cosine = np.sum(unit(p[prev] - p[center]) * unit(p[nxt] - p[center]), axis=1)
        w = np.arccos(np.clip(cosine, -1., 1.))[:, None]
        np.add.at(t, center, w * face_t)
        np.add.at(b, center, w * face_b)
    t = unit(t - n * np.sum(n * t, axis=1, keepdims=True))
    bad = np.linalg.norm(t, axis=1) < .99
    fallback = np.eye(3)[np.argmin(np.abs(n[bad]), axis=1)]
    t[bad] = unit(np.cross(fallback, n[bad]))
    hand = np.where(np.sum(np.cross(n, t) * b, axis=1) < 0., -1., 1.)
    expect((np.abs(np.sum(n * t, axis=1)) < .001).all(), 'invalid tangent frame')
    return np.column_stack((p, n, t, hand, uv)).astype('<f4')


def marina(p):
    """Shorter post and a flatter seat pan. Preserve the chrome base, tall
    back, UV islands and width. All positions are in centimetres.
    """
    x, _, z = p.T
    # Compress the pedestal above the outer tips of the feet.
    post = np.clip((z - 6.)/20., 0., 1.)
    post = post*post*(3.-2.*post)
    # Decrease the rise toward the front edge. Start gradually just
    # behind the thigh so the upholstery retains its stitched profile.
    start = np.maximum(0., x - 9.)
    front = np.where(start < 10., start*start*.05, start-5.)
    seat = np.clip((z-15.)/21., 0., 1.)
    seat = seat*seat*(3.-2.*seat)
    return z - 5.4*post - .255*front*seat


def fit_chair(p, n):
    # Push authored normals through the inverse transpose of the local
    # deformation. Surface() below rebuilds the tangent basis from the UVs.
    gradient = np.stack([(marina(p + v) - marina(p - v))/.002
                         for v in np.eye(3)*.001], axis=1)
    expect(gradient[:, 2].min() > .4, 'chair height fold')
    adjusted = n.copy()
    adjusted[:, 2] /= gradient[:, 2]
    adjusted[:, :2] -= gradient[:, :2]*adjusted[:, 2:3]
    p[:, 2] = marina(p)
    expect(p[:, 2].min() == 0 and 111.4 < p[:, 2].max() < 111.6, 'chair datum')
    return unit(adjusted)


def pack(folder, key):
    root = (folder / key).resolve(strict=True)

    def read(path):
        name = (root / path).resolve(strict=True)
        expect(name.is_relative_to(root) and name.is_file(), 'external resource')
        return name.read_bytes()

    data = json.loads(read(key + '_1k.gltf'))
    expect(len(data['nodes']) == len(data['meshes']) == len(data['buffers']) == 1 and
           set(data['nodes'][0]) <= {'name', 'mesh'} and data['nodes'][0]['mesh'] == 0,
           'apply object transforms and combine geometry before export')
    prim, = data['meshes'][0]['primitives']
    expect(prim.get('mode', 4) == 4, 'triangles required')
    blob = read(data['buffers'][0]['uri'])
    expect(len(blob) == data['buffers'][0]['byteLength'], 'truncated buffer')
    p, n, uv = [field(data, blob, prim['attributes'][k]) for k in ('POSITION', 'NORMAL', 'TEXCOORD_0')]
    expect(len(p) == len(n) == len(uv) and len(p) < 65536, 'bad vertex streams')
    p = to_unreal(p) * 100.
    p[:, 2] -= p[:, 2].min()
    n = unit(to_unreal(n))
    if key == "mid_century_lounge_chair":
        n = fit_chair(p, n)
    tri = field(data, blob, prim['indices']).reshape((-1, 3))
    expect(tri.max() < len(p), 'out-of-range index')
    a, b, c = tri.T
    cross = np.cross(p[c] - p[a], p[b] - p[a])
    valid = np.linalg.norm(cross, axis=1) > 1.e-6
    valid &= (a != b) & (b != c) & (c != a)
    orient = np.sum(unit(cross[valid]) * unit(n[tri[valid]].sum(axis=1)), axis=1)
    expect((orient > 0).mean() > .98, 'unexpected winding or normals')
    tri = tri[valid].astype('<u4')
    v = surface(p, n, uv.astype(np.float64), tri)
    expect(v.shape == (len(p), 12) and np.isfinite(v).all(), 'nonfinite vertex')

    def texture(which, suffix):
        image = data['images'][data['textures'][which['index']]['source']]
        expect(image['uri'].endswith(suffix + '_1k.jpg'), 'expected ' + suffix)
        buf = read(image['uri'])
        expect(buf.startswith(b'\xff\xd8') and len(buf) < 4194304, 'JPEG expected')
        return buf

    mat = data['materials'][prim['material']]
    paint = mat['pbrMetallicRoughness']
    maps = [texture(paint['baseColorTexture'], 'diff'),
            texture(mat['normalTexture'], 'nor_gl'),
            texture(paint['metallicRoughnessTexture'], 'arm')]
    payload = struct.pack('<5I', len(v), tri.size, *map(len, maps)) + v.tobytes() + tri.tobytes() + b''.join(maps)
    bundle = struct.pack('<4sI', b'PHM1', zlib.crc32(payload)) + payload
    print(key, len(tri), 'triangles', p.min(axis=0).round(2), p.max(axis=0).round(2),
          'cm', hashlib.sha256(bundle).hexdigest())
    return bundle


def sources(root, asset, acquire):
    """Verify every input even in offline mode. Never replace a user file."""
    from urllib.parse import urlsplit
    from urllib.request import urlopen

    folder = (root / asset['asset']).resolve()
    expect(folder.is_relative_to(root.resolve()), 'outside model directory')
    for relative, record in asset['parts'].items():
        path = (folder / relative).resolve()
        expect(path.is_relative_to(folder), 'unexpected source path')
        if path.is_file():
            data = path.read_bytes()
        elif acquire:
            url = record['url']
            parts = urlsplit(url)
            expect(parts.scheme == 'https' and parts.netloc == 'dl.polyhaven.org' and
                   parts.path.startswith('/file/ph-assets/Models/'), 'unexpected source')
            with urlopen(url, timeout=60) as response:
                data = response.read(record['size'] + 1)
        else:
            raise FileNotFoundError(f'Missing {path}. Use --acquire to fetch CC0 inputs.')
        expect(len(data) == record['size'] and
               hashlib.sha256(data).hexdigest() == record['sha256'], f'bad input: {path}')
        if not path.is_file():
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open('xb') as output:
                output.write(data)


def main():
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument('input', type=Path)
    arg.add_argument('output', type=Path)
    arg.add_argument('--check', action='store_true')
    arg.add_argument('--acquire', action='store_true', help='fetch missing CC0 input files only')
    args = arg.parse_args()
    manifest = json.loads(Path(__file__).with_name('pier-sources.json').read_bytes())
    expect(set(manifest) == set(MODELS), 'incorrect asset list')
    args.output.mkdir(parents=True, exist_ok=True)
    for key, name in MODELS.items():
        spec = manifest[key]
        out = args.output / (name + '.phm')
        expect(spec['asset'] == key and spec['bundle'] == out.name, 'incorrect asset identity')
        sources(args.input, spec, args.acquire)
        buf = pack(args.input, key)
        expect(hashlib.sha256(buf).hexdigest() == spec['sha256'], 'non-reproducible bundle')
        if args.check:
            expect(buf == out.read_bytes(), 'bundle mismatch ' + name)
        elif not out.exists():
            with out.open('xb') as output:
                output.write(buf)
        else:
            expect(out.read_bytes() == buf, f'Refusing to overwrite {out}')


if __name__ == '__main__':
    main()
