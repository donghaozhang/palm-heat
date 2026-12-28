# 店里的陈列和店门

`UPalmShopDepth`（`Source/GulfPrototype/PalmShopDepth.*`）给海滨大道靠陆地一侧、底层有大玻璃的店面加两样东西：

- **店里**：有材质的地面、最里面有颜色和内容的墙、中间的吧台或货架、桌椅、吊灯，窗后还有一排矮台陈列。三种店轮着来，相邻两家不会一样：咖啡吧（Tidepool）、冲浪用品（Salt Line）、礼品（Shell & Stamp）。门口摆着椅子的门面优先做成咖啡吧。
- **店门**：加厚的门框、横梁、门槛、踢脚板、竖把手、营业时间牌和窗里的 OPEN 灯牌。

地图原有的墙、地、顶、灯都留着。新加的东西没有碰撞，门洞往里 1.65 米、两侧各多留 34 厘米不放落地的东西。

## 怎么知道摆在哪里

仓库里没有地图数据表。地图到齐、新的底层门面装好以后现量：

1. 按包围盒和通用词（glass、door、chair）认出朝街的玻璃、门扇、椅子、墙和平的地面、顶面。
2. 从每块玻璃往里量：深度取七条线的中位数，左右取四个深度里最近的墙，再量地面和顶高。太浅、太矮的不做。
3. `PalmShopPlan.h` 按量出来的房间排布，不依赖引擎，可以用 `Tools/ShopDepth/plan.cpp` 单独试。
4. 落地的东西先查下面有没有地、会不会撞上看得见的实物，不行就跳过。要是一家店里四成以上都“撞”，多半是整块的粗碰撞盒挡住了整间屋，这时按量到的墙照摆。

## 灯光

没有加动态灯。灯罩、灯带和灯牌用自发光，店里其他东西带一点暖色微光；天越黑越亮，白天很弱。

| 开关 | 默认 | 作用 |
|---|---|---|
| `palm.ShopDepth` | 1 | 0 = 全部撤掉，照原样；随时可切换 |
| `palm.ShopDepth.Glow` | 1 | 店里暖光的倍数，0～4，随时可调 |

日志看 `PALM_SHOP_DEPTH`（几家店、几件、几种形状、三角形数、跳过几件、没有房间可做的玻璃几处、几扇门、用时），`PALM_SHOP_DEPTH_AT` 每家店一行。少了 `Resources/PalmDetail/ShopDepth/` 里的任何一个文件，就整套不出现，店里照旧。

## 文件和工具

- `Shop.phs`：45 种形状，格式和沿街道具的 `Kit.phs` 相同；每种形状一个合批的实例部件。
- `Shop_col.jpg`（2048）、`Shop_nor.jpg`、`Shop_arm.jpg`（各 1024）：所有形状共用的一张图集。
- 重做图集：`python3 Tools/ShopDepth/atlas.py Resources/PalmDetail Resources/PalmDetail/ShopDepth`；重做形状：`python3 Tools/ShopDepth/kit.py Resources/PalmDetail/ShopDepth`。需要 numpy 和 Pillow。形状的顺序和 `PalmShopPlan.h` 里的 `EShape` 必须一致。

## 素材来源

图集里的木纹取自 [Fine Grained Wood](https://polyhaven.com/a/fine_grained_wood)，作者 Rob Tuytel，**CC0**，用的是仓库里已有的那份。其余图案和全部形状都由上面两个脚本画出；店名是自己编的。文字用系统字体画成图片，没有附带字体文件。
