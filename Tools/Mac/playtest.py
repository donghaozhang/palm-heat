#!/usr/bin/python3
"""自动试玩 Mac 成品包：打开游戏，替人按键，量帧率、截图、抓崩溃位置。

全程在后台：窗口停在屏幕外面，不抢焦点、不进程序坞、不碰键盘鼠标、不出声，可以一边干别的活一边跑
（只是会占用显卡和硬盘）。做法见 background.m，要和这个脚本放在一起。只能测窗口模式。

要装 Xcode 命令行工具。一定要在系统设置里给运行它的程序“录屏”权限，因为进没进城也是看画面判断的。
按键是调试器在游戏进程里发的，系统可能会弹框要你的密码，输过一次大约十小时内不再问；要弹也是在打开游戏之前弹。

用法：/usr/bin/python3 playtest.py 剧本 [选项] [给游戏的参数…]
  剧本           tour（走路、开车、扔手雷、惹警察）、walk（反复走停转身，查闪退），或者一个 .json 文件
  --dir 文件夹   放着 play.command 和 app/ 的地方，默认是这个脚本所在的文件夹；结果写在里面的 playtest/剧本名/
  --no-fix       不写防闪退设置，直接开成品，用来复现闪退
  --hud          截图里带上系统的性能面板
  --lock 目录    和别的程序轮流用显卡：建得出这个目录才开始，跑完删掉

剧本每一步：["down","W"] ["up","W"] ["tap","F"] ["wait",秒] ["shot","名字"] ["meas","名字",秒]
            ["cmd","控制台命令",…] ["say","文字"] ["loop",次数,[步骤…]]
返回码：0 跑完了，1 没跑成，2 条件不够、没开始，3 跑到一半游戏崩溃
"""
import argparse, ctypes, glob, json, os, re, signal, struct, subprocess as sp, sys, threading, time


def run(*command): return sp.run(command, capture_output=True, text=True).stdout.strip()


def say(*words):
    try: print(time.strftime('%H:%M:%S'), *words, flush=True)
    except OSError: pass                            # 终端已经关了，收尾还得继续


sys.path.insert(0, run('xcrun', 'lldb', '-P'))
import lldb

NAME = 'GulfPrototype-Mac-Shipping'

# 成品没有删掉符号表，按名字找地址，换一个版本也能用
SYMBOLS = dict(
    tick='__ZN11UGameEngine4TickEfb', frame='_GFrameCounter', objects='_GUObjectArray',
    game='_GGameThreadTime', render='_GRenderThreadTime',
    console='__ZN15IConsoleManager9SingletonE', log='__Z21GetGlobalLogSingletonv',
    command='__ZN15FConsoleManager23ProcessUserConsoleInputEPKDsR13FOutputDeviceP6UWorld',
    slate='__ZN17FSlateApplication18CurrentApplicationE',
    down='__ZN17FSlateApplication9OnKeyDownEijb', up='__ZN17FSlateApplication7OnKeyUpEijb',
    focus='__ZN17FSlateApplication29SetAllUserFocusToGameViewportE11EFocusCause')

# 键名 -> (Mac 键码, 字符)。引擎靠字符认字母和数字，字母只认小写
KEYS = dict(W=13, A=0, S=1, D=2, F=3, V=9, C=8, Q=12, G=5, R=15, H=4, M=46, P=35, L=37, T=17, Y=16, Z=6, X=7)
KEYS = {name: (code, ord(name.lower())) for name, code in KEYS.items()}
KEYS.update({'1': (18, 49), '2': (19, 50), '3': (20, 51), '4': (21, 52), '5': (23, 53), '6': (22, 54)})
KEYS.update(Space=(49, 32), Shift=(0xF756, 0), Alt=(0xF758, 0), Home=(115, 0), Esc=(53, 27), Tab=(48, 9), Enter=(36, 13))

