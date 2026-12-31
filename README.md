# 守林人的陈列室 · 迷你三维展厅

计算机图形学 PBL 小组项目。7×4 格点房间、桌子、羊皮纸、自由/格点参观模式已跑通；第二周已先接入**草稿占位物 + 占位机位 + 2K 羊皮纸纹理 + 人物棋子展品**，让 C/D/E 能先做实验，后续再替换正式模型/位置。

> 给协作 Agent 的完整工作说明在根目录 [AGENTS.md](AGENTS.md)。如果只读一份文件，读 `AGENTS.md`。

## 目录

```text
FINALPBL/
├── README.md                 # 本文件：项目说明
├── AGENTS.md                 # 给协作 Agent 的代码地图/约束/分工
├── .gitignore
├── 开题方案/                  # 开题 PPT、PDF、平面图、讲稿、分工表
├── 计算机图形学原理_PBL任务书_迷你三维展厅.pdf
└── code/
    ├── main.cpp              # 场景、相机、输入、渲染调度、旧管线兼容
    ├── My_*.h                # 课程已有模块（模型、V/P、裁剪、光栅、光照、纹理、阴影、曲线、曲面）
    ├── My_Grid.h             # 7×4 格线数据
    ├── clip_utils.h          # Lesson5 2D 线段裁剪/Bresenham
    ├── third_party/glut/     # 课程 Windows 32 位 GLUT（VS 构建用）
    ├── screenshots/          # 所有预览/截图/headless 输出
    ├── assets/               # 旧船 OBJ 与旧纹理（当前未启用）
    ├── Makefile              # macOS 构建
    ├── CMakeLists.txt        # Windows(Visual Studio)/macOS 通用构建
    ├── build_windows.bat     # Windows x86 命令行构建
    └── README.md             # 运行方式与操作说明
```

## 快速开始

### macOS

```bash
cd code
make
./main                                   # 打开窗口
./main --headless --out screenshots/p2_box.ppm
./main --headless --gridview --out screenshots/grid_debug.ppm
```

### Windows（原版 Visual Studio）

```bat
cmake -S . -B build -A Win32
cmake --build build --config Release
build\Release\main.exe
```

