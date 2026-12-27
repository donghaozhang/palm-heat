# 幻想起点 自由之路

在海滨按 **M**，找棕榈公园旁的橙色菱形。沿步道上台阶，从正门走进店内。右手是三条射击道，左侧柜台可以交易。红色练习沙袋在店外草地上，靠近写着 RANGE 的窗户。

## 先试一下豆橛子

1. 靠近柜台按 **F**，再按 **N** 看第九件商品。镜头会转到红绳扎着的六根长豆角。
2. 按 **E** 花 8 元买一把。再按一次会显示已拥有，余额不变。按 **F** 拿在手上离开。只想关闭柜台时按 **Q**。
3. 出门走到红沙袋前，朝白圈按一下鼠标左键。沙袋中招时会晃动，屏幕显示命中次数。店内展示区禁止挥击。
4. 用 **N** 收起或取用，用 **V** 切换人称。按已有枪械的数字键可以切回枪。豆橛子不占枪位，也不消耗子弹。上车时会自动收起，下车后可以再按 **N** 取出。

想试试能劈开装甲的一击，出门左转走过红沙袋，找[07 号坦克试验台](mantis.zh.md)。拿着豆橛子靠近侧甲中间的橙色标记，对准车身按一下鼠标左键。等两半车身停稳后，按 **F** 可以再来一次。

普通开局带齐六种枪，豆橛子需要单独购买。启动时加 `-PalmStarterKit` 可从一把手枪和 120 元开始。购买记录、现金与练习分数属于本局，重新开局会重置。店铺未启用时保留普通开局。

## 柜台和靶场

| 选键 | 商品 | 首次购入 | 已有后的整份补给 |
| --- | --- | ---: | --- |
| 1 | 红隼 9 手枪 | 20 | 4 元补 12 发 |
| 2 | 主教 .357 左轮 | 32 | 5 元补 6 发 |
| 3 | 珊瑚冲锋枪 | 54 | 7 元补 24 发 |
| 4 | 浩劫步枪 | 76 | 9 元补 30 发 |
| 5 | 蛮力 12 霰弹枪 | 48 | 6 元补 5 发 |
| 6 | 号角火箭筒 | 98 | 18 元补 1 发 |
| G | 手雷 | 10 | 10 元补 1 枚 |
| Z | 防弹衣 | 20 | 20 元补 50 点护甲 |
| N | 豆橛子 | 8 | 本局可重复使用 |

新枪含一匣子弹和两匣备用弹。已有枪只增加备用弹。容量不足一整份时，收银台按可补数量折算并向上取整。满额、重复购买豆橛子或余额不足时不扣款。

在射击道内用 **1–5** 选枪，右键瞄准、左键试射、**R** 换弹。试射使用随身弹药。靶心 10 分，偏离中心分数递减，脱靶记一次尝试。沙袋的击中次数单独统计。

## 海滨试车

起点停车区多了三个车身改款，原车保留。走到驾驶门按 **F** 上下车。用 **W** 加速，**S** 刹车，**A** 和 **D** 转向。地图显示三辆车的位置提示。

| 车 | 原车型 | 看点 |
| --- | --- | --- |
| Solano LM | Meteora | 蓝白双条纹、车门上的 17 号、白色轮圈和固定高尾翼 |
| Cinder R | Scythe | 红车身、车顶进气口、背鳍、铜色轮圈和活动风刹 |
| Sable 88 | Vespera | 紫色楔形车身、四只方灯、渐变侧条和涡轮轮圈 |

三款车沿用原底盘和座舱。造型配件、车门随动件和轮圈独立制作。六份 `.phc` 文件在 `Resources/PalmDetail`，格式和验证方法见[车辆说明](../Tools/Vehicles/README.md)。加 `-NoTideCars` 可隐藏三款改型，加 `-NoTideArms` 可关闭店铺。两项可单独使用。

## 复测

从仓库根目录执行。将 `GAME` 指向带本项目内容的 Development 可执行文件，将 `CAPTURE` 指向空的输出目录。每个脚本另开一局。开发者用的固定时间步长便于比较同一动作，不能据此推断实际帧率。

```sh
mkdir -p "$CAPTURE"
clang++ -std=c++20 -I Source/GulfPrototype Tools/Playtest/armory_stock.cpp -o "$CAPTURE/stock"
"$CAPTURE/stock"

run_palm_club_test() {
  local script="$1" mode="$2" out
  shift 2
  out="$CAPTURE/$script"
  mkdir "$out" || return 1
  "$GAME" -AgentMode -nosound -windowed -ResX=1920 -ResY=1080 \
    -PalmClips=1 -UseFixedTimeStep -FPS=30 -DP=MacFull -FixedSeed -PalmTrafficCount=0 -PalmLang=zh \
    -PalmPlaytest="$PWD/Tools/Playtest/$script.txt" -PalmPlaytestOut="$out" -PalmPlaytestQuit=3 \
    -abslog="$out/game.log" -UserDir="$out/user/" "$@" || return 1
  python3 -B Tools/Playtest/check_club.py "$mode" "$out/game.log"
}
run_palm_club_test armory-bundle bundle -PalmStarterKit
run_palm_club_test armory-poor poor -PalmStarterKit
run_palm_club_test armory-reach reach -PalmStarterKit
run_palm_club_test armory-ride ride
run_palm_club_test armory-checkout checkout -PalmStarterKit
run_palm_club_test armory-inventory inventory
run_palm_club_test club-drive drive
```

- `bundle` 检查购买前的锁定、一次扣费、重复购买、切换装备和沙袋回位。预期第三人称命中三次，第一人称命中一次，另有一次挥空、一次中途收手。对照 `special`、`paid`、`touch`、`fp` 和 `intact` 截图核对中文、握姿和枪械余弹。
- `reach` 从 10 个位置试打，检查近身收肘、豆荚弯折、8 段连续可见，以及边缘挥空。对准沙袋中心站立时，81 至 215 厘米的 8 个测试位置应命中。228 和 241 厘米这两次应挥空。距离从角色中心量到沙袋中心。
- `ride` 带着豆橛子上 Solano LM，检查自动收起、车内不误触、下车重新拿出和切回手枪。
- `poor` 使余额只剩 2 元，检查购买被拒绝、持有标记不变。
- `checkout` 检查从店外走到柜台、轻装买枪、补给、试射与离店。`inventory` 检查八类常规装备和三条射击道。
- `drive` 核对三次上车、制动和下车，以及风刹升起和复位。检查 `club-park.txt` 生成的定点画面时可以在同样的天气下对照原车。

日志可验证购买、动作时机和计分。仍需看实机图检查灯牌、陈列、握持和运动中的遮挡。
