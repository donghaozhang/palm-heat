# 07 号坦克试验台

[幻想起点 自由之路](club.zh.md)门口的红沙袋旁边停着一辆 Mantis 07。它固定在台座上，供玩家用豆橛子练习挥击和观察金属断面。它没有驾驶位，也不能开火。

## 用左键试打

- **直接上手**　打开新版本时加 `-PalmPlay -PalmStarterKit -PalmMantisStart`。角色站在装甲侧面，手里已经拿着豆橛子。这个入口不扣钱，也不替你出手。
- **正常游玩**　按 **M** 找棕榈公园旁的橙色菱形。到柜台按 **F**，按 **N** 选择豆橛子，按 **E** 花 8 元购买，按 **F** 装备并退出。出门左转，走过红沙袋，找炮塔上的白色 07。
- **打中装甲**　面对两条橙线中间的侧甲，靠近至约一米半。按一次鼠标左键。想近看可以按 **V** 切换人称。挥空时先调整朝向和距离。出手中途按 **N** 收起会取消打击。
- **再来一次**　等两半车身落稳、提示出现后，拿着豆橛子在台边按 **F**。如果提示退出裂缝，先退一步再复位。车身已裂开时继续挥击不会重复触发分离。

`-NoMantis` 单独关闭坦克和试打入口，店铺与红沙袋仍然可用。`-NoTideArms` 关闭整个店铺。正常开局无需使用试打参数。

## 近看三个位置

1. 侧裙中间的橙色斜线夹着命中位置。裂纹从侧甲向上、下两端扩展，穿过转盘、炮塔顶部和履带。断口两边的轮廓来自同一组采样。底漆、露出的钢边和侧向细纹位于不同深度。
2. 车体开始分离后，三组长度不同的线束依次拉紧、断开。黑色护套和露铜的断头随车身运动，每组只触发一次火星。绕到斜侧面还能看见金属肋、接头和断管。
3. 最后两半都落回台面。正侧面击中时，后半向后滑 19 厘米，前半向前滑 24 厘米。若玩家站在车头或车尾，对应端留在原位，另一端承担 43 厘米的位移。这是两半的总位移，局部缝宽会随锯齿和翻边改变。

## 模型与运行时

`Tools/Vehicles/mantis.py` 生成 `Resources/PalmDetail/Mantis07.phr`。文件含 24 组网格，其中 4 组是远景替换件。近景完整车体连同台座共 83,961 个三角面，远景 16,638 个。断面另外使用 38,314 个三角面。网格加载器会检查体积、校验值、索引、法线和远景面数。资源缺失或校验失败时，原有店铺与沙袋保留。

`PalmMelee.cpp` 在原动作的命中帧先找近战候选目标。`PalmRiftTank.cpp` 再从手腕沿豆橛子的方向做窄范围碰撞检测。先撞上其他物体、空手、距离过远或背向坦克都不会触发开裂。界面上的朝向提示只用于引导。

第三人称挥击时，`PalmBean.cpp` 根据手腕到钢板的距离，让八节豆荚弯成连续的弧。末端留出豆荚本身的厚度，并用各节网格的顶点检查它在命中平面前的余量。车头下沿有突出的斜甲，若向上弯会撞到它，豆荚就往侧下方让开。两个牵引环各有独立的碰撞形状，覆盖两只支脚和向外折的握杆，环下留有空隙。第一人称使用独立的近景模型，红沙袋也保留原有的受击方式。

`PalmRiftFX.cpp` 使用游戏内时间，让六段发热边缘、金属声、碎屑和落地冲击跟随同一次接触。`PalmRiftLoom.h` 按每秒 180 个子步推进受长度约束的线束。端点和车壳使用同一组支点与运动曲线。冷却后停止更新，复位时隐藏碎屑、护套和断丝。

## 可重复检查

从仓库根目录执行。模型工具需要 Python 3 和 NumPy。把 `CAPTURE` 指向本次检查的输出目录，`GAME` 指向有海滨地图与相应内容的 Development 版可执行文件。

```sh
mkdir -p "$CAPTURE"
python3 -B Tools/Vehicles/mantis.py verify
python3 -B -m unittest discover -s Tools/Vehicles -p 'test_mantis.py'
clang++ -std=c++20 -I Source/GulfPrototype Tools/Playtest/mantis_loom.cpp -o "$CAPTURE/loom"
"$CAPTURE/loom"

test_mantis_scene() {
  local script="$1" mode="$2" out
  shift 2
  out="$CAPTURE/$script"
  mkdir "$out" || return 1
  "$GAME" -AgentMode -nosound -windowed -ResX=1920 -ResY=1080 \
    -PalmLang=zh -PalmPlay -PalmStarterKit -PalmClips=1 \
    -UseFixedTimeStep -FPS=30 -DP=MacFull -FixedSeed -PalmTrafficCount=0 \
    -PalmPlaytest="$PWD/Tools/Playtest/$script.txt" -PalmPlaytestOut="$out" \
    -PalmPlaytestQuit=3 -abslog="$out/game.log" -UserDir="$out/user/" "$@" || return 1
  python3 -B Tools/Playtest/check_mantis.py "$mode" "$out/game.log"
}
test_mantis_scene mantis-practice practice -PalmMantisStart
test_mantis_scene armory-mantis controls
```

`practice` 只用左键和 **F** 连续试打两次。`controls` 从柜台购买开始，检查空手、挥空、取消、二次命中、反侧、车头、车尾、斜击、第一人称与红沙袋。检查器会核对安装的模型、有效出手序号、裂纹到达的时间、线束断裂次序、总位移和复位次数。第三人称还会把同一帧的 `PALM_RIFT contact`、`PALM_BEAN plant` 和 `PALM_BEAN pose` 对起来，检查八节是否都可见、豆荚末端是否靠近命中点。`face` 和 `inward` 记录弯曲动作实际遇到的平面，跟判定命中的细探针分开核对。车头这一下应当先碰到牵引环，如果直接落在后面的装甲板上，检查就会报错。`gap` 在 `plant` 中指豆荚表面到碰撞平面的余量，在 `settled` 中才是两半车身的总位移，单位都是厘米。另看截图确认手势、断口与镜头遮挡。固定时间步长用于复现，不能用来推断实时帧率。