# 走、停、转身、跑、跳，大约 14 秒
WALK = [["down", "W"], ["wait", 1.8], ["up", "W"], ["wait", .6], ["down", "A"], ["wait", 1], ["up", "A"], ["wait", .5],
        ["down", "S"], ["wait", 1.4], ["up", "S"], ["wait", .6], ["down", "D"], ["wait", 1], ["up", "D"], ["wait", .5],
        ["down", "Shift", "W"], ["wait", 1.8], ["up", "W", "Shift"], ["wait", .7], ["tap", "Space"], ["wait", .9]]
# S 踩久了会倒车，所以最后用手刹停稳
STOP = [["down", "S"], ["wait", 1.5], ["up", "S"], ["down", "Space"], ["wait", 2], ["up", "Space"], ["wait", .5]]
PLANS = dict(
    # 平时每 60 秒回收一次内存，这里改成 5 秒，有没有修好很快就能看出来
    walk=[["cmd", "gc.TimeBetweenPurgingPendingKillObjects 5"], ["loop", 6, WALK], ["meas", "站着", 3]],
    tour=[["wait", 5], ["meas", "站着", 3], ["shot", "1站着"],
          ["tap", "Home"], ["wait", .8], ["down", "W"], ["meas", "走路", 2.5], ["up", "W"], ["wait", .6],
          ["tap", "F"], ["wait", 2.5], ["shot", "2上车"], ["wait", 4],
          ["down", "W"], ["wait", 2.6], ["shot", "3开车"], ["meas", "开车", 4], ["up", "W"], *STOP,
          ["tap", "F"], ["wait", 4], ["shot", "4下车"], ["loop", 3, WALK], ["meas", "走路后", 3],
          # 警察二十秒没看见人，星星就灭了，所以隔几秒再扔一颗，趁星星亮着的时候量
          ["tap", "G"], ["wait", 1.7], ["shot", "5手雷"], ["wait", 7], ["tap", "G"], ["wait", 4],
          ["meas", "被通缉", 3], ["shot", "6通缉"], ["loop", 5, WALK]])

WINDOWS = '''ObjC.import("AppKit"); ObjC.import("CoreGraphics");
function run(a) {
  const all = ObjC.deepUnwrap(ObjC.castRefToObject($.CGWindowListCopyWindowInfo(0, 0)));
  const size = x => x.kCGWindowBounds.Width * x.kCGWindowBounds.Height;
  const w = all.filter(x => x.kCGWindowOwnerPID == +a[0] && x.kCGWindowBounds.Height > 100).sort((x, y) => size(y) - size(x))[0];
  const front = $.NSWorkspace.sharedWorkspace.frontmostApplication;             // 正在切换程序时可能没有
  return (front.isNil() ? 0 : front.processIdentifier) + " " + (w ? w.kCGWindowNumber : 0);
}'''


def windows(pid):
    """最前面那个程序的进程号，和游戏的窗口号。查不到就是 0。"""
    found = re.fullmatch(r'(-?\d+) (\d+)', run('osascript', '-l', 'JavaScript', '-e', WINDOWS, str(pid)))
    return (int(found[1]), int(found[2])) if found else (0, 0)


def capture(window, path):
    """只截游戏自己的窗口，它在屏幕外面也能截到完整画面。"""
    run('screencapture', '-x', '-o', '-l', str(window), path)


def colours(path):
    """画面缩成 32x32 以后的颜色，去掉最上面两行（标题栏）。没截到就是空的。"""
    small = path + '.bmp'
    run('sips', '-s', 'format', 'bmp', '-z', '32', '32', path, '--out', small)
    try:
        with open(small, 'rb') as file: data = file.read()
        os.remove(small)
    except FileNotFoundError:
        return b''
    begin, height, size = struct.unpack_from('<I', data, 10)[0], struct.unpack_from('<i', data, 22)[0], struct.unpack_from('<H', data, 28)[0] // 8
    if height < 0: begin += 32 * 2 * size           # 负数说明从最上面一行存起
    return bytes(value for i, value in enumerate(data[begin:begin + 32 * 30 * size]) if i % size < 3)


