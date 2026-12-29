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

左右车门、方向盘、四个车轮、四个刹车卡钳和车身共 12 件。车轮随悬架运动，卡钳仅跟随转角和轮心位置。中置驾驶位单独标定。三档距离的车身文件分别为 210,099、54,979、12,894 个三角面，加上车尾零件后为 216,807、61,687、17,690（日志打印这一组；读档上限是每档 220,000 面、180,000 个点，超过就整车读不出来）；座舱小部件近档另加 19,528、中档另加 5,709。调整版本应同时复查车身、车门及车轮的切换距离。

## 外形

`calima.py` 从原作得到比例和三档细节，`calima_form.py` 再收紧外壳，得到随程序的 Calima.phv：

|部位|改动|
|---|---|
|车身侧面|从前轮拱到后翼子板一条折线，门板在折线下内凹，最深约 5.8 厘米；靠门边收浅，门的内侧不动|
|车门后方|左右各一个进气口，前沿有厚度，里面是黑色|
|车头|两侧进气口内凹 7 厘米，各三片横隔；翼子板顶上一条折线；下沿一圈前唇|
|轮拱|一圈外翻的唇，边缘往里卷出厚度|
|板缝|门缝倒角；前盖、后盖、后保险杠是真的凹槽，底部发黑，和材质画的缝在同一位置|
|下沿|黑色门槛往里收 2 厘米，门槛和车尾两角各加一片薄裙板；车门旁任何高度都不比原来宽 0.3 厘米以上|

三档用同一个位移场，换级时轮廓不跳；中档的车身和车门由近档重新简化，看不见的底盘、内侧和雨刮少用面，灯口、进气口、车尾多用；折线处切出新的边，两侧各用一份法线。轮心、门轴、座舱、玻璃、灯、轮胎、车尾件都不动，外廓在后轮拱处每侧宽 0.97 厘米，前后和最低点不变。新的面顶替了 15,352 个从车外和车厢里都看不见的面，名单在脚本开头；又从车底和黑色外壳的平坦处减去 7,420 个面，表面最多差 0.03 厘米，车漆一面不减。近档连车尾离读档上限还有 3,193 面；`check_calima.py` 要求近档多于 210,000 面，所以没有再减。中档另有两处小改：后轮前的轮拱内衬收进黑裙板后面，座椅靠背的棕色边不沉进黑料。

小件（`calima_tail.py`、`calima_jewel.py`、`cabin_kit.py`）要从 `calima.py` 的输出生成。它们贴着的地方没有移动，用现成的 `.pht`、`.phk` 即可。

## 轮拱、门轴与灯位

车轮转到 29 度时，前轮胎肩也需要给车身留出空间。转换器抬高前后轮拱，保留胎面、轮拱边缘、门槛和铰链附近的关键顶点。车身俯仰和侧倾时，车轮仍沿地面滚动。常用悬架的压缩上限为 7.54 厘米，向下最多 9 厘米。备用悬架按另一套公式限位。两种设置只作用于 Calima。

开门时，铰链先向外让开 2 厘米、上提 8 毫米，随后转到 66 度。灯晕与刹车信号对齐车灯的实际几何位置。刹车盘底色和凹纹分别采样。车漆使用独立的平滑法线，避免借用室内材料的默认纹路。

在 Blender 5.1 的后台模式下，用同一份 PHV 数据检查三个距离档的网格。`blender` 为本机 Blender 可执行文件。脚本按车辆的弹簧和轮心坐标计算俯仰、侧倾、转向、轮胎自转和悬架行程，检查 11,664 个轮位和 2,298 个门位。门板从密封条脱开后的 2 度开始采样，每次半度。此检查不包括撞击后的变形或驾驶员姿势。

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

车尾的零件是原创，按 PHV 里的外壳算出来，沿着车尾曲面贴合，存在 `CalimaTail.pht`。改了车身要重新生成（`$WORK/Calima.phv` 是 `calima.py` 的输出，见“复现”）：

```sh
python3 Tools/Vehicles/calima_tail.py "$WORK/Calima.phv" Resources/PalmDetail/Arcade/CalimaTail.pht
```

原来的材质编号和十二个部件都没有变，车尾只新增 22（排气管）、23（车名）、24（鳍片）三个编号。灯带并进 13 号，跟着刹车灯一起亮。

## 灯腔、刹车和轮子小件

第十四轮近看时的缺口：前灯是一片约 0.35 厘米厚的平板，有人开就是一条死白；尾灯带、高位灯和侧标都是平红片，刹车时连侧标一起变亮；刹车盘贴的是大格蜂窝图，左后轮的盘还装反了；卡钳是没有活塞、刹车片和螺栓的光滑红块；轮辋和胎壁之间没有缝，胎壁没有字。轮辐、五颗沉孔螺母、胎纹和轮拱间隙已经够好，没有动。

