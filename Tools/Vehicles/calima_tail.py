"""Original tail hardware of the Calima: louvred panel, light blade, tail pipes, diffuser blades, letters.
Everything is swept over the skin of Calima.phv, so run it again whenever the body is rebuilt.
Usage: python3 calima_tail.py Calima.phv CalimaTail.pht        (Python 3.11+ and NumPy)

PHT1: magic, raw size, CRC-32, then zlib data: section count and, for each section, the finish, the number of
vertices, three index counts (every distance shows the first so many of one list), 12 floats a vertex as in PHV1, indices.
"""
import argparse
import struct
import zlib
from pathlib import Path

import numpy as np

SHELL = (10, 11)                      # finishes of the outer skin
MATT, GLOSS, LAMP, PIPE, CHROME, BLADE = 2, 10, 13, 22, 23, 24      # 22 to 24 exist only in this file
CELL = .5                             # centimetres of the depth picture
SOLID = {'C': [[(1, .85), (.75, 1), (.25, 1), (0, .8), (0, .2), (.25, 0), (.75, 0), (1, .15)]],
         'A': [[(0, 0), (.5, 1), (1, 0)], [(.2, .34), (.8, .34)]],
         'L': [[(0, 1), (0, 0), (.9, 0)]],
         'I': [[(.5, 1), (.5, 0)]],
         'M': [[(0, 0), (.08, 1), (.5, .3), (.92, 1), (1, 0)]]}


def body(path):
    packed = Path(path).read_bytes()
    raw = zlib.decompress(packed[12:])
    pictures, finishes, _ = struct.unpack_from('<III', raw, 384)
    at = 396
    for _ in range(pictures):
        _, w, h = struct.unpack_from('<III', raw, at)
        at += 12 + 3*w*h
    at += 44*finishes
    sections = struct.unpack_from('<3fI', raw, at)[3]
    at += 16
    for _ in range(sections):
        finish, count, a, b, c = struct.unpack_from('<II3I', raw, at)
        at += 20
        v = np.frombuffer(raw, '<f4', count*12, at).reshape(-1, 12)
        at += count*48
        i = np.frombuffer(raw, '<u2', a, at).reshape(-1, 3).astype(int)
        at += 2*(a+b+c)
        if finish in SHELL:
            yield (v[:, :3]*[-1, -1, 1])[i]


class Skin:
    """How far back the tail reaches at a place (y, z)."""
    def __init__(self, path):
        self.depth = np.full((280, 440), np.inf)
        for tris in body(path):
            for p in tris[(tris[:, :, 0] < -150).all(1)]:
                u, v = (p[:, 1]+110)/CELL, p[:, 2]/CELL
                lo, hi = np.maximum(np.ceil([u.min(), v.min()]).astype(int), 0), np.floor([u.max(), v.max()]).astype(int)
                x, y = np.meshgrid(np.arange(lo[0], min(hi[0], 439)+1), np.arange(lo[1], min(hi[1], 279)+1))
                area = (u[1]-u[0])*(v[2]-v[0])-(u[2]-u[0])*(v[1]-v[0])
                if not x.size or abs(area) < 1.e-9:
                    continue
                b = ((x-u[0])*(v[2]-v[0])-(u[2]-u[0])*(y-v[0]))/area
                c = ((u[1]-u[0])*(y-v[0])-(x-u[0])*(v[1]-v[0]))/area
                inside = (b >= -1e-6) & (c >= -1e-6) & (b+c <= 1+1e-6)
                d = (1-b-c)*p[0, 0]+b*p[1, 0]+c*p[2, 0]
                self.depth[y[inside], x[inside]] = np.minimum(self.depth[y[inside], x[inside]], d[inside])

    def __call__(self, y, z):
        u, v = (abs(np.asarray(y, float))+110)/CELL, np.asarray(z, float)/CELL
        i, j = np.floor(u).astype(int), np.floor(v).astype(int)
        a, b = u-i, v-j
        d = self.depth
        out = (1-b)*((1-a)*d[j, i]+a*d[j, i+1])+b*((1-a)*d[j+1, i]+a*d[j+1, i+1])
        if not np.isfinite(out).all():
            raise ValueError('Beside the skin')
        return out


