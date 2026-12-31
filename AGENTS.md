# AGENTS.md — 守林人的陈列室 PBL

本文件写给协作 Agent。开始动手前先读本文件、仓库根目录 `README.md` 和 `code/README.md`。本仓库是课程个人/小组作业，最终每位成员都要能独立解释、运行和复现自己的模块。

## 1. 当前任务

第二周目标：**P0–P3 固定机位 + B 样条参观路线 + 暂停/回位**。当前已接入占位机位、2K 羊皮纸纹理、人物棋子/旧镜/保险箱展品、实验三光追（E，已审查修复）和灯光/阴影基础 v1（A 暂补 D 的基础设施）；B 的 B 样条路线（已撤回，在 Git 历史 `3128020`）、门帘曲面/2D 导航、D 的实验二日志、C 的过近平面实验仍待实现。

角色分工（A–E；具体人名与角色的对应待组内补）：

- **A 场景/主程序/集成**：3 个 OBJ 展品、场景表、对象 ID、纹理、M/V/P、交互、整体集成。
- **B 曲面/路线**：B 样条路线、暂停/回指定机位、门帘自由曲面、2D 羊皮纸导航。
- **C 实验一**：羊皮纸南边跨近平面，记录 e、新顶点 C、t、UV、纹理截断。
- **D 实验二**：主灯 L、shadow map、移动木牌 O₂、Q 的阴影进出日志。
- **E 实验三**：CPU 主射线 + 一次镜面反射、旧镜 M、移开 O₃ 命中保险箱、记录 R/ID/t/RGB。

当前进度、计划和已知限制见根 `README.md`。灯光/阴影基础已开启，但 D 的实验二日志、C 的实验一、B 的路线/门帘/2D 导航还未完成；已有 3 个 OBJ 展品：`exhibit_piece`、`mirror`/`mirror_frame`、`safe`。

## 2. 构建与验证

macOS（作者本机已验证）：

```bash
cd code
make
./main --headless --out screenshots/check.ppm
./main --headless --gridview --out screenshots/grid_check.ppm
```

Windows 原版 Visual Studio（源码可跨平台；Windows 分支已于 2026-12-24 在 VS18/MSVC 14.51 x86 上实测通过）：

```bat
cmake -S . -B build -A Win32
cmake --build build --config Release
build\Release\main.exe
```

或运行 `build_windows.bat`（x86 Native Tools），或 VS 打开 `code` 文件夹、平台选 Win32/x86。课程 32 位 GLUT 在 `code/third_party/glut/`。

规则：

- `--headless` 不开窗口、只渲染一帧到 PPM；改完几何/相机先跑 headless 再开窗口。
- 不要提交 `code/main`、`code/build/`、`*.exe`、`.DS_Store`。
- 改完必须 `make`（或 CMake）成功并跑一次 headless；不要把编译失败的代码留在 `main`。

## 3. 课程硬性约束（违反扣分）

1. 显示只允许 `glBegin(GL_POINTS)` + `glColor3f` + `glVertex2i`；颜色与深度缓冲自己维护。
2. 禁用 `gluLookAt` / `gluPerspective` / `glFrustum` / `glClipPlane`；禁用 `GL_CULL_FACE` / `GL_DEPTH_TEST`；禁用 `GL_LINES` / `GL_LINE_STRIP` / `GL_TRIANGLES` / `GL_POLYGON` / `glVertex3*`。
3. 曲线曲面必须自写 Bernstein / Cox–de Boor；禁用 GLU/现成几何库。
4. 复用已有模块（M、V、裁剪、投影、光栅、深度），不重写引擎，不新增第三方库。
5. 控制点/采样参数变了才重建采样；相机/姿态变化只重算 V。
6. C++11；目录沿用 `My_*.h`；`main.cpp` 主要负责场景初始化和交互调度；每帧不要大块 new。
7. 所有提交内容必须能由学生本人解释；AI 使用情况要如实记录，不伪造数据/结果。

## 4. 代码地图（`code/`）

