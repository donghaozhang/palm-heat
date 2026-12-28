# Calima R · 海滨试驾

从街区车会原有的两排车位往前走。赤铜色 Calima R 位于同向车列末端。项目会检测地面、坡度和车位占用情况。找不到安全位置时保留原有车辆，不强行清场。车身净宽约 2.14 米，全长约 4.65 米。

在海滨地图带 `-PalmPlay -PalmCalimaStart` 启动会落在这辆车驾驶门旁。按 F 上车，W 加速，A、D 转向，空格制动。停稳再按 F 下车。使用 `-NoCalima` 可在同一版本移除新增车辆。使用 `-PalmLoungeStart` 可直接到武器店内面向临窗家具。

## 游戏内复验

以海滨地图和 Mac 完整画质运行，使用 `-PalmPlay -PalmLang=zh -FixedSeed -UseFixedTimeStep -FPS=30 -DP=MacFull -PalmClips=1 -PalmClipHud=2 -PalmTrafficCount=0`。每条脚本单独启动游戏，保留同名目录里的日志和画面。镜头回放关闭普通车流，保留原有街边车会。手动游玩时可省略测试参数。

|目录|操作脚本|额外开关|主要检查|
|---|---|---|---|
|calima|[calima.txt](../Tools/Playtest/calima.txt)|`-PalmCalimaStart`|上车、七个路标、制动、下车|
|driveway|[calima-bay.txt](../Tools/Playtest/calima-bay.txt)|默认|街边展示、驾驶舱、夜景|
|emptyBay|与 driveway 相同|`-NoCalima`|移除该车，核对其余车位|
|shower|[calima-rain.txt](../Tools/Playtest/calima-rain.txt)|`-PalmCalimaStart`|实际下雨、启动车灯、穿过七个路标、制动|

```sh
python3 Tools/Playtest/check_ride.py "$SUITE/calima/game.log" \
    --compare "$SUITE/driveway/game.log" "$SUITE/emptyBay/game.log" \
    --rain "$SUITE/shower/game.log"
```

验证器核对实际游戏日志。车型和材质的观感、上下车过程中的身体遮挡仍需看录像。

## 车型和素材

Car Concept 由 Eric Chadwick 制作，© 2024 Darmstadt Graphics Group GmbH。原始模型和贴图按 [CC BY 4.0 国际许可](https://creativecommons.org/licenses/by/4.0/) 提供。参见[作品介绍](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/CarConcept)和[许可范围](https://github.com/KhronosGroup/glTF-Sample-Assets/blob/main/Models/CarConcept/LICENSE.md)。

游戏版改变车身比例与车顶净空，重新调校轮轴、门轴与驾驶位，重做漆面、灯光、轮胎侧面和车牌，删除原标记。原商标和标志不属于上述授权范围，游戏不表示得到原作者或组织背书。随程序保留 [Calima.txt](../Resources/PalmDetail/Arcade/Calima.txt)。这是单独授权的车型，未包含 Fab 原始包。

左右车门、方向盘、四个车轮、四个刹车卡钳和车身共 12 件。车轮随悬架运动，卡钳仅跟随转角和轮心位置。中置驾驶位单独标定。三档距离的车身文件分别为 213,223、52,207、12,868 个三角面，加上车尾零件后为 219,931、58,915、17,664（日志打印这一组）；座舱小部件近档另加 19,528、中档另加 5,709。调整版本应同时复查车身、车门及车轮的切换距离。

## 轮拱、门轴与灯位

车轮转到 29 度时，前轮胎肩也需要给车身留出空间。转换器抬高前后轮拱，保留胎面、轮拱边缘、门槛和铰链附近的关键顶点。车身俯仰和侧倾时，车轮仍沿地面滚动。常用悬架的压缩上限为 7.54 厘米，向下最多 9 厘米。备用悬架按另一套公式限位。两种设置只作用于 Calima。

开门时，铰链先向外让开 2 厘米、上提 8 毫米，随后转到 66 度。灯晕与刹车信号对齐车灯的实际几何位置。刹车盘底色和凹纹分别采样。车漆使用独立的平滑法线，避免借用室内材料的默认纹路。

在 Blender 5.1 的后台模式下，用同一份 PHV 数据检查三个距离档的网格。`blender` 为本机 Blender 可执行文件。脚本按车辆的弹簧和轮心坐标计算俯仰、侧倾、转向、轮胎自转和悬架行程，检查 11,664 个轮位和 774 个门位。门板从密封条脱开后的 2 度开始采样，每次半度。此检查不包括撞击后的变形或驾驶员姿势。

```sh
blender -b --factory-startup --disable-autoexec --python-exit-code 2 -P Tools/Vehicles/check_clearance.py -- Resources/PalmDetail/Arcade/Calima.phv
```

## 车漆、玻璃、轮子和车尾

|开关（造车时读）|1（默认）|0|
|---|---|---|
|`palm.Calima.Coat`|外壳和黑色饰件用 `M_PalmCarPaint`：底色、闪片、清漆三层，车尾和后保险杠有板缝，会沾灰、挂水|原来的平涂|
|`palm.Calima.Glass`|车窗用 `M_PalmGlazing`：正面看得进座舱，斜着看映街景|原来的深色玻璃|
|`palm.Calima.Wheels`|轮辐上清漆，切边和刹车盘是裸金属，卡钳红漆，胎壁比胎面稍亮|原来的数值|
|`palm.Calima.Tail`|贯穿灯带、百叶、四出排气、扩散器鳍片、车名和侧反光片|光车尾|

`M_PalmCarPaint` 按车上的位置算，不用 UV 和顶点色。每块（车身、两扇门、四个卡钳）各用一份材质，因为位置、凹陷和灰尘按这一块的坐标存。灰尘图和板缝图由 `PalmCalimaSkin.inl` 在后台线程画好。碰撞和枪击只画划痕和掉漆，外壳不往里凹：底下的骨架、内饰和车尾件不会跟着动，外壳一凹它们就露出来；材质还会按凹的深度画折痕，亮漆的反光会碎成小块。

车尾的零件是原创，按 PHV 里的外壳算出来，沿着车尾曲面贴合，存在 `CalimaTail.pht`。改了车身要重新生成：

```sh
python3 Tools/Vehicles/calima_tail.py Resources/PalmDetail/Arcade/Calima.phv Resources/PalmDetail/Arcade/CalimaTail.pht
```

原来的材质编号和十二个部件都没有变，车尾只新增 22（排气管）、23（车名）、24（鳍片）三个编号。灯带并进 13 号，跟着刹车灯一起亮。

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
|Calima.phv|`cec2eb27519acd8c9d10eb07a4630c43630d8f60e5852d353313e27d21bac33e`|
