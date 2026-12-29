"""Build three small roadside beds from the local CC0 source folders.

The input roots are the loose groundcover downloads, the ph_* river scans and
PalmDetail/Coast. Use ffmpeg, cjpeg and NumPy as for the service kits. The
masonry, curb and soil use centimetres and share one material with each bed.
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
from service import transform


# Mesh root, projected width at the largest axis, and spots (X,Y,yaw,scale).
# Use scanned twigs, rocks and small flowering weeds in irregular groups.
BEDS = {
    'VergeShade': ([
        ('rock_moss_set_01', 2, 47, [(-4,-37,18,1)]),
        ('moss_01', 1, 4, [(14,-15,152,1), (10,-12,70,1.4), (12,-10,7,1), (-2,-5,18,1.5),
                           (-8,-5,22,1.1), (-6,-7,60,1.7), (-12,-8,25,.8), (10,-4,90,1)]),
        ('nettle_plant', 1, 14, [(-14,26,75,1)]),
        ('grass_medium_01', 4, 25, [(17,-59,12,1), (-18,51,28,1.3), (16,6,2,.86)]),
        ('shrub_sorrel_01', 2, 11, [(18,65,29,1.3), (8,55,62,1), (11,72,90,.7)]),
        ('bark_debris_01', 0, 42, [(15,34,78,1)]),
        ('celandine_01', 4, 33, [(-5,6,55,1)])],
        ['river_small_rocks']),
    'VergeSun': ([
        ('namaqualand_rocks_01', 0, 34, [(-9,27,217,1)]),
        ('stone_01', 0, 23, [(10,-16,20,1), (-8,58,50,.83)]),
        ('flower_empodium', 3, 31, [(-12,-54,95,1.2), (-9,-18,62,.92)]),
        ('grass_bermuda_01', 4, 12, [(-12,4,15,1), (-15,-4,22,.85), (12,43,157,1.4),
                                    (19,34,69,1), (17,21,250,.93), (-15,74,12,.83)]),
        ('weed_plant_02', 1, 25, [(11,-49,12,1.2)]),
        ('periwinkle_plant', 1, 22, [(12,57,165,1)])],
        ['ganges_river_pebbles', 'gravelly_sand']),
    'VergeDry': ([
        ('namaqualand_stones_01', 3, 13, [(20,32,98,1), (-9,-12,15,1.22), (2,-58,20,.78)]),
        ('rock_moss_set_02', 0, 39, [(-9,-37,11,1)]),
        ('dry_branches_medium_01', 0, 68, [(17,-28,86,1)]),
        ('dandelion_01', 4, 23, [(6,12,11,1)]),
        ('grass_medium_02', 0, 25, [(-15,14,68,1.22), (15,-69,82,.98), (-17,-68,14,.88)]),
        ('flower_heliophila', 2, 44, [(-1,52,2,1.03)])],
        ['dry_river_pebbles'])
}


def get(folder, relative, used):
    base = folder.resolve(strict=True)
    file = (base/relative).resolve(strict=True)
    expect(file.is_relative_to(base) and file.is_file(), 'expected local scans')
    result = file.read_bytes()
    used[relative] = hashlib.sha256(result).hexdigest()
    return result


def pixels(data, filters, fmt):
    return subprocess.check_output(['ffmpeg', '-v', 'error', '-threads', '1', '-filter_threads', '1',
                                    '-i', 'pipe:0', '-vf', filters, '-frames:v', '1', '-pix_fmt', fmt,
                                    '-threads', '1', '-f', 'rawvideo', 'pipe:1'], input=data)


def trim(vals, tri, alpha, size=24):
    # A one-sided card shader would leave white quads on the shop material.
    # Clip at the opacity contour, keeping the original UVs on both sides.
    def coverage(q):
        u, v = np.clip(q.reshape((-1, 2))*1024-.5, 0., 1022.9999).T
        i, j = u.astype(int), v.astype(int)
        x, y = u-i, v-j
        return ((alpha[j, i]*(1-x)+alpha[j, i+1]*x)*(1-y) +
                (alpha[j+1, i]*(1-x)+alpha[j+1, i+1]*x)*y).reshape(q.shape[:-1]) - 107.5
    pending = vals[tri]
    kept = []
    while len(pending):
        uv = pending[:, :, 6:]
        side = np.linalg.norm((uv-np.roll(uv, -1, axis=1))*1024, axis=2)
        v = coverage(uv)
        samples = np.column_stack((v, coverage(uv.mean(1)), coverage(.5*(uv+np.roll(uv, -1, axis=1)))))
        longest = side.max(1)
        solid = (samples.min(1)>30.) & (longest < size*3)
        empty = (samples.max(1)<-42.) & (longest < size*1.65)
        split = ~solid & ~empty & (longest > size)
        kept.append(pending[solid | (~split & (v>0).all(1))])
        for single in (True, False):
            pick = ~split & ((v>0.).sum(1) == (1 if single else 2))
            q, level = pending[pick], v[pick]
            k = ((level>0.) == single).argmax(1)
            idx = np.arange(len(k))
            a, b, c = (q[idx,(k+t)%3] for t in range(3))
            la, lb, lc = (level[idx,(k+t)%3] for t in range(3))
            ab = a + (b-a) * (la/(la-lb))[:,None]
            ac = a + (c-a) * (la/(la-lc))[:,None]
            if single:
                kept.append(np.stack((a, ab, ac), 1))
            else:
                kept += [np.stack((ab,b,c), 1), np.stack((ab,c,ac), 1)]
        q, k = pending[split], side[split].argmax(1)
        idx = np.arange(len(k))
        a, b, c = (q[idx, (k+t)%3] for t in range(3))
        mid = .5*(a+b)
        pending = np.concatenate((np.stack((a,mid,c),1), np.stack((mid,b,c),1)))
        expect(len(pending)<750000, 'mask too large')
    q, index = np.unique(np.concatenate(kept).reshape(-1, 8).round(5), axis=0, return_inverse=True)
    return q, index.reshape(-1, 3)


def reduce_scan(vals, tri, cells):
    # Share a geometric position across a cluster but keep seams apart when
    # the corresponding texels belong to different charts.
    p = vals[:, :3]
    voxel = np.rint((p-p.min(0))*cells/np.ptp(p,axis=0).max()).astype(int)
    _, index = np.unique(voxel, axis=0, return_inverse=True)
    index = index.reshape(-1)
    pos = np.zeros((index.max()+1,3))
    np.add.at(pos,index,p)
    pos /= np.bincount(index)[:,None]
    _, keep, remap = np.unique(np.column_stack((index,np.floor(vals[:,6:]*9))),axis=0,
                               return_index=True,return_inverse=True)
    q = vals[keep].copy()
    q[:,:3] = pos[index[keep]]
    return q, remap.reshape(-1)[tri]


def instance(folder, key, root, width, used):
    path = key+'_2k/'
    scene = json.loads(get(folder, path+key+'_2k.gltf', used))
    buf, = scene['buffers']
    blob = get(folder, path+buf['uri'],used)
    expect(len(blob)==buf['byteLength'], 'truncated geometry')
    node = scene['nodes'][root]
    part, = scene['meshes'][node['mesh']]['primitives']
    expect(part.get('mode',4)==4 and len(scene['materials'])==1, 'expected one material')
    m = transform(node)
    p,n,uv = [field(scene,blob,part['attributes'][k]).astype(float) for k in ('POSITION','NORMAL','TEXCOORD_0')]
    tri = field(scene,blob,part['indices']).reshape(-1,3).astype(int)
    if np.linalg.det(m[:3,:3]) < 0:
        tri = tri[:,::-1]
    p = to_unreal(p @ m[:3,:3].T)
    n = unit(to_unreal(n @ np.linalg.inv(m[:3,:3])))
    expect(uv.min()>-.02 and uv.max()<1.02, 'wrapped UV island')
    p *= width / np.ptp(p[:,:2], axis=0).max()
    v = np.column_stack((p,n,np.clip(uv,0.,1.)))
    file = path+'textures/'+key+'_'
    leaf = key.startswith(('grass_', 'flower_', 'moss_', 'shrub_', 'nettle_', 'periwinkle_', 'weed_', 'dandelion_', 'celandine_'))
    if leaf:
        mask = 'opacity' if key=='periwinkle_plant' else 'alpha'
        buf = pixels(get(folder,file+mask+'_2k.png',used),'scale=1024:1024:flags=area','gray')
        alpha = np.frombuffer(buf,np.uint8).reshape(1024,1024)
        v,tri = trim(v,tri,alpha,35 if key in ('flower_heliophila','shrub_sorrel_01') else 23)
        if len(tri)>1050:
            budget = max(950, min(width*75, 5400))
            for cells in (74, 54, 42, 32, 26, 19, 16, 12):
                reduced, indices = reduce_scan(v, tri, cells)
                a,b,c = indices.T
                face = np.cross(reduced[c,:3]-reduced[a,:3], reduced[b,:3]-reduced[a,:3])
                if np.sum(np.linalg.norm(face,axis=1)>.00001)<budget:
                    break
            v,tri = reduced,indices
    elif len(tri)>3400:
        v,tri = reduce_scan(v,tri,42 if key.startswith('dry_') else 19)
    a,b,c = tri.T
    face = np.cross(v[c,:3]-v[a,:3], v[b,:3]-v[a,:3])
    tri = tri[np.linalg.norm(face,axis=1)>.00001]
    keep, remap = np.unique(tri, return_inverse=True)
    tri = remap.reshape(-1,3)
    v = v[keep].copy()
    v[:,3:6] = unit(v[:,3:6])
    v[:,:2] -= .5*(v[:,:2].min(0)+v[:,:2].max(0))
    v[:,2] -= v[:,2].min() + (.8 if leaf else .18*np.ptp(v[:,2]))
    if leaf:
        tri = np.concatenate((tri,tri[:,::-1]+len(v)))
        back = v.copy()
        back[:,3:6] *= -1.
        v = np.concatenate((v,back))
    print(key,len(v),len(tri),flush=True)
    return v,tri


# Use locally verified ground scans to break up the gravel around roots.
# No baked directional shadow and no synthetic bump on diffuse-only patches.
EARTH = {
    'river_small_rocks': ('forest_floor', 'mossy_rock'),
    'ganges_river_pebbles': ('rock_face_04',),
    'gravelly_sand': ('forrest_ground_01',),
    'dry_river_pebbles': ('rocky_terrain_02', 'aerial_grass_rock')
}


def soil(raw, extra, second):
    amount = 'clip(0.45+0.18*sin(0.039*X-0.02*Y)+0.32*cos(0.041*Y+0.014*X)+0.16*sin(0.06*X+0.07*Y),0,1)'
    if second:
        amount = 'clip(0.18-0.17*sin(0.037*X+0.061*Y)-0.17*cos(0.041*Y+0.014*X),0,0.6)'
    return subprocess.check_output(['ffmpeg','-v','error','-filter_complex_threads','1','-threads','1',
        '-f','rawvideo','-s','336x336','-pix_fmt','rgb24','-i','pipe:0','-filter_complex',
        '[0:v]format=gbrp,split=2[a][b];[a]trim=end_frame=1,setpts=PTS-STARTPTS[base];'
        '[b]trim=start_frame=1,setpts=PTS-STARTPTS[dirt];'
        "[base][dirt]blend=all_expr='A+(B-A)*"+amount+"',format=rgb24",
        '-frames:v','1','-threads','1','-f','rawvideo','-pix_fmt','rgb24','pipe:1'],input=raw+extra)


def material(key, kind, roots, used):
    """Return colour, OpenGL tangent normal and AO/roughness/metallic."""
    cover, river, coast, ground = roots
    def file(suffix):
        if kind=='plant':
            return get(cover, f'{key}_2k/textures/{key}_{suffix}_2k.jpg',used)
        if kind=='curb':
            return get(coast, f'{key}_{suffix}_1k.jpg',used)
        return get(river, f'ph_{key}/{key}_{suffix}_2k.jpg',used)
    def tile(data, operations=''):
        return pixels(data, 'scale=320:320:flags=lanczos,format=rgb24'+operations+
                      ',pad=336:336:8:8,fillborders=left=8:right=8:top=8:bottom=8:mode=smear', 'rgb24')
    diffuse = file('diff')
    colour = tile(diffuse)
    if kind=='gravel':
        for k,scan in enumerate(EARTH[key]):
            colour = soil(colour,tile(get(ground,scan+'_diff_1k.jpg',used)),k>0)
    if kind=='curb':
        return colour, tile(file('nor_dx'),',lutrgb=g=negval'), tile(file('arm'))
    if key in ('gravelly_sand','dry_river_pebbles'):
        # Diffuse-only scans have no measured bump. Keep them matte.
        return colour, tile(diffuse,',lutrgb=r=128:g=128:b=255'), tile(diffuse,',lutrgb=r=224:g=195:b=0')
    normal = tile(file('nor_gl'))
    if kind=='gravel':
        # Pack occlusion and roughness without gamma-transforming data channels.
        parts = [pixels(file(what),'scale=320:320:flags=area,format=gray','gray')
                 for what in ('ao','rough')]
        buf = b'P5\n320 320\n255\n'+parts[0]+b'P5\n320 320\n255\n'+parts[1]
        arm = subprocess.check_output(['ffmpeg','-v','error','-filter_complex_threads','1','-threads','1',
            '-f','image2pipe','-c:v','pgm','-i','pipe:0','-filter_complex',
            '[0:v]split=2[a][b];[a]trim=end_frame=1,setpts=PTS-STARTPTS,split=2[r][c];'
            '[b]trim=start_frame=1,setpts=PTS-STARTPTS[g];[c]lut=y=0[z];'
            '[g][z][r]mergeplanes=0x001020:gbrp,format=rgb24,pad=336:336:8:8,'
            'fillborders=left=8:right=8:top=8:bottom=8:mode=smear',
            '-frames:v','1','-threads','1','-f','rawvideo','-pix_fmt','rgb24','pipe:1'],input=buf)
    elif key.startswith('rock_moss_set_'):
        arm = tile(file('rough'),',lutrgb=r=239:b=0')
    else:
        arm = tile(file('arm'))
    return colour, normal, arm


def sheet(tiles,quality):
    expect(1<=len(tiles)<=9 and all(len(t)==336*336*3 for t in tiles),'atlas cells')
    tiles += [tiles[-1]]*(9-len(tiles))
    ppm = subprocess.check_output(['ffmpeg','-v','error','-filter_threads','1','-threads','1',
        '-f','rawvideo','-pix_fmt','rgb24','-s','336x336','-i','pipe:0',
        '-vf','tile=3x3,pad=1024:1024:8:8,fillborders=left=8:right=8:top=8:bottom=8:mode=smear',
        '-frames:v','1','-threads','1','-pix_fmt','rgb24','-f','image2pipe','-c:v','ppm','pipe:1'],
        input=b''.join(tiles))
    return subprocess.check_output(['cjpeg','-quality',str(quality),'-sample','1x1','-optimize'],input=ppm)


def compose(name, roots, used):
    bed, soil = BEDS[name]
    layers, segments, faces = [], [], []
    def attach(tile, v, tri):
        v = v.copy()
        v[:,6:] = (v[:,6:]*320 + 16 + np.array([tile%3,tile//3])*336)/1024
        faces.append(tri+sum(map(len,segments)))
        segments.append(v)
    for cell,(key,part,w,spots) in enumerate(bed):
        v,tri = instance(roots[0],key,part,w,used)
        layers.append(material(key,'plant',roots,used))
        for x,y,degrees,scale in spots:
            t = np.radians(degrees)
            turn = np.array([[np.cos(t),np.sin(t)],[-np.sin(t),np.cos(t)]])
            u = v.copy()
            u[:,0:2] = v[:,0:2] @ turn
            u[:,3:5] = v[:,3:5] @ turn
            u[:,:3] = u[:,:3]*scale+(x,y,0.)
            attach(cell,u,tri)

    def panel(tile,a,b,c,u=1.,v=1.,offset=0.):
        a,b,c = map(np.asarray,(a,b,c))
        normal = unit(np.cross(c-a,b-a)[None,:])[0]
        pts = np.stack((a,b,c,b+c-a))
        uv = [(0.,offset),(u,offset),(0.,offset+v),(u,offset+v)]
        attach(tile,np.column_stack((pts,np.tile(normal,(4,1)),uv)),np.array([[0,1,2],[2,1,3]]))

    # Broken runs of cast concrete with a narrow return and a battered lip.
    # Top lies 6 cm above the soil. The one solid is supplied by the game.
    cell = len(layers)
    layers.append(material('preconcrete_wall_001','curb',roots,used))
    outer = np.array([[37.,-88.],[-37.,-88.],[-37.,88.],[37.,88.]])
    for k,a in enumerate(outer):
        b = outer[(k+1)%4]
        w = np.linalg.norm(b-a)/180.
        for band,(aa,z0,bb,z1) in enumerate(((0,-92,0,4.8),(0,4.8,1.2,6.),
                                             (1.2,6.,7.,6.),(7.,6.,8.,5.),(8.,5.,8.,-.5))):
            p,q = a-aa*np.sign(a),b-aa*np.sign(b)
            r,s = a-bb*np.sign(a),b-bb*np.sign(b)
            lo = .03 if not band else .62+.08*(band-1)
            hi = .56 if not band else .052
            # Give each bevel its actual end points, avoiding a crack at the mitre.
            pts = np.array([[*p,z0],[*q,z0],[*r,z1],[*s,z1]])
            n = unit(np.cross(pts[2]-pts[0],pts[1]-pts[0])[None,:])[0]
            uv = np.array([[0.,lo],[w,lo],[0.,lo+hi],[w,lo+hi]])
            attach(cell,np.column_stack((pts,np.tile(n,(4,1)),uv)),np.array([[0,1,2],[2,1,3]]))
    count = len(soil)
    for i,key in enumerate(soil):
        a,b = -80.+160.*i/count,-80.+160.*(i+1)/count
        panel(len(layers), (29.,a,0.),(-29.,a,0.),(29.,b,0.),.36*count)
        layers.append(material(key,'gravel',roots,used))

    q = np.concatenate(segments)
    tri = np.concatenate(faces).astype('<u4')
    v = surface(q[:,:3],q[:,3:6],q[:,6:],tri)
    expect(len(v)<65536 and tri.size<=300000 and np.isfinite(v).all() and
           np.max(np.abs(v))<1000 and np.allclose(np.linalg.norm(q[:,3:6],axis=1),1.),'mesh limits')
    maps = [sheet([parts[i] for parts in layers], quality) for i,quality in enumerate((94,93,89))]
    payload = struct.pack('<5I',len(v),tri.size,*map(len,maps))+v.tobytes()+tri.tobytes()+b''.join(maps)
    data = struct.pack('<4sI',b'PHM1',zlib.crc32(payload))+payload
    expect(len(data)<17*1024*1024,'aggregate size')
    print(name,len(tri),q[:,:3].min(0).round(2),q[:,:3].max(0).round(2),len(data),flush=True)
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for k in ('cover','river','coast','ground','output'):
        parser.add_argument(k,type=Path)
    args = parser.parse_args()
    source = json.loads(Path(__file__).with_name('planting-sources.json').read_text())['bundles']
    args.output.mkdir(parents=True,exist_ok=True)
    for name in BEDS:
        refs = {}
        data = compose(name,(args.cover,args.river,args.coast,args.ground),refs)
        entry = source[name+'.phm']
        expect(entry['inputs']==refs,'scan mismatch')
        expect(entry['output']==hashlib.sha256(data).hexdigest(),'bundle mismatch')
        (args.output/(name+'.phm')).write_bytes(data)


if __name__=='__main__':
    main()