|开关（随改随生效）|1（默认）|0|
|---|---|---|
|`palm.CarJewel`|下面四样的总开关|全部还原|
|`palm.PaintScar`|子弹打在车漆上，弹着点留一处四五厘米的凹坑、底漆和掉漆边，贴着车门走|漆面没有痕迹|
|`palm.CarPane`|车窗每中一枪，弹着点留一朵细裂纹，玻璃照样反光；侧窗第 5 枪掉落|旧玻璃材质的粗白条|
|`palm.CarJewel.Head`|透明罩、有厚度的黑边框、带台阶的深色灯腔、四个投射透镜和一条导光条；天暗了透镜才亮|平的白片|
|`palm.CarJewel.Tail`|透明红罩、有厚度的黑边框、深色内衬、一条示廓导光条和一格一格的刹车灯珠，灯珠只在刹车时亮；侧标改成反光棱片，不随刹车变亮|平的红片|
|`palm.CarJewel.Brakes`|打孔盘：同心车纹、外缘散热槽和叶片、浮动扣、盘帽；六活塞卡钳：刹车片、插销、油管、放气螺栓和车名|原来的盘和钳|
|`palm.CarJewel.Wheels`|轮辋和轮胎的接缝、胎唇、胎壁凸字、切边亮线、气门嘴、中心盖标|没有这些|
|`palm.CarJewel.Near`|几倍远才换粗的（0.25 到 4，默认 1）| |
|`palm.CarJewel.Glow`|灯的亮度倍数（0 到 3，默认 1）| |
|`palm.Far.CalimaLast`|整车换第三级推远几倍（默认 4，从 65 米推到 260 米）|65 米就换|

零件由 `Tools/Vehicles/calima_jewel.py` 按 `Calima.phv` 里车壳上的灯口算出来，存在 `CalimaJewel.pht`；改了车身要重新生成（`$WORK/Calima.phv` 是 `calima.py` 的输出，见“复现”）：

```sh
python3 Tools/Vehicles/calima_jewel.py "$WORK/Calima.phv" Resources/PalmDetail/Arcade/CalimaJewel.pht
```

`UPalmCarJewel` 在后台读文件、画盘面图，再把零件挂到车身、车轮和卡钳上：盘和轮子小件跟着轮子转，卡钳只跟转向和悬挂。原件不改网格，只把车身 13、14 号和车轮 17 号、卡钳 16 号这几个槽换成看不见的材质；`PalmCalima::Drive` 照旧往里写灯的信号，新灯就从那里和 `UPalmCarSignals::ShowsBrake` 读刹车。车门、损坏、弹痕只认车漆和玻璃，不碰这几个槽。卡钳的红漆沿用原卡钳那一份材质。盘面转速高过约 3.3 m/s 就换成孔抹成圆环的图，低于 2.4 m/s 换回来，不会闪。灯的亮度按天色收：白天压得过太阳照着的车漆，夜里收到约三分之一，不改全局曝光。

|远近|车身（`palm.Far.Calima` 1.5）|灯|刹车盘|卡钳|轮子小件|
|---|---|---|---|---|---|
|第二级|走路 20.6、开车慢 13.9、开车快 8.6 米|8～9 米|8 米|7.5 米|6 米|
|第三级|约 260 米（原 65 米）|30～32 米|27 米|23 米|35 米，90 米外不画|
|三角形（近／中／远）|216,807／60,499／17,690|20,538／7,774／4,236|18,224／4,032／784|10,632／2,512／240|17,568／4,032／1,280|

车身第二级的距离乘了当时的视角：走路横 76 度，开车慢竖 58 度，开车快竖 74 度；镜头越宽换得越近。其余各格是按 76 度的常用镜头、没乘视角系数的旧算法，走路时实际还要远约两成。`palm.Far.Steps` 按 1.5 算。各级在不同的距离换，不会一起跳；粗一级的灯按“发光面积 × 亮度”折算（`Shine` 里 `Patch`、`TailFar`、`GuideFar` 三行的系数就是量面积算出来的），换级时整条灯带的亮度接得上。`palm.Far.Calima` 保持 1.5：第二级看得见的地方和第一级只差约 1.1% 到 1.2%（外形收紧以前同样量法是 0.6% 到 0.8%，多出来的是前后盖的细缝和进气口边缘，只有第一级有），轮毂轮廓一样，换级以后省下的三角形最多。

第三级不能看：外壳简化时丢了面，露出底下的黑色构件，从车尾看橙色少 44%，车头少 31%，侧面少 16%，上面少 33%，五组双辐也变成五片叶子。在 65 米处换级，车尾会忽然黑一大块。模型不改，改用 `palm.Far.CalimaLast`（`PalmFarThrift.cpp`）把这一换推到约 260 米，那里整车只有十来个像素宽；65 到 260 米之间每辆车多画约 4.1 万个三角形，街上这种车只有一两辆。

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
python3 Tools/Vehicles/calima.py "$WORK/CarConcept.glb" "$WORK/meshopt/libchoice.dylib" "$WORK/Calima.phv" --check
python3 Tools/Vehicles/calima_form.py "$WORK/Calima.phv" Resources/PalmDetail/Arcade/Calima.phv --check
```

导入器会拒绝原始模型 SHA-256 不一致的输入。最后两步按字节复核，去掉末尾的 `--check` 就是写出文件。简化器、浮点运算和压缩库的版本可能影响输出。

|文件|SHA-256|
|---|---|
|CarConcept.glb|`c272098089d78c5cd9fd9f24ff50ee8acf8d932c55f2d55fc10adb6c8998966b`|
|`$WORK/Calima.phv`（`calima.py` 的输出）|`cec2eb27519acd8c9d10eb07a4630c43630d8f60e5852d353313e27d21bac33e`|
|Resources/PalmDetail/Arcade/Calima.phv（`calima_form.py` 的输出）|`e5d87a79258ca871004f79ad9022cfc28d55f710c4e3fbfa937c98e6998a39bc`|
