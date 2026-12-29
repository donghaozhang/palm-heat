# Palm Park 棕榈

三种树是用 [TreeGen Studio 2.31.0](https://github.com/SamG-Coder/ProcThreeTree/releases/tag/v2.31.0) 的程序化配方生成的。原作者为 SamG-Coder 和贡献者。原始 MIT 声明随游戏资源放在 [TreeGen-LICENSE.txt](../Resources/PalmDetail/Arcade/TreeGen-LICENSE.txt)。分发衍生的树或 GLB 时一并保留声明。

| 模型 | 配方 | 种子 | 树干三角面 | 树冠三角面 |
|---|---|---:|---:|---:|
| CoralFan | Bismarck Palm | 769 | 4618 | 4536 |
| KeysCoco | Coconut Palm | 769 | 3758 | 6840 |
| PierFan | California Fan Palm | 2213 | 5054 | 7632 |

### 生成

[配方和指纹](../Tools/Interiors/trees.json) 包含每棵树的参数、文件摘要及包围范围。工具在工作副本之外的空目录运行。下面的示例从仓库根目录执行，三个目标目录可改为外置盘上的临时目录。需要 Node 22、NumPy 和 Pillow。JPEG 和 PNG 编码库的版本会影响文件摘要。

```sh
trial=$(mktemp -d "${TMPDIR:-/tmp}/palms.XXXXXXXX")
mkdir -p "$trial/Tools/Interiors" "$trial/Resources/PalmDetail/Arcade"
cp Tools/Interiors/grove.mjs Tools/Interiors/grove.py Tools/Interiors/pier.py "$trial/Tools/Interiors/"
cp Resources/PalmDetail/Arcade/TreeGen-LICENSE.txt "$trial/Resources/PalmDetail/Arcade/"
cd "$trial"
npm install --ignore-scripts --no-audit --no-fund --save-exact three@0.187.0 threejs-tree-gen@2.31.0
node Tools/Interiors/grove.mjs glb
python3 -B Tools/Interiors/grove.py glb phm
```

### 游戏内

模型按半尺寸存储，放置时恢复比例。每棵树的树冠与树干各用一个独立的网格。保留树干缠绕的纹理坐标、叶片的透空边缘、表面法线、环境遮蔽和粗糙度。树冠把不同叶色分为四组，每组使用原图集的一个副本，缩小纹理时保持轮廓覆盖率。

树干按水平截面分段做阻挡。树冠投影，允许车辆和镜头通过。位置随场景地面高度调整。此处用的是静态模型，没有运行外部编辑器插件或 FBX 风动画。原地图的树保持不变。

在有 Palm Park 商店的地图打开游戏，查看维修棚两侧、临街草坪和远端公园。用 `-PalmNoGrove` 关闭新增树作同机位对照。`-PalmShopSurvey` 会输出 PALM_TREE、PALM_GROVE 和 PALM_GROVE_CHECK。后者分别检查树干内外的射线和树冠的碰撞开关。还需从游戏内步行和车载视角检查树根、行人路线和驾驶视野。
