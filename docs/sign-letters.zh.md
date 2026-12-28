# 立体店招

街上几家旅馆和小店的大店名，原来是一张贴在空中的平面图片：正午也亮着，没有厚度，也没有影子。现在换成有厚度的字，后面有横档、支臂、脚板，影子落在墙上。

## 两种做法

- **开口槽字**（原来画成霓虹管的那些）：深色铁皮做边，浅色底，里面一根玻璃管，管头弯回底板、套着黑色接头。白天玻璃是乳白色，不亮；天黑后管子发光，槽底靠近管子亮、角落暗（`Letters_glow.png` 说明每个字母里哪里亮）。
- **凸字招牌**（原来画成牌子的那些）：底板、四边压条、斜边凸字。底箱沿用原来的。

## 字从哪来

二十六个字母都是 `Tools/Signs/letters.py` 一笔一笔画出来的，不读任何字体文件。脚本把笔画变成轮廓、面和管子的走向，写成 `Resources/PalmDetail/Signs/Letters.phl`（两种粗细）和 `Letters_glow.png`。

```
python3 Tools/Signs/letters.py Resources/PalmDetail/Signs      # 需要 numpy
```

店名在 `Config/DefaultPalmBeachOursSigns.ini`，都是自编的。目前只有大写 A 到 Z；店名里出现别的字符，那一块就保持平面。

## 怎么决定装不装

位置沿用平面店名排好的地方，不写任何坐标。每一块都用射线问三件事：

1. 字前面 45 厘米内有没有东西（篷、灯、空调、柱子、没有碰撞的小物件）。有就依次往上、往下挪，还不行就不装。
2. 四个角和每个字母背后有没有墙。四角都有，就用支臂接到墙上，长短按量到的来，最长 75 厘米；墙上的窗套会让字往外让。
3. 没有墙，就看下面有没有檐口或屋顶（字立在篷沿上的那种），有就立脚、加斜撑；牌子还会看侧面有没有墙（伸出来的侧招）。

三样都没有，就不装，平面店名照旧。装上的那一块，平面图片会盖住，不会叠成两层。

## 开关

|开关|默认|作用|
|---|---|---|
|`palm.SignLetters`|1|0＝全部拆掉，回到平面店名|
|`palm.SignLetters.Night`|1|天黑后的亮度倍数；0＝一直不亮|
|`palm.SignLetters.Hold`|1|0＝不问有没有墙、有没有遮挡，照位置直接装（只用来对比）|

昼夜跟着街上别的霓虹管走：白天的光线下关着，入夜按 0.45 到 1 倍渐亮，开灯时一块接一块，先闪几下。没有加任何真灯；墙上的光晕是发光卡片，湿路面的倒影沿用原来的登记。

## 日志

```
PALM_SIGN_LETTERS files=1/1 faces= put= (wall= ledge= side= moved=) left_flat= (small= no_letter= no_hold= blocked=) letters= tris= …
PALM_SIGN_LETTERS_ROW id= words= how= form= cap= deep= lift= out= arms= braces= longest= behind= tris=
```

`how`：wall 墙装、ledge 立在檐口、side 侧挂；small 太小、no_letter 有画不了的字、no_hold 没有可以固定的地方、blocked 前面有东西，这四种保持平面。`behind=6/8` 表示八个字母里有六个背后量到了墙。
