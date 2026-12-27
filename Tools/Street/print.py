"""Paint the bills, notices and stickers of the promenade: every name on them is made up. Usage: blender -b --factory-startup -P print.py -- out.jpg
The letters are set by letters.swift, which runs in between (macOS)."""
import sys, math, json, subprocess, pathlib, numpy as np, OpenImageIO as oiio
OUT = sys.argv[sys.argv.index('--')+1]; SET = []
A = oiio.ImageBufAlgo; K = 2; S = 1024*K; rng = np.random.default_rng(7)
buf = oiio.ImageBuf(oiio.ImageSpec(S, S, 3, oiio.FLOAT)); A.fill(buf, (.8, .78, .7))
FUT, IMP, ROC, BRU = 'Futura-Medium', 'Impact', 'Rockwell-Bold', 'BrushScriptMT'
c = lambda h: tuple(int(h[i:i+2], 16)/255 for i in (0, 2, 4))
def box(x, y, w, h, col): A.fill(buf, col, roi=oiio.ROI(int(x*K), int((x+w)*K), int(y*K), int((y+h)*K), 0, 1, 0, 3))
def text(x, y, t, size, col, font=FUT, wide=0, left=0): SET.append([x*K, y*K, t, size*K, list(col), font, (wide or 0)*K, left])
def disc(x, y, r, col, sx=1., half=0):
    X, Y = np.meshgrid(np.arange(int((x-r*sx)*K), int((x+r*sx)*K)+1), np.arange(int((y-r)*K), int((y+r)*K)+1)); 
    m = (((X/K-x)/sx)**2+(Y/K-y)**2) < r*r
    if half: m &= (Y/K < y)
    P[Y[m], X[m]] = col
def lines(x, y, w, n, col, step=9, h=2.4):
    for i in range(n): box(x-w/2, y+i*step, w*(1 if i < n-1 else .6), h, col)
def poly(pts, col):
    p = np.array(pts); X, Y = np.meshgrid(np.arange(int(p[:,0].min()*K), int(p[:,0].max()*K)+1), np.arange(int(p[:,1].min()*K), int(p[:,1].max()*K)+1)); m = np.zeros(X.shape, bool)
    for i in range(len(p)):
        a, b = p[i], p[i-1]
        with np.errstate(divide='ignore', invalid='ignore'): m ^= ((a[1] > Y/K) != (b[1] > Y/K)) & (X/K < (b[0]-a[0])*(Y/K-a[1])/(b[1]-a[1])+a[0])
    P[Y[m], X[m]] = col
P = None
def draw(fn):
    """shapes first through numpy, then the letters"""
    global P, buf
    P = np.asarray(buf.get_pixels(oiio.FLOAT)).copy(); fn(); buf.set_pixels(oiio.ROI(0, S, 0, S), P)
