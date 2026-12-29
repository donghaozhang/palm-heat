"""The cabin of the Solano LM (palm.CarSurface): hide on its seats, with flutes, sewn straps and seams, and a soft black skin with top stitching on the dashboard and the tunnel.
All of it is drawn here: no source pictures. The seats, the dashboard and the tunnel are rounded boxes, each laid out as a cross of six squares on the whole picture, so what is drawn on
a square is on that side of every box: Z the top of a cushion, of the dashboard and of the tunnel, X the side of a backrest one leans on, x the side of the dashboard one looks at.
The black slot has pieces without any layout as well, round the doors and outside: all of those read the very corner of the picture, which is left flat and black.
One file for the game, Solano.phb, packed as Calima.phb is (calima_finer.py): colour, normals (green down: this mesh was made for that) and mask (nothing, occlusion, nothing, gloss) of either.
Usage: solano_cabin.py SOLANO.PHB [PNG_DIR]   (Python 3, NumPy; Pillow for PNG_DIR)
"""
import struct
import sys
from pathlib import Path

import numpy as np

import calima_finer as C
from calima_finer import bell, blur, cells, half, noise, step

N = 2048
# Where the squares are: u and v of the corner. All are a quarter wide.
SIDE = {'x': (.375, .5), 'X': (.375, 0.), 'y': (.375, .75), 'Y': (.375, .25), 'z': (.125, .25), 'Z': (.625, .25)}
LIFT = {'seat': 1, 'trim': 8}       # dark colours are written brighter, and the tint in the game takes it back


def place(name):
    """Over the whole picture, with the dots of this square alone picked: across the car 0..1, along the piece 0..1, and which dots."""
    u0, v0 = SIDE[name]; q = (np.arange(N)+.5)/N; u, v = np.meshgrid((q-u0)*4, (q-v0)*4)
    on = (u >= 0) & (u < 1) & (v >= 0) & (v < 1)
    return (u, v, on) if name in 'zZ' else (v, u, on)       # Z, z: u goes across. X, x: v does. y, Y: v goes along, u up


def slope(h, mm):
    """Green down. mm: how large a dot is, along x and along y; both may differ from dot to dot."""
    x = (np.roll(h, -1, 1)-np.roll(h, 1, 1))/(2*mm[0]); y = (np.roll(h, -1, 0)-np.roll(h, 1, 0))/(2*mm[1])
    n = np.stack([-x, -y, np.ones_like(x)], -1)
    return n/np.linalg.norm(n, axis=-1, keepdims=True)


def stitches(off, along, pitch, thick):
    """A row of them; all in millimetres. How high, what they cover, the holes between them."""
    a = (along/pitch) % 1-.5; q = np.hypot(off, np.maximum(np.abs(a)*pitch-pitch*.30, 0))
    return np.sqrt(np.clip(1-(q/thick)**2, 0, 1)), 1-step(thick*.7, thick*1.15, q), bell(np.hypot(off, (np.abs(a)-.5)*pitch), thick*.8)


HIDE = np.array([.150, .0735, .0315]); CORD = np.array([.42, .33, .20]); BAND = np.array([.0215, .0225, .0255]); BLUE = np.array([.013, .085, .36])


