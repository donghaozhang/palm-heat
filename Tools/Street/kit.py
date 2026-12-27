"""Pack CC0 street props into one bundle: every prop shares one atlas, so the whole street is one material.
Usage: blender -b --factory-startup -P kit.py -- path/to/polyhaven path/to/output
Each folder below path/to/polyhaven holds one model as glTF with its 2K colour, normal (GL) and ARM pictures.
"""
import sys, struct, zlib, json
from pathlib import Path
import bpy, numpy as np
import OpenImageIO as oiio

SIDE, PAD = 2048, 5
# name, triangles to keep, cell in the atlas (x, y, w, h)
C = 512
KIT = [
    ('utility_box_01', 4404, (0, 0, 2*C, 2*C)),
    ('metal_trash_can', 5200, (2*C, 0, 2*C, C)),        # of its two cans the one that is not all rust
    ('wooden_crate_02', 3400, (2*C, C, C, C)),
    ('cardboard_box_01', 2600, (3*C, C, C, C)),
    ('plastic_crate_01', 5200, (0, 2*C, C, C)),
    ('hand_truck', 4600, (C, 2*C, C, C)),
    ('korean_fire_extinguisher_01', 3200, (2*C, 2*C, 2*C, C)),
    ('WetFloorSign_01', 228, (0, 3*C, C, C)),
    ('propane_tank', 2600, (C, 3*C, C, C)),
    ('industrial_pastic_container', 3600, (2*C, 3*C, C, C)),
    ('cement_bag', 844, (3*C, 3*C, C, C)),
]


def picture(path, w, h):
    b = oiio.ImageBuf(str(path))
    b = oiio.ImageBufAlgo.resize(b, filtername='box' if b.spec().width >= 2*w else '', roi=oiio.ROI(0, w, 0, h, 0, 1, 0, min(3, b.nchannels)))
    a = np.asarray(b.get_pixels(oiio.FLOAT)).reshape(h, w, -1)
    return np.repeat(a, 3, axis=2) if a.shape[2] == 1 else a[:, :, :3]


