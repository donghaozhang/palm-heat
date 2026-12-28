# 沿街道具、海报和墙面旧痕

`UPalmStreetKit`（`Source/GulfPrototype/PalmStreetKit.*`）给海滨大道靠陆地一侧的店面加五样东西：

- **墙边的道具**：成组摆放（咖啡店门口、送货、设备、后厨、施工五种），每种形状一个合批的实例部件，共用一张 2048 图集。
- **海报和小贴纸**：贴在够高的空墙上；矮墙只有小贴纸。图案、店名、人名都是自己画的、编的。
- **墙面旧痕**：墙根泥点、墙顶和窗台下的雨痕、裂缝和潮斑，用的是 `PalmFrontStains` 那张图。
- **灰泥颗粒**：原墙材质的法线强度乘上 `palm.StreetKit.Grain`，颜色不变。换过颜色的房子已经有自己的材质，就直接在那份材质上调，撤掉时调回原值；遮阳篷同理。
- **遮阳篷**：布面换成有褶皱、接缝和织纹的法线，条纹和颜色不变；和桌上圆伞共用一份材质的，篷子单独复制一份，圆伞不换；上端有雨痕，下沿有渍。

墙在哪里、有多高、是不是窗台，都是地图到齐以后用射线现量的，仓库里没有地图数据表。落点要同时满足：地面平、和墙根同高、不碰别的东西、不进行人的路。道具没有碰撞。

| 开关 | 默认 | 作用 |
|---|---|---|
| `palm.StreetKit` | 1 | 0 = 全部撤掉，照原样 |
| `palm.StreetKit.Dirt` | 1 | 墙面旧痕；0 = 不加（装的时候读一次） |
| `palm.StreetKit.Cloth` | 1 | 遮阳篷的褶皱；0 = 原来的布（装的时候读一次） |
| `palm.StreetKit.Grain` | 1.8 | 灰泥起伏的倍数；1 = 原样，随时可调 |

少了 `Resources/PalmDetail/Street/` 里的文件，相应的一样就不出现，其余照旧。日志看 `PALM_STREET_KIT`。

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
```
