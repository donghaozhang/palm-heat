#!/usr/bin/env python3
"""review.py   Measure recorded playtests: does he go through things, does the picture jump, is it as fast as before.

    review.py poses    NEW [OLD] [--touch touch.txt]     feet, steps, seams, seat, door leaf (body against shell only from --touch)
    review.py jumps    NEW [OLD]                         camera and root bone from frame to frame, the ten largest with their time in the film
    review.py pictures NEWGROUP OLDGROUP [--out DIR]     the same photograph of two builds; refuses when place, hour, weather or size differ
    review.py speed    NEW[,NEW2] [OLD[,OLD2]]           frame time, 1% low, hitches; one folder alone: its own on/off or A/B stretches
    review.py all      LIST [--root DIR]                 one of the above per line, one table; "=> item:verdict[=number]" checks a known answer

NEW and OLD are folders with game.log, run.json, results.json (its script beside it: NEW.txt), or for pictures also a folder of such folders.
Only reads. Standard library; pictures need Pillow and say so without it. Exit code: 0 all passed, 1 something failed, 2 something not measured.
What has no data is "未测" and never a pass. The limits are those of the scripts named beside them.
"""
import argparse, bisect, json, math, re, shlex, statistics as st, struct, sys
from pathlib import Path
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
OK, BAD, NONE, NOTE = '过', '不过', '未测', '只列数'
WORDS = re.compile(r'(\w+)=([^\s]+)')
STAMP = re.compile(r'\[[\d.]+-([\d.]+):\d+\]\[ *(\d+)\]')
RATE = 30.                                                       # the clips are written at 30 pictures a second


class Item:
    def __init__(self, name, value, verdict, limit='', source='', where='', unit=''):
        self.name, self.value, self.verdict, self.limit, self.source, self.where, self.unit = name, value, verdict, limit, source, where, unit

    def shown(self):
        return '-' if self.value is None else self.value if isinstance(self.value, str) else ('%.1f' % self.value) + self.unit


class Run:
    """One recorded playtest: the log's lines with a running frame number, the films in it, what it was started with."""
    def __init__(self, path):
        self.dir = Path(path)
        self.dir = self.dir.parent if self.dir.is_file() else self.dir
        self.name = '/'.join(self.dir.parts[-2:])
        self.why = None if (self.dir / 'game.log').is_file() else '没有 game.log'
        if not self.why and not (self.dir / 'results.json').is_file():
            self.why = '没有 results.json，还没录完'
        self.rows, self.films, self.flags, self.script = [], [], [], ''
        if self.why:
            return
        frame, last, film = 0, None, None
        for number, text in enumerate(open(self.dir / 'game.log', encoding='utf-8', errors='replace'), 1):
            m = STAMP.match(text)
            if m:
                f = int(m[2]); step = 0 if last is None else (f - last) % 1000
                if step < 900:                                   # another thread's line may come a little late
                    frame += step; last = f
            if (re.search(r'PALM_PLAYTEST .* late\b(?!=)', text) or 'PALM_PLAYTEST wrong' in text or 'Error:' in text or 'Fatal' in text):
                self.flags.append((number, clean(text)))
            if 'PALM_' not in text:
                continue
            self.rows.append((number, frame, text))
            got = re.search(r'PALM_PLAYTEST films (\S+)', text)
            if got:
                film = (got[1], frame, number)
            got = re.search(r'PALM_PLAYTEST script (.+?) steps=(\d+)', text)
            if got:
                self.script = Path(got[1]).name + ' ' + got[2]
            got = re.search(r'PALM_CLIPS wrote seconds=\S+ pictures=(\d+).* (\S+)\.mp4', text)
            if got and film and got[2] == film[0]:               # the game keeps clips of its own as well
                self.films.append((*film, frame, number, int(got[1]))); film = None

    def some(self, word):
        return [r for r in self.rows if word in r[2]]

    def when(self, number, frame, every=()):
        """The place in the films. Some frames share a number, so rows that come once a picture count better than the numbers."""
        for name, f0, n0, f1, n1, pictures in self.films:
            if n0 <= number <= n1:
                inside = [n for n in every if n0 < n < n1]
                part = (sum(n < number for n in inside) / len(inside)) if len(inside) > .9 * pictures else (frame - f0) / max(1, f1 - f0)
                return '%s.mp4 %.2f 秒' % (name, part * pictures / RATE)
        return '不在录像里，日志第 %d 行' % number

    def start(self):
        """Size of the picture, quality and traffic it was started with, from run.json."""
        try:
            text = (self.dir / 'run.json').read_text(encoding='utf-8', errors='replace')
        except OSError:
            return {}
        line = re.search(r'"command_line": "((?:[^"\\]|\\.)*)"', text); line = line[1] if line else ''
        take = lambda key, d='': (re.search(r'-%s=(\S+)' % key, line) or [0, d])[1]
        frame = re.search(r'\\?"frame\\?": \{(.*?)\}', text)
        scale = dict((k, v) for k, v in re.findall(r'\\?"([\w.]+)\\?": \\?"([^"\\]*)', frame[1])) if frame else {}
        settings = dict(WORDS.findall(next((t for _, _, t in self.rows if 'PALM_SETTINGS begin' in t), '')))
        return {'分辨率': take('ResX', '?') + 'x' + take('ResY', '?'), '画质': '%s 渲染比例%s 档位%s/%s' % (take('DP', '默认'), scale.get('r.ScreenPercentage', '?'), settings.get('tier', '?'), settings.get('share', '?')),
                '车流': take('PalmTrafficCount', '默认'), '固定步长': '-UseFixedTimeStep' in line}


