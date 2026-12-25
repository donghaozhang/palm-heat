# Palm Heat 代码导览

给想看懂、想改这套代码的人。对照的是 1.0.1 的公开源码和 Mac 成品，写于 2026 年 12 月。行号会变，下面只写文件名和函数名，在编辑器里都搜得到。

## 先看这几句

- 虚幻 5.9 预览版的 C++ 工程（1.0.1 成品是用 5.8 做的），将近 12 万行，几乎全在 [Source/GulfPrototype](../Source/GulfPrototype)。玩法都写在 C++ 里。
- 地图、人物、车、动画这些素材不在仓库里，`Content` 里只有三个小文件。光靠这个仓库编得出程序，打不出能玩的游戏。
- 一套代码管两张地图：早期的 `Miami`，和发布版用的海滩城 `CityBeachStrip`。两张图走的代码差很多，改之前先确认自己在哪张图上。
- 海滩城是买来的地图，原文件一个没改。换招牌、刷颜色、搭酒店、调光，全是游戏打开以后在内存里做的。
- 同一个功能常有两三代写法并存，用开关选。找到一段代码，先确认它在发布版里跑不跑。

几大块是这样连起来的，箭头是谁影响谁，不是谁调用谁：

```mermaid
flowchart TD
  map["认地图、开关表<br>PalmMap"] --> hero["主角、开枪<br>GulfCharacter"]
  map --> car["车<br>PalmVehicle"]
  map --> ped["行人和步行警员<br>PalmPed"]
  map --> city["海滩城改造<br>PalmMapBeach…"]
  hero --> anim["人物动画<br>PalmMotion"]
  ped --> anim
  hero --> gun["手雷、火箭<br>PalmAction"]
  hero -- "犯事涨星" --> ped
  hero -- "犯事涨星" --> police["警车<br>PalmPoliceNear"]
  police -- "开" --> car
  traffic["车流司机<br>PalmTraffic"] -- "开" --> car
  gun -- "炸" --> tower["能炸塌的塔楼<br>PalmHotelNew"]
  gun -- "炸" --> street["街上的东西<br>PalmWorldDamage"]
  car -- "撞" --> street
  car -- "撞" --> lobby["Lido 大堂<br>PalmHotelLobby"]
```

代码里常常是反过来问的。比如主角不会去叫警车，是警车每帧来看他几颗星；认地图那几条，也是各块自己去问 `PalmMap::Of`。

## 公开源码和发布版差在哪

上游公开的源码里缺两段代码和一张默认地图，本仓库照着 1.0.1 的行为补上了：

| 上游缺的 | 管什么 | 现在 |
| --- | --- | --- |
| 启动模块往命令行后面接的 38 个开关，`-PalmPlay -PalmLookPreset=RefDay -PalmTrafficCount=80 …` | 直接进游戏、晴天画面、80 辆车、警察、能炸塌的酒店、Lido 大堂、车上扔手雷 | 写在 [GulfPrototype.cpp](../Source/GulfPrototype/GulfPrototype.cpp) 的 `GReleaseSwitches`。用 `-game` 打开或者打包以后才接；在编辑器里点运行、跑命令行工具都不接 |
| 读认楼表 `PalmDetail/UI/city-tags.tsv` 的代码 | 告诉程序哪个物件属于哪栋楼，刷颜色、换外形、换招牌要用 | `PalmActorMap`。有表就用表；没有表，在编辑器里照旧认得出，打包后刷不上颜色 |
| 默认地图 | 打开就在街上 | 编辑器、`-game`、打包都是海滩城，不再是 `Miami` |

另有一处，公开源码的做法和 1.0.1 不一样：开跑车撞穿大堂时，1.0.1 把车皮切到 2.6 厘米再压弯，公开源码平时切得粗，坑洼没那么细。本仓库照 1.0.1 做，只是把切车皮这一步提前：坐上跑车时，后台就先切好了。嫌第一次撞上那一下还卡，加 `-PalmWreckLight=1`，用公开源码那种粗的，见 [PalmCarWreck.cpp](../Source/GulfPrototype/PalmCarWreck.cpp) 的 `Fine`。

有两样是从买来的地图里取的数据，不放进仓库：

| 只在成品里 | 管什么 | 从仓库直接编会怎样 |
| --- | --- | --- |
| 十二张实测表，`PalmMapBeach_*.inl` | 车道、停着的车、开局旁边的车、行人站位、能撞飞的物件、棕榈树、围栏和海、小地图、招牌名、年代不对要藏起来的东西、空街上摆什么、椅子和门 | 仓库里的是样表，每张只有几行假数据：车流只有一个假圈可绕，东西撞不飞，小地图是假的 |
| 认楼表 `PalmDetail/UI/city-tags.tsv` 本身 | 一行一个物件：在哪个关卡、哪个文件夹、叫什么 | 见上面那张表 |

样表在 [Samples](../Source/GulfPrototype/Samples/)，文件头写明了真表是从买来的地图量的。自己量过的表，用同样的文件名放进 `Source/GulfPrototype/Measured/`，编译时先用那里的；git 不管这个文件夹，不会误传上来。没有真表就重新编译，换进成品里，会比原来的成品少很多东西。

## 从打开到能走路

先说一个词：关卡。虚幻可以把一张大地图拆成许多块，边走边载入，每一块叫一个关卡，灯光也单独占一块。

1. 启动模块接上发布版那一串开关。
2. 打开地图。`PalmMap::Of` 按地图名的结尾认图，返回一张 `FPalmMapRecord`：几十个 `bXxx` 开关，加上出生点、诊所、警局的位置。和地图有关的系统都先问它：这张图归不归我管。
3. 引擎给这个世界建好六十来个子系统，`AGulfGameMode::RestartPlayer` 放好主角。
4. 子系统在 `OnWorldBeginPlay` 里开工。`UPalmMapStage` 就在这时拉上黑幕，锁住走路和转视角。
5. `AGulfGameMode::StartPlay` 造车队，再造出管行人的 `APalmPopulation`，行人由它在后面一个个造。
6. 黑幕后面：换上灯光关卡 `Lighting_Sunset_02`，再由 `PalmMapBeachLook` 改成晴天，时钟（`PalmWeather`）接手后变成低太阳的金色傍晚；同时换主角、刷房子、写招牌、搭酒店、造起点附近的行人。天空、雨、红绿灯、后街、鸟、灯串也趁黑幕搭好。黑幕不等这些做完，没做完的会在玩家眼前接着做。
7. 该显示的关卡都显示出来了，数量又连续 30 帧不变，黑幕淡掉，可以走了。最多等 90 秒，到点强行放开。

命中标记、爆炸画面、武器、车上扔手雷这些不问 `PalmMap`，两张图都跑，改了两边一起变。

## 每一帧

1. 引擎派发按键。走路、转视角、上车的键绑在 `AGulfCharacter::SetupPlayerInputComponent`；上了车，换成 `APalmVehicle` 自己绑的那一套。`APalmController` 只管 Enter、暂停、地图、换灯光这些全局键。
2. 移动组件推动人。平常走跑，用的是刚按下的键；起步、停步、转身时，用的是上一帧 `ApplyMotionCommand` 按动画写好的速度。
3. 人和车各走各的 `Tick`：主角管通缉倒计时、下水、挑动画、换弹；车把一帧切成不超过 1/60 秒的小步来开；行人每 0.37 秒想一次事，每帧走一步。这几样谁先谁后没有规定，别依赖它。
4. 定时器，然后是各子系统的 `Tick`：路灯、招牌、塌楼、爆炸画面。
5. 引擎更新镜头。
6. 挂在 `OnWorldPostActorTick` 上的：警车出动和收队、枪口对准、命中标记、防止东西陷进地里、晴天画面的修正。
7. `AGulfHUD::DrawHUD` 画界面。

有两种时候 `Tick` 是停着的，加每帧要做的事之前先想一下：主角开小汽车时，他自己的停掉，下车才恢复；没人开又停稳了的车，也会停。

## 各块代码在哪

文件都在 `Source/GulfPrototype`，多数 `.h` 和 `.cpp` 同名。`PalmVehicleDamage` 和 `PalmVehicleBoarding` 的声明在 `PalmVehicle.h`，`PalmHotelSolid` 的在 `PalmHotelLobby.h` 和 `PalmHotelNew.h`。

### 启动和地图

| 文件 | 管什么 |
| --- | --- |
| `GulfGameMode` | 指定主角、控制器、界面三个类；开局放主角、车队、行人 |
| `PalmMap` | 认地图、地图开关表、黑幕、换灯光（L 键）。L 键先问 `PalmWeather`：傍晚、夜、清晨、白天，四秒换到，没有黑屏，光自己接着走。`palm.Weather 0` 时照老样子：L 键的顺序是傍晚的晴天、黑夜、地图自己的白天，再回到傍晚的晴天；黑夜用哪一套，写在 `DefaultPalmBeachLook.ini` 开头的 `Dark=`，删掉这一行就直接去白天 |
| `PalmCityState` | 各块代码互相通气的地方：几点、天黑没黑、雨多大、镜头在不在外面、刚才哪里响了一声。谁写谁读写在头文件开头；`palm.City.State` 把现在的值写进日志 |
| `PalmFps` | 帧率尺子：最近的帧多长、显卡多忙、迟到了几成。长帧写一行日志，带上刚做过的事（`PalmCity::Did`）；每 20 秒一行小结。`palm.Fps.Show 1` 在右上角显示 |
| `PalmQuality` | 画质三档和自动清晰度。想改某一档：改 `PalmQuality.cpp` 顶上的开关表、`RangeOf`（清晰度范围）、`RateOf`（帧数）。`palm.Quality 0` 回到原样 |
| `PalmLampThrift` | 省灯：地图自带的灯各有一个最远距离，快到头时淡出，再远就不画；白天这个距离减半。不投影子的灯并成一趟画。灯一盏没删，也没调暗。`palm.Map.LampThrift 0` 回到原样，`palm.Map.LampThrift.Together 0` 只是不并；日志看 `PALM_LAMPTHRIFT` |
| `PalmPoseRate` | 街上的人几帧换一次姿势：看他在不在镜头里、离镜头多远、忙不忙。衣服不再自己每帧重算，十二米外的人换粗一级的模型（`palm.Pose.Coarse 0` 不换）。`palm.Pose 0` 回到只按距离，`palm.Pose.Report` 写一行 `PALM_POSE` |
| `PalmRender` | 两个给人试的渲染开关，默认都照引擎原样：`palm.Render.Answers 2` 东西有没有被房子挡住，晚一帧再看答案；`palm.Render.Checks 0` 开发版不做逐步检查。来回量过，都没省到时间 |
| `PalmWorkers` | 一帧里分着干活的线程开几条。引擎在 Mac 上不管有几个核，打包的游戏只开四条；这里改成快核的个数减二，M4 Pro 是八条。同一条路线量过：主线程每帧最多省 1.2 毫秒，大爆炸那几秒省 4 毫秒；别的时候慢在显卡，帧数没变。启动时加 `-PalmWorkers=4` 回到原样，玩的时候 `palm.Workers 数字` 换着比；日志看 `PALM_WORKERS` |
| `PalmWarm` | 趁开场的黑幕还没拉开，把电影镜头的虚化和几盏小灯先画一遍，免得玩到一半第一次用时停一下；好处不大，没量出明显差别。`palm.Warm 0` 不做（开局时读）。玩的时候还有什么要现从硬盘读，日志写 `PALM_WARM late`。`palm.Warm.Stream` 限制一帧上传几张贴图，默认不限，量过没差别 |
| `PalmTidy` | 挑时候清内存：黑场、暂停、站着不动时先清，打斗、被追、开得快的时候往后拖，最多拖四分钟。上次清扫不满 12 毫秒就不管。`palm.Tidy 0` 回到原样 |
| `PalmFaceLight` | 背光时给近处的人脸补一盏弱光：跟着镜头走，只照十五米内的人；夜里只留一半（`palm.FaceLight.Night`）。灯有大小，所以眼睛里有一点亮；电影镜头拍主角时也照他（`palm.FaceLight.Near 0` 回到原来的样子）。`palm.FaceLight 0` 全程不亮 |
| `PalmMapBeachOursStart` | 几套开局位置 |
| `PalmUploads` | 只在 Mac 上做：城市站好后，先在显存里留出几整块空位。引擎在 Metal 上找空位是从头一格一格找的；玩久了，尤其炸过楼，空位碎成许多小块，画面一动不动每帧也要多等二十多毫秒。最前面有一整块空的，就一下子找到。留几块按内存定，`palm.Uploads.Room` 可以改，0 是不留；`palm.Uploads.Probe` 把现在找一次要多久写进日志 |
| `PalmPortSeams.h` | 车和行人留给直升机、开车镜头、车流、打架、人群的接口，每帧都走 |
| `Public/ph/`、`PalmPortCore` | 从 Unity 版搬来的纯 C++ 规则和它的自测。发布版基本没在跑：车流只借用了坐标、车道和随机数，通缉、武器、车辆那些只有自测在用 |