def gpu():
    found = re.search(r'"Device Utilization %"=(\d+)', run('ioreg', '-r', '-d', '1', '-w', '0', '-c', 'IOAccelerator'))
    return int(found[1]) if found else 0


class Stop(Exception):
    """提前结束，code 是脚本的返回码。"""

    def __init__(self, text, code=1): super().__init__(text); self.code = code


busy = []                                           # 里面有东西时，停止信号先记在这里，等手上这一步做完再停


def stop(*_):
    if busy: busy.append(1)
    else: raise Stop('被叫停了')


def settle():
    """这一步做完了。中间收到过停止信号的话，现在停。"""
    global busy
    done, busy = busy, []
    if len(done) > 1: raise Stop('被叫停了')


class Game:
    """用 lldb 连着的游戏。平时停住；run_for 让它跑一段，at_tick 在游戏线程里执行表达式。"""

    def __init__(self, pid, symbols):
        self.pid, self.crash, self.front = pid, None, False
        self.debugger = lldb.SBDebugger.Create(); self.debugger.SetAsync(False)
        target, error = self.debugger.CreateTarget(''), lldb.SBError()
        try:
            self.process = target.AttachToProcessWithID(self.debugger.GetListener(), pid, error)
            if not error.Success(): raise Stop(f'调试器连不上：{error.GetCString()}')
            slide = target.FindModule(target.GetExecutable()).GetObjectFileHeaderAddress().GetLoadAddress(target) - 0x100000000
            self.at = {name: address + slide for name, address in symbols.items()}
            self.tick = target.BreakpointCreateByAddress(self.at['tick']); self.tick.SetEnabled(False)
            self.options = lldb.SBExpressionOptions()
            self.options.SetIgnoreBreakpoints(True); self.options.SetUnwindOnError(True)
            self.options.SetTryAllThreads(True); self.options.SetTimeoutInMicroSeconds(8000000)
            self.slate = self.read('slate', 8)
        except BaseException:                       # 连到一半出错或者被叫停，也要放开游戏，不然它一直停着
            target.GetProcess().Detach(); raise

    def read(self, name, size): return self.process.ReadUnsignedFromMemory(self.at[name], size, lldb.SBError())

    def fixed(self):
        """防闪退设置有没有生效：生效后，引擎里没有“永不回收”的对象。"""
        return struct.unpack('<16i', self.process.ReadMemory(self.at['objects'], 64, lldb.SBError()))[9] < 0

    def check(self):
        if self.front: raise Stop('游戏跑到最前面了，马上停掉')
        if self.process.GetState() != lldb.eStateStopped: raise Stop('游戏自己退出了')
        for thread in self.process:
            reason = thread.GetStopReason()
            aborted = reason == lldb.eStopReasonSignal and thread.GetStopReasonDataAtIndex(0) == signal.SIGABRT
            if reason == lldb.eStopReasonException or aborted:
                frames = [thread.GetFrameAtIndex(i).GetFunctionName() or '?' for i in range(min(14, thread.GetNumFrames()))]
                self.crash = dict(原因=thread.GetStopDescription(300), 位置=frames)
                raise Stop('\n      '.join(['！！崩溃：' + self.crash['原因']] + [name[:150] for name in frames]), 3)

    def go(self, seconds):
        """跑最多这么多秒，然后停住。打断偶尔会丢，丢了就永远停不下来，所以到点以后每秒补一次。"""
        stopped = threading.Event()
        def interrupt(wait):
            while not stopped.wait(wait): self.process.SendAsyncInterrupt(); wait = 1
        helper = threading.Thread(target=interrupt, args=(seconds,), daemon=True); helper.start()
        try: self.process.Continue()
        finally: stopped.set(); helper.join()
        self.check()

    def run_for(self, seconds, longest=1.5):
        end = time.time() + seconds
        while time.time() < end: self.go(max(.05, min(end - time.time(), longest)))

    def at_tick(self, *expressions):
        end, thread = time.time() + 60, None
        self.tick.SetEnabled(True)
        while not thread:
            if time.time() > end: raise Stop('等了一分钟也没有下一帧，游戏卡死了')
            self.go(1.5)
            thread = next((t for t in self.process if t.GetStopReason() == lldb.eStopReasonBreakpoint), None)
        self.tick.SetEnabled(False)
        self.process.SetSelectedThread(thread)
        for text in expressions:
            error = thread.GetFrameAtIndex(0).EvaluateExpression(text, self.options).GetError()
            if error.Fail() and error.GetError() != 0x1001:                 # 0x1001 是“没有返回值”，不算错
                reason = error.GetCString() or ''
                if re.search('EXC_|signal', reason): self.crash = dict(原因=reason, 位置=[])
                raise Stop(f'{"！！崩溃：" if self.crash else ""}没执行成：{text[:90]} {reason[:300]}', 3 if self.crash else 1)

    def command(self, line):
        return (f'((bool(*)(void*,const char16_t*,void*,void*)){self.at["command"]}ull)(*(void**){self.at["console"]}ull,'
                f'u"{line}",((void*(*)()){self.at["log"]}ull)(),(void*)0)')

    def key(self, name, down):
        code, character = KEYS[name]
        return (f'((bool(*)(void*,int,unsigned int,bool)){self.at["down" if down else "up"]}ull)'
                f'((void*){self.slate}ull,{code},{character}u,false)')

    def focus(self):
        """只在游戏内部把焦点交给画面，和系统的前台没关系。"""
        return f'((void(*)(void*,unsigned char)){self.at["focus"]}ull)((void*){self.slate}ull,(unsigned char)2)'