def main():
    src, out = map(Path, sys.argv[sys.argv.index('--') + 1:][:2])
    atlas = {k: np.zeros((SIDE, SIDE, 3), np.float32) for k in ('col', 'nor', 'arm')}
    atlas['nor'][:] = (.5, .5, 1.); atlas['arm'][:] = (1., .8, 0.)
    parts = []
    for name, keep, (cx, cy, cw, ch) in KIT:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        folder = src / name
        bpy.ops.import_scene.gltf(filepath=str(next(folder.glob('*.gltf'))))
        doc = json.loads(next(folder.glob('*.gltf')).read_text())
        def uri(t): return doc['images'][doc['textures'][t['index']]['source']]['uri']
        sets, of = [], {}
        for m in doc['materials']:
            p = m['pbrMetallicRoughness']
            s = (uri(p['baseColorTexture']), uri(m['normalTexture']) if 'normalTexture' in m else None, uri(p['metallicRoughnessTexture']) if 'metallicRoughnessTexture' in p else None)
            if s not in sets: sets.append(s)
            of[m['name']] = sets.index(s)
        objs = [o for o in bpy.data.objects if o.type == 'MESH']
        for o in objs: o.select_set(True)
        bpy.context.view_layer.objects.active = objs[0]
        if len(objs) > 1: bpy.ops.object.join()
        o = bpy.context.view_layer.objects.active
        bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        # The importer splits corners. Welding them first keeps the shell closed when triangles go.
        bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.mesh.remove_doubles(threshold=.00005); bpy.ops.mesh.quads_convert_to_tris(); bpy.ops.object.mode_set(mode='OBJECT')
        if o.data.has_custom_normals: bpy.ops.mesh.customdata_custom_splitnormals_clear()
        if name == 'metal_trash_can':
            bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='DESELECT'); bpy.ops.object.mode_set(mode='OBJECT')
            rust = {i for i, m in enumerate(o.data.materials) if 'rust' in m.name}
            for f in o.data.polygons: f.select = f.material_index in rust
            bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.delete(type='FACE'); bpy.ops.object.mode_set(mode='OBJECT')
        n = len(o.data.polygons)
        if n > keep:
            m = o.modifiers.new('d', 'DECIMATE'); m.ratio = keep / n; m.use_collapse_triangulate = True
            bpy.ops.object.modifier_apply(modifier='d')
        bpy.ops.object.shade_smooth_by_angle(angle=.7)
        me = o.data
        me.calc_tangents(uvmap=me.uv_layers[0].name)
        L = len(me.loops)
        vi = np.empty(L, np.int32); me.loops.foreach_get('vertex_index', vi)
        no = np.empty(L*3, np.float32); me.loops.foreach_get('normal', no); no = no.reshape(-1, 3)
        ta = np.empty(L*3, np.float32); me.loops.foreach_get('tangent', ta); ta = ta.reshape(-1, 3)
        sg = np.empty(L, np.float32); me.loops.foreach_get('bitangent_sign', sg)
        uv = np.empty(L*2, np.float32); me.uv_layers[0].data.foreach_get('uv', uv); uv = uv.reshape(-1, 2)
        co = np.empty(len(me.vertices)*3, np.float32); me.vertices.foreach_get('co', co); co = co.reshape(-1, 3)
        mi = np.empty(len(me.polygons), np.int32); me.polygons.foreach_get('material_index', mi)
        names = [m.name.split('.')[0] if m else '' for m in me.materials]
        cell = np.repeat(np.array([of.get(names[k], 0) for k in mi]), 3)
        used = sorted(set(cell.tolist()))
        print('KIT', name, n, '->', len(me.polygons), 'sets', len(used), sets, 'uv', uv.min(0), uv.max(0))
        uv = uv - np.floor(uv) if (uv.min() < -.02 or uv.max() > 1.02) else np.clip(uv, 0, 1)
        # The first picture is the thing itself, any others are small parts of it.
        wide = [cw] if len(used) == 1 else [cw//2] + [cw//2//(len(used)-1)]*(len(used)-1)
        u = np.empty_like(uv)
        for i, k in enumerate(used):
            w = wide[i]; x0 = cx + sum(wide[:i]); at = cell == k; iw, ih = w - 2*PAD, ch - 2*PAD
            u[at, 0] = (x0 + PAD + uv[at, 0]*iw)/SIDE
            u[at, 1] = (cy + PAD + (1. - uv[at, 1])*ih)/SIDE
            for key, f in zip(('col', 'nor', 'arm'), sets[k]):
                if f: atlas[key][cy:cy+ch, x0:x0+w] = np.pad(picture(folder / f, iw, ih), ((PAD, PAD), (PAD, PAD), (0, 0)), mode='edge')
        # Blender: metres, right-handed, Z up. Unreal: centimetres, left-handed. Y is mirrored, so the winding turns by itself in the index order below.
        p = co[vi]*100.; lo, hi = p.min(0), p.max(0); p = p - np.array([(lo[0]+hi[0])/2, (lo[1]+hi[1])/2, lo[2]])
        f = np.array([1., -1., 1.])
        v = np.concatenate([p*f, no*f, ta*f, -sg[:, None]*0 + sg[:, None], u], axis=1).astype(np.float32)
        q, inv = np.unique(np.round(v, 4), axis=0, return_inverse=True); inv = inv.reshape(-1)
        tri = inv.reshape(-1, 3)
        ok = (tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 2] != tri[:, 0]); tri = tri[ok]
        a, b, c = q[tri[:, 0], :3], q[tri[:, 1], :3], q[tri[:, 2], :3]
        area = np.linalg.norm(np.cross(b-a, c-a), axis=1); tri = tri[area > 1e-4]
        assert len(q) < 65536
        parts.append((q, tri)); print('KIT', name, 'verts', len(q), 'size', (hi-lo).round())
    body = struct.pack('<I', len(parts))
    for q, tri in parts:
        s = lambda x: np.clip(np.round(x*32767.), -32767, 32767).astype('<i2')
        body += struct.pack('<II', len(q), tri.size) + q[:, :3].astype('<f4').tobytes() + s(q[:, 3:10]).tobytes()
        body += np.clip(np.round(q[:, 10:12]*65535.), 0, 65535).astype('<u2').tobytes() + tri.astype('<u2').tobytes()
    out.mkdir(parents=True, exist_ok=True)
    (out / 'Kit.phs').write_bytes(struct.pack('<4sI', b'PHS1', zlib.crc32(body)) + body)
    atlas['nor'][:, :, 1] = 1. - atlas['nor'][:, :, 1]          # Unreal looks for green pointing down
    for key, q in (('col', 90), ('nor', 90), ('arm', 86)):
        b = oiio.ImageBuf(oiio.ImageSpec(SIDE, SIDE, 3, oiio.UINT8)); b.set_pixels(oiio.ROI(0, SIDE, 0, SIDE), atlas[key].copy())
        b.specmod().attribute('Compression', 'jpeg:%d' % q); b.specmod().attribute('jpeg:subsampling', '4:4:4' if key == 'nor' else '4:2:0')
        b.write(str(out / ('Kit_%s.jpg' % key)))


main()
