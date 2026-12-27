"""Pictures of the Calima cabin: leather, quilted cloth, carpet, carbon weave, the detail sheet and the instruments.
Sources (CC0, polyhaven.com): ArmChair_01 (leather), denim_fabric_04 (weave), rough_linen (carpet). The rest is drawn here.
Usage: cabin_pictures.py ARMCHAIR_TEXTURE_DIR FABRIC_DIR OUT_DIR   (Python 3, NumPy, Pillow)
Normal maps are drawn the DirectX way and written the OpenGL way; ARM is occlusion, roughness, metal.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

CHAIR, CLOTH, OUT = (Path(p) for p in sys.argv[1:4])
N = 1024
rng = np.random.default_rng(86)


def read(path, size=None, box=None):
    im = Image.open(path).convert('RGB')
    if box:
        im = im.crop(box)
    if size:
        im = im.resize((size, size), Image.LANCZOS)
    return np.asarray(im).astype(float)/255.


def seamless(a, edge=.22):
    """Cross-fade a crop with itself shifted by one half."""
    h, w = a.shape[:2]
    def ramp(n):
        x = np.abs(np.linspace(-1, 1, n))
        return np.clip((1-x)/edge/1., 0, 1)
    k = np.minimum.outer(ramp(h), ramp(w))
    k = (k*k*(3-2*k))[..., None] if a.ndim == 3 else k*k*(3-2*k)
    return a*k+np.roll(a, (h//2, w//2), (0, 1))*(1-k)


def blur(a, r):
    f = np.fft.rfft2(a)
    y = np.fft.fftfreq(a.shape[0])[:, None]
    x = np.fft.rfftfreq(a.shape[1])[None]
    return np.fft.irfft2(f*np.exp(-2*np.pi**2*r*r*(x*x+y*y)), a.shape)


def noise(r, n=N):
    a = blur(rng.standard_normal((n, n)), r)
    return a/a.std()


def cells(count, n=N):
    """Distance to the border between the two nearest of a jittered grid of points, periodic."""
    g = np.arange(count)
    px = (g[None, :]+rng.uniform(.08, .92, (count, count)))/count*n
    py = (g[:, None]+rng.uniform(.08, .92, (count, count)))/count*n
    y, x = np.mgrid[:n, :n]+.5
    cy, cx = (y*count/n).astype(int), (x*count/n).astype(int)
    best = np.full((2, n, n), 1e9)
    for j in range(-2, 3):
        for i in range(-2, 3):
            a, b = (cy+j) % count, (cx+i) % count
            dx = np.abs(px[a, b]-x); dy = np.abs(py[a, b]-y)
            d = np.hypot(np.minimum(dx, n-dx), np.minimum(dy, n-dy))
            lo = np.minimum(best[0], d)
            best[1] = np.minimum(np.maximum(best[0], d), best[1])
            best[0] = lo
    return (best[1]-best[0])*count/n


def slope(h):
    return -(np.roll(h, -1, 1)-np.roll(h, 1, 1))/2, -(np.roll(h, -1, 0)-np.roll(h, 1, 0))/2


def bend(*pairs):
    x = sum(p[0] for p in pairs); y = sum(p[1] for p in pairs)
    n = np.stack([x, y, np.ones_like(x)], -1)
    return n/np.linalg.norm(n, axis=-1, keepdims=True)*.5+.5


def as_slope(img, strength):
    v = img*2-1
    z = np.maximum(v[..., 2], .3)
    x, y = v[..., 0]/z, v[..., 1]/z
    return (x-x.mean())*strength, (y-y.mean())*strength


SMALL = {'leather_arm', 'quilt_arm', 'carpet_col', 'carpet_nor_gl', 'carpet_arm', 'kit_arm', 'kit_glow'}


def save(name, a, q=88):
    a = np.clip(a, 0, 1)
    if name.endswith('nor_gl'):
        a[..., 1] = 1-a[..., 1]
    if a.ndim == 2:
        a = np.repeat(a[..., None], 3, -1)
    im = Image.fromarray(np.rint(a*255).astype('u1'))
    if name in SMALL:
        im = im.resize((im.width//2, im.height//2), Image.BOX)
    im.save(OUT/f'{name}.jpg', quality=q, subsampling=0 if 'nor' in name else 2, optimize=True)


def arm(ao, rough, metal=0.):
    return np.stack(np.broadcast_arrays(ao, rough, metal), -1).astype(float)


# The even middle of the back rest: real hide, without the seams of the chair.
crop = (84, 70, 424, 410)
hide = seamless(read(CHAIR/'Armchair_01_diff_1k.jpg', N, crop)).mean(-1)
hide = hide/hide.mean()
hide_r = seamless(read(CHAIR/'Armchair_01_arm_1k.jpg', N, crop))[..., 1]
hide_n = seamless(read(CHAIR/'Armchair_01_nor_gl_1k.jpg', N, crop))
hide_n[..., 1] = 1-hide_n[..., 1]

# Leather, 14 cm wide: 1.4 mm pebbles whose creases break up along slow wrinkles.
edge = cells(96)
grain = np.clip(edge/.42, 0, 1); grain = grain*(2-grain)
# Creases run mostly one way and fade out, as where a cover is drawn over an edge.
slow = blur(rng.standard_normal((N, N)), 9); slow = np.fft.ifft2(np.fft.fft2(slow)*np.exp(-(np.fft.fftfreq(N)[:, None]*260)**2)).real
fold = np.exp(-(slow/slow.std()/.10)**2)*np.clip(noise(60)*.8-.5, 0, 1)
fold = blur(fold, 2.2)
broad = noise(46)
height = grain*1.9*(1+.2*noise(20))-fold*2.6+broad*1.1
save('leather_nor_gl', bend(slope(height), as_slope(hide_n, .7)))
tone = .80*(1+(hide-1)*.7)*(1+.018*broad)*(.80+.20*grain)*(1-.14*fold)
save('leather_col', tone[..., None]*np.array([1., .985, .965]))
save('leather_arm', arm(.72+.28*grain-.18*fold, .47+(hide_r-hide_r.mean())*.8-.06*grain+.07*fold+.035*noise(60)))

# Centre of the seats, 12 cm wide: diamonds quilted into cloth, with a thread that is laid from hole to hole.
weave_n = read(CLOTH/'T_denim_fabric_04_NormalDX.jpg', N)
weave_r = read(CLOTH/'T_denim_fabric_04_Roughness.jpg', N).mean(-1)
y, x = np.mgrid[:N, :N]/N
a, b = (x+y)*2, (x-y)*2
da, db = np.abs((a+.5) % 1-.5), np.abs((b+.5) % 1-.5)
near = np.minimum(da, db)
puff = 1-np.exp(-(near/.13)**1.25)
along = np.where(da < db, b, a)*14
line = np.clip((.019-near)/.008, 0, 1)
stitch = line*np.clip((.34-np.abs(along % 1-.5))/.08, 0, 1)
hole = np.clip((.03-near)/.012, 0, 1)*(1-stitch)
quilt = puff*34+stitch*5
save('quilt_nor_gl', bend(slope(quilt), as_slope(weave_n, .75)))
cloth = .62+.10*(weave_r-weave_r.mean())*4+.02*noise(50)
cloth = cloth*(.62+.38*puff)*(1-.45*hole)
thread = np.array([1., .47, .20])
col = cloth[..., None]*np.array([.93, .95, 1.])*.33
col = col*(1-stitch[..., None])+stitch[..., None]*thread*.92
save('quilt_col', col)
save('quilt_arm', arm(.5+.5*puff-.25*hole, .84+(weave_r-weave_r.mean())*.5-.3*stitch))

# Carpet, 10 cm wide: linen laid large, with a deep pile over it.
lin = as_slope(read(CLOTH/'T_rough_linen_NormalDX.jpg', N), 1.1)
pile = noise(1.7)*.9+noise(4.5)*1.8
save('carpet_nor_gl', bend(slope(pile), lin))
save('carpet_col', np.clip(.52+.13*noise(1.6)+.05*noise(5), .1, 1))
save('carpet_arm', arm(np.clip(.8+.1*pile/2, .4, 1), .93))

# Twill, 6.4 cm wide: sixteen tows, two over and two under.
n = 512
y, x = np.mgrid[:n, :n]*16/n
warp = ((np.floor(x)-np.floor(y)) % 4) < 2
u = np.where(warp, x, y) % 1-.5
fibre = np.where(warp, np.tile(rng.standard_normal((1, n)), (n, 1)), np.tile(rng.standard_normal((n, 1)), (1, n)))
fibre = blur(fibre, .7)
tilt = np.sin(u*np.pi)*.24+fibre*.05
sx, sy = np.where(warp, tilt, 0), np.where(warp, 0, tilt)
save('carbon_nor_gl', bend((sx, sy)))
gap = np.clip((.5-np.abs(u))/.08, 0, 1)
save('carbon_col', (np.where(warp, .50, .27)*(1+fibre*.12))*(.35+.65*gap))
save('carbon_arm', arm(.6+.4*gap, .30))

# One sheet for the small parts. Cells of 256: grille, mat, blade, metal / belt, buckle, thread, light / rubber, switches (two wide), pad.
C = 256
col = np.full((N, N, 3), .05); nor_h = np.zeros((N, N)); ao = np.ones((N, N)); rough = np.full((N, N), .5); metal = np.zeros((N, N)); glow = np.zeros((N, N, 3))
yy, xx = np.mgrid[:C, :C]+.5


def put(i, j, c, h, r, m=0., o=1., g=0., wide=1):
    s = np.s_[j*C:(j+1)*C, i*C:(i+wide)*C]
    col[s] = c if np.ndim(c) != 2 else c[..., None]
    nor_h[s] = h; rough[s] = r; metal[s] = m; ao[s] = o; glow[s] = g


hx = 16.; hy = hx*np.sqrt(3)
def dots(ox, oy):
    return np.hypot((xx-ox+hx/2) % hx-hx/2, (yy-oy+hy/2) % hy-hy/2)
d = np.minimum(dots(0, 0), dots(hx/2, hy/2))
solid = np.clip((d-4.6)/1.4, 0, 1)
put(0, 0, .02+.30*solid, solid*5, .36, solid, .3+.7*solid)
rib = np.clip(1.6*np.abs(np.sin(xx/C*np.pi*16))-.3, 0, 1)
put(1, 0, .045+.02*rib, rib*4, .78, 0, .5+.5*rib)
put(2, 0, .035, 0, .42, 0)
brush = blur(rng.standard_normal((C, C)), .4)
brush = np.fft.irfft(np.fft.rfft(brush, axis=1)*np.exp(-np.arange(C//2+1)*.5), C, axis=1); brush /= brush.std()
put(3, 0, .62+.03*brush, brush*.25, .30+.03*brush, 1.)
web = np.abs(np.sin((xx+np.abs((yy % 32)-16))/C*np.pi*24))
put(0, 1, web[..., None]*np.array([.16, .035, .015])+np.array([.20, .03, .012]), web*2, .70, 0, .6+.4*web)
put(1, 1, np.array([.72, .06, .03]), 0, .30)
im = Image.new('L', (C, C), 0); dr = ImageDraw.Draw(im)
dr.rounded_rectangle((26, 60, 230, 196), 22, outline=255, width=9)
im = np.asarray(im.filter(ImageFilter.GaussianBlur(1.5)))/255.
nor_h[C:2*C, C:2*C] = -im*5
strand = np.sin((xx+yy)/C*np.pi*10)
put(2, 1, (.80+.12*strand)[..., None]*np.array([1., .90, .70]), strand*3, .55)
put(3, 1, .05, 0, .4, 0, 1, np.array([1., .36, .10]))
stud = np.clip((26-np.hypot(xx % 64-32, yy % 64-32))/4, 0, 1)
put(0, 2, .05+.03*stud, stud*7, .7, 0, .55+.45*stud)
FONT = None
for f in ('/System/Library/Fonts/Supplemental/DIN Condensed Bold.ttf', '/System/Library/Fonts/Helvetica.ttc'):
    if Path(f).exists():
        FONT = f; break
font = lambda s: ImageFont.truetype(FONT, s)
im = Image.new('L', (2*C, C), 0); dr = ImageDraw.Draw(im); lamp = Image.new('RGB', (2*C, C)); dl = ImageDraw.Draw(lamp)
for k, word in enumerate(('AC', 'FAN', 'LAMP', 'LOCK', 'HAZ', 'MIST', 'SPORT', 'START')):
    l, t = (k % 4)*128+8, (k//4)*128+8
    dr.rounded_rectangle((l, t, l+112, t+112), 14, fill=255)
    hue = (255, 70, 40) if word in ('HAZ', 'START') else (255, 190, 120)
    dl.text((l+56, t+50), word, font=font(40), fill=hue, anchor='mm')
    dl.rectangle((l+34, t+86, l+78, t+91), fill=hue if word in ('AC', 'LAMP', 'START') else (50, 32, 20))
key = np.asarray(im.filter(ImageFilter.GaussianBlur(2)))/255.
lamp = np.asarray(lamp)/255.
put(1, 2, .03+.03*key[..., None]+lamp*.5, key*8, .45, 0, .5+.5*key, lamp, 2)
put(3, 2, .035, noise(1.5, C)*.8, .62)
save('kit_col', col); save('kit_nor_gl', bend(slope(nor_h)))
save('kit_arm', arm(ao, rough, metal)); save('kit_glow', glow)

# Instruments, on the outline of the hood. The lower left of the hood itself is laid on the black corner at the upper left.
W, H = 2048, 512
im = Image.new('RGB', (W, H)); dr = ImageDraw.Draw(im)
ice, amber, red, dim = (190, 236, 255), (255, 150, 50), (255, 48, 28), (46, 78, 92)
dr.line([(330, 44), (1690, 44), (1712, 58), (1958, 448), (1944, 478), (104, 478), (90, 448), (310, 58), (330, 44)], fill=(60, 130, 160), width=6)
cx, cy, r = 1024, 330, 250
for k in range(0, 101):
    t = np.pi*(1+k/100); big = k % 10 == 0
    c, s = np.cos(t), np.sin(t)
    q = k/100
    dr.line([(cx+c*r*1.32, cy+s*r), (cx+c*(r-(34 if big else 16))*1.32, cy+s*(r-(34 if big else 16)))], fill=red if q > .83 else ice if q <= .24 or big else dim, width=8 if big else 4)
    if big and 0 < k < 100:
        dr.text((cx+c*(r-66)*1.32, cy+s*(r-66)), str(k//10), font=font(46), fill=red if q > .83 else ice, anchor='mm')
dr.text((cx, 300), '0', font=font(210), fill=(245, 252, 255), anchor='mm')
dr.text((cx, 410), 'KM/H', font=font(48), fill=ice, anchor='mm')
dr.text((cx-250, 420), 'x1000', font=font(38), fill=(120, 170, 190), anchor='mm')
dr.rounded_rectangle((cx+205, 366, cx+285, 452), 12, outline=amber, width=5); dr.text((cx+245, 410), 'P', font=font(70), fill=amber, anchor='mm')


def bar(x, y, w, name, val, share, hue=ice, cells=14):
    dr.text((x, y), name, font=font(42), fill=(130, 180, 200), anchor='lm'); dr.text((x+w, y), val, font=font(42), fill=ice, anchor='rm')
    for k in range(cells):
        l = x+w*k/cells
        dr.rectangle((l, y+30, l+w/cells-6, y+50), fill=(hue if k < share*cells else dim))


bar(330, 170, 300, 'FUEL', '58 L', .78); bar(270, 270, 360, 'OIL', '92', .55); bar(210, 370, 420, 'WATER', '88', .52)
bar(1420, 170, 300, 'BATT', '13.8', .72); bar(1420, 270, 360, 'BOOST', '0.0', .07, amber); bar(1420, 370, 420, 'RANGE', '412 KM', .66)
dr.text((360, 100), '10:42', font=font(52), fill=ice, anchor='lm'); dr.text((1690, 100), '29 C', font=font(52), fill=ice, anchor='rm')
a = np.asarray(im)/255.
soft = np.asarray(im.filter(ImageFilter.GaussianBlur(14)))/255.
a = np.clip(a+soft*.35+np.array([.004, .010, .014]), 0, 1); a[:150, :160] = .004
Image.fromarray(np.rint(a*255).astype('u1')).save(OUT/'dash_glow.jpg', quality=90, subsampling=0, optimize=True)