def seat():
    s = (N, N); mx = np.full(s, 1.0); my = np.full(s, .96)              # a cushion is 48 across by 50 cm
    _, _, back = place('X'); mx[back] = 1.19; my[back] = .87            # a backrest 61 up by 45 across
    # Hide all over, the parts that no box shows as well, so the smaller sizes have nothing to bleed in.
    e = cells(s, 520, 520)*.98; groove = 1-step(.1, 1.7, e); slow = noise(s, 60, 60); worn = step(-.2, 1.7, noise(s, 40, 40)+.35*slow)
    h = -.30*groove+.55*slow; lum = (1+.05*np.clip(slow, -2, 2))*(1-.30*groove)*(1+.08*worn); gloss = .40+.07*worn-.12*groove; ao = 1-.25*groove
    col = lum[..., None]*HIDE
    for name in 'XZ':
        w, l, on = place(name); wide, long_ = (446., 610.) if name == 'X' else (463., 490.); x = np.abs(w-.5)*wide; edge = np.minimum(l, 1-l)*long_
        inside = on*(1-step(-1., 1., x-88))*step(27, 29, edge)                 # what is fluted: 176 mm across, up to a seam at either end
        f = (x/29.33+.5) % 1-.5; flute = np.sqrt(np.clip(1-(2*f)**2, 0, 1)); valley = 1-step(.0, 2.6, (.5-np.abs(f))*29.33)
        h = h+inside*(3.6*flute-3.6); lum = 1-inside*(.50*valley); col = col*lum[..., None]*(1+.10*inside[..., None]); ao = ao*(1-.45*inside*valley); gloss = gloss-.05*inside*valley
        # A sewn-on strap beside it on either side, 44 mm wide: ribs across, a blue thread down the middle, a row of stitches along both edges.
        b = x-114; strap = on*(1-step(-.7, .7, np.abs(b)-22)); rib = .5+.5*np.sin(l*long_/3.1*2*np.pi); tooth = .5+.5*np.sin(b/2.2*2*np.pi); selvage = step(17.6, 18.6, np.abs(b))
        weave = (.62+.38*rib*(1-selvage))*(.86+.14*tooth); line = 1-step(1.6, 2.6, np.abs(b))
        cloth = weave[..., None]*(BAND*(1+.5*selvage[..., None])*(1-line[..., None])+BLUE*line[..., None])
        t, st, hole = stitches(np.abs(b)-18.6, l*long_, 9., .95); cloth = cloth*(1-st[..., None])+st[..., None]*(.55+.45*t)[..., None]*CORD*.55
        k = strap[..., None]; col = col*(1-k)+cloth*k; h = h*(1-strap)+strap*(1.2+.34*rib*(1-selvage)+.10*tooth+.55*t); gloss = gloss*(1-strap)+strap*(.24+.05*selvage); ao = ao*(1-strap)+strap*(.72+.28*rib)
        rim = on*bell(np.abs(np.abs(b)-22.8), 1.3); col = col*(1-.42*rim)[..., None]; ao = ao*(1-.3*rim)
        # The seams: beside the bolsters, with cord on both sides, and across both ends of the flutes.
        for off, along, where in ((x-160, l*long_, on), (edge-28, w*wide, on*(x < 92))):
            crease = bell(off, 1.5); col = col*(1-.55*crease*where)[..., None]; h = h-1.5*crease*where; ao = ao*(1-.4*crease*where)
            for d in (-5.2, 5.2):
                t, st, hole = stitches(off-d, along, 7.2, .95); st = st*where; hole = hole*where*(1-st)
                col = col*(1-.45*hole)[..., None]*(1-st[..., None])+st[..., None]*(.55+.45*t)[..., None]*CORD; h = h*(1-st)+st*(h+.55*t)-.4*hole; gloss = gloss*(1-st)+.34*st
        # Where one slides in and leans, the hide is polished and a little pale: the bolsters, most on their crest.
        rub = on*bell(x-196, 24)*np.clip(.55+.35*noise(s, 34, 34), 0, 1); col = col*(1+.20*rub)[..., None]+.004*rub[..., None]; gloss = gloss+.10*rub
        fold = on*step(162, 176, x)*bell(noise(s, 16, 7) if name == 'X' else noise(s, 7, 16), .07)*step(.5, 1.5, noise(s, 50, 50)); h = h-.30*fold; col = col*(1-.16*fold)[..., None]
    return slope(h, (mx, my)), col, np.clip(ao, 0, 1), np.clip(gloss, .12, .75)


