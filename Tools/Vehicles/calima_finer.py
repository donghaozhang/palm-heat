"""Finer surfaces for the Calima R (palm.CarSurface): hide, quilted hide, the pebbled hide of the dashboard, the tweed of the doors, and the rubber of the tyres.
All of it is drawn here, letters too: no source pictures, no fonts. One file for the game, Calima.phb: for each picture its DDS, packed for the graphics card with every smaller size:
colours in BC1; normals (green up) and masks (nothing, occlusion, nothing, gloss) in BC7. The tyres come three times: at rest, smeared half as far as from one block to the next, and past that.
Usage: calima_finer.py CALIMA.PHB [PNG_DIR]   (Python 3, NumPy; Pillow for PNG_DIR, the same pictures unpacked again)
"""
import struct
import sys
from pathlib import Path

import numpy as np

rng = np.random.default_rng(1228)


def blur(a, sx, sy):
    y = np.fft.fftfreq(a.shape[0])[:, None]; x = np.fft.rfftfreq(a.shape[1])[None]
    return np.fft.irfft2(np.fft.rfft2(a)*np.exp(-2*np.pi**2*((sx*x)**2+(sy*y)**2)), a.shape)


def noise(shape, sx, sy):
    a = blur(rng.standard_normal(shape), sx, sy)
    return (a-a.mean())/a.std()


def step(a, b, x):
    t = np.clip((x-a)/(b-a), 0, 1)
    return t*t*(3-2*t)


def bell(x, s):
    return np.exp(-(x/s)**2)


def cells(shape, ny, nx):
    """How far a dot is from the border between the two nearest of a jittered grid of points, in dots. It repeats."""
    h, w = shape
    py = (np.arange(ny)[:, None]+rng.uniform(.1, .9, (ny, nx)))*h/ny; px = (np.arange(nx)[None]+rng.uniform(.1, .9, (ny, nx)))*w/nx
    y, x = np.mgrid[:h, :w]+.5; cy = (y*ny/h).astype(int); cx = (x*nx/w).astype(int)
    one = np.full(shape, 1e9); two = one.copy()
    for j in range(-2, 3):
        for i in range(-2, 3):
            a, b = (cy+j) % ny, (cx+i) % nx
            dx = np.abs(px[a, b]-x); dy = np.abs(py[a, b]-y); d = np.hypot(np.minimum(dx, w-dx), np.minimum(dy, h-dy))
            two = np.minimum(np.maximum(one, d), two); one = np.minimum(one, d)
    return two-one


def normal(h, mx, my):
    x = (np.roll(h, -1, 1)-np.roll(h, 1, 1))/(2*mx); y = (np.roll(h, -1, 0)-np.roll(h, 1, 0))/(2*my)
    n = np.stack([-x, y, np.ones_like(x)], -1)
    return n/np.linalg.norm(n, axis=-1, keepdims=True)


def thread(off, along, long, thick):
    """One stitch: off from its line, along from its middle, in millimetres. How high (0..1), what it covers, the holes at its ends."""
    q = np.hypot(off, np.maximum(np.abs(along)-long, 0))
    top = np.sqrt(np.clip(1-(q/thick)**2, 0, 1))*(1-.35*(along/(long+thick))**2)
    twist = .5+.5*np.sin((along+off*1.1)/1.25*2*np.pi)
    hole = bell(np.hypot(off, np.abs(along)-long-thick-.25), .95)
    return top*(.88+.12*twist), step(-.28, .28, thick-q), hole, twist


def shade(base, *parts):
    m = 1.
    for p in parts: m = m*p
    return m[..., None]*np.array(base)


def hide():
    """29.4 by 58.3 cm of plain hide that repeats both ways: grain, pores, slack and worn places. No creases, which look like veins on a brown this warm, and no seam: the seams of the car are parts of their own."""
    H, W = 2048, 1024; mx, my = 294./W, 583./H; s = (H, W)
    slow = noise(s, 130, 130); worn = step(-.4, 1.6, noise(s, 80, 80))
    e = cells(s, 176, 88)*mx; groove = 1-step(.05, 1.15, e); groove = groove*(1-.35*worn)
    pore = step(.15, .6, 9*blur((rng.random(s) > .9975).astype(float), 1.3, 1.3))
    h = -.42*groove+.16*np.minimum(e, 1.6)+.9*slow-.30*pore
    lum = [1+.05*np.clip(slow, -1.6, 1.6), 1+.09*worn, 1-.52*groove, 1-.35*pore]
    c = shade((.262, .0855, .0315), *lum)+worn[..., None]*np.array([.006, .0045, .003])
    g = np.clip(.44+.08*worn-.13*groove+.025*slow, .16, .78)
    return h, mx, my, c, 1-.40*groove, g


