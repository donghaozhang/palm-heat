"""Bake dirt and low-frequency contact occlusion into the trim vertices.

All occluders come from the game's closed, unbroken model. Perforations
in the track, hatch shadows and the dark undercut below the turret thus
survive the switch to street detail. No runtime texture or rays needed.
"""

import numpy as np


def sample_panels(chunks):
    """Uniform area samples on the intact hull, tracks and roof."""
    rng = np.random.default_rng(17)
    samples = []
    for v, idx in chunks[1:5]:
        p = v["position"].astype(float)/50.
        a, b, c = np.moveaxis(p[idx], 1, 0)
        twice = np.linalg.norm(np.cross(b-a, c-a), axis=1)
        ids = np.repeat(np.arange(len(a)), np.ceil(twice*.244).astype(int))
        x, y = rng.random((2, len(ids), 1))
        flip = x+y>1.
        x, y = np.where(flip, 1.-x, x), np.where(flip, 1.-y, y)
        samples.extend([p, a[ids]*(1.-x-y)+b[ids]*x+c[ids]*y])
    return np.vstack(samples).astype('f')


def shelter(samples, points, normals):
    """Cosine-weighted visibility to the sky. Ignore sub-pixel self hits."""
    receivers = points + normals*2.4
    total = np.zeros(len(points))
    hit = np.zeros(len(points))
    cols = 576
    scale = 1./2.51
    for i in range(26):
        z = (i+.5)/26.
        phase = i*2.39996322972865
        x, y = np.cos(phase), np.sin(phase)
        d = np.sqrt(1.-z*z)
        axes = np.array([[-y,x,0.], [-z*x,-z*y,d], [x*d,y*d,z]],dtype='f')
        def project(p):
            q = p@axes.T
            ij = np.floor(q[:, :2]*scale).astype('i') + cols//2
            return ij[:, 0]+ij[:, 1]*cols, q[:, 2]
        key, height = project(samples)
        depth = np.full(cols*cols, -2000., 'f')
        np.maximum.at(depth, key, height)
        loc, distance = project(receivers)
        gap = depth[loc]-distance
        weight = np.maximum(0., normals@axes[2])
        hit += weight*(gap>1.9)
        total += weight
    return hit/np.maximum(total, .1)


def bake_finish(chunks):
    use = (1,2,3,4,20,21,22,23)
    points = np.vstack([chunks[i][0]["position"] for i in use]).astype('f')/50.
    normals = np.vstack([chunks[i][0]["normal"] for i in use]).astype('f')/32767.
    occ = shelter(sample_panels(chunks), points, normals)
    x, y, z = points.T
    # Variations are attached to the rest mesh and repeat in either LOD.
    wave = (.28*np.sin(.099*x-.018*z+.16*y)+.14*np.sin(.81*x+.17*y-.49*z)
            + .34*np.cos(.057*x+.028*y-.045*z)+.24*np.sin(2.*x+.3*y+.62*z))
    dust = np.clip((112.-z)/93.,0.,1.)*(.72+.28*wave)
    light = (1.-.65*occ)*(1.+.16*wave)*(.95+.07*normals[:, 2])
    surface = np.vstack([chunks[i][0]["surface"] for i in use]).astype(float)/255.
    colour = surface[:, :3]**2
    # Damp, dark wheels retain their rubber sidewalls through the dust.
    grime = np.minimum(.13, dust*.135)*np.clip(surface[:, 3]*2.2-.5, 0.,1.)
    paint = (surface[:, 4]<.39) & (surface[:, 3]>.38) & (colour[:, 1]>.04)
    colour[paint] *= np.array([.84,.86,.72])
    colour = colour*(1.-grime[:, None]) + grime[:, None]*np.array([.113,.082,.046])
    colour *= light[:, None]
    surface[:, :3] = np.sqrt(np.maximum(0., colour))
    surface[:, 3] += .07*dust+.037*wave
    packed = np.rint(np.clip(surface,0.,1.)*255.).astype('u1')
    cursor = 0
    for i in use:
        v, _ = chunks[i]
        v["surface"] = packed[cursor:cursor+len(v)]
        cursor += len(v)
