# PBL / 守林人的陈列室

本目录从 `Lesson12` 复制，当前已完成房间 box、7×4 地面格子、3×2 桌子、羊皮纸平面、自由/格点两种参观模式，以及第二周占位物（柜子、主灯、木牌、门等；旧镜和保险箱已换正式 OBJ）、2K 羊皮纸纹理和 P0–P3 占位机位。

## 运行

```bash
cd FINALPBL/code
make
./main --headless --out screenshots/p2_box.ppm        # P2 固定机位
./main --headless --gridview --out screenshots/grid_debug.ppm  # 从上方检查 7×4 格子
./main                                   # 打开窗口
```

## 当前状态

- 所有预览/截图放在 `screenshots/`；代码根目录只保留源码、头文件、构建文件和 README。

- `SceneObject` 列表已接入，`renderScene()` 不再写死旧船/旧地面。
- 保留 7×4 布局，只放大 XZ 平面：房间 14×8×4.2，每格 2.0，桌面长宽放大；桌高仍为 1.125。
- 人物尺寸不变：碰撞半径 0.33；自由模式眼高 2.0，格点模式眼高 1.8。
- 默认场景是 7×4 格房间、3×2 桌子（桌面高 1.125）和桌上羊皮纸平面。
- 已接入人物棋子展品：`assets/statue/statue.obj`，id `exhibit_piece`，高 0.60，位于羊皮纸西北角 `(4.10, 1.143, 3.25)`；许可 CC-BY 见根目录 `CREDITS.md`。
- 已接入旧镜展品：`assets/mirror/mirror_glass.obj`（id `mirror`，冷色镜面，不贴锈纹理）与 `assets/mirror/mirror_frame.obj`（id `mirror_frame`，镜框/底座/支架，贴 `rusty_metal_03_diff.ppm` 生锈金属）；镜心 M=(11.0,1.80,1.70)，立在柜顶。
- 已接入保险箱展品：`assets/safe/safetybox.obj`，id `safe`，高 1.5，放在 `(13.0, 0, 7.0)`，当前统一金属灰绿色（主题/贴图后续再调）。
- 羊皮纸已接 2K 纸纹理（`assets/parchment.ppm`，源图 `assets/parchment/Paper005_Color.png`）和 UV；cabin 灯光/阴影基础 v1 已开启（主灯暖色、低冷色环境光、距离衰减、多物体 shadow map），光栅化一次反射（Lesson12 全局光照；floor 固定 0.03；table Schlick Fresnel F0 0.12→max 0.20；mirror Fresnel 0.80→1.0；`J`/`--noreflect` 开关，BVH+块缓存）默认开启；灯具用现有模型自发光，不新增模型；近裁面为 0.1。
- 木纹 v1 + 墙灰泥：`assets/wood/floor041_color.ppm`（floor，2K）、`wood029_color.ppm`（table/plaque，1K）、`planks039_color.ppm`（cabinet/door，1K，2:1）、`paintedplaster010_color.ppm`（room 墙，1K）、`paintedplaster015_color.ppm`（ceiling，1K）；UV 由 `assignBoxUVs()` 生成，细节见 AGENTS。`WoodFloor051` 备用未加载。
- E 实验三 CPU 光追已接入：`./main --headless --raytrace --out screenshots/e3_o3on.ppm`，或在窗口中按 `X`；报告见 `E实验三_光追反射日志.md`（含修复记录和 E 待办）。
- 按 `F` 在自由模式和格点模式之间切换。
- 按 `1`–`4` 切到草稿机位 P0–P3（会回到自由模式）；按 `5` 在草稿木牌 O2/O3 位置之间切换。
- `--gridview` 调试图不生成顶面，方便从上方检查格子；默认 P2 机位保留顶面。
- 混合着色：`room` 墙、`ceiling`、`floor`、`table` 用 `shadeMode=3`（顶点 Gouraud 光照 + 片元逐像素纹理/阴影/反射）；其余对象 Phong。四面墙按 8×4 细分（`addSubdividedQuadFace`，faces 980→1104）消除裁剪边界跳色；P2 约 44ms。`--shading flat/gouraud` 可全局覆盖。
- 旧船和纹理文件仍放在 `assets/`，仅作参考，当前未使用。