- `main.cpp`
  - 场景数据：`SceneObject { Model3D mesh; Matrix4 model; const Texture* texture; std::string id; bool mirror; visible; receiveShadow; bool castShadow; Vec3 emissive; bool reflector; float reflectivity; bool useFresnel; int shadeMode; Vec3 textureGain; }`、`std::vector<SceneObject> g_scene`。
  - 场景几何：`addQuadFace`（自动按目标法向修正绕序）、`addSubdividedQuadFace`（bilinear 细分成 su×sv 小四边形；room 四面墙用 su=8,sv=4，128 quad）、`addBoxFaces`、`assignBoxUVs`（按面主法向做平面 UV，`scale` 是 u 方向世界跨度，`texAspect=纹理宽/高` 修正 v 跨度；`swapXFaceUV` 给门板竖铺）、`buildRoomBox`（墙+旧地板）、`buildCeiling`（独立天花板，PaintedPlaster015）、`buildFloor`（独立地板 quad，y=0.01）、`buildGridGeometry`、`buildTable`、`buildParchment`、`buildCabinet`、`buildMirror`（占位回退）、`buildMirrorModels`（真实 OBJ）、`buildSafe`（占位回退）、`buildSafeObj`（真实 OBJ）、`buildLamp`、`buildPlaque`、`buildDoor`、`initCabinScene`。
  - 对象查找/木牌：`findSceneObject(id)`、`setPlaquePose(0=O2,1=O3)`（会 `markShadowMapDirty()`）、`g_plaquePose`。
  - 相机：`CabinCamera { Vec3 eye; float yaw; float pitch; }`，`g_player`，`buildPlayerView`，`resetPlayerCamera`。
  - 移动：`enum MoveMode { MOVE_FREE, MOVE_GRID }`，`g_moveMode`，`canStand`，`updatePlayer`，`stepGrid`，`startGridTurn`，`startCameraTween`，`updateCameraTween`，`toggleMoveMode`。
  - 输入：`keyboard` / `keyboardUp` / `special` / `specialUp` / `mouse` / `motion` / `cabinTimer`；`1`–`4` 调 `goToAnchor(P0..P3)`，`5` 切换木牌 O2/O3，`G` 切换 `g_showGrid`（地板格子线）。
  - 渲染：`renderMeshObject`（裁剪/投影/光栅/光照/纹理；参数含 `const Vec3* emissive, bool reflector, float reflectivity, bool useFresnel, int shadeModeOverride`）、`renderScene`（按 `g_scene` 循环渲染）、`rasterizeShadowMesh`/`buildShadowMap`（旧单 mesh）、`buildSceneShadowMap`（cabin 多物体主灯阴影图）、`shadePoint`、`rayTriangle`、`shadeHit`、`reflectionColor`。
  - 全局光照（Lesson12 一次镜面反射，A 已接）：`appendReflectionMesh` 把每个对象展开成视图空间 `SceneTri`（含 kd / 贴图 / UV / emissive），`buildCabinReflectionTris(V)` 给 cabin 每帧重建（跳过 floor/grid）；`floor`/`table` 的朝上水平面（`reflector=true`，世界法向 fny>0.7）和 `mirror=true` 的镜面玻璃在 `shadePoint` 里调用 `reflectionColor`；`floor.reflectivity=FLOOR_REFLECT_K=0.03`，`table.reflectivity=REFLECTION_K=0.12`，`mirror.reflectivity=MIRROR_REFLECT_K=0.80`（每对象独立 `SceneObject.reflectivity`，renderMeshObject 传入）；Cabin 里 `SceneObject.useFresnel` 控制：floor 固定 0.03；table 用 Schlick Fresnel `F=F0+(Fmax-F0)(1-cosθ)^5`（F0=0.12，Fmax=0.20，掠射也封顶）；mirror 用 Fresnel（F0=0.80，Fmax=1.0）；legacy 仍固定用 REFLECTION_K。反射求交有 `buildReflectionBVH` / `rayBoxHit` / `raycastReflectionBVH`（中位切分 AABB BVH）和 `REFLECTION_BLOCK=2` 的屏幕块缓存；`shadeHit` 用 cabin 环境光/距离衰减/贴图。`J` 或 `--noreflect` 控制。
  - 光照基础（A 暂补 D）：`lightAttenuation()`（cabin 的 `1/(1+0.12d²)`）、`g_lightProjD`（主灯 FOV）、`g_ambientIl`（cabin 冷色低环境光）、`g_lightIl`（暖色主灯）；`renderScene` 中 cabin 主灯固定在 `LAMP_POSITION`，`g_lightView = buildLookAt(LAMP_POSITION, (5,0.8,4), +Y)`；每帧 `buildSceneShadowMap(g_scene, ...)`；`--noshadow/--notex/--lightmode` 生效。
  - 实验三世界空间光追（E）：`RayTriW`、`buildRayWorldTris`、`rayTriW`、`RayHit`、`raycastWorld`、`shadeHitWorld`（用 `eye-P` 作视点向量）、`reportReflection`、`runRaytraceExperiment3`；`--raytrace` / `--plaque 1` / 窗口 `X` 触发；详见 `code/E实验三_光追反射日志.md`。
  - 常量：`CELL_SIZE=2.0`、`ROOM_W=7*CELL_SIZE`、`ROOM_D=4*CELL_SIZE`、`ROOM_H=4.2`、`GRID_EYE_HEIGHT=1.8`、`FREE_EYE_HEIGHT=2.0`、`PLAYER_RADIUS=0.33`。
  - 草稿机位 `g_anchors[4]`；草稿坐标 `Q_POSITION`、`E_POSITION`、`M_POSITION`、`O2_POSITION`、`O3_POSITION`、`LAMP_POSITION`、`PIECE_POSITION`、`MIRROR_POSITION`、`SAFE_POSITION`（均在世界坐标）。
  - 安全箱朝向：`SAFE_YAW=-HALF_PI`，`safe.model = T(SAFE_POSITION) * R_y(SAFE_YAW)`（俯视顺时针 90°，正面 +Z→-X 朝西）。
  - 保险箱 `safe`：主体贴 `metal/corrugatedsteel007b_color.ppm`（CorrugatedSteel007B 1K Color，2K→1024），`textureGain=(0.93/0.30,0.94/0.34,0.93/0.33)` 只作用于光栅着色；`buildSafeObj()` 按位置连通块（按 vn 拆分后位置合并）识别悬空的两个正面组件（把手 72 面、旋钮 10 面）并把 face.color 置黑；原 OBJ 图集 UV 只占 8%×5%，用 `assignBoxUVs(safe, 1.7f, false, 1.0f)` 重新盒式投影；`safe` 的 face.color 主体仍是 (0.30,0.34,0.33)，所以 E 的 `--raytrace` Kd/RGB 不变。Normal/Displacement 未接入，无压棱几何。
  - 注意：`buildReflectionTris` 仍保留旧 Lesson12 单 mesh 入口给 legacy 船场景；cabin 下灯光/阴影已开启、光栅化反射默认开启（`g_reflectionOn=true`，J 可关）；羊皮纸 2K 纹理已开启。shadow map 已做缓存：`g_shadowMapDirty` 仅在初始化、灯光/投影物体变化（例如 `setPlaquePose` 切 O2/O3）时置脏重建；相机移动复用。已加 `lamp.emissive=(0.55,0.32,0.12)` 避免灯具发黑。
  - 木纹 v1 + 墙灰泥：`g_texFloorWood`/`g_texTableWood`/`g_texPlanks`/`g_texWall` 在 `initCabinScene` 用 `loadTextureAt("wood/..._color.ppm", ...)` / `"plaster/..._color.ppm"` 只加载一次；`room`/`floor`/`table`/`cabinet`/`plaque`/`door` 的 `.texture` 设置同处；`buildRoomBox` 末尾 `assignBoxUVs(room, ROOM_W)`（wallC/ceilC 为 tint），`buildTable`/`buildCabinet`/`buildDoor`/`buildPlaque` 末尾调用 `assignBoxUVs`；各 builder 里的颜色现在是纹理 tint（接近 1，不再乘旧深色）。