class Player:
    """照着剧本玩。"""

    def __init__(self, game, folder): self.game, self.folder, self.results, self.shots, self.names = game, folder, [], [], set()

    def measure(self, label, seconds):
        game, use, busy = self.game, [], [True]
        def watch():
            while busy[0]: use.append(gpu()); time.sleep(.3)
        frames, begin = game.read('frame', 8), time.time()
        threading.Thread(target=watch, daemon=True).start(); game.run_for(seconds, seconds)
        frames, spent = max(1, game.read('frame', 8) - frames), time.time() - begin; busy[0] = False
        unit = 125 / 3 * 1e-6                       # 引擎的计时单位换成毫秒
        result = dict(情况=label, 帧率=round(frames / spent, 1), 每帧毫秒=round(1000 * spent / frames, 1),
                      游戏线程=round(game.read('game', 4) * unit, 1), 渲染线程=round(game.read('render', 4) * unit, 1),
                      显卡占用=sorted(use)[len(use) // 2] if use else None)
        self.results.append(result); say(result)

    def shot(self, name):
        """拍到就往下走，不等文件写完：硬盘忙的时候，写一张要一分多钟。"""
        base, again = name, 1
        while name in self.names: again += 1; name = f'{base}-{again}'      # 名字用过就加编号，循环里也能截图
        self.names.add(name); path = f'{self.folder}/{name}.png'
        def snap():
            front, window = windows(self.game.pid)
            if front == self.game.pid: self.game.front = True
            if window: capture(window, path)
            if not os.path.exists(path): say('没截到：', name)
        thread = threading.Thread(target=snap, daemon=True); self.shots.append(thread); thread.start()
        self.game.run_for(.8)
        while thread.is_alive() and not os.path.exists(path): self.game.run_for(.2)

    def play(self, steps):
        game = self.game
        for what, *rest in steps:
            if what == 'down': game.at_tick(game.focus(), *(game.key(name, True) for name in rest))
            elif what == 'up': game.at_tick(*(game.key(name, False) for name in rest))
            elif what == 'tap': game.at_tick(game.focus(), game.key(rest[0], True)); game.run_for(.08); game.at_tick(game.key(rest[0], False))
            elif what == 'cmd': game.at_tick(*(game.command(line) for line in rest))
            elif what == 'wait': game.run_for(rest[0])
            elif what == 'shot': self.shot(rest[0])
            elif what == 'meas': self.measure(*rest)
            elif what == 'say': say(*rest)
            elif what == 'loop':
                for _ in range(rest[0]): self.play(rest[1])


def starter(options):
    """认得后台插件的启动文件。旧版不认得，会把游戏叫到最前面，不能用。"""
    for path in glob.glob(glob.escape(options.dir) + '/*.command'):
        with open(path, encoding='utf-8', errors='replace') as file:
            if '$BACKGROUND' in file.read(): return path


def mistakes(steps):
    """剧本里写错的键名和步骤。"""
    for what, *rest in steps:
        if what in ('down', 'up', 'tap'): yield from (f'没有 {name} 这个键' for name in rest if name not in KEYS)
        elif what == 'loop': yield from mistakes(rest[1])
        elif what not in ('wait', 'shot', 'meas', 'cmd', 'say'): yield f'没有 {what} 这种步骤'


def trouble(options, extra, plan):
    """跑不了的原因。都没问题就是 None。"""
    wrong = '，'.join(dict.fromkeys(mistakes(plan)))
    if wrong: return f'剧本写错了：{wrong}。能用的键：{" ".join(KEYS)}'
    if not os.path.exists(options.game):
        return f'没找到游戏：{options.game}。用 --dir 指到放着 play.command 和 app/ 的文件夹'
    if not options.no_fix and not starter(options):
        return '没找到能在后台跑的 play.command，请从仓库的 Tools/Mac 重新复制一份'
    if re.search(r'-fullscreen|setres\s+\d+x\d+w?f', ' '.join(extra) + json.dumps(plan), re.I):
        return '后台只能测窗口模式，请去掉全屏的参数或命令'
    allowed = ctypes.CDLL('/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics').CGPreflightScreenCaptureAccess
    allowed.restype = ctypes.c_bool
    if not allowed():
        return '没有录屏权限，看不到画面就没法跑。请到 系统设置 > 隐私与安全性 > 录屏 里打开运行这个脚本的程序，再重开它'


def permitted(options):
    """先拿一个自己编的小程序试连调试器。系统要是弹框问密码，趁现在问，免得游戏开着、占着显卡干等。"""
    small = f'{options.dir}/playtest/small'
    sp.run(['xcrun', 'clang', '-x', 'c', '-', '-o', small], input=b'#include <unistd.h>\nint main(void) { sleep(600); }\n', check=True)
    child = sp.Popen([small])
    try:
        return 'detached' in sp.run(['xcrun', 'lldb', '--no-lldbinit', '--batch', '-p', str(child.pid), '-o', 'detach'],
                                    stdin=sp.DEVNULL, capture_output=True, text=True, timeout=120).stdout
    except sp.TimeoutExpired: return False
    finally: child.kill(); child.wait(); os.remove(small)


def launch(options, folder, extra):
    """编好后台插件，打开游戏。返回以后要调用 settle。"""
    plugin = f'{options.dir}/playtest/background.dylib'
    sp.run(['xcrun', 'clang', '-dynamiclib', '-fobjc-arc', '-framework', 'Cocoa', '-o', plugin,
            os.path.dirname(os.path.abspath(__file__)) + '/background.m'], check=True)
    env = {name: value for name, value in os.environ.items() if name != 'PYTHONPATH'}
    if options.hud: env['MTL_HUD_ENABLED'] = '1'
    if options.no_fix:                              # 绕过 play.command，用一套空的设置
        home = folder + '/home'; os.makedirs(home + '/Library/Preferences', exist_ok=True)
        env.update(CFFIXED_USER_HOME=home, DYLD_INSERT_LIBRARIES=plugin)
        command = [options.game, '-neverfirst', f'-UserDir={folder}/user', '-windowed', '-ResX=1280', '-ResY=720']
    else:
        env['BACKGROUND'] = plugin
        command = ['/bin/zsh', starter(options)]
    busy.append(0)                                  # 打开到一半被叫停，会留下一个没人管的游戏
    # -muteaudio 在正式版里不起作用，要用 -nosound
    return sp.Popen(command + ['-nosound'] + extra, env=env, stdin=sp.DEVNULL, stdout=open(folder + '/output.txt', 'wb'),
                    stderr=sp.STDOUT, start_new_session=True)


def game_pid(child):
    """只认自己打开的那一个：经过 play.command 时是它的子进程，直接打开时就是它自己。没有就是 0。"""
    found = run('pgrep', '-x', '-P', str(child.pid), NAME)
    if found: return int(found)
    return child.pid if str(child.pid) in run('pgrep', '-x', NAME).split() else 0


def why(options, folder, child):
    """游戏没打开就退出了，把找得到的原因都写出来。"""
    text = ''
    for path in [folder + '/output.txt'] + ([] if options.no_fix else [options.dir + '/logs/last.txt']):
        if os.path.exists(path):
            with open(path, errors='replace') as file: text += file.read()
    alerts = [line for line in text.splitlines() if line.startswith('background: alert:')]
    return '\n'.join([f'没打开（代码 {child.returncode}）'] + alerts + [text[-600:].strip(),
                     '要是闪退，崩在哪里看系统的报告：~/Library/Logs/DiagnosticReports 里最新的 GulfPrototype，过几秒才有'])


def wait_for_city(options, child, folder, limit=600):
    """读图时是黑屏，等到画面亮起来，返回游戏的进程号。平时半分钟，硬盘慢又没有缓存时要四五分钟。"""
    begin, path, seen, missed, lit = time.time(), folder + '/loading.png', False, 0, None
    while time.time() - begin < limit:
        if child.poll() is not None: raise Stop(why(options, folder, child))
        pid = game_pid(child)
        front, window = windows(pid) if pid else (0, 0)
        if pid and front == pid: raise Stop('游戏跑到最前面了，马上停掉')
        if window and time.time() - begin > 10:
            if os.path.exists(path): os.remove(path)
            capture(window, path); seen = True
            missed = 0 if os.path.exists(path) else missed + 1
            if missed >= 10: raise Stop('连着十次截不到游戏窗口')
            now = colours(path)
            if not now or sum(now) / len(now) <= 25: lit = None                 # 还是黑的
            elif not lit: lit = time.time(), now
            # 读图途中画面偶尔会亮一下又黑回去，碰到过。所以要亮够三秒，画面还得在动，才算进城
            elif time.time() - lit[0] > 3 and now != lit[1]:
                os.remove(path); say(f'进城了，用了 {time.time() - begin:.0f} 秒'); return pid
        time.sleep(.5)
    raise Stop('等了太久，画面还是黑的' if seen else '等了太久，游戏窗口一直没出来')


def close(child, game):
    """先请它正常退出，25 秒还不走再强行结束。按进程组关，不会碰到用户自己打开的游戏。关掉了返回 True。"""
    if game and game.process.IsValid():
        if game.crash: game.process.Kill()          # 崩了就直接结束，不让系统再写一份闪退报告
        else: game.process.Detach()
    for how in (signal.SIGTERM, signal.SIGKILL):
        try: os.killpg(child.pid, how)
        except OSError: pass
        end = time.time() + 25
        while time.time() < end:
            child.poll()                            # 收掉已经结束的 zsh
            if not run('pgrep', '-g', str(child.pid)): return True
            time.sleep(.2)


def take(lock):
    """排队等显卡，建好目录就返回，返回以后要调用 settle。别人的锁不会自动删，只说清楚在等谁。"""
    told = False
    while True:
        busy.append(0)
        try: os.mkdir(lock); return
        except FileExistsError: settle()
        if not told:
            try:
                with open(lock + '/owner') as file: owner = file.read().strip()
            except OSError: owner = '没写是谁'
            say(f'显卡有人在用（{owner}），排队等。确认那个程序已经不在了，再手动删掉 {lock}'); told = True
        time.sleep(.2)


def give(lock):
    try: os.remove(lock + '/owner')
    except FileNotFoundError: pass
    os.rmdir(lock)


def main():
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument('plan', nargs='?'); parser.add_argument('--lock')
    parser.add_argument('--dir', default=os.path.dirname(os.path.abspath(__file__)))
    parser.add_argument('--no-fix', action='store_true'); parser.add_argument('--hud', action='store_true')
    options, extra = parser.parse_known_args()
    if not options.plan: print(__doc__); return 0
    if options.plan not in PLANS and not os.path.exists(options.plan): say(f'没有这个剧本：{options.plan}'); return 2
    options.dir = os.path.abspath(options.dir); options.game = f'{options.dir}/app/Palm Heat.app/Contents/MacOS/{NAME}'
    plan = PLANS.get(options.plan) or json.load(open(options.plan))
    wrong = trouble(options, extra, plan)
    if wrong: say(wrong); return 2

    folder = f'{options.dir}/playtest/' + os.path.splitext(os.path.basename(options.plan))[0] + ('-nofix' if options.no_fix else '')
    os.makedirs(folder, exist_ok=True)
    symbols = {line.split()[-1]: int(line.split()[0], 16) for line in run('nm', options.game).splitlines() if line.split()[-1] in SYMBOLS.values()}
    symbols = {name: symbols[symbol] for name, symbol in SYMBOLS.items()}

    signals = [name for name in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP) if signal.getsignal(name) != signal.SIG_IGN]      # nohup 会忽略 SIGHUP，不去改它
    for name in signals: signal.signal(name, stop)  # 被中途停掉、终端被关掉时，也要收尾
    held = child = game = player = None; code = 1
    try:
        if options.lock:
            take(options.lock); held = True; settle()
            with open(options.lock + '/owner', 'w') as file: file.write(f'Palm Heat playtest pid={os.getpid()} {time.strftime("%m-%d %H:%M:%S")}\n')
        if run('pgrep', '-x', NAME): raise Stop('游戏已经开着了，这次不跑', 2)
        if 'disabled' in run('DevToolsSecurity', '-status'):
            say('系统可能弹框要你的密码，十小时内输过就不会弹')
            if not permitted(options): raise Stop('调试器用不了：密码框没有同意，或者两分钟没人理', 2)
        for old in glob.glob(glob.escape(folder) + '/*.png') + [folder + '/result.json'] + ([] if options.no_fix else [options.dir + '/logs/last.txt']):
            if os.path.exists(old): os.remove(old)  # 上一次的结果，免得混在一起
        child = launch(options, folder, extra); settle(); say('打开了，在后台读图')
        game = Game(wait_for_city(options, child, folder), symbols); player = Player(game, folder)
        say('连上了，防闪退设置', '已生效' if game.fixed() else '没有生效'); begin = time.time()
        player.play(plan); say(f'剧本跑完，{time.time() - begin:.0f} 秒没有崩溃'); code = 0
    except Stop as reason:
        say(reason); code = reason.code
    finally:
        for name in signals: signal.signal(name, signal.SIG_IGN)
        try:
            if child:
                say('正在关游戏')
                if close(child, game): say('关好了')
                else: say('游戏没关掉，请在终端执行：pkill -9 -x ' + NAME); code = code or 1
        finally:
            if held: give(options.lock)
        if player:
            for thread in player.shots: thread.join(120)
            with open(folder + '/result.json', 'w') as file: json.dump(dict(结果=player.results, 崩溃=game.crash), file, ensure_ascii=False, indent=1)
    return code


if __name__ == '__main__': sys.exit(main())
