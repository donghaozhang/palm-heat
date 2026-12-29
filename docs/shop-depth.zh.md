# 店里的陈列和店门

`UPalmShopDepth`（`Source/GulfPrototype/PalmShopDepth.*`）给海滨大道靠陆地一侧、底层有大玻璃的店面加两样东西：

- **店里**：地面、墙、灯、主要陈列和橱窗前景，每一类店各有一套，隔着马路就能认出来。
- **店门**：加厚的门框、横梁、门槛、踢脚板、竖把手、营业时间牌和窗里的 OPEN 灯牌。

地图原有的墙、地、顶、灯都留着。新加的东西没有碰撞。

## 七类店

|类|自编店名|地面和墙|主要陈列|灯光|橱窗前景|
|---|---|---|---|---|---|
|咖啡吧|Tidepool|米绿格砖、木条墙|吧台、酒柜、桌椅|暖黄吊灯|点心台|
|冲浪用品|Salt Line|橡木地、浅蓝扣板|冲浪板、衣架、T 恤墙|日光色长灯|球、毛巾、草帽|
|礼品|Shell & Stamp|橡木地、海绿竖砖|珊瑚色格架、展台|暖黄吊灯|陶器、礼盒|
|唱片|Flipside Cay|深木地、深紫木板墙|唱片墙、翻找柜|玫瑰色微光、霓虹唱片|音箱、唱机、唱片箱|
|花店|Fern & Tide|陶土方砖、浅绿墙配白花格|花架、盆栽墙、吊兰|日光色长灯|六桶鲜花|
|面包房|Crumb Harbor|奶油和蜜色斜格砖、白瓷砖|面包架、玻璃点心柜|暖黄吊灯和层板灯|面包筐、三层蛋糕、格子布|
|理发店|Captain's Cut|黑白格砖、酒红墙裙加浅蓝扣板|镜台、一圈灯泡、红皮转椅|日光色长灯|发光的三色转柱、价目牌、瓶子|

## 怎么分

1. 全街只有一家咖啡吧：门两侧都有窗的那家；有好几家时，取门外椅子最多的。
2. 其余的看门面：窄窗、普通窗、门、长窗各有合适的行当；整条街已经有过的往后排；**和隔壁相同的不选**。
3. 没有随机数，只看量出来的门面，所以同一家店每次都一样。

## 共用一间大厅的店

有几处门面其实通向同一间大厅。两家玻璃的正中间加一道隔墙，各刷各的墙面；大厅更深的地方由店自己的后墙收住。凸窗、墙垛、朝小街的窗和店里别的门逐米量过：墙面跟着墙走，窗不糊，门前留空。

## 不堵门

- 门洞往里 1.65 米、两侧各多留 34 厘米不放落地的东西，再往里留一条 1.6 米以上的走道。
- 橱窗台离玻璃约 30 厘米；有门的店用小一号的台子，离门洞半米以上，门扇能开到底。
- 只有灯、招牌和吊兰挂在头顶以上。

## 怎么知道摆在哪里

仓库里没有地图数据表。地图到齐、新的底层门面装好以后现量：

1. 按包围盒和通用词（glass、door、chair）认出朝街的玻璃、门扇、椅子、墙和平的地面、顶面。
2. 从每块玻璃往里量：深度取七条线的中位数，左右取四个深度里最近的墙，再量地面和顶高。太浅、太矮的不做。
3. `PalmShopPlan.h` 负责归并门面、分类、隔墙和排布，不依赖引擎；游戏和 `Tools/ShopDepth/plan.cpp` 用的是同一份代码。
4. 落地的东西先查下面有没有地、会不会撞上看得见的实物，不行就跳过。整间大小的外壳（转角件）不算实物。

## 陈列不重样

T 恤墙、礼品格架、唱片墙、唱片箱和面包架各另有两种摆法：同类的放在一起，留出卖掉的空位，朝向略有差别，货品脚下带一圈暗影。同一家店里几种摆法轮流用。它们占的地方不超过原来那一种，`plan.cpp` 会逐个核对，所以走道、门洞的结论照样成立。价签、营业时间牌、OPEN 牌、店招和价目牌的抬头都是中英文。每家店的地上还有一张软影，托住落地的家具，柜台上的收银机、咖啡机和糕点柜，酒柜、花架、理发台、桌子和橱窗台上的货，脚下也有，都在同一张网格里，不多绘制；货的位置由 `Tools/ShopDepth/feet.py` 从形状包量出，写进 `PalmShopFeet.inl`，改了 `kit.py` 要重跑一次（`feet.py Resources/PalmDetail/ShopDepth Source/GulfPrototype`）；它只变暗，不投影，和收银机这类小件同一档（52 米，乘画质的距离倍率）外不画。

## 灯光

没有加动态灯。灯罩、灯带和灯牌用自发光；店里其他东西带一点微光，分暖黄、日光、玫瑰三种，天越黑越亮，白天很弱。