- `My_Grid.h`：`GridSegment`、`buildGridSegments`，硬编码 7 列 × 4 行（8 竖 + 5 横 = 13 条线）。
- `My_3D_Display.h`：自写光栅化；`fillTriangleGouraud`、`fillTrianglePhong`、`fillPolygonET`；`RASTER_EDGE_EPS=1e-5f` 修复共享边漏色，不要删。
- `My_Model3D.h` / `My_Obj_Loader.h`：面、顶点、OBJ 加载。`loadObjFile(..., useAuthoredNormals=true)` 会按 `(v,vn)` 拆顶点并使用 OBJ 自带 `vn`（保险箱启用；其他 OBJ 默认仍按共享顶点平均法向）。
- `My_View_Transform.h` / `My_Projection3D.h` / `My_Frustum_Clip.h`：M/V、投影、六平面裁剪。
- `My_Lighting.h` / `My_Shadow.h` / `My_Texture.h`：光照、阴影、PPM 纹理。
- `My_Bezier.h` / `My_BSpline.h` / `My_Surface.h`：课程曲线/曲面求值（后续路线/门帘）。
- `clip_utils.h`：Lesson5 二维线段裁剪/Bresenham（后续 2D 导航）。
- `assets/`：旧船 `lilboatnowater.obj` 和旧纹理（当前未启用）；`parchment.ppm` 是当前 2K 羊皮纸纹理（源图在 `assets/parchment/Paper005_Color.png`，ambientCG Paper005，CC0）；`assets/statue/` 是人物棋子展品（`statue.obj`、`statue.mtl`、Blender 源文件 `statue.blend`），许可见根目录 `CREDITS.md`。
- `assets/safe/`：`safetybox.obj`（用户在 Blender 编辑后导出的保险箱，136 原始顶点/117 面，高 1.238 -> 1.5；`buildSafeObj()` 按 vn 拆成 378 顶点）、`safetybox.mtl`；`source/Safe.fbx` 是原始模型；许可 CC0，见 `CREDITS.md`。
- `assets/mirror/`：`mirror_glass.obj`（镜面，只含原 mirror 对象内部 4 面的小连通块）、`mirror_frame.obj`（原 mirror 对象外框 154 面 + 立杆 34 面 + 底座 34 面，共 222 面）、`rusty_metal_03_diff.ppm`（1K 锈金属颜色图，源图 `.jpg`）；`source/` 保留原始 `mirror.obj/mtl/blend/fbx`。原模型 CC0 by Isa Lousberg；锈纹理 Poly Haven CC0，见 `CREDITS.md`。
- `buildMirrorModels()`：加载镜面/镜框两个 OBJ，按“镜面中心 y 落在 1.80、底面贴柜顶”计算缩放（总高约 1.151），并以镜面 x/z 中心为原点（使镜面 z=1.70），保持 M=(11.0,1.80,1.70) 不变；镜面 id=`mirror`、`mirror=true`、冷色单色材质；镜框 id=`mirror_frame`、贴 `rusty_metal_03_diff.ppm`；模型缺失时回退旧的 `buildMirror` 占位。**不要把镜框前面/侧面的 154 面误放进 glass，否则会像镜面一样变成冷色。**
- 展品：`buildExhibitPiece()` 加载 `assets/statue/statue.obj`，归一化到底部中心、高 0.60，id=`exhibit_piece`，位置 `PIECE_POSITION=(4.10,1.143,3.25)`；加载失败只打印日志、不影响其他场景。
- `screenshots/`：所有预览/截图/headless 输出，不要放代码根目录。