def clean(text):
    text = re.sub(r'^\[[^\]]*\]\[[^\]]*\]', '', text.strip())
    return re.sub(r'/[^\s"\']*/', '', text)[:130]


def vec(words, key):
    return [float(v) for v in words[key].split(',')]


def flat(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


# ---------------------------------------------------------------- poses
def lifts(run):
    """Every way in and out through the lifting door (car space, centimetres, y outwards), split the way check_exit.py did it."""
    runs = []
    for number, frame, text in run.some('PALM_LIFT out='):
        m = dict(WORDS.findall(text.split('PALM_LIFT ', 1)[1])); key, p, side = (m['out'], m['side']), float(m['phase']), float(m['side'])
        if not runs or runs[-1][0] != key or (frame - runs[-1][1][-1]['frame'] > 3 and abs(p - runs[-1][1][-1]['p']) > .05):
            runs.append((key, []))
        row = {k: vec(m, k) for k, v in m.items() if v.count(',') == 2 and k not in ('base', 'rot')}
        for v in row.values():
            v[1] *= side
        row.update(p=p, frame=frame, line=number); runs[-1][1].append(row)
    return runs


def steps(run):
    """check_exit.py: width of the step, pelvis over the foot that carries him, slip, vertical jumps by the door."""
    worst, count = {}, 0
    def keep(name, value, row):
        if value > worst.get(name, (-1, 0))[0]:
            worst[name] = (value, row)
    for (out, side), f in lifts(run):
        if len(f) < 60:                                          # taken over half way: check_exit.py does not judge those either
            continue
        count += 1; o, i = ('ball_l', 'ball_r') if side == '-1' else ('ball_r', 'ball_l')
        for r in f:
            if (0 < r['p'] if out == '1' else .2 <= r['p']) and r['p'] < .94: keep('掌距', flat(r[o], r[i]), r)
            if .22 <= r['p'] <= .47: keep('骨盆', flat(r['pelvis'], r[o]), r)
        down = [r for r in f if .23 <= r['p'] <= .43]
        if down: keep('车边脚滑', math.hypot(*(max(r[o][k] for r in down) - min(r[o][k] for r in down) for k in (0, 1))), down[0])
        for a, b in zip(f, f[1:]):
            if a['p'] < .2 and b['p'] < .2:
                keep('胯竖跳', abs(b['pelvis'][2] - a['pelvis'][2]), b); keep('脚竖跳', max(abs(b[k][2] - a[k][2]) for k in (o, i)), b)
        way = f[::-1] if out == '1' else f; near = [r for r in way if r['p'] < .12]
        for k in (o, i):                                         # feet.py: a shoe in the air that does not go anywhere
            rest = min((r[k][2] for r in near), default=0.); held = 0
            for a, b in zip(way, way[1:]):
                if b['p'] > .12: break
                held = held + 1 if b[k][2] - rest > 3 and math.dist(a[k], b[k]) < .8 else 0; keep('脚悬停', held, b)
    return worst, count


def seats(run):
    """stale.py: on a chair a foot that is down must not leave for one picture and come back."""
    rows = [(n, f, dict(WORDS.findall(t.split('PALM_LOUNGE pose', 1)[1]))) for n, f, t in run.some('PALM_LOUNGE pose')]; hits = []
    for a, b, c in zip(rows, rows[1:], rows[2:]):
        t = [float(r[2]['clock']) for r in (a, b, c)]
        if not (0 < abs(t[1] - t[0]) < .06 and 0 < abs(t[2] - t[1]) < .06) or (t[1] - t[0]) * (t[2] - t[1]) < 0: continue
        hits += [b for k in ('foot_l', 'foot_r') if math.dist(vec(a[2], k), vec(c[2], k)) < .6 and math.dist(vec(a[2], k), vec(b[2], k)) > 1.2]
    return len(rows), hits


def boarding(run):
    """check_boarding.py's own verdict on every step in and out."""
    import check_boarding as cb
    events, _ = cb.read_log(run.dir / 'game.log'); script = run.dir.with_name(run.dir.name + '.txt')
    lines, loop = cb.read_script(script) if script.is_file() else ({}, None)
    rows = [r for r in cb.Judge(events, lines, loop).run() if r['what'] in ('seated', 'out')]
    return rows, [r for r in rows if r['verdict'] == '真实失败'], script.is_file()


def poses(new, args):
    run = Run(new)
    if run.why: return [Item('录像', None, NONE, where=run.why)], run
    items, (worst, count) = [], steps(run)
    every = [r[0] for r in run.some('PALM_LIFT out=')]
    at = lambda r: run.when(r['line'], r['frame'], every)
    rows, failed, script = boarding(run)
    items.append(Item('上下车', '%d 步，失败 %d' % (len(rows), len(failed)), (BAD if failed else OK) if rows else NONE, '失败 0', 'check_boarding.py',
                      '；'.join('第 %d 行 %s' % (r['step'], r['reason'][:24]) for r in failed[:3]) + ('' if script else '（没有剧本，会多算）')))
    seams = [(n, f, dict(WORDS.findall(t.split('PALM_BOARD_SEAM', 1)[1]))) for n, f, t in run.some('PALM_BOARD_SEAM')]
    for out, name, limit in (('0', '上车接缝', 5.), ('1', '下车接缝', 8.)):
        some = [(max([float(m[k]) for k in ('hip', 'head', 'foot_l', 'foot_r')] + [float(v) for v in m['hands'].split('/')]), float(m['yaw']), n, f) for n, f, m in seams if m.get('out') == out and 'hands' in m]
        top = max(some, default=None); turn = max((s[1] for s in some), default=0)
        items.append(Item(name, top and top[0], NONE if not top else OK if top[0] <= limit and turn <= 5. else BAD, '%g 厘米、转 5 度' % limit, 'check_ride.py', '%d 次，转最多 %.1f 度；最大在 %s' % (len(some), turn, run.when(top[2], top[3])) if top else '没有接缝记录', ' 厘米'))
    for name, limit in (('掌距', 95.), ('骨盆', 45.), ('车边脚滑', 2.), ('胯竖跳', 1.6), ('脚竖跳', 6.)):
        got = worst.get(name)
        items.append(Item(name, got and got[0], NONE if not got else OK if got[0] <= limit + .05 else BAD, '%g 厘米' % limit, 'check_exit.py', at(got[1]) if got else '没有完整的剪刀门上下车', ' 厘米'))
    got = worst.get('脚悬停')
    items.append(Item('脚悬停', got and '%d 张' % got[0], NOTE if got else NONE, '原脚本没有及格线', 'feet.py', at(got[1]) if got and got[0] else ''))
    leaf = [(float(m[1]), n, f) for n, f, t in run.rows for m in [re.search(r'PALM_BW SEATED .*leafgap_min=(-?[\d.]+)', t)] if m]
    items.append(Item('门叶离身体', min(leaf)[0] if leaf else None, NONE if not leaf else BAD if min(leaf)[0] < 0 else OK, '不小于 0', '小于 0 就是穿过去', run.when(min(leaf)[1], min(leaf)[2]) if leaf else '没有 leafgap_min', ' 厘米'))
    n, hits = seats(run)
    items.append(Item('坐椅踩实的脚', '%d 次' % len(hits) if n else None, NONE if not n else BAD if hits else OK, '0 次', 'stale.py', run.when(*hits[0][:2]) if hits else '' if n else '这一趟没坐椅子'))
    if args.touch:
        text = Path(args.touch).read_text(encoding='utf-8', errors='replace'); parts = ('门', '车顶门框', '门槛', '车身外皮', '车内')
        hit = re.findall(r'TOUCH  (\S+) × (\S+?)：.*?重叠约 ([\d.]+)', text); free = [p for p in parts if re.search('TOUCH  %s：没碰到' % p, text)]
        items.append(Item('身体碰车壳', '%d 处' % len(hit), BAD if hit else OK if len(free) == 5 else NONE, '0 处', 'touch.py', '；'.join('%s×%s %s 厘米' % h for h in hit[:4])))
    else:
        items.append(Item('身体碰车壳', None, NONE, '0 处', 'touch.py', '日志里没有身体表面；要用真身网格另算，结果用 --touch 给'))
    return items, run


# ---------------------------------------------------------------- jumps
CUTS = re.compile(r'PALM_DRIVECAM (?:view|source|start)=|PALM_DRIVECAM start|PALM_PLAYTEST (?:say|films|go|fresh)|PALM_CLIPS wrote|PALM_BOOM .*cut=1')


def moved(run):
    """Frames in which the script itself put the car somewhere else. `go` leaves no line in the log; where only waits lie between it and the next `say`, that tells when it was.
    One step for each `go`, two pictures to either side; any other is judged as before."""
    script = run.dir.with_name(run.dir.name + '.txt')
    if not script.is_file(): return []
    said = {}
    for _, f, t in run.rows:
        got = re.search(r'PALM_PLAYTEST say (\S+)', t)
        if got: said.setdefault(got[1], []).append(f)
    found, since = [], None
    for raw in script.read_text(encoding='utf-8', errors='replace').splitlines():
        w = raw.split('#', 1)[0].split()
        if not w: continue
        if w[0] == 'go': since = 0.
        elif since is None: continue
        elif w[0] == 'wait' and len(w) > 1: since += float(w[1])
        elif w[0] == 'say' and len(w) > 1:
            if said.get(w[1]): found.append(said[w[1]].pop(0) - since * RATE)
            since = None
        elif w[0] != 'run': since = None
    return found


class Step:
    def __init__(self, kind, size, unit, over, limit, line, frame, note):
        self.kind, self.size, self.unit, self.over, self.limit, self.line, self.frame, self.note = kind, size, unit, over, limit, line, frame, note


def alone(sizes, i):
    """How far a step stands out from the ones beside it: a quick look round is many large steps, a jump is one."""
    return sizes[i] - max([sizes[k] for k in (i - 1, i + 1) if 0 <= k < len(sizes) and sizes[k] is not None] or [0.])


def camera(run):
    real, cuts = [], []
    rows = [(n, f, re.search(r'mode=(\w+)', t)[1], dict(WORDS.findall(t))) for n, f, t in run.some('PALM_DRIVECAM mode=')]
    marks = [(n, f) for n, f, t in run.rows if CUTS.search(t)]
    pairs = [(a, b) for a, b in zip(rows, rows[1:]) if b[1] - a[1] <= 1]
    put = {min(near, key=lambda q: abs(q[1][1] - at))[1][0] for at in moved(run) for near in [[q for q in pairs if abs(q[1][1] - at) <= 2 and abs(float(q[1][3]['boom']) - float(q[1][3]['wanted'])) < .05 and abs(float(q[1][3]['off_tail'])) < 3]] if near}
    traced = len(pairs) > 20
    # Lines that come late in one lump all carry the same frame number: a mark then counts for the pictures next to it only, and not for the whole lump.
    lines = [r[0] for r in rows]; order = {n: i for i, n in enumerate(lines)}; marked = [(f, bisect.bisect(lines, n)) for n, f in marks]
    if traced:
        def place(d):
            a, r = math.radians(float(d['off_tail'])), float(d['boom']) * 100
            return (-r * math.cos(a), r * math.sin(a), float(d['height']) * 100)
        turn = lambda a, b: math.hypot((float(b['off_tail']) - float(a['off_tail']) + 180) % 360 - 180, float(b['tilt']) - float(a['tilt']))
        far = [math.dist(place(a[3]), place(b[3])) for a, b in pairs]; yaw = [turn(a[3], b[3]) for a, b in pairs]
        for i, (a, b) in enumerate(pairs):
            boom = abs(float(b[3]['boom']) - float(a[3]['boom'])) * 100; note = '%s 公里/时，杆 %s→%s 米' % (b[3]['kmh'], a[3]['boom'], b[3]['boom'])
            some = [Step('杆长', boom, ' 厘米', boom, 35., b[0], b[1], note), Step('镜头位置', far[i], ' 厘米', max(boom, alone(far, i)), 35., b[0], b[1], note), Step('镜头朝向', yaw[i], ' 度', alone(yaw, i), 5., b[0], b[1], note)]
            cut = a[2] != b[2] or a[3]['id'] != b[3]['id'] or float(a[3]['blend']) < 1 or b[0] in put or any(a[1] <= f <= b[1] and abs(order[b[0]] - k) <= 1 for f, k in marked)
            (cuts if cut else real).extend(some)
    else:                                                        # one line a second: only the largest step of the boom in it is known
        last = 0
        for n, f, t in run.some('PALM_CHASECAM id='):
            m = dict(WORDS.findall(t)); s = float(m['step_cm'])
            (cuts if any(last < k < n for k, _ in marks) else real).append(Step('杆长', s, ' 厘米', s, 35., n, f, '每秒一行，时间差不到 1 秒；%s 公里/时' % m['kmh'])); last = n
    return real, cuts, traced, [r[0] for r in rows]


def root(run):
    """The pelvis from frame to frame, getting in, getting out and on a chair."""
    real = []
    for (out, side), f in lifts(run):
        size = [math.dist(a['pelvis'], b['pelvis']) for a, b in zip(f, f[1:])]
        real += [Step('根骨', s, ' 厘米', alone(size, i), 8. if out == '1' else 5., f[i + 1]['line'], f[i + 1]['frame'], ('下车' if out == '1' else '上车') + ' 相位 %.2f' % f[i + 1]['p']) for i, s in enumerate(size)]
    rows = [(n, f, dict(WORDS.findall(t.split('PALM_LOUNGE pose', 1)[1]))) for n, f, t in run.some('PALM_LOUNGE pose')]
    size = [math.dist(vec(a[2], 'pelvis'), vec(b[2], 'pelvis')) if b[1] - a[1] <= 1 and abs(float(b[2]['clock']) - float(a[2]['clock'])) < .06 else None for a, b in zip(rows, rows[1:])]
    real += [Step('根骨', s, ' 厘米', alone(size, i), 5., rows[i + 1][0], rows[i + 1][1], '坐椅') for i, s in enumerate(size) if s is not None]
    return real


def jumps(new, args):
    run = Run(new)
    if run.why: return [Item('录像', None, NONE, where=run.why)], run
    real, cuts, traced, every = camera(run); bones = root(run); items = []; every = every or [r[0] for r in run.some('PALM_LIFT out=')]
    for name, limit, source in (('杆长', '单帧 35 厘米', '第十四轮跟拍镜头验收线'), ('镜头位置', '杆长一步或比前后帧多 35 厘米', '同上'), ('镜头朝向', '比前后帧多 5 度', 'check_ride.py 接缝转角'), ('根骨', '比前后帧多 5／下车 8 厘米', 'check_ride.py 接缝')):
        some = [s for s in real + bones if s.kind == name]; over = [s for s in some if s.over > s.limit + .05]; top = max(over or some, key=lambda s: s.over if over else s.size, default=None)
        why = '' if top else '没有逐帧记录（palm.DriveCam.Trace 1 才有）' if name.startswith('镜头') else '没有这种记录'
        items.append(Item(name, top and top.size, NONE if not top else BAD if over else OK, limit, source, ('%d 处；' % len(over) if over else '') + run.when(top.line, top.frame, every) + '，' + top.note if top else why, top.unit if top else ''))
    big = max((s for s in cuts if s.kind != '镜头朝向'), key=lambda s: s.size, default=None)
    items.append(Item('切镜头', '%d 帧' % len({s.line for s in cuts}), NOTE, '日志有切换记录，不算跳', '', '最大 %.0f 厘米，%s' % (big.size, run.when(big.line, big.frame, every)) if big else ''))
    ranked = sorted(real + bones, key=lambda s: -s.over / s.limit); seen, table = set(), []
    for s in ranked:
        if (s.line, s.kind == '根骨') not in seen: seen.add((s.line, s.kind == '根骨')); table.append(s)
    if not args.brief:
        print('最大的 10 处（切镜头不在内%s）' % ('' if traced else '；没有逐帧镜头记录，镜头只有每秒最大的一步'))
        for s in table[:10]:
            print('  %s %-4s %6.1f%s，突出 %.1f，线 %g｜%s｜%s' % ('✗' if s.over > s.limit + .05 else ' ', s.kind, s.size, s.unit, s.over, s.limit, run.when(s.line, s.frame, every), s.note))
    return items, run


# ---------------------------------------------------------------- pictures
def shots(folder):
    """Each photograph of a script with what it was taken under: place, hour, weather, switches, size of the file."""
    script = folder.with_name(folder.name + '.txt')
    if not script.is_file(): return {}
    run, now, view, found = Run(folder), {}, None, {}
    def asked(key):
        value = now.get('palm.Weather.' + key, '默认')
        try: return '%g' % float(value)
        except ValueError: return value
    sky, taken = '?', {}                                         # what the log says the hour was when it was taken
    for _, _, t in run.rows:
        got = re.search(r'PALM_WEATHER phase=(\w+) hour=([\d.]+)', t); sky = '%s %s' % got.groups() if got else sky
        got = re.search(r'PALM_PLAYTEST shot .*?([^/]+)\.png', t)
        if got: taken[got[1]] = sky
    for raw in script.read_text(encoding='utf-8', errors='replace').splitlines():
        w = raw.split('#', 1)[0].split()
        if not w: continue
        if w[0] == 'run' and len(w) > 1: now[w[1]] = ' '.join(w[2:])
        elif w[0] == 'view': view = [float(v) for v in w[1:]]
        elif w[0] == 'shot' and len(w) > 1:
            f = folder / (w[1] + '.png')
            if f.is_file():
                with open(f, 'rb') as b: head = b.read(24)
                size = '%dx%d' % struct.unpack('>II', head[16:24]) if head[:4] == b'\x89PNG' else '?'
                found[w[1]] = dict(file=f, why=run.why, view=view, 时间=asked('Set'), 雨=asked('Rain'), 走时=asked('Clock'), 日志天气=taken.get(w[1], '日志里没有这张'), 分辨率=size, 画质=run.start().get('画质', '?') if not run.why else '?', run=run)
    return found


def compare(a, b, out, title):
    try:
        from PIL import Image, ImageChops, ImageStat
    except ImportError:
        return None
    A, B = Image.open(a).convert('RGB'), Image.open(b).convert('RGB'); small = (480, round(480 * A.height / A.width))
    d = ImageChops.difference(A.resize(small, Image.BOX), B.resize(small, Image.BOX)).convert('L'); hist = d.histogram()
    if out:
        out.mkdir(parents=True, exist_ok=True); w = min(1600, A.width); h = round(w * A.height / A.width); sheet = Image.new('RGB', (w, 2 * h + 8), 'white')
        sheet.paste(B.resize((w, h)), (0, 0)); sheet.paste(A.resize((w, h)), (0, h + 8)); sheet.save(out / (title + '_上旧下新.jpg'), quality=90)
    return ImageStat.Stat(d).mean[0], 100. * sum(hist[17:]) / sum(hist)


def pictures(new, old, args):
    new, old = Path(new), Path(old); items = []
    if not old or not new.is_dir() or not old.is_dir(): return [Item('照片', None, NONE, where='两个组都要在')], None
    pairs = [(new, old)] if (new / 'game.log').is_file() else [(p, old / p.name) for p in sorted(new.iterdir()) if p.is_dir()]      # one script, or a group of them
    for folder, other in pairs:
        A = shots(folder); B = shots(other) if other.is_dir() else {}
        for name, a in A.items():
            label, b = folder.name + '/' + name, B.get(name)
            if not b: items.append(Item(label, None, NONE, where='旧组没有同名照片')); continue
            why = [w['why'] for w in (a, b) if w['why']]
            if (a['view'] is None) != (b['view'] is None) or (a['view'] and (len(a['view']) != len(b['view']) or max((abs(x - y) for x, y in zip(a['view'], b['view'])), default=0) > .05)): why.append('机位不同')
            elif not a['view']: why.append('没有固定机位（没写 view），镜头跟着人走')
            why += ['%s不同（新 %s，旧 %s）' % (k, a[k], b[k]) for k in ('时间', '雨', '走时', '日志天气', '分辨率', '画质') if a[k] != b[k]]
            if why: items.append(Item(label, None, NONE, where='不比：' + '；'.join(why))); continue
            got = compare(a['file'], b['file'], Path(args.out) if args.out else None, label.replace('/', '_'))
            if not got: items.append(Item(label, None, NONE, where='这个 Python 没有 Pillow，没法读图')); continue
            items.append(Item(label, '平均差 %.1f／255，%.0f%% 的画面变了' % got, NOTE, where='几乎没变，肉眼多半看不出' if got[1] < 1 else ''))
    return items or [Item('照片', None, NONE, where='没有能对上的照片')], None


# ---------------------------------------------------------------- speed
def stretches(run):
    return [json.loads(m[1]) for _, _, t in run.some('PALM_PLAYTEST measure ') for m in [re.search(r'measure (\{.*?\})', t)] if m]


def speed(new, old, args):
    """fps_read.py's rule: a difference below .2 ms or below what two runs of one build differ by is no difference."""
    sides, starts, scripts = [], [], []
    for side in (new, old):
        by = {}
        for path in (side.split(',') if side else []):
            run = Run(path)
            if run.why: return [Item('帧率', None, NONE, where=run.name + '：' + run.why)], None
            start = run.start()
            if start.get('固定步长'): return [Item('帧率', None, NONE, where=run.name + ' 用了固定步长，帧率不作数')], None
            starts.append((run.name, start)); script = run.dir.with_name(run.dir.name + '.txt'); scripts.append((run.script, script.read_text(encoding='utf-8', errors='replace').split() if script.is_file() else None))
            for r in stretches(run): by.setdefault(r['name'], []).append(r)
        sides.append(by)
    now, was = sides
    if not old:                                                  # its own on and off, or A1 B1 B2 A2
        both = now; now, was = {}, {}
        for name, rows in both.items():
            m = re.fullmatch(r'(.+?)(?:\+(on|off)|-([AB])[12])', name)
            if m: (now if m[2] == 'on' or m[3] == 'A' else was).setdefault(m[1], []).extend(rows)
    differ = ['%s：%s' % (k, '、'.join(sorted({str(s.get(k, '?')) for _, s in starts}))) for k in ('分辨率', '画质', '车流') if len({str(s.get(k, '?')) for _, s in starts}) > 1]
    texts = [t for _, t in scripts if t]; named = len(texts) < len(scripts)      # without the file: its name and number of steps, from the log
    if len({s for s, _ in scripts}) > 1 or any(t != texts[0] for t in texts): differ.append('剧本不同，场景不一样')
    if differ: return [Item('帧率', None, NONE, where='不比：' + '；'.join(differ))], None
    items = []
    for spot in now:
        A, B = now[spot], was.get(spot)
        if not B: items.append(Item(spot, None, NONE, where='旧版没有这一段')); continue
        mean = lambda R, k: st.mean(r[k] for r in R); spread = lambda k: max(max(r[k] for r in R) - min(r[k] for r in R) for R in (A, B))
        text = '每帧 %.1f→%.1f 毫秒，1%%低 %.1f→%.1f 帧，超 50 毫秒 %.1f→%.1f 次' % (mean(B, 'ms'), mean(A, 'ms'), 1000 / mean(B, 'ms99'), 1000 / mean(A, 'ms99'), mean(B, 'over50ms'), mean(A, 'over50ms')); many = '新 %d 段旧 %d 段' % (len(A), len(B))
        if abs(mean(A, 'sharp') - mean(B, 'sharp')) > 1: items.append(Item(spot, text, NONE, where='清晰度不同（%.0f%% 和 %.0f%%），不能比' % (mean(A, 'sharp'), mean(B, 'sharp')))); continue
        if min(len(A), len(B)) < 2: items.append(Item(spot, text, NONE, where='分不出：每边至少要 2 段，现在不够，不知道同一版自己会差多少')); continue
        said = []
        for k, least, what, times in (('ms', .2, '每帧', 1), ('ms99', .2, '1%低', 2), ('over50ms', 1, '卡顿', 2)):     # the slowest frames scatter more
            d, s = mean(A, k) - mean(B, k), max(times * spread(k), spread('ms') if k == 'ms99' else 0)
            said.append((what, '没变' if abs(d) < least and spread(k) < least else '分不出' if abs(d) < max(least, s) else '变慢' if d > 0 else '变快'))
        slow = [w for w, v in said if v == '变慢']; dim = [w for w, v in said if v == '分不出']
        items.append(Item(spot, text, BAD if slow else NONE if dim else OK, where=('变慢：' + '、'.join(slow) if slow else '分不出：' + '、'.join(dim) if dim else '、'.join(w + v for w, v in said)) + '（%s，自己差 %.1f 毫秒）' % (many, spread('ms')) + ('；没有剧本文件，场景只核对了剧本名和步数' if named and old else '')))
    return items or [Item('帧率', None, NONE, where='没有量到能比的段')], None


# ---------------------------------------------------------------- one table
def code(items):
    return 1 if any(i.verdict == BAD for i in items) else 2 if any(i.verdict == NONE for i in items) or not items else 0


def show(items, before=()):
    was = {i.name: i.shown() for i in before}
    for i in items:
        print('  %s %-7s %s%s%s%s' % ({OK: '✓', BAD: '✗', NONE: '？', NOTE: '·'}[i.verdict], i.verdict, i.name + '：' + i.shown(), '（旧 %s）' % was[i.name] if i.name in was else '', '｜线 %s%s' % (i.limit, '（%s）' % i.source if i.source else '') if i.limit else '', '｜' + i.where if i.where else ''))


def one(what, new, old, args):
    if what == 'pictures': return pictures(new, old or '', args)[0], [], None
    if what == 'speed': return speed(new, old, args)[0], [], None
    test = poses if what == 'poses' else jumps
    items, run = test(new, args); before = []
    if old:
        brief, args.brief = args.brief, True; touch, args.touch = args.touch, None
        before = test(old, args)[0]; args.brief, args.touch = brief, touch
    return items, before, run


def everything(args):
    table, flags, seen, wrong = [], [], set(), []
    base = Path(args.root) if args.root else Path(args.new).resolve().parent
    full = lambda p: ','.join(str(base / x) for x in p.split(','))
    for number, raw in enumerate(Path(args.new).read_text(encoding='utf-8').splitlines(), 1):
        line, _, want = raw.split('#', 1)[0].partition('=>'); w = shlex.split(line)
        if not w: continue
        named = [x for x in w[1:] if not x.startswith('touch=')]; touch = [x[6:] for x in w[1:] if x.startswith('touch=')]
        if w[0] not in ('poses', 'jumps', 'pictures', 'speed') or not 1 <= len(named) <= 2: sys.exit('清单第 %d 行看不懂：%s' % (number, raw))
        args.brief, args.touch = True, full(touch[0]) if touch else None
        items, _, run = one(w[0], full(named[0]), full(named[1]) if len(named) > 1 else None, args)
        table.append((w[0], ' ← '.join(named), code(items), items))
        for check in want.split():
            name, _, rest = check.partition(':'); verdict, _, value = rest.partition('='); got = next((i for i in items if i.name == name), None)
            same = got and got.verdict == verdict and (not value or value in got.shown())
            wrong.append((same, number, check, '%s %s' % (got.verdict, got.shown()) if got else '没有这一项'))
        if run and run.name not in seen:
            seen.add(run.name); flags += [(run.name, n, t) for n, t in run.flags]
    print('总表\n| 查什么 | 新 ← 旧 | 结果 | 不过 | 未测 |\n|---|---|---|---|---|')
    for what, who, result, items in table:
        pick = lambda v: '、'.join('%s%s' % (i.name, ' ' + i.shown() if v == BAD else '') for i in items if i.verdict == v)
        missing = pick(NONE); missing = missing if len(missing) < 90 else '%d 项' % sum(i.verdict == NONE for i in items)
        print('| %s | %s | %s | %s | %s |' % ({'poses': '穿模脚滑', 'jumps': '跳变', 'pictures': '照片', 'speed': '性能'}[what], who, ('全过', '不过', '有未测')[result], pick(BAD) or '-', missing or '-'))
    print('\n日志里的超时、剧本出错和报错：%s' % ('没有' if not flags else '%d 行（要逐条看，不算通过）' % len(flags)))
    for who, n, t in flags[:30]: print('  %s 第 %d 行：%s' % (who, n, t))
    left = []                                                    # a ride has no chair in it: what counts is that some line of the list measured it
    for kind in ('poses', 'jumps', 'pictures', 'speed'):
        some = [i for what, _, _, items in table if what == kind for i in items]; names = list(dict.fromkeys(i.name for i in some))
        left += [n for n in names if (all if kind in ('poses', 'jumps') else any)(i.verdict == NONE for i in some if i.name == n)]
    failed = any(i.verdict == BAD for _, _, _, items in table for i in items)
    print('整张清单都没测到：%s' % ('没有' if not left else '、'.join(left) if len(left) < 12 else '、'.join(left[:12]) + ' 等 %d 项' % len(left)))
    if wrong:
        bad = [w for w in wrong if not w[0]]; print('\n已知答案：对上 %d 条，没对上 %d 条' % (len(wrong) - len(bad), len(bad)))
        for _, number, check, got in bad: print('  清单第 %d 行 %s，现在是 %s' % (number, check, got))
        return 1 if bad else 0
    result = 1 if flags or failed else 2 if left or not table else 0
    print('结论：%s，退出码 %d' % (('全过', '有不过', '没有不过，但有未测')[result], result)); return result


def main():
    ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ask.add_argument('what', choices=('poses', 'jumps', 'pictures', 'speed', 'all')); ask.add_argument('new'); ask.add_argument('old', nargs='?')
    ask.add_argument('--touch', help='touch.py 的输出：身体网格和车壳有没有相交'); ask.add_argument('--out', help='pictures：上旧下新拼图放哪'); ask.add_argument('--root', help='all：清单里的短名从哪个文件夹算起')
    args = ask.parse_args(); args.brief = False
    if args.what == 'all': return everything(args)
    short = lambda p: ','.join('/'.join(Path(x).parts[-2:]) for x in p.split(','))
    print('%s　%s%s' % (args.what, short(args.new), ' ← ' + short(args.old) if args.old else ''))
    items, before, run = one(args.what, args.new, args.old, args); show(items, before)
    if args.what == 'speed': print('  规则（fps_read.py）：每帧差不到 0.2 毫秒，或差不过同一版自己几趟的差，就不算差；1% 低帧和卡顿要差过两倍，分不出算未测')
    if run and run.flags:
        print('日志里的超时、剧本出错和报错 %d 行：' % len(run.flags))
        for n, t in run.flags[:10]: print('  第 %d 行：%s' % (n, t))
    result = code(items); print('结论：%s，退出码 %d' % ((('条件都一致，差多少看上面，好坏要看图' if args.what == 'pictures' else '全过'), '有不过', '没有不过，但有未测')[result], result)); return result


if __name__ == '__main__':
    sys.exit(main())
