# Calima R 驾驶舱内饰

`PalmCabinDress` 在读取 Calima.phv 时给内饰换材质、铺上缝线和小部件。素材在 Resources/PalmDetail/Cabin。控制台变量 `palm.CarCabin 0` 恢复原样，`palm.CarCabin.Glow` 调仪表和灯带亮度，两项都在造车时读取。缺文件时车辆保持原样。

|部位|现在的材质|
|---|---|
|座椅两侧、前围侧板、门板嵌条、方向盘内圈|干邑色皮革，带细纹与折痕，边缘浅色缝线|
|座椅中间|深色织物，菱形绗缝，铜色线|
|仪表台、门板、方向盘外圈|黑色细纹皮革|
|门槛与立柱内侧、车门内侧骨架|深色细纹皮革，按实际尺寸重新铺贴|
|座舱骨架、方向盘辐条|斜纹碳纤，每股不到两毫米宽；雨刷和骨架用同一种材质，按位置认出来，不铺编织纹|
|地板|地毯，上面有带棱脚垫|
|仪表屏|自绘的转速弧、车速、油量、水温等画面，静态|
|小部件|两侧出风口、开关面板、门板扬声器网、门板与侧板灯带、踏板防滑片|

座椅、门板、方向盘上的线和网贴着原有表面，厚度不到 2 毫米。脚垫高 2 毫米，出风口高 9 毫米。所有小部件并进原有网格，跟随车身、车门和方向盘移动，没有新增碰撞。

## 来源

- 皮革：[ArmChair_01](https://polyhaven.com/a/ArmChair_01)，Kirill Sannikov，CC0。取椅背中间一块作底色、粗糙度和起伏，细纹由脚本生成。
- 座椅织物：[denim_fabric_04](https://polyhaven.com/a/denim_fabric_04)，Poly Haven，CC0。
- 地毯底纹：[rough_linen](https://polyhaven.com/a/rough_linen)，Poly Haven，CC0。
- 碳纤、仪表画面、小部件图：由 `Tools/Vehicles/cabin_pictures.py` 绘制，不含任何商标。
- 小部件的位置由 `cabin_kit.py` 在 Calima 模型表面求得。该模型改编自 Eric Chadwick 的 Car Concept，CC BY 4.0，署名见 [calima.zh.md](calima.zh.md)。

## 重做

```sh
python3 Tools/Vehicles/cabin_pictures.py "$ARMCHAIR_TEXTURES" "$FABRICS" Resources/PalmDetail/Cabin
python3 Tools/Vehicles/cabin_kit.py Resources/PalmDetail/Arcade/Calima.phv Resources/PalmDetail/Cabin/Calima.phk
```

需要 Python 3、NumPy 和 Pillow。车身外形改动后要重跑第二条。

第一条要的文件，左边是脚本找的名字，右边是 Poly Haven 上的图：

| 文件夹 | 脚本要的文件名 | 来源 |
|---|---|---|
| `$ARMCHAIR_TEXTURES` | `Armchair_01_diff_1k.jpg`、`Armchair_01_arm_1k.jpg`、`Armchair_01_nor_gl_1k.jpg` | ArmChair_01，1K，下载时就是这个名字 |
| `$FABRICS` | `T_denim_fabric_04_NormalDX.jpg`、`T_denim_fabric_04_Roughness.jpg` | denim_fabric_04，DirectX 法线图和粗糙度图，改成左边的名字 |
| `$FABRICS` | `T_rough_linen_NormalDX.jpg` | rough_linen，DirectX 法线图，改成左边的名字 |