## 5. 当前操作与状态（已实现）

- 7×4 房间（x∈[0,14], z∈[0,8], 高 4.2），桌子 x∈[2,8], z∈[2,6]，桌高 1.125；羊皮纸平面在 y≈1.143。
- 自由模式：`W/S` 或 `↑/↓` 前进/后退，`A/D` 或 `←/→` 左右横移（不改 yaw）；鼠标左键拖动控制 yaw + pitch；眼高 2.0。
- 格点模式：`W/S` 或 `↑/↓` 一次一格；`A/D` 或 `←/→` 平滑转 90°；鼠标横向拖动超过阈值触发 90° 转向；俯仰锁 0；眼高 1.8。
- 视角方向与角色方向共用同一个 `g_player.yaw`；当前没有独立 bodyYaw。自由模式左右键只平移，不转向。
- `F` 切换自由/格点，切换和走格/转向均用 `smootherstep`；格点只在四个 90° 朝向下。
- 混合着色（`shadeMode=3`，`fillTriangleHybrid`）：`room` 墙/`ceiling`/`floor`/`table` 用 3；其余对象 Phong(2)。顶点先算不含纹理/反射的 Gouraud 光照（vLit/vAmb），片元插值 P/N/UV + 颜色，逐像素采样纹理、做 shadowMapTest 和 applyReflectionBlend。room 墙用 8×4 细分（`addSubdividedQuadFace`），修复 z≈3.6 裁剪边界亮度跳变，faces 980→1104。P2 headless：全 Phong 53.1ms → 混合40.9ms（未细分）→ 细分后约 43.7–46.1ms（反射开，关反射~27.5ms）；与全 Phong 平均差 10→5.6/255；纯 Gouraud 20.1ms（纹理丢失）。全局 `--shading flat/gouraud` 覆盖所有对象。
- 全局光照一次反射：`floor` 与 `table` 顶面（`reflector=true`，世界法向 fny>0.7）以及 `mirror` 镜面玻璃（`mirror=true`）是反射面；地板固定 `FLOOR_REFLECT_K=0.03`（不用 Fresnel）；桌面 Fresnel F0=0.12、Fmax=0.20；镜子 Fresnel F0=0.80→1.0；`J` 开/关；`--noreflect` 关闭。缓存块 2×2；BVH 叶 4 个三角形。
- 地板格子线默认隐藏（`g_showGrid=false`，grid 对象 `visible=false`）；按 `G` 切换显示；`--gridview` 时 `grid.visible=true`（俯视检查仍看得到格子）；格子线只影响显示，不影响 `stepGrid`/`canStand`。
- 程序几何 floor/table/cabinet/plaque/door 已补 UV + 颜色纹理（WoodFloor041 / Wood029 / Planks039）；room 墙贴 PaintedPlaster010（1K，`assignBoxUVs(room, ROOM_W)`），独立 `ceiling` 贴 PaintedPlaster015（1K，`assignBoxUVs(ceiling, ROOM_W)`；gridview 时不加入 g_scene）；羊皮纸、镜框、safe 的 CorrugatedSteel007B 金属漆面纹理已有；grid/lamp/exhibit_piece 仍纯色。cabin 默认 `g_lightingOn=true`、`g_shadowOn=true`、`g_textureOn=true`、`g_reflectionOn=true`；`g_nearZ=0.1`。
- 主灯单盏暖色 `(1.0,0.80,0.55)`，cabin 环境光 `(0.08,0.11,0.10)`，距离衰减 `1/(1+0.12d²)`；第二盏灯强度 0；主灯固定 `LAMP_POSITION`；灯光/材质颜色后续可调。
- `SceneObject` 投影/接收标记：投影 = 桌子/柜子/镜框/保险箱/人物棋子/木牌/门；只接收 = 房间/格子/羊皮纸/镜面；灯自身不投影。`lamp`/`lamp_bulb` 的现有模型自发光用 `lamp.emissive`，无新增模型。
- 已接入 `parchment.ppm` 纸纹理和 UV；木纹分配：floor=WoodFloor041（2K），table/plaque=Wood029（1K），cabinet/door=Planks039（1K，2:1），room 墙=PaintedPlaster010（1K），ceiling=PaintedPlaster015（1K，`buildCeiling()`，不在 room mesh 里；`g_gridView` 时不生成/不加入）；WoodFloor051 备用未加载。
- **自己改木纹的路**：换图只改 `initCabinScene()` 里对应 `loadTextureAt("wood/...")` / `loadTextureAt("plaster/...")` + `.texture`；调纹理密度改各 builder 的 `assignBoxUVs(mesh, scale, swapXFaceUV, texAspect)` 第 2 个参数（越大纹理越稀）；调明暗/色调改对应 builder 里 `addBoxFaces` 的 r,g,b（现在是 tint）；门竖铺看 `buildDoor` 的 `swapXFaceUV=true` 与 scale=3.2；地板单独在 `buildFloor()`。
- `g_anchors[4]` 只是占位机位；`My_BSpline` 路线、暂停/回位、二维导航仍没有。
- E 的 `--raytrace` / `X` 已能用：固定 P3 眼位 → 命中 `mirror` → 一次反射；O3 在位命中 `plaque`，移开 O3 命中 `safe`；实验期间若木牌在 O2 会临时摆到 O3 后恢复。