class Kit:
    def __init__(self, skin):
        self.skin, self.sections, self.far = skin, {}, {}

    def grid(self, finish, points, out):
        """A sheet of rows and columns. out: somewhere on the side it is seen from, for the whole or for each quad."""
        r, c = points.shape[:2]
        down, over = np.gradient(points, axis=0), np.gradient(points, axis=1)
        n = np.cross(down, over)
        lost = np.linalg.norm(over, axis=2) < 1.e-6             # the middle of a fan
        n[lost] = n[~lost][0]
        over[lost] = down[lost]
        n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1.e-9)
        if (n*out).sum() < 0:
            n = -n
        t = over-(over*n).sum(2, keepdims=True)*n
        t /= np.maximum(np.linalg.norm(t, axis=2, keepdims=True), 1.e-9)
        p, n, t = points.reshape(-1, 3), n.reshape(-1, 3), t.reshape(-1, 3)
        turn = np.array([-1, -1, 1])
        uv = np.column_stack((np.full(len(p), .965), np.clip(p[:, 2]/138, .015, .985)))
        k = np.arange(r*c).reshape(r, c)
        tri = np.concatenate([np.stack([k[:-1, :-1], k[:-1, 1:], k[1:, :-1]], 2).reshape(-1, 3),
                              np.stack([k[:-1, 1:], k[1:, 1:], k[1:, :-1]], 2).reshape(-1, 3)])
        g = np.cross(p[tri[:, 1]]-p[tri[:, 0]], p[tri[:, 2]]-p[tri[:, 0]])
        keep = np.linalg.norm(g, axis=1) > 1.e-6
        flip = (g*n[tri[:, 0]]).sum(1) > 0           # the engine takes the other hand
        tri[flip] = tri[flip][:, [0, 2, 1]]
        verts, tris = self.sections.setdefault(finish, ([], []))
        tris.append(tri[keep]+sum(map(len, verts)))
        verts.append(np.column_stack((p*turn, n*turn, t*turn, np.ones(len(p)), uv)))

    def distant(self):
        """What there is so far stays to the last distance."""
        self.far = {f: sum(map(len, t)) for f, (_, t) in self.sections.items()}

    def strip(self, finish, path, half, high, bevel=.25, low=-.8, base=0.):
        """A flat bar along a path of (y, z) on the skin. half: one half of its width, a number or one for each point."""
        path = np.asarray(path, float)
        way = np.gradient(path, axis=0)
        way /= np.linalg.norm(way, axis=1, keepdims=True)
        side = np.column_stack((-way[:, 1], way[:, 0]))
        half = np.broadcast_to(half, len(path))
        rim = [(-1, 0, low), (-1, 0, high-bevel), (-1, bevel, high), (1, -bevel, high), (1, 0, high-bevel), (1, 0, low)]
        rows = []
        for s, inset, h in rim:
            at = path+side*(s*half+inset)[:, None]
            rows.append(np.column_stack((self.skin(at[:, 0], at[:, 1])-h-base, at)))
        mid = np.column_stack((self.skin(path[:, 0], path[:, 1]), path))
        for a, b in zip(rows, rows[1:]):
            q = np.stack((a, b))
            self.grid(finish, q, q-mid+[-.4, 0, 0])
        for end, sign in ((0, -1), (-1, 1)):
            cap = np.array([[rows[0][end], rows[5][end]], [rows[1][end], rows[4][end]], [rows[2][end], rows[3][end]]])
            self.grid(finish, cap, np.array([0, *way[end]])*sign)

    def ring(self, finish, y, z, rings, sides=28):
        """Round about an axis that points back. rings: (radius, place along x); a sharp edge between any two."""
        a = np.linspace(0, 2*np.pi, sides+1)
        for (r0, x0), (r1, x1), look in rings:
            q = np.stack([np.column_stack((np.full(len(a), x), y+r*np.cos(a), z+r*np.sin(a))) for r, x in ((r0, x0), (r1, x1))])
            out = np.zeros_like(q)
            out[..., 0] = look[0]
            out[..., 1], out[..., 2] = look[1]*np.cos(a), look[1]*np.sin(a)
            self.grid(finish, q, out)

    def blade(self, finish, y, outline, thick):
        """A plate that stands along the car. outline: convex points (x, z)."""
        o = np.array(outline, float)
        m = o.mean(0)
        for s in (-1, 1):
            q = np.stack([np.column_stack((e[:, 0], np.full(len(e), y+s*thick), e[:, 1])) for e in (np.vstack((o, o[:1])), np.tile(m, (len(o)+1, 1)))])
            self.grid(finish, q, np.array([0, s, 0]))
        for a, b in zip(o, np.roll(o, -1, 0)):
            q = np.array([[[p[0], y+s*thick, p[1]] for p in (a, b)] for s in (-1, 1)])
            mid = (a+b)/2-m
            self.grid(finish, q, np.array([mid[0], 0, mid[1]]))

    def write(self):
        raw = bytearray(struct.pack('<I', len(self.sections)))
        for finish, (v, t) in sorted(self.sections.items()):
            far = self.far.get(finish, 0) or sum(map(len, t))
            v, t = np.concatenate(v).astype('<f4'), np.concatenate(t).astype('<u2')
            if len(v) > 20000 or not np.isfinite(v).all():
                raise ValueError(finish)
            print('finish', finish, 'points', len(v), 'faces', len(t), 'far', far)
            raw += struct.pack('<II3I', finish, len(v), 3*len(t), 3*len(t), 3*far) + v.tobytes() + t.tobytes()
        return struct.pack('<4sII', b'PHT1', len(raw), zlib.crc32(raw)) + zlib.compress(raw, 9)


