"""Paint the one picture that everything in the shop windows wears: surfaces, plain colours, prints. Every name on it is made up.
Usage: python3 atlas.py path/to/Resources/PalmDetail path/to/output path/to/fonts [--base]      (numpy, Pillow)
By default write only Shop_zh.jpg. Pass --base to regenerate the three underlying textures with the same open fonts.
All lettering is set in Noto Sans SC, Noto Serif SC, Inter and
Dancing Script, which are under the SIL Open Font License 1.1 and not in the repository; docs/shop-depth.zh.md says which files.
Shop_zh.jpg holds the cards, hours and names once more, in two languages; the game lays them over the picture (palm.ShopDepth.Stock), which stays as it was itself.
The wood is a CC0 scan of Poly Haven that the repository has already (docs/coast-surfaces.zh.md); all else is drawn here."""
import sys, math, pathlib, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
if len(sys.argv) not in (4, 5) or (len(sys.argv) == 5 and sys.argv[4] != '--base'):
    raise SystemExit(__doc__)
RES, OUT, FONTS = map(pathlib.Path, sys.argv[1:4])
BASE = len(sys.argv) == 5
S, U, RIM = 2048, 256, 8
rng = np.random.default_rng(13)
col = np.full((S, S, 3), .6, np.float32); nor = np.zeros((S, S, 3), np.float32); nor[:] = (.5, .5, 1.)
arm = np.zeros((S, S, 3), np.float32); arm[:] = (1., .6, 0.)
hx = lambda h: np.array([int(h[i:i+2], 16)/255 for i in (0, 2, 4)], np.float32)


def noise(n, cells, seed, octaves=4):
    """Soft noise that goes on over the edges; 0 to 1."""
    r = np.random.default_rng(seed); out = np.zeros((n, n), np.float32); amp = 1.; tot = 0.
    for o in range(octaves):
        c = cells*2**o
        if c > n: break
        g = r.random((c, c), np.float32); x = np.arange(n)*c/n; i = x.astype(int); f = x-i; f = f*f*(3-2*f); j = (i+1) % c
        top = g[i][:, i]*(1-f)+g[i][:, j]*f; low = g[j][:, i]*(1-f)+g[j][:, j]*f
        out += amp*(top*(1-f[:, None])+low*f[:, None]); tot += amp; amp *= .55
    return out/tot


def relief(h, k):
    dx = (np.roll(h, 1, 1)-np.roll(h, -1, 1))*k; dy = (np.roll(h, 1, 0)-np.roll(h, -1, 0))*k
    n = np.dstack((dx, dy, np.ones_like(h))); n /= np.linalg.norm(n, axis=2, keepdims=True)
    return n*.5+.5         # green points down the picture, as Unreal wants it


