"""Paint the price cards of the pier shop: names, figures, the faces of the ammunition cartons and two notices. Everything on it is our own.
Usage: python3 tags.py path/to/repository path/to/fonts      or: tags.py path/to/repository --check      (Pillow)
The fonts are Noto Sans SC, Inter and Barlow Condensed, all under the SIL Open Font License 1.1; they are not in the repository, docs/pier-armory.zh.md says which files.
The names are read from the source, so a gun that is renamed there gets its new name by running this again; --check only says whether the picture has the names of today.
There is no price here. The game puts the figures side by side from PalmArmory::Stock when it builds the shop."""
import hashlib, pathlib, re, sys
from PIL import Image, ImageDraw, ImageFont, PngImagePlugin
ROOT = pathlib.Path(sys.argv[1]); SRC = ROOT/'Source/GulfPrototype'; OUT = ROOT/'Resources/PalmDetail/ArmoryTags.png'
read = lambda n: (SRC/n).read_text(encoding='utf-8')


def names():
    """One pair for each row of PalmArmory::Stock, in its order."""
    arms, man, stock = read('PalmPierArms.cpp'), read('GulfCharacter.cpp'), read('PalmArmoryStock.h')
    word = lambda s: re.findall(r'TEXT\("([^"]*)"\)', s)
    zh, en = (word(re.search(r'TCHAR\* '+k+r'\[\] = \{(.*?)\};', arms, re.S).group(1)) for k in ('ZH', 'EN'))
    title = re.search(r'FPalmArmory::Title\(int32 Row\)\s*\{(.*?)\n\}', man, re.S).group(1)
    pair = lambda line: tuple(word(line))
    lines = [l for l in title.splitlines() if 'Chinese() ?' in l]; blade = next(l for l in lines if '::Blade' in l); bean = next(l for l in lines if '::Bean' in l); grenade = next(l for l in lines if '::Grenade' in l); vest = next(l for l in lines if '::' in l and 'Row' not in l)
    classics = int(re.search(r'constexpr int Classics = (\d+);', stock).group(1)); guns = list(zip(zh, en, strict=True))
    rows = guns[:classics]+[pair(grenade), pair(vest), pair(bean)]+guns[classics:]+[pair(blade)]
    many = len(re.findall(r'\{[^{}]*\}', re.search(r'FItem Stock\[Rows\] = \{(.*?)\n    \};', stock, re.S).group(1)))
    assert len(rows) == many == 15 and all(len(r) == 2 for r in rows), (len(rows), many)
    return rows


ROWS = names(); mark = hashlib.sha256(repr(ROWS).encode()).hexdigest()[:16]
if '--check' in sys.argv:
    has = Image.open(OUT).info.get('names', '-'); print('names of the source', mark, 'of the picture', has, 'same' if has == mark else 'PAINT THEM AGAIN'); sys.exit(has != mark)
K = 2; img = Image.new('RGB', (1024*K, 1024*K), (243, 236, 220)); D = ImageDraw.Draw(img)
FONTS = pathlib.Path(sys.argv[2]); FT = {'zh': ('NotoSansSC-VariableFont_wght.ttf', 500), 'en': ('Inter-VariableFont_opsz,wght.ttf', 780), 'num': ('BarlowCondensed-SemiBold.ttf', 0)}
def face(font, px):
    """One of the open fonts (SIL OFL 1.1), as heavy as the table says."""
    p, w = FT[font]; f = ImageFont.truetype(str(FONTS/p), int(px))
    if w: f.set_variation_by_axes([a['default'] if a['minimum'] > w or a['maximum'] < w or a['maximum'] < 100 else w for a in f.get_variation_axes()])
    return f
rgb = lambda h: tuple(int(h[i:i+2], 16) for i in (0, 2, 4))
def text(x, y, t, size, ink, font, at='mm', wide=0):
    f = face(font, size*K)
    if wide and f.getlength(t) > wide*K: f = face(font, size*K*wide*K/f.getlength(t))
    D.text((x*K, y*K), t, fill=rgb(ink), font=f, anchor=at)
def box(x, y, w, h, ink): D.rectangle((x*K, y*K, (x+w)*K-1, (y+h)*K-1), fill=rgb(ink))
# The names, 512 by 96: two columns of eight. The last cell is bare paper.
for i, (zh, en) in enumerate(ROWS):
    x, y = i % 2*512, i//2*96; text(x+14, y+34, zh, 62, '20262b', 'zh', 'lm', 484); text(x+15, y+79, en, 20, '6a5b4c', 'en', 'lm', 480); box(x+14, y+92, 484, 2.4, 'c4452f')
# Figures, 64 by 80, then the word before the price of a refill, 256 by 80.
for i, c in enumerate('0123456789$/'): text(i*64+32, 768+66, c, 84, '8e2416' if c != '/' else '6a5b4c', 'num', 'ms')
text(768+6, 768+27, '补弹', 40, '20262b', 'zh', 'lm'); text(768+100, 768+29, 'AMMO', 32, '6a5b4c', 'en', 'lm', 150)
# Four faces of cartons, 256 by 88.
for i, (back, ink, zh, en) in enumerate((('24424a', 'f0dfb4', '手枪弹', 'PISTOL ROUNDS'), ('5a5f3a', 'f3ecdc', '步枪弹', 'RIFLE ROUNDS'), ('9c3b2b', 'f7e6c2', '霰弹', 'SHOTGUN SHELLS'), ('d9cdb4', '3a2c20', '擦枪工具', 'CLEANING KIT'))):
    x, y = i*256, 848; box(x, y, 256, 88, back); box(x, y+8, 256, 3, ink); box(x, y+77, 256, 3, ink); text(x+128, y+34, zh, 34, ink, 'zh', wide=220); text(x+128, y+63, en, 16, ink, 'en', wide=220)
# Two notices, 512 by 88.
for i, (back, zh, en) in enumerate((('9c3b2b', '枪口朝下  枪膛清空', 'MUZZLE DOWN, CHAMBER EMPTY'), ('24424a', '试枪请先戴耳罩', 'EARS ON BEFORE YOU SHOOT'))):
    x, y = i*512, 936; box(x, y, 512, 88, back); box(x+6, y+6, 500, 2, 'f0dfb4'); box(x+6, y+80, 500, 2, 'f0dfb4'); text(x+256, y+33, zh, 38, 'f7f0df', 'zh', wide=470); text(x+256, y+64, en, 20, 'f0dfb4', 'en', wide=470)
note = PngImagePlugin.PngInfo(); note.add_text('names', mark); OUT.parent.mkdir(parents=True, exist_ok=True)
img.resize((1024, 1024), Image.LANCZOS).quantize(128, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).convert('RGB').save(OUT, pnginfo=note, optimize=True); print(OUT, OUT.stat().st_size, mark)
for r in ROWS: print(*r)
