# 路面、路沿与草边的近景

`PalmRoadWear` 画的是整条街的旧，一点有四到八厘米；`PalmRoadDetail` 补的是蹲下来才看得见的部分，一点两三毫米，只在镜头周围五十米内出现，再远就淡掉。

| 部分 | 内容 |
|---|---|
| 沥青 | 露出的石子、掉了石子的小坑、细裂纹，两米一块接着铺 |
| 路面痕迹 | 补丁和封边的沥青、龟裂、油渍、带浮土的长裂缝，按街道位置固定，每次都在老地方 |
| 路沿 | 崩掉的边角、磨薄的漆、轮胎擦痕、雨水带下的脏，墙根一道最暗的积灰，沟里的沙和落叶，两米一道石缝 |
| 草边 | 步道后面若是草地或沙地，沙土和草会盖过边线，散几根在砖上 |
| 步道 | 砖缝的凹凸加深 |

路沿是一张斜着投下来的贴花（向步道倾 35 度），这样石头的立面也分得到画面；法线图里按每一处石面的朝向补了这个角度。全部排在雨水和积水下面，下雨时跟着变湿、变暗。

## 轮迹、灌缝和井盖

这三样由 `PalmRoadWear` 画，位置跟着车道走，每次都在老地方，不是循环贴图。

| 部分 | 内容 |
|---|---|
| 轮迹 | 每条车道两道，中心相距 1.5～1.7 米，比路面略暗、略光滑；左右两道各有自己的宽窄和深浅，慢慢变；有的路段外侧多一道货车双胎的浅痕；中间是油渍带。刹车等灯和起步的地方更重，靠边停车的地方偶尔有拐进去的浅痕 |
| 灌缝 | 补丁四边和裂缝里的黑沥青，补丁边宽 3～6 厘米，有脱落的断口，也有一侧溢出来的地方，锯口在角上多走几厘米 |
| 井盖 | 每 40～70 米一个，全城一次排好，彼此至少隔 38 米；避开路口和路口前行人过街的一段、路沿、中线和地图自带的水洼。五种花纹（同心圈加凸点、菱形、方格、八瓣、编篮），大小、朝向、锈和磨损各不相同，轮迹压过的一侧磨亮；盖和框之间有细缝，外圈是方的或圆的一块新沥青 |

整条街的图一点约 7 厘米；镜头 28 米内，灌缝按 1 厘米一点再画一遍（每块 10 米长，最多 6 块），46 米内的井盖每个单独画一张（最多 6 个）。都带逐级缩小的图，再按距离淡出，远处不闪。车速超过每秒 15 米时不再新画。它们全是贴花，不加三角形，不碰碰撞，排在地图水洼和雨水的下面，下雨时粗糙度跟着路面一起降。

开关：`palm.RoadDetail.Tracks`、`palm.RoadDetail.Seams`、`palm.RoadDetail.Covers`，默认 1；0 是回到这次改之前的样子（浅而均匀的轮迹、粗细一致的灌缝、同一张图的井盖）。`palm.RoadDetail 0` 时三样也一起回到从前；`palm.RoadWear 0` 时整条街的旧化都没有。中途拨动会把附近的街重画一遍，要等几秒。画好后日志打一行 `PALM_ROADDETAIL which= streets= tracks= seams= covers= near_tiles= near_covers= next_cover=`，最后一项是离镜头最近的井盖坐标；`palm.RoadWear.Status` 随时可查。

## 其余的开关

`palm.RoadDetail 0` 全关；`palm.RoadDetail.Parts` 按数字相加选（1 石子、2 痕迹、4 路沿、8 草边、16 砖缝；这一项随地面上色一起生效，中途拨动要等下一次上色）；`palm.RoadDetail.Status` 打印现在挂了多少。缺哪张图，哪一部分就不出现。

## 图从哪里来

`Tools/Roads/road.py` 画成，形状由程序生成，颜色和质地取自 [Poly Haven](https://polyhaven.com/) 的扫描，许可为 [CC0](https://polyhaven.com/license)：

| 扫描 | 用处 | 脚本要的文件名 |
|---|---|---|
| [river_small_rocks](https://polyhaven.com/a/river_small_rocks) | 沥青石子、补丁、坑里的碎石 | `river_small_rocks_diff_2k`，下载时就是这个名字 |
| [gravelly_sand](https://polyhaven.com/a/gravelly_sand) | 沟里和草边的沙土 | `gravelly_sand_diff_2k`，下载时就是这个名字 |
| [hangar_concrete_floor](https://polyhaven.com/a/hangar_concrete_floor)（Dimitrios Savva） | 路沿崩开后露出的混凝土 | 把 `hangar_concrete_floor_diff_2k` 改名为 `T_HangarConcrete_BaseColor` |

扩展名不限，都取 2K 的颜色图。

重画：`python3 Tools/Roads/road.py 扫描所在文件夹 Resources/PalmDetail`