或者用 x86 Native Tools Command Prompt 运行 `build_windows.bat`；也可用 VS「打开文件夹」选 `code`，平台选 **Win32/x86**。详细步骤见 [code/README.md](code/README.md#windows-同学怎么编译原版-visual-studio)。

## 当前状态

已经完成：

- 7×4 格点房间 box（只放大 XZ 平面：每格 2.0，房间 14×8×4.2，人物眼高/碰撞半径不变）；
- 3×2 桌子（桌高 1.125）和桌上羊皮纸平面；
- `SceneObject` + `g_scene` 场景对象列表，`renderScene()` 已按列表渲染；
- 第一人称相机 `CabinCamera`：自由模式（眼高 2.0）/ 格点模式（眼高 1.8，四个 90° 朝向）；
- `F` 切换两种模式，`R` 回 P2，`W/S`/`↑↓` 前进后退；自由模式 `A/D`/`←→` 左右横移、鼠标左键拖动转向；格点模式 `A/D`/`←→` 转 90°；`G` 显示/隐藏地板格子线（默认隐藏，`--gridview` 时强制显示）；
- 模式切换、走格、转向的平滑过渡（smootherstep）；
- 修复三角形共享边漏色：`RASTER_EDGE_EPS`（`My_3D_Display.h`）。
- **第二周草稿已接入**：柜子、主灯、木牌、门等占位白模、羊皮纸 2K 纸纹理、P0–P3 占位机位（见下节）；旧镜/保险箱已换成正式 OBJ。
- **人物棋子展品（OBJ）已接入**：`assets/statue/statue.obj`（Zsky 的 Statue，CC-BY，见根目录 `CREDITS.md`），id=`exhibit_piece`，带 Blender 里加好的底座，高 0.60，放在羊皮纸西北角 `(4.10, 1.143, 3.25)`。
- **旧镜展品（OBJ）已接入**：`assets/mirror/mirror_glass.obj`（id=`mirror`，冷色镜面）+ `mirror_frame.obj`（id=`mirror_frame`，镜框/底座/支架贴 Poly Haven 锈金属）；镜心 M=(11.0,1.80,1.70)。
- **E 实验三光追已接入并修复**：`X` 键或 `--raytrace` 触发 CPU 主射线 + 一次镜面反射；O3 在位命中 `plaque`，移开 O3（排除 plaque）命中 `safe`；复审修复记录见 `code/E实验三_光追反射日志.md` 第 8 节，E 待办见第 9 节。
- **全局光照 v1（Lesson12 一次反射）**：cabin 的 `floor` 做低强度一次反射（`FLOOR_REFLECT_K=0.03`），`table` 顶面 `REFLECTION_K=0.12`，镜面玻璃 `mirror` 也走同一套一次反射（`MIRROR_REFLECT_K=0.80`）；地板保持固定 `0.03` 低反射；桌面用 Schlick Fresnel（F0=0.12，掠射上限 0.20），镜子用 Fresnel（F0=0.80→1）；`g_reflectionOn` 默认开，按 `J` 或 `--noreflect` 可关；反射三角形为视图空间 `SceneTri`，加了 AABB BVH + 2×2 屏幕块缓存（P2 headless 开反射约 51ms，关约 38ms）。
- **混合着色 + 墙面细分**：`room` 墙/`ceiling`/`floor`/`table` 用 `shadeMode=3`：顶点算 Gouraud 光照，片元逐像素插值 UV 采样纹理、查 shadow map、算反射（保留材质）；其余对象仍 Phong。四面墙用 `addSubdividedQuadFace()` 从 4 个整 quad 细分成 8×4 网格（共 128 quad，场景 faces 980→1104），消除第三行第五格→第二行第五格 z≈3.6 的裁剪边界亮度跳变。P2 headless：全 Phong 53.1ms → 混合 40.9ms（未细分）→ **细分后约 43.7–46.1ms**（反射开，关反射约 27.3–27.8ms）；与全 Phong 平均色差 10→5.6/255。纯 Gouraud 20.1ms 但纹理丢失。
- **灯光/阴影基础 v1 已接入**：影子图已用 `g_shadowMapDirty` 做缓存（相机移动复用，木牌切 O2/O3 时重建）；单盏暖色主灯固定在 `LAMP_POSITION=(5,2.9,3)` + 很低冷色环境光 + 距离衰减；`buildSceneShadowMap` 对 `g_scene` 多物体生成主灯 shadow map；`SceneObject` 增加 `castShadow` 与 `emissive`；旧镜/保险箱/人物棋子/柜/桌/木牌/门投影，房间/地板/羊皮纸/镜面只接收；灯具现有模型用暖色自发光解决灯罩发黑。

当前**没有**做的事（不要误以为已存在）：

- 还没有 B 样条路线、暂停/回位；
- 已有 3 个 OBJ 展品（人物棋子、旧镜、保险箱）；门帘自由曲面未做（Fabric079 布料 Color 已备：`assets/fabric/fabric079_color.ppm`，待接）；
- C 实验一（羊皮纸过近平面）和 D 实验二（阴影）的日志还没接入；2D 导航未做；E 的实验三光追已接入，但完整的“同机位 CPU 光追（直接光 + 一次间接光开/关）”仍未完成。
- **木纹贴图 v1 + 墙面灰泥**：独立 `floor` 对象贴 WoodFloor041（2K）；桌子/木牌贴 Wood029（1K）；柜子/门贴 Planks039（1K, 2:1 竖向门板）；`room` 的墙面贴 PaintedPlaster010（1K），独立 `ceiling` 天花板贴 PaintedPlaster015（1K，tint 压暗）；程序几何用 `assignBoxUVs()` 补了 UV，`WoodFloor051` 备用未用。
- 已修保险箱法向：`buildSafeObj()` 用 `loadObjFile(..., true)` 按 OBJ 自带 `vn` 拆顶点（136 → 378 顶点），硬表面恢复平面/倒角法向，不再把箱子平均成圆滑曲面；`My_Obj_Loader` 的默认路径（其他 OBJ）仍保持平均法向。
- 保险箱材质：主体用 `metal/corrugatedsteel007b_color.ppm`（ambientCG CorrugatedSteel007B，1K Color）；OBJ 的把手/旋钮连通块（82 面/2 块）按面颜色涂黑；自带旧图集小 UV 改为 `assignBoxUVs(safe,1.7f)` 盒式投影（否则只采整图约 8%×5% 会发糊）；`SceneObject.textureGain` 仅用于光栅着色提亮，E 光追的 `safe` Kd 仍为 (0.300,0.340,0.330)。

> 注意：开题 PPT 第 6 页写的第一周切片（“P2 静态主链路 + 3 件 OBJ + 阴影”）与实际进度不一致；实际第一周完成的是白模场景 + 交互。后续写报告/答辩口径要按实际状态更正。

## 第二周草稿占位物（可替换）

`SceneObject` 现在有稳定 `id`，C/D/E 用 `findSceneObject("...")` 定位。

| id | 占位内容 | 位置/说明 |
|---|---|---|
| `cabinet` | 白模柜子，与桌子同高 | x∈[8,12], z∈[0,2]，高 1.125 |
| `mirror` | 旧镜镜面（OBJ：`assets/mirror/mirror_glass.obj`，仅 4 面平板，单色冷色材质，不贴锈纹理） | 中心 `M=(11.0, 1.80, 1.70)`，镜面法线 +Z，立在柜顶 |
| `mirror_frame` | 旧镜镜框 + 底座 + 支架（OBJ：`assets/mirror/mirror_frame.obj`，222 面） | 贴生锈金属纹理 `assets/mirror/rusty_metal_03_diff.ppm`（源 4K 缩到 1K）；与镜面同一位置 |
| `safe` | 保险箱展品（OBJ：`assets/safe/safetybox.obj`，源 FBX 在 `source/`） | 高 1.5，居中放在 `(13.0, 0, 7.0)`，底面贴地；已俯视顺时针转 90°（正面朝西/陈列室，`SAFE_YAW=-HALF_PI`）；主体贴 CorrugatedSteel007B Color 贴图，把手/旋钮按连通块面颜色涂黑 |
| `lamp` | 主灯占位（灯罩 + 吊杆） | 灯位 `L=(5.00, 2.90, 3.00)`，D 用它做点光源 |
| `plaque` | 可移动木牌（局部坐标原点在中心，靠 `model` 平移） | 默认 O2，按 `5` 在 `O2/O3` 间切换 |
| `door` | 门板白模（代码生成，无 OBJ） | 右墙 z∈[4.2,5.8]，高 3.0（原 2.2），厚 0.09；在 `buildDoor()` 里改 |
| `parchment` | 羊皮纸，已接 2K 纸纹理 `assets/parchment.ppm`（源图 `assets/parchment/Paper005_Color.png`） | 有 UV；`g_textureOn=true` |
| `floor` | 独立地表对象（y=0.01，位于 room 地板之上、格线之下），程序生成 | 贴 `assets/wood/floor041_color.ppm`（ambientCG WoodFloor041，2K）；`buildFloor()` + `assignBoxUVs(floor, ROOM_W)` |
| 桌/柜/木牌/门 | 程序几何，已补 UV | 桌子/木牌 `Wood029`（`assets/wood/wood029_color.ppm`）；柜子/门 `Planks039`（`assets/wood/planks039_color.ppm`）；改法见 AGENTS 第 5 节；素材总表见 `code/assets/README.md` |
| `exhibit_piece` | 人物棋子展品（OBJ，带底座） | 来源 `assets/statue/statue.obj`，高 0.60，放在 `(4.10, 1.143, 3.25)`；许可 CC-BY 见 `CREDITS.md` |

草稿坐标常量（`main.cpp` 顶部）：

- 承影点 `Q = (5.67, 1.145, 3.81)`
- 羊皮纸南边 `E = (5.00, 1.145, 5.00)`
- 旧镜反射点 `M = (11.0, 1.80, 1.70)`（柜顶镜面；已用新模型保持在该位置）
- 木牌 `O2 = (5.34, 2.00, 3.42)`（灯与 Q 之间）
- 木牌 `O3 = (11.96, 1.415, 4.20)`（旧镜反射线上）
- 主灯 `L = (5.00, 2.90, 3.00)`
- 人物棋子展品 `exhibit_piece = (4.10, 1.143, 3.25)`（羊皮纸西北角，高 0.60）

占位机位（`main.cpp` 的 `g_anchors`，按键 `1`–`4`，切机位会回到自由模式）：

- P0 = (13.0, 2.0, 5.0)，门内起点
- P1 = (10.0, 2.0, 7.0)，yaw=1.545，pitch=-0.445，保险箱前（构图微调）
- P2 = (5.0, 2.0, 7.0)，桌前
- P3 = (10.5, 2.0, 3.0)，柜前看旧镜（锁定模式站在 (11,1.8,3) 朝北时镜心居中）

> 这些都是**草稿**：位置是让实验能先跑起来的近似值，后续换正式模型/位置时保持 id 和世界坐标约定即可。B 的 B 样条路线接上后，这些机位/坐标可能再调整。

## 五人分工（开题方案）

| 角色 | 负责模块 | 关键判断/产物 |
|---|---|---|
| A 场景/主程序/集成 | 3 个 OBJ 展品、场景表、对象 ID、纹理、整体集成、交互 | 同帧状态同时服务光栅化与 CPU 光追 |
| B 曲面/路线 | B 样条路线、暂停/回指定机位、门帘自由曲面、2D 导航 | 控制点/采样参数变了才重建采样 |
| C 实验一 | 羊皮纸南边跨近平面，记录 e/C/t/UV 与纹理截断 | 位置/法向/UV 用同一个 t 插值 |
| D 实验二 | 主灯 L、shadow map、移动木牌 O₂、Q 阴影日志 | 用光源空间深度 dQ>dMap+bias 判断遮挡 |
| E 实验三 | CPU 主射线 + 一次镜面反射、旧镜 M、移开 O₃ 命中保险箱 | R=D−2(D·N)N，移开 O₃ 后 R 不变、命中 ID 改变 |

**目前 PPT/分工表里只有 A–E 角色，五个人名与角色的对应还没填**，需要组内确认并补到分工表和 PPT。

## 本周（第二周）计划

1. **A**：3 个 OBJ 展品（人物棋子、旧镜、保险箱）和 2K 羊皮纸纹理已接入；后续替换其余白模占位、统一主题/材质；
2. **B**：P0–P3 占位机位和按键 1–4 已接入；接下来用 `My_BSpline.h` 做路线 P0→P1→P2→P3 + 空格暂停 + R 回位，并视需要调整机位；
3. **D**：主灯 + 多物体 shadow map 基础已由 A 接入；D 接下来做实验二（固定 P2/L/Q、只移木牌 O₂、Q 阴影日志 dQ/dMap/bias/RGB）；
4. **C**：羊皮纸 2K 纹理和 P1/P2 占位机位已可用；可以开始接实验一的近平面记录格式与裁剪日志；
5. **E**：已接入实验三 CPU 主射线 + 一次镜面反射（`--raytrace` / `X`）；修复与验证见 `code/E实验三_光追反射日志.md`，E 后续任务见该文第 9 节（Windows 复测、正式保险箱复测、完整同机位光追等）。

## Git 协作

```bash
git pull                          # 每次开始前
# 编辑、编译、运行
git status
git add <自己改的文件>
git commit -m "说明"
git push
```

- 不要 `push --force` / `reset --hard` 后强推；
- A 持有 `main.cpp` 的整体结构；B 的相机/路线、D 的灯光阴影、C/E 的实验尽量拆到独立函数/头文件，减少同时改 `main.cpp` 的冲突；
- 编译产物 `code/main`、`code/build/`、`*.exe`、`.DS_Store` 已被 `.gitignore` 排除；
- 远端：`https://github.com/V01D4C3/CG-PBL-26`（Private，协作成员需被邀请）。