## 文件

- `main.cpp`：场景初始化、`SceneObject`、房间/格子生成、P2 机位。
- `My_Grid.h`：7×4 格线的数据定义与生成。
- `My_*.h`：Lesson12 的模型、OBJ、V/P、裁剪、光栅、光照、纹理、阴影。
- `My_Bezier.h`、`My_BSpline.h`、`My_Surface.h`、`My_Line_Clip.h`：后续路线/曲面用（Lesson9）。
- `clip_utils.h`：后续二维导航用（Lesson5）。

## 交互版本：自由行动 / 格点行动

```bash
./main
```

控制（视角方向 = 角色方向）：

- `W/S` 或 `↑/↓`：前进 / 后退
- `A/D` 或 `←/→`：自由模式左右横移；格点模式转 90°
- 鼠标左键拖动：自由模式转动 yaw 和 pitch（转向由鼠标控制）
- `F`：切换自由模式 / 格点模式
- `G`：显示 / 隐藏地板格子线（默认隐藏；`--gridview` 时强制显示）
- `J`：开 / 关地面+桌面一次反射（Lesson12 全局光照，默认开；`--noreflect` 启动时关闭）
- `R`：回到 P2
- `1`–`4`：草稿机位 P0–P3（会回到自由模式）
- `5`：草稿木牌在 O2 / O3 间切换
- `ESC`：退出

自由模式眼高 2.0，格点模式眼高 1.8；只在 XZ 平面移动；碰撞包括房间四墙和桌子占地范围。

格点模式：

- `W/S` 或 `↑/↓` 按一次走一格；
- `A/D` 或 `←/→` 平滑转到下一个 90° 方向；
- 鼠标横向拖动也会触发 90° 转向，鼠标上下无效；
- 视角只允许四个 90° 方向；
- 俯仰锁定为 0，视线始终平行于水平面；
- 从自由模式进入格点模式时，相机平滑移动到最近可行走格点、最近 90° 朝向，并回正俯仰；
- 格点内走一格也有平滑位移。

步间动画使用先慢后快再慢的 smootherstep 曲线；模式切换约 0.38 秒，走格约 0.24 秒，转向约 0.22 秒。

## Windows 同学怎么编译（原版 Visual Studio）

当前 `Makefile` 是 macOS 专用的（clang++ + `-framework`）。Windows 上用 `CMakeLists.txt` 或 `build_windows.bat`。

工程已经自带课程 Windows GLUT 包：`third_party/glut/{INCLUDE,LIB,DLL}`（32 位）。

### 方式一：Visual Studio 打开文件夹（推荐）

1. 退出 VS 后重新打开，文件 → 打开 → 文件夹，选 `code` 目录（能识别 `CMakeLists.txt`）。
2. 配置时平台选 **x86 / Win32**，不要 x64（课程 GLUT 是 32 位）。
3. 生成后运行 `main.exe`；`GLUT32.DLL` 和 `assets/` 会自动复制到 exe 旁边。

### 方式二：命令行 CMake

```bat
cmake -S . -B build -A Win32
cmake --build build --config Release
build\Release\main.exe
```

### 方式三：x86 Native Tools Command Prompt

双击运行 `build_windows.bat`，或在该命令行里输入它。它会用 `third_party\glut` 编出 `main.exe` 并复制 `GLUT32.DLL`。

### 注意

- 用课程的 32 位 GLUT 时，平台必须选 Win32/x86；
- 源码是 UTF-8，MSVC 编译选项里必须带 `/utf-8`（CMake 和 bat 已加）；
- 中文路径/空格遇到怪报错时，把工程放到纯英文路径；
- 如果改用 freeglut x64，需要自己安装 freeglut 并改链接库；
- Windows 分支还没在真实 Windows 上编译验证过，第一次编译有问题把报错发出来。
