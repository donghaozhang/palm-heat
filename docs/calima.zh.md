# Calima R · 海滨试驾

从街区车会原有的两排车位往前走。赤铜色 Calima R 位于同向车列末端。项目会检测地面、坡度和车位占用情况。找不到安全位置时保留原有车辆，不强行清场。车身净宽约 2.14 米，全长约 4.65 米。

在海滨地图带 `-PalmPlay -PalmCalimaStart` 启动会落在这辆车驾驶门旁。按 F 上车，W 加速，A、D 转向，空格制动。停稳再按 F 下车。使用 `-NoCalima` 可在同一版本移除新增车辆。使用 `-PalmLoungeStart` 可直接到武器店内面向临窗家具。

## 车型和素材

Car Concept 由 Eric Chadwick 制作，© 2024 Darmstadt Graphics Group GmbH。原始模型和贴图按 [CC BY 4.0 国际许可](https://creativecommons.org/licenses/by/4.0/) 提供。参见[作品介绍](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/CarConcept)和[许可范围](https://github.com/KhronosGroup/glTF-Sample-Assets/blob/main/Models/CarConcept/LICENSE.md)。

游戏版改变车身比例与车顶净空，重新调校轮轴、门轴与驾驶位，重做漆面、灯光、轮胎侧面和车牌，删除原标记。原商标和标志不属于上述授权范围，游戏不表示得到原作者或组织背书。随程序保留 [Calima.txt](../Resources/PalmDetail/Arcade/Calima.txt)。这是单独授权的车型，未包含 Fab 原始包。

左右车门、方向盘、四个车轮、四个刹车卡钳和车身共 12 件。车轮随悬架运动，卡钳仅跟随转角和轮心位置。中置驾驶位单独标定。三档距离分别为 213,223、49,954、10,646 个三角面。调整版本应同时复查车身、车门及车轮的切换距离。

## 复现

运行时只读项目内的 PHV 文件。校验用 Python 3 和 NumPy。重新从原作生成文件还需要 Pillow 和 [meshoptimizer 0.25](https://github.com/zeux/meshoptimizer/releases/tag/v0.25) 的本地库。离线库只用于生成模型，不链接进游戏。以下命令从仓库根目录执行，WORK 设为自选的外置盘工作目录。

```sh
python3 Tools/Vehicles/check_calima.py Resources/PalmDetail/Arcade/Calima.phv
mkdir -p "$WORK/meshopt"
curl -fL 'https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/44b6f9bdb08a5b16e92b91857ec3c87de9401dfa/Models/CarConcept/glTF-Binary/CarConcept.glb' -o "$WORK/CarConcept.glb"
for f in meshoptimizer.h allocator.cpp simplifier.cpp
do
    curl -fL "https://raw.githubusercontent.com/zeux/meshoptimizer/v0.25/src/$f" -o "$WORK/meshopt/$f"
done
curl -fL 'https://raw.githubusercontent.com/zeux/meshoptimizer/v0.25/LICENSE.md' -o "$WORK/meshopt/LICENSE.md"
clang++ -std=c++17 -O2 -fvisibility=default -fno-fast-math -ffp-contract=off -DNDEBUG -dynamiclib -o "$WORK/meshopt/libchoice.dylib" "$WORK/meshopt/allocator.cpp" "$WORK/meshopt/simplifier.cpp"
python3 Tools/Vehicles/calima.py "$WORK/CarConcept.glb" "$WORK/meshopt/libchoice.dylib" "$WORK/Calima.phv"
python3 Tools/Vehicles/check_calima.py "$WORK/Calima.phv"
python3 Tools/Vehicles/calima.py "$WORK/CarConcept.glb" "$WORK/meshopt/libchoice.dylib" Resources/PalmDetail/Arcade/Calima.phv --check
```

导入器会拒绝原始模型 SHA-256 不一致的输入。最后一步按字节复核，简化器、浮点运算和压缩库的版本可能影响输出。

|文件|SHA-256|
|---|---|
|CarConcept.glb|`c272098089d78c5cd9fd9f24ff50ee8acf8d932c55f2d55fc10adb6c8998966b`|
|Calima.phv|`18a9cd77e5a78aa5f73f6d0e0b67a8bd1db41d0b8c14036d8f837d30ce3922fb`|
