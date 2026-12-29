"""Build the furniture of the shops as one bundle of shapes that all wear the picture of atlas.py. Usage: python3 kit.py path/to/output [preview.obj folder]   (numpy)
In a shape X looks at the street, Y runs to the left of whoever stands there, Z is up; centimetres, the origin on the ground in its middle."""
import sys, math, struct, zlib, pathlib, numpy as np
OUT = pathlib.Path(sys.argv[1]); rng = np.random.default_rng(5)
S = 2048.
OAK, WALNUT, TERRAZZO, CHECKER, WHITE_TILE, SEA_TILE, LINEN, CANE, PLASTER, SLATS, MARBLE, STEEL, MAT, BEADS, LEAF, CORAL = range(16)
ink = lambda i: ('ink', i)                          # a plain colour: row*8 + column in the table of atlas.py
rect = lambda x, y, w, h: ('rect', x, y, w, h)
cream, tan, wood, dark, black = ink(0), ink(2), ink(4), ink(5), ink(7)
brass, copper, chrome, iron = ink(48), ink(50), ink(52), ink(54)
label = lambda i: rect(256+(i % 4)*64+1, 512+(i//4)*64+1, 62, 62)
tag = lambda i: rect(512+(i % 4)*64+1, 512+(i//4)*64+1, 62, 62)


class Shape:
    def __init__(self): self.v, self.t, self.n, self.m = [], [], 0, [np.eye(4)]
    def at(self, x=0, y=0, z=0, yaw=0, pitch=0, roll=0, size=1.):
        a, b, c = map(math.radians, (yaw, pitch, roll)); ca, sa, cb, sb, cc, sc = math.cos(a), math.sin(a), math.cos(b), math.sin(b), math.cos(c), math.sin(c)
        R = np.array([[ca, -sa, 0], [sa, ca, 0], [0, 0, 1]])@np.array([[cb, 0, -sb], [0, 1, 0], [sb, 0, cb]])@np.array([[1, 0, 0], [0, cc, -sc], [0, sc, cc]])*size
        q = np.eye(4); q[:3, :3] = R; q[:3, 3] = (x, y, z); s = self
        class Hold:
            def __enter__(_): s.m.append(s.m[-1]@q)
            def __exit__(_, *a): s.m.pop()
        return Hold()
    def add(self, p, n, uv, tri):
        m = self.m[-1]; p = np.asarray(p, float)@m[:3, :3].T+m[:3, 3]; n = np.asarray(n, float)@m[:3, :3].T; n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        self.v.append(np.column_stack((p, n, np.asarray(uv, float)))); self.t.append(np.asarray(tri, int).reshape(-1, 3)+self.n); self.n += len(p)


def uvs(skin, a, b, A, B):
    """a, b: centimetres along the face; A, B: how long it is"""
    a, b = np.asarray(a, float), np.asarray(b, float)
    if isinstance(skin, int): x, y = skin % 8*256+8, skin//8*256+8; return np.column_stack((x+a*2.4, y+b*2.4))/S
    if skin[0] == 'ink': i = skin[1]; return np.column_stack((np.full(a.shape, i % 8*32+16.), np.full(a.shape, 512+i//8*32+16.)))/S
    _, x, y, w, h = skin; return np.column_stack((x+w*a/A, y+h*b/B))/S


def face(s, o, u, v, skin, turn=False):
    """A flat piece: o its upper left corner as one sees it, u to the right, v down."""
    o, u, v = (np.asarray(q, float) for q in (o, u, v)); A, B = np.linalg.norm(u), np.linalg.norm(v); n = np.cross(u, v); n = n/np.linalg.norm(n)
    step = 100. if isinstance(skin, int) else 1e9
    ea = [0.]+[k*step for k in range(1, int(A/step-1e-6)+1)]+[A]; eb = [0.]+[k*step for k in range(1, int(B/step-1e-6)+1)]+[B]
    for i in range(len(ea)-1):
        for j in range(len(eb)-1):
            a = np.array([ea[i], ea[i+1], ea[i+1], ea[i]]); b = np.array([eb[j], eb[j], eb[j+1], eb[j+1]]); la, lb = a-ea[i], b-eb[j]
            if not isinstance(skin, int): la, lb = a, b
            uv = uvs(skin, lb, la, B, A) if turn else uvs(skin, la, lb, A, B)
            s.add(o+np.outer(a/A, u)+np.outer(b/B, v), np.tile(n, (4, 1)), uv, [[0, 1, 2], [0, 2, 3]])


def box(s, c, h, skin, r=.5, turn=False, only=None):
    """Middle, half sizes. The edges are cut, and the light runs round them."""
    c, h = np.asarray(c, float), np.asarray(h, float); r = min(r, h.min()*.45); skins = skin if isinstance(skin, dict) else {}; base = skins.get('all') if skins else skin
    X, Y, Z = np.eye(3); sides = {'front': (X, -Y, -Z), 'back': (-X, Y, -Z), 'right': (-Y, -X, -Z), 'left': (Y, X, -Z), 'top': (Z, -Y, X), 'low': (-Z, -Y, -X)}
    for name, (n, u, v) in sides.items():
        k = skins.get(name, base)
        if k is None or (only and name not in only): continue
        hn, hu, hv = abs(h@n), abs(h@u), abs(h@v); face(s, c+n*hn-u*(hu-r)-v*(hv-r), u*2*(hu-r), v*2*(hv-r), k, turn)
        if r <= 0: continue
        for w, hw, along, ha in ((u, hu, v, hv), (v, hv, u, hu)):          # half of each cut edge belongs to either side
            for q in (-1, 1):
                a, b = c+n*hn+w*q*(hw-r), c+n*(hn-r*.5)+w*q*(hw-r*.5); m = n+w*q; p = [a-along*(ha-r), a+along*(ha-r), b+along*(ha-r), b-along*(ha-r)]
                t = uvs(k, [0, 0, r, r], [0, 1, 1, 0], 2*hu, 2*hv) if isinstance(k, int) or k[0] == 'ink' else np.tile(uvs(k, [hu], [hv], 2*hu, 2*hv), (4, 1)); s.add(p, [n, n, m, m], t, [[0, 1, 2], [0, 2, 3]])


def lathe(s, foot, line, skin, sides=16, sx=1., sy=1., wrap=1.):
    line = np.asarray(line, float); d = np.diff(line, axis=0); keep = np.linalg.norm(d, axis=1) > 1e-6
    for (r0, z0), (r1, z1), ok in zip(line[:-1], line[1:], keep):
        if not ok: continue
        a = np.linspace(0, 2*math.pi, sides+1); c, k = np.cos(a), np.sin(a); L = math.hypot(r1-r0, z1-z0); nr, nz = (z1-z0)/L, -(r1-r0)/L; n = np.column_stack((c*nr/sx, k*nr/sy, np.full_like(a, nz)))
        p = np.vstack((np.column_stack((c*r0*sx, k*r0*sy, np.full_like(a, z0))), np.column_stack((c*r1*sx, k*r1*sy, np.full_like(a, z1)))))+foot
        f = np.linspace(0, 1, sides+1); uv = np.vstack((uvs(skin, f*96, np.full_like(f, 90.), 96, 96), uvs(skin, f*96, np.full_like(f, 4.), 96, 96))) if isinstance(skin, int) or skin[0] == 'ink' else np.vstack((uvs(skin, (f*wrap) % 1.0001, np.ones_like(f), 1, 1), uvs(skin, (f*wrap) % 1.0001, np.zeros_like(f), 1, 1)))
        i = np.arange(sides); m = sides+1; s.add(p, np.vstack((n, n)), uv, np.column_stack((np.concatenate((i, i)), np.concatenate((i+1, i+m+1)), np.concatenate((i+m+1, i+m)))))


def tube(s, pts, r, skin, sides=8, closed=False):
    p = np.asarray(pts, float); m = len(p); d = (np.roll(p, -1, 0)-np.roll(p, 1, 0)) if closed else np.gradient(p, axis=0); d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
    ref = np.array([0, 0, 1.]) if abs(d[:, 2]).max() < .9 else np.array([1., .02, 0]); u = np.cross(d, ref); bad = np.linalg.norm(u, axis=1) < .05; u[bad] = np.cross(d[bad], [0, 1., 0]); u /= np.linalg.norm(u, axis=1, keepdims=True); w = np.cross(d, u)
    a = np.arange(sides)*2*math.pi/sides; n = (u[:, None]*np.cos(a)[None, :, None]+w[:, None]*np.sin(a)[None, :, None]); q = p[:, None]+n*r; rows = m if closed else m-1; t = []
    for i in range(rows):
        j = (i+1) % m
        for k in range(sides): l = (k+1) % sides; t += [[i*sides+k, i*sides+l, j*sides+l], [i*sides+k, j*sides+l, j*sides+k]]
    s.add(q.reshape(-1, 3), n.reshape(-1, 3), uvs(skin, np.full(m*sides, 3.), np.full(m*sides, 3.), 6, 6), t)
    if not closed:
        for e, sg in ((0, -1), (m-1, 1)): s.add(np.vstack((q[e], p[e])), np.tile(d[e]*sg, (sides+1, 1)), uvs(skin, np.full(sides+1, 3.), np.full(sides+1, 3.), 6, 6), [[k, (k+1) % sides, sides] for k in range(sides)])


def lathe_x(s, at, line, skin, sides=16):
    """What is round as seen from the street."""
    with s.at(*at, pitch=-90): lathe(s, (0, 0, 0), line, skin, sides)


ring = lambda r, z, n=24, x=0, y=0: [(x+r*math.cos(a), y+r*math.sin(a), z) for a in np.arange(n)*2*math.pi/n]
def bottle(s, x, y, z, h, glass, cap, lab):
    r = h*.135; lathe(s, (x, y, z), [(r*.92, 0), (r, h*.02), (r, h*.56), (r*.86, h*.63), (r*.36, h*.76), (r*.34, h*.95)], glass, 10); lathe(s, (x, y, z), [(r*.42, h*.93), (r*.42, h), (0, h)], cap, 8)
    a = np.linspace(-1.25, 1.25, 6); q = np.vstack([np.column_stack((x+np.cos(a)*r*1.03, y+np.sin(a)*r*1.03, np.full(6, z+h*g))) for g in (.5, .16)]); f = np.linspace(1, 0, 6)
    s.add(q, np.tile(np.column_stack((np.cos(a), np.sin(a), a*0)), (2, 1)), np.vstack((uvs(label(lab), f, f*0, 1, 1), uvs(label(lab), f, f*0+1, 1, 1))), [t for k in range(5) for t in ([k, k+1, k+7], [k, k+7, k+6])])
def jar(s, x, y, z, r, h, skin, lid): lathe(s, (x, y, z), [(r*.9, 0), (r, h*.06), (r, h*.82), (r*.86, h*.9)], skin, 12); lathe(s, (x, y, z), [(r*.92, h*.88), (r*.92, h), (0, h)], lid, 12)
def cup(s, x, y, z, skin, r=4.2, h=6.5): lathe(s, (x, y, z), [(0, 0), (r*.6, 0), (r*.95, h*.55), (r, h), (r*.9, h), (r*.8, h*.5), (0, h*.35)], skin, 12); tube(s, [(x, y+r*.9+2.4*math.sin(a), z+h*.55+h*.3*math.cos(a)) for a in np.linspace(.2, 2.9, 6)], .45, skin, 5)
def plant(s, x, y, z, size, many, seed, long=62., droop=1.):
    r = np.random.default_rng(seed)
    for k in range(many):
        a = k*2.4+r.random()*.5; L = long*size*(.62+.5*r.random()); up = .55+.75*r.random(); w = L*.075+1.6; t = np.linspace(0, 1, 7); R = L*t*math.cos(up); Z = L*(t*math.sin(up)*1.25-.62*droop*t*t); C = np.column_stack((x+R*math.cos(a), y+R*math.sin(a), z+Z)); side = np.array([-math.sin(a), math.cos(a), 0]); wide = w*np.sin(math.pi*np.clip(t*.9+.08, 0, 1))**.8
        d = np.gradient(C, axis=0); n = np.cross(d, side); n *= np.sign(n[:, 2:3]+1e-6); n /= np.linalg.norm(n, axis=1, keepdims=True); q = np.vstack((C-side*wide[:, None]+n*wide[:, None]*.3, C, C+side*wide[:, None]+n*wide[:, None]*.3)); uv = np.vstack([uvs(LEAF, np.full(7, g), t*96, 1, 1) for g in (3., 50., 97.)]); tr = [f for g in (0, 7) for i in range(6) for f in ([g+i, g+i+7, g+i+8], [g+i, g+i+8, g+i+1])]
        s.add(q, np.vstack((n-side*.3, n, n+side*.3)), uv, tr); s.add(q-n[[0]*21]*0+np.array([0, 0, -.15]), -np.vstack((n, n, n)), uv, tr)


ALL = []
def shape(lit=False):
    def take(f): s = Shape(); s.name = f.__name__; s.lit = lit; f(s); ALL.append(s); return f
    return take
up = lambda s, k: face(s, (0, 50, 100), (0, -100, 0), (0, 0, -100), k)
@shape()
def FloorChecker(s): face(s, (-50, 50, 0), (0, -100, 0), (100, 0, 0), CHECKER)
@shape()
def FloorOak(s): face(s, (-50, 50, 0), (0, -100, 0), (100, 0, 0), OAK)
@shape()
def WallSlats(s): up(s, SLATS)
@shape()
def WallTiles(s): up(s, SEA_TILE)
@shape()
def WallBeads(s): up(s, BEADS)
@shape()
def Counter(s):
    box(s, (-4, 0, 6), (24, 50, 6), dark, .2); box(s, (0, 0, 56), (27, 50, 44), {'all': WALNUT, 'front': SEA_TILE}, .3); box(s, (27.6, 0, 97), (1, 50, 2.4), brass, .3); box(s, (27.6, 0, 14), (1, 50, 2), brass, .3)
    box(s, (1, 0, 103.5), (35, 50, 3.5), MARBLE, 1.2); tube(s, [(38, -50, 20), (38, 50, 20)], 2., brass, 10); [tube(s, [(27, y, 20), (38, y, 20)], 1., brass, 6) for y in (-30, 30)]
def backbar(s, kind):
    box(s, (0, 0, 45), (19, 50, 45), WALNUT, .5); [box(s, (19.6, y, 46), (.9, 23.4, 36), OAK, .7) for y in (-24.6, 24.6)]; [tube(s, [(22.5, y, 58), (22.5, y, 70)], .6, brass, 6) for y in (-5, 5)]; box(s, (1, 0, 92), (21, 50, 2), MARBLE, .6)
    face(s, (-18.4, 50, 240), (0, -100, 0), (0, 0, -146), SEA_TILE)
    for z in (138, 184, 230): box(s, (-5, 0, z), (13.5, 50, 1.6), OAK, .5); [box(s, (-7, y, z-6), (10, .8, 5), brass, .2) for y in (-34, 34)]
    g = [ink(11), ink(15), ink(43), ink(3), ink(33), ink(30), ink(8), ink(16)]
    for z in (139.6, 185.6):
        y = -45.
        while y < 45:
            if kind == 0 or z > 150: h = 25+rng.random()*8; bottle(s, -5+rng.random()*4, y, z, h, g[int(rng.integers(8))], [brass, black, cream][int(rng.integers(3))], int(rng.integers(16))); y += h*.27+2.2+(6 if rng.random() < .12 else 0)
            else:
                q = rng.random()
                if q < .55: [cup(s, -4, y, z+k*5.2, [cream, ink(18), ink(33)][int(rng.integers(3))]) for k in range(1+int(rng.integers(3)))]; y += 11.5
                else: r = 5+rng.random()*2; jar(s, -5, y, z, r, 15+rng.random()*7, [ink(4), ink(3), ink(56), ink(35), cream][int(rng.integers(5))], [brass, wood][int(rng.integers(2))]); y += r*2+2.4
    if kind == 0: [jar(s, 2, y, 94, 6.4, 21, c, wood) for y, c in ((-40, ink(4)), (-25, ink(35)), (-10, ink(59)))]; box(s, (0, 26, 106), (13, 17, 12), chrome, 1.5); box(s, (13.4, 26, 107), (.5, 13, 8), black, .3)
    else: [box(s, (4, -34, 95+k*2.4), (11, 11, 1), cream, .4) for k in range(7)]; lathe(s, (2, 4, 94), [(8, 0), (11, 5), (12, 13), (11, 13), (0, 9)], ink(33), 16); [lathe(s, (2+math.cos(a)*5, 4+math.sin(a)*5, 101), [(0, 0), (3.4, 2), (3.8, 4), (2.4, 7), (0, 7.6)], c, 9) for a, c in ((0, ink(11)), (2.1, ink(14)), (4.2, ink(12)))]; plant(s, 0, 34, 96, .42, 9, 3); jar(s, 0, 34, 94, 7, 10, ink(32), dark)
@shape()
def BackBarA(s): backbar(s, 0)
@shape()
def BackBarB(s): backbar(s, 1)
@shape(True)
def BackGlow(s): [box(s, (6, 0, z), (1.2, 46, .7), cream, .2) for z in (135.4, 181.4, 227.4)]
def board(s, i): box(s, (0, 0, 0), (2.2, 66, 50), WALNUT, .8); face(s, (2.4, 62.5, 46.5), (0, -125, 0), (0, 0, -93), rect(i*512+2, 770, 508, 380))
@shape()
def Menu0(s): board(s, 0)
@shape()
def Menu1(s): board(s, 1)
@shape()
def Menu2(s): board(s, 2)
@shape()
def Espresso(s):
    box(s, (0, 0, 9), (23, 38, 3), chrome, 1); box(s, (-13, 0, 26), (11, 38, 17), {'all': chrome, 'back': ink(8)}, 2); box(s, (2, 0, 38), (25, 40, 6), chrome, 2.2); box(s, (2, 0, 45), (24, 39, 1), brass, .4); [box(s, (x, y, 3), (2.4, 2.4, 3.4), black, .6) for x in (-18, 18) for y in (-32, 32)]
    for y in (-22, 0, 22): lathe(s, (10, y, 22), [(4.6, 0), (4.6, 5), (3.6, 10)], chrome, 12); tube(s, [(12, y, 25), (28, y, 23)], 1.3, black, 7)
    [tube(s, [(14, y, 32), (22, y, 28), (23, y, 14)], .55, chrome, 6) for y in (-36, 36)]; [cup(s, -10+x*10, -32+y*9.2, 46+z*5, cream) for x in range(3) for y in range(8) for z in range(2) if (x+y+z) % 5]; box(s, (26.6, 0, 38), (.5, 16, 3), ink(8), .2)
def pastry(s, x, y, z, k):
    if k == 0: tube(s, [(x+4.2*math.cos(a), y+4.2*math.sin(a), z+2.4) for a in np.arange(12)*math.pi/6], 2.4, ink(35), 8, True); tube(s, [(x+4.2*math.cos(a), y+4.2*math.sin(a), z+3.3) for a in np.arange(12)*math.pi/6], 2.05, ink(15), 8, True)
    if k == 1: [lathe(s, (x+2.2*math.cos(a), y+a*3.2, z), [(0, 0), (4.4-abs(a)*2, .6), (4.7-abs(a)*2.1, 2.6), (2.6-abs(a), 5-abs(a)*1.3), (0, 5.3-abs(a)*1.3)], ink(3), 10) for a in np.linspace(-1.5, 1.5, 6)]
    if k == 2: lathe(s, (x, y, z), [(0, 0), (3.6, 0), (5, 4), (5.4, 5), (4, 8), (0, 9.4)], ink(4), 12); lathe(s, (x, y, z), [(4.6, 5.4), (3.6, 8.4), (0, 9.8)], ink(33), 12)
    if k == 3: lathe(s, (x, y, z), [(0, 0), (11, 0), (12, 4.5), (11, 5.2)], ink(35), 24); s.add([(x+11.2*math.cos(a), y+11.2*math.sin(a), z+5.1) for a in np.arange(24)*math.pi/12]+[(x, y, z+5.6)], [(0, 0, 1)]*25, [((1280+128+118*math.cos(a))/S, (1792+128+118*math.sin(a))/S) for a in np.arange(24)*math.pi/12]+[(1408/S, 1920/S)], [[i, (i+1) % 24, 24] for i in range(24)])
@shape()
def Case(s):
    box(s, (0, 0, 2), (25, 60, 2), WALNUT, .5); [box(s, (x, y, 23), (.9, .9, 19), brass, .2) for x in (-23.6, 23.6) for y in (-58.6, 58.6)]; [box(s, (x, 0, 42.6), (.9, 59.5, .9), brass, .2) for x in (-23.6, 23.6)]; [box(s, (0, y, 42.6), (23, .9, .9), brass, .2) for y in (-58.6, 58.6)]; box(s, (-5, 0, 23), (17, 57.6, .6), cream, .2); box(s, (0, 0, 43.8), (25, 60, .5), chrome, .2)
    for z, rows in ((4.2, (12, -2)), (23.8, (4, -10))):
        for q, x in enumerate(rows):
            k = int(z > 10)*2+q
            if k == 3: [pastry(s, x, y, z, 3) for y in (-42, -14, 14, 42)]
            else: [pastry(s, x, y, z, k) for y in range(-51, 54, 13)]
    for i, y in enumerate((-40, -10, 22, 46)): face(s, (24.8, y+4, 9.4), (0, -8, 0), (1.6, 0, -6), tag(i))
@shape(True)
def CaseGlow(s): box(s, (19, 0, 41.2), (1, 56, .6), cream, .2); box(s, (8, 0, 22), (.8, 56, .4), cream, .1)
@shape()
def Till(s):
    box(s, (-2, 0, 6), (18, 17, 6), ink(33), 1.4)
    with s.at(-6, 0, 13, pitch=-24): box(s, (0, 0, 8), (3, 16, 9), ink(33), 1.2); face(s, (3.2, 13, 14), (0, -26, 0), (0, 0, -11), black)
    jar(s, 10, 34, 0, 6, 15, ink(56), brass); box(s, (12, -30, 6), (1, 7, 6), {'all': cream, 'front': tag(12)}, .3)
@shape()
def Stool(s):
    lathe(s, (0, 0, 70), [(0, 0), (17, 0), (18.5, 2), (18, 5.6), (13, 7), (0, 7.4)], ink(9), 20); tube(s, ring(17.6, 70.4), 1.1, brass, 6, True); tube(s, ring(17.5, 24), .95, brass, 6, True)
    [tube(s, [(12*math.cos(a), 12*math.sin(a), 70), (20*math.cos(a), 20*math.sin(a), .8)], 1.25, dark, 7) for a in np.arange(4)*math.pi/2+.78]
@shape()
def Table(s):
    lathe(s, (0, 0, 0), [(24, 0), (24, 1.2), (20, 2.4), (5, 4.6), (3.2, 8), (3.2, 66), (12, 71)], iron, 20); lathe(s, (0, 0, 0), [(33, 71), (35, 72), (35, 73.6), (34, 74.4), (0, 74.4)], cream, 32); tube(s, ring(35, 72.8, 32), 1., brass, 6, True)
    lathe(s, (-4, 6, 74.4), [(0, 0), (4, 0), (5, 6), (2.6, 13), (3.4, 16)], ink(17), 14)
    for k in range(5): a = k*1.3; tube(s, [(-4, 6, 88), (-4+4*math.cos(a), 6+4*math.sin(a), 97), (-4+8*math.cos(a), 6+8*math.sin(a), 103+k)], .3, ink(61), 5); lathe(s, (-4+8*math.cos(a), 6+8*math.sin(a), 102+k), [(0, 0), (2.6, 1.6), (3.2, 3.4), (1.4, 4), (0, 3)], ink((8, 12, 33)[k % 3]), 9)
    for x, y in ((14, -12), (-17, -14)): lathe(s, (x, y, 74.4), [(0, 0), (4, 0), (7, 1.2)], cream, 16); cup(s, x, y, 75, cream)
    box(s, (13, 14, 81), (3.4, .8, 6.6), {'all': WALNUT, 'front': tag(13)}, .3)
@shape()
def Chair(s):
    seat = [(0, 0), (18, 0), (20, 1), (20, 2.6), (18.6, 3.4)]; lathe(s, (0, 0, 43), seat, WALNUT, 22, 1., 1.02); lathe(s, (0, 0, 43), [(18.6, 3.4), (15, 3.9), (0, 3.2)], CANE, 22, 1., 1.02); tube(s, ring(15.5, 26), .8, wood, 6, True)
    for q in (-1, 1): tube(s, [(14, 13*q, 43), (17, 15*q, 20), (19, 16*q, .5)], 1.5, wood, 8); tube(s, [(-14, 13*q, 43), (-17, 15*q, 20), (-20, 16*q, .5)], 1.5, wood, 8)
    tube(s, [(-15-4*math.sin(a)-2, 18.5*math.cos(a), 45+44*math.sin(a)**.8) for a in np.linspace(0.02, math.pi-.02, 17)], 1.45, wood, 8); tube(s, [(-15-3.4*math.sin(a)-1.5, 11.5*math.cos(a), 45+33*math.sin(a)**.8) for a in np.linspace(.02, math.pi-.02, 13)], 1.05, wood, 7)
@shape()
def Pendant(s): lathe(s, (0, 0, 0), [(24, 0), (23, 5), (17, 13), (8, 19), (3.4, 21), (3.4, 27), (0, 28)], ink(16), 28); lathe(s, (0, 0, 0), [(2.8, 20), (7.4, 18), (16, 12.2), (22, 4.8), (23, 0)], cream, 28); tube(s, ring(23.6, 0, 28), .8, brass, 6, True)
@shape(True)
def PendantGlow(s): lathe(s, (0, 0, 2), [(0, 0), (5, 1), (7.6, 5), (7, 9), (3, 13)], cream, 16); lathe(s, (0, 0, 9), [(0, 0), (15, 0)], cream, 20)
@shape()
def Cord(s): tube(s, [(0, 0, 0), (0, 0, 100)], .5, black, 5)
@shape()
def Planter(s): lathe(s, (0, 0, 0), [(15, 0), (17, 1), (22, 38), (22.6, 42), (20, 42), (19, 37), (0, 37)], ink(16), 24); lathe(s, (0, 0, 0), [(0, 38.4), (19, 38)], ink(5), 16); plant(s, 0, 0, 38, 1.35, 17, 8, 82, .8); plant(s, 0, 0, 38, .9, 9, 18, 70, 1.3)
@shape()
def Bench(s):
    box(s, (0, 0, 19), (23, 80, 19), {'all': WALNUT, 'front': SLATS}, .6); box(s, (0, 0, 42), (24, 80, 4.2), ink(17), 2.4)
    for y, k, a in ((-58, rect(770, 1794, 250, 250), 14), (-24, ink(35), -8), (30, rect(1026, 1794, 250, 250), 10), (60, ink(8), -12)):
        with s.at(-13, y, 61, yaw=a, pitch=-14): box(s, (0, 0, 0), (5.2, 17, 16), k if k[0] == 'ink' else {'all': cream, 'front': k, 'back': k}, 4)
def frame(s, i): box(s, (0, 0, 0), (1.8, 31, 45), (dark, WALNUT)[i % 2], .7); box(s, (1.4, 0, 0), (.6, 28.6, 42.6), cream, .1); face(s, (2.2, 24.5, 37.5), (0, -49, 0), (0, 0, -75), rect(i*256+1, 1153, 254, 382))
def Frame0(s): frame(s, 0)
def Frame1(s): frame(s, 1)
def Frame2(s): frame(s, 2)
def Frame3(s): frame(s, 7)
for f_ in (Frame0, Frame1, Frame2, Frame3): shape()(f_)
def sign(s, i): box(s, (0, 0, 0), (2.6, 104, 53), WALNUT, 1); face(s, (2.8, 100, 49), (0, -200, 0), (0, 0, -98), rect(i*512+1, 1537, 510, 254))
@shape()
def SignCafe(s): sign(s, 0)
@shape()
def SignSurf(s): sign(s, 1)
@shape()
def SignGift(s): sign(s, 2)
def deck(s): box(s, (0, 0, 20), (24, 72, 20), {'all': OAK, 'front': BEADS}, .6); box(s, (0, 0, 41), (25, 73, 1.4), OAK, .5)
@shape()
def DeckCafe(s):
    deck(s); z = 42.4; lathe(s, (0, -44, z), [(9, 0), (9, 1), (2, 3), (2, 13), (17, 15), (17, 16), (0, 16)], cream, 24); pastry(s, 0, -44, z+16, 3); lathe(s, (2, -10, z), [(8, 0), (8, 1), (1.6, 3), (1.6, 7), (15, 9), (15, 10), (0, 10)], cream, 24); [pastry(s, 2+8*math.cos(a), -10+8*math.sin(a), z+10, 2) for a in np.arange(5)*1.256]
    plant(s, -4, 28, z+13, .62, 12, 21); lathe(s, (-4, 28, z), [(7, 0), (10, 12), (10.6, 14), (9, 14), (0, 12)], ink(33), 18); [bottle(s, 4+(k % 2)*8, 50+k*6, z, 24, ink((11, 12, 14)[k]), cream, (7, 13, 8)[k]) for k in range(3)]
    for i, y in ((0, -44), (4, -10), (7, 57)): face(s, (23, y+4.5, z+8), (0, -9, 0), (2, 0, -8), tag(i))
@shape()
def DeckSurf(s):
    deck(s); z = 42.4; [box(s, (-4, -52, z+3+k*6), (13, 17, 2.9), ink((17, 8, 12, 19)[k]), 1.6) for k in range(4)]; lathe(s, (2, -14, z+15), [(math.sin(t)*15, -math.cos(t)*15) for t in np.linspace(.02, 3.12, 11)], rect(768, 1794, 256, 250), 20, wrap=1.); lathe(s, (0, 22, z), [(20, 1), (20, 1.8), (10, 3.4), (9, 11), (7, 13), (0, 13.4)], ink(3), 26); tube(s, ring(9.6, z+4, 24, 0, 22), 1., ink(9), 6, True)
    [(lathe(s, (6+(k % 2)*7, 48+k*5, z), [(2.6, 0), (3, 1), (3, 12), (1.6, 14), (1.6, 17), (0, 17)], ink((12, 17, 8)[k]), 10)) for k in range(4) if k < 3]
    for i, y in ((1, -52), (5, -14), (9, 22), (0, 53)): face(s, (23, y+4.5, z+8), (0, -9, 0), (2, 0, -8), tag(i))
@shape()
def DeckGift(s):
    deck(s); z = 42.4; prof = ([(5, 0), (9, 6), (10, 14), (6, 22), (4, 27), (5.4, 30)], [(7, 0), (12, 4), (13, 9), (9, 15), (8, 17)], [(4, 0), (5, 8), (9, 17), (9.6, 24), (7, 25)])
    [lathe(s, (x, y, z), prof[k % 3], ink(c), 20) for k, (x, y, c) in enumerate(((0, -56, 17), (6, -30, 33), (-6, -8, 35), (4, 14, 18), (-4, 58, 32)))]; [box(s, (2, 36, z+4+k*8), (9-k*1.5, 9-k*1.5, 4), {'all': ink((40, 12, 8)[k])}, .4) for k in range(3)]; [box(s, (2, 36, z+4+k*8), (9.1-k*1.5, 1, 4.1), cream, .1) for k in range(3)]
    for i, y in ((3, -56), (1, -30), (2, 14), (14, 36)): face(s, (23, y+4.5, z+8), (0, -9, 0), (2, 0, -8), tag(i))
NEON = {'O': [[(3+3*math.sin(a), 5+5*math.cos(a)) for a in np.arange(17)*math.pi/8]], 'P': [[(0, 0), (0, 10), (3.4, 10), (5.4, 9), (5.8, 7.4), (5.4, 5.8), (3.4, 4.8), (0, 4.8)]], 'E': [[(5.4, 10), (0, 10), (0, 0), (5.4, 0)], [(0, 5.1), (4.4, 5.1)]], 'N': [[(0, 0), (0, 10), (5.8, 0), (5.8, 10)]]}
@shape(True)
def Neon(s):
    y = 17.
    for c in 'OPEN':
        [tube(s, [(0, y-a*1.35, b*1.55-7.7) for a, b in p], .75, ink(8), 7) for p in NEON[c]]; y -= 11.
    a = np.arange(28)*2*math.pi/28; tube(s, [(0, 26*np.sign(math.cos(t))*abs(math.cos(t))**.5, 14*np.sign(math.sin(t))*abs(math.sin(t))**.5) for t in a], .6, ink(18), 6, True)
@shape()
def NeonBack(s): box(s, (-2.4, 0, 0), (.5, 29, 17), black, .3); [tube(s, [(-2, y, 17), (-2, y, 60)], .15, chrome, 4) for y in (-22, 22)]; box(s, (-3.6, 0, -9), (1.2, 7, 3), black, .4)
@shape()
def Hours(s): box(s, (0, 0, 0), (.25, 13.4, 20.1), cream, .1); face(s, (.4, 13.2, 19.8), (0, -26.4, 0), (0, 0, -39.6), rect(1537, 769, 254, 382))
@shape()
def OpenCard(s): box(s, (0, 0, 0), (.4, 16, 8), ink(8), .2); face(s, (.6, 16, 8), (0, -32, 0), (0, 0, -16), rect(1793, 769, 254, 126)); tube(s, [(0, -12, 8), (0, 0, 22), (0, 12, 8)], .2, chrome, 4)
@shape()
def Bronze(s): box(s, (0, 0, 0), (50, 50, 50), ink(5), 3)                             # one metre each way, to be made as large as it has to be
@shape()
def Plate(s): face(s, (0, 50, 100), (0, -100, 0), (0, 0, -100), STEEL, True)
@shape()
def Pull(s):
    tube(s, [(0, 0, -64), (0, 0, 64)], 1.9, brass, 14); [lathe(s, (0, 0, z), [(1.9, -1.4), (2.5, -1), (2.5, 1), (1.9, 1.4)], brass, 14) for z in (-60, 60)]
    [tube(s, [(0, 0, z), (-10.5, 0, z)], 1.25, brass, 10) for z in (-46, 46)]
@shape()
def Boards(s):
    box(s, (-14, 0, 60), (3, 150, 3), OAK, .6); box(s, (-10, 0, 6), (18, 150, 6), OAK, .8); box(s, (-20, 0, 150), (3, 150, 3), OAK, .6)
    for i, y in enumerate((-122, -72, -22, 28, 78, 126)):
        L, W = 208+((i*37) % 5)*9, 26-(i % 3)*1.4; q = np.linspace(-1, 1, 23); w = W*np.clip(1-np.abs(q)**2.6, 0, 1)**.62; k = rect((i % 4)*128+1, 1793, 126, 254)
        with s.at(2, y, 12, pitch=8):
            for d, f in ((3.2, 1), (-3.2, -1)):
                p, n, uv = [], [], []
                for a, b in zip(q, w):
                    for c in (-1., -.6, 0., .6, 1.): p.append((d*(1-abs(c)**3*.9)-3*(a**2)*0, b*c, (a+1)*L/2)); n.append((f, c*.5, 0)); uv.append(((k[1]+k[3]*(.5-c*b/W*.5))/S, (k[2]+k[4]*(.5-a*.5))/S))
                s.add(p, n, uv, [t for r_ in range(22) for c in range(4) for t in ([r_*5+c, r_*5+c+1, r_*5+c+6], [r_*5+c, r_*5+c+6, r_*5+c+5])])
@shape()
def Rail(s):
    [tube(s, [(-22, y, 1.5), (22, y, 1.5)], 1.6, iron, 8) for y in (-68, 68)]; [tube(s, [(0, y, 1.5), (0, y, 150)], 1.5, iron, 8) for y in (-68, 68)]; tube(s, [(0, -72, 150), (0, 72, 150)], 1.5, iron, 8)
    for i in range(17):
        y = -60+i*7.5+rng.random()*2; c = ink((8, 17, 12, 33, 19, 0, 21, 15, 35, 14)[i % 10]); h = 66+(i*7 % 4)*5
        with s.at(0, y, 146, yaw=(rng.random()-.5)*16): tube(s, [(0, 0, 4), (0, 0, 0), (17, 0, -7)], .35, chrome, 4); box(s, (0, 0, -9-h/2), (21, 1.7, h/2), c, 1.6); box(s, (0, 0, -20), (27, 1.4, 9), c, 1.4)
@shape()
def TeeWall(s):
    face(s, (0, 50, 240), (0, -100, 0), (0, 0, -240), BEADS)
    T = np.array([(-14, 0), (-9, 2), (9, 2), (14, 0), (31, -12), (25, -24), (17, -18), (17, -58), (-17, -58), (-17, -18), (-25, -24), (-31, -12)], float); i = int(rng.integers(4))
    for z, k in ((226, 0), (150, 2)):
        c = ink((0, 17, 33, 21)[k]); s.add([(4, -a, z+b) for a, b in T]+[(4, 0, z-26)], [(1, 0, 0)]*13, uvs(c, np.zeros(13), np.zeros(13), 1, 1), [[j, (j+1) % 12, 12] for j in range(12)]); face(s, (4.4, 13, z-12), (0, -26, 0), (0, 0, -26), rect(1025+k*256, 513, 254, 254))
    for z in (30, 62): box(s, (15, 0, z), (15, 50, 1.4), OAK, .4); [box(s, (15, y, z+3.4+j*4), (12, 13, 1.9), ink((17, 8, 33, 12, 19, 35)[(j+int(y)) % 6]), .9) for y in (-32, 0, 32) for j in range(4+(int(y) % 2))]
@shape()
def Shelves(s):
    [box(s, (0, y, 105), (16, 1.6, 105), WALNUT, .5) for y in (-48.4, 48.4)]; box(s, (-15.4, 0, 105), (.6, 47, 104), CORAL, .1)
    for j, z in enumerate((8, 48, 88, 128, 168, 208)): box(s, (0, 0, z), (16, 47, 1.5), WALNUT, .4)
    face(s, (9, 45, 40), (0, -56, 0), (0, 0, -29), rect(769, 513, 254, 126)); box(s, (0, 17, 24), (8.8, 28, 14.5), dark, .1, only=('top', 'left', 'right')); face(s, (9, 14, 160), (0, -58, 0), (0, 0, -29), rect(769, 641, 254, 126))
    P = ([(4, 0), (8, 5), (8.6, 12), (4, 20), (5, 24)], [(6, 0), (10, 3), (11, 8), (9, 12)], [(3.6, 0), (4.4, 8), (7.6, 15), (8, 21), (6, 22)])
    for z, ys in ((9.5, (-38, -20)), (49.5, (-38, -16, 6, 26)), (89.5, (-36, -14, 10, 34)), (129.5, (26, 40)), (169.5, (-38, -18, 2, 22, 40))):
        for y in ys:
            q = int(rng.integers(5)); c = ink((17, 8, 33, 35, 18, 12, 32, 40, 44, 15)[int(rng.integers(10))])
            if q < 3: lathe(s, (2, y, z), P[q], c, 16)
            elif q == 3: box(s, (2, y, z+8), (8, 8, 8), {'all': c, 'front': label(int(rng.integers(16)))}, .4)
            else: jar(s, 2, y, z, 6.5, 16, c, brass)
    face(s, (16.4, 5, 46), (0, -10, 0), (0, 0, -7), tag(1)); face(s, (16.4, 30, 86), (0, -10, 0), (0, 0, -7), tag(6))


# ---- The shops of seven kinds.
CHESS, CLAY, PLUM, SAGE, BISCUIT = 2, 6, 8, 12, 58
sleeve = lambda i: rect(768+(i % 8)*128+1, 1409, 126, 126)
stripes, gingham, prices = rect(1793, 961, 62, 190), rect(1857, 961, 62, 190), rect(1921, 961, 126, 190)
flat = lambda s, k: face(s, (-50, 50, 0), (0, -100, 0), (100, 0, 0), k)
wine, leaves = ink(10), (ink(60), ink(62), ink(61), ink(15), ink(14))
blooms = (ink(8), ink(12), ink(23), ink(22), ink(33), ink(24), ink(13), ink(32))
def bloom(s, x, y, z, r, k): lathe(s, (x, y, z), [(r*.25, 0), (r, r*.75), (r*.5, r*.95), (0, r*.5)], k, 6)
def tuft(s, x, y, z, R, H, many, seed, skins=leaves, droop=0.):
    """Leaves in a pot: each a bent blade that one sees from either side."""
    r = np.random.default_rng(seed)
    for k in range(many):
        a = k*2.4+r.random()*.6; L, h, w = R*(.6+.5*r.random()), H*(.6+.5*r.random()), R*.16+1.1; side = np.array([-math.sin(a), math.cos(a), 0]); t = np.array([0., .4, .75, 1.]); c = np.column_stack((x+L*t*math.cos(a), y+L*t*math.sin(a), z+h*np.sin(t*2.)-droop*t*t)); wide = w*np.array([.35, 1., .8, .05]); up_ = np.array([-math.cos(a)*.5, -math.sin(a)*.5, .8])
        q = np.vstack((c-side*wide[:, None], c+side*wide[:, None])); tr = [f for i in range(3) for f in ([i, i+4, i+5], [i, i+5, i+1])]; uv = uvs(skins[k % len(skins)], np.zeros(8), np.zeros(8), 1, 1); s.add(q, np.tile(up_, (8, 1)), uv, tr); s.add(q-up_*.12, np.tile(-up_, (8, 1)), uv, tr)
def bunch(s, x, y, z, R, H, many, seed, k):
    tuft(s, x, y, z, R*1.05, H*.72, 7, seed); r = np.random.default_rng(seed+99)
    for i in range(many): a, q = i*2.4, math.sqrt((i+.5)/many); bloom(s, x+R*q*math.cos(a), y+R*q*math.sin(a), z+H*(1.02-.42*q*q)+r.random()*3, R*.25+r.random()*1.4, blooms[(k if r.random() < .8 else k+3) % 8])
def pail(s, x, y, z, r, h, k): lathe(s, (x, y, z), [(r*.78, 0), (r, h), (r*.9, h), (0, h*.86)], k, 10)
def loaf(s, x, y, z, k, seed=0, lean=None):
    r = np.random.default_rng(seed); crust = ink((3, 57, 58, 56)[seed % 4])
    if k == 0: lathe(s, (x, y, z), [(7, 0), (10, 3), (9.2, 6.6), (5.4, 9.4)], crust, 10); lathe(s, (x, y, z), [(5.4, 9.4), (0, 10.6)], ink(59), 10)
    if k == 1: box(s, (x, y, z+4.4), (11, 5.6, 4.4), crust, 1.8); box(s, (x, y, z+10.2), (11.6, 6.4, 3), crust, 2.6)
    if k == 2:                                       # upright in a basket
        with s.at(x, y, z, **(lean or dict(pitch=(r.random()-.5)*14, roll=(r.random()-.5)*16))):
            lathe(s, (0, 0, 0), [(1.4, 0), (3.1, 5), (3.5, 22), (3.3, 42), (2., 54), (0, 58)], crust, 8)
            for h in (17, 27, 37, 46):               # where the knife went
                with s.at(3.1-(h > 40)*.5, 0, h, roll=38): box(s, (0, 0, 0), (.35, 2.7, .75), ink(59), 0, only=('front', 'top', 'low'))
def stand(s, front, top, body=dark): box(s, (0, 0, 20), (24, 72, 20), {'all': body, 'front': front}, .6); box(s, (0, 0, 41), (25, 73, 1.4), top, .5)
@shape()
def FloorDark(s): flat(s, WALNUT)
@shape()
def FloorClay(s): flat(s, CLAY)
@shape()
def FloorCream(s): flat(s, BISCUIT)
@shape()
def FloorChess(s): flat(s, CHESS)
@shape()
def WallPlum(s): up(s, PLUM)
@shape()
def WallSage(s): up(s, SAGE)
@shape()
def WallWhite(s): up(s, WHITE_TILE)
@shape()
def WallWine(s): up(s, wine); [box(s, (1, 0, z), (1.4, 50, h), wine, .5, only=('front', 'top', 'low')) for z, h in ((8, 8), (92, 3))]; box(s, (1.4, 0, 98), (2.4, 50, 2), brass, .6, only=('front', 'top', 'low')); [box(s, (.8, y, 52), (.9, 20, 30), wine, .6, only=('front', 'top', 'low', 'left', 'right')) for y in (-25, 25)]
@shape()
def CoverWall(s):
    for j, z in enumerate((74, 112, 150, 188)):
        box(s, (5, 0, z), (5, 98, .9), OAK, 0); box(s, (9.6, 0, z+1.6), (.5, 98, 1.8), OAK, 0)
        for i, y in enumerate((81, 48.6, 16.2, -16.2, -48.6, -81)):
            with s.at(7, y, z+1, pitch=7): box(s, (0, 0, 15.4), (.4, 15.2, 15.2), {'all': black, 'front': sleeve((i*3+j*5+(i*j) % 3) % 8)}, 0, only=('front', 'top', 'left', 'right'))
@shape()
def RecordBin(s):
    box(s, (0, 0, 35), (27, 50, 29), {'all': WALNUT, 'front': OAK}, .6); box(s, (-3, 0, 3), (22, 46, 3), black, 0); [box(s, (27.4, y, 36), (.8, 15.4, 24), WALNUT, .4, only=('front', 'top', 'low', 'left', 'right')) for y in (-33, 0, 33)]
    [box(s, (0, y, 77), (27, .9, 13), WALNUT, .3) for y in (-49, -16.6, 16.6, 49)]; box(s, (27.4, 0, 73), (.9, 50, 9), WALNUT, .3); box(s, (-27.4, 0, 78), (.9, 50, 14), WALNUT, .3)
    for b, y in enumerate((-33, 0, 33)):
        for k in range(10):
            with s.at(-22+k*4.4, y, 65, pitch=13+(k*7+b*3) % 5): box(s, (0, 0, 15.2), (.45, 15, 15.2), {'all': ink((8, 17, 12, 21, 33, 31, 1, 22)[(k*3+b) % 8]), 'front': sleeve((k*5+b*3) % 8)}, 0, only=('front', 'top', 'back'))
        with s.at(-4+b*6, y, 65, pitch=13): box(s, (0, 6-b*5, 33), (.5, 6, 4), cream, 0)
@shape()
def FlowerStand(s):
    for x, z in ((26, 16), (0, 44), (-26, 72)): box(s, (x, 0, z-1.4), (14, 68, 1.4), OAK, .5); box(s, (x+13, 0, z/2-1), (.9, 68, z/2-1), ink(25), .3, only=('front', 'top'))
    [box(s, (0, y, 20), (38, 1.2, 14), OAK, .3) for y in (-66, 66)]
    for j, (x, z) in enumerate(((26, 16), (0, 44), (-26, 72))):
        for i, y in enumerate((-50, -17, 17, 50)): k = i*3+j*2; pail(s, x, y, z, 11.4, 22, ink((46, 40, 47)[(i+j) % 3])); bunch(s, x, y, z+20, 15, 25+j*3, 10, k+j*17, k)
    for i, y in ((1, -50), (3, 17)): face(s, (40.6, y+5, 12), (0, -10, 0), (0, 0, -9), tag(i))
@shape()
def FlowerShelf(s):
    [box(s, (x, y, 110), (1.4, 1.4, 110), cream, .3) for x in (-15, 13) for y in (-48, 48)]
    for j, z in enumerate((26, 72, 118, 164, 210)):
        box(s, (-1, 0, z), (15.6, 50, 1.5), cream, .4); n = (3, 4, 3, 4, 3)[j]
        for i in range(n):
            y = -50+100*(i+.5)/n; q = (i*5+j*3) % 7; r = 8+(q % 3)*1.4; h = 13+(q % 2)*3; pail(s, 0, y, z+1.5, r, h, ink((32, 24, 58, 16, 33, 12, 57)[q]))
            if (i+j) % 3 == 0: bunch(s, 0, y, z+h, 13, 15, 7, q+j*7+i, q+j)
            else: tuft(s, 0, y, z+h, 17, 17, 9, q+j*5+i, droop=(26. if (i+j) % 3 == 1 and j > 1 else 4.))
@shape()
def HangPlant(s):
    lathe(s, (0, 0, 0), [(0, -15), (9, -14), (15, -6), (16.4, 1), (14.6, 1), (0, -2)], ink(57), 12); tuft(s, 0, 0, 0, 30, 20, 16, 5, droop=52.); tuft(s, 0, 0, 0, 20, 24, 10, 6, droop=8.); [tube(s, [(15.5*math.cos(a), 15.5*math.sin(a), 0), (0, 0, 45)], .35, tan, 4) for a in (0, 2.09, 4.19)]
@shape()
def BreadRack(s):
    box(s, (0, 0, 45), (19, 50, 45), OAK, .5); [box(s, (19.6, y, 46), (.9, 23.4, 36), WALNUT, .7) for y in (-24.6, 24.6)]; box(s, (1, 0, 92), (21, 50, 2), OAK, .6); face(s, (-18, 50, 240), (0, -100, 0), (0, 0, -146), WALNUT); [box(s, (-6, y, 166), (12, 1.3, 72), OAK, .3) for y in (-48.6, 48.6)]
    for z in (138, 184, 230): box(s, (-5, 0, z), (13.5, 50, 1.6), OAK, .5)
    [loaf(s, 2, -39+i*19.5, 94, 0, i) for i in range(5)]; [loaf(s, -5, -38+i*15.2, 139.6, 1, i+(i > 2)) for i in range(6)]
    for i, y in enumerate((-30, 0, 30)): lathe(s, (-5, y, 185.6), [(9, 0), (12.6, 13), (11.4, 13), (0, 9)], CANE, 12); [loaf(s, -5+5.6*math.cos(a), y+5.6*math.sin(a), 193, 0 if i == 1 else 0, i+int(a)) for a in (0., 3.1)] if i == 1 else [loaf(s, -5+5*math.cos(a), y+5*math.sin(a), 187, 2, int(a*3)+i) for a in (0., 2.1, 4.2)]
    for i, y in ((4, -20), (0, 20)): face(s, (22.4, y+5, 91), (0, -10, 0), (0, 0, -7), tag(i))
@shape()
def BarberStation(s):
    box(s, (15, 0, 44), (15, 58, 40), wine, .8); [box(s, (30.4, y, 64-j*26), (.8, 26, 11), wine, .7) for y in (-28.6, 28.6) for j in range(2)]; [box(s, (32, y, 64-j*26), (.9, 6, .9), brass, .3) for y in (-28.6, 28.6) for j in range(2)]; box(s, (16, 0, 86), (17, 60, 2.2), MARBLE, .8)
    box(s, (2, 0, 148), (2, 46, 50), brass, 1); face(s, (4.4, 42.5, 194.5), (0, -85, 0), (0, 0, -93), chrome)
    g = (ink(17), ink(12), ink(8), ink(20), ink(3)); [bottle(s, 12+(i % 2)*7, -52+i*8.4, 88.2, 17+(i*5) % 9, g[i % 5], chrome, (4, 12, 15, 11, 3)[i % 5]) for i in range(5)]
    lathe(s, (15, 20, 88.2), [(5, 0), (5, 15), (5.4, 15), (5.4, 17), (0, 17.6)], ink(20), 12); [tube(s, [(15+q, 20+q, 104), (15+q*2.4, 20+q*2.2, 113)], .5, black, 5) for q in (-1.4, 0, 1.4)]; [box(s, (14, 42, 90.4+k*4), (9, 11, 1.8), ink((24, 40, 24, 33)[k]), 1.2) for k in range(4)]
@shape(True)
def BarberGlow(s): [lathe(s, (6.4, y, z), [(0, -2.6), (2.3, -1.4), (2.7, .4), (1.7, 2.3), (0, 2.8)], ink(47), 8) for y, z in [(q, 201) for q in (-34, -11.5, 11.5, 34)]+[(q, z) for q in (-49, 49) for z in (112, 134, 156, 178)]]
@shape()
def BarberChair(s):
    red = ink(9); lathe(s, (0, 0, 0), [(30, 0), (31, 2), (28, 4.4), (12, 7), (7.4, 11), (7.4, 42), (12, 46)], chrome, 20); box(s, (0, 0, 49), (24, 25, 3.4), chrome, 1.2); box(s, (1, 0, 57), (25, 25, 5.6), red, 3.2); box(s, (26.4, 0, 57), (.7, 23, 2), cream, .3)
    with s.at(-23, 0, 62, pitch=11): box(s, (0, 0, 27), (5, 23.5, 27), red, 3.6); [box(s, (5.2, 0, z), (.5, 21, .7), wine, .2) for z in (18, 36)]; box(s, (-5.4, 0, 27), (.7, 21, 24), chrome, .3); [tube(s, [(-1, y, 52), (-1, y, 62)], .9, chrome, 6) for y in (-6, 6)]; box(s, (1, 0, 67), (4, 13, 6.4), red, 2.6)
    for y in (-29, 29): tube(s, [(-20, y*.9, 50), (-19, y, 72), (18, y, 74), (22, y*.9, 52)], 1.5, chrome, 7); box(s, (0, y, 76.4), (18, 4, 2.6), red, 1.6)
    [tube(s, [(22, y, 48), (38, y, 30), (45, y, 15)], 1.3, chrome, 6) for y in (-13, 13)]; box(s, (47, 0, 14), (7, 18, 1.2), chrome, .5)
@shape(True)
def PoleGlow(s): lathe(s, (0, 54, 0), [(8.6, 62), (8.6, 118)], stripes, 18, wrap=2.); lathe(s, (0, 54, 0), [(3, 125), (6.6, 128), (7.4, 133), (5, 138.4), (0, 140)], cream, 12)
@shape(True)
def Strip(s): box(s, (0, 0, 0), (5.4, 62, 2.4), ink(47), .5)
@shape(True)
def Groove(s): [tube(s, ring_, .95, k, 6, True) for ring_, k in (([(0, 40*math.cos(a), 40*math.sin(a)) for a in np.arange(30)*math.pi/15], ink(9)), ([(0, 29*math.cos(a), 29*math.sin(a)) for a in np.arange(26)*math.pi/13], ink(17)), ([(0, 10*math.cos(a), 10*math.sin(a)) for a in np.arange(16)*math.pi/8], ink(12)))]; tube(s, [(1.6, -44, 34), (1.6, -36, 6), (1.6, -21, -9)], .95, cream, 6)
def board_(s, k, edge): box(s, (0, 0, 0), (2.6, 104, 53), edge, 1); face(s, (2.8, 100, 49), (0, -200, 0), (0, 0, -98), k)
@shape()
def SignRecords(s): board_(s, rect(769, 1153, 510, 254), black)
@shape()
def SignFlowers(s): board_(s, rect(1281, 1153, 510, 254), OAK)
@shape()
def SignBakery(s): board_(s, rect(1537, 1537, 510, 254), WALNUT)
@shape()
def SignBarber(s): board_(s, rect(1537, 1793, 510, 254), brass)
@shape()
def DeckRecords(s):
    stand(s, PLUM, black, ink(22)); z = 42.4
    for y in (-57, 57):                               # two boxes that sing
        box(s, (-6, y, z+27), (14, 14.4, 27), WALNUT, .8); box(s, (8.2, y, z+27), (.5, 13, 25.4), black, .2)
        for h, r in ((18, 10.4), (40, 5.6)): lathe_x(s, (8.6, y, z+h), [(r, 0), (r*.92, 1.4), (r*.72, .2), (r*.3, -1.2)], ink(30)); lathe_x(s, (8.6, y, z+h), [(r*.32, -.8), (0, 1.2)], ink(45)); lathe_x(s, (8.6, y, z+h), [(r*1.08, -.1), (r*1.04, 1.), (r*.94, 1.)], chrome)
    box(s, (-2, -14, z+5), (17, 22, 5), OAK, 1.); lathe(s, (-2, -10, z+10), [(15.4, 0), (15.4, 1.6), (0, 1.8)], black, 26); [tube(s, ring(r, z+11.8, 26, -2, -10), .16, ink(30), 4, True) for r in (13, 10)]; lathe(s, (-2, -10, z+11.8), [(5, 0), (5, .3), (0, .3)], ink(8), 16); lathe(s, (9, -30, z+10), [(3, 0), (3, 4), (0, 4.4)], chrome, 12); tube(s, [(9, -30, z+13), (4, -24, z+13.4), (0, -17, z+12.6)], .5, chrome, 6)
    box(s, (0, 27, z+9), (15, 1, 9), OAK, .3); box(s, (0, 41, z+9), (15, 1, 9), OAK, .3); [box(s, (x, 34, z+6), (1, 7, 6), OAK, .3) for x in (-14, 14)]
    for k in range(5):
        with s.at(-10+k*4.6, 26, z+1, pitch=12-k): box(s, (0, 6, 15.2), (.45, 14.6, 15.2), {'all': ink((8, 17, 12, 22, 33)[k]), 'front': sleeve(k+1)}, 0)
@shape()
def DeckFlowers(s):
    stand(s, OAK, OAK, OAK); z = 42.4
    for i, (x, y, r, h) in enumerate(((-6, -55, 12, 26), (10, -30, 9.6, 14), (-8, -8, 12, 30), (11, 16, 9.6, 13), (-6, 34, 12, 27), (9, 58, 10, 15))): pail(s, x, y, z, r, h, ink((46, 32, 40, 24, 47, 33)[i])); bunch(s, x, y, z+h-2, 17-(i % 2)*4, 27-(i % 2)*9, 13-(i % 2)*4, i*5+3, (0, 5, 2, 1, 3, 4)[i])
    for i, y in ((4, -30), (14, 16)): face(s, (24.4, y+4.5, z+7), (0, -9, 0), (1.4, 0, -7), tag(i))
@shape()
def DeckBakery(s):
    stand(s, WHITE_TILE, OAK, cream); z = 42.4; box(s, (3, 0, z+.4), (22.4, 70, .4), {'all': gingham}, .1); face(s, (25.6, 70, z+.6), (0, -140, 0), (0, 0, -15), gingham)
    lathe(s, (-6, -52, z), [(12, 0), (15.4, 30), (14, 30), (0, 24)], CANE, 14); [loaf(s, -6+(3+k % 3*3.4)*math.cos(k*2.4), -52+(3+k % 3*3.4)*math.sin(k*2.4), z+4, 2, k) for k in range(7)]
    lathe(s, (0, -14, z), [(8, 0), (8, 1), (2, 3), (2, 10), (18, 12), (18, 13), (0, 13)], cream, 22); [lathe(s, (0, -14, z), p, k, 22) for p, k in (([(15, 13), (15, 23), (14, 24), (0, 24)], ink(34)), ([(10.4, 24), (10.4, 33), (9.6, 34), (0, 34)], cream), ([(6, 34), (6, 41), (5.4, 42), (0, 42)], ink(34)))]; [lathe(s, (r*math.cos(a), -14+r*math.sin(a), h), [(0, 0), (1.7, 1), (1.5, 2.6), (0, 3.2)], ink(9), 6) for r, h, n in ((12.6, z+24, 8), (8, z+34, 6), (0, z+42, 1)) for a in np.arange(n)*2*math.pi/n]
    lathe(s, (2, 24, z), [(14, 0), (18, 9), (16.6, 9), (0, 6)], CANE, 14); [loaf(s, 2+8.6*math.cos(a), 24+8.6*math.sin(a), z+5, 0, int(a*2)) for a in (0., 2.1, 4.2)]; loaf(s, 2, 24, z+13, 0, 2)
    [loaf(s, -2, 48+i*13.4, z+1+(i % 2)*.1, 1, i) for i in range(2)]; loaf(s, -2, 54.6, z+14.6, 1, 2)
    for i, y in ((7, -14), (4, 24), (0, 55)): face(s, (23, y+4.5, z+8), (0, -9, 0), (2, 0, -8), tag(i))
@shape()
def DeckBarber(s):
    stand(s, wine, MARBLE, wine); z = 42.4; g = (ink(17), ink(12), ink(8), ink(20), ink(3), ink(33))
    lathe(s, (0, 54, z), [(13, 0), (13, 2), (8, 4), (5, 7), (5, 13), (9.6, 15), (9.6, 19.6)], chrome, 18); lathe(s, (0, 54, z), [(9.6, 75.6), (9.8, 79), (5, 82), (3, 83)], chrome, 18); [tube(s, ring(9.3, q, 18, 0, 54), .7, brass, 5, True) for q in (z+19.8, z+75.4)]
    for i in range(6): bottle(s, -8+(i % 2)*9, -60+i*8, z, 24+(i*7) % 8, g[i], (chrome, black)[i % 2], (4, 12, 15, 11, 3, 6)[i])
    with s.at(-2, 4, z, pitch=12): box(s, (0, 0, 21), (1, 13.6, 20.6), brass, .4); face(s, (1.2, 12.8, 40.8), (0, -25.6, 0), (0, 0, -39.6), prices)
    [box(s, (4, 29, z+2+k*4), (10, 8.4, 1.9), ink((24, 40, 24)[k]), 1.2) for k in range(3)]; lathe(s, (12, -16, z), [(4, 0), (5, 5), (4.4, 7), (0, 6)], cream, 12); tube(s, [(12, -16, z+6), (12, -13, z+13)], 1.1, WALNUT, 7)


# ---- Restock.phs: walls and racks of goods once more, as somebody left them who serves customers and not a ruler: in groups, with gaps where something was sold, none quite straight. Two of each, which take
# turns along a wall. They stay inside the box of the shape whose place they take, so the plan of the shops holds for them as it is (Tools/ShopDepth/plan.cpp looks). The two old bundles stay as they were.
AGAIN = []
def again(name):
    def take(f):
        for turn in (0, 1): s = Shape(); s.name = name; s.lit = False; f(s, np.random.default_rng(len(AGAIN)*31+7), turn); AGAIN.append(s)
        return f
    return take
def off(r, k): return (r.random()-.5)*2*k
def foot(s, x, y, z, hx_, hy): box(s, (x, y, z+.12), (hx_, hy, .12), black, 0, only=('top',))                  # the dark under what stands on a board
def round_foot(s, x, y, z, r): lathe(s, (x, y, z), [(r, .24), (0, .24)], black, 16)                           # the same under what is round
@again('TeeWall')
def TeeWall2(s, r, turn):
    face(s, (0, 50, 240), (0, -100, 0), (0, 0, -240), BEADS)
    T = np.array([(-14, 0), (-9, 2), (9, 2), (14, 0), (31, -12), (25, -24), (17, -18), (17, -58), (-17, -58), (-17, -18), (-25, -24), (-31, -12)], float)
    for z, k in ((226, turn), (150, 2+turn)):
        c = ink((0, 17, 33, 21)[k]); y, a_ = off(r, 5), math.radians(off(r, 2.4)); ca, sa = math.cos(a_), math.sin(a_); q = [(-(a*ca-b*sa)+y, z+a*sa+b*ca) for a, b in T]
        tube(s, [(0, y, z+1.9), (5.6, y, z+1.9), (5.6, y, z+3.6)], .28, chrome, 5)                              # out of the wall, through the neck and up: the shirt hangs on it
        s.add([(4+(1.2 if b < -50 else 0), h, v) for (h, v), (a, b) in zip(q, T)]+[(4.6, y, z-26)], [(1, 0, 0)]*13, uvs(c, np.zeros(13), np.zeros(13), 1, 1), [[j, (j+1) % 12, 12] for j in range(12)]); face(s, (5.05, 13+y, z-12+13*sa), (0, -26*ca, -26*sa), (0, 26*sa, -26*ca), rect(1025+k*256, 513, 254, 254))
    for z, row in ((30, ((-34, 5), (-7, 3), (20, 4))), (62, ((-33, 2), (4, 5), (32, 1)))):
        box(s, (14.8, 0, z), (14.8, 50, 1.4), OAK, .4)
        for i, (y, many) in enumerate(row):
            y = -y if turn else y; many = max(1, many-(turn and i == 1)); c = int(r.integers(6)); foot(s, 15, y, z+1.4, 12, 13)
            for j in range(many):
                with s.at(15+off(r, .8), y+off(r, .9), z+3.4+j*3.9, yaw=off(r, 4)): box(s, (0, 0, 0), (11.6, 12.2-off(r, .5), 1.85), ink((17, 8, 33, 12, 19, 35)[(c+(j > 2)) % 6]), .9)
    face(s, (30, 24 if turn else -4, 65.5), (0, -10, 0), (0, 0, -7), tag(5)); face(s, (30, -20, 33.5), (0, -10, 0), (0, 0, -7), tag(9))
@again('Shelves')
def Shelves2(s, r, turn):
    [box(s, (0, y, 105), (16, 1.6, 105), WALNUT, .5) for y in (-48.4, 48.4)]; box(s, (-15.4, 0, 105), (.6, 47, 104), CORAL, .1)
    for z in (8, 48, 88, 128, 168, 208): box(s, (0, 0, z), (16, 47, 1.5), WALNUT, .4)
    m = -1 if turn else 1
    P = ([(4, 0), (8, 5), (8.6, 12), (4, 20), (5, 24)], [(6, 0), (10, 3), (11, 8), (9, 12)], [(3.6, 0), (4.4, 8), (7.6, 15), (8, 21), (6, 22)])
    def books(y0, wide, z, q):
        face(s, (9, y0+wide/2, z+29), (0, -wide, 0), (0, 0, -29), rect(769, 513+128*turn, int(254*min(1, wide/56)), 126)); box(s, (0, y0, z+14.5), (8.8, wide/2, 14.5), dark, .1, only=('top', 'left', 'right')); foot(s, .6, y0, z, 9.8, wide/2+1.4)
        if q:                                                                                           # the last one leans on the rest
            with s.at(0, y0+q*(wide/2+9.2), z+.44, roll=q*17): box(s, (0, 0, 13), (8.4, 1.5, 13), ink((9, 21)[turn]), .3)
            foot(s, .6, y0+q*(wide/2+9.2), z, 9.8, 2.9)
    books(m*20, 44, 9.5, -m); books(-m*18, 50, 129.5, m)
    # Of each board: what stands there in groups, the same thing twice or three times, then a gap.
    for z, groups in ((9.5, ((-34, 0, 1),)), (49.5, ((-24.5, 1, 2), (21.6, 2, 3))), (89.5, ((-21, 3, 3), (27.4, 0, 2))), (129.5, ((32, 4, 2),)), (169.5, ((-24, 4, 3), (29, 1, 1)))):
        for y0, q, many in groups:
            c = ink((17, 8, 33, 35, 18, 12, 32, 40, 44, 15)[int(r.integers(10))]); lab = int(r.integers(16)); step = (19, 21, 16.7, 17, 14)[q]; many = max(1, many-(turn and many > 2))
            for i in range(many):
                y = m*(y0+(i-(many-1)/2)*step)+off(r, .4); x = 2.4+off(r, 2.2)
                if q < 3: k = (1, .9, 1)[q]-.09*r.random(); round_foot(s, x, y, z, P[q][0][0]*k+1.5); lathe(s, (x, y, z), [(a*k, b*k) for a, b in P[q]], c, 16)
                elif q == 3:
                    with s.at(x, y, z, yaw=off(r, 4)): box(s, (0, 0, 7.6), (7.6, 7.6, 7.6), {'all': c, 'front': label(lab)}, .4); foot(s, 0, 0, 0, 8.9, 8.9); i == 1 and foot(s, 0, 0, 15.2, 7.3, 7.3)
                    if i == 1:
                        with s.at(x-1, y+m*1.5, z+15.2, yaw=off(r, 14)): box(s, (0, 0, 7.6), (7.6, 7.6, 7.6), {'all': c, 'front': label(lab)}, .4)
                else: round_foot(s, x, y, z, 7.2); lathe(s, (x, y, z), [(5.7, 0), (6.3, 1), (6.3, 13.1), (5.4, 14.4)], c, 12); lathe(s, (x, y, z), [(5.8, 14.4), (5.8, 16), (0, 16)], brass, 12)
    for y, z, t in ((26, 46, 1), (-22, 86, 6), (28, 166, 7)): face(s, (16.4, m*y+5, z+3.4), (0, -10, 0), (0, 0, -7), tag(t))
@again('CoverWall')
def CoverWall2(s, r, turn):
    kinds = [int(k) for k in r.permutation(8)]
    for j, z in enumerate((74, 112, 150, 188)):
        box(s, (5, 0, z), (5, 98, .9), OAK, 0); box(s, (9.3, 0, z+1.6), (.5, 98, 1.8), OAK, 0); box(s, (.4, 0, z+3), (.4, 97, 2.2), black, 0, only=('front',))
        y = 96.-6*r.random(); i = 0; gap = int(r.integers(2, 5)); spines = (j+turn) % 4 == 2
        while y > -66:
            if i == gap: y -= 17+9*r.random(); i += 1; continue                                             # sold
            if spines and i == 1:                                                                       # a hand of records with their backs to the room
                foot(s, 4.75, y-10.2, z+.9, 3.9, 10.9)
                for k in range(11):
                    with s.at(4.75, y-1.6-k*1.72, z+1, roll=5+off(r, 1.2)): box(s, (0, 0, 14.8), (3.9, .5, 14.8), ink((8, 17, 12, 21, 33, 31, 1, 22, 11)[(k*4+j) % 9]), 0, only=('front', 'top', 'left', 'right'))
                y -= 25; i += 1; continue
            foot(s, 5, y-15.4, z+.9, 3.7, 16.4); k = kinds[(i*3+j*2+(i > 2)) % 8]; deep = 1+int(r.random() < .45)
            for d in range(deep):                                                                       # sometimes one more of it behind
                aside = d and off(r, 2.6); pose = dict(pitch=7+off(r, 1.6), yaw=off(r, 2.6), roll=off(r, .9)); lean = lean if d else pose          # it leans as the first does
                with s.at(7-d*1.5, y-15.4+aside, z+1, **lean): box(s, (0, 0, 15.2), (.4, 15, 15), {'all': black, 'front': sleeve(k)}, 0, only=('front', 'top', 'left', 'right'))
            y -= 31.4+3.4*r.random(); i += 1
        if j % 2 == turn: face(s, (10.1, (40, -30)[turn]+off(r, 20), z+5.3), (0, -8, 0), (0, 0, -6), tag((0, 13)[j > 1]))
@again('RecordBin')
def RecordBin2(s, r, turn):
    box(s, (0, 0, 35), (27, 50, 29), {'all': WALNUT, 'front': OAK}, .6); box(s, (-3, 0, 3), (22, 46, 3), black, 0); [box(s, (27.4, y, 36), (.8, 15.4, 24), WALNUT, .4, only=('front', 'top', 'low', 'left', 'right')) for y in (-33, 0, 33)]
    [box(s, (0, y, 77), (27, .9, 13), WALNUT, .3) for y in (-49, -16.6, 16.6, 49)]; box(s, (27., 0, 73), (.9, 50, 9), WALNUT, .3); box(s, (-27.4, 0, 78), (.9, 50, 14), WALNUT, .3); face(s, (-26, 48, 65.2), (0, -96, 0), (52, 0, 0), black)
    for b, y in enumerate((-33, 0, 33)):
        many = ((12, 8, 10), (9, 12, 7))[turn][b]; at = -20.4; split = 4+int(r.integers(3)); tilt = 14.
        for k in range(many):                                                                           # leafed through as far as split: these lean forward, the rest back
            fore = k >= split; at += 2.3+(5.4 if k == split else 0)+r.random()*.8; one = (k == split-1 and b == turn)
            if at > 18.2: break
            aside, tip, twist = off(r, .5), (-6 if fore else 14)+off(r, 2), off(r, 1.4)
            if one: here, tip, twist = last+1.05/math.cos(math.radians(tilt))-3.6*math.tan(math.radians(tilt)), tilt, turned          # drawn up a little, it lies against the one behind it
            else: here = at
            last, tilt, turned = at, tip, twist
            with s.at(here, y+aside, 65+(3.6 if one else 0), pitch=tip, yaw=twist): box(s, (0, 0, 14.6), (.45, 14.6, 14.6), {'all': ink((8, 17, 12, 21, 33, 31, 1, 22)[(k*3+b+turn) % 8]), 'front': sleeve((k*5+b*3+turn) % 8)}, 0, only=('front', 'top', 'back', 'left', 'right'))
        face(s, (28.3, y+5, 79.5), (0, -10, 0), (0, 0, -7), tag((0, 4, 13, 8, 0, 12)[b+turn*3]))
@again('BreadRack')
def BreadRack2(s, r, turn):
    box(s, (0, 0, 45), (19, 50, 45), OAK, .5); [box(s, (19.6, y, 46), (.9, 23.4, 36), WALNUT, .7) for y in (-24.6, 24.6)]; box(s, (1, 0, 92), (21, 50, 2), OAK, .6); face(s, (-18, 50, 240), (0, -100, 0), (0, 0, -146), WALNUT); [box(s, (-6, y, 166), (12, 1.3, 72), OAK, .3) for y in (-48.6, 48.6)]
    m = -1 if turn else 1
    for z in (138, 184): box(s, (-5, 0, z), (13.5, 50, 1.6), OAK, .5)
    # Round loaves on a cloth, one on two; a gap; the last of another batch.
    box(s, (3, m*22, 94.2), (14, 23, .2), {'all': gingham}, .05)
    for i, (x, y, z) in enumerate(((-7, 37.2, 94.5), (-7, 16.5, 94.5), (11, 27, 94.5), (-1, 26.9, 104.1))[:4-turn]):
        if i < 3: round_foot(s, x, m*y, z, 8.4)
        with s.at(x, m*y, z, yaw=r.random()*360): loaf(s, 0, 0, 0, 0, i+turn)
    for i, (x, y) in enumerate(((0, -14), (4, -37))): round_foot(s, x, m*y, 94, 8.4); loaf(s, x, m*y, 94, 0, 2+i)
    y = -40.
    for i, k in enumerate((0, 0, 0, 2, 2)[:5-turn]):                                                         # tins of one batch side by side, a space, then the next
        y += (14.2 if i else 0)+(14 if i == 3 else 0)
        foot(s, -5, m*y, 139.6, 11, 5.4)
        with s.at(-5+off(r, 1.6), m*y, 139.6, yaw=off(r, 6)): loaf(s, 0, 0, 0, 1, k+turn)
    for i, y in enumerate((-31, -1, 31)):
        round_foot(s, -5, y, 185.6, 10.6); lathe(s, (-5, y, 185.6), [(9, 0), (12.6, 13), (11.4, 13), (8.2, 1.2), (0, 1.2)], CANE, 12); many = ((5, 0, 2), (2, 4, 0))[turn][i]
        for q in range(many):                                                                          # they stand on its floor and lean on its rim, five to the round
            a = q*math.pi*.8+i; out = 5.8+2.2*r.random(); loaf(s, -5+5*math.cos(a), y+5*math.sin(a), 187.1, 2, q*3+i, dict(pitch=-out*math.cos(a), roll=-out*math.sin(a)))
        if not many: loaf(s, -5, y, 191.9, 0, 1)
    for t, y, z in ((4, m*22, 91.5), (7, -m*26, 91.5)): face(s, (22.4, y+5, z), (0, -10, 0), (0, 0, -7), tag(t))
    face(s, (8.9, -m*26+4, 142.6), (0, -8, 0), (0, 0, -5.6), tag(4))


def finish(s):
    v = np.vstack(s.v); t = np.vstack(s.t); p, n, uv = v[:, :3], v[:, 3:6], v[:, 6:8]; a, b, c = t.T
    N = np.cross(p[c]-p[a], p[b]-p[a]); area = np.linalg.norm(N, axis=1); flip = np.sum(N*(n[a]+n[b]+n[c]), axis=1) < 0; t[flip] = t[flip][:, [0, 2, 1]]; t = t[area > 1e-7]; a, b, c = t.T
    e, g, q, r = p[b]-p[a], p[c]-p[a], uv[b]-uv[a], uv[c]-uv[a]; det = q[:, 0]*r[:, 1]-r[:, 0]*q[:, 1]; ok = np.abs(det) > 1e-12; f = np.where(ok, 1/np.where(ok, det, 1), 0)[:, None]; T = (e*r[:, 1:]-g*q[:, 1:])*f; B = (g*q[:, :1]-e*r[:, :1])*f; T[~ok] = e[~ok]; B[~ok] = np.cross(N[area > 1e-7][~ok], e[~ok])
    tt, bb = np.zeros_like(p), np.zeros_like(p)
    for k in (a, b, c): np.add.at(tt, k, T/np.maximum(np.linalg.norm(T, axis=1, keepdims=True), 1e-9)); np.add.at(bb, k, B)
    tt -= n*np.sum(n*tt, axis=1, keepdims=True); l = np.linalg.norm(tt, axis=1); bad = l < 1e-5; tt[bad] = np.cross(n[bad], np.eye(3)[np.argmin(np.abs(n[bad]), axis=1)]); tt /= np.linalg.norm(tt, axis=1, keepdims=True)
    hand = np.where(np.sum(np.cross(n, tt)*bb, axis=1) < 0, -1., 1.); assert len(p) < 65536 and np.isfinite(p).all() and np.abs(p).max() < 400, s.name; return p, n, tt, hand, uv, t


OLD = 45                                            # so many are in the first bundle; what came with the seven kinds is in the second
if __name__ == '__main__':
    s16 = lambda x: np.clip(np.round(x*32767.), -32767, 32767).astype('<i2').tobytes(); OUT.mkdir(parents=True, exist_ok=True)
    ALL += AGAIN; NEW = len(ALL)-len(AGAIN)
    for name, first, last in (('Shop.phs', 0, OLD), ('Kinds.phs', OLD, NEW), ('Restock.phs', NEW, len(ALL))):
        body = struct.pack('<I', last-first); total = 0
        for k, s in enumerate(ALL[first:last], first):
            p, n, t, h, uv, tri = finish(s); total += len(tri); body += struct.pack('<II', len(p), tri.size)+p.astype('<f4').tobytes()+s16(np.column_stack((n, t, h)))+np.clip(np.round(uv*65535.), 0, 65535).astype('<u2').tobytes()+tri.astype('<u2').tobytes()
            if len(sys.argv) > 2: np.savez(pathlib.Path(sys.argv[2])/('%02d.npz' % k), p=p, n=n, uv=uv, t=tri, lit=s.lit)
            print(k, s.name, len(tri), 'LIT' if s.lit else '', np.round(p.min(0)).astype(int).tolist(), np.round(p.max(0)).astype(int).tolist())
        (OUT/name).write_bytes(struct.pack('<4sI', b'PHS1', zlib.crc32(body))+body); print(name, 'tris', total, 'bytes', len(body)+8)
