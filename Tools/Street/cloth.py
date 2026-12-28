"""Relief of canvas that has hung on its frame for years: folds that run down the slope, a little sag across them, seams and the weave. One metre, its ends meet.
Usage: blender -b --factory-startup -P cloth.py -- Cloth_nor.jpg (across the picture is down the awning)"""
import sys, numpy as np, OpenImageIO as oiio
S = 1024; u, v = np.meshgrid((np.arange(S)+.5)/S, (np.arange(S)+.5)/S); T = 2*np.pi; r = np.random.default_rng(11)
h = np.zeros((S, S))
for k, a in ((1, 2.6), (2, 2.4), (3, 2.0), (5, 1.15), (8, .55), (13, .22)):       # millimetres
    bend = sum(r.uniform(-.5, .5)*np.sin(T*(m*u+r.random())) for m in (1, 2, 3))/k**.5
    h += a*np.sin(T*(k*v+r.random())+bend*1.6)*(.65+.35*np.sin(T*(u+r.random())))
for m, a in ((2, .5), (5, .22)): h += a*np.sin(T*(m*u+r.random())+.8*np.sin(T*(v+r.random())))
for at in (.5,): h += 1.1*np.exp(-((v-at)/.006)**2)-.8*np.exp(-((v-at-.011)/.004)**2)      # a sewn seam between two widths
h += .035*(np.sin(T*u*170)*np.sign(np.sin(T*v*85))+np.sin(T*v*170)*np.sign(np.sin(T*u*85)))
mm = 1000/S
du = (np.roll(h, -1, 1)-np.roll(h, 1, 1))/(2*mm); dv = (np.roll(h, -1, 0)-np.roll(h, 1, 0))/(2*mm)
n = np.dstack((-du*4.1, -dv*4.1, np.ones_like(h))); n /= np.linalg.norm(n, axis=2, keepdims=True)
b = oiio.ImageBuf(oiio.ImageSpec(S, S, 3, oiio.UINT8)); b.set_pixels(oiio.ROI(0, S, 0, S), (n*.5+.5).astype('f'))
b.specmod().attribute('Compression', 'jpeg:92'); b.specmod().attribute('jpeg:subsampling', '4:4:4'); b.write(sys.argv[sys.argv.index('--')+1]); print('CLOTH', np.abs(dv*4.1).max().round(2), np.abs(dv*4.1).mean().round(3))
