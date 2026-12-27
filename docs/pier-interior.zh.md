# 海滨店里的等候区

沿正门进店，往右看靠街的窗户。两把棕色皮椅朝木茶几略微内收，背后挂着三幅旅行画。桌上的杯碟和杂志与墙上装饰一起绘制。只有实际摆好的桌椅会挡住角色和镜头。座椅与茶几作为场景陈设，目前没有坐下或拿起物件的交互。

## 模型来源

|游戏文件|原始模型与作者|三角面|实际高度|
|---|---|---:|---:|
|Marina.phm|[Mid Century Lounge Chair](https://polyhaven.com/a/mid_century_lounge_chair) · Kuutti Siitonen|6,148|116.91 厘米|
|Inlet.phm|[Wooden Table 01](https://polyhaven.com/a/WoodenTable_01) · Ethan Place|952|54.88 厘米|

两件模型和贴图均来自 Poly Haven，按 [CC0](https://polyhaven.com/license) 使用。原文件的地址、大小和 SHA-256 在 [来源清单](../Tools/Interiors/pier-sources.json) 内。这份工具仅处理清单里的两件 CC0 家具，项目不需要联网取材。

## 离线校验与重建

在仓库根目录用 Python 3 和 NumPy 运行。把第一个参数换成外置盘上的工作区。第一次指定 `--acquire` 时会从来源清单下载缺少的文件，已有文件只校验。

```sh
python3 Tools/Interiors/pier.py "$WORK/inputs" Resources/PalmDetail/Arcade --acquire --check
python3 Tools/Interiors/pier.py "$WORK/inputs" "$WORK/rebuilt"
python3 Tools/Interiors/pier.py "$WORK/inputs" "$WORK/rebuilt" --check
```

每个输入目录保留 glTF、二进制几何与 textures 子目录。转换按米到厘米的比例换轴，保留平滑法线、UV 接缝和左右手性，对镜像纹理的切线单独处理。游戏把原始三张 1K JPEG 读成颜色、法线和表面响应，各生成 11 级纹理。两把椅子共用一份网格和材质。

## 接入与检查

在海滨地图带 `-PalmPlay -PalmLoungeStart` 启动会直接从店里开局。按 V 切换人称。

将 `Resources/PalmDetail/Arcade` 中的两个 PHM 文件随程序一起部署。缺失文件或数据损坏会跳过整组摆设。使用 `-NoPierLounge` 可从相同版本临时撤掉等候区，便于同镜头比较。

## 游戏内复验

海滨地图使用 `-PalmPlay -PalmLang=zh -FixedSeed -UseFixedTimeStep -FPS=30 -DP=MacFull -PalmClips=1`，以 1920 × 1080 和固定 30 Hz 重放。分别在独立文件夹中运行以下操作脚本。保留 `play59` 的 `run.json`、`game.log`、图片，以及同名的脚本文本。

|文件夹|脚本|附加参数|
|---|---|---|
|lounge|[lounge.txt](../Tools/Playtest/lounge.txt)|`-PalmClipHud=2`|
|baseline|与 lounge 同一份|`-PalmClipHud=2 -NoPierLounge`|
|cross|[cross.txt](../Tools/Playtest/cross.txt)|默认|

```sh
python3 Tools/Playtest/check_lounge.py "$RUN_ROOT"
```

桌椅的开关对照各走一趟往返。碰撞脚本先正常走两次，再故意穿过桌边和靠窗的座椅，各退开一次。后两次撞向家具会出现 `late`，只有停在物件外缘且能退出才算通过。检查椅子时按椅垫法线测距离，其朝向偏了 7 度，角色可能沿边滑动。

首次在 Mac 完整画质下复测，加载 3 件家具，角色中心停在桌边和椅垫外各 38.10 厘米处，与 38 厘米碰撞半径相符。过道往返分别用时 2.30 秒和 2.33 秒。禁用等候区后相同。此结果只覆盖上述路线和场景。

## 临窗区的陈设

皮椅、茶几的位置、朝向和碰撞没有改动。四周加了木格栅背景墙、绿色护墙板、灰泥墙面、带铜条的水磨石地面、手织地毯、亚麻窗帘、窗角绿植、窄边桌（蕨类、花瓶、书）、落地灯、灭火器和监控探头。它们靠墙或平铺，都不带碰撞；落地灯只有一盏小范围、不投影的灯。椅脚、桌脚和墙根的接触暗影沿用汽车脚下那张贴花。

开关：控制台变量 `palm.PierDress`（默认 1，建店时读一次），或启动参数 `-NoPierDress`，回到只有桌椅的样子。`-NoPierLounge` 照旧撤掉整个等候区。缺哪个 PHM 文件就少哪一件，其余照常。日志行 `PALM_PIER_DRESS` 写明装上几件。

|游戏文件|来源|
|---|---|
|LoungeFern.phm|[Fern 02](https://polyhaven.com/a/fern_02)，沿叶片轮廓裁成实体网格|
|LoungeExtinguisher.phm|[Korean Fire Extinguisher 01](https://polyhaven.com/a/korean_fire_extinguisher_01)|
|LoungeCamera.phm|[Security Camera 01](https://polyhaven.com/a/security_camera_01)|
|LoungeWood.phm、LoungePanel.phm|几何自制；木纹来自仓库已有的 fine_grained_wood|
|LoungePlaster.phm|几何自制；灰泥的起伏和明暗来自仓库已有的 preconcrete_wall_001|
|LoungeRug.phm、LoungeLinen.phm|几何与花纹自制；织纹来自 [Rough Linen](https://polyhaven.com/a/rough_linen)|
|LoungeFloor.phm、LoungeLeaves.phm|几何与贴图全部由脚本生成|

以上外部素材都来自 Poly Haven，按 [CC0](https://polyhaven.com/license) 使用。输入文件的 SHA-256 在 [lounge-sources.json](../Tools/Interiors/lounge-sources.json)。重建需要 Python 3、NumPy 和 Pillow，不联网：

```sh
python3 Tools/Interiors/lounge.py --surfaces Resources/PalmDetail/Coast --haven "$WORK/models" --scans "$WORK/textures" --out Resources/PalmDetail/Arcade
```
