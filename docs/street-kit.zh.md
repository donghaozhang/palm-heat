# 沿街道具、海报和墙面旧痕

`UPalmStreetKit`（`Source/GulfPrototype/PalmStreetKit.*`）给海滨大道靠陆地一侧的店面加六样东西：

- **墙边的道具**：成组摆放（咖啡店门口、送货、设备、后厨、施工五种），每种形状一个合批的实例部件，共用一张 2048 图集。
- **海报和小贴纸**：贴在够高的空墙上；矮墙只有小贴纸。图案、店名、人名都是自己画的、编的。
- **墙面旧痕**：墙根泥点、墙顶和窗台下的雨痕、裂缝和潮斑，用的是 `PalmFrontStains` 那张图。
- **灰泥颗粒**：原墙材质的法线强度乘上 `palm.StreetKit.Grain`，颜色不变。换过颜色的房子已经有自己的材质，就直接在那份材质上调，撤掉时调回原值；遮阳篷同理。
- **布的遮阳篷**：布面换成有褶皱、接缝和织纹的法线，反光压到帆布的程度，条纹和颜色不变；和桌上圆伞共用一份材质的，篷子单独复制一份，圆伞不换；上端有雨痕，下沿有渍。
- **条纹板拼的长篷**（`PalmStreetCanvas.*`）：原来是一排斜放的平板，一条颜色一条白。上面盖一层真的布：两根椽子之间往下坠，绷角处有斜褶，绕过前杆后垂下一排圆边；每条一幅布，六种布幅随机挑、随机左右翻，相邻不同；褶皱、双道缝线、日晒褪色、下沿水渍画在贴图里。颜色跟着下面的板走，下雨变深。板子留着当里衬。

墙在哪里、有多高、是不是窗台，都是地图到齐以后用射线现量的，仓库里没有地图数据表。海报、裂缝和潮斑要九个点（四角、四边中点、中心）都落在同一面墙、同一种材质上，高低差不超过 0.9 厘米；不合格就在左右 1 米内换个地方，还不行就不贴。同一张海报 12 米内不重复。它们是贴在墙前 2 厘米的薄片，不是投影贴花。雨痕和泥点只铺在真有墙的地方，门洞不铺。道具按包围盒离墙至少 1.2 厘米，彼此不相交，挪不开就不放。

落点要同时满足：地面平、和墙根同高、不碰别的东西、不进行人的路。道具没有碰撞。

| 开关 | 默认 | 作用 |
|---|---|---|
| `palm.StreetKit` | 1 | 0 = 全部撤掉，照原样 |
| `palm.StreetKit.Dirt` | 1 | 墙面旧痕；0 = 不加（装的时候读一次） |
| `palm.StreetKit.Cloth` | 1 | 布的遮阳篷按帆布的样子反光；0 = 原来的布，比白纸还亮（开局是 1 才能随时切换） |
| `palm.StreetKit.Folds` | 0 | 1 = 原来的遮阳篷也换上褶皱的纹理。它隔一两个手掌就重复一次，长篷上看着像瓦片，所以默认不开；自己做的长篷本来就有真的褶皱 |
| `palm.StreetKit.Canopy` | 1 | 条纹长篷上的布；0 = 只有板子（开局是 1 才能随时切换） |
| `palm.StreetKit.Strict` | 1 | 上面那套落点检查；0 = 以前的放法（装的时候读一次） |
| `palm.StreetKit.Say` | 0 | 1 = 日志逐件写明挪到哪、为什么不放（装的时候读一次） |
| `palm.StreetKit.Grain` | 1.8 | 灰泥起伏的倍数；1 = 原样，随时可调 |

少了 `Resources/PalmDetail/Street/` 里的文件，相应的一样就不出现，其余照旧。日志看 `PALM_STREET_KIT`；`PALM_STREET_KIT_STRICT` 报挪开和跳过的件数、原因，以及按以前的放法会错几张；`PALM_STREET_KIT_CANOPY` 报盖了几顶长篷。

## 素材来源

道具全部来自 [Poly Haven](https://polyhaven.com/models)，**CC0**：

| 模型 | 用途 | 作者 |
|---|---|---|
| utility_box_01 | 街边配电柜 | James Ray Cock |
| metal_trash_can | 铁皮垃圾桶 | GurJas Studios |
| wooden_crate_02 | 木箱 | James Ray Cock, Jurita Burger |
| cardboard_box_01 | 纸箱 | Rahul Chaudhary |
| plastic_crate_01 | 塑料筐 | PierreB3D |
| hand_truck | 手推车 | Mutanzom3D |
| korean_fire_extinguisher_01 | 灭火器 | UM JOORIN |
| WetFloorSign_01 | 地滑提示牌 | Fran Calvente |
| propane_tank | 煤气罐 | Slinc |
| industrial_pastic_container | 塑料周转箱 | Galo Benivegna |
| cement_bag | 水泥袋 | PierreB3D |

重新打包（只需要 Blender 5 和 macOS 自带的 Swift）：

```
blender -b --factory-startup -P Tools/Street/kit.py -- 放模型的文件夹 Resources/PalmDetail/Street
blender -b --factory-startup -P Tools/Street/print.py -- Resources/PalmDetail/Street/Print.jpg
blender -b --factory-startup -P Tools/Street/cloth.py -- Resources/PalmDetail/Street/Cloth_nor.jpg
blender -b --factory-startup -P Tools/Street/canopy.py -- Resources/PalmDetail/Street
```
