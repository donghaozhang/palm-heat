# 录像验收：`Tools/Playtest/review.py`

用录好的剧本文件夹量三件事：有没有穿模和脚滑、镜头和人有没有突然跳、同画质下快了还是慢了。只读日志、剧本、照片，不启动游戏；只用 Python 标准库，比照片时要 Pillow，没有就写“未测”。

一次录像是一个文件夹，里面有 `game.log`、`run.json`、`results.json`，剧本在它旁边（`文件夹名.txt`）。没有 `results.json` 就是还没录完，不判。

```
python3 Tools/Playtest/review.py poses    新 [旧] [--touch 结果.txt]
python3 Tools/Playtest/review.py jumps    新 [旧]
python3 Tools/Playtest/review.py pictures 新组 旧组 [--out 拼图放哪]
python3 Tools/Playtest/review.py speed    新1,新2 旧1,旧2
python3 Tools/Playtest/review.py all      清单.txt --root 录像根目录
```

退出码：0 全过，1 有不过，2 有未测。没有数据一律写“未测”，不算通过。

## 量什么，线在哪

| 子命令 | 项目 | 及格线 | 线的出处 |
|---|---|---|---|
| poses | 每次上下车说得清 | 失败 0 | `check_boarding.py` |
| poses | 上车、下车接缝 | 5、8 厘米，转 5 度 | `check_ride.py` |
| poses | 掌距、骨盆到支撑脚、车边脚滑、胯竖跳、脚竖跳 | 95、45、2、1.6、6 厘米 | 第十四轮下车步态验收 `check_exit.py` |
| poses | 门叶离身体 | 不小于 0 | 小于 0 就是穿过去 |
| poses | 坐椅时踩实的脚跳一张又回来 | 0 次 | `stale.py` |
| poses | 身体表面碰车壳 | 0 处 | `touch.py`；要真身网格，日志算不出，用 `--touch` 把它的输出给进来 |
| jumps | 跟拍杆长 | 一帧 35 厘米 | 第十四轮跟拍镜头验收 |
| jumps | 镜头位置、朝向 | 比前后帧多出 35 厘米、5 度 | 同上；朝向借用接缝转角 |
| jumps | 根骨（胯） | 比前后帧多出 5 厘米，下车 8 厘米 | 借用 `check_ride.py` 接缝 |
| speed | 每帧时间 | 差过 0.2 毫秒，也差过同一版自己几趟的差 | `fps_read.py` |
| speed | 1% 低帧、卡顿 | 差过同一版自己几趟的差的两倍 | 这里新定，抖动大 |

- **jumps** 列出最大的 10 处和在哪段录像的第几秒。日志里有换视角、换剧本段、开关录像的，算切镜头，另列。剧本里 `go` 的传送日志不记，照剧本的等待时间推出是哪一帧，也只把那一帧算切镜头。镜头位置是相对车算的。逐帧数据要在剧本里写 `run palm.DriveCam.Trace 1`；没写时只有每秒最大的一步杆长，位置和朝向未测。剧本用 `view` 固定机位时，跟拍镜头照样在算，列出来的跳变画面上看不到。
- **pictures** 先核对机位、时间、雨、日志里的天气、分辨率、画质，不一致就不比。只给差多少，好坏要看图；变化不到画面的 1% 会写“肉眼多半看不出”。
- **speed** 每边至少两趟，否则写“分不出”，算未测。录像用固定步长（`-UseFixedTimeStep`）时帧率不作数，也不比。只给一个文件夹时，比它自己的开关段：段名 `某处+on`、`某处+off`，或 `某处-A1 B1 B2 A2`。
- **all** 的清单一行一条，写法和命令一样，路径用短名。出一张总表；超时的步骤、剧本出错、`Error:`、`Fatal` 单列，有就不算过。同一项只要清单里有一行测到就算测过。

## 对照

`Tools/Playtest/review_cases.txt` 是旧录像的已知答案，好的坏的都有。行尾 `=> 项目:结果=数字`。改了脚本或换了日志格式，先跑它：

```
python3 Tools/Playtest/review.py all Tools/Playtest/review_cases.txt --root 录像根目录
```

全对上退出码 0。