def quilt():
    """12.4 cm, on the diamonds that the cloth had: hide drawn over foam, every line sewn."""
    N = 1024; mm = 124./N; s = (N, N); y, x = np.mgrid[:N, :N]/N; a, b = (x+y)*2, (x-y)*2; one = 124./np.sqrt(8)
    da, db = np.abs((a+.5) % 1-.5), np.abs((b+.5) % 1-.5); near = np.minimum(da, db)*one; other = np.maximum(da, db)*one
    along = ((np.where(da < db, b, a)*5) % 1-.5)*one/5
    top, st, hole, twist = thread(near, along, 2.3, 1.15)
    puff = 1-np.exp(-(near/7.)**1.2); e = cells(s, 46, 46)*mm; groove = 1-step(.05, 1.0, e)
    n = noise(s, 30, 30); fold = bell(n, .11)*step(0., 1.1, noise(s, 60, 60)+.4)*np.exp(-near/12.)
    pinch = noise(s, 12, 12)*np.exp(-near/5.)*.22
    h = 5.6*puff-.9*bell(near, 1.5)-.22*groove-.5*fold+pinch
    h = h*(1-st)+st*(.25+1.1*top)-.6*hole*(1-st)
    c = shade((.105, .0735, .0565), .30+.70*puff, 1-.36*groove, 1-.45*fold, 1-.55*bell(near, 2.2), 1-.5*hole, 1+.06*noise(s, 90, 90))
    c = c*(1-st[..., None])+st[..., None]*(.72+.28*twist)[..., None]*np.array([.66, .215, .066])
    g = np.clip(.34+.26*puff-.10*groove-.08*fold, .16, .74)*(1-st)+st*.38
    return h, mm, mm, c, (.45+.55*puff)*(1-.3*groove)*(1-.4*hole), g


def dash():
    """20.8 cm: a black hide with large pebbles, satin on top and dull between."""
    N = 1024; mm = 208./N; s = (N, N); e = cells(s, 50, 50)*mm; f = cells(s, 96, 96)*mm; slow = noise(s, 130, 130)
    groove = 1-step(.08, 1.35, e); small = (1-step(.05, .8, f))*step(.2, 1.4, noise(s, 60, 60)+.6); dome = np.minimum(e, 2.2)/2.2
    h = -.50*groove+.42*dome-.14*small+.5*slow
    c = shade((.0500, .0478, .0482), 1-.66*groove, 1-.22*small, .84+.22*dome, 1+.09*np.clip(slow, -1.6, 1.6))
    return h, mm, mm, c, (1-.45*groove)*(1-.15*small), np.clip(.30+.15*dome-.16*groove-.04*small, .1, .6)


