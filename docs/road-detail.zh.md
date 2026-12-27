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

开关：`palm.RoadDetail 0` 全关；`palm.RoadDetail.Parts` 按数字相加选（1 石子、2 痕迹、4 路沿、8 草边、16 砖缝；这一项随地面上色一起生效，中途拨动要等下一次上色）；`palm.RoadDetail.Status` 打印现在挂了多少。缺哪张图，哪一部分就不出现。

## 图从哪里来

`Tools/Roads/road.py` 画成，形状由程序生成，颜色和质地取自 [Poly Haven](https://polyhaven.com/) 的扫描，许可为 [CC0](https://polyhaven.com/license)：

| 扫描 | 用处 | 脚本要的文件名 |
|---|---|---|
| [river_small_rocks](https://polyhaven.com/a/river_small_rocks) | 沥青石子、补丁、坑里的碎石 | `river_small_rocks_diff_2k`，下载时就是这个名字 |
| [gravelly_sand](https://polyhaven.com/a/gravelly_sand) | 沟里和草边的沙土 | `gravelly_sand_diff_2k`，下载时就是这个名字 |
| [hangar_concrete_floor](https://polyhaven.com/a/hangar_concrete_floor)（Dimitrios Savva） | 路沿崩开后露出的混凝土 | 把 `hangar_concrete_floor_diff_2k` 改名为 `T_HangarConcrete_BaseColor` |

扩展名不限，都取 2K 的颜色图。

重画：`python3 Tools/Roads/road.py 扫描所在文件夹 Resources/PalmDetail`