### 草稿对象 ID（C/D/E 用 `findSceneObject`）

| id | 说明 |
|---|---|
| `room` / `ceiling` / `grid` / `floor` / `table` / `parchment` | 基础场景（room=墙；ceiling 独立；floor 独立，y=0.01） |
| `cabinet` | 白模柜子 x[8,12] z[0,2] 高1.125（与桌子同高） |
| `mirror` | 旧镜**镜面** OBJ（`assets/mirror/mirror_glass.obj`），冷色单色材质、不贴锈纹理；竖面，法线 +Z，中心 M=(11.0,1.80,1.70) |
| `mirror_frame` | 旧镜**镜框+底座+支架** OBJ（`assets/mirror/mirror_frame.obj`），贴 `assets/mirror/rusty_metal_03_diff.ppm` |
| `safe` | 保险箱展品 OBJ（`assets/safe/safetybox.obj`，源 `source/Safe.fbx`）；高 1.5，居中放在 `(13.0,0,7.0)`，底面贴地；已俯视顺时针转 90°（`SAFE_YAW=-HALF_PI`，正面 +Z→-X 朝西）；按 `vn` 拆顶点后 378 顶点（使用原 OBJ 法向）；`buildSafeObj()` 加载失败时回退白模 |
| `lamp` | 主灯占位几何；点光源位置用 `LAMP_POSITION` |
| `plaque` | 可移动木牌；网格局部原点在中心，位置在 `model` 里 |
| `door` | 门板白模（代码生成，`buildDoor()`，右墙 z∈[4.2,5.8]，x∈[13.90,13.99]，高 3.0） |
| `exhibit_piece` | 人物棋子展品（OBJ，CC-BY，带底座），高 0.60，位置 `(4.10,1.143,3.25)`，位于羊皮纸西北角 |

