"""Six widths of striped canvas as they come off an old shop canopy: folds, sewn edges, sun, the tide marks above the hem. Grey, for the paint of the stripe is laid over it.
Down the picture: the slope to .86, over the front bar to .89, then what hangs. Usage: blender -b --factory-startup -P canopy.py -- folder"""
import sys, os, numpy as np, OpenImageIO as oiio
W, H, N = 2048, 1024, 6; WIDE, TALL = 60., 188.                    # centimetres of one width, and of all that is down the picture
out = sys.argv[sys.argv.index('--')+1]; r = np.random.default_rng(29)
y, x = np.mgrid[0:H, 0:W]; panel = np.minimum((x+.5)*N//W, N-1).astype(int); u = ((x+.5)*N/W)-panel; v = (y+.5)/H
cx, cy = u*WIDE, v*TALL                                              # in centimetres
def smooth(a, b, t): t = np.clip((t-a)/(b-a), 0, 1); return t*t*(3-2*t)
def spots(sx, sy, seed):                                             # soft spots; each width has its own, and its edges are cut
    g = np.random.default_rng(seed); nx, ny = int(np.ceil(WIDE/sx))+3, int(np.ceil(TALL/sy))+3; f = g.random((N, ny, nx))
    a, b = cx/sx, cy/sy; i, j = a.astype(int), b.astype(int); s, t = smooth(0, 1, a-i), smooth(0, 1, b-j)
    return (f[panel, j, i]*(1-s)+f[panel, j, i+1]*s)*(1-t)+(f[panel, j+1, i]*(1-s)+f[panel, j+1, i+1]*s)*t
def cloud(sx, sy, seed, n=3): return sum(spots(sx/2**k, sy/2**k, seed+k*7)/2**k for k in range(n))/sum(.5**k for k in range(n))
hang = smooth(.885, .90, v); slope = 1-hang
# Folds, in millimetres: long ones that run down, soft and never straight, sharper where the cloth is held at its head and over the bar.
h = np.zeros((H, W)); fold = np.zeros((H, W))
for k, (w, a) in enumerate(((25., 8.2), (15., 5.0), (8.5, 1.8), (4.2, .4))):
    bend = (cloud(40, 46, 100+k)-.5)*w*1.15; ph = r.random(N)[panel]*w
    ridge = np.abs(np.sin(np.pi*(cx+bend+ph)/w)); gate = smooth(.34, .74, cloud(26, 60, 140+k))
    held = .34+.66*np.maximum(1-smooth(4, 46, cy), smooth(100, 156, cy)*slope)+.5*hang
    fold += a*(1-ridge)**1.6*gate*held
h += fold+1.5*(cloud(34, 24, 180)-.5)
drag = np.sin((cy*.55+cx*.42*np.where(panel % 2, 1, -1)+cloud(30, 30, 190)*9)*.62)              # it is pulled askew towards the corners
h += .7*drag*smooth(118, 158, cy)*slope*smooth(.45, .7, cloud(30, 40, 191))
# The seam: one width lies on the next, two rows of stitches, and the cloth puckers along them.
edge = np.minimum(cx, WIDE-cx); left = cx < WIDE*.5
lap = np.where(left, 1-smooth(1.55, 1.8, cx), 0.); h += 1.0*lap
puck = np.sin(2*np.pi*(cy/3.1+cloud(9, 12, 200)*1.3)); h += .55*puck*np.exp(-((edge-1.6)/2.1)**2)
bind = smooth(.952, .957, v); h += 1.1*bind                                                     # the tape round the hem
h += .10*(np.random.default_rng(5).random((H, W))-.5)
px, py = WIDE*10*N/W, TALL*10/H
du, dv = (np.roll(h, -1, 1)-np.roll(h, 1, 1))/(2*px), (np.roll(h, -1, 0)-np.roll(h, 1, 0))/(2*py)
cut = (edge < WIDE*N/W*1.2); du[cut] = 0; dv[0] = dv[-1] = 0
G = 1.6; n = np.dstack((-du*G, -dv*G, np.ones_like(h))); n /= np.linalg.norm(n, axis=2, keepdims=True)
# What one sees of it without a sun: valleys keep the light out, and what leans down is darker than what leans up.
def blur(a, s):
    k = np.exp(-.5*(np.arange(-3*s, 3*s+1)/s)**2); k /= k.sum(); a = np.apply_along_axis(lambda q: np.convolve(np.pad(q, 3*s, 'edge'), k, 'valid'), 0, a); return np.apply_along_axis(lambda q: np.convolve(np.pad(q, 3*s, 'edge'), k, 'valid'), 1, a)
deep = np.clip(blur(h, 26)-h, -3, 3.4); g = .965-.060*np.clip(deep, 0, 3.4)+.010*np.clip(-deep, 0, 2)-.50*np.clip(dv, 0, .3)-.46*np.clip(np.abs(du)-.02, 0, .32)
g *= .99+.012*(cloud(1.1, 9., 210, 2)-.5)+.012*(cloud(9., 1.1, 211, 2)-.5)                       # thicker threads
# Sun: the top has faded, patch by patch; under the bar it has kept its colour.
g *= 1-.075*smooth(20, 158, cy)*(.6+.8*cloud(24, 40, 220)); g *= 1-.05*(cloud(38, 52, 222)-.5)*2; g *= 1-.07*smooth(.855, .87, v)*(1-smooth(.89, .91, v))
c = np.dstack((g, g, g))
def soak(much, tint):
    for k in range(3): c[..., k] *= 1-np.clip(much, 0, 1)*tint[k]
OLD, RUST, DUST = (.13, .19, .33), (.10, .30, .52), (.30, .33, .40)
soak(.42*smooth(150, 40, cy)*smooth(.35, .8, cloud(30, 44, 230)), (.02, .05, .13))               # white cloth goes yellow
for k in range(4):                                                                               # tide marks: where water stood in the hem, dark along the rim
    line = 158-(5+7*k)*(.45+1.1*cloud(17, 400, 240+k)); d = cy-line; there = smooth(.42, .6, cloud(22, 500, 260+k))*slope
    soak(there*(.55*np.exp(-(d/.55)**2)+.30*smooth(0, 3, d)*(1-smooth(4, 26, d))), OLD)
soak(.62*np.exp(-((cy-160.5)/2.2)**2)*(.5+cloud(8, 20, 270)*.8), DUST)                          # and dust in the crease before the bar
soak(.50*(1-smooth(0, 5.5, cy))*(.45+cloud(10, 12, 280)), DUST)
for p in range(N):                                                                               # screws of the rail have run; not on every width
    for _ in range(int(r.integers(1, 4))):
        a, l, w, m = r.uniform(5, WIDE-5), r.uniform(9, 34), r.uniform(.25, .8), r.uniform(.25, .7)
        soak((panel == p)*m*np.exp(-((cx-a-np.sin(cy*.21+a)*.5)/w)**2)*(1-smooth(0, l, cy))*slope, RUST)
    for _ in range(int(r.integers(1, 4))):                                                       # drops that dried
        a, b, q, m = r.uniform(4, WIDE-4), r.uniform(30, 150), r.uniform(1.2, 4.2), r.uniform(.2, .5); d = np.hypot(cx-a, (cy-b)*.8)/q+(cloud(3, 3, 300+p)-.5)*.5
        soak((panel == p)*m*(np.exp(-((d-1)/.13)**2)+.25*(d < 1)), OLD)
soak(hang*smooth(.925, .952, v)*(.30+.55*cloud(7, 9, 330)), OLD); soak(.16*bind, DUST)
# The edge of the upper width throws a line of shade, and the thread is darker than the cloth.
soak(np.where(left, np.exp(-((cx-1.85)/.16)**2), 0)*.62+(edge < .14)*.45, (.55, .56, .58))
for at in (.45, 1.25): soak(np.where(left, np.exp(-((cx-at)/.10)**2), 0)*(np.mod(cy, .9) < .58)*.40, (.5, .5, .5))
soak(np.exp(-((v-.9515)/.0012)**2)*.5, (.5, .5, .5))
def save(name, a, q):
    b = oiio.ImageBuf(oiio.ImageSpec(W, H, 3, oiio.UINT8)); b.set_pixels(oiio.ROI(0, W, 0, H), np.ascontiguousarray(a.astype('f')))
    b.specmod().attribute('Compression', 'jpeg:%d' % q); b.specmod().attribute('jpeg:subsampling', '4:4:4'); b.write(os.path.join(out, name))
c = np.clip(c, 0, 1); save('Canopy_col.jpg', np.where(c <= .0031308, c*12.92, 1.055*c**(1/2.4)-.055), 90); save('Canopy_nor.jpg', n*.5+.5, 91)
print('CANOPY linear mean %.3f p1 %.3f p99 %.3f; slope du %.3f dv %.3f max %.2f' % (c.mean(), np.percentile(c, 1), np.percentile(c, 99), np.abs(du*G).mean(), np.abs(dv*G).mean(), np.abs(du*G).max()))