W, H = 256, 384
def cell(i): return (i % 4)*W, (i//4)*H
# 0 sunset concert
x, y = cell(0)
for k in range(48): box(x, y+k*8, W, 8, tuple(np.array(c('f7b267'))*(1-k/48)+np.array(c('d1495b'))*(k/48)))
draw(lambda: (disc(x+128, y+150, 74, c('fff1c9')), [P.__setitem__((slice(int((y+150+j*13)*K), int((y+154+j*14)*K)), slice(int((x+40)*K), int((x+216)*K))), np.array(c('ef7c62'))) for j in range(5)], poly([(x, y+252), (x+256, y+222), (x+256, y+384), (x, y+384)], c('2b2d5b'))))
text(x+128, y+36, 'SALT & STARLIGHT', 27, c('2b2d5b'), IMP, 230); text(x+128, y+292, 'THE LOW TIDES', 38, c('ffe3a3'), IMP, 226); text(x+128, y+328, 'BANDSTAND  FRI 8 PM', 17, c('ffffff'), FUT, 220); text(x+128, y+356, 'FREE ON THE SAND', 15, c('f7b267'), FUT, 200)
# 1 surf lessons
x, y = cell(1); box(x, y, W, H, c('e9f3ec')); box(x, y, W, 84, c('1f7a8c'))
draw(lambda: [disc(x+70+k*58, y+186, 74, c(q), .30) for k, q in enumerate(('ff7f51', 'ffd166', '2ec4b6'))] + [P.__setitem__((slice(int((y+116)*K), int((y+256)*K)), slice(int((x+69+k*58)*K), int((x+71.5+k*58)*K))), np.array(c('ffffff'))) for k in range(3)])
text(x+128, y+32, 'LEARN TO SURF', 34, c('ffffff'), IMP, 232); text(x+128, y+64, 'mornings from seven', 19, c('ffd166'), BRU); text(x+128, y+296, 'WAX & WANE', 32, c('1f7a8c'), IMP); text(x+128, y+326, 'BOARD SCHOOL', 18, c('1f7a8c'), FUT); lines(x+128, y+350, 150, 2, c('7f9ea3'))
# 2 jazz night
x, y = cell(2); box(x, y, W, H, c('1c1f3a')); 
for k in range(6): box(x+18+k*38, y+206-k*20, 24, 60+k*20, c(('ef476f', 'ffd166', '06d6a0', '4cc9f0', 'f78c6b', 'f1faee')[k]))
text(x+128, y+44, 'NIGHT KEYS', 44, c('f1faee'), IMP, 226); text(x+128, y+78, 'piano & brass', 24, c('ffd166'), BRU); text(x+128, y+300, 'CLUB MIRADOR', 27, c('f1faee'), FUT, 226); text(x+128, y+332, 'THU  SAT  10 TILL LATE', 15, c('4cc9f0'), FUT, 220); box(x+20, y+354, 216, 3, c('ef476f'))
# 3 lost parrot
x, y = cell(3); box(x, y, W, H, c('f4efdc')); text(x+128, y+40, 'LOST PARROT', 37, c('b3261e'), IMP, 232)
box(x+38, y+70, 180, 160, c('cfd8c4'))
draw(lambda: (disc(x+128, y+140, 34, c('3b8f4c'), .8), disc(x+128, y+178, 44, c('2f7a40'), .7), disc(x+140, y+130, 7, c('ffffff')), disc(x+141, y+130, 3, c('111111')), poly([(x+152, y+132), (x+176, y+146), (x+150, y+154)], c('e6a23c')), poly([(x+108, y+205), (x+92, y+228), (x+126, y+222)], c('c8472f'))))
text(x+128, y+254, 'ANSWERS TO "CAPTAIN"', 17, c('222222'), FUT, 226); lines(x+128, y+276, 196, 4, c('777777'), 11); text(x+128, y+346, 'REWARD', 30, c('b3261e'), IMP)
# 4 swap meet
x, y = cell(4); box(x, y, W, H, c('ffd23f')); box(x+12, y+12, 232, 360, c('ffdf6b'))
draw(lambda: [poly([(x+128+20*math.cos(a), y+170+20*math.sin(a)), (x+128+98*math.cos(a+.13), y+170+98*math.sin(a+.13)), (x+128+98*math.cos(a-.13), y+170+98*math.sin(a-.13))], c('ee4266')) for a in np.arange(0, 6.28, .5236)] + [disc(x+128, y+170, 52, c('0e6ba8'))])
text(x+128, y+44, 'SUNDAY', 44, c('0e6ba8'), IMP); text(x+128, y+162, 'SWAP', 30, c('ffffff'), IMP); text(x+128, y+190, 'MEET', 30, c('ffffff'), IMP); text(x+128, y+300, 'RECORDS  LAMPS  SHIRTS', 17, c('0e6ba8'), FUT, 216); text(x+128, y+334, 'LOT 9  FROM 8 AM', 22, c('ee4266'), IMP, 216)
# 5 menu
x, y = cell(5); box(x, y, W, H, c('17352f')); box(x+10, y+10, 236, 364, c('fbf6e6')); box(x+16, y+16, 224, 352, c('17352f')); box(x+18, y+18, 220, 348, c('fbf6e6'))
text(x+128, y+50, 'Today', 42, c('c8553d'), BRU); 
for k, (a, b) in enumerate((('CONCH FRITTERS', '4.50'), ('GRILLED SNAPPER', '8.75'), ('BLACK BEAN BOWL', '3.95'), ('MANGO SALAD', '4.25'), ('KEY LIME PIE', '2.75'), ('ICED COFFEE', '1.25'))):
    text(x+34, y+99+k*38, a, 13, c('17352f'), left=1); text(x+190, y+99+k*38, b, 13, c('c8553d'), left=1); box(x+34, y+112+k*38, 188, 1, c('b9c4b1'))
text(x+128, y+344, 'SERVED TILL TEN', 13, c('17352f'), FUT)
# 6 boxing
x, y = cell(6); box(x, y, W, H, c('f2e8cf')); box(x, y+118, W, 120, c('bc4749')); text(x+128, y+36, 'HARBOR HALL', 28, c('222222'), ROC, 226); text(x+128, y+78, '12 ROUNDS', 38, c('bc4749'), IMP); text(x+128, y+150, 'KID CORAL', 40, c('f2e8cf'), IMP, 226); text(x+128, y+178, 'vs', 20, c('ffe3a3'), BRU); text(x+128, y+210, 'BIG AL VENTO', 40, c('f2e8cf'), IMP, 226); text(x+128, y+276, 'SAT 14 NOV', 34, c('222222'), IMP); lines(x+128, y+308, 180, 3, c('6b6b6b'), 12); text(x+128, y+358, 'RINGSIDE 12', 18, c('bc4749'), FUT)
# 7 rooms
x, y = cell(7); box(x, y, W, H, c('9ad1d4')); box(x, y+250, W, 134, c('f7ede2'))
draw(lambda: ([P.__setitem__((slice(int((y+100+r*40)*K), int((y+124+r*40)*K)), slice(int((x+66+q*34)*K), int((x+88+q*34)*K))), np.array(c('fff3b0'))) for r in range(3) for q in range(4)]))
text(x+128, y+40, 'ROOMS', 52, c('f25f5c'), IMP); text(x+128, y+76, 'with a breeze', 25, c('ffffff'), BRU); text(x+128, y+286, 'CASA MIMOSA', 30, c('f25f5c'), IMP, 226); text(x+128, y+318, 'WEEKLY  POOL  ICE', 17, c('247ba0'), FUT); lines(x+128, y+342, 170, 2, c('9bb3b8'))
# stickers
ST = [('OPEN', 'ffffff', '1b998b', IMP), ('PUSH', '222222', 'f4f1de', FUT), ('NO DUMPING', 'ffffff', 'c1121f', IMP), ('CALL AHEAD', '222222', 'ffd23f', FUT), ('LOW TIDES', 'ffe3a3', '2b2d5b', IMP), ('WAX & WANE', 'ffffff', '1f7a8c', IMP), ('ICE', '0e6ba8', 'eaf6ff', IMP), ('24', 'ffffff', 'ee4266', IMP),
      ('MIRADOR', 'ffd166', '1c1f3a', FUT), ('NO SMOKING', 'c1121f', 'ffffff', FUT), ('PULL', '222222', 'f4f1de', FUT), ('CLOSED MON', 'ffffff', '6d597a', FUT), ('RADIO 91', 'ffffff', 'f3722c', IMP), ('KEEP CLEAR', '222222', 'f9c74f', IMP), ('CASA', 'ffffff', 'f25f5c', BRU), ('INSPECTED', 'ffffff', '4a5759', FUT)]
for i, (t, a, b, f) in enumerate(ST):
    x, y = (i % 8)*128, 768+(i//8)*128; box(x, y, 128, 128, c(a)); box(x+6, y+6, 116, 116, c(b))
    w = t.split(' ', 1)
    for k, q in enumerate(w): text(x+64, y+64+(k-(len(w)-1)/2)*38, q, 44, c(a), f, 100)
    if i in (2, 13): box(x+16, y+104, 96, 5, c(a))
here = pathlib.Path(__file__).parent; mid = OUT + '.mid.png'
buf.set_write_format(oiio.UINT8); buf.write(mid); pathlib.Path(mid + '.json').write_text(json.dumps(SET))
subprocess.run(['/usr/bin/swift', str(here/'letters.swift'), mid], check=True); buf = oiio.ImageBuf(mid)
buf = A.channels(buf, (0, 1, 2)) if buf.nchannels > 3 else buf
# sun, folds and salt: paper that has been out for a season
a = np.asarray(buf.get_pixels(oiio.FLOAT)).reshape(S, S, 3).copy()
def soft(n, seed):
    r = np.random.default_rng(seed).random((n, n)).astype('f'); b = oiio.ImageBuf(oiio.ImageSpec(n, n, 1, oiio.FLOAT)); b.set_pixels(oiio.ROI(0, n, 0, n), r[:, :, None].copy())
    return np.asarray(A.resize(b, filtername='mitchell', roi=oiio.ROI(0, S, 0, S)).get_pixels(oiio.FLOAT)).reshape(S, S, 1)
g = a.mean(2, keepdims=True); fade = .16+.14*soft(9, 1); a = a*(1-fade)+(g*.55+.42)*fade
a *= .90+.12*soft(40, 2); a *= .95+.08*soft(400, 3); a = np.clip(a, 0, 1)*.93+.02
for u in range(4):
    for v in range(2):
        X0, Y0 = u*W*K, v*H*K
        for p in (H*K//2,): a[Y0+p-1:Y0+p+2, X0:X0+W*K] *= .86; a[Y0+p+2:Y0+p+4, X0:X0+W*K] = np.minimum(1, a[Y0+p+2:Y0+p+4, X0:X0+W*K]*1.08)
        a[Y0:Y0+H*K, X0+W*K//2-1:X0+W*K//2+1] *= .91
b = oiio.ImageBuf(oiio.ImageSpec(S, S, 3, oiio.FLOAT)); b.set_pixels(oiio.ROI(0, S, 0, S), a.astype('f')); b = A.resize(b, roi=oiio.ROI(0, 1024, 0, 1024))
b.set_write_format(oiio.UINT8); b.specmod().attribute('Compression', 'jpeg:91'); b.write(OUT); print('PRINT ok', b.geterror()); [pathlib.Path(p).unlink() for p in (mid, mid+'.json')]
