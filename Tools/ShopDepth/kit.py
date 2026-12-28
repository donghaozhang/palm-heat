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


def finish(s):
    v = np.vstack(s.v); t = np.vstack(s.t); p, n, uv = v[:, :3], v[:, 3:6], v[:, 6:8]; a, b, c = t.T
    N = np.cross(p[c]-p[a], p[b]-p[a]); area = np.linalg.norm(N, axis=1); flip = np.sum(N*(n[a]+n[b]+n[c]), axis=1) < 0; t[flip] = t[flip][:, [0, 2, 1]]; t = t[area > 1e-7]; a, b, c = t.T
    e, g, q, r = p[b]-p[a], p[c]-p[a], uv[b]-uv[a], uv[c]-uv[a]; det = q[:, 0]*r[:, 1]-r[:, 0]*q[:, 1]; ok = np.abs(det) > 1e-12; f = np.where(ok, 1/np.where(ok, det, 1), 0)[:, None]; T = (e*r[:, 1:]-g*q[:, 1:])*f; B = (g*q[:, :1]-e*r[:, :1])*f; T[~ok] = e[~ok]; B[~ok] = np.cross(N[area > 1e-7][~ok], e[~ok])
    tt, bb = np.zeros_like(p), np.zeros_like(p)
    for k in (a, b, c): np.add.at(tt, k, T/np.maximum(np.linalg.norm(T, axis=1, keepdims=True), 1e-9)); np.add.at(bb, k, B)
    tt -= n*np.sum(n*tt, axis=1, keepdims=True); l = np.linalg.norm(tt, axis=1); bad = l < 1e-5; tt[bad] = np.cross(n[bad], np.eye(3)[np.argmin(np.abs(n[bad]), axis=1)]); tt /= np.linalg.norm(tt, axis=1, keepdims=True)
    hand = np.where(np.sum(np.cross(n, tt)*bb, axis=1) < 0, -1., 1.); assert len(p) < 65536 and np.isfinite(p).all() and np.abs(p).max() < 400, s.name; return p, n, tt, hand, uv, t


if __name__ == '__main__':
    body = struct.pack('<I', len(ALL)); s16 = lambda x: np.clip(np.round(x*32767.), -32767, 32767).astype('<i2').tobytes(); total = 0
    for k, s in enumerate(ALL):
        p, n, t, h, uv, tri = finish(s); total += len(tri); body += struct.pack('<II', len(p), tri.size)+p.astype('<f4').tobytes()+s16(np.column_stack((n, t, h)))+np.clip(np.round(uv*65535.), 0, 65535).astype('<u2').tobytes()+tri.astype('<u2').tobytes()
        if len(sys.argv) > 2: np.savez(pathlib.Path(sys.argv[2])/('%02d.npz' % k), p=p, n=n, uv=uv, t=tri, lit=s.lit)
        print(k, s.name, len(tri), 'LIT' if s.lit else '', np.round(p.min(0)).astype(int).tolist(), np.round(p.max(0)).astype(int).tolist())
    OUT.mkdir(parents=True, exist_ok=True); (OUT/'Shop.phs').write_bytes(struct.pack('<4sI', b'PHS1', zlib.crc32(body))+body); print('tris', total, 'bytes', len(body)+8)
