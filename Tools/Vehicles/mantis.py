"""Bake or verify the original Mantis 07 practice exhibit. Python + NumPy.

    python3 Tools/Vehicles/mantis.py verify
    python3 Tools/Vehicles/mantis.py bake --out /tmp/Mantis07.phr
"""

import argparse
from pathlib import Path
import struct
import zlib

import numpy as np

from coach import LAYOUT, require
from mantis_body import hull
from mantis_break import Break
from mantis_crown import crown
from mantis_finish import bake_finish
from mantis_metal import (
    AXLE, BOTH, CHAIN, COAL, DAWN, GUM, INK, NUT, UP, X, Y, Steel, tint,
)
from mantis_treads import running_gear
from mantis_trim import livery

ASSET = Path(__file__).resolve().parents[2] / "Resources/PalmDetail/Mantis07.phr"
STONE = (.218, .212, .188, .79, .035)


def stand():
    g = Steel()
    for i in range(4):
        high = -13.*i
        g.block(UP*(high-26.), (377.+16.*i, 242.+16.*i, 26.),
                tint(STONE, .75+.05*i), skip=(-3,))
        for s in BOTH:
            n = s*Y
            g.card(n*(239.+i*16.) + UP*(high+.075), X*(374.+16.*i), n*1.1, CHAIN, UP)
            g.card(X*s*(374.+i*16.) + UP*(high+.075), n*(240.+16.*i), X*1.1, CHAIN, UP)
    rng = np.random.default_rng(3200)
    for i in range(8):
        for j in range(6):
            x, y = (i-3.5)*93., (j-2.5)*79.1
            p = X*x+Y*y+UP*.09
            under = max(0., min(1., (334.-abs(x))/83., (204.-abs(y))/69.))
            g.card(p, X*46.29, Y*39.31, tint(STONE, rng.uniform(.89, 1.)*(1.-under*.87)), UP)
    # Greased skid beds and expansion grooves. Collision uses the four
    # stair treads, not individual bolt heads, and remains at Z=0.
    for s in BOTH:
        n = Y*s
        g.card(n*130.+UP*.16, X*325., n*36., GUM, UP)
        g.card(n*130.+UP*.21, X*320., n*31.6, AXLE, UP)
        for i in BOTH:
            g.card(n*(130.+33*i)+UP*.27, X*321., n*.72, NUT, UP)
        for i in range(-13, 14):
            g.card(n*130.+X*(23.*i)+UP*.29, X*.42, n*32., INK, UP)
        for j in range(-5, 6):
            g.card(X*(65.*j)+n*210.+UP*.23, X*30., n*.81, DAWN, UP)
        for k in BOTH:
            u = X*k
            g.card(u*332.+n*207.+UP*.28, u*32., n*12., CHAIN, UP)
            for i in (-2, -1, 0, 1, 2):
                g.card(u*(332.+i*11.)+n*207.+UP*.32, u*2.92, n*10.+u*4., DAWN, UP)
            drain = X*345.*k+n*94.+UP*.23
            g.card(drain, u*11., n*63., AXLE, UP)
            for j in range(-8, 9):
                g.card(drain+n*(j*7.1)+UP*.057, u*9., n*2.51, COAL, UP)
    return g


def chip():
    g = Steel()
    edge = np.array([[-4.,-.9,.5], [-2.,-2.8,0.], [2.6,-2.,-.51],
                     [4.,.5,.17], [1.1,2.3,.7], [-3.8,1.6,.34]])
    for i in range(len(edge)):
        p, q = edge[i-1], edge[i]
        g.poly([p,q,UP*.36], CHAIN, UP)
        g.poly([p,q,-UP*.96], NUT, -UP)
    return g


def parts(near):
    halves = []
    for sign in BOTH:
        cut = Break(sign, near)
        hull(cut)
        crown(cut)
        running_gear(cut)
        livery(cut)
        if near:
            cut.insides()
        halves.append(cut)
    # Verify the samples after quantisation at both levels. The interiors
    # may differ, but a crack must not exist before a strike.
    a, b = halves
    require(len(a.mates) == len(b.mates) >= 20, "fracture stations")
    for i, (u, v) in enumerate(zip(a.mates, b.mates)):
        require(np.array_equal(np.rint(u*50.), np.rint(v*50.)), f"unmatched edges {i}")
    return halves