def trim():
    s = (N, N); mx = np.full(s, 1.); my = np.full(s, 1.); slow = noise(s, 50, 50); fine = noise(s, 1.5, 1.5)
    h = .10*slow+.012*fine; lum = 1+.05*np.clip(slow, -2, 2)+.035*fine; gloss = .30+.022*slow+.012*fine; ao = np.ones(s); col = lum[..., None]*np.array([.0140, .0139, .0143])
    for name in 'xXyYzZ':
        # The boxes are of all lengths, so this counts in dots: a seam 26 from the edges of each square, a row of stitches inside of it.
        u, v, on = place(name); du, dv = np.minimum(u, 1-u)*512, np.minimum(v, 1-v)*512; d = np.minimum(du, dv); along = np.where(du < dv, v, u)*512
        crease = on*bell(d-26, 1.7); lap = on*step(24, 28, d); h = h+.5*lap-.9*crease; col = col*(1-.45*crease)[..., None]; ao = ao*(1-.4*crease)
        t, st, hole = stitches(d-35, along, 12., 1.9); st, hole = st*on, hole*on; col = col*(1-.4*hole)[..., None]*(1-st[..., None])+st[..., None]*(.55+.45*t)[..., None]*CORD*.70
        h = h+.75*t*on-.4*hole; gloss = gloss*(1-st)+.30*st
    n = slope(h, (mx, my))
    q = np.minimum(np.arange(N), N-1-np.arange(N)); flat = (1-step(16, 24, np.hypot(*np.meshgrid(q, q))))[..., None]
    n = n*(1-flat)+flat*np.array([0., 0., 1.]); col = col*(1-flat)+flat*np.array([.00271, .00271, .00294]); f = flat[..., 0]
    return n, col, ao*(1-f)+f, np.clip(gloss, .1, .6)*(1-f)+f*.42        # rough .58, as the slot was


def pack(name, n, c, ao, g, small, png):
    """small: how often the normals are halved before; colour and mask are always half and a quarter of N."""
    for _ in range(small): n = half(n)
    out = []
    def one(part, a, kind, squeeze):
        mips = []; h, w = a.shape[:2]
        while True:
            mips.append(squeeze(a))
            if a.shape[0] == 1: break
            a = half(a)
        data = C.dds(w, h, kind, mips); out.append(data); note = ''
        if png:
            import io
            from PIL import Image
            p = np.asarray(Image.open(io.BytesIO(data)).convert('RGBA')); Image.fromarray(np.dstack([p[..., 1], 255-p[..., 3], p[..., 0]]) if part == 'mask' else p[..., :3]).save(png/f'{name}_{"arm" if part == "mask" else part}.png')
        print(f'{name}_{part} {w}x{h} {"BC1" if kind == 71 else "BC7"} {len(mips)} sizes {(len(data)-148)/1e6:.3f} MB')
    def unit(a): return a/np.maximum(np.linalg.norm(a, axis=-1, keepdims=True), 1e-6)
    lift = LIFT[name]; c = half(np.clip(c, 0, 1)); m = half(half(np.stack([ao, g], -1)))
    one('col', np.clip(c*lift, 0, 1), 71, lambda a: C.bc1(C.eight(C.srgb(a))))
    one('nor', n, 98, lambda a: C.bc7(np.dstack([C.eight(unit(a)*.5+.5), np.full(a.shape[:2], 255, np.uint8)]), 1))
    one('mask', np.stack([0*m[..., 0], m[..., 0], 0*m[..., 0], m[..., 1]], -1), 98, lambda a: C.bc7(C.eight(a), 0))
    return out


if __name__ == '__main__':
    C.rng = np.random.default_rng(1712); png = Path(sys.argv[2]) if len(sys.argv) > 2 else None; packs = []
    if png: png.mkdir(parents=True, exist_ok=True)
    for name, draw, small in (('seat', seat, 0), ('trim', trim, 1)):
        n, c, ao, g = draw(); packs += pack(name, n, c, ao, g, small, png)
        for side, (u, v) in SIDE.items():
            box = np.s_[int(v*N):int((v+.25)*N), int(u*N):int((u+.25)*N)]; print('  ', name, side, 'mean colour (light)', np.round(c[box].mean((0, 1)), 4).tolist())
    Path(sys.argv[1]).write_bytes(struct.pack('<4sI', b'PHB1', len(packs))+b''.join(struct.pack('<I', len(p))+p for p in packs))
    print('%d pictures, on the card %.3f MB' % (len(packs), sum(len(p)-148 for p in packs)/1e6))
