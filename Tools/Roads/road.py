"""Paint the close-up pictures of road, kerb and pavement edge from CC0 scans.
Usage: python3 road.py path/to/scans path/to/Resources/PalmDetail
Requires numpy and Pillow. See docs/road-detail.zh.md for the scans.
Colour pictures are PNG with a cover in alpha; the decal material shows a cover of a as a * (2 - a), so the a that comes out right is written.
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image

SCANS, OUT = Path(sys.argv[1]), Path(sys.argv[2])
# The kerb is one oblique decal: it looks down and 35 degrees toward the pavement, so the upright face gets its share of the picture.
TILT = np.radians(35.)
KERB_FROM, KERB_WIDE = -2., 68.         # centimetres across that picture, from the back of the kerb to the road
rng = np.random.default_rng(1986)


def scan(name, size):
    im = Image.open(next(SCANS.glob(name + '.*')))
    if im.mode.startswith('I'):
        im = Image.fromarray((np.asarray(im).astype(np.float32) / 257).astype(np.uint8))
    im = im.convert('RGB').resize((size, size), Image.LANCZOS)
    v = np.asarray(im, np.float32) / 255
    return np.where(v <= .04045, v / 12.92, ((v + .055) / 1.055) ** 2.4)


def tiled(img, h, w, du=0, dv=0):
    n = img.shape[0]
    return img[(np.arange(h)[:, None] + dv) % n, (np.arange(w)[None, :] + du) % n]


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise(h, w, cy, cx, octaves=4, gain=.5):
    """Periodic value noise around 0, about -1 to 1. cy, cx: hills down and across."""
    out, amp = np.zeros((h, w), np.float32), 1.
    for _ in range(octaves):
        cy_, cx_ = max(1, int(cy)), max(1, int(cx))
        g = rng.uniform(-1, 1, (cy_, cx_)).astype(np.float32)
        y, x = np.arange(h) * cy_ / h, np.arange(w) * cx_ / w
        y0, x0 = y.astype(int), x.astype(int)
        fy, fx = y - y0, x - x0
        fy, fx = (fy * fy * (3 - 2 * fy))[:, None], (fx * fx * (3 - 2 * fx))[None]
        a, b = g[y0 % cy_], g[(y0 + 1) % cy_]
        m = lambda q: q[:, x0 % cx_] * (1 - fx) + q[:, (x0 + 1) % cx_] * fx
        out += amp * (m(a) * (1 - fy) + m(b) * fy)
        amp *= gain
        cy, cx = cy * 2, cx * 2
        if cy_ > h // 2 or cx_ > w // 2:
            break
    return out


def cells(h, w, ny, nx, wy=0., wx=0.):
    """Periodic Voronoi: distance to the nearest point, to the edge, in cells, and which cell."""
    pts = rng.uniform(.1, .9, (ny, nx, 2)).astype(np.float32)
    y, x = (np.arange(h)[:, None] + .5) * ny / h + wy, (np.arange(w)[None, :] + .5) * nx / w + wx
    y, x = np.broadcast_to(y, (h, w)).astype(np.float32), np.broadcast_to(x, (h, w)).astype(np.float32)
    iy, ix = np.floor(y).astype(int), np.floor(x).astype(int)
    f1, f2, who = np.full((h, w), 9., np.float32), np.full((h, w), 9., np.float32), np.zeros((h, w), int)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            cy, cx = (iy + dy) % ny, (ix + dx) % nx
            d = np.hypot(iy + dy + pts[cy, cx, 0] - y, ix + dx + pts[cy, cx, 1] - x)
            near = d < f1
            f2 = np.where(near, f1, np.minimum(f2, d))
            who = np.where(near, cy * nx + cx, who)
            f1 = np.where(near, d, f1)
    return f1, f2 - f1, who


class Paint:
    def __init__(self, h, w, ground):
        self.c = np.zeros((h, w, 3), np.float32)
        self.a = np.zeros((h, w), np.float32)
        self.h = np.zeros((h, w), np.float32)       # height in centimetres
        self.ground = np.array(ground, np.float32)

    def dab(self, colour, a):
        a = np.clip(a, 0, 1).astype(np.float32)
        colour = np.broadcast_to(np.asarray(colour, np.float32), self.c.shape)
        self.c += (colour - self.c) * a[..., None]
        self.a += (1 - self.a) * a

    def save(self, name, cm, kerb=None, quality=86):
        own = self.c / np.maximum(self.a, 1e-4)[..., None]
        thin = np.clip(self.a * 12, 0, 1)[..., None]
        own = own * thin + self.ground * (1 - thin)
        rgb = np.where(own <= .0031308, own * 12.92, 1.055 * np.maximum(own, 1e-6) ** (1 / 2.4) - .055)
        alpha = 1 - np.sqrt(1 - np.clip(self.a, 0, .985))
        px = np.dstack([np.clip(rgb, 0, 1) * 255, np.where(alpha < .006, 0, alpha) * 255])
        px[..., :3] = np.round(px[..., :3] / 3) * 3          # fine steps nobody sees, for a smaller file
        px[..., 3] = np.round(px[..., 3] / 3) * 3
        Image.fromarray(np.clip(px + .5, 0, 255).astype(np.uint8), 'RGBA').save(OUT / (name + '.png'), optimize=True)
        gx = (np.roll(self.h, 1, 1) - np.roll(self.h, -1, 1)) / (2 * cm[1])
        gy = (np.roll(self.h, 1, 0) - np.roll(self.h, -1, 0)) / (2 * cm[0])
        n = np.dstack([gx, gy, np.ones_like(gx)])
        if kerb is not None:        # which way the stone under each point looks, seen from the oblique decal
            cos, sin = np.cos(kerb), np.sin(kerb)
            n = np.dstack([n[..., 0], n[..., 1] * cos + n[..., 2] * sin, -n[..., 1] * sin + n[..., 2] * cos])
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        Image.fromarray(np.clip(n * 127.5 + 128, 0, 255).astype(np.uint8)).save(OUT / 'Coast' / (name + '_nor_dx.jpg'), quality=quality, subsampling=0)
        print(name, px.shape, 'cover %.2f' % self.a.mean())


CONCRETE = scan('T_HangarConcrete_BaseColor', 1024)
ROCKS = scan('river_small_rocks_diff_2k', 1024)
SAND = scan('gravelly_sand_diff_2k', 1024)
ROAD = (.115, .108, .098)
TAR, DUST = (.012, .012, .013), (.20, .175, .135)


def like(img, mean, contrast=1.):
    """A scan with another mean: its pattern without its light."""
    m = img.mean((0, 1))
    return np.clip((img / m - 1) * contrast + 1, .15, 3) * np.asarray(mean, np.float32)


def grain():
    """Two metres of road, it goes on over its edges: stones the wheels have bared, holes where some are gone, hair cracks."""
    global rng
    kept, rng = rng, np.random.default_rng(200)
    n, cm = 1024, 200 / 1024
    p = Paint(n, n, ROAD)
    bald = noise(n, n, 5, 4, 5)
    for count, chance, size in ((170, .24, .40), (280, .27, .43)):
        f1, _, who = cells(n, n, count, count, .4 * noise(n, n, 40, 40, 2))
        lot = rng.random(count * count)[who]
        tone = rng.normal(1., .30, count * count)[who]
        hue = ROCKS.reshape(-1, 3)[rng.integers(0, 1024 * 1024, count * count)][who]
        hue = 1 + (hue / hue.mean(2, keepdims=True).clip(.02) - 1) * .6
        there = lot < chance * np.clip(.92 + .4 * bald, .45, 1.35)
        cap = there * step(size, size * .5, f1)
        p.dab(hue * np.clip(.19 * tone, .08, .32)[..., None], cap * .70)
        p.h += cap * .11
        gone = (lot > 1 - .15 * np.clip(.92 + .35 * bald, .4, 1.3)) * step(size, size * .5, f1)
        p.dab((.030, .028, .027), gone * .70)
        p.h -= gone * .16
    _, edge, _ = cells(n, n, 4, 3, .35 * noise(n, n, 9, 9, 4), .35 * noise(n, n, 9, 9, 4))
    hair = step(.022, .006, edge) * step(.15, .75, noise(n, n, 6, 6, 3))
    p.dab(TAR, hair * .30)
    p.h -= hair * .22
    rng = kept
    p.save('Road_Grain', (cm, cm), quality=80)


def mark(kind):
    """Two and a half metres by one and a quarter; nothing at its edges."""
    h, w, cm = 512, 1024, 256 / 1024
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    x, y = (x + .5) * cm - 128, (y + .5) * cm - 64
    p = Paint(h, w, ROAD)
    wob = noise(h, w, 8, 16, 5)
    fine = noise(h, w, 128, 256, 2)
    if kind == 0:       # a patch: sawn out, filled, rolled, its seam sealed with tar and coming loose
        d = np.maximum(np.abs(x) - 108, np.abs(y) - 47) + 1.0 * wob
        inside = step(.6, -.6, d)
        f1, _, who = cells(h, w, 100, 200)
        tone = rng.normal(1, .25, 100 * 200)[who]
        body = like(tiled(ROCKS, h, w), (.052, .050, .049), .45) * np.clip(tone, .5, 1.7)[..., None]
        p.dab(body, inside * (.80 + .08 * wob))
        stone = (rng.random(20000)[who] < .10) * step(.4, .2, f1)
        p.dab((.17, .16, .145), inside * stone * .7)
        seal = step(2.7 + 1.9 * wob, 1.5 + 1.9 * wob, np.abs(d + .6))
        p.dab(TAR, seal * .93)
        crack = step(.85, .2, np.abs(d - 1.9 - .8 * wob)) * step(-.3, .3, noise(h, w, 6, 12, 3))
        p.dab((.006, .006, .006), crack * .95)
        p.dab(DUST, step(9, 2.5, d) * step(1.5, 3, d) * (.30 + .3 * fine))
        p.h += inside * .45 + seal * .35 - crack * 1.1 + stone * .12 + inside * fine * .05
    elif kind == 1:     # cracks like the skin of a crocodile, some plates gone
        blob = 1 - np.hypot(x / 118, y / 54) + .24 * wob
        _, edge, who = cells(h, w, 9, 18, .30 * noise(h, w, 18, 36, 4), .30 * noise(h, w, 18, 36, 4))
        line = step(.085, .02, edge) * step(.02, .26, blob)
        near = step(.30, .04, edge) * step(.05, .4, blob)
        p.dab(DUST, near * (.30 + .22 * fine))
        lost = (rng.random(162)[who] < .13) * step(.32, .42, blob) * step(.03, .09, edge)
        grit = tiled(ROCKS, h, w, 300, 100)
        p.dab(like(grit, (.082, .072, .058), 1.1), lost * .92)
        p.dab((.007, .007, .007), line * .95)
        p.h += -line * .8 - lost * 1.3 + (rng.uniform(-.12, .12, 162)[who]) * step(.05, .3, blob) + lost * grit.mean(2) * 1.5
    elif kind == 2:     # where a car has dripped for years
        soft = np.zeros_like(x)
        for _ in range(34):
            cx, cy, r = rng.normal(0, 38), rng.normal(0, 15), rng.uniform(2, 15)
            soft = 1 - (1 - soft) * (1 - rng.uniform(.18, .55) * step(r * 1.25, r * .5, np.hypot(x - cx, (y - cy) * 1.1) + 1.6 * wob))
        for _ in range(90):
            cx, cy, r = rng.normal(0, 46), rng.normal(0, 21), rng.uniform(.4, 1.6)
            soft = 1 - (1 - soft) * (1 - .8 * step(r * 1.2, r * .7, np.hypot(x - cx, y - cy)))
        p.dab((.020, .018, .015), soft * (.86 + .14 * fine) * step(1.02, .8, np.hypot(x / 122, y / 58)))
    else:               # one long crack that forks, its lips broken, sand in it
        path = 17 * np.interp(x[0], np.linspace(-128, 128, 9), rng.uniform(-1, 1, 9)) + 3.2 * noise(1, w, 1, 40, 4)[0]
        ends = step(127, 112, np.abs(x))
        wide = (.8 + .5 * noise(1, w, 1, 22, 3)[0]) * ends[0]
        d = np.abs(y - path[None])
        fork = np.abs(y - path[None] - np.maximum(x - 10, 0) * .42 - 2.4 * noise(1, w, 1, 36, 4)[0][None]) + 99 * ((x < 10) | (x > 96))
        line = np.maximum(step(wide * 1.4 + .15, wide * .5, d) * ends, step(1.0, .3, fork))
        lips = np.maximum(step(5.5 + 3 * wob, .5, d) * ends, step(3.5 + 2 * wob, .4, fork))
        p.dab(DUST, lips * (.34 + .25 * fine))
        p.dab((.007, .007, .007), line * .96)
        p.h -= line * 1.2 + lips * .25
    p.save('Road_Mark%d' % kind, (cm, cm))


def kerb(kind):
    """Eight metres of kerb, it goes on over its ends. Down the picture: top of the stone, its upright face, the gutter, the lip to the asphalt."""
    h, w = 256, 2048
    du, dv = 800 / w, KERB_WIDE / h
    v = (np.arange(h)[:, None] + .5) * dv + KERB_FROM
    v = np.broadcast_to(v, (h, w)).astype(np.float32)
    x = np.broadcast_to((np.arange(w)[None] + .5) * du, (h, w)).astype(np.float32)
    ground = np.where(v[..., None] < 23, (.42, .30, .10), (.105, .092, .075))
    p = Paint(h, w, (0, 0, 0))
    p.ground = ground.astype(np.float32)
    wob, mid, fine = noise(h, w, 4, 50, 5), noise(h, w, 8, 100, 4), noise(h, w, 100, 900, 2)
    low = noise(1, w, 1, 7, 3)[0][None]
    bare = like(np.dstack([tiled(CONCRETE, h, w, 200 * kind, 90)[..., k] for k in range(3)]), (.235, .215, .185), 1.3)
    stone = step(-.6, .4, v) * step(24, 22.6, v)            # top and face
    # The top: feet and doors have taken the paint thin; it is grey in the hollows of the brush.
    thin = step(.28, .75, mid + .35 * low + .35 * fine) * step(-.5, 1.5, v) * step(13.5, 11, v)
    p.dab(bare, thin * .72)
    p.dab((.10, .085, .06), stone * np.clip(.16 + .16 * wob + .10 * fine, 0, .45))
    # The edge: broken away in bites, down to the stone and its gravel.
    chips, noise_c = np.zeros((h, w), np.float32), noise(h, w, 24, 300, 3)
    for _ in range(46 if kind else 34):
        cx, r = rng.uniform(0, 800), rng.gamma(2., 1.35) + .8
        dx = (x - cx + 400) % 800 - 400
        cv = 12.6 + rng.normal(.2, 1.1)
        chips = np.maximum(chips, step(1.06, .90, np.hypot(dx / (r * rng.uniform(1., 2.4)), (v - cv) / (.75 * r + .5)) + .55 * mid + .35 * noise_c + .16 * fine))
    chips *= step(.2, 1.2, v) * step(23.5, 22, v)
    p.dab((.075, .062, .045), np.clip(np.roll(chips, 1, 0) + np.roll(chips, -2, 0), 0, 1) * .45)
    p.dab(bare * np.clip(1 + .30 * fine + .3 * wob, .5, 1.6)[..., None], chips * .96)
    p.h -= chips * (.9 + .35 * fine)
    # Tyres have rubbed along the face.
    for _ in range(13):
        cx, long, cv, half = rng.uniform(0, 800), rng.uniform(22, 95), rng.uniform(14.2, 20.), rng.uniform(.5, 1.7)
        dx = (x - cx + 400) % 800 - 400
        rub = step(long, long * .45, np.abs(dx)) * step(half * 1.3, half * .5, np.abs(v - cv - .012 * dx)) * step(-.65, .25, fine + .6 * mid)
        p.dab((.016, .015, .015), rub * rng.uniform(.45, .85))
    # Rain takes dirt over the edge.
    runs = step(.35, .95, noise(1, w, 1, 170, 3)[0][None] + .3 * low) * step(8, 14, v) * step(24, 15, v)
    p.dab((.045, .038, .028), runs * .55)
    # Where the face meets the gutter lies what never dries: the darkest line of the street.
    foot = step(17.5, 23.2, v + 1.1 * mid) * step(32 + 5 * low, 23.4, v + 1.6 * wob)
    p.dab((.022, .018, .013), foot * (.80 + .15 * fine))
    # Silt and sand in the pan, in drifts, with what the wind has brought.
    drift = step(-.25, .65, .75 * low + .75 * wob + .25 * mid) * step(23.5, 27, v) * step(57, 40 + 9 * low, v)
    sand = like(tiled(SAND, h, w, 77 + 411 * kind, 13), (.30, .245, .165), 1.2)
    p.dab(sand, drift * np.clip(.66 + .25 * fine, 0, 1))
    p.dab((.045, .038, .030), step(23, 25, v) * step(60, 52, v) * (1 - drift) * np.clip(.20 + .28 * mid, 0, .5))
    p.h += drift * (.25 + .12 * fine)
    f1, _, who = cells(h, w, 24, 300)
    grit = (rng.random(7200)[who] < .07) * step(.34 + .1 * mid, .20, f1) * step(24, 26, v) * step(66, 45, v)
    p.dab(ROCKS.reshape(-1, 3)[rng.integers(0, 1024 * 1024, 7200)][who] * .8, grit * .85)
    p.h += grit * .35
    for _ in range(26):         # dry leaves and shreds of palm
        cx, cv, a, big = rng.uniform(0, 800), 25 + rng.gamma(2., 4.), rng.uniform(0, np.pi), rng.random() < .3
        lx, lw = (rng.uniform(5, 11), .35) if big else (rng.uniform(1.6, 3.2), rng.uniform(.6, 1.1))
        dx, dy = (x - cx + 400) % 800 - 400, (v - cv) * 1.15
        s, t = dx * np.cos(a) + dy * np.sin(a), dy * np.cos(a) - dx * np.sin(a) + .03 * dx * dx / lx
        leaf = step(1.08, .86, np.hypot(s / lx, t / lw))
        dark = step(1.5, .8, np.hypot((s - .5) / (lx + .5), (t - .4) / (lw + .5)))
        if cv < 58:
            p.dab((.02, .017, .012), dark * .5)
            hue = np.array((.27, .165, .065)) if rng.random() < .6 else np.array((.36, .28, .14))
            p.dab(hue * rng.uniform(.6, 1.15) * np.clip(1 - .5 * step(.25, 0, np.abs(t / lw)), .4, 1)[..., None], leaf * .95)
            p.h += leaf * .4
    # The joint to the asphalt, open and full of grit.
    seam = step(1.7 + .7 * mid, .5, np.abs(v - 60.2 - .7 * wob))
    p.dab((.012, .011, .010), seam * .9)
    p.h -= seam * .5
    # The stones are two metres long.
    joint = np.abs((x + 100) % 200 - 100)
    gap = step(.95 + .4 * mid, .35, joint) * step(-.5, .5, v) * step(60, 58, v)
    lip = step(3.4 + 2.2 * wob, .8, joint) * step(-.5, .5, v) * step(24, 21, v)
    p.dab(bare, lip * .55)
    p.dab((.014, .012, .010), gap * .94)
    p.h -= gap * .9 + lip * .25
    back = step(.95 + .4 * wob, .2, np.abs(v + .1))
    p.dab((.035, .028, .020), back * .85)
    p.a *= step(KERB_FROM, KERB_FROM + 1.2, v) * step(KERB_FROM + KERB_WIDE, KERB_FROM + KERB_WIDE - 4, v)
    p.c *= (step(KERB_FROM, KERB_FROM + 1.2, v) * step(KERB_FROM + KERB_WIDE, KERB_FROM + KERB_WIDE - 4, v))[..., None]
    # Level stone looks up, the face looks at the road; in between the edge is round.
    up, face = -TILT, np.pi / 2 - TILT
    lean = up + (face - up) * step(11.4, 14.2, v) * step(24., 22.2, v)
    p.save('Road_Kerb%d' % kind, (dv, du), kerb=lean, quality=90)


def edge():
    """Eight metres along the back of a pavement and a metre across, the lawn on the lower side: sand and roots over the red stones, clippings, grass in the joint."""
    h, w = 256, 2048
    du, dv = 800 / w, 100 / h
    v = np.broadcast_to((np.arange(h)[:, None] + .5) * dv - 50, (h, w)).astype(np.float32)     # above 0 the lawn
    x = np.broadcast_to((np.arange(w)[None] + .5) * du, (h, w)).astype(np.float32)
    p = Paint(h, w, (.2, .165, .11))
    wob, mid, fine = noise(h, w, 5, 40, 5), noise(h, w, 12, 100, 4), noise(h, w, 100, 800, 2)
    low = noise(1, w, 1, 8, 3)[0][None]
    reach = 13 + 13 * low + 9 * wob
    soil = step(-reach - 9, -reach + 7, v) * step(27 + 9 * wob, 8, v)
    sand = like(tiled(SAND, h, w, 500, 40), (.235, .185, .12), 1.25)
    p.dab(sand, soil * np.clip(.80 + .3 * fine, 0, .95))
    p.dab((.05, .038, .022), step(3.2 + 1.5 * mid, .6, np.abs(v + .5)) * .6)
    p.h += soil * (.4 + .15 * fine)
    dust = step(-46, -8, v + 9 * wob) * step(4, -4, v)
    p.dab((.24, .19, .13), dust * np.clip(.18 + .30 * mid + .15 * fine, 0, .5))
    c, blade = np.zeros((h, w, 3), np.float32), np.zeros((h, w), np.float32)
    for _ in range(1500):       # blades: most stand in the seam, some lie on the stones
        far = rng.random() < .22
        cx, cv = rng.uniform(0, 800), (-rng.gamma(2., 8.) if far else rng.normal(-1.5, 4.5))
        if cv < -46: continue
        a, long, wide = (rng.uniform(0, np.pi) if far else rng.normal(-np.pi / 2, .55)), rng.uniform(3, 9), rng.uniform(.28, .5)
        u0, v0 = int((cx - 11) / du), max(0, int((cv - 11 + 50) / dv))
        us, vs = np.arange(u0, u0 + int(22 / du)), np.arange(v0, min(h, v0 + int(22 / dv)))
        dx, dy = (us[None] + .5) * du - cx, (vs[:, None] + .5) * dv - 50 - cv
        s, t = dx * np.cos(a) + dy * np.sin(a), dy * np.cos(a) - dx * np.sin(a)
        t = t + rng.uniform(-.05, .05) * s * s
        k = step(wide, wide * .4, np.abs(t) / np.clip(1.05 - s / long, .05, 1)) * step(-.2, .2, s) * step(long, long * .9, s) * .95
        dry = rng.random()
        hue = np.array((.075, .115, .022)) * (1 - dry) + np.array((.30, .245, .11)) * dry
        at = np.ix_(vs, us % w)
        c[at] = c[at] * (1 - k[..., None]) + hue * rng.uniform(.6, 1.2) * k[..., None]
        blade[at] = 1 - (1 - blade[at]) * (1 - k)
    p.dab((.03, .025, .015), np.roll(blade, (1, 2), (0, 1)) * .4)
    p.c = p.c * (1 - blade[..., None]) + c
    p.a = 1 - (1 - p.a) * (1 - blade)
    p.h += blade * .5
    out = step(-50, -44, v) * step(50, 30, v)
    p.a *= out
    p.c *= out[..., None]
    p.save('Road_Verge', (dv, du))


for kind in range(4): mark(kind)
grain()
kerb(0), kerb(1)
edge()
