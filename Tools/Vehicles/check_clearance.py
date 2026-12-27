"""Check actual Calima tyre and rim triangles against the three body shells.

Run in Blender background mode. Pass the packed asset after --. Positions and
travel are centimetres. This samples undamaged suspension configurations, not
the deformation of a vehicle after a collision.
"""
import math
from pathlib import Path
import sys

from mathutils import Matrix
from mathutils.bvhtree import BVHTree
import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_calima import decode, require


def rotate(axis, angle):
    return np.asarray(Matrix.Rotation(math.radians(angle), 3, axis))


def surface(piece, lod, materials=None):
    center, sections = piece
    points, triangles = [], []
    start = 0
    for slot in (materials or sections):
        vertices, levels = sections[slot]
        index = levels[lod].astype(np.int32)
        # Discard unused high-detail vertices in a simplified wheel.
        active, compact = np.unique(index.ravel(), return_inverse=True)
        points.append(vertices[active, :3] * [-1., -1., 1.])
        triangles.append(compact.reshape(-1, 3) + start)
        start += len(active)
    return center, np.vstack(points), np.vstack(triangles).tolist()


def tree(xyz, triangles):
    return BVHTree.FromPolygons(xyz.tolist(), triangles, all_triangles=True, epsilon=0.)


def poses(front):
    angles = (-29, -22, -16, -12, -7, 0, 7, 12, 16, 22, 29) if front else (0,)
    for lift in (-9.25, -9., -6., -3., 0., 4., 6.5, 7.6, 8.5):
        for steer in angles:
            for roll, pitch in ((0., 0.), (3., 1.5), (-3., -1.5), (3., -1.5), (-3., 1.5),
                                (0., 3.5), (0., -3.5), (3.5, 0.), (-3.5, 0.)):
                for spin in (0., 4.1):
                    yield lift, steer, roll, pitch, spin


def sweep(pieces, shell, lod):
    count, contacts, first = 0, 0, None
    hubs = np.asarray([p[0] for p in pieces[3:7]])
    track = np.abs(hubs[:, 1]).mean()
    for k in (3, 4, 5, 6):
        along = hubs[:2, 0].mean() if k < 5 else hubs[2:, 0].mean()
        across = track if k % 2 == 0 else -track
        hub, vertices, triangles = surface(pieces[k], lod, (18, 19))
        for pose in poses(k < 5):
            lift, steer, roll, pitch, spin = pose
            axle = rotate('Z', steer) @ rotate('Y', spin)
            # Match FPalmRideBody::CornerZ and the inverse ModelRoot
            # transform. The body pivots at axle height. A grounded wheel
            # stays upright and its centre shifts slightly as the body dips.
            frame = rotate('X', roll) @ rotate('Y', pitch)
            seat = along*math.tan(math.radians(pitch)) - across*math.tan(math.radians(roll))
            center = [hub[0], hub[1], seat + lift]
            points = (vertices @ axle.T + center) @ frame.T + [0., 0., hub[2]]
            if shell.overlap(tree(points, triangles)):
                contacts += 1
                first = first or (k, pose)
            count += 1
    return count, contacts, first


def doors(pieces, shell, lod):
    # With the short link unseated, both doors must clear the body for the
    # entire opening arc. The closed seal itself intentionally touches.
    samples = 0
    for k, side in ((1, -1), (2, 1)):
        pivot, points, triangles = surface(pieces[k], lod)
        released = pivot + [0., side*2., .8]
        for half in range(4, 133):
            angle = half/2
            xyz = points @ rotate('Z', -angle*side).T + released
            hits = shell.overlap(tree(xyz, triangles))
            require(not hits, f'Door {k}, LOD {lod} touches at {angle} degrees')
            samples += 1
    return samples


def check(filename):
    pieces, _, _ = decode(filename)
    total, failed, opened = 0, 0, 0
    for lod in (0, 1, 2):
        center, points, triangles = surface(pieces[0], lod)
        shell = tree(points + center, triangles)
        opened += doors(pieces, shell, lod)
        # Test the tyre topology actually packed at each distance.
        count, bad, first = sweep(pieces, shell, lod)
        print(f'distance={lod} poses={count} contacts={bad} first={first}', flush=True)
        require(count == 3888, 'Incomplete wheel sweep')
        failed += bad
        total += count
    require(total == 11664 and failed == 0, f'{failed} contacts for {total} wheel poses')
    require(opened == 774, 'Incomplete door sweep')
    print(f'Calima travel verified for {total} wheel and {opened} door poses')


if __name__ == '__main__':
    check(sys.argv[sys.argv.index('--')+1])