### 主角、界面、武器

| 文件 | 管什么 |
| --- | --- |
| `GulfCharacter` | 主角本体：按键、移动、镜头、开枪、扔手雷、通缉、受伤、复活 |
| `PalmController` | 标题、暂停、设置、地图页，全局按键，两层环境声，按脚下材质挑的脚步声 |
| `PalmSound` | 音效的总入口：每种声音传多远、同时最多响几个；同一个声音录了几份就轮着放；常用的开局先读进来。`palm.Sound.Recorded 0` 喇叭、碎玻璃、尖叫换回合成的，`palm.Sound.Flat 1` 到处一样响 |
| `PalmSoundRoom` | 枪声和爆炸的回声、混响，耳鸣，车里听外面变闷，警笛音高变化，爆炸的低频，慢动作时声音发闷，很多声音一起响时压住总音量不破音。一样一个开关，见[想关掉哪一样](#想关掉哪一样) |
| `PalmCitySound` | 城市底声和雨声，跟着镜头走，在海滩城替掉 `PalmController` 的两条环境循环（`palm.City.Sound 0` 换回来）。`palm.City.Lively 0` 比现在轻一些。长录音里，海鸥、街道、人声比短循环响，放的时候压低一些；海浪的录音和短循环一样响，不压（都在 `Weigh` 里） |
| `PalmTunes` | 代码写的六段原创音乐（咖啡馆、拉丁、电子、酒店钢琴、夜店、吉他），首尾相接 |
| `PalmStreetMusic` | 店门口、弹吉他的人、路过的车放的音乐，和门里客人的说话声；按招牌找门。几家的音乐挨着时只有一段领头，别的退后（`palm.City.MusicLead 0` 一起响）。`palm.City.Music 0` 关 |
| `PalmStreetSounds` | 雷声，零星的喇叭、狗叫、笑声、快艇、沙滩排球，爆炸惊响的汽车警报和狗，远处街区的警笛，天上的小飞机和客机。各有开关，见[想关掉哪一样](#想关掉哪一样) |
| `PalmTone` | 代码合成的声音（耳鸣、虫鸣、雨、雷、汽车警报、爆炸的低频），也放 `PalmTunes` 的音乐 |
| `PalmSettings` | 设置页的十行：每行写什么字、按一下变什么、存在哪。存进 `GameUserSettings.ini` 里 `[PalmHeat.` 开头的几段；没动过的一行什么也不存，照工程里的配置来 |
| `PalmText`、`PalmTextZh.inl` | 界面的两种语言。代码里只写英文，对应的中文加在 `PalmTextZh.inl`（有几句例外：堵车时主角心里想的那两句写在 `PalmAuto.cpp` 里，封面上的“正在载入城市”写在 `PalmCover.cpp` 里）；两边的空格数要一致，带数字的句子用 `{0}`。默认中文，`-PalmLang=en` 看英文 |
| `PalmDetailHUD.inl`、`PlayerDetail.inl`、`MapDetail.inl`、`DashDetail.inl` | 玩的时候屏幕上的界面：血条、小地图、仪表盘。只在 `bScenario` 为真时画的字幕和横幅是录像用的，发布版不画 |
| `GulfHUD` | 标题、暂停、设置、大地图页、黑幕、死亡字样。里面那套旧的小界面，发布版不画 |
| `PalmCover`（单独一个模块，在 `Source/PalmCover`） | 读城市那段时间的封面：先盖在引擎启动的画面上，再盖在黑幕上，城市站好了跟着黑幕一起淡掉。图是 `docs/palm-heat.png`，更早那一两秒的小窗口用 `Content/Splash/Splash.jpg`。它要比游戏模块先装好，所以分开放 |
| `PalmClips`（单独一个模块，在 `Source/PalmClips`） | 自动录像。显存里一直留着最近十来秒，撞车、爆炸、加星、被抓、乘客到站时，把前后几秒写成一个 mp4；F9 是现在就存，暂停以后再按，存的是停住之前那几秒。别的代码想录，叫一声 `PalmClips::Mark(名字, 之后几秒)`。存在工程的 `Saved/Clips`，打包版存在程序旁边的 `Palm Heat Clips`；超过 3000 MB 从最旧的删起，F9 存的不删。画面不读回内存，由显卡直接画进编码器的图里（`PalmFilmMac.cpp`），读回内存的话 Metal 要停下来等显卡。画面和声音都记在那一帧的游戏时间上，画得慢也对得上。后台试跑想要声音，把 `-nosound` 换成 `-NonRealtimeAudio`：喇叭不响，声音照样进录像；再加 `-UseFixedTimeStep -FPS=60` 和 `palm.Clips.Rate 60`，每一帧都算六十分之一秒，画多久都行，画质开到最高录出来也不卡。只有 Mac 上有 |
| `PalmAuto`、`PalmAutoDrive`、`PalmAutoCam` | 主角自己玩：散步、打招呼、上车、按车道开（前面的车慢，对面那半边又空着，就超过去；顶住东西就倒，前后都堵死就掉头；左转先开进路口再拐，不抄近路；下车前先靠边，看没有车过来再下；撞了人家的车，停着听完再走）、载客、惹事、逃跑，偶尔站到路边拿枪拦下一辆车，等司机跑了开走。它只会按键、推摇杆、转视角，和人玩走的是同一条路，所以它卡住的地方人也会卡住；卡住时日志里有 `PALM_AUTO stuck`，还会存一段录像。走了三秒多，离要去的地方几乎没近，就换条路或者换个去处，免得贴着墙来回跑（`palm.Auto.Rescue 0` 只会跳）。F8 或 `palm.Auto 1` 开始，按任意操作键就换人来玩；K、L、M、P、V、F1、F9、Esc 这几个不算。开始两秒以后就一直是电影画面，只有拿枪瞄准的时候回到他自己的视角（由 `PalmDirector` 挑，`PalmAuto` 每帧用 `Tells` 告诉它他在和谁说话、上哪辆车、刚开始做什么；`palm.Shots 0` 才轮到 `PalmAutoCam`。走路有起步有收步，边走边想路，打招呼先走近两步：`palm.Auto.Ease 0` 回到推满或者松手。`palm.Auto.Camera 0` 就一直在身后）；`palm.Auto.Do drive` 这样的命令指定下一步。按 F8 以后他先走路，想看他开车就点名 `cruise`（兜风）、`fares`（载客）或者 `car`，已经坐在车里就用 `drive`（`cruise` 和 `fares` 会让他先下车）；堵在车流里怎么办，写在这张表下面 |
| `PalmAutoNet` | 主角自己玩时用的步行路网，由步道表分帧搭成；找路、绕开走不通的地方都问它。两条步道之间抄近道的连线先量一下中间有没有墙（`Walled`），穿墙的多算 200 米，宁可绕过去。只有样表时搭不成，躲藏和日程自动不做 |
| `PalmAutoFlee` | 被警察追时在哪躲：给死角打分、分帧用射线验、跑过去蹲下，被发现就换。`palm.Auto.Flee 0` 关 |
| `PalmAutoDay` | 他的一天：挑下一件事，走路的几件怎么一步步做。打分在 `Next`，步骤在 `Plan`。刚开始和每次下车以后，先挑近处走着去的事，做成两件才考虑上车，有三件没做成也不再等（`WantsWalk`，归 `palm.Auto.Patience` 管）；挑了什么，看日志 `PALM_AUTO picks`。`palm.Auto.Day 0` 关 |
| `PalmAutoFight` | 主角自己玩时和警察对打：挑掩体、闪出来瞄准、点射、换弹、换地方。蹲着时枪口朝下，所以站起来四分之一秒以后才开枪。`palm.Auto.Fight 0` 关 |
| `PalmAutoHands` | 主角自己玩时手上的动作和东西：拍照、鼓掌、吃冰淇淋。`palm.Auto.Street 0` 关 |
| `PalmDirector` | 主角自己玩时的导演：提前想好下一个镜头，有理由才切，不穿墙，一个接一个，中间不插主角自己的视角（`palm.Shots.Edit 0` 就隔一阵还回去一次）。枪响、撞车以后，先把手上的镜头拍完，再给他的脸。爆炸、撞车、塌楼、倒下时切慢镜头（`palm.Shots.Moments`）；`palm.Shots.Path` 让镜头走自定路线；K 键或 `palm.Shots.Drive`：自己开车时看电影镜头，V、C 或下车就回来。玩家 50 秒什么都不碰（站着或车停着、没被通缉、周围没响动），镜头也会自己拍他和街景，一碰就还回来：`palm.Shots.Idle 0` 关掉，`palm.Shots.IdleAfter` 改秒数，自动试玩里要写 2 才有。`palm.Shots 0` 换回 `PalmAutoCam` 原来的四种机位；`palm.Shots.Try 机位 [hero\|car\|police\|ped] [秒]` 点名拍一个 |
| `PalmShots` | 十一种拍法和自定路线（按场剪辑时再加六种，数字在 `PalmCut`）：机位站哪、怎么走、现在合不合适。新的两种是装在车身上的（`palm.Shots.Mount 0` 没有）和带天空的大景（`palm.Shots.Wide 0` 没有）。每帧只打几条射线，自己不动镜头。机位的数字都在 `Offer` 里；`palm.Shots.Say 1` 把每个候选的分数写进日志 |
| `PalmCut` | 剪辑的规矩，一条条都在 `Offer` 里打分（犯了就扣分，别处实在没地方站才会选上）：大景、全身、近景、脸按场轮着来（走、站、开车、被追、上下车、两个人说话）；人在画面里尽量不突然掉头；同样大小的尽量不连着三个；换的角度不到三十度的尽量不换；越紧张越短（散步 5～8 秒一个，被追 1.6～3 秒，躲着不动时约 4 秒）；被追时先挑看得到最近那个警察的；车堵着不动时多三个路边机位；两个人说话隔着肩膀正反打，始终在同一侧；夜里看画面里有几盏灯，黑地不俯拍。每切一次写一行 `PALM_CUT cut`（`hunter_m` 最近的警察离他几米，`shown` 画面里看得清他几分），每 30 秒写一行 `PALM_CUT tally`：跳了几次轴（`crossed`）、几次连着三个一样大（`alike`）、几次换得不明显（`jumps`）、几秒被挡（`hidden_s`）、几秒贴着东西（`near_s`）、几秒一片黑（`black_s`）、几次是因为出了事才切（`reasons`）。`palm.Shots.Edit 0` 关，数字照样写，可以拿来比 |
| `PalmGreens` | 叶子在哪。灌木、绿篱、盆栽和树冠都没有碰撞体，射线测不到，镜头会钻进去拍一屏叶子。开局后每帧最多花约 0.1 毫秒，把整张图的植物记成盒子，以后每秒看一眼有没有新种的；`PalmShots` 挑机位、镜头走着的时候都来问：在不在叶子里、叶子挡没挡住他。只有 `palm.Shots.Edit 1` 时用。日志 `PALM_GREENS plants=… ms=…` |
| `PalmLens` | 外景镜头的“镜片”：景深、手持、黑边、调色、字幕、慢动作、黑场，还有爆炸和塌楼后的余震。谁有机位谁每帧说一次要什么样，两帧没人说就关掉。切过去的第一帧就有黑边和调色（`palm.Lens.AtOnce 0` 晚一帧）。`palm.Lens 0` 全关 |
| `PalmPortHud` | 屏幕上弹一句提示。自己的功能也能用：`FPalmPortHud::Flash(文字, 秒数)` |
| `PalmWeaponWheel` | 武器轮盘和慢动作 |
| `PalmWeaponFit`、`PalmWeaponCarry` | 枪握在手里的位置；不瞄准时把枪放低 |
| `PalmAction` | 飞出去的火箭和手雷，地上的补给 |
| `PalmHitMarker` | 打中目标时的叉 |
| `PalmNearCam` | 走路时镜头被挤到跟前怎么办 |
| `PalmMelee`、`PalmRagdoll` | 新拳法默认关着。布娃娃开着：被打死、炸死、撞死的路人和主角都瘫倒，被炸伤没死的路人和警员也会倒（见 `PalmPed`），`palm.Melee.Ragdoll 0` 关掉 |

主角自己开车时，一直记着最近十五秒的平均时速，低于 6 公里就算堵住了，换着办法试，每试一样隔十秒再看：

1. 从旁边绕过去；车一直排到路口、绕过去也插不回来，就掉头。
2. 在下个路口拐进车少的横街，以后尽量不走刚才那条道。
3. 靠边停车，下来走路。

车上有客人时只轮着试前两样，过了时限还没到，才靠边放客人下车；车还在正常走，或者离得不远了，多给 25 秒。等一次普通的红灯不算堵；停在路口中间或者对面那半边时不下车；被警察追的时候不管这些。按 F8 时要是正坐在车里，他开十来秒就找地方靠边下来，先去走路。`palm.Auto.Patience 0` 把这些都去掉，照原来那样在车里等；试了哪一样，看日志 `PALM_AUTO jam`。

### 人物动画

不靠动画蓝图做判断，每帧由 C++ 挑一段动画，再逐根骨头修正。

| 文件 | 管什么 |
| --- | --- |
| `PalmMotion` | 核心：装动画表、挑动画、起步停步转身、钉住踩地的脚 |
| `PalmLoco2A` | 换一组更顺的起步停步，速度渐变 |
| `PalmLoco2B` | 原地转身和转弯弧线。发布版没开；`DefaultPalmLoco2Turns.ini` 里看着是开的，其实要带 `-PalmLoco2=3` 才跑 |
| `PalmFootGround` | 每只鞋用脚跟、脚掌、脚尖各自找脚下的地：站在路沿和台阶上两只脚各踩各的，身子带着重量沉下去、起来。主角一直算，路人只算镜头 12 米以内的，每帧射线有上限。`palm.FootGround`：2 是默认，1 只管主角，0 是老样子（两只脚共用一个平面）。同一个文件里的 `palm.StepView 0` 让镜头过路沿、上台阶时不再缓冲 |
| `PalmTurnSteps` | 站着举枪转身：鞋先留在原地，胯和腰先让，转多了再一只一只迈过去；胸口和枪不动。`palm.TurnSteps`：2 是默认，1 只管主角，0 是老样子（脚跟着身子一起滑） |
| `PalmCrouchPose` | 蹲姿：一只脚踏平在前，后面的膝盖贴近地。蹲着也能举枪、开枪、换弹（手和枪由 `PalmWeaponCarry` 接着摆）。`palm.CrouchPose 0` 是老样子，蹲着枪指地面 |
| `PalmRun2B` | 直着冲刺的姿势，用公式现算 |
| `PalmRun2C`、`PalmRun2CTable.inl` | 直着慢跑的姿势，查表 |
| `PalmRun2Seam`、`PalmRun2SeamB` | 几种跑姿之间的衔接，松手刹车 |
| `PalmRun2Game` | 转弯倾身、急转、落地屈膝，跑到墙跟前伸手撑住，撞上行人时身子侧开 |
| `PalmStrideData.inl` | 每段动画的脚步数据 |
| `PalmClipAuthoring`、`PalmMotionAuthoring` | 编辑器里加工动画的工具，游戏里不用 |

`PalmLoco2` 和 `PalmRun2` 开头的只管主角，不管行人。

起步、停步、转身用的是自带位移的动画（代码里叫 `FPalmLead`）：不是人动了再配动画，而是动画走多少，人就被推多少，所以脚不打滑。

### 车和直升机

没用引擎自带的车辆系统，全是自己算的。`APalmVehicle::DriveRoad` 每一小步往每个轮子下面打一条射线找地面，算出速度和转向，再推着车身的碰撞盒走一步；碰上了，要么把东西撞飞，要么自己停下、弹开、撞瘪。玩家、车流司机、警车都只给油门和方向，后面是同一套。警车有两处例外，都在 `PalmPoliceNear`：巡逻车掉头时直接转车身，特警车的极速、动力、刹车会被抬高。

| 文件 | 管什么 |
| --- | --- |
| `PalmVehicle` | 车本体，汽车、摩托、船、直升机四类；开局放车，找最近的车，上下车的入口 |
| `PalmVehicleData.inl`、`PalmVehiclePackData.inl` | 29 种车的重量、尺寸、轮子。其中 16 种小汽车换了新车身，看得见的尺寸、轮子、车门以第二个文件为准 |
| `PalmCarSound` | 自己车的发动机、轮胎、风声，路过的车也有声音，最多 6 辆。路面湿的时候轮胎带水声（`palm.Car.WetTyres 0` 没有）。`palm.Car.Sound 0` 关掉，用来比帧时间 |
| `PalmRoster` | 全城车和人的名册。每帧要找车找人就问它，别用 `TActorIterator` 把全城翻一遍 |
| `PalmRoadDynamics` | 汽车和摩托怎么跑：油门、刹车、抓地、侧滑。`Palmetto` 这款走单独的 `StepPalmetto`，改 `Step` 对它没用。玩家开的车拉手刹会甩尾，并自己收住；踩住刹车停稳后，要过约三分之一秒才开始倒车，车头有工夫弹回来（`palm.Ride.Slide 0` 两样都照旧：原地打转，停下立刻倒车）。小汽车的车身抬头、点头、侧倾归下面的 `PalmRide`；摩托，还有 `palm.Ride 0` 时的小汽车，仍在 `PalmVehicle.cpp` 的 `DriveRoad` 里直接算角度 |
| `PalmRide`、`PalmRideSpring` | 小汽车的车身架在四根弹簧上：起步坐下去，急刹埋头、停稳再弹一下，转弯侧倾，四个轮子各自滚上路沿；停着的车被撞也会晃。玩家的车升挡时车头点一下，换挡的速度和 `PalmCarSound` 里听到的是同一组数，要改就两处一起改。软硬按重量、车高、轴距和车型推，开局把每款车的数写进日志（`PALM_RIDE car`）。`PalmRideSpring` 只有算式，不碰引擎。只动看得见的车身和轮子，碰撞盒和车速不变。离镜头 32 米内算全套，110 米外每 4 帧画一次。近处能听见轮子过路沿和车落地的闷响，发动着停在那里的车轻轻发颤，坐在车里看则不颤。`palm.Ride 0` 全关；只关一样：`palm.Ride.Bumps 0` 路面全平，`palm.Ride.Thuds 0` 没有闷响，`palm.Ride.Idle 0` 不颤 |
| `PalmSkid` | 轮胎打滑时留下黑印、冒一点烟，和打滑的声音同时有。滑得越狠印子越黑；湿路上不留印。印子的图是开局现画的，不用素材包里的，共 48 条，用完从最旧的收起。`palm.Ride.Skids 0` 关 |
| `PalmHullFit` | 让碰撞盒和看到的车身一样大 |
| `PalmVehicleDamage` | 撞瘪、碎玻璃、轮子歪。车头瘪了动力变小，前轮歪了会跑偏。材质一共只认四个坑，柱子撞出窄口、墙把整个车头压平、引擎盖在后面拱起来，蹭车时车侧一长条划痕，都是在 `FoldMetal` 里拿这四个坑拼的（`palm.CarDents 0` 是旧的圆坑）。第一次受伤换材质时，车身不再闪掉一帧（`palm.CarSkin 0` 照旧） |
| `PalmCarWreck` | 开跑车撞穿 Lido 大堂时的真变形：引擎盖拱起来，零件往下掉。平时撞车走不到这里 |
| `PalmCrashFx` | 撞车掉下来的东西：碎玻璃、灯罩片、保险杠碎片、漆皮、火星，落地弹两下，留在路上，人走远了才收。撞上棕榈会震下干叶子。蹭着走一路火花，天暗时有一盏小灯跟着闪。水箱冒汽漏水，发动机冒烟，手雷离车多近就伤多重，贴着炸能把没人的车点着，消防栓撞断了喷水。东西有总数，在 `Kinds` 那张表里。车流把撞坏的车搬到别处重新用之前，也由它把车修好。`palm.CrashFx 0` 全关 |
| `PalmVehicleCamera` | 开车的镜头 |
| `PalmCarGrenade` | 从车窗往后扔手雷 |
| `PalmHelicopter`、`PalmHeliFlight.h` | 直升机的飞法。海滩城上没有直升机 |
| `PalmPhysStep` | 帧率低于 30 时，让碎块、桌椅这些不跟着变慢。车不靠它，车自己切小步 |

### 上下车、警察、通缉

| 文件 | 管什么 |
| --- | --- |
| `PalmVehicleBoarding` | 上下小汽车：选车门、走过去、坐下，以及中途死掉、被抓、车毁怎么收场 |
| `PalmVehicleSeats.inl`、`PalmVehiclePackSeats.inl` | 每种车的座位。第二个管换了新车身的那 16 种 |
| `PalmVehicleBoardingNewB` | 小汽车左门的上下车动作：抓门把拉开、绕过门扇、扶窗框、跨门槛、低头过车顶、回手关门；下车倒着来一遍，先落脚再起身。五种车身都用；右门、摩托、船和站不下的地方还是通用动作。`palm.Board.Bodies 0` 只留开局那辆紫色跑车的上车，`palm.Board.Out 0` 下车用回通用动作 |
| `PalmWantedNow` | 这张图能不能涨星，开一枪给几颗 |
| `PalmPoliceNear` | 警车出动、跟车、绕行、收队，警灯和警笛，也把步行警员从远处挪到你附近。要循环放的声音都用 `UPalmSound::Loop`。停到你跟前、你又在步行时收警笛，灯照闪（`palm.Police.Hush 0` 一直响）；警灯红是红、蓝是蓝，灯条前面那两团光又小又暗，白天和黄昏比夜里更暗，免得衬着亮的天空糊成一团白；灯条和车头灯到夜里也暗下来（`palm.Police.Dim 0` 回到原来的样子；嫌那两团光亮了暗了，调 `palm.PoliceNear.LampGain`，1 是现在这样）；灯贴着灯条闪，一边连闪两下再换另一边，每辆车各闪各的，特警车用它自己的灯条（`palm.Police.Strobe 0` 就是飘在车顶两角的光球，所有车同拍）；跟丢以后只知道最后看见你的地方（`palm.Police.Lost 0` 照旧知道你在哪） |
| `PalmPoliceLook` | 警员的体型和警服。谁来当、什么颜色，写在 `DefaultPalmPoliceLook.ini`，`Kit` 开头的几行是戴着装备时用的 |
| `PalmKit`、`PalmKitShape` | 警察身上的装备：巡警的大檐帽、警徽、臂章、腰带和背后的字，特警的头盔和背心上的字。形状按每个人物量好的尺寸现场捏，挂在骨头上，开局的黑幕后面先做好；没量过的人物戴不上，要戴就在 `PalmKitShape.cpp` 的表里加一行。`palm.PoliceKit 0` 不戴，警服也回到原来的颜色；`palm.PoliceKit.Status` 写一行日志 |
| `PalmPed` | 行人和步行警员。抓人只在这里，警车只跟不抓。被爆炸伤到但没死的，路人和警员都会掀翻在地，至少躺三秒，等镜头看不见时才站起来（`TakeDamage`；`palm.Melee.Ragdoll 0` 就不倒） |
| `PalmPoliceFire` | 两颗星起，步行的警员看得见你就站住举枪开火，两次之间跑近一点。你在车里他们不开枪。只想看警察怎么打，`palm.Squad.Harmless 1` 让你挨打不掉血 |
| `PalmPoliceDoor` | 被追的时候你坐在停着的车里：一个警员走到你那侧的车门边叫你下车，其余的围在车的四周，两颗星起举枪对着车。车一直不动，一秒多以后你就被叫下车；下了车还能跑，站着不动才被抓。踩油门开走就没事 |
| `PalmSquad` | 你在步行、被警察追的时候，替所有警员一起想的“队长”：谁从哪边来、谁压着你、谁可以动、谁可以开枪、跟丢了各站哪里。`palm.Squad 0` 就回到各跑各的，`palm.Squad.Steps 0` 只是站在空地上不挪步 |
| `PalmSquadTorch` | 夜里警员手里的手电：四盏不投影子的真聚光灯，枪举着时在枪口，枪放低时在肩头，照到第一面墙为止；最近的四个人有，白天没有。`palm.Squad.Torch 0` 就没有，嫌亮嫌暗调 `palm.Squad.Torch.Glow` |
| `PalmSquadCover` | 停着的车哪一头能藏人、从哪边出来打，只算不查墙。`palm.Squad.Cover 0` 就不躲也不换弹 |
| `PalmSquadTalk` | 警员喊什么、隔多久才许再喊。`palm.Squad.Talk 0` 就只有声音没有字，收了枪也照样挨打 |
| `PalmSquadSearch` | 跟丢以后各去哪里找、看得见多宽、要看多久才认出他；没人被追时听见动静去看。`palm.Squad.Search 0` 就全围在丢失的地方；下面三个文件也跟着停 |
| `PalmSquadSight` | 每个警员自己看见了什么：露出多少（头、胸、腿）、多远、多偏、蹲没蹲、黑不黑、下没下雨、混没混在人群里、是不是换了车，攒够了才认出你；先起疑、过来看，再喊人，别的警员隔一两秒才知道。`palm.Squad.Sight 0` 就看见胸口就算、一人看见全队知道 |
| `PalmSquadHunt` | 跟丢以后两人一组去找：从丢失的地方往外一格一格探路，绕过墙角、走进巷子，看死角、蹲下看车底、问路人，听见响动过去看，越找越松。`palm.Squad.Hunt 0` 就各找各的，只去直着走得到的地方 |
| `PalmSquadRest` | 找不到就收队：一个人对着对讲机说一声，枪放回腰间，前后走开。`palm.Squad.Rest 0` 就同时转身走、枪当场没了 |
| `PalmSquadMap` | 被搜的时候小地图上多出来的：红圈是他们正在找的那一片，越找越大；每个警员、每辆警车一片浅蓝的扇形，是他朝哪边看、多远能认出你，碰到墙就断，你蹲下、天黑、下雨会变短，他起了疑心就变琥珀色。`palm.Squad.Map 0` 就只有点 |
| `PalmSquadFear` | 躲手雷、子弹擦过缩头、被枪顶近了后退。`palm.Squad.Fear 0` 就什么都不怕 |
| `PalmChase` | 开车逃的时候警车怎么配合，只算不碰引擎：谁咬尾、谁并排、谁在前面压着、谁去横街截、谁把前面的路口封上；每辆车怎么走线、怎么让人让车、什么时候撞你一下。放进试验程序里单独就能跑 |
| `PalmPoliceChase` | 把 `PalmChase` 接到游戏里：在没人看见的地方把警车放上路、开、收回，对讲机里的话，路障。两颗星三辆，三颗星四辆，四颗星五辆，五颗星六辆，都算上特警车；两颗星不撞你，三颗星起会从侧面挤，路口会被两辆车横住，中间总留一个过得去的口子。`palm.Police.Chase 0` 回到一辆巡逻车、一辆特警车排着队追 |
| `PalmPoliceCrew` | 巡逻车斜着停下，两名警员开门下车；你开车跑了，他们收枪跑回车上，坐好关上门车才追（`palm.PoliceCrew.Back 0` 就是空车自己开走，人留在马路上）。`palm.PoliceCrew 0` 就直着停，人从车后出来；`palm.PoliceCrew.Behind 0` 只是停在特警车后面时照旧直着停 |
| `PalmPoliceRound` | 警车前面的车不动时，找空当、倒车、绕过去；红灯前的一整排一起绕。`palm.Police.Round 0` 就在后面等；只想让它等红灯，用 `palm.Police.Row 0` |

警车不是新造的，是把停在远处的那两辆趁你看不见挪过来，沿着你开过的路线跟。只有特警车被炸毁以后，等星清了、你又走远了看不见，才会在原处补一辆。

### 车流和行人

| 文件 | 管什么 |
| --- | --- |
| `PalmTraffic` | 车流司机：沿圈子绕、让路口、避让、堵了就倒车绕开。文件里有两套司机，发布版跑的是 `Drive` 里 `if (!bLane)` 那一支。`FPalmTrafficCar::Follow` 让车流跟着主角换街区，`FPalmTrafficPort::Way` 说出一辆车接下来几十米要走的线；你被堵住往后倒时，后面的车会退出一段来。`palm.Traffic.Beach.Follow 0` 或者启动参数 `-PalmBeachFollow=0` 关掉。1、2、5、6 号路口红灯停，左转让直行，有的车直着过路口，远处的车隔一帧想一次：`palm.Traffic.Lights`、`palm.Traffic.Through`（开局时读）、`palm.Traffic.Rest` 都设 0 就和原来一样。把远处的车挪到你 160 米以内来，天黑后凑够 34 辆，白天和傍晚 24 辆，车的总数不变（`palm.Traffic.Night 0`、`palm.Traffic.Day 0` 关掉）；给顶头的警车倒车让路（`palm.Traffic.LawRoom 0` 关掉），鸣着笛的警车从前后过来就靠右慢下来（`palm.Traffic.Siren 0` 关掉）；前面的车只挡住一条边，等四秒就慢慢蹭过去（`palm.Traffic.Edge 0` 关掉）。前面有车停着不走、有人站在车道里，司机远远就减速打灯，等对面空出来，从左边绕过去再并回来；跟车的间距随车速变；见黄灯，到不了线的就停；你逆着开过来，对面的车往右让、按喇叭。这些的算式在 `PalmTrafficAhead.h`，不碰引擎，`palm.Traffic.Ahead 0` 就和原来一样。几辆车互相等死时有一辆先走或先退，你看不见的车停满 24 秒就换条街接着开，原来是 45 秒（`palm.Traffic.Jam 0` 关掉）。出租车靠边停车的那几步也在这里，由 `PalmCabs` 来叫 |
| `PalmMapBeachTraffic` | 海滩城的车道和圈子。把车放上路的是 `PalmTraffic.cpp` 的 `PutOnLaneBeach` |
| `PalmCarPaint` | 车流里每辆车的颜色、新旧、换过的门、行李和防撞杠，还有各种车造多少，开局造车时做一次。`palm.CarPaint 0`（开局时读）回到出厂颜色 |
| `PalmCarSignals` | 镜头附近的车和主角的车的刹车灯、倒车灯、转向灯、双闪。刹车灯外面有一圈光晕；别的车离镜头近时只亮灯，免得在车身上糊成两团白，十米开外才慢慢加上（`palm.CarSignals.Halo 0` 都不加）。天黑后车灯照亮前面的路，刹车时车尾的地面发红（`palm.CarSignals.Road 0` 没有），出租车的顶灯亮着（`palm.CarSignals.CabSign 0` 不亮）。`palm.CarSignals 0` 关掉，`palm.CarSignals.Status` 把现在的状态写一行日志 |
| `PalmLampPlaces` | 五种车身的大灯、尾灯、刹车灯、转向灯各在什么位置，照着亮灯的贴图量的。灯光长在灯罩里；等灯、排队的车不再停满 20 秒就灭灯。`palm.LampPlaces 0` 两样都照旧，灯光挂在车身方盒的角上 |
| `PalmTemper` | 车流里五种司机的脾气：车速、跟车距离、起步快慢、多久按喇叭。`palm.Traffic.Temper 0` 人人一样 |
| `PalmCabs` | 镜头前的出租车靠边停下，乘客从右门下车走掉，车再开走；中途出事，乘客跑开或留在车里。隔一次换成路边的人招手上车（`palm.Cabs.Hail 0` 只下客，2 是有人就拦）。`palm.Cabs 0` 关掉，`palm.Cabs.Now` 马上来一次 |
| `PalmLightPlan.h` | 红绿灯的节拍，车、灯、行人都问它。全城一份，一圈 25 秒。司机见黄灯就停，所以黄灯是 2 秒，省下的 1 秒给绿灯；`palm.Traffic.Ahead 0` 时黄灯 3 秒。红灯的起止不变 |
| `PalmPopulation` | 按 60 个外形的名单一个个造人 |
| `PalmMapBeachWk` | 海滩城的站位和造人顺序，默认造 30 个。`Follow` 让路人跟着主角换街区，`MakeWay` 让路人躲主角的车（`palm.React` 开着时由 `PalmReact` 来躲，这个不跑），开关是 `palm.Walk.Follow`（`-PalmWalkFollow=`）和 `palm.Walk.MakeWay`；`palm.Walk.Stroll` 是一个住户来回走的那一段最长多少厘米，默认 9000 |
| `PalmLife` | 街头生活：谁去坐哪把椅子、谁端托盘、谁停下来看报拍照，还有起身和请客人。`palm.Life 0` 关掉；`palm.Life.Report` 把现状写一行日志，`palm.Life.Film cafe` 之类的命令自动找人拍 |
| `PalmLifeStreet` | 街头生活的后半：门口和路边的人群、卖艺、结伴、慢跑、让路，下雨和枪响时怎么办，远处的人从简。开关在文件开头 |
| `PalmFarCrowd` | 远处的人：六十米外散步的、四十米外咖啡座上坐着的，都是很简单的小人，合在一起画；走近了换成真的路人。`palm.FarCrowd 0`、`palm.FarCrowd.Seats 0` 各自拿掉 |
| `PalmLifeDoors` | 能推开的双扇门：路人进屋待一会儿再出来；主角和追他的警员走到门前，门也会开。`palm.Life.InOut 0` 没人进出，`palm.Life.Swing 0` 门不为主角和警员开 |
| `PalmPose` | 没有现成动作的姿势（坐、喝、看报、拍照、弹吉他……）：按手、脚、骨盆该在哪里现算，盖在动画上面。每个姿势在表里占一行，`palm.Life.Pose.Tune` 可以现场挪手 |
| `PalmProp` | 手上拿的东西，用引擎自带的方块圆柱拼，每件一张零件表 |
| `PalmFare` | 开车载客赚钱：你开着小汽车、又没被通缉时，前面路边隔一阵有人招手（只挑和你同一条街、在你这一侧的，那人会先走到路边）。停到跟前，人就坐进副驾，说要去哪儿；到了停下来，下车给钱。早到多给，迟到少给，接连准时一单比一单多，每撞一下扣一点；惹来警察，乘客吓得一停车就要下去，一分不给；甩掉警察就接着走。不想要就 `palm.Fare 0`（`-PalmFare=0`）；想马上看，开着车敲 `palm.Fare.Now` |
| `PalmGuest` | 坐在车里的别人：载客时副驾上的乘客（`PalmFare`）和车流里的司机（`PalmDrivers`）。照主角上车的座位来摆，副驾就左右对调，上下车的算法和主角是同一套，所以写在 `PalmVehicleBoarding.cpp` 里 |
| `PalmReact` | 路人对身边的事有反应：转头看主角，有的会招手；被撞了会抱怨；被枪指着会跑；有车冲过来就往旁边躲，躲开你的车以后回头骂一句（有的人发觉得晚，躲不及）；两个人碰上会站着聊一会儿；出过事，安静下来以后有人围过来看。路上的司机听到枪声、爆炸，正对着的停下来，等安静几秒再走，别的加速开走（`APalmVehicle::Startle`，在 `PalmTraffic.cpp`）；撞了车，旁边的车会按喇叭。鸣笛的警车、直升机、开得飞快的主角经过，近处的人转头看（`palm.React.Stare 0` 不看）。主角的头跟着镜头转。`palm.React 0` 全关掉 |
| `PalmDrivers` | 车流里离镜头最近的几辆车（默认 5 辆）方向盘后面坐着人，远处的车看不清，就不放。最近的三辆先有人，人用完了就从最远那辆挪过来（`palm.Drivers.First 0` 不挪）。你拿枪指着一辆车，司机会停下、开门、弃车逃跑；身边有枪响又开不走的也会；你上了别人的车，司机从另一侧下来，空着手抢的有时还会骂你一句。司机的样子借自远处看不见的路人，下车后就由那个路人接着跑。被丢下的车停在原地，别的车会绕过去，等你走远了才重新开走。`palm.Drivers.Try take\|other\|gun` 把主角摆到最近一辆车旁边，方便看效果；开着车写 `palm.Drivers.Try crash`，就把你的车摆到一辆停住的车后面，踩油门撞上去，看司机下来。被主角撞了的司机下车，弯腰看凹痕，走到你车窗边说几句再开走，见到枪就跑：`palm.Drivers.Quarrel 1` 不弯腰也不走过来，0 不下车 |
| `PalmCrowd` | 开局给玩家让路。里面还有“远的收走、近的叫醒”，路线是照 Miami 写的，在海滩城上打开也会被 `PalmMapBeachWk` 关掉 |
| `PalmOursWardrobe` | 给海滩城的行人换人、换衣服颜色，怎么染交给 `PalmWeave`。`palm.Life.Clothes 0`（开局时读）回到搭配少的那一套 |
| `PalmWeave` | 给衣服染色，布纹、缝线留着：拿想要的颜色除以那块布自己的平均色，表里记着每块布的平均色。染不动的深色布换一张自己画的混纺布；带厂家标志的换净面布。`palm.Cloth 0` 回到整件一块平色 |
| `PalmSkin` | 全城的人换上新的皮肤、眼睛、头发、布料和墨镜；淋十几秒雨湿透，一分半干。每样单独关：`palm.Skin.Parts` 写要留下的几样加起来的数，1 皮肤、2 眼睛、4 头发、8 布料、16 墨镜。镜头一切过去，近处的人马上用最清楚的贴图（`palm.Skin.Sharp 0` 不催）。`palm.Skin.Wet 1` 马上湿透，-1 跟着天气。`palm.Skin 0` 全关（坐在车里的主角要下车再上车才跟着变），`palm.Skin.Status` 写一行日志 |
| `PalmPaint`、`PalmPicture` | 不靠素材、现场画的图：头发丝、眼睛、洗掉灰斑的衬衫。开局时在后台画，约 0.2 秒；`PalmPicture` 把画好的点做成远近各一级的贴图，远看不闪 |

车和人都是开局造好，一直留着，走远了不销毁；主角换了街区，看不见的那些会悄悄挪过来。

### 海滩城的街面

| 文件 | 管什么 |
| --- | --- |
| `PalmMapBeachFleet` | 停着的车，车能开到哪 |
| `PalmMapBeachEdges` | 围栏、海、泳池、地板上的洞 |
| `PalmMapBeachProps` | 能撞飞的桌椅、垃圾桶、路牌、独立的木花箱（`palm.Map.PackProps.Boxes 0` 花箱照旧是墙）。收起的伞原来带着张开时的碰撞，头顶三米宽一块看不见，镜头、跳起来的人、扔出去的东西都会碰上，现在只剩伞杆（`palm.Map.PackProps.Fold 0` 照旧）。多重、什么种类在 `PalmMapBeach_Props.inl`；车撞和人撞都从这里把东西松开 |
| `PalmShoulder` | 人跑步、走路也撞得开椅子、桌子、纸箱、垃圾袋：轻的撞飞，重的滑出去几步，人慢一下；飞出去的再碰倒别的，落地有声（`palm.Shoulder.Chain 0` 没有这两样）。主角碰到就算；别人要跑起来，或者被同一件顶住走不动了，才推得开，免得街上的椅子慢慢被路人蹭乱。30 公斤以上谁也推不动（`palm.Shoulder.Kg`）。`palm.Shoulder 0` 照旧都是墙；日志看 `PALM_SHOULDER` |
| `PalmHedge` | 车以 20 公里以上（`palm.Hedge.Kmh`）撞树篱，撞出一个和车一样宽的豁口，枝叶落下来，车慢一截；人走开一分钟后长回来。人还是过不去。`palm.Hedge 0` 照旧是墙；日志看 `PALM_HEDGE` |
| `PalmShrub` | 花坛和路沿边的灌木没有实体，车开进去，叶子从引擎盖里穿出来。现在车底下的压扁，两边的往外倒，车走了抖几下，再回来一点；人走远一阵子以后恢复原样。只改那一棵的朝向和大小，不重建整片。`palm.Shrub 0` 照旧不动；日志看 `PALM_SHRUB` |
| `PalmHouses` | 后街两边那些楼本来没有实体，人和车能穿进去。开局把画出来的外形当实体，人、车、子弹、视线、镜头都挡住。`palm.Houses 0` 照旧穿得过；日志看 `PALM_HOUSES`。主角自己玩时用的步行路网（`PalmAutoNet`）另外会绕开后来盖了楼的步道，也不往楼里躲（`palm.Auto.Net.Walls 0` 只量步道之间的近道） |
| `PalmSolid` | 体检命令 `palm.Solid.Scan 米数`：绕着主角和步道查一遍，哪里看得见却穿得过、看不见却挡人、步道被堵、台阶太高、地上有洞，写进日志 `PALM_SOLID`。只查不改，不叫它就不占时间 |
| `PalmMapBeachPalms` | 棕榈树干的碰撞；多远以外的树不再随风动，`palm.Map.Wind.Palms` 和 `palm.Map.Wind.Shrubs`，单位米，0 是不限 |
| `PalmMapBeachCrash`、`PalmMapBeachPockets`、`PalmMapBeachCar` | 撞车手感、卡住脱困、手刹和马路牙子 |
| `PalmMapBeachCarLamps`、`PalmMapBeachInt` | 车灯、路灯。发布版的晴天里，灯罩和尾灯不发光，只有头灯亮，也不往路上投光束；傍晚和黑夜的预设用 `ConsoleBeam` 打开光束 |
| `PalmMapBeachMM` | 按 M 打开的大地图，街名、区名。角上的小地图在 `MapDetail.inl`，这里的 `DrawMini` 发布版不画 |
| `PalmMapBeachLot` | 给能炸的酒店清地、铺台基，塔楼放在哪也在这里定 |
| `PalmBirds` | 海鸥和鸽子。人跑近、车冲上人行道、枪响就飞。天上转圈的两群海鸥，下雨时往海上飞，夜里走一群（`palm.Birds.Roost 0` 一直转）。`palm.Birds 0` 没有鸟；`palm.Birds.Try pigeons` 马上在主角前面放一群 |
| `PalmSignals` | 红绿灯和行人灯发光。哪盏亮问 `PalmLightPlan.h`，和车看的是同一份。`palm.Signals 0` 换回地图原来的样子 |
| `PalmWestEnd` | 给海边后面的空街摆上树、路灯和小店。有的店关着门，有的灯暗（`palm.WestEnd.Shops 0` 都开着、一个样）；离镜头最近的 4 盏路灯真的照亮地面（`palm.WestEnd.Lights`，0 到 6）。摆哪些街、哪面墙写在 `PalmMapBeach_Dress.inl`。`palm.WestEnd 0` 全部拿掉 |
| `PalmNightWindows` | 夜里的窗户和霓虹管。窗户有亮有暗，有冷有暖，有窗帘和电视光，海边那排房子的圆窗后面也有房间；霓虹会动，颜色比地图原来的深，身后的墙上有光。`palm.NightWindows 0`、`palm.NightNeon 0` 各自换回地图原来的。只改一样：`palm.NightWindows.Bright`（屋里多亮，默认 .6，1 是地图原来的）、`palm.NightWindows.Round 0`（圆窗只是一片亮）、`palm.NightNeon.Vivid`（颜色多深，默认 1.7，1 是原来的）、`palm.NightNeon.Bright`（多亮，默认 1.35）、`palm.NightNeon.Halo 0`（墙上没有光） |
| `PalmStreetStrings` | 后街上空的灯笼、灯泡串、彩旗、霓虹拱门。离得最近的两条（`palm.Strings.Lights`，0 到 4）和前方远一些的三条（`palm.Strings.Ahead`，0 到 4）真的往路上照。同一条街做了四份：越远，线、灯管和灯泡越粗也越暗，不会断成虚线；拱门和灯泡白天是暗的（`palm.Strings.Day`，1 是白天也亮）。多远还看得见是 `palm.Strings.Far`（米），比最长的一条街还长，开车时不会有整串突然冒出来；填 0，这些都回到原来的样子。`palm.Strings 0` 拿掉 |
| `PalmCafeLights` | 露天座伞边的小灯和桌上的蜡烛；夜里最近的 8 把伞下，地上有一块暖光，是贴片不是灯（`palm.CafeLights.Pools`，0 到 12）。`palm.CafeLights 0` 拿掉 |
| `PalmSkyTraffic` | 拖横幅的飞机、飞艇、探照灯、客机灯。`palm.SkyTraffic.Try plane` 马上来一架，`palm.SkyTraffic.Beams 0` 没有探照灯。飞机从 `palm.SkyTraffic.Far` 米外由小变大飞过来，填 0 是原来的样子，在 480 米处突然出现。`palm.SkyTraffic 0` 天上没有东西 |
| `PalmStreetAir` | 风和车带起来的纸屑落叶、井盖热气。`palm.StreetAir.Try` 马上撒一地，`palm.StreetAir.Steam 0` 只去掉热气，`palm.StreetAir 0` 拿掉 |
| `PalmHorizon` | 海上的船、浮标和邮轮。海在哪边写在 `PalmMapBeach_Dress.inl`。`palm.Horizon 0` 拿掉 |
| `PalmFarLights` | 棕榈树干上的灯串到远处接着亮：灯管和灯泡比画面上一个点还细时，叠上贴着灯圈的光带，再远是一圈光套，一米树干给的光和灯串一样多。白天灯串熄着（`palm.FarLights.DayOff 0` 白天也亮）。`palm.FarLights 0` 全部拿掉，灯串和地图原来一样；日志看 `PALM_FARLIGHTS` |
| `PalmFarTown` | 地图尽头的墙后面补上一片远处的楼；天黑后，后街两边那些楼上画着的窗有一部分亮起灯。楼和窗的位置在 `PalmMapBeach_Far.inl`。`palm.FarTown 0` 都拿掉，`palm.FarTown.Windows 0` 只是不亮窗；日志看 `PALM_FARTOWN` |
| `PalmTiny` | 程序现场捏的小模型（几十个三角形、几种素色），和“同一个模型很多份、每帧挪”的小工具。鸟、报箱、店门用它 |
| `PalmPaper` | 把几行字画成一张图，给店招用 |

### 海滩城的外观

| 文件 | 管什么 |
| --- | --- |
| `PalmMapBeachLook`、`PalmReferenceDay.inl`、`PalmReferenceSurfaces.inl` | 光照、天空、路面。开局那辆跑车的车漆颜色也写死在 `PalmReferenceSurfaces.inl` 里 |
| `PalmWeather` | 时钟和天气。几点该用哪两套预设、各占多少，什么时候下雨、地多湿；L 键先问它。`palm.Weather 0` 全关 |
| `PalmWeatherLook.inl` | 在两套预设之间改数字，不重新装一遍。只被 `PalmMapBeachLook.cpp` 包含。天空图一次只能放一张，换图时先让旧图隐去、画出来的天补上，再让新图显出来，看着天也不会跳 |
| `PalmEye` | 眼睛的适应：读前两三帧画面平均多亮，暗处慢慢张开（最多 2.2 档，每秒约 1.1 档），强光和爆炸快快收回；画面和这个钟点平常一样亮时一点不动，平常多亮写在预设的 `EyeHome`，用的是引擎自己测的 EV，就是日志 `PALM_EYE` 里的 `ev`。`palm.Eye.Home .3` 把每个钟点的“平常”一起抬 .3 档，暗处就张开得更多；`palm.Eye 0` 换回关卡自己的曝光。日志里的 `mid` 是画面平均离中灰几档 |
| `PalmLampContact` | 夜里离画面主体最有用的三盏灯给人和车脚下补一小截影子，是在画面里找出来的，不建影子图；白天把灯原样还回去。`palm.LampContact 0` 没有，`palm.LampContact.Length` 影子多长（厘米），`palm.LampContact.Deep` 多深；日志看 `PALM_LAMPCONTACT` |
| `PalmRain` | 看得见的雨：雨丝、溅点、水坑、涟漪；也带着下面的积水和水花走。`palm.Weather.RainGlow 0` 看不见雨丝，地照样湿；`palm.Weather.Puddles 0` 不多积水；`palm.Weather.FineDrops 0` 是粗雨丝和圆溅点 |
| `PalmStreetWater` | 街上的水：每段路一张“这里能积多深”的图，在别的线程里画，一个数管涨落，下得久越积越大，停了先干车辙再干路沿；镜头近处另有带涟漪的细水面。没下雨的大白天，它让地图自带的水坑大多只剩淡印子。`palm.Weather.StreetWater 0` 都没有，`.Much` 管多少（0 到 2），`.Fine` 是近处的块数 |
| `PalmRoadSpray` | 车轮带起的水雾，轮子压进水洼、沿着积水开的时候往边上甩的水帘和水声，主角踩水时脚下的一小圈水花。`palm.Weather.Spray 0` 没有，别的数是多强 |
| `PalmWetGlow` | 湿路上的灯影，长短按灯高、镜头高和湿滑算；车灯被别的车或墙挡住就没有。`palm.Weather.WetGlow 0` 没有，`palm.Weather.WetGlow.Long 0` 是椭圆的旧样子 |
| `PalmSkyGlow` | 叠在天空图上的颜色：地平线、高空、薄云、太阳、星星、月亮；还有闪电。颜色写在 `DefaultPalmBeachLook.ini`。`palm.Weather.SkyGlow 0` 不叠，`palm.Weather.Thunder 0` 不闪电 |
| `PalmMapBeachFlash` | 跟着光照改爆炸的亮度。发布版的晴天里只管烟，`DefaultPalmBeachFlash.ini` 用不上 |
| `PalmMapBeachOursNames`、`PalmMapBeachOursSigns` | 藏掉原来的酒店名，写上自己的招牌 |
| `PalmMapBeachOursPaint`、`PalmMapBeachOursShapes` | 房子的颜色和外形 |
| `PalmMapBeachPeriod` | 藏掉年代不对的东西 |
| `PalmOursHero` | 换主角 |

### 酒店、爆炸、可破坏物

| 文件 | 管什么 |
| --- | --- |
| `PalmHotelNew`、`PalmHotelNewDetails`、`PalmHotelNewDust` | 能炸塌的塔楼。墙、梁、楼板都是代码现造的块，挨炸时现场切碎，重算谁还撑得住，撑不住的往下掉。一次爆炸分几帧做完，免得卡住：这一帧只切开、扬起灰，下一帧把碎块崩出去、墙上开出洞，再往后才是塌和裂纹。切开的碎片按 6 米见方归成一块来画、来碰撞，躺稳的碎块再合成一堆堆。`palm.HotelNew.Status` 把站着的、在动的、躺着的数目写进日志 |
| `PalmHotelLobby` | Lido 大堂：正门中间两扇开着，人能走进去；开车能撞穿，出来几秒后塌一跨 |
| `PalmHotelSolid` | 人走近时让墙和碎块变实，让火箭和手雷炸得动 Lido。平时就跑，带 `-PalmHotelRecorded` 才停 |
| `PalmRubbleSound` | 塌楼、碎块、玻璃、撞墙的声音 |
| `PalmPreload` | 开局把枪、举枪走路的动作、撞坏的车和废墟的材质读进来，并且先画一次，免得第一次用到时卡一下。声音由 `PalmSound` 自己先读，爆炸由 `PalmBlastFx` 自己先读 |
| `PalmPackBlock` | 把塔楼造出来，再把爆炸转给它。文件里大半是没启用的旧楼，可是旧楼的零件表和模型别删：造塔楼前要先装一遍，缺一个就不造 |
| `PalmPackBlast` | 爆炸打到楼的统一入口 |
| `PalmBlast`、`PalmWorldDamage` | 街上的东西被撞飞、炸飞，过后悄悄放回原位 |
| `PalmBlastFx` | 爆炸的火光、烟、灯：先是白亮的火球，再是裹着火星的黑烟，最后留一阵慢慢熄掉的火。每种爆炸由哪几层拼成，写在 `DefaultPalmBlastFx.ini` 的 `+Pieces`。火星不用特效自带的 `sparks` 那层：它紫白发亮，活三秒，近了像一颗颗弹来弹去的白球；换成 `PalmCrashFx` 的 `Embers`，由黄变红的细线（`palm.CrashFx 0` 用回自带的）。冲击波那层 `refraction` 会把整栋楼扭弯，也不用。火球那层动画烧完会变成一大片黑幕，糊住画面一秒多，所以 `ThinFilm` 让它烧完就退，由 `PalmPuffs` 的烟接上（`palm.Puffs 0` 照旧） |
| `PalmPuffs` | 爆炸、撞车、漏水的烟、汽、灰。一共 260 张卡片，从远到近排好再画，同一团烟朝太阳的一面亮、背面暗。`palm.Puffs 0` 时爆炸用回旧烟 |
| `PalmImpactFeedback` | 撞车、撞飞东西、子弹打在东西上的响声和碎屑，爆炸的镜头震动和焦痕，两张图都有。是什么材质按材质名认，表在 `Tells`。撞车和爆炸时手柄会震（`palm.PadRumble 0` 不震） |
| `PalmPackPaintTest` | 名字像测试，其实酒店的窗户和台基靠它换材质，别删 |

### 数据表和自动试玩

这几张表是程序或工具写出来的，不用手改；谁用它写在后面。

| 文件 | 管什么 |
| --- | --- |
| `PalmPlaytest` | 照剧本自己玩：按键、转视角、截图、录像、量帧长，写 `results.json`。每种步骤怎么写在文件开头，剧本在 [Tools/Playtest](../Tools/Playtest)，怎么跑见 [build.md](build.md)。发布版里没有 |
| `PalmVehicleCabin.h`、`PalmVehicleCabins.inl`、`PalmVehicleDoors.inl` | 每种车的车内镜头位置和前门位置，`PalmVehicle` 用。座位那两张表的格式也在 `PalmVehicleCabin.h` |
| `PalmSpriteAtlas.inl` | 屏幕界面的小图在整张大图里的位置，`PalmDetailHUD.inl` 用 |
| `PalmWorldDamageCatalog.inl` | 哪个模型是长椅、垃圾桶、桌子……，`PalmWorldDamage` 用 |
| `PalmPopulationSpots.inl` | 旧地图上行人站哪里，`PalmPopulation` 用。海滩城的在 `PalmMapBeach_Walk.inl` |
| `PalmGroundTable.inl` | 旧地图的路面贴什么，`PalmGroundFinish` 用 |
| `PalmPortSelfTestBody.h` | `Public/ph/` 那些规则的自测，`PalmPortCore` 用 |

### 只在 Miami 上跑的

`PalmHotel`、`PalmPropFracture`、`PalmWorldInstances`、`PalmGroundFinish`、`PalmColorGrade`、`PalmSceneLighting`。改这些，在发布版里看不到变化。

## 开关怎么读

大多数功能的开关分三层，后面的盖前面的：

1. 代码里的默认值
2. [Config](../Config) 里的 `DefaultPalmXxx.ini`
3. 启动参数 `-PalmXxx=`

读完写进控制台变量 `palm.Xxx`。照 [build.md](build.md) 编出来的开发版里，按 `~` 打开控制台，输入 `palm.Xxx 1` 就能当场改。想知道一个开关现在是几、从哪来的，在开发版日志里搜 `PALM_`，多半有一行 `start value=… from=config`。发布版默认不写日志，也打不开控制台，只能用启动参数，Mac 上接在 `./play.command` 后面写。

用 `-game` 打开或者打包以后，程序会自己带上发布版那 38 个开关，日志里有一行 `PALM_START`。不想要它们，加 `-PalmBare`，一个都不接。

在编辑器里直接点运行时不带它们：先停在标题页，天是傍晚，车只有 16 辆，没有警察，也没有能炸塌的酒店和 Lido 大堂。想和发布版一样，运行方式选 Standalone Game（独立进程），它就是 `-game`；或者打开编辑器时，把 [GulfPrototype.cpp](../Source/GulfPrototype/GulfPrototype.cpp) 里 `GReleaseSwitches` 那一串自己写在命令后面。

有的开关在引擎启动时读，有的在打开地图时读，有的第一次用到才读。想知道是哪种，搜它的 `-PalmXxx=`，看写在哪个函数里。

有几个例外，只认启动参数，写在 ini 里没用：

- `-PalmClipBlock=1`：给酒店清地。不带它，塔楼和大堂都不会造出来
- `-PalmHotelNew=`、`-PalmHotelNewCollapse=`、`-PalmHotelLobby=`：能炸塌的塔楼、第几炮塌、Lido 大堂
- `-PalmHotelRecorded`：录片时的旧样子，Lido 不怕手雷和火箭，墙挡不住走路的人和镜头，塔楼的碎块托不住人
- `-PalmCover=0`：读城市时不要封面，照旧是黑幕。自动试玩默认就不出封面，要拍它就写 `-PalmCover=1`
- `-PalmClipPolice=1`：警察。不带它，海滩城怎么开枪都不涨星
- `-PalmCarWreck=`、`-PalmCarGrenade=`：撞穿大堂时车身变形、车上扔手雷
- `-PalmLookPreset=RefDay`：晴天，开局由时钟接手，从金色傍晚往下走。还可以写 `BlueDay`（更蓝的天）、`CloudDay`（多云）、`Night`（黑夜），这几套时钟不碰，光就停在那里。ini 里写了会被改回傍晚

## 想关掉哪一样

新东西大多各有一个开关，默认开着。在控制台里写开关名和 0，比如 `palm.Birds 0`，就没有这一样，多半马上生效；标了“开局时读”的，要在开局之前写。下面按看得见、听得见的东西排，只挑常用的，括号里是写 0 以后变成什么。调大小、调亮度的没列：在源码里搜 `TEXT("palm.`，全都能找到，每个后面跟着一句英文说明。

| 哪方面 | 写 0，就没有这一样 |
| --- | --- |
| 街上的人 | `palm.Life` 坐着的、弹唱的、门口聊天的，全部<br>`palm.Life.Seats` 坐着的客人<br>`palm.Life.Doors` 门口和路边站着聊天的<br>`palm.Life.Busker` 在你附近弹唱的和围着听的（弹唱的人回到原来的地方）<br>`palm.Life.Lantern` 弹唱的人面前那盏提灯<br>`palm.Life.Night` 天黑后多出来的客人<br>`palm.Life.Walks` 结伴的、慢跑的，迎面让路<br>`palm.Life.InOut` 进出店门的<br>`palm.Life.Mind` 下雨躲开、撑伞，听见枪响先蹲下<br>`palm.Life.Stances` 站着聊天的插兜、抱胸、叉腰（多半垂着手）<br>`palm.Life.Heights` 高矮不一、快慢不一<br>`palm.Walk.Gather`、`palm.Life.Seats.Follow` 没人看见的路人、客人，挪到你看着的地方来（只挪 125 米以外的）<br>`palm.FarCrowd`、`palm.FarCrowd.Seats` 远处走路的、远处坐着的 |
| 人的皮肤和衣服 | `palm.Skin` 新的皮肤、眼睛、头发、布料和墨镜，淋雨会湿，全部（素材原来的样子）<br>`palm.Skin.Sharp` 镜头切过去，近处的人马上清楚（过几秒才清楚）<br>`palm.Cloth` 染过的衣服留着布纹（整件一块平色）<br>`palm.PoliceKit` 警察的大檐帽、警徽、腰带、头盔和背后的字（只剩衣服颜色）<br>`palm.FaceLight.Near` 近处人眼睛里的一点亮，电影镜头拍主角时的补光 |
| 路人的反应 | `palm.React` 躲车、抱怨、围观、转头，全部（路人还是会躲你的车，用原来的简单躲法）<br>`palm.React.Stare` 转头看警车和飞车<br>`palm.Melee.Ragdoll` 倒下时全身瘫软，被炸伤没死的也掀翻在地（死了才倒，身子直直地歪下去） |
| 车流 | `palm.Traffic.Lights` 红灯停<br>`palm.Traffic.Temper` 各有各的脾气<br>`palm.Traffic.Siren` 给鸣笛的警车让路<br>`palm.Traffic.Ahead` 远远看见挡路的车和人，减速、打灯、绕过去；跟车留间距；见黄灯就停<br>`palm.Traffic.Jam` 互相堵死时有一辆先让<br>`palm.Drivers` 近处车里的司机<br>`palm.Drivers.First` 最近的三辆先有司机<br>`palm.Drivers.Quarrel` 撞了车，司机下来说几句<br>`palm.Cabs` 出租车上下客<br>`palm.Fare` 招手搭你车的人<br>`palm.LampPlaces` 车灯的光长在灯罩里，等灯时不灭<br>`palm.CarSignals` 刹车灯、转向灯<br>`palm.CarSignals.Halo` 刹车灯周围的光晕，你的车和离得远的车才有<br>`palm.CarSignals.Road` 车灯照在路上的光<br>`palm.CarSignals.CabSign` 出租车亮着的顶灯<br>`palm.CarPaint` 各种车漆和旧车（开局时读） |
| 警察 | `palm.PoliceShoot` 开枪<br>`palm.Squad` 互相配合，全部<br>`palm.Squad.Cover` 躲在车后<br>`palm.Squad.Talk` 警员喊的话写在屏幕上（只剩声音）<br>`palm.Squad.Search` 跟丢后分头找<br>`palm.Squad.Sight` 各看各的，先起疑再认出你，喊了别人才知道（看见胸口就算，一人看见全队知道）<br>`palm.Squad.Hunt` 两人一组往巷子里、车后头找（各找各的，不进巷子）<br>`palm.Squad.Rest` 找不到就说一声，收枪，先后走开（同时转身走，枪当场没了）<br>`palm.Squad.Torch` 夜里打手电<br>`palm.Squad.Map` 小地图上他们在找哪里、朝哪边看（只有点）<br>`palm.Stars.Steps` 躲着的时候星星一颗一颗掉（到点一起清掉）<br>`palm.PoliceDoor` 走到车门边叫你下车<br>`palm.PoliceCrew` 斜着停车、开门下来<br>`palm.PoliceCrew.Back` 你开车跑了，警员先跑回车上（空车自己追，人留在路上）<br>`palm.Police.Chase` 几辆警车分头追、并排、截、封路口（一辆巡逻车和一辆特警车排着队追）<br>`palm.Police.Chase.Truck` 你开车时特警车四颗星才来（两颗星就来）<br>`palm.Police.Chase.Radio` 对讲机里的话写在屏幕上<br>`palm.Police.Strobe` 警灯贴着灯条双闪，各闪各的（飘着的光球，同拍）<br>`palm.Police.Hush` 到了跟前收警笛<br>`palm.Police.Dim` 警灯又小又暗，红是红、蓝是蓝，夜里灯条和车头灯也暗下来（又大又亮、中间发白，夜里也不暗） |
| 城市的样子 | `palm.NightWindows` 夜里窗户有亮有暗<br>`palm.NightNeon` 霓虹会动<br>`palm.Strings` 后街的灯串和彩旗<br>`palm.CafeLights` 伞下的灯和蜡烛<br>`palm.WestEnd` 后街的树、路灯和小店<br>`palm.SkyTraffic` 天上的飞机和飞艇<br>`palm.SkyTraffic.Beams` 探照灯<br>`palm.Horizon` 海上的船<br>`palm.Birds` 海鸥和鸽子<br>`palm.StreetAir` 纸屑、落叶和井盖热气<br>`palm.Signals` 红绿灯亮起来 |
| 街边的东西 | `palm.Shoulder` 人撞得开桌椅、纸箱<br>`palm.Hedge` 车冲得过树篱<br>`palm.Shrub` 车压得倒灌木<br>`palm.Houses` 后街的楼有实体（人和车又能穿进去） |
| 时间和天气 | `palm.Weather` 时间和天气，全部<br>`palm.Weather.Clock` 时间自己走<br>`palm.Weather.Rain` 阵雨<br>`palm.Weather.Thunder` 闪电<br>`palm.Weather.Golden` 新的金色傍晚和蓝调时刻（回到原来的傍晚）<br>`palm.Weather.OneByOne` 天黑时路灯和招牌一盏一盏亮（改成一起亮）<br>`palm.Weather.WetGlow` 湿路上的灯影 |
| 声音 | `palm.City.Sound` 新的城市底声（回到原来的两条循环）<br>`palm.City.Recorded` 海浪、海鸥、街道、人声的长录音（换成短循环）<br>`palm.Sound.Recorded` 喇叭、碎玻璃、尖叫的录音（换成合成的）<br>`palm.City.Music` 店门口和车里的音乐<br>`palm.City.Events` 喇叭、狗叫、笑声<br>`palm.City.Storm` 雷声<br>`palm.City.Alarms` 爆炸惊响的汽车警报，爆炸和枪声惹来的狗叫<br>`palm.City.FarSiren` 远处的警笛<br>`palm.City.SkySound` 飞机声<br>`palm.Sound.Room` 枪声和爆炸的回声<br>`palm.Sound.Ears` 耳鸣<br>`palm.Sound.Cabin` 车里听外面变闷<br>`palm.Sound.Siren` 警笛音高变化<br>`palm.Sound.Boom` 爆炸的低频<br>`palm.Sound.Slow` 慢动作时声音发闷<br>`palm.Sound.Limit` 压住总音量 |
| 镜头 | `palm.Shots` 新的导演（回到原来的四种机位）<br>`palm.Shots.Edit` 按场剪辑，一个镜头接一个（各挑各的，隔一阵回到身后）<br>`palm.Shots.Idle` 放着不动时，镜头自己拍<br>`palm.Shots.Moments` 爆炸、撞车、塌楼时切过去<br>`palm.Lens` 电影镜头的效果，全部<br>`palm.Lens.AtOnce` 切过去的第一帧就有黑边和调色<br>`palm.Lens.Bars` 上下黑边<br>`palm.Lens.Focus` 背景虚化<br>`palm.Lens.Grade` 调色<br>`palm.Lens.Hand` 手持的晃动<br>`palm.Lens.Rumble` 爆炸后的余震<br>`palm.Lens.Slow` 慢动作 |
| 主角自己玩 | `palm.Auto.Say` 屏幕上那行小字<br>`palm.Auto.Day` 一天的安排（只剩散步和开车，堵着也照旧等）<br>`palm.Auto.Patience` 先做两件走着去的事再开车；堵久了绕开、拐弯或者下车走路，太晚了放客人下车（不先走路，堵着照旧等）<br>`palm.Auto.Rescue` 走不过去时退回来、换条路，穿墙的近道尽量不走（只会跳，近道照走）<br>`palm.Auto.Trouble` 惹事<br>`palm.Auto.Fight` 和警察对打<br>`palm.Auto.Flee` 钻巷子躲起来<br>`palm.Auto.Race` 空路上踩到底<br>`palm.Auto.Lights` 等红灯<br>`palm.Auto.Glance` 走路、等灯时四处看看（写 2 是只在开车时看）<br>`palm.Auto.Ease` 起步和停步有快慢，边走边想路，打招呼先走近两步 |
| 画质和帧率 | `palm.Quality` 画质三档<br>`palm.Quality.Auto` 清晰度自己升降<br>`palm.Map.LampThrift` 省灯<br>`palm.Pose` 看不清的人少换几次姿势<br>`palm.Life.Detail` 38 米外的人不投影子、用粗模型<br>`palm.Weather.Spare` 帧率跟不上时，少画一半雨丝和灯影<br>`palm.Tidy` 挑时候清内存<br>`palm.FaceLight` 背光时给人脸补的光 |

有两个反过来，默认关着，写 1 才有：`palm.Squad.Harmless` 警察打你不掉血，`palm.Fps.Show` 右上角显示帧数。

`palm.Police.Chase.Near` 是最近几辆警车点亮真灯、响警笛，默认 3，写 0 就都没有。

写了 0 想改回来，最省事是重开游戏，全都回到默认。不想重开，大多写 1 就行；上面这张表里，只有这几个原来的数不是 1，要写回原来的数：`palm.FarCrowd` 40，`palm.FarCrowd.Seats` 36，`palm.Life.Night` 16，`palm.Drivers` 5，`palm.Drivers.Quarrel` 2，`palm.CarSignals.Halo` 5，`palm.CarSignals.CabSign` 2.5，`palm.SkyTraffic.Beams` 0.09，`palm.FaceLight` 0.5；`palm.Quality`、`palm.Weather.Clock`、`palm.Weather.Rain` 都是 -1。

## 想改什么，去哪里改

改了配置没反应，先看 [GulfPrototype.cpp](../Source/GulfPrototype/GulfPrototype.cpp) 的 `GReleaseSwitches` 里有没有管同一件事的，参数会盖过配置。现在被参数写死的有：主角外形、车流数量、开局用哪一段、房子用哪套颜色、第几炮炸塌酒店、特警车的速度。

同一个参数写了两遍，前面那个算数。程序把自己那串接在最后面，所以你在命令里写的会赢。

| 想改 | 去哪里 | 留意 |
| --- | --- | --- |
| 走路、慢跑速度 | `DefaultGame.ini` 里 `Name="BF"` 那行的 `WalkSpeed`、`JogSpeed` | 同一行的 `JogFrom`、`SprintFrom` 是换动画的分界，速度过了线，播的动画也跟着变 |
| 冲刺速度 | `DefaultPalmRun2B.ini` 的 `SprintSpeed` | `BF` 那行的 `SprintSpeed` 不管主角冲多快，但松开冲刺后的减速、徒步警员追人都按它算。行人逃跑另写在 `PalmPed.cpp` 的 `Alarm`，每秒 3.6 到 4.5 米 |
| 枪的弹夹、射速、伤害、后坐 | `GulfCharacter.cpp` 的 `Arsenal` | 开局的子弹数在 `GulfCharacter.h` 的 `Clips` 和 `Reserves`。后坐是 `Kick`、`KickTime`，霰弹粒数是 `Pellets`，伤害按每一粒算 |
| 火箭、手雷的伤害和半径 | `PalmAction::BlastDamage` 里的 160、`Near`、`Far` | 主角最多掉 45。车上扔的也走这里 |
| 多少分一颗星、多久清星 | `GulfCharacter.cpp` 的 `Thresholds` 和 `ClearTimes` | 开一枪至少一颗星，打火箭至少两颗，写在 `PalmWantedNow::Least`。改 `Public/ph/Heat.h` 没用 |
| 塔楼放在哪 | `DefaultPalmMapBeachLot.ini` 的 `Origin` 和 `Yaw` | `DefaultPalmHotelBlock.ini` 里同名的会被它盖掉 |
| 多近、多久会被抓 | `PalmPed.cpp` 里调 `Arrest` 的那几行 | |
| 警察开枪有多准、多疼 | `PalmPoliceFire.cpp` 开头那几个常量 | 不想让他们开枪，在设置页里改，或者 `palm.PoliceShoot 0`。你六秒没挨打会慢慢回血，回到 50 为止，写在 `GulfCharacter.cpp` 的 `Tick` |
| 停车以后多久被叫下车、警员站在哪儿 | `PalmPoliceDoor.cpp` 的 `Waits` 和 `PlacesAt` | `palm.PoliceDoor 0` 就回到原来的样子：他们只在车边站着 |
| 车的极速、加速、刹车 | 摩托、重车、跑车在 `PalmRoadDynamics.cpp` 的 `Configure`，普通车在 `PalmRoadDynamics.h` | 特警车还要和 `-PalmPoliceSwatTop=`、`-PalmPoliceSwatMotor=`、`-PalmPoliceSwatBrake=` 比，取大的 |
| 加一种新车 | `PalmVehicleData.inl` | 还要在 `PalmVehicleSeats.inl` 里加一行座位，漏了就选不出车门，上不了车 |
| 普通警车追人的速度 | `PalmChase.h` 的 `Engine`：近处的极速和加速，落得越远越快 | `DefaultPalmPoliceNear.ini` 的 `Top` 只管你没开车时来的那一辆，和 `palm.Police.Chase 0` 的时候 |
| 几颗星来几辆警车 | `PalmChase.h` 的 `Wanted` | `palm.Police.Chase.Cars 3` 就最多三辆，0 是按星星来 |
| 路障留多宽的口子、多久来一次 | `PalmChase.h` 的 `Opens`，`PalmChase.cpp` 的 `ShareOut` | 不是正式版时，被追着开车的时候输入 `palm.Police.Chase.Try block 100`，前面 100 米就横上两辆 |
| 车流数量 | 启动参数 `-PalmTrafficCount=` | 超过 40 辆，再写 `-PalmTrafficCap=`，最多 80 |
| 海滩城的行人数量 | 启动参数 `-PalmWalkCount=`，0 到 60，不写是 30 | `DefaultPalmPeople.ini` 的 `Count` 在海滩城不起作用 |
| 录像多清楚、留多长、占多大 | `palm.Clips.High`（最高多少线）、`.Rate`（每秒几张）、`.Megabits`、`.Before`（事前几秒）、`.Room`（最多占多少 MB） | 关掉用设置页的“自动录像”，或者启动参数 `-PalmClips=0`。放到别处用 `-PalmClipsOut=` |
| 主角自己玩时做什么 | `PalmAuto.cpp`：每件事做多久写在各处的 `Go(…, 秒)` 里，挑哪辆车在 `ChooseCar`，惹什么事在 `MakeTrouble` | 开车的快慢、跟车多远、绕不绕，在 `PalmAutoDrive.cpp` 的 `Step`；超车在 `Pass`。多慢算堵也在 `Step`（搜 `SlowFor`），堵多久才动手在 `PalmAutoDrive.h` 的 `IsJammed`，先试哪样后试哪样在 `PalmAuto.cpp` 的 `AtWheel`。不要它惹事，`palm.Auto.Trouble 0` |
| 多久有人招手、给多少钱 | `PalmFare.cpp`：隔多久在 `Free` 里，路费和时限在 `Choose` 里，奖和罚在 `Pays` 里 | 去处从车道表里随便挑，离你 250 到 700 米 |
| 车里坐几个司机、多远才有 | `PalmDrivers.cpp`：个数是 `palm.Drivers`（默认 5），距离是 `Nearby` 和 `Leaves`；被枪指多久才下车在 `Aim` 里，听见枪响多半会不会弃车在 `Frighten` 里 | `palm.Drivers 0` 就回到原来的样子：车流里的车都是空的 |
| 海滩城里会下车抓人的警员 | 启动参数 `-PalmWalkPolice=`，不写是 4，另有 2 个特警 | 写 0 就回到原来的样子：只有警车追，没人下车。会不会开枪是另一样，在游戏的“设置”里，也可以用 `palm.PoliceShoot` |
| 开局位置 | `DefaultPalmBeachOursStart.ini` 的 `[now]` | 停在旁边的车写在 `PalmMapBeach_OursStart.inl`，不跟着挪 |
| 主角外形 | 启动参数 `-PalmOursHero=`，填外形编号 | 带 `-PalmDevKeys` 启动时，按减号键在 `DefaultPalmOursHero.ini` 列的几个里轮换 |
| 皮肤多亮，布料多糙 | `PalmSkin.cpp` 开头的几张表：`PalmSkinGain` 每组肤色提亮几倍，`PalmTones` 同一张脸的几种肤色，`PalmClothKinds` 每种布有多糙、褶子多深、湿了多暗 | 想现场比，用 `palm.Skin.Light`，改完要写 `palm.Skin 0` 再写 1 |
| 警服的颜色，谁当警员 | `DefaultPalmPoliceLook.ini` | 戴装备时看 `KitMale`、`KitFemale`、`KitShirt`，不戴时看另外几行 |
| 晴天、黑夜的画面 | `DefaultPalmBeachLook.ini` 的 `[RefDay]`、`[BlueDay]`、`[CloudDay]`、`[Night]` | `Base=` 是从上面哪一套接着写；`SeaEdgeSpecular`、`SeaEdgeRoughness` 管海面远处的反光；`Daylight=0` 表示这是夜里 |
| 一天多长、几点换成哪种光 | `PalmWeather.cpp` 的 `FineKeys`：每行一套预设、几点、到下一行用几秒。`palm.Weather.Hours 0` 时用原来的 `GoldenKeys` | 一圈现实里约 26 分钟（各段的秒数加起来是 1590），进城一分钟后开始走。`palm.Weather.Clock 0` 停在这个钟点，`palm.Weather.Speed 4` 走快四倍，`palm.Weather.Go night` 直接换到夜里，`palm.Weather.Rain 1` 马上下雨 |
| 开局那种金色傍晚 | `DefaultPalmBeachLook.ini` 的 `[Golden]`；后面依次是 `[SunsetGold]`、`[LastLight]`、`[Embers]`、`[BlueAir]`、`[MoonNight]`、`[LateNight]`、`[FirstBlue]`、`[FirstSun]`、`[MorningGold]`、`[Forenoon]`、`[NoonSun]`、`[Afternoon]` | `palm.Weather` 开着时画面走这十三套；`palm.Weather.Hours 0` 时走原来的八套（`[Afterglow]`、`[BlueHour]`、`[NightCity]`、`[FirstRose]`、`[DawnGold]`、`[NoonClear]`）。新的接着老的写（比如 `[MoonNight]` 接 `[NightCity]`）。它们用 `Base=` 接着老的几套写（`[Golden]` 接 `[RefDay]`，`[NightCity]` 接 `[Night]`，`[NoonClear]` 接 `[Noon]`），自己没写的数照旧从老的那套来，所以改 `[RefDay]` 会连带改到大半天；只想改一段，就把那一行写进那一段。不重开也能试：`palm.Weather.Look Golden SkyIntensity 1.5` |
| 招牌上的字 | `DefaultPalmBeachOursSigns.ini` 的 `Words` | Lido 门头在 `PalmHotelLobby.cpp` 的 `Letters`，只会拼 L、I、D、O、H、T、E。大地图上的酒店名在 `PalmMapBeach_MiniMap.inl` |
| 房子颜色 | `DefaultPalmBeachOursPaint.ini` 的 `[A]` | 另外三套，带 `-PalmDevKeys` 启动时按 7 换。没有认楼表时，打包的程序刷不上颜色，要用 `UnrealEditor … -game` 看 |
| 爆炸的大小和亮度 | `DefaultPalmBlastFx.ini` | 晴天里 `PalmBlastFx.cpp` 还会再乘一遍，搜 `bBrightBurst`。烟自己发的光在 `PalmMapBeachFlash.cpp` 里定死成 0.2；烟的深浅是 `SmokeLo`、`SmokeHi`，海滩城天没黑时再乘 `SmokeMapDay`，天黑后改乘 `SmokeDusk`、`SmokeDark`。`palm.Puffs` 开着时，火箭、手雷、特警车爆炸的烟不走这张表，归 `PalmPuffs`，多大在 `PalmBlastFx.cpp` 的 `SmokeSize` |
| 枪口火，弹着的灰和火星 | `DefaultPalmBlastFx.ini` 的 `Muzzle`、`MuzzleBig`、`HitDust`、`HitSand`、`HitSpark` | |
| 第几炮炸塌酒店 | 启动参数 `-PalmHotelNewCollapse=`，不写是 3，发布版是 1 | 只管第几炮塌。要录片时的旧样子，加 `-PalmHotelRecorded` |
| 多快能撞飞桌椅 | `PalmWorldDamage.cpp` 的 `Response`，每行第一个数，单位厘米每秒 | 重过 40 公斤的东西，再低也要 200 |
| 撞飞的东西多久放回去 | `DefaultPalmPropBlast.ini` 的 `PutBackSeconds` | 时间到了，还要主角走开 80 米又看不见，才会放回去 |
| 换一段动画 | `DefaultGame.ini` 的 `+Clips=` | 新动画的脚步数据要补进 `PalmStrideData.inl`，缺了不报错，只是步子对不上。有几处把动画名写死在代码里，先全文搜一遍旧名字 |

## 别让还在用的对象被回收

虚幻会定期回收没人用的对象。它认两种引用：标了 `UPROPERTY` 的，和用 `AddToRoot`、`TStrongObjectPtr` 专门登记过的。裸指针它看不见。

打包版还多一个坑。每个类都自带一份样板，叫类默认对象，`GetDefault` 和 `GetMutableDefault` 拿到的就是它。打包版把这些样板放在一个永久池里，回收时连它们的 `UPROPERTY` 也不看。编辑器里没有这个池子，所以在编辑器里怎么走都不崩。

1.0.1 一走路就闪退，就是两样碰到了一起。平常站、走、跑的动画，每个人身上还用 `UPROPERTY` 记着一份，没事；起步、停步、转身那些（`FPalmLead`）只存了裸指针，唯一的 `UPROPERTY` 记录在 `UPalmMotionLibrary` 的默认对象上。动画被收走，下一次起步就读到了已经释放的内存。

现在有两道保护，有一道就不会崩：

- `UPalmMotionLibrary::LoadFamily` 载入一段动画，马上 `AddToRoot`
- [DefaultEngine.ini](../Config/DefaultEngine.ini) 里的 `gc.MaxObjectsNotConsideredByGC=0` 关掉那个池子

写新代码时：

- 游戏里载入的对象，放进 Actor、组件或子系统的 `UPROPERTY`
- 普通结构体或全局变量里要留住一个对象，用 `TStrongObjectPtr`，`PalmDetailHUD.inl` 的 `Atlas` 就是这样
- 只存了裸指针，或者只能挂在默认对象上，就 `AddToRoot`
- 不归你留着、还在的时候才用一下的，用 `TWeakObjectPtr`，用之前先判空。一直要用的别这样，它会悄悄消失
- 定时器的回调里要清掉这个定时器，把 `ClearTimer` 放在最后一行。它一清，回调连同捕获的 `this` 当场就没了

## 只有打包版才出的错

编辑器里一切正常，打包以后才崩，除了上一节说的回收，还有这两样：

- 别用 `DuplicateObject` 复制模型。引擎会把复制出来的导航碰撞当成没打包好的数据，直接报错退出。1.0.1 在车上用手雷炸毁特警车就会这样，现在改成让一个看不见的球带着轮子飞。真要一份新模型，照 `UPalmCarWreck::Make` 那样从头造。
- 代码要读模型的顶点，就给那个模型勾上 `Allow CPU Access`，不然打包后读不到。`PalmWeaponWheel` 会先查这一项，`PalmCarGrenade` 没查。

还有一样不会崩，只是看着不一样：雨天整条街变湿变暗，靠的是引擎的 `r.Roughness.Max` 和 `r.DiffuseColor.Max`，这两个在正式版（Shipping）里不起作用，只剩步道变暗、水坑和灯影。要发正式版，先试试 `palm.Weather.WetWay 2`，它给路面和步道换上自己的湿贴图。

## 容易踩的坑

- 发布版看到的晴天，是拿傍晚那张灯光关卡改出来的。所以 `DefaultPalmBlastFx.ini` 里 `Day` 那一列用不上：火光和光片主要看 `Night`；`+Lights` 那几行，`Sunset` 和 `Night` 都管用，要一起改。
- `PalmMapBeachInt` 里装的是路灯，类名叫 `UPalmMapBeachLamps`。
- `PalmWorldDamage.cpp` 里有两个 `if` 叠着写、没加大括号，意思是两个条件都成立才返回。中间插一行，意思就变了。
- 1.0.1 里 `-PalmHotelNewCollapse=` 只要出现，不管是几，Lido 就不怕手雷和火箭，墙也挡不住走路的人和镜头，塔楼的碎块托不住人。这份源码把这几样分开了：那个参数只管第几炮塌，旧样子要加 `-PalmHotelRecorded`。
- 主角的 `MaxWalkSpeed` 有四处代码在改。`AGulfCharacter::UpdateSpeed` 和 `PalmLoco2A` 直接写；`PalmRun2SeamB` 和 `PalmRun2Game` 先看现在的值是不是自己上次写的，再决定还不还原。要加一种速度，加在 `UpdateSpeed` 里，别在别处写。
- 开车时按 K 是电影镜头，谁都能用。走路时的 K，还有 H、B、O、U、J、7、8、9、0、减号、等号，是开发用的切换键，只有带 `-PalmDevKeys` 启动才有效，编辑器里也一样。走路时按了 K，走跑就换成另一套动作和速度，再改 `BF` 那行就没反应。觉得自己改坏了，先重开一次。
- 每座楼躺着的碎块超过 600 块，就收走没人看得见的小块。这个数是 `palm.HotelNew.MaxBodies`。
- 车流按距离只省了一点：离镜头和主角 90 米以外的司机隔一帧想一次（`palm.Traffic.Rest`），车身的位置照样每帧都算，80 辆一辆不少；110 米以外、停在平路上或跑在平路上的，找地面的射线 4 步省 3 步（`PalmRide`）。想提速先看这里。
- 认图只看名字的结尾。测试用的地图要以 `CityBeachStrip` 结尾，不然什么都不开，也不报错，只在日志里写一句 `record=none`。
