# 守林人的陈列室 · 迷你三维展厅

计算机图形学 PBL 小组项目。7×4 格点房间、桌子、羊皮纸、自由/格点参观模式已跑通；当前进入第二周：**固定机位 + B 样条参观路线**。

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

## 当前状态（截至第一周结束）

已经完成：

- 7×4 格点房间 box（只放大 XZ 平面：每格 2.0，房间 14×8×4.2，人物眼高/碰撞半径不变）；
- 3×2 桌子（桌高 1.125）和桌上羊皮纸平面；
- `SceneObject` + `g_scene` 场景对象列表，`renderScene()` 已按列表渲染；
- 第一人称相机 `CabinCamera`：自由模式（眼高 2.0）/ 格点模式（眼高 1.8，四个 90° 朝向）；
- `F` 切换两种模式，`R` 回 P2，`W/S`/`↑↓` 前进后退，`A/D`/`←→` 转向，鼠标保留；
- 模式切换、走格、转向的平滑过渡（smootherstep）；
- 修复三角形共享边漏色：`RASTER_EDGE_EPS`（`My_3D_Display.h`）。

当前**没有**做的事（不要误以为已存在）：

- 还没有 P0–P3 机位数据、按键切换、B 样条路线、暂停/回位；
- 还没有主灯 L 和 shadow map（`g_lightingOn/g_shadowOn/g_textureOn` 在 cabin 模式下关闭）；
- 还没有 3 个 OBJ 展品、柜子、保险箱、旧镜、木牌 O、纹理、门帘自由曲面；
- 还没有三个实验日志、2D 导航、同机位 CPU 光追。

> 注意：开题 PPT 第 6 页写的第一周切片（“P2 静态主链路 + 3 件 OBJ + 阴影”）与实际进度不一致；实际第一周完成的是白模场景 + 交互。后续写报告/答辩口径要按实际状态更正。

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

1. **A**：继续加柜子、保险箱、旧镜、主灯、木牌的白模，定 3 个 OBJ 名单和羊皮纸纹理；
2. **B**：P0–P3 机位数据 + 按键切换 + `My_BSpline.h` 路线 P0→P1→P2→P3 + 空格暂停 + R 回位；
3. **D**：把主灯 + shadow map 接进守林人场景（现有 `buildShadowMap` 还是单 mesh，需要按 `g_scene` 多物体改造）；
4. **C**：先准备实验一的近平面记录格式与裁剪日志，等羊皮纸纹理；
5. **E**：先研究 `main.cpp` 里的 `rayTriangle`/`shadeHit`，准备实验三的 CPU 光追。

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