|开关|默认|作用|
|---|---|---|
|`palm.ShopDepth`|1|0 = **全部撤掉，恢复成地图原来的样子**；随时可切换|
|`palm.ShopDepth.Kinds`|1|0 = 恢复成只有咖啡吧、冲浪、礼品三类轮着来的排布；随时可切换|
|`palm.ShopDepth.Stock`|1|0 = 恢复成每种陈列只有一种摆法、只有英文牌子、地上没有软影；随时可切换|
|`palm.ShopDepth.Glow`|1|店里灯光的倍数，0～4，随时可调|

日志看 `PALM_SHOP_DEPTH`（几家店、七类各几家、几件、几种形状、三角形数、跳过几件、几扇门，again 有几件换了摆法，words 换上几块中英文牌子，shades 几张地面软影，用时），`PALM_SHOP_DEPTH_AT` 每家店一行（ours 几面隔墙，sides 量到几米侧墙，keep 几处别的门前留空，seats 门外几把椅子；kind：0 咖啡吧、1 冲浪、2 礼品、3 唱片、4 花店、5 面包房、6 理发店）。少了 `Resources/PalmDetail/ShopDepth/` 里最早的五个文件中的任何一个，就整套不出现，店里照旧；只少 `Restock.phs` 或 `Shop_zh.jpg`，就用原来的摆法或英文牌子。

## 文件和工具

- `Shop.phs`：最早的 45 种形状；`Kinds.phs`：七类店新加的 28 种；`Restock.phs`：五种陈列的另外两种摆法，共 10 个。格式和沿街道具的 `Kit.phs` 相同，每种形状一个合批的实例部件。
- `Shop_col.jpg`（2048）、`Shop_nor.jpg`、`Shop_arm.jpg`（各 1024）：所有形状共用的一张图集。
- `Shop_zh.jpg`（1024 × 1216）：中英文牌子，读进来时盖在图集原有的英文格子上，不多占显存。
- 重做图集：`python3 Tools/ShopDepth/atlas.py Resources/PalmDetail Resources/PalmDetail/ShopDepth path/to/fonts` 只画 `Shop_zh.jpg`，另加 `--base` 用同一组开源字体重画三张基础图，字形会与旧版有所不同；重做形状：`python3 Tools/ShopDepth/kit.py Resources/PalmDetail/ShopDepth`。需要 numpy 和 Pillow。形状的顺序和 `PalmShopPlan.h` 里的 `EShape` 必须一致。
- 检查排布：编译 `Tools/ShopDepth/plan.cpp`（用法写在文件开头），喂给它墙、地、玻璃、门扇的包围盒，每家店打印类别、件数、离玻璃和门洞最近的距离、走道能过多宽的人，再列出穿玻璃、穿墙、穿顶、挡门、互相穿插、伸进隔壁的件；一件都没有才返回 0。

## 素材来源

`Shop_zh.jpg` 的文字用开源字体画成图片，都按 [SIL Open Font License 1.1](https://openfontlicense.org) 使用；仓库里没有字体文件，重画时自备，放在一个文件夹里：

|字体文件|用在|SHA-256 前 16 位|
|---|---|---|
|`NotoSansSC-VariableFont_wght.ttf`（Noto Sans SC 2.004-H2）|中文|`e80613a35583f59b`|
|`Inter-VariableFont_opsz,wght.ttf`（Inter 4.001）|英文|`0be2399ea925f1f8`|
|`DancingScript.ttf`（Dancing Script 2.001）|手写的店名|`21808625578fe8d8`|
|`NotoSerifSC-VariableFont_wght.ttf`（Noto Serif SC 2.003-H1）|BARBER|`e553aa4a7eb6e45b`|

版权：Noto Sans SC © 2014-2021 Adobe；Noto Serif SC © 2017-2024 Adobe；Inter © 2016 The Inter Project Authors；Dancing Script © 2016 The Dancing Script Project Authors。画成的图片不是字体，不受该许可证约束；谁把字体文件一起分发，要附上许可证原文。

图集里的木纹取自 [Fine Grained Wood](https://polyhaven.com/a/fine_grained_wood)，作者 Rob Tuytel，**CC0**，用的是仓库里已有的那份。店名和唱片名均为虚构。除下述封面外，其余图案和全部形状由上面两个脚本生成。三张基础图（`Shop_col.jpg`、`Shop_nor.jpg`、`Shop_arm.jpg`）的文字是用 macOS 系统字体画的，没有附带字体文件。

### Flipside Cay 唱片封套

两家唱片店的墙架、翻找箱和橱窗共用八款原创封面。画面用 OpenAI 图像生成工具为游戏制作，按原来的专辑顺序打包进 `Tools/ShopDepth/sleeves.png`。从左到右依次为 Sun Combo、Night Tide、Pink Motel、Two Tone、Low Water、Red Car、Palmistry 和 Late Show。

重建基础图集时，`atlas.py --base` 从脚本同目录读取这张 1024 × 128 的 RGB 图，每款占 128 × 128 像素，写入 `Shop_col.jpg` 向右偏移 768 像素、向下偏移 1408 像素处的横排。该区域不与双语标牌重叠。游戏仍只加载原有图集。封套正面沿用 `kit.py` 每边内收一像素的取样范围，纸面粗糙度和陈列几何保持原样。
