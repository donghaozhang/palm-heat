#!/bin/zsh
# 双击启动 Palm Heat。这个文件要和 app 文件夹放在一起，Palm Heat.app 放在 app 里面。
# 想改画面，改下面三行，存好再打开。在游戏的“设置”里改过清晰度或帧数上限的话，以那里的为准。
SIZE=1920x1080   # 窗口大小
SHARP=50         # 内部清晰度（%）。越大越清楚也越慢，调到 60，开车时就跟不上 30 帧了
FPS=30           # 帧率上限，0 是不限。不限时平均 35 帧左右，但每帧时长不匀，看着会抖

# 留在这个文件夹里的：设置（home/、user/）和运行记录（logs/）。
# 系统写在本机硬盘、改不走的：显卡着色器缓存（几十到几百 MB）、窗口记录（几 KB）、闪退报告（每次约 0.1 MB）。
# 整个文件夹可以搬走；名字里别带英文逗号、右括号、$ 和双引号，引擎会读错存放位置。
D="${0:A:h}"; N=GulfPrototype-Mac-Shipping; A="$D/app/Palm Heat.app"; X="$A/Contents/MacOS/$N"
[ -x "$X" ] || { print -r -- "没找到游戏。请把 Palm Heat.app 放到这里（Put Palm Heat.app here）：$D/app/"; exit 1; }
[[ "$D" == *[,\)\$\"]* ]] && { print -r -- "请把文件夹改个名字，去掉英文逗号、右括号、\$ 和双引号，不然引擎会读错存放位置：$D"; exit 1; }
if pgrep -x "$N" >/dev/null; then echo "游戏已经开着了，点程序坞里的 Palm Heat 图标就能过去。程序坞里没有的话，是自动测试在后台跑，一般几分钟就完。要是一直不完，在终端执行 pkill -x $N 关掉它，再重新打开。"; exit 0; fi
H="$D/home/Library"; C="$H/Application Support/Epic/Unreal Engine/Engine/Config"; G="$D/user/Saved/Config/Mac"
mkdir -p "$C" "$G" "$H/Preferences" "$H/Caches" "$D/home/Documents" "$D/logs" || { echo "这个文件夹写不进去，看看硬盘是不是没接好：$D"; exit 1; }

# 两份设置每次启动都重写一遍，所以在游戏里切过全屏，下次打开还是窗口。只有游戏自己记的照旧：[PalmHeat. 开头的几段，里面是环境音量、语言这些。
V=$(awk '/^\[/{Ours=/^\[PalmHeat\./} Ours' "$G/GameUserSettings.ini" 2>/dev/null)
# 第一条是防闪退的，不能删：不加它，进城后人物一走动，不到一分钟就会闪退（实测）。
print -r -- "[/Script/Engine.GarbageCollectionSettings]
gc.MaxObjectsNotConsideredByGC=0

[SystemSettings]
r.ScreenPercentage=$SHARP
r.ViewDistanceScale=1
r.Shadow.Virtual.SMRT.RayCountDirectional=4
r.Shadow.Virtual.SMRT.SamplesPerRayDirectional=2" > "$C/UserEngine.ini"

print -r -- "[ScalabilityGroups]
sg.GlobalIlluminationQuality=1
sg.ReflectionQuality=2
sg.ShadowQuality=2
sg.EffectsQuality=2
sg.AntiAliasingQuality=2
sg.PostProcessQuality=3

[/Script/Engine.GameUserSettings]
Version=5
FullscreenMode=2
ResolutionSizeX=${SIZE%x*}
ResolutionSizeY=${SIZE#*x}
FrameRateLimit=$FPS${V:+

$V}" > "$G/GameUserSettings.ini"

echo "正在打开 Palm Heat。先是黑屏读图，半分钟到一分钟；第一次打开系统要先验证，可能要三四分钟。"
echo "退出：按 Esc，选“退出游戏”；Command-Q 也行。玩的时候别关这个终端窗口。"
export CFFIXED_USER_HOME="$D/home"
# 自动测试用：给了 BACKGROUND（后台插件的位置，见 playtest.py），游戏就一直待在后台，不抢屏幕。
# 平时玩则用正常优先级；不写这一句，zsh 会把放到后面的程序都降级，电脑忙的时候游戏先变慢。
if [ -n "$BACKGROUND" ]; then export DYLD_INSERT_LIBRARIES="$BACKGROUND"; else setopt no_bg_nice; fi
"$X" -neverfirst -UserDir="$D/user" "$@" >"$D/logs/last.txt" 2>&1 & P=$!

# 这样启动时窗口不会自己到最前面。等系统登记好这个程序，再把它叫到前面，最多试 15 次。
if [ -z "$BACKGROUND" ]; then
  for i in {1..500}; do kill -0 $P 2>/dev/null || break; lsappinfo find pid=$P 2>/dev/null | grep -q ASN && break; sleep 0.5; done
  for i in {1..15}; do
    kill -0 $P 2>/dev/null || break
    open "$A"; sleep 1
    lsappinfo info -only pid "$(lsappinfo front)" 2>/dev/null | grep -qE "pid\"? ?= ?$P( |\$)" && break
  done
fi
wait $P; R=$?
[ $R -eq 0 ] && echo "游戏已退出，这个窗口可以关了。" || echo "游戏不是正常退出的（代码 $R）。"
exit $R