def cell(i, c, h=None, k=1., rough=.6, metal=0., ao=None):
    """A metre of a surface: 240 points of it, and 8 more all round that go on with it."""
    x, y = (i % 8)*U, (i//8)*U; n = U-2*RIM
    pick = (np.arange(U)-RIM) % n
    fit = lambda a: np.asarray(a, np.float32)[pick][:, pick]
    col[y:y+U, x:x+U] = fit(c)
    if h is not None: nor[y:y+U, x:x+U] = fit(relief(np.asarray(h, np.float32), k))
    r = np.broadcast_to(np.asarray(rough, np.float32), (n, n)); a = np.broadcast_to(np.asarray(1. if ao is None else ao, np.float32), (n, n))
    arm[y:y+U, x:x+U] = fit(np.dstack((a, r, np.full((n, n), metal, np.float32))))


N = U-2*RIM
Y, X = np.mgrid[0:N, 0:N].astype(np.float32)
scan = np.asarray(Image.open(RES/'Coast/fine_grained_wood_col_1k.jpg').convert('RGB').resize((N*2, N*2), Image.LANCZOS), np.float32)/255
grain = scan/scan.mean((0, 1)); grey = grain.mean(2)


def planks(tone, wide, upright=True, spread=.10, gap=.35, sheen=.5, seed=1):
    r = np.random.default_rng(seed); many = N//wide; c = np.zeros((N, N, 3), np.float32); h = np.ones((N, N), np.float32)
    for b in range(many):
        ox, oy = r.integers(0, N, 2); f = 1+(r.random()-.5)*2*spread
        g = grey[oy:oy+N, ox:ox+wide]; g = np.roll(g, r.integers(0, N), 0)
        # the ends of the scan do not meet: fade them into one another
        e = np.clip(np.minimum(np.arange(N), N-1-np.arange(N))/14., 0, 1)[:, None]; g = g*e+g.mean()*(1-e)
        c[:, b*wide:(b+1)*wide] = hx(tone)*f*(g[:, :, None]**1.5)
        end = r.integers(0, N); d = np.minimum((np.arange(N)-end) % N, (end-np.arange(N)) % N); h[:, b*wide:(b+1)*wide] = np.minimum(1, .3+d[:, None]*.5)
    d = np.minimum(X % wide, wide-1-X % wide); h = np.minimum(h, np.clip(.25+d*.5, 0, 1)); c *= (gap+(1-gap)*h)[:, :, None]
    ro = sheen+.12*(grey[:N, :N]-1)
    return (c, h, 2.2, ro, h) if upright else (c.transpose(1, 0, 2), h.T, 2.2, ro.T, h.T)


def tiles(tone, w, hgt, grout, joint=2., shift=True, vary=.07, seed=3, rough=.16):
    r = np.random.default_rng(seed); row = (Y//hgt).astype(int); xx = (X+(row % 2)*(w/2 if shift else 0)) % N; q = (xx//w).astype(int)
    d = np.minimum(np.minimum(xx % w, w-xx % w), np.minimum(Y % hgt, hgt-Y % hgt)); h = np.clip((d-joint*.5)/1.6, 0, 1)
    t = 1+(r.random((64, 64))-.5)*2*vary; c = hx(tone)*(t[row % 64, q % 64][:, :, None])*(.95+.1*noise(N, 6, seed)[:, :, None])
    return c*h[:, :, None]+hx(grout)*(1-h[:, :, None]), h, 1.6, rough+(1-h)*.6, .7+.3*h


def put(i, t, metal=0.): cell(i, t[0], t[1], t[2], t[3], metal, t[4])


put(0, planks('b58a5c', 24, sheen=.46, seed=4))                                   # oak
put(1, planks('5b3a25', 30, sheen=.42, seed=5))                                   # walnut
c = np.ones((N, N, 3), np.float32)*hx('d9d2c3'); ink = [hx(q) for q in ('b9674a', '2f6f6b', '8c8577', 'f1ece0', '3c4147', 'd6a55c', 'a9b8b0')]
h = np.zeros((N, N), np.float32)
for k in range(430):                                                              # terrazzo
    a, b, s, t = rng.random()*N, rng.random()*N, 1.4+rng.random()**2*5.2, rng.random()*math.pi; dx = (X-a+N/2) % N-N/2; dy = (Y-b+N/2) % N-N/2
    u, v = dx*math.cos(t)+dy*math.sin(t), -dx*math.sin(t)+dy*math.cos(t); m = (abs(u)/s+abs(v)/(s*.62)+.35*abs(u+v)/s) < 1; c[m] = ink[k % 7]*(.92+.16*rng.random())
cell(2, c*(.97+.06*noise(N, 5, 9)[:, :, None]), None, 1., .22)
q = ((X//60).astype(int)+(Y//60).astype(int)) % 2; d = np.minimum(np.minimum(X % 60, 60-X % 60), np.minimum(Y % 60, 60-Y % 60)); h = np.clip((d-.6)/1.4, 0, 1)
v = noise(N, 4, 11, 5); c = np.where(q[:, :, None] == 0, hx('ece6d8'), hx('2d6f73'))*(.90+.2*v[:, :, None]); cell(3, c*(.55+.45*h[:, :, None]), h, .9, .2+.1*v, 0., .8+.2*h)
put(4, tiles('eceae2', 40, 20, 'b8b3a6'))                                         # white tiles
put(5, tiles('3f8f86', 24, 60, 'd9d6c8', shift=False, vary=.16, seed=8))          # upright sea-green tiles
w = (np.sin(X*math.pi/2)*(((Y//2) % 2)*2-1)*.5+np.sin(Y*math.pi/2)*.5); f = noise(N, 9, 21); cell(6, hx('e6ddcb')*(.93+.07*w[:, :, None])*(.94+.12*f[:, :, None]), w*.5+f, 1.1, .92)
a = ((X+Y) % 16 < 5) | ((X-Y) % 16 < 5) | (X % 16 < 3) | (Y % 16 < 3); g = np.asarray(Image.fromarray((a*255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(.8)), np.float32)/255
cell(7, hx('3a2616')*(1-g[:, :, None])+hx('d2a869')*g[:, :, None]*(.9+.2*noise(N, 30, 5)[:, :, None]), g, 1.8, .62, 0., .35+.65*g)                    # cane
f = noise(N, 5, 31, 6); cell(8, hx('efe6d6')*(.94+.1*f[:, :, None]), f, 5., .86)    # plaster
wide = 15; d = X % wide; h = np.clip(np.minimum(d-1, wide-4-d)/1.6, 0, 1); t = 1+(np.random.default_rng(6).random(N//wide)-.5)*.26; g = np.repeat(grey[:N, :wide-3], 1, 1)
b = np.zeros((N, N, 3), np.float32)
for k in range(N//wide):
    s = rng.integers(0, N); b[:, k*wide:(k+1)*wide] = hx('8a5a36')*t[k]*(np.roll(grey[:N, s:s+wide], s, 0)[:, :, None]**1.4)
cell(9, b*h[:, :, None]+hx('15100c')*(1-h[:, :, None]), h, 2.4, .5+(1-h)*.4, 0., .25+.75*h)                                                          # slats
f = noise(N, 3, 41, 6); v = np.abs(f-.5); vein = np.clip(1-v*26, 0, 1)*noise(N, 4, 42); cell(10, hx('efeeea')*(.95+.08*noise(N, 6, 43)[:, :, None])*(1-vein[:, :, None]*.55), None, 1., .12)      # marble
f = np.random.default_rng(3).random((N, 1), np.float32)*.5+noise(N, 40, 44)*.5; f = np.broadcast_to(f, (N, N)); cell(11, hx('b9bbbd')*(.9+.2*f[:, :, None]), f, .5, .28+.12*f, 1.)               # brushed steel
w = np.sin(X*math.pi/3)*np.sin(Y*math.pi/3+((X//6) % 2)*math.pi); band = ((Y % 80) < 9) | ((Y % 80 > 16) & (Y % 80 < 20)); cell(12, np.where(band[:, :, None], hx('2f6a74'), hx('cdb68c'))*(.82+.18*w[:, :, None]), w, 1.2, .95)     # woven mat
d = np.minimum(X % 20, 20-X % 20); h = np.clip(d/2, 0, 1); cell(13, hx('8fb9bb')*(.95+.08*noise(N, 7, 45)[:, :, None])*(.72+.28*h[:, :, None]), h, 1.4, .5, 0., .7+.3*h)                         # beaded boards
u = abs(X/N-.5)*2; ribs = np.sin((Y+u*60)*math.pi/7)*.5+.5; cell(14, (hx('2f5a26')*(1-.35*u[:, :, None])+hx('6f9a3f')*.35*(1-u[:, :, None])**3)*(.86+.14*ribs[:, :, None]), ribs*.5-(u < .06), 1.1, .42)   # leaf
f = noise(N, 6, 47, 5); cell(15, hx('c65f47')*(.93+.12*f[:, :, None]), f, 3., .72)  # coral wall

# Surfaces of the shops of seven kinds, in cells that nothing else wears.
q = ((X//60).astype(int)+(Y//60).astype(int)) % 2; d = np.minimum(np.minimum(X % 60, 60-X % 60), np.minimum(Y % 60, 60-Y % 60)); h = np.clip((d-.5)/1.2, 0, 1); v = noise(N, 5, 51, 5)
cell(2, np.where(q[:, :, None] == 0, hx('efece4'), hx('1c1b1d'))*(.92+.16*v[:, :, None])*(.6+.4*h[:, :, None]), h, .8, .16+.08*v, 0., .85+.15*h)          # chess
put(6, tiles('b8623f', 60, 60, 'd8c3a6', joint=3.2, shift=False, vary=.2, seed=17, rough=.62))                                                       # clay
d = np.minimum(X % 40, 40-X % 40); h = np.clip(d/2.4, 0, 1); f = noise(N, 6, 53, 5); cell(8, hx('43264f')*(.9+.2*f[:, :, None])*(.5+.5*h[:, :, None]), h, 1.8, .5, 0., .6+.4*h)      # plum boards
a, b = (X+Y) % 60, (X-Y) % 60; g = np.clip(3.4-np.minimum(np.minimum(a, 60-a), np.minimum(b, 60-b)), 0, 1); f = noise(N, 6, 57, 5)
cell(12, (hx('a9c49a')*(.92+.16*f[:, :, None]))*(1-g[:, :, None])+hx('f7f6ee')*g[:, :, None], g, 2., .7, 0., .8+.2*g)                                  # a white trellis on sage

# Plain colours, eight by eight; the lower they lie, the duller: glazed, satin, matt, metal.
INKS = '''f4f1e8 e9dcc0 d8b98a b98a52 7a4b2b 3a2417 1d1a19 0c0d0f
e8553d c93a34 8f2330 f08a4b f2b33d f6d86b 7fb069 3f7d4e
1f6f78 2ea6a0 9fd8cf 7fc3df 3d7fb5 22456f 5b4a8a e58fa8
f7f3ea eadfce c9b79c a99675 6d5a48 4b4038 2c2a2b 17181a
d9543f f3a48c f0c9b4 e9b44c 9bbf8a 4d7c6f 2b5d63 193a45
bcd9dc 88b4c4 5a87a8 355477 6a6f7a 9a9ca0 c4c3bf e6e4dd
c9a24b a87f33 b46a3c 8d9195 c6c8ca 5a5c5f 2a2b2d e2c77d
8b5a3c a87650 c99a6b e2c9a0 5e8c4a 3c6b3a 87a95b 2f4f2b'''.split()
x0, y0 = 0, 512
for i, h_ in enumerate(INKS):
    x, y = x0+(i % 8)*32, y0+(i//8)*32; r = i//8
    col[y:y+32, x:x+32] = hx(h_); arm[y:y+32, x:x+32] = (1, (.14, .2, .3, .55, .8, .8, .26, .6)[r], 1. if r == 6 else 0.)

# The prints. Drawn twice as large.
K = 2; img = Image.fromarray((np.clip(col, 0, 1)*255).astype(np.uint8)).resize((S*K, S*K), Image.NEAREST); D = ImageDraw.Draw(img)
FT = {'fut': ('Inter-VariableFont_opsz,wght.ttf', 500), 'futb': ('Inter-VariableFont_opsz,wght.ttf', 750), 'cond': ('Inter-VariableFont_opsz,wght.ttf', 700), 'chalk': ('NotoSansSC-VariableFont_wght.ttf', 500), 'scr': ('DancingScript.ttf', 600), 'bru': ('DancingScript.ttf', 700), 'cop': ('NotoSerifSC-VariableFont_wght.ttf', 800), 'gil': ('Inter-VariableFont_opsz,wght.ttf', 450), 'zh': ('NotoSansSC-VariableFont_wght.ttf', 600)}
def face(font, px):
    """One of the open fonts with the weight listed in the table."""
    p, w = FT[font]
    f = ImageFont.truetype(str(FONTS/p), int(px))
    if w: f.set_variation_by_axes([a['default'] if a['minimum'] > w or a['maximum'] < w or a['maximum'] < 100 else w for a in f.get_variation_axes()])
    return f
rgb = lambda h: tuple(int(h[i:i+2], 16) for i in (0, 2, 4))


def text(x, y, t, size, ink, font='fut', at='mm', wide=0):
    f = face(font, size*K)
    if wide and f.getlength(t) > wide*K: f = face(font, size*K*wide*K/f.getlength(t))
    D.text((x*K, y*K), t, fill=rgb(ink), font=f, anchor=at)


def box(x, y, w, h_, ink, r=0): D.rounded_rectangle((x*K, y*K, (x+w)*K-1, (y+h_)*K-1), r*K, fill=rgb(ink)) if r else D.rectangle((x*K, y*K, (x+w)*K-1, (y+h_)*K-1), fill=rgb(ink))
def disc(x, y, r, ink, q=1.): D.ellipse(((x-r)*K, (y-r*q)*K, (x+r)*K, (y+r*q)*K), fill=rgb(ink))
def poly(p, ink): D.polygon([(a*K, b*K) for a, b in p], fill=rgb(ink))
def line(p, ink, w): D.line([(a*K, b*K) for a, b in p], fill=rgb(ink), width=int(w*K), joint='curve')


def palm(x, y, s, ink, lean=.18):
    line([(x+lean*s*t*t, y-s*t) for t in np.linspace(0, 1, 9)], ink, s*.045); tx, ty = x+lean*s, y-s
    for a in (-.35, .1, .5, 1., 1.6, 2.1, 2.65, 3.1, 3.5):
        p = [(tx+math.cos(a)*s*.42*t, ty-math.sin(a)*s*.24*t+s*.30*t*t) for t in np.linspace(0, 1, 8)]; q = [(tx+math.cos(a)*s*.42*t, ty-math.sin(a)*s*.24*t+s*.30*t*t+s*.075*math.sin(math.pi*t)) for t in np.linspace(1, 0, 8)]
        poly(p+q, ink)


# 17: labels, 18: price tags, 19: backs of books, 20 to 23: shirts
for i, (a, b, t) in enumerate((('f4f1e8', '1f6f78', 'KELP'), ('1d1a19', 'e9b44c', 'RUM CAY'), ('e8553d', 'fff6e0', 'TIKI'), ('f2b33d', '3a2417', 'HONEY'), ('9fd8cf', '22456f', 'SPF 30'), ('fff6e0', 'c93a34', 'CHILI'), ('22456f', 'f4f1e8', 'TONIC'), ('f0c9b4', '8f2330', 'GUAVA'),
        ('3f7d4e', 'f4f1e8', 'LIME'), ('f4f1e8', '7a4b2b', 'ROAST'), ('e58fa8', 'fff6e0', 'ROSE'), ('eadfce', '22456f', 'SEA SALT'), ('2b5d63', 'f6d86b', 'ALOE'), ('f08a4b', '3a2417', 'MANGO'), ('d8b98a', '3a2417', 'COCOA'), ('f7f3ea', '3f7d4e', 'MINT'))):
    x, y = 256+(i % 4)*64, 512+(i//4)*64; box(x, y, 64, 64, a); box(x+4, y+6, 56, 2, b); box(x+4, y+56, 56, 2, b); text(x+32, y+27, t, 17, b, 'futb', wide=54); text(x+32, y+44, 'ISLAND MADE', 6.5, b, 'fut', wide=50)
for i, t in enumerate(('$12', '$8', '$24', '$35', '$6', '$18', '$48', '$15', '$9', '$22', '$65', '$4', '2 FOR $10', 'NEW IN', 'HANDMADE', 'LAST ONE')):
    x, y = 512+(i % 4)*64, 512+(i//4)*64; dark = i in (3, 6, 10, 13); box(x, y, 64, 64, '23262a' if dark else 'fbf7ec'); text(x+32, y+26, t, 26 if len(t) < 4 else 14, 'fbf7ec' if dark else '23262a', 'futb', wide=54); box(x+14, y+46, 36, 1.6, 'c93a34'); box(x+20, y+51, 24, 1.2, '9a9ca0')
x = 768
for band in range(2):
    x = 768
    while x < 1024:
        w = int(rng.integers(9, 21)); w = min(w, 1024-x); hgt = int(rng.integers(100, 126)); ink = INKS[int(rng.integers(8, 48))]; top = 512+band*128
        box(x, top, w, 128, '120d0a'); box(x+.5, top+128-hgt, w-1, hgt, ink); box(x+.5, top+128-hgt+10, w-1, 2, 'f0e2b8'); box(x+.5, top+116, w-1, 2, 'f0e2b8')
        if w > 11: box(x+w/2-1.6, top+128-hgt+22, 3.2, hgt*.45, 'f0e2b8')
        x += w
def tee(i, back):
    x, y = 1024+i*256, 512; box(x, y, 256, 256, back); return x+128, y+128
x, y = tee(0, 'f4f1e8'); disc(x, y-8, 74, 'f2b33d'); [box(x-80, y+6+k*13, 160, 4+k, 'f4f1e8') for k in range(6)]; palm(x-22, y+58, 96, '22456f'); text(x, y+92, 'SALT LINE', 30, '22456f', 'futb')
x, y = tee(1, '1f6f78'); [line([(x-84+t*4, y-20+k*22+10*math.sin(t*.32+k)) for t in range(43)], 'e9dcc0', 5) for k in range(3)]; text(x, y-62, 'SLOW TIDE', 34, 'f6d86b', 'bru'); text(x, y+82, 'SURF CLUB', 22, 'e9dcc0', 'cop')
x, y = tee(2, 'e58f7a'); disc(x, y-6, 66, 'fff1d6'); [poly([(x+math.cos(a)*30, y-6+math.sin(a)*30), (x+math.cos(a+.16)*62, y-6+math.sin(a+.16)*62), (x+math.cos(a-.16)*62, y-6+math.sin(a-.16)*62)], 'e58f7a') for a in np.arange(0, 6.2, .52)]; text(x, y+90, 'SUNDAY SUN', 26, 'fff1d6', 'futb')
x, y = tee(3, '23364f'); poly([(x-70, y+30), (x+70, y+30), (x+46, y+58), (x-46, y+58)], 'f4f1e8'); poly([(x-4, y+22), (x-4, y-78), (x-62, y+22)], 'e8553d'); poly([(x+4, y+22), (x+4, y-64), (x+52, y+22)], 'f6d86b'); text(x, y+88, 'HARBOR DAYS', 24, 'f4f1e8', 'futb')

# Three boards over the bar, 512 by 384.
def board(i): x, y = i*512, 768; box(x, y, 512, 384, '20292b'); D.rectangle(((x+10)*K, (y+10)*K, (x+502)*K, (y+374)*K), outline=rgb('c9b79c'), width=2*K); return x, y
def rows(x, y, w, items, ink='f3ecdc', size=25, step=33):
    for k, (a, b) in enumerate(items): text(x, y+k*step, a, size, ink, 'chalk', 'lm'); text(x+w, y+k*step, b, size, 'f2c66d', 'chalk', 'rm')
x, y = board(0); text(x+256, y+48, 'Coffee', 62, 'f2c66d', 'bru'); rows(x+44, y+110, 424, (('ESPRESSO', '1.50'), ('CORTADO', '2.25'), ('CAFE CON LECHE', '2.75'), ('ICED COCONUT', '3.50'), ('MOCHA', '3.25'), ('POT OF TEA', '2.00'))); text(x+256, y+334, 'roasted on the island', 26, '9fd8cf', 'scr')
x, y = board(1); disc(x+256, y+92, 58, 'f2c66d'); box(x+190, y+104, 132, 50, '20292b'); [line([(x+170+t*4.4, y+112+k*13+5*math.sin(t*.45+k)) for t in range(40)], '9fd8cf', 3) for k in range(3)]; text(x+256, y+206, 'TIDEPOOL', 74, 'f3ecdc', 'futb', wide=430); text(x+256, y+258, 'coffee  juice  ices', 33, 'f2c66d', 'bru'); text(x+256, y+326, 'OPEN SEVEN TO TEN', 23, '9fd8cf', 'fut')
x, y = board(2); text(x+256, y+48, 'From the case', 54, 'f2c66d', 'bru'); rows(x+44, y+110, 424, (('KEY LIME PIE', '3.75'), ('GUAVA PASTRY', '2.25'), ('BANANA BREAD', '2.50'), ('MANGO ICE', '3.00'), ('ORANGE JUICE', '2.75'), ('CUBAN TOAST', '1.75'))); text(x+256, y+334, 'baked this morning', 26, '9fd8cf', 'scr')
# The card with the hours, 256 by 384, and small signs beside it.
x, y = 1536, 768; box(x, y, 256, 384, 'fbf8f0'); D.rectangle(((x+9)*K, (y+9)*K, (x+247)*K, (y+375)*K), outline=rgb('1f6f78'), width=3*K); text(x+128, y+58, 'HOURS', 50, '1f6f78', 'futb'); box(x+60, y+88, 136, 3, 'e8553d')
for k, (a, b) in enumerate((('MON - THU', '7 - 9'), ('FRIDAY', '7 - 11'), ('SATURDAY', '8 - 11'), ('SUNDAY', '8 - 8'))): text(x+26, y+128+k*42, a, 22, '23262a', 'fut', 'lm'); text(x+230, y+128+k*42, b, 24, '23262a', 'futb', 'rm')
text(x+128, y+312, 'please come in', 34, 'e8553d', 'bru'); text(x+128, y+348, 'NO SAND, NO SHOES, NO PROBLEM', 10, '6d5a48', 'fut', wide=214)
x, y = 1792, 768; box(x, y, 256, 128, 'c93a34'); D.rectangle(((x+7)*K, (y+7)*K, (x+249)*K, (y+121)*K), outline=rgb('fbf7ec'), width=3*K); text(x+128, y+52, 'OPEN', 70, 'fbf7ec', 'futb'); text(x+128, y+103, 'come on in', 26, 'f6d86b', 'bru')
for k, t in enumerate(('PULL', 'PUSH')): box(x+k*128, y+128, 128, 64, 'c9a24b'); text(x+64+k*128, y+160, t, 36, '3a2417', 'futb')
box(x, y+192, 256, 192, 'f4f1e8'); [box(x, y+192+k*32, 256, 16, '2ea6a0') for k in range(6)]                                       # cloth with stripes

# Eight pictures, 256 by 384.
def pic(i, back): x, y = i*256, 1152; box(x, y, 256, 384, back); return x, y
def sky(x, y, w, a, b, h_): [box(x, y+h_*k/60, w, h_/60+1, '%02x%02x%02x' % tuple(int(p+(q-p)*k/59) for p, q in zip(rgb(a), rgb(b)))) for k in range(60)]
x, y = pic(0, '1f6f78'); sky(x, y, 256, 'f2a65a', 'f6d5a8', 230); disc(x+168, y+168, 38, 'fff1d6'); box(x, y+230, 256, 154, '2b8f96'); [box(x+150-k*6, y+236+k*15, 36+k*12, 4, 'f6d5a8') for k in range(8)]; palm(x+62, y+372, 250, '16323a', .22)
x, y = pic(1, 'f3ead8'); [disc(x+128, y+190, 104-k*17, q) for k, q in enumerate(('e8553d', 'f2b33d', 'f3ead8', '2ea6a0', '22456f'))]; text(x+128, y+348, 'LOW TIDE  1961', 22, '22456f', 'futb')
x, y = pic(2, '9fd8cf'); poly([(x, y+384), (x, y+250), (x+256, y+214), (x+256, y+384)], 'f3dfb8'); box(x, y+206, 256, 26, '2b8f96'); [(poly([(x+40+k*70, y+300+k*14), (x+74+k*70, y+232+k*14), (x+110+k*70, y+300+k*14)], q), line([(x+74+k*70, y+232+k*14), (x+74+k*70, y+338+k*14)], '7a4b2b', 3)) for k, q in enumerate(('e8553d', 'f6d86b', '3d7fb5'))]; text(x+128, y+62, 'THE BEACH', 44, '22456f', 'futb', wide=230)
x, y = pic(3, '22456f'); [line([(x+128+math.cos(a)*r*.9, y+196+math.sin(a)*r*1.1) for a, r in zip(np.linspace(0, 14, 90), np.linspace(4, 118, 90))], 'e9dcc0', 5)]; text(x+128, y+350, 'NAUTILUS', 26, 'f2b33d', 'cop')
x, y = pic(4, 'e58fa8'); disc(x+128, y+150, 92, 'f6c9d0'); line([(x+120, y+330), (x+122, y+236)], '7a2a45', 5); line([(x+142, y+332), (x+138, y+236)], '7a2a45', 5); disc(x+132, y+214, 52, 'd9546f', .62); line([(x+92, y+206), (x+72, y+150), (x+104, y+110), (x+94, y+78)], 'd9546f', 15); poly([(x+90, y+70), (x+62, y+88), (x+88, y+92)], '23262a')
x, y = pic(5, 'f7f3ea'); [disc(x+128+math.cos(a)*56, y+180+math.sin(a)*66, 40, q, 1.4) for a, q in zip(np.arange(0, 6.2, .9), ('e8553d', 'f3a48c', 'e8553d', 'f0c9b4', 'e8553d', 'f3a48c', 'f0c9b4'))]; disc(x+128, y+180, 24, 'f2b33d'); line([(x+128, y+246), (x+120, y+376)], '3f7d4e', 7)
x, y = pic(6, 'eadfce'); [line([(x+20, y+60+k*46), (x+236, y+60+k*46)], 'c9b79c', 1.2) for k in range(7)]; [line([(x+40+k*44, y+30), (x+40+k*44, y+350)], 'c9b79c', 1.2) for k in range(5)]; poly([(x+86, y+44), (x+124, y+76), (x+112, y+140), (x+150, y+204), (x+142, y+286), (x+170, y+340), (x+128, y+326), (x+100, y+250), (x+92, y+170), (x+62, y+104)], '9bbf8a'); text(x+196, y+92, 'CAYS', 28, '2b5d63', 'cop')
x, y = pic(7, '193a45'); disc(x+128, y+130, 60, 'f4f1e8'); disc(x+150, y+116, 54, '193a45'); [line([(x+t*5, y+250+k*26+7*math.sin(t*.3+k*1.3)) for t in range(53)], '2ea6a0', 4) for k in range(5)]; text(x+128, y+36, 'NIGHT SWIM', 30, 'f6d86b', 'futb')
# Four wide boards with names, 512 by 256.
def wide(i, back): x, y = i*512, 1536; box(x, y, 512, 256, back); return x, y
x, y = wide(0, '1d4e55'); text(x+256, y+108, 'Tidepool', 128, 'f6e7c4', 'bru', wide=460); text(x+256, y+204, 'COFFEE BAR', 36, 'f2b33d', 'futb')
x, y = wide(1, 'f0e8d6'); text(x+256, y+104, 'SALT LINE', 104, '22456f', 'futb', wide=460); box(x+36, y+160, 440, 6, 'e8553d'); text(x+256, y+206, 'surf  &  swim', 54, 'e8553d', 'bru')
x, y = wide(2, 'c65f47'); text(x+256, y+104, 'Shell & Stamp', 96, 'fff1d6', 'scr', wide=460); text(x+256, y+202, 'GIFTS FROM THE SHORE', 30, 'fff1d6', 'fut', wide=440)
x, y = wide(3, '2b5d63'); sky(x, y, 512, 'f2a65a', 'f9e0b5', 150); disc(x+360, y+136, 34, 'fff6e0'); box(x, y+150, 512, 106, '2f8d94'); [palm(x+60+k*60, y+250, 150+k*24, '15333a', .2-.12*k) for k in range(3)]; [box(x+330-k*8, y+158+k*13, 60+k*16, 4, 'f9e0b5') for k in range(7)]
# The last row: four boards to surf on (128 each), postcards, a towel, two kinds of paper.
for i, (a, b, d_) in enumerate((('f4f1e8', 'e8553d', 'f2b33d'), ('2ea6a0', 'f4f1e8', '22456f'), ('f6d86b', '1f6f78', 'f4f1e8'), ('22456f', 'e58fa8', 'f4f1e8'))):
    x, y = i*128, 1792; box(x, y, 128, 256, a)
    if i == 0: box(x, y+150, 128, 26, b); box(x, y+182, 128, 12, d_)
    if i == 1: box(x+50, y, 28, 256, b); box(x+60, y, 8, 256, d_)
    if i == 2: [box(x, y+190+k*16, 128, 8, b) for k in range(4)]; disc(x+64, y+80, 26, b); disc(x+64, y+80, 17, d_)
    if i == 3: poly([(x, y+70), (x+128, y+20), (x+128, y+60), (x, y+110)], b); poly([(x, y+124), (x+128, y+74), (x+128, y+88), (x, y+138)], d_)
    box(x+62.5, y, 3, 256, '7a4b2b')
for i in range(12):
    x, y = 512+(i % 4)*64, 1792+(i//4)*85; a, b = INKS[8+int(rng.integers(0, 16))], INKS[17+int(rng.integers(0, 5))]; box(x, y, 64, 85, 'fbf7ec'); sky(x+3, y+3, 58, a, 'f6d5a8', 40); box(x+3, y+43, 58, 22, b); palm(x+20+(i % 3)*8, y+66, 44, '16323a'); text(x+32, y+74, ('GREETINGS', 'ALOHA', 'THE CAYS', 'WISH YOU WERE HERE')[i % 4], 9, '22456f', 'futb', wide=54)
x, y = 768, 1792; [box(x+k*32, y, 32, 256, ('e8553d', 'f4f1e8', 'f2b33d', 'f4f1e8')[k % 4]) for k in range(8)]
x, y = 1024, 1792; box(x, y, 256, 256, 'f4f1e8'); [disc(x+16+(k % 8)*32+(16 if (k//8) % 2 else 0), y+16+(k//8)*32, 8, '3d7fb5') for k in range(64)]
x, y = 1280, 1792; box(x, y, 256, 256, 'f7e3c2'); [(disc(x+128, y+128, 116-k*8, q)) for k, q in enumerate(('d8a05a', 'e9b978', 'f3cf95'))]; [disc(x+128+math.cos(k*2.4)*k*4.1, y+128+math.sin(k*2.4)*k*4.1, 6, ('c93a34', '7a2a45')[k % 2]) for k in range(22)]        # a cake from above
x, y = 1536, 1792; sky(x, y, 512, 'f4f1e8', 'e9dcc0', 256); [line([(x+t*8, y+30+k*36+9*math.sin(t*.35+k)) for t in range(65)], '9fd8cf', 6) for k in range(7)]
# The shops of seven kinds: four names, eight sleeves of records, stripes, a cloth, prices. They lie where nothing was in use.
def name(x, y, back): box(x, y, 512, 256, back); return x, y
x, y = name(768, 1152, '2a1733'); [disc(x+92, y+128, 84-k*9, ('0c0d0f', '1d1a19')[k % 2]) for k in range(6)]; disc(x+92, y+128, 30, 'e58fa8'); disc(x+92, y+128, 5, '0c0d0f'); text(x+340, y+100, 'FLIPSIDE', 92, 'f6d86b', 'futb', wide=306); text(x+340, y+186, 'CAY RECORDS', 40, 'e58fa8', 'futb', wide=290)
x, y = name(1280, 1152, 'f3f1e4'); [(disc(x+cx+math.cos(a)*r*.62, y+cy+math.sin(a)*r*.62, r*.46, q)) for cx, cy, r, q in ((58, 60, 40, 'e58fa8'), (456, 196, 44, 'f08a4b'), (452, 56, 30, 'f2b33d'), (62, 202, 32, 'd9546f')) for a in np.arange(0, 6.2, 1.05)]; [disc(x+cx, y+cy, 11, 'f6d86b') for cx, cy in ((58, 60), (456, 196), (452, 56), (62, 202))]
text(x+256, y+108, 'Fern & Tide', 100, '2f5a34', 'scr', wide=330); text(x+256, y+198, 'FLOWERS', 46, '3f7d4e', 'futb')
x, y = name(1536, 1536, 'e9b44c'); text(x+256, y+106, 'Crumb Harbor', 104, '5a2a14', 'bru', wide=450); box(x+66, y+166, 380, 5, 'fff1d6'); text(x+256, y+208, 'BREAD  &  CAKES', 40, '5a2a14', 'futb')
x, y = name(1536, 1792, '16233f'); [poly([(x+k*34-40, y+256), (x+k*34-23, y+256), (x+k*34+17, y+226), (x+k*34, y+226)], ('c93a34', 'f4f1e8')[k % 2]) for k in range(18)]; [poly([(x+k*34-40, y+30), (x+k*34-23, y+30), (x+k*34+17, y), (x+k*34, y)], ('c93a34', 'f4f1e8')[k % 2]) for k in range(18)]
text(x+256, y+104, "CAPTAIN'S CUT", 84, 'f4f1e8', 'futb', wide=450); text(x+256, y+182, 'BARBER', 54, 'e9b44c', 'cop')
for i, (a, b, c_, t) in enumerate((('f2b33d', 'c93a34', '3a2417', 'SUN COMBO'), ('1f6f78', 'f6d86b', 'f4f1e8', 'NIGHT TIDE'), ('e58fa8', '5b4a8a', 'fff1d6', 'PINK MOTEL'), ('f4f1e8', '1d1a19', 'c93a34', 'TWO TONE'), ('22456f', '9fd8cf', 'f08a4b', 'LOW WATER'), ('c93a34', 'f4f1e8', 'f2b33d', 'RED CAR'), ('3f7d4e', 'f0c9b4', '1d1a19', 'PALMISTRY'), ('5b4a8a', 'f08a4b', 'f6d86b', 'LATE SHOW'))):
    x, y = 768+i*128, 1408; box(x, y, 128, 128, a); m = i % 4
    if m == 0: disc(x+64, y+62, 34, b); [box(x+16, y+66+k*9, 96, 3+k, a) for k in range(4)]
    if m == 1: [disc(x+64, y+60, 42-k*10, (b, a)[k % 2]) for k in range(4)]
    if m == 2: poly([(x, y+92), (x, y+58), (x+52, y+26), (x+84, y+58), (x+128, y+34), (x+128, y+92)], b); disc(x+94, y+26, 12, c_)
    if m == 3: [box(x+12+k*22, y+18+(k*37) % 34, 14, 72-(k*37) % 34, (b, c_)[k % 2]) for k in range(5)]
    text(x+64, y+111, t, 19, c_, 'futb', wide=112)
x, y = 1792, 960; box(x, y, 256, 192, 'a9a6a0')                     # stripes for a pole with a light in it, so they are painted darker than they look
for k in range(-2, 9): poly([(x, y+k*64-0), (x+64, y+k*64-64), (x+64, y+k*64-42), (x, y+k*64+22)], 'a82c28') if k < 4 else None; poly([(x, y+k*64+32), (x+64, y+k*64-32), (x+64, y+k*64-12), (x, y+k*64+52)], '22456f') if k < 4 else None
box(x+64, y-0, 64, 192, 'f4f1e8'); [box(x+64+k*16, y, 8, 192, 'e79a8f') for k in range(4)]; [box(x+64, y+k*16, 64, 8, 'e79a8f') for k in range(12)]; [box(x+64+k*16, y+j*16, 8, 8, 'c93a34') for k in range(4) for j in range(12)]
box(x+128, y, 128, 192, '16233f'); [text(x+142, y+44+k*42, a, 21, 'f4f1e8', 'fut', 'lm') or text(x+242, y+44+k*42, b, 24, 'e9b44c', 'futb', 'rm') for k, (a, b) in enumerate((('CUT', '8'), ('SHAVE', '5'), ('BEARD', '4'), ('BOYS', '6')))]
done = np.asarray(img.resize((S, S), Image.LANCZOS), np.float32)/255; col[512:] = done[512:]
# Paper is dull, a lacquered board less so.
arm[512:768, 256:2048] = (1, .62, 0); arm[768:1152] = (1, .72, 0); arm[1152:1792] = (1, .5, 0); arm[1792:2048, :512] = (1, .16, 0); arm[1792:2048, 512:] = (1, .8, 0); arm[896:960, 1792:2048] = (1, .3, 1); arm[768:896, 1792:2048] = (1, .35, 0)
arm[960:1152, 1792:1856] = (1, .2, 0)
q = ((X+Y)//60+((X-Y)//60)).astype(int) % 2; a, b = (X+Y) % 60, (X-Y) % 60; h = np.clip(np.minimum(np.minimum(a, 60-a), np.minimum(b, 60-b))/1.6, 0, 1); v = noise(N, 5, 61, 5)
cell(58, np.where(q[:, :, None] == 0, hx('f1e4c6'), hx('d08a4e'))*(.92+.14*v[:, :, None])*(.7+.3*h[:, :, None]), h, .8, .3+.1*v, 0., .85+.15*h)            # biscuit: cream and honey, laid cornerwise
OUT.mkdir(parents=True, exist_ok=True)
im = lambda a: Image.fromarray((np.clip(a, 0, 1)*255+.5).astype(np.uint8))
if BASE: im(col).save(OUT/'Shop_col.jpg', quality=91, subsampling=0); im(nor).resize((1024, 1024), Image.BOX).save(OUT/'Shop_nor.jpg', quality=90, subsampling=0); im(arm).resize((1024, 1024), Image.BOX).save(OUT/'Shop_arm.jpg', quality=88)
print([(p.name, p.stat().st_size) for p in sorted(OUT.glob('Shop_*'))])

# The same cards, hours and boards with Chinese beside the English. Where each piece goes on the big picture: ZH, and the same table is in PalmShopDepth.cpp. Prices stay what they were.
def over(x, y, w, h_, back, parts, size, gap=14, room=470):
    """One line of several fonts, in the middle."""
    f = [face(q, size*k*K) for _, q, k, _ in parts]; long = [a.getlength(t) for a, (t, *_) in zip(f, parts)]; k = min(1., room*K/(sum(long)+gap*K*(len(parts)-1)))
    if back: box(x-w/2, y-h_/2, w, h_, back)
    at = x*K-(sum(long)+gap*K*(len(parts)-1))*k/2
    for (t, q, z, ink), l in zip(parts, long): D.text((at, y*K), t, fill=rgb(ink), font=face(q, size*z*k*K), anchor='lm'); at += (l+gap*K)*k
for i, (t, zh, en) in enumerate((('$12', '今日价', 'TODAY'), ('$8', '每件', 'EACH'), ('$24', '岛上产', 'LOCAL'), ('$35', '手工做', 'HANDMADE'), ('$6', '每件', 'EACH'), ('$18', '新到', 'NEW IN'), ('$48', '店主选', 'OUR PICK'), ('$15', '每件', 'EACH'), ('$9', '每件', 'EACH'), ('$22', '岛上产', 'LOCAL'), ('$65', '限量', 'LIMITED'), ('$4', '今日价', 'TODAY'), ('$10', '两件', '2 FOR'), ('', '新到', 'NEW IN'), ('', '手工做', 'HANDMADE'), ('', '最后一件', 'LAST ONE'))):
    x, y = 512+(i % 4)*64, 512+(i//4)*64; dark = i in (3, 6, 10, 13); a, b = ('23262a', 'fbf7ec') if dark else ('fbf7ec', '23262a'); box(x, y, 64, 64, a)
    if t: text(x+32, y+13, zh, 14, b, 'zh', wide=56); text(x+32, y+34, t, 24, b, 'futb', wide=54); text(x+32, y+54, en, 9.5, b, 'futb', wide=54); box(x+12, y+46.4, 40, 1.4, 'c93a34')
    else: text(x+32, y+24, zh, 22, b, 'zh', wide=54); box(x+12, y+38, 40, 1.4, 'c93a34'); text(x+32, y+50, en, 12, b, 'futb', wide=54)
box(548, 1766, 440, 20, 'f0e8d6'); over(256, 1743, 440, 42, '1d4e55', (('咖啡', 'zh', 1, 'f2b33d'), ('COFFEE BAR', 'futb', .92, 'f2b33d')), 38); over(768, 1743, 440, 58, 'f0e8d6', (('冲浪 泳装', 'zh', .82, 'e8553d'), ('surf  &  swim', 'bru', 1, 'e8553d')), 50); over(1280, 1738, 470, 44, 'c65f47', (('海边礼品', 'zh', 1, 'fff1d6'), ('GIFTS FROM THE SHORE', 'fut', .86, 'fff1d6')), 32, room=450)
over(1108, 1338, 312, 52, '2a1733', (('唱片', 'zh', 1, 'e58fa8'), ('CAY RECORDS', 'futb', .9, 'e58fa8')), 38, room=300); over(1536, 1350, 290, 54, 'f3f1e4', (('鲜花', 'zh', .95, '3f7d4e'), ('FLOWERS', 'futb', 1, '3f7d4e')), 42, room=286); over(1792, 1744, 440, 50, 'e9b44c', (('面包 蛋糕', 'zh', .95, '5a2a14'), ('BREAD  &  CAKES', 'futb', .9, '5a2a14')), 40); over(1792, 1975, 420, 58, '16233f', (('理发', 'zh', .9, 'e9b44c'), ('BARBER', 'cop', 1, 'e9b44c')), 52)
for x in (256, 1280): box(x-235, 846, 470, 17, '20292b')          # tails of the letters under it
over(256, 816, 470, 70, '20292b', (('咖啡', 'zh', .8, 'f2c66d'), ('Coffee', 'bru', 1, 'f2c66d')), 56); over(1280, 816, 470, 70, '20292b', (('柜里现有', 'zh', .74, 'f2c66d'), ('From the case', 'bru', 1, 'f2c66d')), 50)
x, y = 1536, 768; box(x, y, 256, 384, 'fbf8f0'); D.rectangle(((x+9)*K, (y+9)*K, (x+247)*K, (y+375)*K), outline=rgb('1f6f78'), width=3*K); text(x+128, y+42, '营业时间', 40, '1f6f78', 'zh'); text(x+128, y+77, 'HOURS', 24, '1f6f78', 'futb'); box(x+60, y+94, 136, 3, 'e8553d')
for k, (zh, a, b) in enumerate((('周一至周四', 'MON - THU', '7 - 9'), ('周五', 'FRIDAY', '7 - 11'), ('周六', 'SATURDAY', '8 - 11'), ('周日', 'SUNDAY', '8 - 8'))): text(x+26, y+116+k*46, zh, 20, '23262a', 'zh', 'lm'); text(x+26, y+136+k*46, a, 13, '6d5a48', 'fut', 'lm'); text(x+230, y+124+k*46, b, 24, '23262a', 'futb', 'rm')
text(x+128, y+318, '欢迎光临', 28, 'e8553d', 'zh'); text(x+128, y+348, 'please come in', 24, 'e8553d', 'bru')
x, y = 1792, 768; box(x, y, 256, 128, 'c93a34'); D.rectangle(((x+7)*K, (y+7)*K, (x+249)*K, (y+121)*K), outline=rgb('fbf7ec'), width=3*K); over(x+128, y+54, 0, 0, None, (('营业中', 'zh', .82, 'fbf7ec'), ('OPEN', 'futb', 1, 'fbf7ec')), 54, room=222); text(x+128, y+101, 'come on in', 26, 'f6d86b', 'bru')
# x and y on the big picture, how wide and how high; x and y on this one. All by 16, so that no block of the JPEG has two neighbours in it.
ZH = ((512, 512, 256, 256, 0, 0), (1792, 768, 256, 128, 0, 256), (1536, 768, 256, 384, 256, 0), (0, 1536, 512, 256, 512, 0), (512, 1536, 512, 256, 512, 256), (1024, 1536, 512, 256, 512, 512), (768, 1152, 512, 256, 0, 384), (1280, 1152, 512, 256, 0, 640), (1536, 1536, 512, 256, 512, 768), (1536, 1792, 512, 256, 0, 896),
      (0, 768, 512, 96, 512, 1024), (1024, 768, 512, 96, 512, 1120))
again = np.asarray(img.resize((S, S), Image.LANCZOS)); sheet = np.zeros((1216, 1024, 3), np.uint8)
for x, y, w, h_, u, v in ZH: sheet[v:v+h_, u:u+w] = again[y:y+h_, x:x+w]
if not BASE: Image.fromarray(sheet).save(OUT/'Shop_zh.jpg', quality=91, subsampling=0); print('Shop_zh.jpg', (OUT/'Shop_zh.jpg').stat().st_size)