def line(a, b, n=33):
    return np.linspace(a, b, n)


def build(path):
    kit = Kit(Skin(path))
    # The light blade in its dark channel, from one shoulder to the other, a little higher outside.
    y = line(-85, 85, 69)
    z = 86.5+4.6*(abs(y)/85)**3
    kit.strip(MATT, np.column_stack((y, z)), 2.7-.9*(abs(y)/85)**4, .35)
    kit.strip(LAMP, np.column_stack((y, z))[2:-2], .82, 1.05, .3)
    # The panel under it: wider above than below.
    zs = line(56.6, 80.4, 9)
    wide = 56+9*(zs-56.6)/23.8
    skin = kit.skin
    u = line(-1, 1, 37)
    face = np.stack([np.column_stack((skin(u*w, np.full(37, h))-.4, u*w, np.full(37, h))) for h, w in zip(zs, wide)])
    kit.grid(MATT, face, np.array([-1, 0, 0]))
    for s in (-1, 1):                        # its frame
        kit.strip(GLOSS, np.column_stack((s*wide, zs)), .75, 1.3, .35)
    for h in (56.6, 80.4):
        w = np.interp(h, zs, wide)
        kit.strip(GLOSS, np.column_stack((line(-w, w, 37), np.full(37, h))), .75, 1.3, .35)
    # Two pipes on each side in one housing.
    for s in (-1, 1):
        kit.strip(MATT, np.column_stack((s*line(29.5, 58.5, 11), np.full(11, 35.5))), 7.2, .45, .3)
        for m in (37.4, 50.6):
            back = float(skin(s*m, 35.5))
            tip = back-4.6
            kit.ring(PIPE, s*m, 35.5, [((5.35, back+1), (5.35, tip+.5), (0, 1)), ((5.35, tip+.5), (5.05, tip), (-1, 1)),
                                       ((5.05, tip), (4.65, tip), (-1, 0)), ((4.65, tip), (4.5, back-.8), (0, -1))])
            kit.ring(MATT, s*m, 35.5, [((4.5, back-.8), (0.01, back-.7), (-1, 0))], 20)
    kit.distant()
    for h in line(60.7, 76.3, 5):             # the louvres
        w = np.interp(h, zs, wide)-.5
        kit.strip(GLOSS, np.column_stack((line(-w, w, 33), np.full(33, h))), .95, 1.9, .5)
    for m in (-61, -26, -13, 0, 13, 26, 61):  # what steers the air under the tail
        x = float(skin(m, 24.))
        kit.blade(BLADE, m, [(x+.6, 26.5), (x-1.5, 24), (x-3.2, 11.6), (x+26, 10.2), (x+26, 17.)], .55)
    for s in (-1, 1):                         # reflectors at the corners of the bumper
        kit.strip(MATT, np.column_stack((s*np.full(7, 88.), line(53, 67, 7))), 1.7, .3, .2)
        kit.strip(LAMP, np.column_stack((s*np.full(7, 88.), line(53.8, 66.2, 7))), .95, .7, .25)
    # The name, drawn with one pen.
    word, tall, broad, step = 'CALIMA', 4.3, 3.7, 8.6
    for n, letter in enumerate(word):
        left = (n-(len(word)-1)/2)*step-broad/2
        for stroke in SOLID[letter]:
            for a, b in zip(stroke, stroke[1:]):
                p = line(np.array(a), np.array(b), 3)
                way = (p[-1]-p[0])*[broad, tall]
                over = .3*way/np.linalg.norm(way)
                at = p*[broad, tall]+[left, 94.6]+np.array([-over, 0*over, over])
                # Read from behind the car, where its right (+Y) is on the right.
                kit.strip(CHROME, at, .36, .55, .14, -.4)
    return kit


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_argument('body', type=Path)
    cli.add_argument('out', type=Path)
    args = cli.parse_args()
    args.out.write_bytes(build(args.body).write())
    print(args.out.stat().st_size, 'bytes')