def bake():
    a, b = parts(True)
    c, d = parts(False)
    chunks = [stand(), a.skin, b.skin, a.track, b.track, a.open, b.open, chip()]
    for i in range(6):
        chunks += [a.lines[i], b.lines[i]]
    chunks += [c.skin, d.skin, c.track, d.track]
    data = b"".join(t.finish() for t in chunks)
    buf = bytearray(struct.pack("<4sII", b"PHR1", len(chunks), zlib.crc32(data)) + data)
    bake_finish(unpack(buf))
    struct.pack_into("<I", buf, 8, zlib.crc32(buf[12:]))
    return bytes(buf)


def unpack(data):
    require(12 < len(data) <= 12*1024*1024, "size")
    magic, count, checksum = struct.unpack_from("<4sII", data)
    require(magic == b"PHR1" and count == 24, "header")
    require(zlib.crc32(data[12:]) == checksum, "crc")
    chunks = []
    at = 12
    for i in range(count):
        require(at+12 <= len(data), "panel header")
        nv, ni, spare = struct.unpack_from("<III", data, at)
        require(3 <= nv <= 65535 and 3 <= ni <= 393216 and ni%3 == spare == 0, "dimensions")
        at += 12
        end = at + nv*17 + ni*2
        require(end <= len(data), "truncated panel")
        vertices = np.frombuffer(data, LAYOUT, nv, at)
        idx = np.frombuffer(data, "<u2", ni, at+nv*17).reshape(-1, 3)
        p = vertices["position"].astype(float)
        n = vertices["normal"].astype(float)/32767.
        require(np.max(idx)<nv, f"index {i}")
        require(np.min(p[:, 0])>=-22600 and np.max(p[:, 0])<=30000 and
                np.max(abs(p[:, 1]))<=17000 and np.min(p[:, 2])>=-5500 and
                np.max(p[:, 2])<=21500, f"bounds {i}")
        require(np.max(abs((n**2).sum(1)-1.))<=.01, f"normals {i}")
        a, b, c = np.moveaxis(p[idx], 1, 0)
        require(np.min(np.linalg.norm(np.cross(c-a,b-a),axis=1))>2., f"collapsed face {i}")
        if 8 <= i < 20:
            require(np.all(vertices["surface"][:, 3:]==128), f"hot UV {i}")
        if i>=20:
            require(len(idx)<len(chunks[i-19][1]), "distance level")
        chunks.append((vertices, idx))
        at = end
    require(at==len(data), "trailing bytes")
    return chunks


def verify(data):
    chunks = unpack(data)
    near = sum(len(x[1]) for x in chunks[:5])
    far = len(chunks[0][1])+sum(len(x[1]) for x in chunks[20:])
    inside = sum(len(x[1]) for x in chunks[5:7])
    for i in [1, 3, 5, 20, 22]:
        left = chunks[i][0]["position"][:, 0]
        right = chunks[i+1][0]["position"][:, 0]
        # With the two assemblies at rest, no centre metal is joined
        # across the air channel. Even the projecting strands have room.
        require(float(right.min()-left.max())/50.+43. > 10., f"blocked channel {i}")
    for i in (3, 4, 22, 23):
        p = chunks[i][0]["position"].astype(float)/50.
        require(-.5 <= p[:, 2].min() < 1.5 and np.max(abs(p[:, 1]))<159., f"track contact {i}")
    return f"{len(data)} bytes, {near} close, {far} street, {inside} fracture triangles"


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("action", choices=["bake", "verify"])
    ap.add_argument("--out", type=Path, default=ASSET)
    args = ap.parse_args()
    buf = bake() if args.action=="bake" else args.out.read_bytes()
    print(verify(buf))
    if args.action=="bake":
        args.out.write_bytes(buf)
