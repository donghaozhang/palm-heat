"""What stands on the boards, tables and counters of the shops, measured from the shapes themselves: feet.py Resources/PalmDetail/ShopDepth Source/GulfPrototype
Writes PalmShopFeet.inl, from which PalmShopDepth.cpp lays a soft dark round the foot of each. Run it again after kit.py. The five shapes of Restock.phs carry their own."""
import pathlib, re, struct, sys, numpy as np
BUNDLES, CODE = map(pathlib.Path, sys.argv[1:3])
WITH = 'BackBarA BackBarB Case Espresso Table DeckCafe DeckSurf DeckGift DeckRecords DeckFlowers DeckBakery DeckBarber FlowerStand FlowerShelf BarberStation'.split()


def bundle(path):
    b = path.read_bytes(); many, = struct.unpack_from('<I', b, 8); at = 12
    for _ in range(many):
        v, i = struct.unpack_from('<II', b, at); at += 8; p = np.frombuffer(b, '<f4', v*3, at).reshape(-1, 3).astype(float); at += v*30; t = np.frombuffer(b, '<u2', i, at).reshape(-1, 3); at += i*2; yield p, t


def pieces(T):
    """Triangles that share corners belong to one piece: a number for each."""
    _, i = np.unique(np.round(T.reshape(-1, 3)*500).astype(np.int64), axis=0, return_inverse=True); i = i.reshape(-1, 3); least = np.arange(i.max()+1)
    while True:
        m = least[i].min(1); now = least.copy(); [np.minimum.at(now, i[:, c], m) for c in range(3)]
        if (now == least).all(): return least[i[:, 0]]
        least = now


def board(T, x, y, z):
    """How high the highest face is there that is no higher than z, or nothing."""
    a, b, c = T[:, 0], T[:, 1], T[:, 2]; d = (b[:, 0]-a[:, 0])*(c[:, 1]-a[:, 1])-(c[:, 0]-a[:, 0])*(b[:, 1]-a[:, 1]); d = np.where(np.abs(d) < 1e-6, np.inf, d)
    s = ((x-a[:, 0])*(c[:, 1]-a[:, 1])-(c[:, 0]-a[:, 0])*(y-a[:, 1]))/d; t = ((b[:, 0]-a[:, 0])*(y-a[:, 1])-(x-a[:, 0])*(b[:, 1]-a[:, 1]))/d
    on = (s >= 0) & (t >= 0) & (s+t <= 1) & np.isfinite(d); h = a[on, 2]+s[on]*(b[on, 2]-a[on, 2])+t[on]*(c[on, 2]-a[on, 2]); h = h[(h < z+.05) & (h > z-1.1)]; return h.max() if len(h) else None


def feet(p, t):
    T = p[t]; of = pieces(T)
    for k in np.unique(of):
        q = T[of == k].reshape(-1, 3); lo, hi = q.min(0), q.max(0); size = hi-lo; low = q[q[:, 2] < lo[2]+.6]
        if lo[2] < 1 or size.max() >= 60 or size.max() < 4 or size.min() < 1.5: continue
        (x0, y0), (x1, y1) = low[:, :2].min(0), low[:, :2].max(0); x, y = (x0+x1)/2, (y0+y1)/2; rest = T[of != k]
        if x1-x0 < 1.2 and size.min() > 10: r = size.min()*.15; x0, x1, y0, y1 = x-r, x+r, y-r, y+r      # a ball
        if min(x1-x0, y1-y0) < 1.2 or max(x1-x0, y1-y0) < 3.5 or max(x1-x0, y1-y0) > 24*min(x1-x0, y1-y0): continue      # a blossom, a rail
        ends = []; full = []; tops = []
        for ax, ay, half in ((-1, 0, (x1-x0)/2), (1, 0, (x1-x0)/2), (0, -1, (y1-y0)/2), (0, 1, (y1-y0)/2)):
            want = min((half+1)/.7, half+6.5); got = half; full.append(want)        # as far as the board goes: there it is cut off
            for r in np.arange(half+.25, want+.2, .25):
                h = board(rest, x+ax*r, y+ay*r, lo[2])
                if h is None or tops and abs(h-tops[0]) > .3: break
                tops.append(h); got = min(r, want)
            ends.append(got-half)
        if sum(e > .9 for e in ends) < 2: continue                                 # a lid, one of a pile, a flower on the leaves: nobody sees what is under it
        # What is left of the picture, in thousandths: from the far side to the near one along y, then along x.
        U = lambda v: 100*(y+full[3]-v)/(full[2]+full[3]); W = lambda v: 100*(v-x+full[0])/(full[0]+full[1]); X0, X1, Y0, Y1 = x0-ends[0], x1+ends[1], y0-ends[2], y1+ends[3]
        z = float(np.median(tops)); there = lambda a, b: (h := board(rest, a, b, lo[2])) is not None and abs(h-z) < .3
        if all(there(a, b) for a in (X0+.1, X1-.1) for b in (Y0+.1, Y1-.1)): yield X0, X1, Y0, Y1, z, U(Y1), U(Y0), W(X0), W(X1); continue
        # What carries it is round, or something is in a corner: in strips, each as long as there is board under both of its edges. Nothing hangs in the air.
        # Towards the rim it is all but gone, so that the steps between the strips do not show.
        full = [min(q, ((x1-x0)/2, (y1-y0)/2)[i > 1]+e*1.6) if e > 2 else q for i, (q, e) in enumerate(zip(full, ends))]
        cuts = np.linspace(X0, X1, 21)
        for a, b in zip(cuts, cuts[1:]):
            reach = []
            for way, end in ((-1, Y0), (1, Y1)):
                r = 0.
                while r+.25 <= abs(end-y) and there(a+.02, y+way*(r+.25)) and there(b-.02, y+way*(r+.25)): r += .25
                reach.append(r)
            if min(reach) > .5: yield a, b, y-reach[0], y+reach[1], z, U(y+reach[1]), U(y-reach[0]), W(a), W(b)


plan = (CODE/'PalmShopPlan.h').read_text(); names = re.sub(r'//.*', '', plan[plan.index('enum EShape'):]); names = [n.strip() for n in names[names.index('{')+1:names.index('}')].split(',')]
shapes = [s for f in ('Shop.phs', 'Kinds.phs') for s in bundle(BUNDLES/f)]; rows = []
for n in WITH:
    found = [tuple(int(round(v*10)) for v in f) for f in feet(*shapes[names.index(n)])]; print(n, len(found)); rows += [f'    {{Shop::{n}, ' + ', '.join(map(str, f)) + '},' for f in found]
(CODE/'PalmShopFeet.inl').write_text('// Written by Tools/ShopDepth/feet.py. Included once by PalmShopDepth.cpp: where goods stand in a shape. Which shape, the dark round them from x to x and from y to y,\n// and how high the board is, in millimetres; then which part of the picture, across and down, in thousandths.\nconstexpr int32 DepthGoods[][10] = {\n' + '\n'.join(rows) + '\n};\n'); print('all', len(rows))