### 草稿坐标

- `Q=(5.67,1.145,3.81)`，`E=(5.00,1.145,5.00)`，`M=(11.0,1.80,1.70)`
- `O2=(5.34,2.00,3.42)`，`O3=(11.96,1.415,4.20)`，`L=(5.00,2.90,3.00)`
- `exhibit_piece=(4.10,1.143,3.25)`，高 0.60（底座底面在 y=1.143，即羊皮纸表面）
- 机位 P0=(13,2,5)、P1=(10.0,2,7.0, yaw=1.545, pitch=-0.445，构图微调)、P2=(5,2,7)、P3=(10.5,2,3)，对应 `g_anchors[0..3]`

这些是占位近似值，替换正式模型/位置时请保持这些 id 和坐标约定（或同步更新 C/D/E 的日志）。

## 6. 协作规则

- 开始前 `git pull`；改完只 `git add` 自己改的文件；提交信息写清楚（例如 `B: 添加 P0-P3 机位切换`）。
- **默认只改本地、编译验证，不自动 `commit` 或 `push`；除非任务明确要求提交/推送，或负责人（A）确认后再提交。**
- 不 `git push --force`、不 `git reset --hard` 后强推，不把整个旧目录拷回去覆盖。
- A 持有 `main.cpp` 的整体结构；B/C/D/E 尽量把模块拆成独立函数/头文件，改动前先在群里说明，避免同时改 `main.cpp`。
- 修改相机/输入时保持两种模式可切换、`R` 回 P2、`F` 切模式、P2 机位可用；修改 7×4 布局前必须先确认（PPT 平面图、P0–P3、门/保险箱/柜子都会受影响）。
- 先跑通 headless 再交；不要把只有 Windows / 只有 Mac 的代码路径弄坏。Windows 同学编译报错要贴出来，不隐藏。
- 不反编译/复制游戏源码或素材；不引入第三方库。