def tweed():
    """20.8 cm: a herringbone of thick yarn, columns of 13 mm, a light yarn beside a dark one."""
    N = 1024; mm = 208./N; s = (N, N); y, x = np.mgrid[:N, :N]+.5; col = (x//64).astype(int); xl = x % 64; way = np.where(col % 2, 1, -1)
    t = (y+way*(xl-32))/16; yarn = np.floor(t).astype(int) % 64; f = t % 1; round_ = np.sqrt(np.clip(1-(2*f-1)**2, 0, 1))
    tone = rng.normal(0, 1, (64, 16))[yarn, col]; twist = .5+.5*np.sin((xl*way*1.0-y*1.0+f*9)/7.*2*np.pi); lip = bell(np.minimum(xl, 64-xl), 2.4); fuzz = noise(s, 1.6, 1.6)
    h = .62*round_+.07*twist*round_-.35*lip+.03*fuzz
    c = shade((.084, .074, .066), np.where(yarn % 2, 1.34, .56), 1+.10*np.clip(tone, -2, 2), .30+.70*round_, 1-.35*lip, .90+.14*twist, 1+.05*fuzz)
    return h, mm, mm, c, .45+.55*round_*(1-.3*lip), np.full(s, .13)+.05*round_


# ---- rubber
# What is written on the wall, with a pen: strokes through points on a letter one wide and one high.
PEN = {'A': '00 5A A0|24 84', 'B': '00 0A 7A 98 76 05|75 93 91 70 00', 'C': 'A2 80 20 02 08 2A 8A A8', 'D': '00 0A 6A A7 A3 60 00', 'E': 'A0 00 0A AA|05 75', 'F': '00 0A AA|05 75',
       'G': 'A8 8A 2A 08 02 20 80 A2 A5 65', 'I': '50 5A', 'K': '00 0A|AA 04|36 A0', 'L': '0A 00 A0', 'M': '00 0A 54 AA A0', 'N': '00 0A A0 AA', 'O': '20 02 08 2A 8A A8 A2 80 20',
       'P': '00 0A 7A A8 A6 74 04', 'R': '00 0A 7A A8 A6 74 04|54 A0', 'S': 'A9 8A 2A 08 26 84 A2 80 20 01', 'T': '50 5A|0A AA', 'U': '0A 02 20 80 A2 AA', 'W': '0A 20 56 80 AA', 'X': '00 AA|0A A0',
       '0': '20 02 08 2A 8A A8 A2 80 20', '1': '28 5A 50', '2': '08 2A 8A A8 A6 00 A0', '3': '0A AA 56 A4 A2 80 20 02', '4': '80 8A 03 A3', '5': 'AA 0A 06 76 A4 A2 80 20 01', '6': '9A 3A 05 02 20 80 A2 A4 85 05',
       '7': '0A AA 30', '8': '25 08 2A 8A A8 85 25 03 20 80 A3 85', '-': '25 85', ' ': ''}


def written(words, size, broad, gap, pen, x, y):
    """How much of a stroke covers a dot, 0..1. x, y: cm from the middle of the words, up; soft by a third of the pen."""
    out = np.zeros(x.shape); wide = len(words)*(broad+gap)-gap; box = (np.abs(x) < wide/2+pen) & (np.abs(y) < size/2+pen); px, py = x[box], y[box]; best = np.full(px.shape, 9.)
    for k, letter in enumerate(words):
        left = k*(broad+gap)-wide/2
        for stroke in filter(None, PEN[letter].split('|')):
            p = [(left+int(q[0], 16)/10*broad, (int(q[1], 16)/10-.5)*size) for q in stroke.split()]
            for (ax, ay), (bx, by) in zip(p, p[1:]):
                ux, uy = bx-ax, by-ay; f = np.clip(((px-ax)*ux+(py-ay)*uy)/(ux*ux+uy*uy), 0, 1); best = np.minimum(best, np.hypot(px-ax-f*ux, py-ay-f*uy))
    out[box] = 1-step(pen*.33, pen*.67, best)
    return out


DUST = np.array([.082, .079, .073]); LUGS = 64


def wall():
    """Once round the wheel, clockwise from the top as one reads it; the edge of the tread above, the rim below, 9.44 cm. Rubber is nearly black and not brown: a low sun makes hide of brown."""
    H, W = 512, 4096; OUT, IN = 38.45, 29.01; s = (H, W); r = (OUT-(OUT-IN)*(np.arange(H)+.5)/H)[:, None]; turn = ((np.arange(W)+.5)/W)[None]; mx = 2*np.pi*36/W; my = (OUT-IN)/H
    ridge = lambda c, w: bell(r-c, w)
    lines = .075*ridge(37.45, .10)+.075*ridge(34.85, .10)+.05*ridge(36.62, .07)+.09*(1-step(33.2, 33.9, r))
    fine = step(36.68, 36.8, r)*(1-step(37.2, 37.34, r)); ribs = fine*(.5+.5*np.sin(2*np.pi*LUGS*8*turn))
    at = np.abs((turn*LUGS) % 1-.5)*2; edge = step(37.62, 37.85, r); lug = edge*step(.12, .24, at); gap = edge*(1-step(.12, .24, at))
    # The car has raised letters of its own at every quarter of the turn, between 34.3 and 36.2 cm. These stand between those.
    def say(words, size, broad, space, pen, where, radius): return written(words, size, broad, space, pen, ((turn-where+.5) % 1-.5)*2*np.pi*radius+0*r, r-radius+0*turn)
    big = say('TIDEGRIP R', 1.30, .95, .42, .27, .125, 35.62)+say('TIDEGRIP R', 1.30, .95, .42, .27, .625, 35.62)
    small = sum(say(w, .50, .30, .15, .105, a, q) for w, a, q in (('TUBELESS  STEEL BELTED RADIAL', .375, 36.0), ('TREADWEAR 180  TRACTION A', .375, 35.25), ('EXTRA LOAD  MAX 1477 LBS AT 35 PSI', .875, 36.0), ('TG86 - 2486', .875, 35.25)))
    letters = np.clip(big+small, 0, 1); fibre = noise(s, 45, 36); clouds = noise(s, 190, 70); scuff = noise(s, 170, 3.4); grain = noise(s, 1.4, 1.4)
    wear = step(37.0, 38.35, r)*np.clip(.62+.16*clouds+.13*fibre, 0, 1); film = np.clip(.16+.07*clouds+.05*fibre, 0, .5)*(1-step(36.6, 38.2, r))
    h = lines+.030*ribs+.055*letters+.13*lug+.003*grain+.004*scuff*step(36.5, 38, r)
    corner = np.clip(sum(step(-.30, -.14, -np.abs(r-c))*step(.08, .14, np.abs(r-c)) for c in (37.45, 34.85)), 0, 1)
    c = shade((.0168, .0171, .0178), 1+.06*fibre+.05*clouds+.04*grain, 1+.75*big+.60*small+.30*lug+.22*ribs, 1-.35*corner-.55*gap)
    k = np.clip(.40*wear*(1-.35*gap)+.22*film+.08*step(1.1, 2.2, scuff)*step(36.9, 38, r), 0, 1)[..., None]; c = c*(1-k)+DUST*k
    rough = np.clip(.57+.03*fibre+.02*grain-.10*letters+.14*ribs+.10*fine+.28*wear+.10*film-.06*step(1., 2., scuff), .3, .97)
    n = normal(h, mx, my); n[:2] = n[2]; n[-2:] = n[-3]
    return n, c, 1-.35*corner-.55*gap-.25*(ribs < .25)*fine, 1-rough


def tread():
    """Across, 26 cm, by 8 cm of the way round; it repeats downwards. Turned about it is the same, so it suits a wheel on either side."""
    H, W = 512, 1024; s = (H, W); x = ((np.arange(W)+.5)/W*26-13)[None]; y = ((np.arange(H)+.5)/H*8)[:, None]
    groove = lambda d, w, soft=.10: 1-step(w-soft, w+soft, np.abs(d)); nearest = lambda q: (q+2) % 4-2
    cut = np.zeros(s)
    for c_, w_ in ((-7.0, .42), (-2.35, .52), (2.35, .52), (7.0, .42)): cut = np.maximum(cut, groove(x-c_, w_))
    way = y-.034*x*np.abs(x)+np.sign(x)*.5; outer = step(7.3, 7.6, np.abs(x)); middle = step(2.8, 3.1, np.abs(x))*(1-step(6.3, 6.6, np.abs(x)))
    cut = np.maximum(cut, .95*outer*groove(nearest(way), .26)); cut = np.maximum(cut, .80*middle*groove(nearest(way+np.sign(x)*1.1), .15))
    sipe = np.maximum(outer*groove(nearest(way+2.), .05, .05), middle*groove(nearest(way+np.sign(x)*1.1+2.), .05, .05))
    cloud, speck = noise(s, 90, 90), noise(s, 1.4, 1.4); worn = 1-step(10.4, 12.2, np.abs(x)); deep = np.clip(cut+.6*sipe, 0, 1)
    c = shade((.0245, .0247, .0252), 1+.07*cloud+.07*speck+.18*worn, 1-.80*deep); k = np.clip((.22+.05*cloud)*(1-worn)*(1-.4*deep)+.08*deep*(.5+.3*cloud), 0, 1)[..., None]
    c = c*(1-k)+DUST*k
    return normal(-.32*cut-.10*sipe+.005*speck, 26./W, 8./H), c, 1-.78*deep, 1-np.clip(.80+.03*cloud+.03*speck+.13*deep+.06*(1-worn), .5, .98)


def smear(a, axis, reach, keep):
    """The mean over reach dots of a round picture, and every so many dots only as keep says."""
    k = np.zeros(a.shape[axis]); k[:reach] = 1/reach; k = np.roll(k, -(reach//2)); shape = [1]*a.ndim; shape[axis] = -1
    f = np.fft.irfft(np.fft.rfft(a, axis=axis)*np.fft.rfft(k).reshape(shape), a.shape[axis], axis=axis); n = a.shape[axis]//keep
    f = f.reshape(*f.shape[:axis], keep, n, *f.shape[axis+1:]).mean(axis+1)
    return f


# ---- packing
W4 = np.array([0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64]); W2 = np.array([0, 21, 43, 64])


def blocks(a):
    h, w = a.shape[:2]
    if h < 4 or w < 4: a = np.pad(a, ((0, max(0, 4-h)), (0, max(0, 4-w)), (0, 0)), mode='wrap'); h, w = a.shape[:2]
    return a.reshape(h//4, 4, w//4, 4, -1).transpose(0, 2, 1, 3, 4).reshape(-1, 16, a.shape[2]).astype(np.float64)


def ends(x):
    m = x.mean(1, keepdims=True); d = x-m; c = np.einsum('nki,nkj->nij', d, d); v = c[np.arange(len(c)), np.einsum('nii->ni', c).argmax(1)]+1e-6
    for _ in range(6): v = np.einsum('nij,nj->ni', c, v); v = v/(np.linalg.norm(v, axis=1, keepdims=True)+1e-12)
    p = np.einsum('nki,ni->nk', d, v)
    return m[:, 0]+v*p.min(1)[:, None], m[:, 0]+v*p.max(1)[:, None]


def fit(x, w, e0, e1):
    a = 1-w; aa = (a*a).sum(1); bb = (w*w).sum(1); ab = (a*w).sum(1); det = aa*bb-ab*ab; ok = (det > 1e-3)[:, None]; i = (1/np.where(ok[:, 0], det, 1))[:, None]
    ax = np.einsum('nk,nkc->nc', a, x); bx = np.einsum('nk,nkc->nc', w, x)
    return np.where(ok, np.clip((ax*bb[:, None]-bx*ab[:, None])*i, 0, 255), e0), np.where(ok, np.clip((bx*aa[:, None]-ax*ab[:, None])*i, 0, 255), e1)


def near(x, pal):
    d = ((x[:, :, None]-pal[:, None])**2).sum(-1); i = d.argmin(-1)
    return i, np.take_along_axis(d, i[..., None], -1)[..., 0].sum(1)


def search(x, weights, quant):
    e0, e1 = ends(x); best = None
    for _ in range(4):
        q0, q1 = quant(e0), quant(e1); w = weights[None, :, None]
        pal = ((64-w)*q0[1][:, None]+w*q1[1][:, None]+32)//64; i, err = near(x, pal)
        now = [q0[0], q1[0], i, err]
        if best is None: best = now
        else:
            m = err < best[3]; best = [np.where(m.reshape(-1, *[1]*(b.ndim-1)), n, b) for n, b in zip(now, best)]
        e0, e1 = fit(x, weights[i]/64., e0, e1)
    return best


def q7p(e):
    c = [np.clip(np.rint((e-p)/2), 0, 127).astype(int)*2+p for p in (0, 1)]; r = [((k-e)**2).sum(1) for k in c]; k = np.where((r[1] < r[0])[:, None], c[1], c[0])
    return k, k


def q7(e):
    c = np.clip(np.rint(e*127/255), 0, 127).astype(int); return c, c*2+(c >> 6)


def q8(e):
    c = np.clip(np.rint(e), 0, 255).astype(int); return c, c


def bc7(a, turn):
    """Modes 6 and 5, whichever is nearer. Turn 1: red has a line of its own, for normals; 0: alpha has."""
    out = []
    for x in np.array_split(blocks(a), max(1, a.shape[0]*a.shape[1]//16//8192)):
        n = len(x); a0, a1, i, e6 = search(x, W4, q7p)
        s = i[:, 0] > 7; a0, a1 = np.where(s[:, None], a1, a0), np.where(s[:, None], a0, a1); i = np.where(s[:, None], 15-i, i)
        bits = np.zeros((n, 128), np.uint8); bits[:, 6] = 1; at = 7
        def put(b, at, v, many):
            for k in range(many): b[:, at+k] = (v >> k) & 1
            return at+many
        for c in range(4): at = put(bits, at, a0[:, c] >> 1, 7); at = put(bits, at, a1[:, c] >> 1, 7)
        at = put(bits, at, a0[:, 0] & 1, 1); at = put(bits, at, a1[:, 0] & 1, 1)
        for k in range(16): at = put(bits, at, i[:, k], 3 if k == 0 else 4)
        lone = x[..., 0:1] if turn else x[..., 3:4]; rest = x[..., [3, 1, 2]] if turn else x[..., :3]
        c0, c1, j, ec = search(rest, W2, q7); s = j[:, 0] > 1; c0, c1 = np.where(s[:, None], c1, c0), np.where(s[:, None], c0, c1); j = np.where(s[:, None], 3-j, j)
        l0, l1, k_, el = search(lone, W2, q8); s = k_[:, 0] > 1; l0, l1 = np.where(s[:, None], l1, l0), np.where(s[:, None], l0, l1); k_ = np.where(s[:, None], 3-k_, k_)
        five = np.zeros((n, 128), np.uint8); five[:, 5] = 1; at = put(five, 6, np.full(n, turn), 2)
        for c in range(3): at = put(five, at, c0[:, c], 7); at = put(five, at, c1[:, c], 7)
        at = put(five, at, l0[:, 0], 8); at = put(five, at, l1[:, 0], 8)
        for t in (j, k_):
            for k in range(16): at = put(five, at, t[:, k], 1 if k == 0 else 2)
        out.append(np.packbits(np.where((ec+el < e6)[:, None], five, bits), axis=1, bitorder='little'))
    return np.concatenate(out).tobytes()


def bc1(a):
    x = blocks(a); lim = np.array([31, 63, 31]); w = np.array([0, 64, 64/3, 128/3]); e0, e1 = ends(x); best = None
    for _ in range(4):
        q = [np.clip(np.rint(e*lim/255), 0, lim).astype(int) for e in (e0, e1)]; v = [c[:, 0] << 11 | c[:, 1] << 5 | c[:, 2] for c in q]
        s = v[0] < v[1]; q = [np.where(s[:, None], q[1], q[0]), np.where(s[:, None], q[0], q[1])]; v = [np.where(s, v[1], v[0]), np.where(s, v[0], v[1])]
        f = [np.stack([c[:, 0] << 3 | c[:, 0] >> 2, c[:, 1] << 2 | c[:, 1] >> 4, c[:, 2] << 3 | c[:, 2] >> 2], -1) for c in q]
        pal = np.stack([f[0], f[1], (2*f[0]+f[1])/3, (f[0]+2*f[1])/3], 1); i, err = near(x, pal); i = np.where((v[0] == v[1])[:, None], 0, i); now = [v[0], v[1], i, err]
        if best is None: best = now
        else: m = err < best[3]; best = [np.where(m.reshape(-1, *[1]*(b.ndim-1)), n, b) for n, b in zip(now, best)]
        e0, e1 = fit(x, w[i]/64., f[0].astype(float), f[1].astype(float))
    word = sum(best[2][:, k].astype(np.uint32) << np.uint32(2*k) for k in range(16))
    return np.stack([best[0].astype('<u4') | best[1].astype('<u4') << np.uint32(16), word.astype('<u4')], 1).astype('<u4').tobytes()


def half(a):
    h, w = a.shape[:2]; a = a.reshape(h, w, -1)
    return a.reshape(max(1, h//2), min(h, 2), max(1, w//2), min(w, 2), -1).mean((1, 3))


def srgb(x): return np.where(x <= .0031308, x*12.92, 1.055*np.clip(x, 1e-9, None)**(1/2.4)-.055)
def eight(a): return np.rint(np.clip(a, 0, 1)*255).astype(np.uint8)


def dds(w, h, kind, mips):
    return struct.pack('<4s7I44x', b'DDS ', 124, 0xa1007, h, w, len(mips[0]), 0, len(mips))+struct.pack('<2I4s5I', 32, 4, b'DX10', 0, 0, 0, 0, 0)+struct.pack('<5I', 0x401008, 0, 0, 0, 0)+struct.pack('<5I', kind, 3, 0, 1, 0)+b''.join(mips)


# Dark pictures are written this many times brighter, and the tint in the game takes it back: five bits for red are too few near black, and rubber came out green and purple.
LIFT = {'dash': 8, 'tweed': 4, 'wall0': 8, 'wall1': 8, 'wall2': 8, 'tread0': 8, 'tread1': 8, 'tread2': 8}


def write(name, raw, c, m, png):
    """raw: normals not yet made one long; c: colour as light; m: occlusion and gloss, half the size."""
    lift = LIFT.get(name, 1); c = np.clip(c*lift, 0, 1); first = c; levels = int(np.log2(max(raw.shape[:2])))+1; cols, nors, masks = [], [], []; r = raw; want = eight(raw/np.linalg.norm(raw, axis=-1, keepdims=True)*.5+.5)
    for k in range(levels):
        cols.append(bc1(eight(srgb(c)))); n = r/np.maximum(np.linalg.norm(r, axis=-1, keepdims=True), 1e-6); q = eight(n*.5+.5); nors.append(bc7(np.dstack([q, np.full(q.shape[:2], 255, np.uint8)]), 1)); r2 = half(r)
        if k+1 < levels:
            # What a smaller size has lost of the relief makes it duller.
            lost = 1-np.linalg.norm(r2, axis=-1); a = (1-m[..., 1])**4; gloss = 1-np.clip(a+np.clip(lost, 0, .2), 0, 1)**.25
            masks.append(bc7(eight(np.stack([0*lost, m[..., 0], 0*lost, gloss], -1)), 0)); m = half(m)
        r = r2; c = half(c)
    H, W = raw.shape[:2]; out = []
    for part, w_, h_, kind, mips in (('col', W, H, 71, cols), ('nor', W, H, 98, nors), ('mask', W//2, H//2, 98, masks)):
        data = dds(w_, h_, kind, mips); out.append(data); note = ''
        if png:
            import io
            from PIL import Image
            a = np.asarray(Image.open(io.BytesIO(data)).convert('RGBA')); rgb = a[..., :3]
            if part == 'mask': rgb = np.dstack([a[..., 1], 255-a[..., 3], a[..., 0]])
            Image.fromarray(rgb).save(png/f'{name}_{"arm" if part == "mask" else part}.png')
            if part != 'mask': note = ' unpacked %.1f dB' % (10*np.log10(255**2/max(1e-9, ((rgb.astype(float)-(want if part == 'nor' else eight(srgb(first))))**2).mean())))
        print(f'{name}_{part} {w_}x{h_} {"BC1" if kind == 71 else "BC7"} {len(mips)} sizes {(len(data)-148)/1e6:.3f} MB{note}')
    lin = first.mean((0, 1))/lift; print('   mean colour (light) %s luminance %.4f' % (np.round(lin, 4).tolist(), lin@[.2126, .7152, .0722]))
    return out


if __name__ == '__main__':
    png = Path(sys.argv[2]) if len(sys.argv) > 2 else None; packs = []
    if png: png.mkdir(parents=True, exist_ok=True)
    for name, draw in (('hide', hide), ('quilt', quilt), ('dash', dash), ('tweed', tweed)):
        h, mx, my, c, ao, g = draw(); packs += write(name, half(normal(h, mx, my)), half(np.clip(c, 0, 1)), half(half(np.stack([ao, g], -1))), png)
    for name, draw, axis, steps in (('wall', wall, 1, ((1, 2048), (16, 512), (64, 128))), ('tread', tread, 0, ((1, 256), (64, 32), (256, 8)))):
        n, c, ao, g = draw(); raw = half(n); c = half(np.clip(c, 0, 1)); m = half(half(np.stack([ao, g], -1)))
        for k, (reach, keep) in enumerate(steps):
            a = (raw, c, m) if k == 0 else (smear(raw, axis, reach, keep), np.clip(smear(c, axis, reach, keep), 0, 1), np.clip(smear(m, axis, reach//2, keep//2), 0, 1))
            packs += write(f'{name}{k}', *a, png)
    Path(sys.argv[1]).write_bytes(struct.pack('<4sI', b'PHB1', len(packs))+b''.join(struct.pack('<I', len(p))+p for p in packs))
    print('%d pictures, on the card %.3f MB' % (len(packs), sum(len(p)-148 for p in packs)/1e6))
