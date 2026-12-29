# 海滨车展的三辆电动车

在海滨起点沿路边的展车队列走向延伸段，可找到银灰色 Cybertruck、蓝色小米 SU7 和白色 Model S。靠近车门按 `F`，坐稳后按 `V` 切换镜头。停稳后按 `F` 下车。生成点由海滨车队在装载时检查，车位不足或禁用展车时，出现位置和数量可能不同。

## 游戏内的辅助驾驶

| 操作 | 作用 |
| --- | --- |
| `N` | 在自由巡航、海滨大道、第二街、第三街之间切换。行驶中切换会重新规划。 |
| `Y` | 启用辅助驾驶，再按一次交还操控。 |
| 转向、油门、倒车或手刹 | 取消辅助，让玩家接管。 |

游戏使用本地图的车道、红绿灯、车流和车辆碰撞体。方向盘和油门输入经过正常车辆动力学。屏幕提示「等待通行」时留意前车。「请接管」表示驾驶辅助已经退出。狭窄车位、长时间堵塞、碰撞和车辆腾空需要玩家处理。该功能仅用于这款游戏，未接入任何车厂或真实车辆的驾驶系统。

## 改模型与复现

三辆车均由项目脚本构建。外观研究参考公开照片和车身尺寸。游戏资源只包含程序构建的网格、贴图和材质参数。车型名称用于识别外形。每个 `.phv` 独立保存十二个部件、三档几何细节和本车的屏幕图。程序在本地生成，可在工作树之外的空目录核对结果。

在仓库根目录运行，输出目录应有足够空间。需要 Python、NumPy 和支持 `ImageFont.load_default(size)` 的 Pillow。不同库版本的字体光栅化及压缩结果可能不同。

```sh
out=$(mktemp -d "${TMPDIR:-/tmp}/palm-ev.XXXXXXXX")
python3 -B Tools/Vehicles/volt.py "$out"
diff -u Tools/Vehicles/volt.json "$out/cars.json"
for model in Cybertruck SU7 ModelS
do
  cmp "Resources/PalmDetail/Arcade/$model.phv" "$out/$model.phv"
done
```

车体在车身坐标系中按厘米构建，X 轴朝前，Y 轴朝副驾，Z 轴向上。修改轴距、车宽、车顶或座位后，应同时检查下列关系。

- `volt_form.py`、`volt_wedge.py` 和 `volt_sculpt.py` 决定外壳与车窗。前门绕模型铰链整体打开，检查 A 柱、后视镜和车顶在起步几度及最大开角时的间距。
- `volt_cabin.py`、`volt_cockpit.py`、`volt_fittings.py` 和 `volt_screens.py` 生成座舱、车轮、饰件和屏幕。轮胎转向和起伏时检查轮眉，刹车卡钳跟转向架，制动盘跟车轮。
- `PalmVehicleData.inl`、`PalmVehicleDoors.inl`、`PalmVehicleSeats.inl` 和 `PalmVehicleCabins.inl` 记录运行时的车轴、门、乘员和地台位置。核对 `volt.json`，不要只替换画面资源。
- `PalmEVTransfer.inl` 和 `PalmDriverFit.cpp` 控制进出车与握持。分别检查两侧上车、两侧下车、坡道、路沿和窄车位，尤其注意跨过中控台、收脚、关门时的手指。
- `PalmPilot.inl` 调用车道规划，`PalmTripScreen.inl` 在驾驶中更新屏幕。检查从路边汇入车流、跟车停车与恢复、手动接管及重新上车后的状态。

## 开发包检查

在开发包的日志中查找 `PALM_EV ready`、`PALM_GRID86 parked` 和 `PALM_EV bay`，分别核对模型读取、实际位置和车位分配。出现 `PALM_GUIDE` 只能说明显示资源就绪。应同时对照 `PALM_PILOT` 的状态变化、`PALM_PILOT_INPUT` 的位置与里程、第一人称画面和车外录像。用 `palm.Map.CarStreet.Trace 1` 记录阻挡，检查接触车辆和接管时刻。

`palm.BoardWalk.Trace 2` 在上车和下车时输出精简关节与脚底地面采样。`palm.BoardWalk.Trace 3` 另记全骨架，供离线核对手指、鞋尖、内饰和车门间距。测帧率前关闭这些跟踪并停止录像。记录分辨率、画面比例、机位和测试路段，区分测试时钟、导出视频帧率和实际渲染帧率。