### Git 安全流程（多人同时改时）

假设 A、B 都从同一个 `main` 开始：

```text
ver1 ── A 改文件1 ── A 提交并 push
   └── B 改文件2 ── B 提交后 push 被拒绝
```

- B 的 `push` 会被 Git 拒绝（non-fast-forward），**不能 `--force`**；
- B 执行 `git pull --rebase`（或普通 `git pull`），文件1 保留 A 的改动，文件2 保留 B 的改动；
- 再 `git push`，远程同时有 A、B 的改动；
- 如果 `pull` 报冲突，读清楚两边的改动再解决，不能直接选择“覆盖全部”；
- `git status` 确认只提交自己改的文件；不要用整目录覆盖同步。

每次推送前至少确认：`make`/CMake 成功、`--headless` 能出图、没有把别人的文件改回旧版。

## 7. 第二周建议实现顺序

1. **B**：占位 `g_anchors[0..3]` 和 `1`–`4` 切换已接入；后续可按正式展品位置调整，并继续做路线。
2. **B**：用 `My_BSpline.h` 在 P0→P1→P2→P3 上采样；路线运行时只按参数 s 更新相机，不重建采样；空格暂停/继续；结束后回 P2。机位锚点已用 `g_anchors` 占位，可调整。
3. **D**：主灯与多物体 shadow map 基础已由 A 接入；D 接着做实验二（固定 P2/L/Q、只移动木牌 O₂、记录 Q 阴影 dQ/dMap/bias/RGB）。
4. **A**：占位白模、2K 羊皮纸纹理、机位、人物棋子展品（`exhibit_piece`）、旧镜展品（`mirror`+`mirror_frame`）和保险箱展品（`safe`，`assets/safe/safetybox.obj`）已接入；3 个 OBJ 展品已齐，后续替换其余占位模型/统一主题。
   已完成对 E 实验三提交的审查修复（`.gitignore`、世界空间视点向量、O3 姿态、X 重复日志），记录见 `code/E实验三_光追反射日志.md` 第 8 节。
5. **C/E**：2K 羊皮纸纹理、羊皮纸 UV、真实旧镜（`mirror`+`mirror_frame`）/正式保险箱 OBJ（`safe`）/木牌 O3、P1/P3 机位已可用；开始接入实验一/三，先写独立函数和日志，不直接改 `renderScene` 主流程。

## 8. 待解决问题（每次做完更新）

- Windows 构建已在真实 Windows 上验证（2026-12-24：`build_windows.bat` 与 CMake Win32 Release 均可编译并 `--headless` 出图；改动用 `glut_extra_win32.cpp` 垫片和 `SetConsoleOutputCP(65001)`）；macOS 侧本轮未重验。
- 灯光/阴影基础已在 cabin 启用（单主灯、多物体 shadow map、距离衰减、冷色低环境光）；`buildSceneShadowMap` 已做脏标记缓存（相机移动不重建，灯/投影物变化重建）；旧 `buildShadowMap` 仍留给 legacy 路径；羊皮纸已换 2K 纸纹理。
- 已修保险箱法向：`buildSafeObj()` 调用 `loadObjFile(..., true)` 按 `(v,vn)` 拆顶点，保留 OBJ 原始法向；第 4→5 格亮斑跳变问题验证消失。其他 OBJ 默认仍用共享顶点平均法向。
- 占位机位已实现；B 样条路线、暂停/回位仍未实现。
- E 实验三已接入并修复；E 待办见 `code/E实验三_光追反射日志.md` 第 9 节（Windows 复测、正式保险箱复测、完整同机位光追等）。
- 7×4 布局是否加第 8 列待定（目前决定先不改）。
- 3 个 OBJ 展品已齐（`exhibit_piece`、`mirror`、`safe`）；人员角色对应待确认。
- AI 使用记录、每次改动前的预测和 `--headless` 验证结果需要补进个人记录。
