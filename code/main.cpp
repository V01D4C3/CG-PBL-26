// 计算机图形学 第 10 周：OBJ 简单光照与阴影
// 只保留 torus + 阴影接收平面；曲线/曲面模块已移除。
#include "platform_glut.h"
#include "GLUT.H"

#include "My_3D_Display.h"
#include "My_Frustum_Clip.h"
#include "My_Lighting.h"
#include "My_Model3D.h"
#include "My_Obj_Loader.h"
#include "My_Projection3D.h"
#include "My_Texture.h"
#include "My_View_Transform.h"
#include "My_Grid.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

//---------------------------------------------------------------------------
// 缓冲
//---------------------------------------------------------------------------
float depthBuffer[WIN_H][WIN_W];
int colorBuffer[WIN_H][WIN_W][3];
bool g_depthTestOn = true;

//---------------------------------------------------------------------------
// 管线常量
//---------------------------------------------------------------------------
static const float PROJ_D = -2.0f;
static float g_nearZ = 1.0f;
static const float FAR_Z = 30.0f;
static const float TAN_HALF = 0.5f;
static const float ORTHO_HALF = 3.0f;
static const float SCREEN_SCALE = 280.0f;
static const float DEPTH_CLEAR = -1e9f;

//---------------------------------------------------------------------------
// 模型 / 视点
//---------------------------------------------------------------------------
static float modelTx = 0, modelTy = 0, modelTz = 0;
static float modelRx = 0, modelRy = 0, modelRz = 0;
static float modelSx = 1, modelSy = 1, modelSz = 1;
static my_homogeneous_point modelCenter(0, 0, 0, 1);

static float camYaw = 0.50f;
static float camPitch = 0.25f;
static float camRadius = 5.5f;
static my_homogeneous_point camTarget(0, 0, 0, 1);

static bool usePerspective = true;
static bool cullBackfaceOn = true;
static bool fillMode = true;

//---------------------------------------------------------------------------
// 光照 / 阴影
//---------------------------------------------------------------------------
static bool g_lightingOn = true;
static int g_lightMode = 0;   // 0=叠加 1=环境 2=漫反射 3=高光 4=关闭
// 着色策略：Flat 一个面一次光；Gouraud 顶点算色、面内插值；
// Phong 片元插值 P/N/UV，单位化 N 后逐片元重算光照。
static int g_shadeMode = 2;   // 0=Flat 1=Gouraud 2=Phong
static bool g_shadowOn = true;
// 纹理开关与过滤方式：U 切开关，K 切最近邻/双线性
static bool g_textureOn = true;
static bool g_bilinear = true;
static bool g_shadowDebug = false;
static bool g_cabinMode = true;
static bool g_gridView = false;
static bool g_showGrid = false;   // 地板格子线默认隐藏，G 键切换（--gridview 时强制显示）

// 光源在“世界空间”定义：R 键绕世界 Y 转，每帧再乘 V 得到 g_lightPosView。
// 这样光源不会跟着相机转，shadow map 也能用同一个世界空间光源。
static float g_lightYaw = -0.60f;
static float g_lightPitch = 0.30f;
static float g_lightRadius = 10.0f;
static Vec3 g_lightWorld = {0.0f, 0.0f, 0.0f};
static Vec3 g_lightPosView = {3.0f, 3.0f, -1.0f};

// 第二盏点光源：不同位置、暖色；先只做直接光，不单独建 shadow map
static float g_light2Yaw = 2.40f;
static float g_light2Pitch = 0.35f;
static float g_light2Radius = 7.0f;
static Vec3 g_light2World = {0.0f, 0.0f, 0.0f};
static Vec3 g_light2PosView = {0.0f, 0.0f, 0.0f};
static float g_light2Il[3] = {1.0f, 0.65f, 0.35f};

// Shadow map：从光源看场景的深度图。
// 存的是光源空间线性深度 D=-z_light，比较时用 D，bias 的单位就是世界单位。
static const int SHADOW_SIZE = 1024;
static float g_lightProjD = -1.5f;   // 光源投影面，控制光源 FOV（越小越广）
static const float SHADOW_BIAS = 0.05f;
static std::vector<float> g_shadowMap;
static std::vector<float> g_shadowMap2;
static bool g_shadowMapDirty = true;   // 光源或投影物体变化时才重建主灯 shadow map
static void markShadowMapDirty() { g_shadowMapDirty = true; }
static Matrix4 g_lightView = matIdentity();
static Matrix4 g_cameraToLight = matIdentity();
static Matrix4 g_light2View = matIdentity();
static Matrix4 g_light2CameraToLight = matIdentity();

static float g_lightIl[3] = {1.0f, 1.0f, 1.0f};
static const float LIGHT_IA[3] = {0.2f, 0.2f, 0.2f};
static float g_ambientIl[3] = {0.2f, 0.2f, 0.2f};   // cabin 模式改为很低的冷色环境光，legacy 保持原值
static const float MAT_KA[3] = {0.1f, 0.1f, 0.1f};
static const float MAT_KS[3] = {0.2f, 0.2f, 0.2f};
static const float MAT_SHININESS = 32.0f;   // 高光指数，越大亮斑越集中
// cabin 模式的主灯是室内局部光，加一个简单距离衰减；
// P、lp 用的是同一空间（视点空间或世界空间）即可，距离不受刚体变换影响。
static float lightAttenuation(const Vec3& P, const Vec3& lp) {
    if (!g_cabinMode) return 1.0f;
    Vec3 d = vecSub(lp, P);
    float dist2 = d.x * d.x + d.y * d.y + d.z * d.z;
    return 1.0f / (1.0f + 0.12f * dist2);
}

//---------------------------------------------------------------------------
// 场景
//---------------------------------------------------------------------------
static Model3D g_objMesh;    // 船（OBJ）
static Model3D g_planeMesh;

// 最小场景对象接口：几何 + 模型变换 + 后续可扩展的标志。
struct SceneObject {
    Model3D mesh;
    Matrix4 model = matIdentity();
    const Texture* texture = nullptr;
    std::string id;          // 稳定 ID，实验日志/定位用（如 "plaque"）
    bool mirror = false;
    bool visible = true;
    bool receiveShadow = false;
    bool castShadow = true;
    Vec3 emissive = {0.0f, 0.0f, 0.0f};  // 自发光系数：c += emissive * kd
    bool reflector = false;              // cabin 地面一次反射（Lesson12 简化全局光照）
    float reflectivity = 0.12f;          // 该对象反射混合系数（floor 低、table 中、mirror 高）
    bool useFresnel = false;             // 是否用 Schlick Fresnel 的视角变化
    int shadeMode = -1;                  // -1=跟全局；0 flat / 1 gouraud / 2 phong / 3 hybrid
    Vec3 textureGain = {1.0f, 1.0f, 1.0f}; // 仅光栅着色用：提亮纹理对应 kd，不影响 E 的 face.color Kd
};
static std::vector<SceneObject> g_scene;
static Model3D g_roomMesh;
static Model3D g_ceilingMesh;
static Model3D g_floorMesh;
static Model3D g_gridMesh;
static Model3D g_tableMesh;
static Model3D g_parchmentMesh;
static Model3D g_cabinetMesh;
static Model3D g_mirrorMesh;
static Model3D g_mirrorFrameMesh;
static Model3D g_safeMesh;
static Model3D g_lampMesh;
static Model3D g_plaqueMesh;
static Model3D g_doorMesh;
static Model3D g_pieceMesh;
static int g_plaquePose = 0;   // 0 = O2, 1 = O3
static int g_plaquePoseOverride = -1;  // 命令行指定姿态：-1 用默认，0/1 强制覆盖

// E 实验三：CPU 主射线 + 一次镜面反射（旧镜 M）。独立于光栅化主流程，
// 只在显式开关（按键 'x' / 命令行 --raytrace）下跑，写日志记录 R/命中 ID/t/RGB。
static bool g_raytraceDemo = false;
static bool g_raytraceReported = false;   // 一次渲染帧内只跑一次，避免每帧刷屏
static const float RAY_EPS = 1e-3f;
static const float RAY_T_MAX = 40.0f;

static const float CELL_SIZE = 2.0f;
static const float GRID_EYE_HEIGHT = 1.8f;
static const float FREE_EYE_HEIGHT = 2.0f;
static const float PLAYER_RADIUS = 0.33f;
static const float MODE_TWEEN_TIME = 0.38f;
static const float STEP_TWEEN_TIME = 0.24f;
static const float TURN_TWEEN_TIME = 0.22f;
static const float HALF_PI = 1.57079632679f;
static const float ROOM_W = 7.0f * CELL_SIZE;
static const float ROOM_D = 4.0f * CELL_SIZE;
static const float ROOM_H = 4.2f;  // 只放大平面，房间高度和桌高不变

enum MoveMode {
    MOVE_FREE,
    MOVE_GRID
};
static MoveMode g_moveMode = MOVE_FREE;

// 第一人称相机：眼高固定，只在 XZ 平面移动。
struct CabinCamera {
    Vec3 eye;
    float yaw;    // 0 朝 -Z，正值向右
    float pitch;  // 正值抬头
};
static CabinCamera g_player = {
    {2.5f * CELL_SIZE, FREE_EYE_HEIGHT, 3.5f * CELL_SIZE}, 0.0f, -0.30f
};
static bool g_moveKeys[256] = {false};
static bool g_arrowKeys[4] = {false};  // 左/右/上/下
static float g_mouseTurnAccum = 0.0f;

// 第二周占位机位：P0 门内、P1 保险箱前、P2 桌前、P3 柜前。
// 以后 B 做路线时可按实际展品位置再调；当前先用近似坐标让实验能跑。
static const CabinCamera g_anchors[4] = {
    {{13.0f, FREE_EYE_HEIGHT, 5.0f}, -HALF_PI, 0.0f},
    {{10.0f, FREE_EYE_HEIGHT, 7.0f}, 1.545f, -0.445f},  // P1：按保险箱实际屏幕轮廓居中
    {{5.0f, FREE_EYE_HEIGHT, 7.0f}, 0.0f, -0.30f},
    // P3：柜子右半边正前方；视线对准镜心 (11.0, 1.8, 1.70)。
    // 用 x=10.5 而不是格子正中心 x=11，使反射线继续命中东南角保险箱。
    {{10.5f, FREE_EYE_HEIGHT, 3.0f}, 0.3672f, -0.1426f}
};

// 草稿占位点（世界坐标）：后续换正式模型/位置时统一改这里。
static const Vec3 Q_POSITION = {5.67f, 1.145f, 3.81f};      // 羊皮纸上的固定承影点
static const Vec3 E_POSITION = {5.0f, 1.145f, 5.0f};        // 羊皮纸靠南的边
static const Vec3 M_POSITION = {11.0f, 1.8f, 1.70f};        // 旧镜反射点（柜子右半边柜顶镜面）
static const Vec3 O2_POSITION = {5.34f, 2.0f, 3.42f};       // 木牌：灯与 Q 之间
static const Vec3 O3_POSITION = {11.96f, 1.415f, 4.2f};     // 木牌：旧镜反射线上（镜位右移后重算）
static const Vec3 LAMP_POSITION = {5.0f, 2.9f, 3.0f};       // 主灯位置
// 人物棋子展品（OBJ）：立在羊皮纸西北角，避开 Q、E、灯到 Q 的光路和 P3 的镜面视线。
static const Vec3 PIECE_POSITION = {4.10f, 1.143f, 3.25f};
static const float PIECE_HEIGHT = 0.60f;
// 旧镜：玻璃和镜框/底座/支架拆成两个 OBJ；缩放后让镜面中心仍在 M=(9.67,1.80,1.70)。
// 柜子占 x∈[8,12]，右半边为 x∈[10,12]；镜心放在右半边中间 x=11.0。
// 锁定模式站在正前方格子中心 (11, 1.8, 3) 朝北看时，镜心正好在视野正中心。
static const Vec3 MIRROR_POSITION = {11.0f, 1.125f, 1.70f};
// 保险箱展品（OBJ）：放在右下角，高 1.5，底面贴地。
static const Vec3 SAFE_POSITION = {13.0f, 0.0f, 7.0f};
static const float SAFE_HEIGHT = 1.5f;
// 俯视顺时针 90°：OBJ 的正面 +Z（南）转到 -X（西，朝向陈列室/P1）。
static const float SAFE_YAW = -HALF_PI;

// 模式切换、格点移动的相机平滑过渡。
struct CameraTween {
    bool active = false;
    float t = 0.0f;
    float duration = 0.0f;
    Vec3 fromEye = {0, 0, 0};
    Vec3 toEye = {0, 0, 0};
    float fromYaw = 0.0f;
    float toYaw = 0.0f;
    float fromPitch = 0.0f;
    float toPitch = 0.0f;
};
static CameraTween g_tween;

// 全局光照：地面一次镜面反射
struct SceneTri {
    Vec3 a, b, c;
    Vec3 na, nb, nc;
    float kd[3];
    const Texture* tex = nullptr;
    my_homogeneous_point uva = my_homogeneous_point(0, 0, 0, 0);
    my_homogeneous_point uvb = my_homogeneous_point(0, 0, 0, 0);
    my_homogeneous_point uvc = my_homogeneous_point(0, 0, 0, 0);
    Vec3 emissive = {0.0f, 0.0f, 0.0f};
};
static std::vector<SceneTri> g_sceneTris;
struct ReflectionBVHNode {
    Vec3 mn, mx;
    int left = -1;
    int right = -1;
    int start = 0;
    int count = 0;
};
static std::vector<ReflectionBVHNode> g_reflBVH;
static std::vector<int> g_reflOrder;
static bool g_reflectionOn = true;
static const float REFLECTION_K = 0.12f;        // 木地板/木桌：低反射率，不能像镜面
static const float MIRROR_REFLECT_K = 0.80f;    // 镜面玻璃：真正的镜子反射
static const float FLOOR_REFLECT_K = 0.03f;     // 地板单独更低（反射面积大，看起来更明显）
static const int REFLECTION_BLOCK = 2;     // 地板反射每 2×2 像素块求一次
static std::vector<float> g_reflectionCache;
static int g_reflectionCacheW = 0;
static int g_reflectionCacheH = 0;
static Texture g_texChecker;
static Texture g_texTorus;
static Texture g_texParchment;   // 羊皮纸纹理（ambientCG Paper005 Color）
static Texture g_texRust;        // 镜框/底座的生锈金属纹理（Poly Haven rusty_metal_03）
static Texture g_texFloorWood;   // 主地板（ambientCG WoodFloor041 Color）
static Texture g_texTableWood;   // 桌面/木牌（ambientCG Wood029 Color）
static Texture g_texPlanks;      // 柜子/门（ambientCG Planks039 Color）
static Texture g_texWall;        // 墙面（ambientCG PaintedPlaster010 Color）
static Texture g_texCeiling;     // 天花板（ambientCG PaintedPlaster015 Color）
static Texture g_texSafeSteel;   // 保险箱（ambientCG CorrugatedSteel007B Color）
static bool g_objReady = false;
static std::string g_objPath;

struct FrameStats {
    int facesTotal = 0;
    int facesDrawn = 0;
    int facesCulled = 0;
    int facesOutside = 0;
    int facesPartial = 0;
    int nonWhite = 0;
    double ms = 0;
};
static FrameStats g_lastStats;
static unsigned long g_frameNo = 0;

//---------------------------------------------------------------------------
// 矩阵
//---------------------------------------------------------------------------
static Matrix4 buildModelMatrix() {
    Matrix4 T = matTranslate(modelTx, modelTy, modelTz);
    Matrix4 Tc = matTranslate(modelCenter.x, modelCenter.y, modelCenter.z);
    Matrix4 R = matMultiply(matRotateZ(modelRz),
                 matMultiply(matRotateY(modelRy), matRotateX(modelRx)));
    Matrix4 S = matScale(modelSx, modelSy, modelSz);
    Matrix4 Tneg = matTranslate(-modelCenter.x, -modelCenter.y, -modelCenter.z);
    return matMultiply(T, matMultiply(Tc, matMultiply(R, matMultiply(S, Tneg))));
}

static void resetTransform() {
    modelTx = modelTy = modelTz = 0;
    modelRx = modelRy = modelRz = 0;
    modelSx = modelSy = modelSz = 1;
}

static void resetCamera() {
    camYaw = 0.50f;
    camPitch = 0.25f;
    camRadius = 5.5f;
    camTarget = my_homogeneous_point(0, 0, 0, 1);
    modelCenter = camTarget;
}

//---------------------------------------------------------------------------
// 平面 / OBJ
//---------------------------------------------------------------------------
static void buildPlaneMesh() {
    g_planeMesh = Model3D();
    const int N = 80;
    const float S = 3.0f;
    const float Y = -1.0f;   // 水平地面：y=-1，法向 +Y

    for (int i = 0; i <= N; ++i) {
        for (int j = 0; j <= N; ++j) {
            float x = -S + 2.0f * S * (float)i / (float)N;
            float z = -S + 2.0f * S * (float)j / (float)N;
            g_planeMesh.vertices.push_back(my_homogeneous_point(x, Y, z, 1));
            g_planeMesh.normals.push_back(my_homogeneous_point(0, 1, 0, 0));
            // 地面 UV：x/z ∈ [-S,S] 映射到 [0,1]
            g_planeMesh.uvs.push_back(my_homogeneous_point(
                (x + S) / (2.0f * S), (z + S) / (2.0f * S), 0.0f, 0.0f));
        }
    }
    for (int i = 0; i < N; ++i) {
        for (int j = 0; j < N; ++j) {
            int a = i * (N + 1) + j;
            int b = a + 1;                 // z+
            int c = (i + 1) * (N + 1) + j; // x+
            int d = c + 1;
            Face f;
            f.id = (int)g_planeMesh.faces.size();
            f.vIndices = {a, b, d, c};      // 绕序朝 +Y
            f.vtIndices.assign(4, -1);
            f.vnIndices.assign(4, -1);
            f.color[0] = 0.80f;
            f.color[1] = 0.80f;
            f.color[2] = 0.82f;
            g_planeMesh.faces.push_back(f);
        }
    }
    g_planeMesh.outwardNormals = true;
}

// 给房间/格子追加一个四边形面。
// desiredN 指向希望看到的面法向；函数会自动翻转绕序，避免背面剔除吃掉。
static void addQuadFace(Model3D& mesh,
                        const my_homogeneous_point& a,
                        const my_homogeneous_point& b,
                        const my_homogeneous_point& c,
                        const my_homogeneous_point& d,
                        float nx, float ny, float nz,
                        float r, float g, float bl) {
    my_homogeneous_point p[4] = {a, b, c, d};
    float x1 = p[1].x - p[0].x, y1 = p[1].y - p[0].y, z1 = p[1].z - p[0].z;
    float x2 = p[2].x - p[0].x, y2 = p[2].y - p[0].y, z2 = p[2].z - p[0].z;
    float cx = y1 * z2 - z1 * y2;
    float cy = z1 * x2 - x1 * z2;
    float cz = x1 * y2 - y1 * x2;
    if (cx * nx + cy * ny + cz * nz < 0.0f) {
        my_homogeneous_point tmp = p[1];
        p[1] = p[3];
        p[3] = tmp;
    }

    int base = (int)mesh.vertices.size();
    for (int i = 0; i < 4; ++i) {
        mesh.vertices.push_back(p[i]);
        mesh.normals.push_back(my_homogeneous_point(nx, ny, nz, 0.0f));
    }
    Face f;
    f.id = (int)mesh.faces.size();
    f.vIndices = {base, base + 1, base + 2, base + 3};
    f.vtIndices.assign(4, -1);
    f.vnIndices.assign(4, -1);
    f.color[0] = r;
    f.color[1] = g;
    f.color[2] = bl;
    mesh.faces.push_back(f);
}

// 把一面大墙按 su×sv 细分：混合着色是顶点光照，大四边形只有 4 个顶点时
// 裁剪边界一换就会整面跳色；细分后顶点色采样更密。
static void addSubdividedQuadFace(Model3D& mesh,
                                  const my_homogeneous_point& a,
                                  const my_homogeneous_point& b,
                                  const my_homogeneous_point& c,
                                  const my_homogeneous_point& d,
                                  float nx, float ny, float nz,
                                  float r, float g, float bl,
                                  int su, int sv) {
    for (int iv = 0; iv < sv; ++iv) {
        for (int iu = 0; iu < su; ++iu) {
            my_homogeneous_point q[4];
            const float ts[2] = {(float)iu / su, (float)(iu + 1) / su};
            const float vs[2] = {(float)iv / sv, (float)(iv + 1) / sv};
            int qi = 0;
            // 与 addQuadFace 的 a→b→c→d 绕序一致：v=0 边是 a-b，v=1 边是 d-c
            for (int jv = 0; jv < 2; ++jv) {
                for (int ju = 0; ju < 2; ++ju) {
                    float t = ts[ju], v = vs[jv];
                    float w00 = (1-t)*(1-v), w10 = t*(1-v);
                    float w01 = (1-t)*v, w11 = t*v;
                    q[qi].x = w00*a.x + w10*b.x + w01*d.x + w11*c.x;
                    q[qi].y = w00*a.y + w10*b.y + w01*d.y + w11*c.y;
                    q[qi].z = w00*a.z + w10*b.z + w01*d.z + w11*c.z;
                    q[qi].w = 1.0f;
                    ++qi;
                }
            }
            // 这里给出的顺序是 a,b,d,c 的网格；转回四边形循环顺序 a,b,c,d
            addQuadFace(mesh, q[0], q[1], q[3], q[2], nx, ny, nz, r, g, bl);
        }
    }
}

// 用 6 个四边形拼一个长方体；法向朝外部。
static void addBoxFaces(Model3D& mesh,
                        float x0, float x1,
                        float y0, float y1,
                        float z0, float z1,
                        float r, float g, float bl) {
    addQuadFace(mesh, {x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1},
                0, 1, 0, r, g, bl);
    addQuadFace(mesh, {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1},
                0, -1, 0, r, g, bl);
    addQuadFace(mesh, {x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0},
                0, 0, -1, r, g, bl);
    addQuadFace(mesh, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1},
                0, 0, 1, r, g, bl);
    addQuadFace(mesh, {x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0},
                -1, 0, 0, r, g, bl);
    addQuadFace(mesh, {x1, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x1, y1, z0},
                1, 0, 0, r, g, bl);
}

// 给程序几何补 UV：每个面按主法向选一个局部平面投影，
// 用“整个对象最大边长”做统一尺度，保证 UV 落在 [0,1]（采样是 clamp，不是 repeat）。
// swapXFaceUV=true 时把 ±X 面的 u 改沿 y（竖木板门用）。
static void assignBoxUVs(Model3D& mesh, float scale, bool swapXFaceUV,
                         float texAspect = 1.0f) {
    if (mesh.vertices.empty() || scale < 1e-6f) return;
    if (texAspect < 1e-6f) texAspect = 1.0f;
    float mn[3], mx[3];
    computeModelBounds(mesh, mn, mx);
    // texAspect = 纹理宽/高；v 方向的世界跨度 = u 方向的跨度 / texAspect，
    // 否则 2:1 的木板贴图会被压扁/拉长。
    float vScale = scale / texAspect;
    for (Face& f : mesh.faces) {
        if (f.vIndices.size() < 3) continue;
        const my_homogeneous_point& p0 = mesh.vertices[(size_t)f.vIndices[0]];
        const my_homogeneous_point& p1 = mesh.vertices[(size_t)f.vIndices[1]];
        const my_homogeneous_point& p2 = mesh.vertices[(size_t)f.vIndices[2]];
        float ax = p1.x - p0.x, ay = p1.y - p0.y, az = p1.z - p0.z;
        float bx = p2.x - p0.x, by = p2.y - p0.y, bz = p2.z - p0.z;
        float nx = ay * bz - az * by;
        float ny = az * bx - ax * bz;
        float nz = ax * by - ay * bx;
        int axis = 0;
        if (std::fabs(ny) > std::fabs(nx) && std::fabs(ny) >= std::fabs(nz)) axis = 1;
        else if (std::fabs(nz) > std::fabs(nx)) axis = 2;

        int uvStart = (int)mesh.uvs.size();
        for (size_t j = 0; j < f.vIndices.size(); ++j) {
            const my_homogeneous_point& p = mesh.vertices[(size_t)f.vIndices[j]];
            float u = 0.0f, v = 0.0f;
            if (axis == 1) {                 // ±Y 大面：xz 平面
                u = (p.x - mn[0]) / scale;
                v = (p.z - mn[2]) / vScale;
            } else if (axis == 0) {          // ±X 大面：yz 平面
                if (swapXFaceUV) {
                    u = (p.y - mn[1]) / scale;
                    v = (p.z - mn[2]) / vScale;
                } else {
                    u = (p.z - mn[2]) / scale;
                    v = (p.y - mn[1]) / vScale;
                }
            } else {                         // ±Z 大面：xy 平面
                u = (p.x - mn[0]) / scale;
                v = (p.y - mn[1]) / vScale;
            }
            if (u < 0.0f) u = 0.0f; if (u > 1.0f) u = 1.0f;
            if (v < 0.0f) v = 0.0f; if (v > 1.0f) v = 1.0f;
            mesh.uvs.push_back(my_homogeneous_point(u, v, 0.0f, 0.0f));
        }
        f.vtIndices.resize(f.vIndices.size());
        for (size_t j = 0; j < f.vIndices.size(); ++j) {
            f.vtIndices[j] = uvStart + (int)j;
        }
    }
}

// 房间墙体和地板：x∈[0,14]，z∈[0,8]，y∈[0,4.2]，法向朝内。
// 天花板单独由 buildCeiling() 生成，便于墙/顶用不同材质。
static void buildRoomBox(Model3D& room) {
    room = Model3D();
    const float W = ROOM_W;
    const float D = ROOM_D;
    const float H = ROOM_H;
    const float floorC[3] = {0.18f, 0.14f, 0.10f};
    // PaintedPlaster010 的 tint；地板已被独立 floor 对象盖住。
    const float wallC[3]  = {0.80f, 0.82f, 0.78f};

    addQuadFace(room, {0, 0, 0}, {W, 0, 0}, {W, 0, D}, {0, 0, D},
                0, 1, 0, floorC[0], floorC[1], floorC[2]);
    // 墙用 4×2 小四边形细分；Gouraud/混合着色的顶点光照更密，
    // 减少大面裁剪边界切换时的亮度跳变（纹理 UV 仍按世界坐标连续）。
    addSubdividedQuadFace(room, {0, 0, 0}, {W, 0, 0}, {W, H, 0}, {0, H, 0},
                          0, 0, 1, wallC[0], wallC[1], wallC[2], 8, 4);
    addSubdividedQuadFace(room, {0, 0, D}, {W, 0, D}, {W, H, D}, {0, H, D},
                          0, 0, -1, wallC[0], wallC[1], wallC[2], 8, 4);
    addSubdividedQuadFace(room, {0, 0, 0}, {0, 0, D}, {0, H, D}, {0, H, 0},
                          1, 0, 0, wallC[0], wallC[1], wallC[2], 8, 4);
    addSubdividedQuadFace(room, {W, 0, 0}, {W, 0, D}, {W, H, D}, {W, H, 0},
                          -1, 0, 0, wallC[0], wallC[1], wallC[2], 8, 4);
    assignBoxUVs(room, ROOM_W, false);
    room.outwardNormals = true;
}

// 独立天花板（PaintedPlaster015），与墙面分开后可用不同纹理和 tint。
// 格线俯视图不加入这个对象（否则会挡住从上方看的 7×4 格子）。
static void buildCeiling(Model3D& ceiling) {
    ceiling = Model3D();
    const float ceilC[3] = {0.36f, 0.36f, 0.35f};
    addQuadFace(ceiling, {0, ROOM_H, 0}, {ROOM_W, ROOM_H, 0},
                {ROOM_W, ROOM_H, ROOM_D}, {0, ROOM_H, ROOM_D},
                0, -1, 0, ceilC[0], ceilC[1], ceilC[2]);
    assignBoxUVs(ceiling, ROOM_W, false);
    ceiling.outwardNormals = true;
}

// 独立地表：盖在 room 的地板之上（避免 room 的墙/顶也吃到地板纹理）。
// 放在 y=0.01，地面格线仍在 y=0.03，不冲突。
static void buildFloor(Model3D& floor) {
    floor = Model3D();
    addQuadFace(floor, {0, 0.01f, 0}, {ROOM_W, 0.01f, 0},
                {ROOM_W, 0.01f, ROOM_D}, {0, 0.01f, ROOM_D},
                0, 1, 0, 1.0f, 0.96f, 0.90f);
    assignBoxUVs(floor, ROOM_W, false);
    floor.outwardNormals = true;
}

// 地面 7×4 格：把 13 条线段变成贴地的薄四边形，不用纹理。
static void buildGridGeometry(Model3D& grid) {
    grid = Model3D();
    std::vector<GridSegment> segs;
    buildGridSegments(segs);
    const float halfW = 0.025f * CELL_SIZE;
    const float y = 0.015f * CELL_SIZE;
    const float lineC[3] = {0.85f, 0.68f, 0.35f};

    for (const GridSegment& s : segs) {
        float x1 = s.x1 * CELL_SIZE, x2 = s.x2 * CELL_SIZE;
        float z1 = s.z1 * CELL_SIZE, z2 = s.z2 * CELL_SIZE;
        if (s.x1 == s.x2) {
            addQuadFace(grid,
                        {x1 - halfW, y, z1}, {x1 + halfW, y, z1},
                        {x1 + halfW, y, z2}, {x1 - halfW, y, z2},
                        0, 1, 0, lineC[0], lineC[1], lineC[2]);
        } else {
            addQuadFace(grid,
                        {x1, y, z1 - halfW}, {x2, y, z1 - halfW},
                        {x2, y, z1 + halfW}, {x1, y, z1 + halfW},
                        0, 1, 0, lineC[0], lineC[1], lineC[2]);
        }
    }
    grid.outwardNormals = true;
}

// 3×2 的粗桌面 + 四条腿；坐标对应地图上的 3×2 格。
static void buildTable(Model3D& table) {
    table = Model3D();
    const float x0 = 1.0f * CELL_SIZE, x1 = 4.0f * CELL_SIZE;
    const float z0 = 1.0f * CELL_SIZE, z1 = 3.0f * CELL_SIZE;
    // 人物尺度不变：只放大桌子长宽，桌高保持 1.125。
    const float top = 1.125f;
    const float thickness = 0.12f;
    const float legH = top - thickness;
    const float legW = 0.18f;
    // 颜色作为 Wood029 的 tint；纹理本身已带深色木纹，不再乘旧的低亮度纯色。
    const float topC[3] = {0.95f, 0.92f, 0.88f};
    const float legC[3] = {0.72f, 0.68f, 0.63f};

    addBoxFaces(table, x0, x1, top - thickness, top, z0, z1,
                topC[0], topC[1], topC[2]);

    float lx[2] = {x0 + 0.24f, x1 - 0.24f};
    float lz[2] = {z0 + 0.24f, z1 - 0.24f};
    for (int ix = 0; ix < 2; ++ix) {
        for (int iz = 0; iz < 2; ++iz) {
            addBoxFaces(table, lx[ix] - legW * 0.5f, lx[ix] + legW * 0.5f,
                        0.0f, legH,
                        lz[iz] - legW * 0.5f, lz[iz] + legW * 0.5f,
                        legC[0], legC[1], legC[2]);
        }
    }
    assignBoxUVs(table, 6.0f, false);
    table.outwardNormals = true;
}

static void resetPlayerCamera();

// 羊皮纸：草稿纹理 + UV；后续换成正式地图纹理时保持同样的 UV 约定即可。
static void buildParchment(Model3D& parchment) {
    parchment = Model3D();
    const float x0 = 1.70f * CELL_SIZE, x1 = 3.30f * CELL_SIZE;
    const float z0 = 1.45f * CELL_SIZE, z1 = 2.55f * CELL_SIZE;
    int firstVertex = (int)parchment.vertices.size();
    addQuadFace(parchment,
                {x0, 1.143f, z0}, {x1, 1.143f, z0},
                {x1, 1.143f, z1}, {x0, 1.143f, z1},
                0, 1, 0, 0.95f, 0.9f, 0.8f);
    int faceIndex = (int)parchment.faces.size() - 1;
    int firstUV = (int)parchment.uvs.size();
    for (int i = 0; i < 4; ++i) {
        const my_homogeneous_point& p = parchment.vertices[(size_t)(firstVertex + i)];
        float u = (p.x - x0) / (x1 - x0);
        float v = (p.z - z0) / (z1 - z0);
        parchment.uvs.push_back(my_homogeneous_point(u, v, 0.0f, 0.0f));
    }
    parchment.faces[(size_t)faceIndex].vtIndices =
        {firstUV, firstUV + 1, firstUV + 2, firstUV + 3};
    parchment.outwardNormals = true;
}

// 草稿白模：柜子、旧镜、保险箱、主灯、木牌、门。
// 这些只是占位；后续替换成正式模型时保持对象 id 和世界坐标含义不变。
static void buildCabinet(Model3D& cabinet) {
    cabinet = Model3D();
    // 柜子与桌子同高：顶面 y = 1.125。
    addBoxFaces(cabinet, 8.0f, 12.0f, 0.0f, 1.125f, 0.0f, 2.0f,
                0.95f, 0.90f, 0.82f);
    assignBoxUVs(cabinet, 4.0f, false, 2.0f);   // Planks039 是 2:1
    cabinet.outwardNormals = true;
}

static void buildMirror(Model3D& mirror) {
    mirror = Model3D();
    // 旧镜立在柜子顶面上（底边 y=1.125），不再是贴在柜子前脸。
    addQuadFace(mirror,
                {8.97f, 1.125f, 1.70f}, {10.37f, 1.125f, 1.70f},
                {10.37f, 2.475f, 1.70f}, {8.97f, 2.475f, 1.70f},
                0.0f, 0.0f, 1.0f, 0.55f, 0.72f, 0.78f);
    mirror.outwardNormals = true;
}

// 加载新的旧镜 OBJ：镜面与镜框/底座/支架拆成两个文件，按同一变换归一化。
// 返回 false 时调用方回退到上面的占位白模。
static bool buildMirrorModels(Model3D& glass, Model3D& frame) {
    glass = Model3D();
    frame = Model3D();
    ObjLoadReport rep;
    const char* dirs[] = {"assets/mirror/", "code/assets/mirror/", "../code/assets/mirror/"};
    bool okGlass = false, okFrame = false;
    for (const char* d : dirs) {
        std::string g = std::string(d) + "mirror_glass.obj";
        std::string f = std::string(d) + "mirror_frame.obj";
        if (!okGlass) {
            glass = Model3D();
            if (loadObjFile(g.c_str(), glass, rep)) okGlass = true;
        }
        if (!okFrame) {
            frame = Model3D();
            if (loadObjFile(f.c_str(), frame, rep)) okFrame = true;
        }
        if (okGlass && okFrame) break;
    }
    if (!okGlass || !okFrame) {
        std::printf("[OBJ] 旧镜加载失败（glass=%d frame=%d）：%s\n",
                    okGlass ? 1 : 0, okFrame ? 1 : 0, rep.error.c_str());
        return false;
    }

    float gmn[3], gmx[3], fmn[3], fmx[3];
    computeModelBounds(glass, gmn, gmx);
    computeModelBounds(frame, fmn, fmx);
    float mn[3], mx[3];
    for (int i = 0; i < 3; ++i) {
        mn[i] = gmn[i] < fmn[i] ? gmn[i] : fmn[i];
        mx[i] = gmx[i] > fmx[i] ? gmx[i] : fmx[i];
    }
    float height = mx[1] - mn[1];
    float glassCenterY = 0.5f * (gmn[1] + gmx[1]);
    float baseToGlass = glassCenterY - mn[1];  // 底面到镜面中心的高度
    if (height < 1e-6f || baseToGlass < 1e-6f) return false;
    // 按“镜面中心 y 落在 M_POSITION.y=1.80”确定缩放，同时底面贴柜顶。
    float scale = (M_POSITION.y - MIRROR_POSITION.y) / baseToGlass;
    // 以镜面的 x/z 中心为原点，使镜面平面落在 z=1.70。
    float cx = 0.5f * (gmn[0] + gmx[0]);
    float cz = 0.5f * (gmn[2] + gmx[2]);

    for (auto& p : glass.vertices) {
        p.x = (p.x - cx) * scale;
        p.y = (p.y - mn[1]) * scale;
        p.z = (p.z - cz) * scale;
    }
    for (auto& p : frame.vertices) {
        p.x = (p.x - cx) * scale;
        p.y = (p.y - mn[1]) * scale;
        p.z = (p.z - cz) * scale;
    }
    // 镜面用冷色平板材质（真正的反射由 E 的光追/反射实验负责），
    // 镜框/底座/支架用生锈金属纹理（纹理只乘漫反射，颜色保持中性）。
    for (auto& f : glass.faces) {
        f.color[0] = 0.62f;
        f.color[1] = 0.80f;
        f.color[2] = 0.88f;
    }
    for (auto& f : frame.faces) {
        f.color[0] = 0.95f;
        f.color[1] = 0.95f;
        f.color[2] = 0.95f;
    }
    glass.outwardNormals = true;
    frame.outwardNormals = true;

    float worldGlassY = (glassCenterY - mn[1]) * scale + MIRROR_POSITION.y;
    float worldGlassZ = (0.5f * (gmn[2] + gmx[2]) - cz) * scale + MIRROR_POSITION.z;
    std::printf("[OBJ] mirror glass=%d面 frame=%d面 总高 %.3f -> %.3f "
                "镜心世界坐标≈(%.3f, %.3f, %.3f)\n",
                (int)glass.faces.size(), (int)frame.faces.size(),
                height, height * scale,
                MIRROR_POSITION.x + (0.5f * (gmn[0] + gmx[0]) - cx) * scale,
                worldGlassY, worldGlassZ);
    return true;
}

static void buildSafe(Model3D& safe) {
    safe = Model3D();
    addBoxFaces(safe, 12.2f, 13.8f, 0.0f, 1.5f, 6.2f, 7.8f,
                0.22f, 0.25f, 0.24f);
    safe.outwardNormals = true;
}

// 保险箱展品 OBJ：居中、底部对齐原点、缩放到高 1.5；失败返回 false 由调用方回退占位方块。
static bool buildSafeObj(Model3D& safe) {
    safe = Model3D();
    ObjLoadReport rep;
    const char* candidates[] = {
        "assets/safe/safetybox.obj",
        "code/assets/safe/safetybox.obj",
        "../code/assets/safe/safetybox.obj"
    };
    const char* used = nullptr;
    for (const char* c : candidates) {
        safe = Model3D();
        if (loadObjFile(c, safe, rep, true)) { used = c; break; }  // 保留 OBJ 自带 vn
    }
    if (!used) {
        std::printf("[OBJ] 保险箱加载失败：%s\n", rep.error.c_str());
        return false;
    }
    float mn[3], mx[3];
    computeModelBounds(safe, mn, mx);
    float height = mx[1] - mn[1];
    if (height < 1e-6f) {
        std::printf("[OBJ] 保险箱高度为 0\n");
        return false;
    }
    float scale = SAFE_HEIGHT / height;
    float cx = 0.5f * (mn[0] + mx[0]);
    float cz = 0.5f * (mn[2] + mx[2]);
    for (auto& p : safe.vertices) {
        p.x = (p.x - cx) * scale;
        p.y = (p.y - mn[1]) * scale;
        p.z = (p.z - cz) * scale;
    }
    // OBJ 自带 UV 是旧图集里约 8%×5% 的小块，铺满 1024 新纹理会放大约 6 倍发糊；
    // 保险箱是近盒子体，直接按世界坐标做盒式投影，用满整张 CorrugatedSteel Color。
    assignBoxUVs(safe, 1.7f, false, 1.0f);
    // 保险箱主体保留旧 Kd（E 光追仍记录 0.30/0.34/0.33），光栅时由
    // SceneObject.textureGain 提亮到材质所需的亮度；把手/旋钮单独涂黑。
    for (auto& f : safe.faces) {
        f.color[0] = 0.30f;
        f.color[1] = 0.34f;
        f.color[2] = 0.33f;
    }
    // 按位置合并连通块：loadObjFile(..., true) 按 vn 拆过顶点，不能只看顶点索引。
    const int svCount = (int)safe.vertices.size();
    std::vector<int> parent((size_t)svCount);
    for (int i = 0; i < svCount; ++i) parent[(size_t)i] = i;
    auto rootOf = [&](int x) {
        int r = x;
        while (parent[(size_t)r] != r) r = parent[(size_t)r];
        while (parent[(size_t)x] != r) {
            int nx = parent[(size_t)x];
            parent[(size_t)x] = r;
            x = nx;
        }
        return r;
    };
    auto join = [&](int a, int b) {
        a = rootOf(a); b = rootOf(b);
        if (a != b) parent[(size_t)b] = a;
    };
    for (int i = 0; i < svCount; ++i) {
        for (int j = i + 1; j < svCount; ++j) {
            const my_homogeneous_point& a = safe.vertices[(size_t)i];
            const my_homogeneous_point& b = safe.vertices[(size_t)j];
            if (std::fabs(a.x - b.x) < 1e-5f &&
                std::fabs(a.y - b.y) < 1e-5f &&
                std::fabs(a.z - b.z) < 1e-5f) join(i, j);
        }
    }
    for (size_t fi = 0; fi < safe.faces.size(); ++fi) {
        const Face& f = safe.faces[fi];
        for (size_t j = 1; j < f.vIndices.size(); ++j) join(f.vIndices[0], f.vIndices[(size_t)j]);
    }
    struct SafeComp { int nf = 0; float miny = 1e9f; };
    std::vector<int> rootToComp((size_t)svCount, -1);
    std::vector<SafeComp> comps;
    std::vector<int> faceComp(safe.faces.size(), -1);
    for (size_t fi = 0; fi < safe.faces.size(); ++fi) {
        int root = rootOf(safe.faces[fi].vIndices[0]);
        if (rootToComp[(size_t)root] < 0) {
            rootToComp[(size_t)root] = (int)comps.size();
            comps.push_back(SafeComp());
        }
        int ci = rootToComp[(size_t)root];
        faceComp[fi] = ci;
        ++comps[(size_t)ci].nf;
        for (size_t j = 0; j < safe.faces[fi].vIndices.size(); ++j) {
            float y = safe.vertices[(size_t)safe.faces[fi].vIndices[j]].y;
            if (y < comps[(size_t)ci].miny) comps[(size_t)ci].miny = y;
        }
    }
    int blackFaces = 0, blackComps = 0;
    for (size_t fi = 0; fi < safe.faces.size(); ++fi) {
        SafeComp& c = comps[(size_t)faceComp[fi]];
        // 正常离地的两个小连通块就是正面把手/旋钮；箱体和大脚被 miny 排除。
        if (c.miny > 0.4f * SAFE_HEIGHT && c.nf < 100) {
            // 除以 textureGain 后，光栅有效色仍约为 (0.035,0.040,0.045)。
            safe.faces[fi].color[0] = 0.0113f;
            safe.faces[fi].color[1] = 0.0145f;
            safe.faces[fi].color[2] = 0.0160f;
            ++blackFaces;
        }
    }
    for (size_t ci = 0; ci < comps.size(); ++ci) {
        if (comps[ci].miny > 0.4f * SAFE_HEIGHT && comps[ci].nf < 100) ++blackComps;
    }
    std::printf("[OBJ] 保险箱把手/旋钮黑色：%d 面 / %d 个连通块\n", blackFaces, blackComps);
    safe.outwardNormals = true;
    std::printf("[OBJ] %s: %d 顶点, %d 面, 高 %.3f -> %.3f",
                used, (int)safe.vertices.size(), (int)safe.faces.size(),
                height, SAFE_HEIGHT);
    if (rep.verticesAfterNormalSplit > 0) {
        std::printf("（按 vn 拆顶点: %d -> %d）", rep.vRead, rep.verticesAfterNormalSplit);
    }
    std::printf("\n");
    return true;
}

static void buildLamp(Model3D& lamp) {
    lamp = Model3D();
    // 草稿灯罩 + 吊杆；D 以后用 LAMP_POSITION 作为点光源位置。
    addBoxFaces(lamp, 4.75f, 5.25f, 2.78f, 3.02f, 2.75f, 3.25f,
                0.75f, 0.62f, 0.38f);
    addBoxFaces(lamp, 4.96f, 5.04f, 3.02f, 4.2f, 2.96f, 3.04f,
                0.18f, 0.16f, 0.12f);
    lamp.outwardNormals = true;
}

// 木牌网格以自身中心为原点，靠 SceneObject.model 放到 O2 或 O3。
static void buildPlaque(Model3D& plaque) {
    plaque = Model3D();
    addBoxFaces(plaque, -0.4f, 0.4f, -0.03f, 0.03f, -0.4f, 0.4f,
                0.95f, 0.87f, 0.75f);
    assignBoxUVs(plaque, 0.8f, false);
    plaque.outwardNormals = true;
}

static void buildDoor(Model3D& door) {
    door = Model3D();
    // 门板白模：右墙 z∈[4.2,5.8]，原高 2.2，提高到 3.0。
    const float DOOR_HEIGHT = 3.0f;
    addBoxFaces(door, 13.90f, 13.99f, 0.0f, DOOR_HEIGHT, 4.2f, 5.8f,
                0.82f, 0.78f, 0.72f);
    // 门宽 z=1.6m 时 v 跨度 = 1.6/(scale/2) 要 ≤ 1 → scale=3.2；
    // 否则门右半边 v 会 clamp 在 1，木纹被压扁。
    assignBoxUVs(door, 3.2f, true, 2.0f);   // 门板竖铺：u 沿 y；Planks039 2:1
    door.outwardNormals = true;
}

// 人物棋子展品：加载 Blender 导出的 OBJ，居中、底部对齐原点、缩放到桌面摆件高度。
// 失败时返回 false，场景继续显示其他占位物，不会整体崩掉。
static bool buildExhibitPiece(Model3D& piece) {
    piece = Model3D();
    ObjLoadReport rep;
    const char* candidates[] = {
        "assets/statue/statue.obj",
        "code/assets/statue/statue.obj",
        "../code/assets/statue/statue.obj"
    };
    const char* used = nullptr;
    for (const char* c : candidates) {
        piece = Model3D();
        if (loadObjFile(c, piece, rep)) { used = c; break; }
    }
    if (!used) {
        std::printf("[OBJ] 人物棋子加载失败：%s\n", rep.error.c_str());
        return false;
    }

    float mn[3], mx[3];
    computeModelBounds(piece, mn, mx);
    float height = mx[1] - mn[1];
    if (height < 1e-6f) {
        std::printf("[OBJ] 人物棋子高度为 0\n");
        return false;
    }
    float scale = PIECE_HEIGHT / height;
    float cx = 0.5f * (mn[0] + mx[0]);
    float cz = 0.5f * (mn[2] + mx[2]);
    for (auto& p : piece.vertices) {
        p.x = (p.x - cx) * scale;
        p.y = (p.y - mn[1]) * scale;   // 底座最低点对齐 y=0
        p.z = (p.z - cz) * scale;
    }
    for (auto& f : piece.faces) {
        f.color[0] = 0.66f;
        f.color[1] = 0.61f;
        f.color[2] = 0.53f;
    }
    piece.outwardNormals = true;
    std::printf("[OBJ] %s: %d 顶点, %d 面, 高 %.3f -> %.3f\n",
                used, (int)piece.vertices.size(), (int)piece.faces.size(),
                height, PIECE_HEIGHT);
    return true;
}

static bool loadTextureAt(const char* name, Texture& tex);

static SceneObject* findSceneObject(const std::string& id) {
    for (size_t i = 0; i < g_scene.size(); ++i) {
        if (g_scene[i].id == id) return &g_scene[i];
    }
    return nullptr;
}

// 同一块木牌的两个草稿位置：0 = O2（灯与 Q 之间），1 = O3（镜面反射线）。
static void setPlaquePose(int pose) {
    SceneObject* plaque = findSceneObject("plaque");
    if (!plaque) return;
    g_plaquePose = (pose == 1) ? 1 : 0;
    const Vec3& p = g_plaquePose ? O3_POSITION : O2_POSITION;
    plaque->model = matTranslate(p.x, p.y, p.z);
    markShadowMapDirty();   // 木牌是投影物体，位置改变后阴影图失效
}

static void initCabinScene() {
    buildRoomBox(g_roomMesh);
    if (!g_gridView) buildCeiling(g_ceilingMesh);
    buildFloor(g_floorMesh);
    buildGridGeometry(g_gridMesh);
    buildTable(g_tableMesh);
    buildParchment(g_parchmentMesh);
    buildCabinet(g_cabinetMesh);
    bool mirrorObjReady = buildMirrorModels(g_mirrorMesh, g_mirrorFrameMesh);
    if (!mirrorObjReady) buildMirror(g_mirrorMesh);  // 资产缺失时回退占位
    bool safeObjReady = buildSafeObj(g_safeMesh);
    if (!safeObjReady) buildSafe(g_safeMesh);  // 资产缺失时回退占位
    buildLamp(g_lampMesh);
    buildPlaque(g_plaqueMesh);
    buildDoor(g_doorMesh);
    g_scene.clear();

    bool hasFloorTex = loadTextureAt("wood/floor041_color.ppm", g_texFloorWood);
    bool hasTableTex = loadTextureAt("wood/wood029_color.ppm", g_texTableWood);
    bool hasPlanksTex = loadTextureAt("wood/planks039_color.ppm", g_texPlanks);
    bool hasWallTex = loadTextureAt("plaster/paintedplaster010_color.ppm", g_texWall);
    bool hasCeilingTex = loadTextureAt("plaster/paintedplaster015_color.ppm", g_texCeiling);
    bool hasSafeTex = loadTextureAt("metal/corrugatedsteel007b_color.ppm", g_texSafeSteel);

    SceneObject room;
    room.mesh = g_roomMesh;
    room.model = matIdentity();
    room.id = "room";
    room.texture = hasWallTex ? &g_texWall : nullptr;
    room.receiveShadow = true;
    room.castShadow = false;   // 房间只接收阴影，避免墙/顶大面积自遮挡
    room.shadeMode = 3;        // 墙：混合（Gouraud光照+逐像素纹理）
    g_scene.push_back(room);

    if (!g_gridView) {
        SceneObject ceiling;
        ceiling.mesh = g_ceilingMesh;
        ceiling.model = matIdentity();
        ceiling.id = "ceiling";
        ceiling.texture = hasCeilingTex ? &g_texCeiling : nullptr;
        ceiling.receiveShadow = true;
        ceiling.castShadow = false;
        ceiling.shadeMode = 3;     // 天花板：混合
        g_scene.push_back(ceiling);
    }

    SceneObject floor;
    floor.mesh = g_floorMesh;
    floor.model = matIdentity();
    floor.id = "floor";
    floor.texture = hasFloorTex ? &g_texFloorWood : nullptr;
    floor.reflector = true;   // 地面一次镜面反射（Lesson12 全局光照）
    floor.reflectivity = FLOOR_REFLECT_K;
    floor.useFresnel = false; // 地板保持固定低反射，避免掠射时像镜子
    floor.shadeMode = 3;       // 地板：混合（保留纹理/反射）
    floor.receiveShadow = true;
    floor.castShadow = false;
    g_scene.push_back(floor);

    SceneObject grid;
    grid.mesh = g_gridMesh;
    grid.model = matIdentity();
    grid.id = "grid";
    grid.receiveShadow = true;
    grid.castShadow = false;
    grid.visible = g_gridView || g_showGrid;
    grid.shadeMode = 2;
    g_scene.push_back(grid);

    SceneObject table;
    table.mesh = g_tableMesh;
    table.model = matIdentity();
    table.id = "table";
    table.texture = hasTableTex ? &g_texTableWood : nullptr;
    table.receiveShadow = true;
    table.castShadow = true;
    table.reflector = true;   // 只对朝上的水平桌面反射（face 法向判断）
    table.reflectivity = REFLECTION_K;
    table.useFresnel = true;  // 桌面用 Fresnel，但掠射上限 0.20
    table.shadeMode = 3;       // 桌面：混合（保留纹理/反射）
    g_scene.push_back(table);

    bool hasParchmentTex = loadTextureAt("parchment.ppm", g_texParchment);
    SceneObject parchment;
    parchment.mesh = g_parchmentMesh;
    parchment.model = matIdentity();
    parchment.id = "parchment";
    parchment.texture = hasParchmentTex ? &g_texParchment : nullptr;
    parchment.receiveShadow = true;
    parchment.castShadow = false;
    parchment.shadeMode = 2;  // Q 的逐像素阴影/实验需要准确
    g_scene.push_back(parchment);

    SceneObject cabinet;
    cabinet.mesh = g_cabinetMesh;
    cabinet.id = "cabinet";
    cabinet.texture = hasPlanksTex ? &g_texPlanks : nullptr;
    cabinet.receiveShadow = true;
    cabinet.castShadow = true;
    cabinet.shadeMode = 2;
    g_scene.push_back(cabinet);

    if (mirrorObjReady) {
        bool hasRustTex = loadTextureAt("mirror/rusty_metal_03_diff.ppm", g_texRust);
        SceneObject mirror;
        mirror.mesh = g_mirrorMesh;
        mirror.id = "mirror";
        mirror.mirror = true;
        mirror.model = matTranslate(MIRROR_POSITION.x, MIRROR_POSITION.y, MIRROR_POSITION.z);
        mirror.reflectivity = MIRROR_REFLECT_K;
        mirror.useFresnel = true;
        mirror.shadeMode = 2;  // 镜面反射需要逐像素
        mirror.receiveShadow = true;
        mirror.castShadow = false;
        g_scene.push_back(mirror);

        SceneObject mirrorFrame;
        mirrorFrame.mesh = g_mirrorFrameMesh;
        mirrorFrame.id = "mirror_frame";
        mirrorFrame.texture = hasRustTex ? &g_texRust : nullptr;
        mirrorFrame.model = mirror.model;
        mirrorFrame.receiveShadow = true;
        mirrorFrame.castShadow = true;
        mirrorFrame.shadeMode = 2;  // 锈金属细节：Phong
        g_scene.push_back(mirrorFrame);
    } else {
        SceneObject mirror;
        mirror.mesh = g_mirrorMesh;
        mirror.id = "mirror";
        mirror.mirror = true;
        mirror.reflectivity = MIRROR_REFLECT_K;
        mirror.useFresnel = true;
        mirror.shadeMode = 2;
        mirror.receiveShadow = true;
        mirror.castShadow = false;
        g_scene.push_back(mirror);
    }

    SceneObject safe;
    safe.mesh = g_safeMesh;
    safe.model = safeObjReady
        ? matMultiply(matTranslate(SAFE_POSITION.x, SAFE_POSITION.y, SAFE_POSITION.z),
                      matRotateY(SAFE_YAW))
        : matIdentity();
    safe.id = "safe";
    safe.receiveShadow = true;
    safe.castShadow = true;
    safe.shadeMode = 2;        // OBJ 硬表面：Phong
    safe.texture = (safeObjReady && hasSafeTex) ? &g_texSafeSteel : nullptr;
    safe.textureGain = {0.93f / 0.30f, 0.94f / 0.34f, 0.93f / 0.33f};
    g_scene.push_back(safe);

    SceneObject lamp;
    lamp.mesh = g_lampMesh;
    lamp.id = "lamp";
    lamp.receiveShadow = false;
    lamp.castShadow = false;   // 灯自身不投影
    lamp.shadeMode = 2;
    // 灯具自发光：不新增模型，仅让现有灯罩/吊杆不再因光源在内部而全黑。
    // 乘面颜色后灯罩呈暖铜色、吊杆呈暗褐色。
    lamp.emissive = {0.55f, 0.32f, 0.12f};
    g_scene.push_back(lamp);

    SceneObject plaque;
    plaque.mesh = g_plaqueMesh;
    plaque.id = "plaque";
    plaque.texture = hasTableTex ? &g_texTableWood : nullptr;
    plaque.receiveShadow = true;
    plaque.castShadow = true;
    plaque.shadeMode = 2;
    g_scene.push_back(plaque);

    SceneObject door;
    door.mesh = g_doorMesh;
    door.id = "door";
    door.texture = hasPlanksTex ? &g_texPlanks : nullptr;
    door.receiveShadow = true;
    door.castShadow = true;
    door.shadeMode = 2;
    g_scene.push_back(door);

    if (buildExhibitPiece(g_pieceMesh)) {
        SceneObject piece;
        piece.mesh = g_pieceMesh;
        piece.id = "exhibit_piece";
        piece.model = matTranslate(PIECE_POSITION.x, PIECE_POSITION.y, PIECE_POSITION.z);
        piece.receiveShadow = true;
        piece.castShadow = true;
        piece.shadeMode = 2;   // OBJ 曲面：Phong
        g_scene.push_back(piece);
    }

    setPlaquePose(0);  // 默认 O2

    // P2 离桌子南边约 0.8 单位，近裁面需要调小，否则桌子前缘会被切掉。
    g_nearZ = 0.1f;
    resetPlayerCamera();

    // 第一版阴森灯光基础：单盏暖色主灯 + 很低冷色环境光 + 硬阴影。
    // 不覆盖命令行 --noshadow / --notex / --lightmode，方便 headless 对照。
    // 地面一次镜面反射（Lesson12 简化全局光照）默认开启；J 或 --noreflect 可关。
    // E 的镜面实验仍走独立 CPU 光追。
    g_lightIl[0] = 1.0f;
    g_lightIl[1] = 0.80f;
    g_lightIl[2] = 0.55f;
    g_light2Il[0] = g_light2Il[1] = g_light2Il[2] = 0.0f;  // 第二盏灯关闭
    g_ambientIl[0] = 0.08f;
    g_ambientIl[1] = 0.11f;
    g_ambientIl[2] = 0.10f;
    g_lightProjD = -0.8f;            // 主灯 FOV 放广，覆盖桌面/羊皮纸
    markShadowMapDirty();            // 初始化后首次渲染必须生成阴影图

    // 草稿坐标打印，方便 C/D/E 写实验日志时对照。
    std::printf("[draft] Q=(%.2f,%.2f,%.2f) E=(%.2f,%.2f,%.2f) "
                "M=(%.2f,%.2f,%.2f) O2=(%.2f,%.2f,%.2f) O3=(%.2f,%.2f,%.2f) "
                "L=(%.2f,%.2f,%.2f)\n",
                Q_POSITION.x, Q_POSITION.y, Q_POSITION.z,
                E_POSITION.x, E_POSITION.y, E_POSITION.z,
                M_POSITION.x, M_POSITION.y, M_POSITION.z,
                O2_POSITION.x, O2_POSITION.y, O2_POSITION.z,
                O3_POSITION.x, O3_POSITION.y, O3_POSITION.z,
                LAMP_POSITION.x, LAMP_POSITION.y, LAMP_POSITION.z);
}

// 根据当前眼位和 yaw/pitch 构造视点矩阵；eye.y 由模式决定。
static Matrix4 buildPlayerView() {
    float cp = std::cos(g_player.pitch);
    Vec3 forward = {
        std::sin(g_player.yaw) * cp,
        std::sin(g_player.pitch),
        -std::cos(g_player.yaw) * cp
    };
    Vec3 target = {
        g_player.eye.x + forward.x * 2.0f,
        g_player.eye.y + forward.y * 2.0f,
        g_player.eye.z + forward.z * 2.0f
    };
    Vec3 up = {0.0f, 1.0f, 0.0f};
    return buildLookAt(g_player.eye, target, up);
}

static void resetPlayerCamera() {
    g_tween.active = false;
    g_player.eye = {2.5f * CELL_SIZE,
                    g_moveMode == MOVE_GRID ? GRID_EYE_HEIGHT : FREE_EYE_HEIGHT,
                    3.5f * CELL_SIZE};  // P2
    g_player.yaw = 0.0f;
    g_player.pitch = (g_moveMode == MOVE_GRID) ? 0.0f : -0.30f;
    for (int i = 0; i < 256; ++i) g_moveKeys[i] = false;
    for (int i = 0; i < 4; ++i) g_arrowKeys[i] = false;
    g_mouseTurnAccum = 0.0f;
}

// 地面可行走判定：半径 r 的圆不碰墙和桌子。
static bool canStand(float x, float z) {
    const float r = PLAYER_RADIUS;
    if (x < r || x > ROOM_W - r || z < r || z > ROOM_D - r) return false;

    // 桌子占 x∈[1,4]、z∈[1,3]，按相机半径向外扩一圈。
    if (x > 1.0f * CELL_SIZE - r && x < 4.0f * CELL_SIZE + r &&
        z > 1.0f * CELL_SIZE - r && z < 3.0f * CELL_SIZE + r) return false;
    // 草稿柜子和保险箱也先当实体障碍，避免自由模式穿模。
    if (x > 8.0f - r && x < 12.0f + r && z > 0.0f - r && z < 2.0f + r) return false;
    if (x > 12.2f - r && x < 13.8f + r && z > 6.2f - r && z < 7.8f + r) return false;
    return true;
}

// 每帧更新：WASD 平移，方向键转向；eye.y 永远固定。
static void updatePlayer(float dt) {
    const float moveSpeed = 2.7f;  // 人物尺度不变，移动速度也不跟着格子放大

    // 格点模式的视角只按 90° 档位平滑切换，由方向键触发；这里不连续转。
    if (g_moveMode == MOVE_GRID) {
        g_player.pitch = 0.0f;
        g_player.eye.y = GRID_EYE_HEIGHT;
        return;
    }

    // 自由模式：鼠标左键拖动负责转向/俯仰；左右键只做水平横移，不改变 yaw。
    float fwd = (g_moveKeys['w'] ? 1.0f : 0.0f) -
                (g_moveKeys['s'] ? 1.0f : 0.0f) +
                (g_arrowKeys[2] ? 1.0f : 0.0f) -
                (g_arrowKeys[3] ? 1.0f : 0.0f);
    float strafe = (g_moveKeys['d'] ? 1.0f : 0.0f) -
                   (g_moveKeys['a'] ? 1.0f : 0.0f) +
                   (g_arrowKeys[1] ? 1.0f : 0.0f) -
                   (g_arrowKeys[0] ? 1.0f : 0.0f);
    float dx = (std::sin(g_player.yaw) * fwd +
                std::cos(g_player.yaw) * strafe) * moveSpeed * dt;
    float dz = (-std::cos(g_player.yaw) * fwd +
                std::sin(g_player.yaw) * strafe) * moveSpeed * dt;

    float nx = g_player.eye.x + dx;
    float nz = g_player.eye.z + dz;
    if (canStand(nx, g_player.eye.z)) g_player.eye.x = nx;
    if (canStand(g_player.eye.x, nz)) g_player.eye.z = nz;
    g_player.eye.y = FREE_EYE_HEIGHT;
}

// 找离 (x,z) 最近的可行走格点中心。
static void nearestWalkableCell(float x, float z, float& tx, float& tz) {
    int cx = (int)std::floor(x / CELL_SIZE);
    int cz = (int)std::floor(z / CELL_SIZE);
    if (cx < 0) cx = 0;
    if (cx > 6) cx = 6;
    if (cz < 0) cz = 0;
    if (cz > 3) cz = 3;

    tx = (cx + 0.5f) * CELL_SIZE;
    tz = (cz + 0.5f) * CELL_SIZE;
    if (canStand(tx, tz)) return;

    float bestD = 1e30f;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 7; ++c) {
            float px = (c + 0.5f) * CELL_SIZE;
            float pz = (r + 0.5f) * CELL_SIZE;
            if (!canStand(px, pz)) continue;
            float dx = px - x;
            float dz = pz - z;
            float d = dx * dx + dz * dz;
            if (d < bestD) {
                bestD = d;
                tx = px;
                tz = pz;
            }
        }
    }
}

static void startCameraTween(const Vec3& toEye, float toYaw, float toPitch, float duration) {
    g_tween.active = true;
    g_tween.t = 0.0f;
    g_tween.duration = duration;
    g_tween.fromEye = g_player.eye;
    g_tween.toEye = toEye;
    g_tween.fromYaw = g_player.yaw;
    g_tween.toYaw = toYaw;
    g_tween.fromPitch = g_player.pitch;
    g_tween.toPitch = toPitch;
}

static void updateCameraTween(float dt) {
    if (!g_tween.active) return;
    g_tween.t += dt;
    float u = g_tween.duration > 0.0f ? g_tween.t / g_tween.duration : 1.0f;
    if (u > 1.0f) u = 1.0f;
    // 先慢后快再慢：smootherstep，起止速度都为 0。
    float s = u * u * u * (u * (u * 6.0f - 15.0f) + 10.0f);

    g_player.eye.x = g_tween.fromEye.x + (g_tween.toEye.x - g_tween.fromEye.x) * s;
    g_player.eye.y = g_tween.fromEye.y + (g_tween.toEye.y - g_tween.fromEye.y) * s;
    g_player.eye.z = g_tween.fromEye.z + (g_tween.toEye.z - g_tween.fromEye.z) * s;
    g_player.yaw = g_tween.fromYaw + (g_tween.toYaw - g_tween.fromYaw) * s;
    g_player.pitch = g_tween.fromPitch + (g_tween.toPitch - g_tween.fromPitch) * s;

    if (u >= 1.0f) {
        g_player.eye = g_tween.toEye;
        g_player.yaw = g_tween.toYaw;
        g_player.pitch = g_tween.toPitch;
        g_tween.active = false;
    }
}

static void nearestCardinal(float vx, float vz, int& dx, int& dz) {
    if (std::fabs(vx) >= std::fabs(vz)) {
        dx = vx >= 0.0f ? 1 : -1;
        dz = 0;
    } else {
        dx = 0;
        dz = vz >= 0.0f ? 1 : -1;
    }
}

// 格点模式：按一次移动一格；移动方向取当前朝向的最近四方向，但不硬切视角。
static void stepGrid(int dir) {
    if (g_moveMode != MOVE_GRID || g_tween.active) return;

    float fx = std::sin(g_player.yaw), fz = -std::cos(g_player.yaw);
    int sx = 0, sz = 0;
    nearestCardinal(fx * dir, fz * dir, sx, sz);

    int cx = (int)std::floor(g_player.eye.x / CELL_SIZE);
    int cz = (int)std::floor(g_player.eye.z / CELL_SIZE);
    int nx = cx + sx;
    int nz = cz + sz;
    if (nx < 0 || nx > 6 || nz < 0 || nz > 3) return;

    float tx = (nx + 0.5f) * CELL_SIZE;
    float tz = (nz + 0.5f) * CELL_SIZE;
    if (!canStand(tx, tz)) return;
    startCameraTween({tx, GRID_EYE_HEIGHT, tz}, g_player.yaw, 0.0f, STEP_TWEEN_TIME);
}

static float nearestQuadrantYaw(float yaw) {
    return std::round(yaw / HALF_PI) * HALF_PI;
}

// 格点模式：朝下一个 90° 方向平滑转动。
static void startGridTurn(int dir) {
    if (g_moveMode != MOVE_GRID || g_tween.active) return;
    startCameraTween(g_player.eye,
                     nearestQuadrantYaw(g_player.yaw) + dir * HALF_PI,
                     0.0f, TURN_TWEEN_TIME);
}

static void toggleMoveMode() {
    if (g_tween.active) return;
    if (g_moveMode == MOVE_FREE) {
        g_moveMode = MOVE_GRID;
        float tx = 0.0f, tz = 0.0f;
        nearestWalkableCell(g_player.eye.x, g_player.eye.z, tx, tz);
        startCameraTween({tx, GRID_EYE_HEIGHT, tz},
                         nearestQuadrantYaw(g_player.yaw), 0.0f, MODE_TWEEN_TIME);
    } else {
        g_moveMode = MOVE_FREE;
        startCameraTween({g_player.eye.x, FREE_EYE_HEIGHT, g_player.eye.z},
                         g_player.yaw, 0.0f, MODE_TWEEN_TIME);
    }
    for (int i = 0; i < 256; ++i) g_moveKeys[i] = false;
    for (int i = 0; i < 4; ++i) g_arrowKeys[i] = false;
    g_mouseTurnAccum = 0.0f;
    std::printf("[模式] %s\n", g_moveMode == MOVE_FREE ? "自由" : "格点");
}

// 草稿固定机位：1=P0, 2=P1, 3=P2, 4=P3。切到机位时回到自由模式。
static void goToAnchor(int idx) {
    if (g_tween.active || idx < 0 || idx > 3) return;
    g_moveMode = MOVE_FREE;
    g_mouseTurnAccum = 0.0f;
    for (int i = 0; i < 256; ++i) g_moveKeys[i] = false;
    for (int i = 0; i < 4; ++i) g_arrowKeys[i] = false;
    const CabinCamera& a = g_anchors[idx];
    startCameraTween(a.eye, a.yaw, a.pitch, MODE_TWEEN_TIME);
    std::printf("[机位] P%d\n", idx);
}

// 调试图：从房间上方看地板格子；只用于检查，不是最终机位。
static Matrix4 buildGridView() {
    Vec3 eye = {ROOM_W * 0.5f, ROOM_W * 1.2f, ROOM_D * 0.5f};
    Vec3 target = {ROOM_W * 0.5f, 0.0f, ROOM_D * 0.5f};
    Vec3 up = {0.0f, 0.0f, -1.0f};
    return buildLookAt(eye, target, up);
}

//---------------------------------------------------------------------------
// 自己建的场景物体：蓝色球 + 橙色三角
//---------------------------------------------------------------------------
//---------------------------------------------------------------------------
// 载入船模型：OBJ → 居中 → 缩放到场景 → 底部贴地
//---------------------------------------------------------------------------
static void loadBoat() {
    ObjLoadReport rep;
    const char* candidates[] = {
        "assets/lilboatnowater.obj",
        "lilboatnowater.obj",
        "Lesson12/lilboatnowater.obj",
        "../Lesson12/lilboatnowater.obj"
    };
    bool ok = false;
    std::string used;
    for (const char* c : candidates) {
        g_objMesh = Model3D();
        if (loadObjFile(c, g_objMesh, rep)) { ok = true; used = c; break; }
    }
    if (!ok) {
        std::printf("[OBJ] 船加载失败：%s\n", rep.error.c_str());
        g_objReady = false;
        return;
    }

    // 包围盒：先把 x/z 居中，再把最低点放到 y=-1，缩放到约 3.5 长
    float minX = 1e30f, maxX = -1e30f;
    float minY = 1e30f, maxY = -1e30f;
    float minZ = 1e30f, maxZ = -1e30f;
    for (const auto& p : g_objMesh.vertices) {
        if (p.x < minX) minX = p.x;
        if (p.x > maxX) maxX = p.x;
        if (p.y < minY) minY = p.y;
        if (p.y > maxY) maxY = p.y;
        if (p.z < minZ) minZ = p.z;
        if (p.z > maxZ) maxZ = p.z;
    }
    float cx = 0.5f * (minX + maxX);
    float cz = 0.5f * (minZ + maxZ);
    float scale = 0.85f;
    for (auto& p : g_objMesh.vertices) {
        p.x = (p.x - cx) * scale;
        p.y = (p.y - minY) * scale - 1.0f;
        p.z = (p.z - cz) * scale;
    }

    // 先统一一个材质色；MTL 颜色后续再加
    for (auto& f : g_objMesh.faces) {
        f.color[0] = 0.78f;
        f.color[1] = 0.62f;
        f.color[2] = 0.45f;
    }
    g_objMesh.outwardNormals = true;
    g_objReady = true;
    std::printf("[OBJ] %s: %d 顶点, %d 面, bbox %.2f x %.2f x %.2f\n",
                used.c_str(), (int)g_objMesh.vertices.size(),
                (int)g_objMesh.faces.size(),
                maxX - minX, maxY - minY, maxZ - minZ);
}

//---------------------------------------------------------------------------
// 纹理：两张图，地面棋盘格 + 环的橙蓝条纹
//---------------------------------------------------------------------------
static bool loadTextureAt(const char* name, Texture& tex) {
    const char* dirs[] = {"assets/", "", "Lesson11/", "../Lesson11/"};
    std::string err;
    for (const char* d : dirs) {
        std::string path = std::string(d) + name;
        if (loadPPM(path.c_str(), tex, err)) return true;
    }
    std::printf("[tex] %s 加载失败：%s\n", name, err.c_str());
    return false;
}

static void loadTextures() {
    bool a = loadTextureAt("tex_checker.ppm", g_texChecker);
    bool b = loadTextureAt("tex_blue.ppm", g_texTorus);
    std::printf("[tex] checker=%dx%d blue=%dx%d\n",
                g_texChecker.w, g_texChecker.h, g_texTorus.w, g_texTorus.h);
    if (!a && !b) g_textureOn = false;
}

//---------------------------------------------------------------------------
// 投影 + 填充/画边
//---------------------------------------------------------------------------
static void drawProjectedPolygon(const my_homogeneous_point* poly, int n,
                                 const float color[3]) {
    if (n < 3 || n > MAX_POLY_VERTS) return;

    my_homogeneous_point proj[MAX_POLY_VERTS];
    for (int i = 0; i < n; ++i) {
        proj[i] = projectPoint(poly[i], usePerspective, PROJ_D, ORTHO_HALF, ORTHO_HALF);
    }

    // 显示前 sRGB 编码；光照/纹理都在线性空间
    int r = toSRGB8(color[0]);
    int g = toSRGB8(color[1]);
    int b = toSRGB8(color[2]);

    if (fillMode) {
        ScreenVert sv[MAX_POLY_VERTS];
        for (int i = 0; i < n; ++i) {
            sv[i].x = proj[i].x * SCREEN_SCALE;
            sv[i].y = proj[i].y * SCREEN_SCALE;
            sv[i].depth = proj[i].z;
        }
        fillPolygonET(sv, n, r, g, b);
    } else {
        for (int i = 0; i < n; ++i) {
            int j = (i + 1) % n;
            drawLine2D((int)std::lround(proj[i].x * SCREEN_SCALE),
                       (int)std::lround(proj[i].y * SCREEN_SCALE), proj[i].z,
                       (int)std::lround(proj[j].x * SCREEN_SCALE),
                       (int)std::lround(proj[j].y * SCREEN_SCALE), proj[j].z,
                       r, g, b);
        }
    }
}

//---------------------------------------------------------------------------
// 光源位置 / shadow map
//---------------------------------------------------------------------------
// 光源绕世界原点公转；yaw/pitch/radius 与 buildOrbitView 用同一套公式。
static Vec3 lightWorldPos() {
    Vec3 p;
    p.x = g_lightRadius * std::sin(g_lightYaw) * std::cos(g_lightPitch);
    p.y = g_lightRadius * std::sin(g_lightPitch);
    p.z = g_lightRadius * std::cos(g_lightYaw) * std::cos(g_lightPitch);
    return p;
}

static Vec3 light2WorldPos() {
    Vec3 p;
    p.x = g_light2Radius * std::sin(g_light2Yaw) * std::cos(g_light2Pitch);
    p.y = g_light2Radius * std::sin(g_light2Pitch);
    p.z = g_light2Radius * std::cos(g_light2Yaw) * std::cos(g_light2Pitch);
    return p;
}

// 相机片元 P_view → 光源空间 → 和 shadow map 的最近深度比较。
// D_frag > D_map + bias 说明从光源看，P 前面还有东西挡着。
static bool shadowMapTest(const Vec3& Pview, const std::vector<float>& shadowMap,
                          const Matrix4& camToLight) {
    if (shadowMap.empty()) return false;

    my_homogeneous_point pv(Pview.x, Pview.y, Pview.z, 1);
    my_homogeneous_point pl = applyMatrix4(camToLight, pv);
    if (pl.z >= -0.05f) return false;          // 在光源后面

    my_homogeneous_point pr = projectPoint(pl, true, g_lightProjD, 1.0f, 1.0f);
    if (pr.x < -1.0f || pr.x > 1.0f || pr.y < -1.0f || pr.y > 1.0f) return false;

    int sx = (int)((pr.x * 0.5f + 0.5f) * (SHADOW_SIZE - 1));
    int sy = (int)((pr.y * 0.5f + 0.5f) * (SHADOW_SIZE - 1));
    if (sx < 0) sx = 0; if (sx >= SHADOW_SIZE) sx = SHADOW_SIZE - 1;
    if (sy < 0) sy = 0; if (sy >= SHADOW_SIZE) sy = SHADOW_SIZE - 1;

    float dFrag = -pl.z;
    float dMap = shadowMap[(size_t)sy * SHADOW_SIZE + sx];
    return dFrag > dMap + SHADOW_BIAS;
}

// 光源 pass：只写深度，不写颜色。
// 每个三角形投影到光源屏幕，用重心坐标逐像素插值 D；
// 不剔除背面，因为作业要求“两侧均可挡光”。
static void rasterizeShadowMesh(const Model3D& mesh, const Matrix4& M,
                                 const Matrix4& lightView, std::vector<float>& shadowMap) {
    if (mesh.vertices.empty() || mesh.faces.empty()) return;

    std::vector<my_homogeneous_point> world = applyModelTransform(mesh.vertices, M);
    std::vector<my_homogeneous_point> lview = applyViewTransform(world, lightView);
    std::vector<my_homogeneous_point> proj(lview.size());
    for (size_t i = 0; i < lview.size(); ++i) {
        proj[i] = projectPoint(lview[i], true, g_lightProjD, 1.0f, 1.0f);
    }

    for (const Face& f : mesh.faces) {
        int n = (int)f.vIndices.size();
        if (n < 3) continue;
        for (int j = 1; j + 1 < n; ++j) {
            int i0 = f.vIndices[0];
            int i1 = f.vIndices[(size_t)j];
            int i2 = f.vIndices[(size_t)j + 1];
            if (lview[i0].z >= -0.05f || lview[i1].z >= -0.05f ||
                lview[i2].z >= -0.05f) continue;   // 光源近平面后面，跳过

            float x0 = (proj[i0].x * 0.5f + 0.5f) * (SHADOW_SIZE - 1);
            float y0 = (proj[i0].y * 0.5f + 0.5f) * (SHADOW_SIZE - 1);
            float x1 = (proj[i1].x * 0.5f + 0.5f) * (SHADOW_SIZE - 1);
            float y1 = (proj[i1].y * 0.5f + 0.5f) * (SHADOW_SIZE - 1);
            float x2 = (proj[i2].x * 0.5f + 0.5f) * (SHADOW_SIZE - 1);
            float y2 = (proj[i2].y * 0.5f + 0.5f) * (SHADOW_SIZE - 1);

            float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
            if (std::fabs(area) < 1e-6f) continue;
            if (area < 0.0f) { std::swap(x1, x2); std::swap(y1, y2);
                               std::swap(i1, i2); area = -area; }

            int ix0 = (int)std::floor(std::min(std::min(x0, x1), x2));
            int ix1 = (int)std::ceil (std::max(std::max(x0, x1), x2));
            int iy0 = (int)std::floor(std::min(std::min(y0, y1), y2));
            int iy1 = (int)std::ceil (std::max(std::max(y0, y1), y2));
            if (ix0 < 0) ix0 = 0; if (ix1 >= SHADOW_SIZE) ix1 = SHADOW_SIZE - 1;
            if (iy0 < 0) iy0 = 0; if (iy1 >= SHADOW_SIZE) iy1 = SHADOW_SIZE - 1;

            float d0 = -lview[i0].z, d1 = -lview[i1].z, d2 = -lview[i2].z;
            float q0 = proj[i0].z, q1 = proj[i1].z, q2 = proj[i2].z;

            for (int y = iy0; y <= iy1; ++y) {
                for (int x = ix0; x <= ix1; ++x) {
                    float px = x + 0.5f, py = y + 0.5f;
                    float w0 = ((x1 - px) * (y2 - py) - (y1 - py) * (x2 - px)) / area;
                    float w1 = ((x2 - px) * (y0 - py) - (y2 - py) * (x0 - px)) / area;
                    float w2 = 1.0f - w0 - w1;
                    if (w0 < -RASTER_EDGE_EPS || w1 < -RASTER_EDGE_EPS ||
                        w2 < -RASTER_EDGE_EPS) continue;

                    float q = w0 * q0 + w1 * q1 + w2 * q2;
                    if (q <= 1e-12f) continue;
                    float d = (w0 * d0 * q0 + w1 * d1 * q1 + w2 * d2 * q2) / q;
                    size_t idx = (size_t)y * SHADOW_SIZE + x;
                    if (d < shadowMap[idx]) shadowMap[idx] = d;
                }
            }
        }
    }
}

static void buildShadowMap(const Model3D& mesh, const Matrix4& M,
                           const Matrix4& lightView, std::vector<float>& shadowMap) {
    shadowMap.assign((size_t)SHADOW_SIZE * SHADOW_SIZE, 1e30f);
    rasterizeShadowMesh(mesh, M, lightView, shadowMap);
}

// cabin 模式：一张主灯 shadow map 累积整个 g_scene 中 castShadow 的物体。
static void buildSceneShadowMap(const std::vector<SceneObject>& scene,
                                const Matrix4& lightView,
                                std::vector<float>& shadowMap) {
    shadowMap.assign((size_t)SHADOW_SIZE * SHADOW_SIZE, 1e30f);
    for (const auto& obj : scene) {
        if (!obj.visible || !obj.castShadow) continue;
        rasterizeShadowMesh(obj.mesh, obj.model, lightView, shadowMap);
    }
}

//---------------------------------------------------------------------------
// 全局光照：完整船三角形列表 + 一次镜面反射
//---------------------------------------------------------------------------
// 把单个对象展开成视图空间反射三角形；保留贴图指针、角点 UV 和自发光，
// 这样地面反射里的木纹/灰泥/灯罩不会退化成纯色。
static void appendReflectionMesh(const Model3D& mesh, const Matrix4& M, const Matrix4& V,
                                 const Texture* tex, const Vec3& emissive) {
    if (mesh.vertices.empty()) return;
    if (mesh.normals.size() != mesh.vertices.size()) return;

    std::vector<my_homogeneous_point> world = applyModelTransform(mesh.vertices, M);
    std::vector<my_homogeneous_point> view = applyViewTransform(world, V);
    std::vector<my_homogeneous_point> viewN(mesh.vertices.size(),
                                            my_homogeneous_point(0, 0, 1, 0));
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        Vec3 nm = {mesh.normals[i].x, mesh.normals[i].y, mesh.normals[i].z};
        Vec3 nv = normalToView(nm, M, V);
        viewN[i] = my_homogeneous_point(nv.x, nv.y, nv.z, 0);
    }

    for (const Face& f : mesh.faces) {
        int n = (int)f.vIndices.size();
        if (n < 3) continue;
        for (int j = 1; j + 1 < n; ++j) {
            int i0 = f.vIndices[0];
            int i1 = f.vIndices[(size_t)j];
            int i2 = f.vIndices[(size_t)j + 1];
            SceneTri t;
            t.a = {view[(size_t)i0].x, view[(size_t)i0].y, view[(size_t)i0].z};
            t.b = {view[(size_t)i1].x, view[(size_t)i1].y, view[(size_t)i1].z};
            t.c = {view[(size_t)i2].x, view[(size_t)i2].y, view[(size_t)i2].z};
            t.na = {viewN[(size_t)i0].x, viewN[(size_t)i0].y, viewN[(size_t)i0].z};
            t.nb = {viewN[(size_t)i1].x, viewN[(size_t)i1].y, viewN[(size_t)i1].z};
            t.nc = {viewN[(size_t)i2].x, viewN[(size_t)i2].y, viewN[(size_t)i2].z};
            t.kd[0] = f.color[0];
            t.kd[1] = f.color[1];
            t.kd[2] = f.color[2];
            t.tex = tex;
            t.emissive = emissive;
            auto cornerUV = [&](int corner, int vi) {
                int ti = (corner < (int)f.vtIndices.size()) ? f.vtIndices[(size_t)corner] : -1;
                if (ti >= 0 && ti < (int)mesh.uvs.size()) return mesh.uvs[(size_t)ti];
                if (vi >= 0 && vi < (int)mesh.uvs.size()) return mesh.uvs[(size_t)vi];
                return my_homogeneous_point(0, 0, 0, 0);
            };
            t.uva = cornerUV(0, i0);
            t.uvb = cornerUV(j, i1);
            t.uvc = cornerUV(j + 1, i2);
            g_sceneTris.push_back(t);
        }
    }
}

static void buildReflectionBVH();

// legacy 船场景：单个 mesh 的反射三角形
static void buildReflectionTris(const Model3D& mesh, const Matrix4& M, const Matrix4& V) {
    g_sceneTris.clear();
    g_reflBVH.clear();
    appendReflectionMesh(mesh, M, V, nullptr, Vec3{0.0f, 0.0f, 0.0f});
}

// cabin 场景：给 floor 的一次反射准备整场景三角形（视图空间，随相机每帧重建）
static void buildCabinReflectionTris(const Matrix4& V) {
    g_sceneTris.clear();
    for (const auto& obj : g_scene) {
        if (!obj.visible) continue;
        if (obj.id == "floor" || obj.id == "grid") continue;  // 不反射地板自身/格线
        appendReflectionMesh(obj.mesh, obj.model, V, obj.texture, obj.emissive);
    }
    buildReflectionBVH();
}

// Möller–Trumbore：返回最近 t、重心 u/v（三角形内 u,v>=0，u+v<=1）
static bool rayTriangle(const Vec3& o, const Vec3& d,
                        const Vec3& a, const Vec3& b, const Vec3& c,
                        float& t, float& u, float& v) {
    Vec3 e1 = vecSub(b, a);
    Vec3 e2 = vecSub(c, a);
    Vec3 h = vecCross(d, e2);
    float det = e1.x * h.x + e1.y * h.y + e1.z * h.z;
    if (std::fabs(det) < 1e-8f) return false;
    float inv = 1.0f / det;
    Vec3 s = vecSub(o, a);
    u = inv * (s.x * h.x + s.y * h.y + s.z * h.z);
    if (u < 0.0f || u > 1.0f) return false;
    Vec3 q = vecCross(s, e1);
    v = inv * (d.x * q.x + d.y * q.y + d.z * q.z);
    if (v < 0.0f || u + v > 1.0f) return false;
    t = inv * (e2.x * q.x + e2.y * q.y + e2.z * q.z);
    return t > 1e-3f;
}

// 反射求交加速：包围盒层次结构（BVH，中位切分）。
// 地板的每个反射像素都要找最近命中；1886 个三角形逐个暴力测约 0.57s/帧，
// 这里给视图空间反射三角形建简单 AABB 树。
static void reflectionTriBounds(int ti, Vec3& mn, Vec3& mx) {
    const SceneTri& t = g_sceneTris[(size_t)ti];
    mn.x = std::min(std::min(t.a.x, t.b.x), t.c.x);
    mn.y = std::min(std::min(t.a.y, t.b.y), t.c.y);
    mn.z = std::min(std::min(t.a.z, t.b.z), t.c.z);
    mx.x = std::max(std::max(t.a.x, t.b.x), t.c.x);
    mx.y = std::max(std::max(t.a.y, t.b.y), t.c.y);
    mx.z = std::max(std::max(t.a.z, t.b.z), t.c.z);
    mx.x = std::max(mx.x, mn.x); mx.y = std::max(mx.y, mn.y); mx.z = std::max(mx.z, mn.z);
}

static int buildReflectionBVHNode(int begin, int end) {
    int nodeIndex = (int)g_reflBVH.size();
    ReflectionBVHNode node;
    node.mn = {1e30f, 1e30f, 1e30f};
    node.mx = {-1e30f, -1e30f, -1e30f};
    Vec3 cmn = {1e30f, 1e30f, 1e30f};
    Vec3 cmx = {-1e30f, -1e30f, -1e30f};
    for (int i = begin; i < end; ++i) {
        int ti = g_reflOrder[(size_t)i];
        const SceneTri& t = g_sceneTris[(size_t)ti];
        Vec3 tmn, tmx;
        reflectionTriBounds(ti, tmn, tmx);
        node.mn.x = std::min(node.mn.x, tmn.x); node.mn.y = std::min(node.mn.y, tmn.y); node.mn.z = std::min(node.mn.z, tmn.z);
        node.mx.x = std::max(node.mx.x, tmx.x); node.mx.y = std::max(node.mx.y, tmx.y); node.mx.z = std::max(node.mx.z, tmx.z);
        Vec3 c = {(t.a.x + t.b.x + t.c.x) / 3.0f,
                  (t.a.y + t.b.y + t.c.y) / 3.0f,
                  (t.a.z + t.b.z + t.c.z) / 3.0f};
        cmn.x = std::min(cmn.x, c.x); cmn.y = std::min(cmn.y, c.y); cmn.z = std::min(cmn.z, c.z);
        cmx.x = std::max(cmx.x, c.x); cmx.y = std::max(cmx.y, c.y); cmx.z = std::max(cmx.z, c.z);
    }
    g_reflBVH.push_back(node);
    int n = end - begin;
    if (n <= 4) {
        g_reflBVH[(size_t)nodeIndex].start = begin;
        g_reflBVH[(size_t)nodeIndex].count = n;
        return nodeIndex;
    }
    float ex = cmx.x - cmn.x, ey = cmx.y - cmn.y, ez = cmx.z - cmn.z;
    int axis = 0;
    if (ey > ex && ey >= ez) axis = 1;
    else if (ez > ex) axis = 2;
    auto centroidAxis = [&](int ti) {
        const SceneTri& t = g_sceneTris[(size_t)ti];
        if (axis == 0) return (t.a.x + t.b.x + t.c.x) / 3.0f;
        if (axis == 1) return (t.a.y + t.b.y + t.c.y) / 3.0f;
        return (t.a.z + t.b.z + t.c.z) / 3.0f;
    };
    int mid = (begin + end) / 2;
    std::sort(g_reflOrder.begin() + begin, g_reflOrder.begin() + end,
              [&](int a, int b) { return centroidAxis(a) < centroidAxis(b); });
    int left = buildReflectionBVHNode(begin, mid);
    int right = buildReflectionBVHNode(mid, end);
    g_reflBVH[(size_t)nodeIndex].left = left;
    g_reflBVH[(size_t)nodeIndex].right = right;
    return nodeIndex;
}

static void buildReflectionBVH() {
    g_reflBVH.clear();
    g_reflOrder.clear();
    int n = (int)g_sceneTris.size();
    if (n <= 0) return;
    g_reflOrder.resize((size_t)n);
    for (int i = 0; i < n; ++i) g_reflOrder[(size_t)i] = i;
    g_reflBVH.reserve((size_t)n);
    buildReflectionBVHNode(0, n);
}

static bool rayBoxHit(const Vec3& o, const Vec3& d,
                      const Vec3& mn, const Vec3& mx, float maxT) {
    float oo[3] = {o.x, o.y, o.z};
    float dd[3] = {d.x, d.y, d.z};
    float lo[3] = {mn.x, mn.y, mn.z};
    float hi[3] = {mx.x, mx.y, mx.z};
    float tmin = 0.0f, tmax = maxT;
    for (int a = 0; a < 3; ++a) {
        if (std::fabs(dd[a]) < 1e-12f) {
            if (oo[a] < lo[a] || oo[a] > hi[a]) return false;
            continue;
        }
        float inv = 1.0f / dd[a];
        float t0 = (lo[a] - oo[a]) * inv;
        float t1 = (hi[a] - oo[a]) * inv;
        if (t0 > t1) std::swap(t0, t1);
        if (t0 > tmin) tmin = t0;
        if (t1 < tmax) tmax = t1;
        if (tmin > tmax) return false;
    }
    return true;
}

static int raycastReflectionBVH(const Vec3& o, const Vec3& d,
                                float& bestT, float& bu, float& bv) {
    if (g_reflBVH.empty()) return -1;
    int stack[64];
    int sp = 0;
    stack[sp++] = 0;
    int best = -1;
    bestT = 1e30f;
    bu = 0.0f; bv = 0.0f;
    while (sp > 0) {
        int ni = stack[--sp];
        const ReflectionBVHNode& node = g_reflBVH[(size_t)ni];
        if (!rayBoxHit(o, d, node.mn, node.mx, bestT)) continue;
        if (node.count > 0) {
            for (int i = node.start; i < node.start + node.count; ++i) {
                int ti = g_reflOrder[(size_t)i];
                const SceneTri& tr = g_sceneTris[(size_t)ti];
                float t, u, v;
                if (rayTriangle(o, d, tr.a, tr.b, tr.c, t, u, v) && t < bestT) {
                    bestT = t; best = ti; bu = u; bv = v;
                }
            }
        } else {
            if (sp + 2 < 64) {
                stack[sp++] = node.right;
                stack[sp++] = node.left;
            }
        }
    }
    return best;
}


// 反射命中点的局部着色：两盏灯直接光，不再递归反射
static void shadeHit(const Vec3& P, const Vec3& N, const float kd[3], float c[3]) {
    float ca[3];
    shadeAmbient(g_ambientIl, MAT_KA, ca);
    for (int q = 0; q < 3; ++q) c[q] = ca[q];

    Vec3 Vv = vecNormalize({-P.x, -P.y, -P.z});
    Vec3 lps[2] = {g_lightPosView, g_light2PosView};
    const float* ils[2] = {g_lightIl, g_light2Il};
    for (int i = 0; i < 2; ++i) {
        float att = lightAttenuation(P, lps[i]);
        float ila[3] = {ils[i][0] * att, ils[i][1] * att, ils[i][2] * att};
        Vec3 L = vecNormalize(vecSub(lps[i], P));
        float cd[3], cs[3];
        shadeDiffuse(N, L, ila, kd, cd);
        shadeSpecular(N, L, Vv, ila, MAT_KS, MAT_SHININESS, cs);
        for (int q = 0; q < 3; ++q) c[q] += cd[q] + cs[q];
    }
}

// 从地面 P 沿反射方向 R 找最近船三角形，返回命中点颜色
static bool reflectionColor(const Vec3& P, const Vec3& N, float out[3]) {
    if (g_sceneTris.empty()) return false;
    Vec3 I = vecNormalize(P);                    // 眼睛在原点，I = 眼睛→P
    float dn = I.x * N.x + I.y * N.y + I.z * N.z;
    Vec3 R = vecNormalize({I.x - 2.0f * dn * N.x,
                           I.y - 2.0f * dn * N.y,
                           I.z - 2.0f * dn * N.z});
    Vec3 o = {P.x + 0.01f * R.x, P.y + 0.01f * R.y, P.z + 0.01f * R.z};

    float bestT = 1e30f;
    int best = -1;
    float bu = 0.0f, bv = 0.0f;
    if (!g_reflBVH.empty()) {
        best = raycastReflectionBVH(o, R, bestT, bu, bv);
    } else {
        for (int i = 0; i < (int)g_sceneTris.size(); ++i) {
            const SceneTri& tr = g_sceneTris[(size_t)i];
            float t, u, v;
            if (rayTriangle(o, R, tr.a, tr.b, tr.c, t, u, v) && t < bestT) {
                bestT = t; best = i; bu = u; bv = v;
            }
        }
    }
    if (best < 0) return false;

    const SceneTri& tr = g_sceneTris[(size_t)best];
    Vec3 H = {o.x + bestT * R.x, o.y + bestT * R.y, o.z + bestT * R.z};
    float w = 1.0f - bu - bv;
    Vec3 Nh = {w * tr.na.x + bu * tr.nb.x + bv * tr.nc.x,
               w * tr.na.y + bu * tr.nb.y + bv * tr.nc.y,
               w * tr.na.z + bu * tr.nb.z + bv * tr.nc.z};
    Nh = vecNormalize(Nh);
    float kd[3] = {tr.kd[0], tr.kd[1], tr.kd[2]};
    if (g_textureOn && tr.tex && tr.tex->valid()) {
        float u = w * tr.uva.x + bu * tr.uvb.x + bv * tr.uvc.x;
        float v = w * tr.uva.y + bu * tr.uvb.y + bv * tr.uvc.y;
        float tc[3] = {1.0f, 1.0f, 1.0f};
        if (g_bilinear) sampleBilinear(*tr.tex, u, v, tc);
        else sampleNearest(*tr.tex, u, v, tc);
        kd[0] *= tc[0]; kd[1] *= tc[1]; kd[2] *= tc[2];
    }
    shadeHit(H, Nh, kd, out);
    for (int q = 0; q < 3; ++q) {
        float emq = (q == 0) ? tr.emissive.x : (q == 1 ? tr.emissive.y : tr.emissive.z);
        out[q] += emq * kd[q];
    }
    return true;
}

//---------------------------------------------------------------------------
// E 实验三：世界空间 CPU 光追（主射线 + 一次镜面反射，旧镜 M）
//---------------------------------------------------------------------------
// 世界空间三角形：顶点已乘对象 model，法向为世界空间面法向。
struct RayTriW {
    Vec3 a, b, c;
    Vec3 n;
    const SceneObject* obj;
    float kd[3];
};

// 把 g_scene 里所有可见对象展开成世界空间三角形列表（可按 id 排除指定对象）。
static std::vector<RayTriW> buildRayWorldTris(const std::string& excludeId) {
    std::vector<RayTriW> tris;
    for (const auto& obj : g_scene) {
        if (!obj.visible) continue;
        if (!excludeId.empty() && obj.id == excludeId) continue;
        if (obj.mesh.vertices.empty() || obj.mesh.faces.empty()) continue;

        std::vector<my_homogeneous_point> world =
            applyModelTransform(obj.mesh.vertices, obj.model);

        for (const Face& f : obj.mesh.faces) {
            int n = (int)f.vIndices.size();
            if (n < 3) continue;
            for (int j = 1; j + 1 < n; ++j) {
                int i0 = f.vIndices[0];
                int i1 = f.vIndices[(size_t)j];
                int i2 = f.vIndices[(size_t)j + 1];
                Vec3 a = {world[(size_t)i0].x, world[(size_t)i0].y, world[(size_t)i0].z};
                Vec3 b = {world[(size_t)i1].x, world[(size_t)i1].y, world[(size_t)i1].z};
                Vec3 c = {world[(size_t)i2].x, world[(size_t)i2].y, world[(size_t)i2].z};
                Vec3 n = vecNormalize(vecCross(vecSub(b, a), vecSub(c, a)));
                RayTriW t;
                t.a = a; t.b = b; t.c = c; t.n = n;
                t.obj = &obj;
                t.kd[0] = f.color[0]; t.kd[1] = f.color[1]; t.kd[2] = f.color[2];
                tris.push_back(t);
            }
        }
    }
    return tris;
}

// 世界空间 Möller–Trumbore；命中返回 t、重心 u/v。
static bool rayTriW(const Vec3& o, const Vec3& d, const RayTriW& tr,
                    float& t, float& u, float& v) {
    Vec3 e1 = vecSub(tr.b, tr.a);
    Vec3 e2 = vecSub(tr.c, tr.a);
    Vec3 h = vecCross(d, e2);
    float det = vecDot(e1, h);
    if (std::fabs(det) < 1e-8f) return false;
    float inv = 1.0f / det;
    Vec3 s = vecSub(o, tr.a);
    u = inv * vecDot(s, h);
    if (u < 0.0f || u > 1.0f) return false;
    Vec3 q = vecCross(s, e1);
    v = inv * vecDot(d, q);
    if (v < 0.0f || u + v > 1.0f) return false;
    t = inv * vecDot(e2, q);
    return t > RAY_EPS && t < RAY_T_MAX;
}

struct RayHit {
    bool hit = false;
    float t = 0.0f;
    Vec3 P = {0, 0, 0};
    Vec3 N = {0, 0, 0};
    const SceneObject* obj = nullptr;
    float kd[3] = {0, 0, 0};
};

// 在三角形列表里找最近命中；excludeId 为空则不排除。
static RayHit raycastWorld(const Vec3& o, const Vec3& d,
                           const std::string& excludeId) {
    RayHit best;
    float bestT = RAY_T_MAX;
    std::vector<RayTriW> tris = buildRayWorldTris(excludeId);
    for (const RayTriW& tr : tris) {
        float t, u, v;
        if (rayTriW(o, d, tr, t, u, v) && t < bestT) {
            bestT = t;
            best.hit = true;
            best.t = t;
            best.P = {o.x + t * d.x, o.y + t * d.y, o.z + t * d.z};
            best.N = tr.n;
            best.obj = tr.obj;
            best.kd[0] = tr.kd[0]; best.kd[1] = tr.kd[1]; best.kd[2] = tr.kd[2];
        }
    }
    return best;
}

// 世界空间一次直接光着色（环境 + 两盏灯漫反射/高光），与 shadeHit 口径一致，
// 只是把光源位置换成世界空间的 g_lightWorld / g_light2World。
// eye 必须是世界空间眼位：视点向量 V = normalize(eye - P)，不能像视点空间那样用 -P。
static void shadeHitWorld(const Vec3& P, const Vec3& N, const float kd[3],
                          const Vec3& eye, float c[3]) {
    float ca[3];
    shadeAmbient(g_ambientIl, MAT_KA, ca);
    for (int q = 0; q < 3; ++q) c[q] = ca[q];

    Vec3 Vv = vecNormalize(vecSub(eye, P));
    Vec3 lps[2] = {g_lightWorld, g_light2World};
    const float* ils[2] = {g_lightIl, g_light2Il};
    for (int i = 0; i < 2; ++i) {
        float att = lightAttenuation(P, lps[i]);
        float ila[3] = {ils[i][0] * att, ils[i][1] * att, ils[i][2] * att};
        Vec3 L = vecNormalize(vecSub(lps[i], P));
        float cd[3], cs[3];
        shadeDiffuse(N, L, ila, kd, cd);
        shadeSpecular(N, L, Vv, ila, MAT_KS, MAT_SHININESS, cs);
        for (int q = 0; q < 3; ++q) c[q] += cd[q] + cs[q];
    }
}

static const char* rayId(const RayHit& h) {
    return h.hit ? h.obj->id.c_str() : "(none)";
}

// 打印一次反射命中结果：主射线方向 D、镜面法向 Nm、反射方向 R、
// 命中对象 id / t / 命中点 P / 着色 RGB（0–1 与 0–255 两套）。
static void reportReflection(const char* tag, const Vec3& eye, const Vec3& M, const Vec3& Nm,
                             const Vec3& D, const Vec3& R, const RayHit& rh) {
    std::printf("\n[E 实验三 | %s]\n", tag);
    std::printf("  镜面点 M = (%.3f, %.3f, %.3f)\n", M.x, M.y, M.z);
    std::printf("  镜面法向 Nm = (%.3f, %.3f, %.3f)\n", Nm.x, Nm.y, Nm.z);
    std::printf("  入射主射线 D = (%.3f, %.3f, %.3f)\n", D.x, D.y, D.z);
    std::printf("  反射方向 R = D - 2(D·Nm)Nm = (%.3f, %.3f, %.3f)\n", R.x, R.y, R.z);
    if (!rh.hit) {
        std::printf("  反射未命中任何对象 (t = -)\n");
        return;
    }
    float rgb[3] = {0, 0, 0};
    shadeHitWorld(rh.P, rh.N, rh.kd, eye, rgb);
    std::printf("  反射命中: id = %s, t = %.3f\n", rayId(rh), rh.t);
    std::printf("  命中点 P = (%.3f, %.3f, %.3f)\n", rh.P.x, rh.P.y, rh.P.z);
    std::printf("  Kd = (%.3f, %.3f, %.3f)\n", rh.kd[0], rh.kd[1], rh.kd[2]);
    std::printf("  着色 RGB(0-1) = (%.4f, %.4f, %.4f)\n", rgb[0], rgb[1], rgb[2]);
    std::printf("  着色 RGB(0-255) = (%d, %d, %d)\n",
                toSRGB8(rgb[0]), toSRGB8(rgb[1]), toSRGB8(rgb[2]));
}

// 主流程：
// 1) 从 P3 机位眼位出发做主射线，先确认命中旧镜 mirror（记录 M 点与镜法向）；
// 2) 在 M 点按 R = D - 2(D·Nm)Nm 算一次反射；
// 3) 分别在“O3 在位”和“移开 O3”两种情况下追踪反射射线，
//    对比命中 id/t/RGB；反射方向 R 由 D、Nm 决定，与 O3 是否在位无关，因此两次 R 相同。
static void runRaytraceExperiment3() {
    // 主射线起点：P3 机位眼位；方向取 P3 相机朝向。
    const CabinCamera& cam = g_anchors[3];    Vec3 eye = cam.eye;
    float cp = std::cos(cam.pitch);
    Vec3 D = vecNormalize({
        std::sin(cam.yaw) * cp,
        std::sin(cam.pitch),
        -std::cos(cam.yaw) * cp
    });

    std::printf("\n========== E 实验三：CPU 主射线 + 一次镜面反射 ==========");
    std::printf("\n[主射线] 眼位 E = (%.3f, %.3f, %.3f)  方向 D = (%.3f, %.3f, %.3f)\n",
                eye.x, eye.y, eye.z, D.x, D.y, D.z);

    // 第一步：主射线命中旧镜（不排除对象，取最近命中；镜面在最前）。
    RayHit mirrorHit = raycastWorld(eye, D, "");
    if (!mirrorHit.hit) {
        std::printf("[E 实验三] 主射线未命中旧镜，无法在 M 点做反射；请检查 P3 机位朝向。\n");
        return;
    }
    std::printf("[主射线] 命中旧镜: id = %s, t = %.3f, M = (%.3f, %.3f, %.3f)\n",
                rayId(mirrorHit), mirrorHit.t, mirrorHit.P.x, mirrorHit.P.y, mirrorHit.P.z);

    // 镜面法向：与入射方向取反侧（保证 Nm 朝向入射来向）。
    Vec3 Nm = mirrorHit.N;
    if (vecDot(Nm, vecSub(eye, mirrorHit.P)) < 0.0f) {
        Nm = {-Nm.x, -Nm.y, -Nm.z};
    }
    Nm = vecNormalize(Nm);

    // 反射方向 R = D - 2(D·N)N（D 为单位入射方向，N 为单位镜面法向）。
    float dn = vecDot(D, Nm);
    Vec3 R = vecNormalize({
        D.x - 2.0f * dn * Nm.x,
        D.y - 2.0f * dn * Nm.y,
        D.z - 2.0f * dn * Nm.z
    });

    // 反射射线起点从镜面沿 R 偏移一个 EPS，避免自相交。
    Vec3 oRefl = {
        mirrorHit.P.x + RAY_EPS * R.x,
        mirrorHit.P.y + RAY_EPS * R.y,
        mirrorHit.P.z + RAY_EPS * R.z
    };

    // 情况 A：O3 在位。实验要求木牌固定在 O3，不能依赖用户当前是否按过 5：
    // 若当前在 O2，则临时把木牌摆到 O3 做对照，算完立即恢复，保证日志口径可复现。
    int savedPose = g_plaquePose;
    if (savedPose != 1) setPlaquePose(1);
    RayHit reflOn = raycastWorld(oRefl, R, "");
    if (savedPose != 1) setPlaquePose(savedPose);
    if (savedPose != 1) {
        std::printf("[E 实验三] 当前木牌在 O2；对照时临时摆到 O3，已恢复为 O2。\n");
    }
    reportReflection("O3 在位（临时摆到 O3）", eye, mirrorHit.P, Nm, D, R, reflOn);

    // 情况 B：移开木牌 plaque（从反射追踪里排除 plaque）。
    RayHit reflOff = raycastWorld(oRefl, R, "plaque");
    reportReflection("移开 O3（排除 plaque）", eye, mirrorHit.P, Nm, D, R, reflOff);

    // 结论对照：两次 R 相同；挡住反射线时命中 plaque，移开后应落到后方保险箱 safe。
    std::printf("\n[对照] 反射方向 R 两次一致（由 D、Nm 决定，与遮挡物无关）；\n");
    std::printf("[对照] O3 在位反射命中 = %s；移开 O3 后反射命中 = %s。\n",
                rayId(reflOn), rayId(reflOff));
    std::printf("==========================================================\n\n");
}

//---------------------------------------------------------------------------
// 面渲染：M/V → 剔除 → 裁剪（位置+法向）→ 投影 → 顶点光照 → 平涂
//---------------------------------------------------------------------------
static void renderMeshObject(const Model3D& mesh, const Matrix4& M, const Matrix4& V,
                             const std::vector<Plane>& frustum, bool receiveShadow,
                             const Texture* tex, bool mirror,
                             const Vec3* emissive = nullptr, bool reflector = false,
                             float reflectivity = 0.0f, bool useFresnel = false,
                             int shadeModeOverride = -1,
                             Vec3 textureGain = Vec3{1.0f, 1.0f, 1.0f}) {
    if (mesh.vertices.empty() || mesh.faces.empty()) return;
    int shadeMode = (g_shadeMode == 2 && shadeModeOverride >= 0)
                        ? shadeModeOverride : g_shadeMode;
    Vec3 em = emissive ? *emissive : Vec3{0.0f, 0.0f, 0.0f};

    std::vector<my_homogeneous_point> world = applyModelTransform(mesh.vertices, M);
    std::vector<my_homogeneous_point> view = applyViewTransform(world, V);

    std::vector<my_homogeneous_point> viewN(mesh.vertices.size(),
                                            my_homogeneous_point(0, 0, 1, 0));
    if (mesh.normals.size() == mesh.vertices.size()) {
        for (size_t i = 0; i < mesh.vertices.size(); ++i) {
            Vec3 nm = {mesh.normals[i].x, mesh.normals[i].y, mesh.normals[i].z};
            Vec3 nv = normalToView(nm, M, V);
            viewN[i] = my_homogeneous_point(nv.x, nv.y, nv.z, 0);
        }
    }

    const int NC = (int)frustum.size();
    const int vertCount = (int)view.size();
    std::vector<float> vd((size_t)vertCount * (size_t)NC);
    for (int i = 0; i < vertCount; ++i) {
        for (int c = 0; c < NC; ++c) {
            vd[(size_t)i * (size_t)NC + (size_t)c] =
                planeDistance(frustum[(size_t)c], view[(size_t)i]);
        }
    }

    my_homogeneous_point facePts[MAX_POLY_VERTS];
    VertexPN facePN[MAX_POLY_VERTS];
    VertexPN pnA[MAX_POLY_VERTS];
    VertexPN pnB[MAX_POLY_VERTS];
    my_homogeneous_point drawPtsArr[MAX_POLY_VERTS];
    my_homogeneous_point drawNormals[MAX_POLY_VERTS];
    my_homogeneous_point drawUVs[MAX_POLY_VERTS];

    int faceCount = (int)mesh.faces.size();
    g_lastStats.facesTotal += faceCount;

    for (int k = 0; k < faceCount; ++k) {
        const Face& face = mesh.faces[(size_t)k];
        int n = (int)face.vIndices.size();
        if (n < 3 || n > MAX_POLY_VERTS) continue;

        if (cullBackfaceOn &&
            isBackface(view, face, usePerspective, mesh.outwardNormals)) {
            ++g_lastStats.facesCulled;
            continue;
        }

        bool allInside = true;
        bool anyOutside = false;
        Plane localPlanes[6];
        int localCount = 0;

        for (int c = 0; c < NC; ++c) {
            float dmin = 1e30f, dmax = -1e30f;
            for (int j = 0; j < n; ++j) {
                float d = vd[(size_t)face.vIndices[(size_t)j] * (size_t)NC + (size_t)c];
                if (d < dmin) dmin = d;
                if (d > dmax) dmax = d;
            }
            if (dmax < 0.0f) { anyOutside = true; break; }
            if (dmin < 0.0f) {
                allInside = false;
                if (localCount < 6) localPlanes[localCount++] = frustum[(size_t)c];
            }
        }

        if (anyOutside) {
            ++g_lastStats.facesOutside;
            continue;
        }

        for (int j = 0; j < n; ++j) {
            int idx = face.vIndices[(size_t)j];
            facePts[j] = view[(size_t)idx];
            facePN[j].p = facePts[j];
            facePN[j].n = viewN[(size_t)idx];

            my_homogeneous_point uv = {0, 0, 0, 0};
            int ti = (j < (int)face.vtIndices.size()) ? face.vtIndices[(size_t)j] : -1;
            if (ti >= 0 && ti < (int)mesh.uvs.size()) {
                uv = mesh.uvs[(size_t)ti];
            } else if (idx < (int)mesh.uvs.size()) {
                uv = mesh.uvs[(size_t)idx];
            }
            facePN[j].uv = uv;
        }

        const my_homogeneous_point* drawPts = facePts;
        int drawN = n;

        if (!allInside) {
            int m = 0;
            const VertexPN* clipped = clipAgainstPlanesFastPN(
                facePN, n, localPlanes, localCount, pnA, pnB,
                MAX_POLY_VERTS, m);
            if (!clipped || m < 3) {
                ++g_lastStats.facesOutside;
                continue;
            }
            for (int j = 0; j < m; ++j) {
                drawPtsArr[j] = clipped[j].p;
                drawNormals[j] = clipped[j].n;
                drawUVs[j] = clipped[j].uv;
            }
            drawPts = drawPtsArr;
            drawN = m;
            ++g_lastStats.facesPartial;
        }

        // 面法向：Flat 用它算一次光；Gouraud 不用它
        Vec3 faceN = {0.0f, 0.0f, 1.0f};
        {
            Vec3 p0 = {facePts[0].x, facePts[0].y, facePts[0].z};
            Vec3 p1 = {facePts[1].x, facePts[1].y, facePts[1].z};
            Vec3 p2 = {facePts[2].x, facePts[2].y, facePts[2].z};
            faceN = vecNormalize(vecCross(vecSub(p1, p0), vecSub(p2, p0)));

            // 面法向的绕序可能和顶点法向相反；Flat 和 Gouraud/Phong
            // 必须用同一个朝向，否则同一块面颜色会对不上。
            Vec3 avgN = {0.0f, 0.0f, 0.0f};
            for (int j = 0; j < n; ++j) {
                int idx = face.vIndices[(size_t)j];
                avgN.x += viewN[(size_t)idx].x;
                avgN.y += viewN[(size_t)idx].y;
                avgN.z += viewN[(size_t)idx].z;
            }
            if (faceN.x * avgN.x + faceN.y * avgN.y + faceN.z * avgN.z < 0.0f) {
                faceN.x = -faceN.x; faceN.y = -faceN.y; faceN.z = -faceN.z;
            }
            // 单三角形薄片没有“面内变化”，用顶点法向平均作为 Flat 的法向，
            // 这样 Flat 和 Gouraud/Phong 对同一块纸片给出一致的颜色。
            if (n == 3) faceN = vecNormalize(avgN);
        }

        // Flat 的代表点：原面顶点平均；裁剪出的子三角形仍用同一个颜色
        Vec3 faceCenter = {0.0f, 0.0f, 0.0f};
        for (int j = 0; j < n; ++j) {
            faceCenter.x += facePts[j].x;
            faceCenter.y += facePts[j].y;
            faceCenter.z += facePts[j].z;
        }
        faceCenter.x /= (float)n;
        faceCenter.y /= (float)n;
        faceCenter.z /= (float)n;

        // Flat 的纹理采样点：面中心 UV。整面只采一次，才符合“一面一色”。
        my_homogeneous_point faceCenterUV = {0.0f, 0.0f, 0.0f, 0.0f};
        for (int j = 0; j < n; ++j) {
            faceCenterUV.x += facePN[j].uv.x;
            faceCenterUV.y += facePN[j].uv.y;
        }
        faceCenterUV.x /= (float)n;
        faceCenterUV.y /= (float)n;

        // 反射只作用于朝上的水平面（地板/桌面）：用世界空间面法向判断，
        // 不受视角俯仰影响。
        bool faceReflects = false;
        if (g_cabinMode && (reflector || mirror)) {
            if (mirror) {
                faceReflects = true;   // 镜面玻璃：任意朝向都反射
            } else {
                const my_homogeneous_point& w0 = world[(size_t)face.vIndices[0]];
                const my_homogeneous_point& w1 = world[(size_t)face.vIndices[1]];
                const my_homogeneous_point& w2 = world[(size_t)face.vIndices[2]];
                float e1x = w1.x - w0.x, e1y = w1.y - w0.y, e1z = w1.z - w0.z;
                float e2x = w2.x - w0.x, e2y = w2.y - w0.y, e2z = w2.z - w0.z;
                float fnx = e1y * e2z - e1z * e2y;
                float fny = e1z * e2x - e1x * e2z;
                float fnz = e1x * e2y - e1y * e2x;
                float flen = std::sqrt(fnx * fnx + fny * fny + fnz * fnz);
                if (flen > 1e-8f && fny > 0.7f * flen) faceReflects = true;
            }
        }

        // 光栅着色用的 kd：贴图对象需要提亮时走 textureGain；
        // face.color 保持原值，E 的世界空间光追 Kd 不变。
        float faceKd[3] = {face.color[0] * textureGain.x,
                           face.color[1] * textureGain.y,
                           face.color[2] * textureGain.z};

        // 一次反射混色：Phong 片元和混合着色片元共用。
        auto applyReflectionBlend = [&](const Vec3& P, const Vec3& N, float c[3], bool allowCache) {
            if (!g_reflectionOn || !(g_cabinMode ? faceReflects : mirror)) return;
            Vec3 VvR = vecNormalize({-P.x, -P.y, -P.z});
            float rc[3] = {0.0f, 0.0f, 0.0f};
            bool got = false;
            bool cacheHandled = false;
            if (g_cabinMode && allowCache && !g_reflectionCache.empty()) {
                int sx = g_phongPixelX + WIN_W / 2;
                int sy = g_phongPixelY + WIN_H / 2;
                if (sx >= 0 && sx < WIN_W && sy >= 0 && sy < WIN_H) {
                    int bx = sx / REFLECTION_BLOCK;
                    int by = sy / REFLECTION_BLOCK;
                    if (bx < g_reflectionCacheW && by < g_reflectionCacheH) {
                        size_t ci = ((size_t)by * (size_t)g_reflectionCacheW + (size_t)bx) * 3;
                        cacheHandled = true;
                        float flag = g_reflectionCache[ci];
                        if (flag >= -1.5f) {
                            if (flag >= 0.0f) {
                                rc[0] = g_reflectionCache[ci + 0];
                                rc[1] = g_reflectionCache[ci + 1];
                                rc[2] = g_reflectionCache[ci + 2];
                                got = true;
                            }
                        } else {
                            if (reflectionColor(P, N, rc)) {
                                g_reflectionCache[ci + 0] = rc[0];
                                g_reflectionCache[ci + 1] = rc[1];
                                g_reflectionCache[ci + 2] = rc[2];
                                got = true;
                            } else {
                                g_reflectionCache[ci] = -1.0f;
                            }
                        }
                    }
                }
            }
            if (!cacheHandled) got = reflectionColor(P, N, rc);
            if (!got) return;
            float reflK = REFLECTION_K;
            if (g_cabinMode && useFresnel) {
                // Schlick Fresnel：正视低反射，掠射角反射增强；
                // 木桌掠射上限 0.20，避免桌面边缘像玻璃/镜子。
                float cosV = N.x * VvR.x + N.y * VvR.y + N.z * VvR.z;
                if (cosV < 0.0f) cosV = 0.0f;
                if (cosV > 1.0f) cosV = 1.0f;
                float t = 1.0f - cosV;
                float f0 = reflectivity;
                float fmax = mirror ? 1.0f : 0.20f;
                reflK = f0 + (fmax - f0) * t * t * t * t * t;
            } else if (g_cabinMode) {
                reflK = reflectivity;
            }
            for (int q = 0; q < 3; ++q) {
                c[q] = c[q] * (1.0f - reflK) + rc[q] * reflK;
            }
        };

        // 统一的“某点光照”：Flat 用面中心+面法向，Gouraud 用各顶点。
        // 抽成一个 lambda，保证三种着色用的是同一套 Phong 公式，只是求值点不同。
        // uv 只在“纹理开”时使用：Kd' = Kd ⊙ T，且只乘漫反射，不乘环境光/高光。
        auto shadePoint = [&](const Vec3& P, const Vec3& N,
                              const my_homogeneous_point& uv, float c[3],
                              bool useTexture = true, bool useShadow = true,
                              bool useReflection = true) {
            Vec3 Vv = vecNormalize({-P.x, -P.y, -P.z});
            bool shadowed0 = useShadow && receiveShadow && g_shadowOn &&
                             shadowMapTest(P, g_shadowMap, g_cameraToLight);
            bool shadowed1 = useShadow && receiveShadow && g_shadowOn &&
                             shadowMapTest(P, g_shadowMap2, g_light2CameraToLight);

            float kd[3] = {faceKd[0], faceKd[1], faceKd[2]};
            if (useTexture && g_textureOn && tex && tex->valid()) {
                float t[3] = {1.0f, 1.0f, 1.0f};
                if (g_bilinear) sampleBilinear(*tex, uv.x, uv.y, t);
                else             sampleNearest(*tex, uv.x, uv.y, t);
                kd[0] = faceKd[0] * t[0];
                kd[1] = faceKd[1] * t[1];
                kd[2] = faceKd[2] * t[2];
            }
            auto addEmission = [&]() {
                c[0] += em.x * kd[0];
                c[1] += em.y * kd[1];
                c[2] += em.z * kd[2];
            };

            if (!g_lightingOn) {
                c[0] = kd[0]; c[1] = kd[1]; c[2] = kd[2];
                addEmission();
                return;
            }
            if (g_lightMode == 4) {
                c[0] = c[1] = c[2] = 0.0f;
                return;
            }

            float ca[3];
            shadeAmbient(g_ambientIl, MAT_KA, ca);
            if (g_lightMode == 1) {
                c[0] = ca[0]; c[1] = ca[1]; c[2] = ca[2];
                addEmission();
                return;
            }
            c[0] = (g_lightMode == 0) ? ca[0] : 0.0f;
            c[1] = (g_lightMode == 0) ? ca[1] : 0.0f;
            c[2] = (g_lightMode == 0) ? ca[2] : 0.0f;

            // 两盏点光源求和；light0 查 shadow map，light1 暂时只算直接光
            auto addLight = [&](const Vec3& lp, const float il[3], bool shadowed) {
                if (shadowed) return;
                float att = lightAttenuation(P, lp);
                float ila[3] = {il[0] * att, il[1] * att, il[2] * att};
                Vec3 L = vecNormalize(vecSub(lp, P));
                float cd[3], cs[3];
                shadeDiffuse(N, L, ila, kd, cd);
                shadeSpecular(N, L, Vv, ila, MAT_KS, MAT_SHININESS, cs);
                for (int q = 0; q < 3; ++q) {
                    if (g_lightMode == 0) c[q] += cd[q] + cs[q];
                    else if (g_lightMode == 2) c[q] += cd[q];
                    else if (g_lightMode == 3) c[q] += cs[q];
                }
            };
            addLight(g_lightPosView, g_lightIl, shadowed0);
            addLight(g_light2PosView, g_light2Il, shadowed1);

            if (useReflection) applyReflectionBlend(P, N, c, shadeMode == 2);
            addEmission();
        };

        if (shadeMode == 0) {
            // Flat：整个面只算一次光，所有子三角形同色。
            // 颜色用“面法向 + 面中心”，不是把顶点颜色平均；否则就变成 Gouraud 了。
            float flatColor[3];
            shadePoint(faceCenter, faceN, faceCenterUV, flatColor);
            drawProjectedPolygon(drawPts, drawN, flatColor);
        } else if (shadeMode == 3 && g_lightingOn && g_lightMode == 0) {
            // 混合着色：顶点算 Gouraud 光照（不含纹理/反射），片元再逐像素
            // 插值 UV 采样纹理、查 shadow map、算反射；保留材质细节但省掉
            // 逐像素的整套 Phong 光照公式。
            float vLit[MAX_POLY_VERTS][3];
            float vAmb[MAX_POLY_VERTS][3];
            my_homogeneous_point vUVhy[MAX_POLY_VERTS];
            float caHy[3];
            shadeAmbient(g_ambientIl, MAT_KA, caHy);
            for (int j = 0; j < drawN; ++j) {
                Vec3 P = {drawPts[j].x, drawPts[j].y, drawPts[j].z};
                Vec3 N;
                if (allInside) {
                    int idx = face.vIndices[(size_t)j];
                    N = {viewN[(size_t)idx].x, viewN[(size_t)idx].y,
                         viewN[(size_t)idx].z};
                    vUVhy[j] = facePN[j].uv;
                } else {
                    N = {drawNormals[j].x, drawNormals[j].y, drawNormals[j].z};
                    vUVhy[j] = drawUVs[j];
                }
                Vec3 Nn = vecNormalize(N);
                shadePoint(P, Nn, vUVhy[j], vLit[j], false, false, false);
                float emc[3] = {em.x, em.y, em.z};
                for (int q = 0; q < 3; ++q) {
                    vAmb[j][q] = caHy[q] + emc[q] * faceKd[q];
                }
            }

            my_homogeneous_point proj[MAX_POLY_VERTS];
            ScreenVertPN sv[MAX_POLY_VERTS];
            for (int j = 0; j < drawN; ++j) {
                proj[j] = projectPoint(drawPts[j], usePerspective, PROJ_D,
                                       ORTHO_HALF, ORTHO_HALF);
                sv[j].x = proj[j].x * SCREEN_SCALE;
                sv[j].y = proj[j].y * SCREEN_SCALE;
                sv[j].q = proj[j].z;
                sv[j].p = drawPts[j];
                if (allInside) {
                    int idx = face.vIndices[(size_t)j];
                    sv[j].n = viewN[(size_t)idx];
                    sv[j].uv = facePN[j].uv;
                } else {
                    sv[j].n = drawNormals[j];
                    sv[j].uv = drawUVs[j];
                }
                for (int q = 0; q < 3; ++q) {
                    sv[j].lit[q] = vLit[j][q];
                    sv[j].amb[q] = vAmb[j][q];
                }
            }

            auto hybridShade = [&](const my_homogeneous_point& P,
                                   const my_homogeneous_point& N,
                                   const my_homogeneous_point& uv,
                                   const float lit[3], const float amb[3],
                                   float c[3]) {
                Vec3 Pv = {P.x, P.y, P.z};
                Vec3 Nv = vecNormalize({N.x, N.y, N.z});
                bool shadowed = g_shadowOn && receiveShadow &&
                                shadowMapTest(Pv, g_shadowMap, g_cameraToLight);
                float tc[3] = {1.0f, 1.0f, 1.0f};
                if (g_textureOn && tex && tex->valid()) {
                    if (g_bilinear) sampleBilinear(*tex, uv.x, uv.y, tc);
                    else sampleNearest(*tex, uv.x, uv.y, tc);
                }
                for (int q = 0; q < 3; ++q) {
                    if (shadowed) c[q] = amb[q];
                    else c[q] = amb[q] + (lit[q] - amb[q]) * tc[q];
                }
                applyReflectionBlend(Pv, Nv, c, true);
            };

            for (int j = 1; j + 1 < drawN; ++j) {
                fillTriangleHybrid(sv[0], sv[j], sv[j + 1], hybridShade);
            }
        } else if (shadeMode == 1) {
            // Gouraud：先在裁剪后的每个顶点算颜色，再在三角形内部插值。
            // 未裁剪用原顶点法向；裁剪过用 VertexPN 插值出的法向（同一个 t）。
            float vColor[MAX_POLY_VERTS][3];
            my_homogeneous_point vUV[MAX_POLY_VERTS];
            for (int j = 0; j < drawN; ++j) {
                Vec3 P = {drawPts[j].x, drawPts[j].y, drawPts[j].z};
                Vec3 N;
                if (allInside) {
                    int idx = face.vIndices[(size_t)j];
                    N = {viewN[(size_t)idx].x, viewN[(size_t)idx].y,
                         viewN[(size_t)idx].z};
                    vUV[j] = facePN[j].uv;
                } else {
                    N = {drawNormals[j].x, drawNormals[j].y, drawNormals[j].z};
                    vUV[j] = drawUVs[j];
                }
                shadePoint(P, vecNormalize(N), vUV[j], vColor[j]);
            }

            // 投影后按扇形拆三角形；fillTriangleGouraud 内部做 q 和颜色透视修正
            my_homogeneous_point proj[MAX_POLY_VERTS];
            for (int j = 0; j < drawN; ++j) {
                proj[j] = projectPoint(drawPts[j], usePerspective, PROJ_D,
                                       ORTHO_HALF, ORTHO_HALF);
            }
            for (int j = 1; j + 1 < drawN; ++j) {
                ScreenVertC a = {proj[0].x * SCREEN_SCALE,
                                 proj[0].y * SCREEN_SCALE, proj[0].z,
                                 vColor[0][0], vColor[0][1], vColor[0][2]};
                ScreenVertC b = {proj[j].x * SCREEN_SCALE,
                                 proj[j].y * SCREEN_SCALE, proj[j].z,
                                 vColor[j][0], vColor[j][1], vColor[j][2]};
                ScreenVertC c = {proj[j + 1].x * SCREEN_SCALE,
                                 proj[j + 1].y * SCREEN_SCALE, proj[j + 1].z,
                                 vColor[j + 1][0], vColor[j + 1][1],
                                 vColor[j + 1][2]};
                fillTriangleGouraud(a, b, c);
            }
        } else {
            // Phong：顶点只准备 P/N/UV；片元插值后单位化 N、逐像素算光照。
            // 和 Gouraud 的差别：这里没有“顶点颜色”，颜色是每个片元现算的。
            my_homogeneous_point proj[MAX_POLY_VERTS];
            ScreenVertPN sv[MAX_POLY_VERTS];
            for (int j = 0; j < drawN; ++j) {
                proj[j] = projectPoint(drawPts[j], usePerspective, PROJ_D,
                                       ORTHO_HALF, ORTHO_HALF);
                sv[j].x = proj[j].x * SCREEN_SCALE;
                sv[j].y = proj[j].y * SCREEN_SCALE;
                sv[j].q = proj[j].z;
                sv[j].p = drawPts[j];
                if (allInside) {
                    int idx = face.vIndices[(size_t)j];
                    sv[j].n = viewN[(size_t)idx];
                    sv[j].uv = facePN[j].uv;
                } else {
                    sv[j].n = drawNormals[j];
                    sv[j].uv = drawUVs[j];
                }
            }

            // 片元回调：P/N/UV 已是透视插值结果；N 必须在这里单位化再光照。
            // 阴影在 shadePoint 里查 shadow map（1024×1024），不再逐像素打测试线。
            // 每帧先 buildShadowMap，这里只做一次深度比较 + bias。
            auto phongShade = [&](const my_homogeneous_point& P,
                                  const my_homogeneous_point& N,
                                  const my_homogeneous_point& uv, float c[3]) {
                Vec3 Pv = {P.x, P.y, P.z};
                Vec3 Nv = vecNormalize({N.x, N.y, N.z});
                shadePoint(Pv, Nv, uv, c);
            };

            for (int j = 1; j + 1 < drawN; ++j) {
                fillTrianglePhong(sv[0], sv[j], sv[j + 1], phongShade);
            }
        }

        ++g_lastStats.facesDrawn;
    }
}

//---------------------------------------------------------------------------
// 一帧
//---------------------------------------------------------------------------
static void renderScene() {
    using Clock = std::chrono::high_resolution_clock;
    Clock::time_point t0 = Clock::now();

    for (int y = 0; y < WIN_H; ++y) {
        for (int x = 0; x < WIN_W; ++x) {
            depthBuffer[y][x] = DEPTH_CLEAR;
            colorBuffer[y][x][0] = 235;
            colorBuffer[y][x][1] = 235;
            colorBuffer[y][x][2] = 235;
        }
    }

    g_lastStats = FrameStats();

    Matrix4 M = buildModelMatrix();
    Matrix4 V = g_cabinMode
        ? (g_gridView ? buildGridView() : buildPlayerView())
        : buildOrbitView(camYaw, camPitch, camRadius, camTarget);

    // 光源在世界空间；legacy 场景仍用公转灯，cabin 场景用固定在吊灯处的主灯。
    if (g_cabinMode) {
        g_lightWorld = LAMP_POSITION;
        g_light2World = {0.0f, 0.0f, 0.0f};
    } else {
        g_lightWorld = lightWorldPos();
        g_light2World = light2WorldPos();
    }
    my_homogeneous_point lw(g_lightWorld.x, g_lightWorld.y, g_lightWorld.z, 1);
    my_homogeneous_point lv = applyMatrix4(V, lw);
    g_lightPosView = {lv.x, lv.y, lv.z};

    my_homogeneous_point lw2(g_light2World.x, g_light2World.y, g_light2World.z, 1);
    my_homogeneous_point lv2 = applyMatrix4(V, lw2);
    g_light2PosView = {lv2.x, lv2.y, lv2.z};

    // 光源 view 和“相机 view → 光源 view”的变换，片元阴影比较用。
    my_homogeneous_point origin(0, 0, 0, 1);
    if (g_cabinMode) {
        // 主灯从吊灯位置照向羊皮纸/桌子中部，覆盖桌面附近区域。
        Vec3 lightTarget = {5.0f, 0.8f, 4.0f};
        Vec3 lightUp = {0.0f, 1.0f, 0.0f};
        g_lightView = buildLookAt(g_lightWorld, lightTarget, lightUp);
        g_cameraToLight = matMultiply(g_lightView, matInverseRigid(V));
        g_light2View = matIdentity();
        g_light2CameraToLight = matIdentity();
    } else {
        g_lightView = buildOrbitView(g_lightYaw, g_lightPitch, g_lightRadius, origin);
        g_cameraToLight = matMultiply(g_lightView, matInverseRigid(V));
        g_light2View = buildOrbitView(g_light2Yaw, g_light2Pitch, g_light2Radius, origin);
        g_light2CameraToLight = matMultiply(g_light2View, matInverseRigid(V));
    }

    std::vector<Plane> frustum =
        usePerspective
            ? buildPerspectiveFrustum(g_nearZ, FAR_Z, TAN_HALF, 1.0f)
            : buildParallelFrustum(g_nearZ, FAR_Z, ORTHO_HALF, ORTHO_HALF);

    if (g_cabinMode) {
        if (g_reflectionOn) {
            buildCabinReflectionTris(V);
            g_reflectionCacheW = (WIN_W + REFLECTION_BLOCK - 1) / REFLECTION_BLOCK;
            g_reflectionCacheH = (WIN_H + REFLECTION_BLOCK - 1) / REFLECTION_BLOCK;
            g_reflectionCache.assign((size_t)g_reflectionCacheW *
                                     (size_t)g_reflectionCacheH * 3, -2.0f);
        } else {
            g_reflectionCache.clear();
        }
        if (g_shadowOn && (g_shadowMapDirty || g_shadowMap.empty())) {
            buildSceneShadowMap(g_scene, g_lightView, g_shadowMap);
            g_shadowMap2.clear();  // cabin 只保留主灯一张阴影图
            g_shadowMapDirty = false;
        }
        for (const auto& obj : g_scene) {
            if (!obj.visible) continue;
            renderMeshObject(obj.mesh, obj.model, V, frustum,
                             obj.receiveShadow, obj.texture, obj.mirror,
                             &obj.emissive, obj.reflector, obj.reflectivity, obj.useFresnel,
                             obj.shadeMode, obj.textureGain);
        }
    } else if (g_objReady) {
        // 两个 pass：光源 pass 只写深度；相机 pass 着色时查这张深度图。
        // 阴影关掉时不必重建，直接跳过。
        buildReflectionTris(g_objMesh, M, V);
        if (g_shadowOn) {
            buildShadowMap(g_objMesh, M, g_lightView, g_shadowMap);
            buildShadowMap(g_objMesh, M, g_light2View, g_shadowMap2);
        }

        // 船先给材质色；地面棋盘格。纹理只乘漫反射 Kd。
        renderMeshObject(g_objMesh, M, V, frustum, false, nullptr, false);
        renderMeshObject(g_planeMesh, matIdentity(), V, frustum, true, &g_texChecker, true);
    }

    // E 实验三：CPU 光追反射日志（独立于光栅化；开关打开时跑一次）。
    if (g_cabinMode && g_raytraceDemo && !g_raytraceReported) {
        g_raytraceReported = true;
        runRaytraceExperiment3();
    }

    if (g_shadowDebug && !g_planeMesh.vertices.empty()) {
        int best = 0;
        float bestD = 1e30f;
        for (int i = 0; i < (int)g_planeMesh.vertices.size(); ++i) {
            const my_homogeneous_point& p = g_planeMesh.vertices[(size_t)i];
            float d = p.x * p.x + p.y * p.y;
            if (d < bestD) { bestD = d; best = i; }
        }
        my_homogeneous_point pv = applyMatrix4(V, g_planeMesh.vertices[(size_t)best]);
        Vec3 P = {pv.x, pv.y, pv.z};
        Vec3 N = {0, 0, 1};
        Vec3 L = vecNormalize(vecSub(g_lightPosView, P));
        Vec3 Vv = vecNormalize({-P.x, -P.y, -P.z});
        bool hit = shadowMapTest(P, g_shadowMap, g_cameraToLight);
        float ca[3], cd[3], cs[3], c[3];
        const float* kd = g_planeMesh.faces[0].color;
        shadeAmbient(LIGHT_IA, MAT_KA, ca);
        shadeDiffuse(N, L, g_lightIl, kd, cd);
        shadeSpecular(N, L, Vv, g_lightIl, MAT_KS, MAT_SHININESS, cs);
        bool occluded = hit && g_shadowOn;
        for (int q = 0; q < 3; ++q) {
            c[q] = occluded ? ca[q] : (ca[q] + cd[q] + cs[q]);
        }
        std::printf("[shadow] P_view=(%.3f, %.3f, %.3f) hit=%d shadow=%d "
                    "Ca=(%.4f,%.4f,%.4f) Cd=(%.4f,%.4f,%.4f) "
                    "Cs=(%.4f,%.4f,%.4f) C=(%.4f,%.4f,%.4f)\n",
                    P.x, P.y, P.z, hit ? 1 : 0, g_shadowOn ? 1 : 0,
                    ca[0], ca[1], ca[2], cd[0], cd[1], cd[2],
                    cs[0], cs[1], cs[2], c[0], c[1], c[2]);
    }

    int nonWhite = 0;
    for (int y = 0; y < WIN_H; ++y) {
        for (int x = 0; x < WIN_W; ++x) {
            if (colorBuffer[y][x][0] != 235 || colorBuffer[y][x][1] != 235 ||
                colorBuffer[y][x][2] != 235) {
                ++nonWhite;
            }
        }
    }
    g_lastStats.nonWhite = nonWhite;

    Clock::time_point t1 = Clock::now();
    g_lastStats.ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    ++g_frameNo;
}

//---------------------------------------------------------------------------
// 输出 / 统计
//---------------------------------------------------------------------------
static void writePPM(const char* path) {
    FILE* f = std::fopen(path, "wb");
    if (!f) { std::printf("[ppm] 无法写入 %s\n", path); return; }
    std::fprintf(f, "P6\n%d %d\n255\n", WIN_W, WIN_H);
    for (int y = WIN_H - 1; y >= 0; --y) {
        for (int x = 0; x < WIN_W; ++x) {
            unsigned char rgb[3] = {
                (unsigned char)colorBuffer[y][x][0],
                (unsigned char)colorBuffer[y][x][1],
                (unsigned char)colorBuffer[y][x][2]
            };
            std::fwrite(rgb, 1, 3, f);
        }
    }
    std::fclose(f);
    std::printf("[ppm] 已写入 %s\n", path);
}

static void printStats() {
    std::printf("[frame %lu] faces=%d drawn=%d culled=%d outside=%d partial=%d "
                "nonWhite=%d  %.2f ms\n",
                g_frameNo, g_lastStats.facesTotal, g_lastStats.facesDrawn,
                g_lastStats.facesCulled, g_lastStats.facesOutside,
                g_lastStats.facesPartial, g_lastStats.nonWhite, g_lastStats.ms);
}

//---------------------------------------------------------------------------
// GLUT
//---------------------------------------------------------------------------
static void display() {
    glClearColor(0.92f, 0.92f, 0.92f, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    renderScene();

    glBegin(GL_POINTS);
    for (int y = 0; y < WIN_H; ++y) {
        for (int x = 0; x < WIN_W; ++x) {
            glColor3ub((GLubyte)colorBuffer[y][x][0],
                       (GLubyte)colorBuffer[y][x][1],
                       (GLubyte)colorBuffer[y][x][2]);
            glVertex2i(x - WIN_W / 2, y - WIN_H / 2);
        }
    }
    glEnd();
    glutSwapBuffers();
}

static void reshape(int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(-0.5 * w, 0.5 * w, -0.5 * h, 0.5 * h);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

static void keyboard(unsigned char key, int, int) {
    if (g_cabinMode) {
        if (key >= 'A' && key <= 'Z') key = (unsigned char)(key - 'A' + 'a');
        switch (key) {
        case 'w': case 's':
            if (g_moveMode == MOVE_GRID && !g_moveKeys[(int)key]) {
                stepGrid(key == 'w' ? 1 : -1);
            }
            g_moveKeys[(int)key] = true;
            break;
        case 'a': case 'd':
            if (g_moveMode == MOVE_GRID && !g_moveKeys[(int)key]) {
                startGridTurn(key == 'd' ? 1 : -1);
            }
            g_moveKeys[(int)key] = true;
            break;
        case 'f':
            if (!g_moveKeys['f']) toggleMoveMode();
            g_moveKeys['f'] = true;
            break;
        case 'g':
            if (!g_moveKeys['g']) {
                g_showGrid = !g_showGrid;
                SceneObject* grid = findSceneObject("grid");
                if (grid) grid->visible = g_gridView || g_showGrid;
                std::printf("[格子线] %s\n", (g_gridView || g_showGrid) ? "显示" : "隐藏");
            }
            g_moveKeys['g'] = true;
            break;
        case 'j':
            if (!g_moveKeys['j']) {
                g_reflectionOn = !g_reflectionOn;
                std::printf("[地面反射] %s\n", g_reflectionOn ? "开" : "关");
            }
            g_moveKeys['j'] = true;
            break;
        case 'r':
            resetPlayerCamera();
            break;
        case '1': case '2': case '3': case '4':
            if (!g_moveKeys[(int)key]) goToAnchor(key - '1');
            g_moveKeys[(int)key] = true;
            break;
        case '5':
            if (!g_moveKeys['5']) setPlaquePose(g_plaquePose ? 0 : 1);
            g_moveKeys['5'] = true;
            break;
        case 'x':
            if (!g_moveKeys['x']) {
                // 手动触发后标记已打印，避免同时带 --raytrace 时下一帧 renderScene 再跑一次。
                g_raytraceReported = true;
                runRaytraceExperiment3();
            }
            g_moveKeys['x'] = true;
            break;
        case 27:
            std::exit(0);
        default:
            return;
        }
        glutPostRedisplay();
        return;
    }

    const float rotStep = 0.1f;
    const float zoomStep = 0.5f;
    const float scaleStep = 0.1f;

    switch (key) {
    case 'a': modelRy -= rotStep; break;
    case 'd': modelRy += rotStep; break;
    case 'q': modelRx -= rotStep; break;
    case 'e': modelRx += rotStep; break;
    case 'z': modelRz -= rotStep; break;
    case 'c': modelRz += rotStep; break;
    case '[':
        modelSx -= scaleStep; modelSy -= scaleStep; modelSz -= scaleStep;
        if (modelSx < 0.2f) modelSx = modelSy = modelSz = 0.2f;
        break;
    case ']':
        modelSx += scaleStep; modelSy += scaleStep; modelSz += scaleStep;
        if (modelSx > 3.0f) modelSx = modelSy = modelSz = 3.0f;
        break;
    case '+': case '=':
        camRadius -= zoomStep;
        if (camRadius < 1.5f) camRadius = 1.5f;
        break;
    case '-': case '_':
        camRadius += zoomStep;
        if (camRadius > 40.0f) camRadius = 40.0f;
        break;
    case 't': g_depthTestOn = !g_depthTestOn; break;
    case 'm': g_lightMode = (g_lightMode + 1) % 5; break;
    case 's': g_shadeMode = (g_shadeMode + 1) % 3; break;  // Flat / Gouraud / Phong
    case 'u': g_textureOn = !g_textureOn; break;           // 纹理开关
    case 'k': g_bilinear = !g_bilinear; break;             // 最近邻 / 双线性
    case 'j': g_reflectionOn = !g_reflectionOn; break;     // 地面镜面反射
    case 'l': g_light2Yaw += 0.2f; break;                  // 转第二盏灯
    case 'r': {
        // 绕世界 Y 转光源；下一步 renderScene 会重新算 g_lightPosView 和 shadow map
        g_lightYaw += 0.2f;
        break;
    }
    case 'n':
        if (g_lightIl[0] > 0.95f) {
            g_lightIl[0] = 1.0f; g_lightIl[1] = 0.8f; g_lightIl[2] = 0.6f;
        } else {
            g_lightIl[0] = g_lightIl[1] = g_lightIl[2] = 1.0f;
        }
        break;
    case 'v': g_shadowOn = !g_shadowOn; break;
    case 'x': resetTransform(); resetCamera(); break;
    case 27: std::exit(0);
    default: return;
    }
    glutPostRedisplay();
}

static void keyboardUp(unsigned char key, int, int) {
    if (!g_cabinMode) return;
    if (key >= 'A' && key <= 'Z') key = (unsigned char)(key - 'A' + 'a');
    g_moveKeys[(int)key] = false;
}

static void special(int key, int, int) {
    if (g_cabinMode) {
        if (g_moveMode == MOVE_GRID) {
            if (key == GLUT_KEY_LEFT && !g_arrowKeys[0]) {
                g_arrowKeys[0] = true;
                startGridTurn(-1);
            } else if (key == GLUT_KEY_RIGHT && !g_arrowKeys[1]) {
                g_arrowKeys[1] = true;
                startGridTurn(1);
            } else if (key == GLUT_KEY_UP && !g_arrowKeys[2]) {
                g_arrowKeys[2] = true;
                stepGrid(1);
            } else if (key == GLUT_KEY_DOWN && !g_arrowKeys[3]) {
                g_arrowKeys[3] = true;
                stepGrid(-1);
            }
            glutPostRedisplay();
            return;
        }
        switch (key) {
        case GLUT_KEY_LEFT:  g_arrowKeys[0] = true; break;
        case GLUT_KEY_RIGHT: g_arrowKeys[1] = true; break;
        case GLUT_KEY_UP:    g_arrowKeys[2] = true; break;
        case GLUT_KEY_DOWN:  g_arrowKeys[3] = true; break;
        default: return;
        }
        glutPostRedisplay();
        return;
    }

    const float step = 0.08f;
    switch (key) {
    case GLUT_KEY_LEFT: camYaw -= step; break;
    case GLUT_KEY_RIGHT: camYaw += step; break;
    case GLUT_KEY_UP: camPitch += step; break;
    case GLUT_KEY_DOWN: camPitch -= step; break;
    default: return;
    }
    if (camPitch > 1.45f) camPitch = 1.45f;
    if (camPitch < -1.45f) camPitch = -1.45f;
    glutPostRedisplay();
}

static void specialUp(int key, int, int) {
    if (!g_cabinMode) return;
    switch (key) {
    case GLUT_KEY_LEFT:  g_arrowKeys[0] = false; break;
    case GLUT_KEY_RIGHT: g_arrowKeys[1] = false; break;
    case GLUT_KEY_UP:    g_arrowKeys[2] = false; break;
    case GLUT_KEY_DOWN:  g_arrowKeys[3] = false; break;
    default: break;
    }
}

static int dragButton = -1;
static int lastMouseX = 0, lastMouseY = 0;

static void mouse(int button, int state, int x, int y) {
    if (state == GLUT_DOWN) {
        dragButton = button;
        lastMouseX = x;
        lastMouseY = y;
    } else {
        dragButton = -1;
    }
}

static void motion(int x, int y) {
    if (dragButton < 0) return;
    int dx = x - lastMouseX;
    int dy = y - lastMouseY;
    lastMouseX = x;
    lastMouseY = y;

    if (g_cabinMode) {
        if (g_tween.active) {
            g_mouseTurnAccum = 0.0f;
            glutPostRedisplay();
            return;
        }
        if (g_moveMode == MOVE_FREE && dragButton == GLUT_LEFT_BUTTON) {
            g_player.yaw += dx * 0.004f;
            g_player.pitch -= dy * 0.004f;
            if (g_player.pitch > 1.45f) g_player.pitch = 1.45f;
            if (g_player.pitch < -1.45f) g_player.pitch = -1.45f;
        } else if (g_moveMode == MOVE_GRID && dragButton == GLUT_LEFT_BUTTON) {
            // 格点模式鼠标仍保留，但只累计横向拖动并触发 90° 转向。
            g_mouseTurnAccum += dx;
            const float threshold = 30.0f;
            if (g_mouseTurnAccum > threshold) {
                g_mouseTurnAccum = 0.0f;
                startGridTurn(1);
            } else if (g_mouseTurnAccum < -threshold) {
                g_mouseTurnAccum = 0.0f;
                startGridTurn(-1);
            }
        }
        glutPostRedisplay();
        return;
    }

    if (dragButton == GLUT_LEFT_BUTTON) {
        modelRy += dx * 0.01f;
        modelRx += dy * 0.01f;
    } else if (dragButton == GLUT_RIGHT_BUTTON) {
        camYaw -= dx * 0.01f;
        camPitch += dy * 0.01f;
        if (camPitch > 1.45f) camPitch = 1.45f;
        if (camPitch < -1.45f) camPitch = -1.45f;
    } else if (dragButton == GLUT_MIDDLE_BUTTON) {
        modelTx += dx * 0.01f;
        modelTy -= dy * 0.01f;
    }
    glutPostRedisplay();
}

static void cabinTimer(int) {
    if (g_cabinMode && !g_gridView) {
        if (g_tween.active) updateCameraTween(0.016f);
        else updatePlayer(0.016f);
    }
    glutPostRedisplay();
    glutTimerFunc(16, cabinTimer, 0);
}

static void printHelp() {
    if (g_cabinMode) {
        std::printf(
            "\n===== 守林人的陈列室：自由行动 =====\n"
            "W/S 或 ↑/↓  前进 / 后退\n"
            "A/D 或 ←/→  自由模式：左右横移；格点模式：转 90°\n"
            "鼠标左键拖动 自由模式转动视角；格点模式横向拖动触发 90° 转向\n"
            "R           回到 P2 固定机位\n"
            "F           切换：自由模式 / 格点模式\n"
            "G           显示 / 隐藏地板格子线（默认隐藏）\n"
            "J           地面一次镜面反射（课程全局光照，默认开）开关\n"
            "1-4         草稿机位 P0/P1/P2/P3（回到自由模式）\n"
            "5           草稿木牌在 O2 / O3 间切换\n"
            "X           E 实验三：CPU 主射线 + 镜面反射日志（旧镜 M / 移开 O3 命中保险箱）\n"
            "ESC         退出\n"
            "自由模式眼高 2.0；格点模式眼高 1.8、俯仰锁定 0\n"
            "格点模式 W/S 或 ↑/↓ 一次一格；A/D 或 ←/→ 平滑转 90°\n"
            "模式切换、走格、转向都有先慢后快再慢的平滑过渡\n"
            "==================================\n");
        return;
    }

    std::printf(
        "\n===== 操作说明 =====\n"
        "A/D Q/E Z/C 模型绕 Y/X/Z 旋转\n"
        "[ ]         模型缩小/放大\n"
        "+ -         相机推拉\n"
        "方向键      视点公转\n"
        "左键拖动    旋转模型\n"
        "右键拖动    旋转视点\n"
        "中键拖动    平移模型\n"
        "T           深度测试\n"
        "M           光照循环：叠加/环境/漫反射/高光/关闭\n"
        "S           着色：Flat / Gouraud / Phong\n"
        "U           纹理开关\n"
        "J           地面镜面反射开关\n"
        "L           第二盏灯绕世界 Y 转\n"
        "K           最近邻 / 双线性\n"
        "R           光源绕 Y 轴转\n"
        "N           切换两种光色\n"
        "V           阴影开关\n"
        "X           复位变换与相机\n"
        "ESC         退出\n"
        "====================\n");
}

//---------------------------------------------------------------------------
// 入口
//---------------------------------------------------------------------------
#if defined(_WIN32)
// Windows 控制台默认代码页是 936(GBK)，而源码/字面量是 UTF-8，
// 启动时切到 65001，否则中文日志/按键提示会乱码。MSVC 参数见 build_windows.bat 的 /utf-8。
extern "C" __declspec(dllimport) int __stdcall SetConsoleOutputCP(unsigned int wCodePageID);
#endif
int main(int argc, char** argv) {
#if defined(_WIN32)
    SetConsoleOutputCP(65001);
#endif
    bool headless = false;
    std::string outPath = "frame.ppm";
    float rx = 0, ry = 0, rz = 0;
    float tx = 0, ty = 0, tz = 0;
    float zoom = -1;
    float pitch = -1;
    int lightMode = -1;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--headless") headless = true;
        else if (a == "--out" && i + 1 < argc) outPath = argv[++i];
        else if (a == "--tx" && i + 1 < argc) tx = (float)std::atof(argv[++i]);
        else if (a == "--ty" && i + 1 < argc) ty = (float)std::atof(argv[++i]);
        else if (a == "--tz" && i + 1 < argc) tz = (float)std::atof(argv[++i]);
        else if (a == "--rx" && i + 1 < argc) rx = (float)std::atof(argv[++i]);
        else if (a == "--ry" && i + 1 < argc) ry = (float)std::atof(argv[++i]);
        else if (a == "--rz" && i + 1 < argc) rz = (float)std::atof(argv[++i]);
        else if (a == "--zoom" && i + 1 < argc) zoom = (float)std::atof(argv[++i]);
        else if (a == "--pitch" && i + 1 < argc) pitch = (float)std::atof(argv[++i]);
        else if (a == "--camyaw" && i + 1 < argc) camYaw = (float)std::atof(argv[++i]);
        else if (a == "--lightmode" && i + 1 < argc) lightMode = std::atoi(argv[++i]);
        else if (a == "--shading" && i + 1 < argc) {
            std::string s = argv[++i];
            if (s == "flat") g_shadeMode = 0;
            else if (s == "gouraud") g_shadeMode = 1;
            else g_shadeMode = 2;   // phong
        }
        else if (a == "--noshadow") g_shadowOn = false;
        else if (a == "--notex") g_textureOn = false;
        else if (a == "--nearest") g_bilinear = false;
        else if (a == "--lightyaw" && i + 1 < argc) g_lightYaw = (float)std::atof(argv[++i]);
        else if (a == "--lightpitch" && i + 1 < argc) g_lightPitch = (float)std::atof(argv[++i]);
        else if (a == "--lightradius" && i + 1 < argc) g_lightRadius = (float)std::atof(argv[++i]);
        else if (a == "--light2yaw" && i + 1 < argc) g_light2Yaw = (float)std::atof(argv[++i]);
        else if (a == "--light2pitch" && i + 1 < argc) g_light2Pitch = (float)std::atof(argv[++i]);
        else if (a == "--light2radius" && i + 1 < argc) g_light2Radius = (float)std::atof(argv[++i]);
        else if (a == "--noreflect") g_reflectionOn = false;
        else if (a == "--shadowdebug") g_shadowDebug = true;
        else if (a == "--gridview") g_gridView = true;
        else if (a == "--raytrace") g_raytraceDemo = true;
        else if (a == "--plaque" && i + 1 < argc) {
            g_plaquePoseOverride = (argv[i + 1][0] == '1') ? 1 : 0;
            ++i;
        }
        else if (a == "--obj" && i + 1 < argc) g_objPath = argv[++i];
    }

    if (g_cabinMode) {
        initCabinScene();
        if (g_plaquePoseOverride >= 0) setPlaquePose(g_plaquePoseOverride);
    } else {
        loadBoat();
        buildPlaneMesh();
        loadTextures();
    }

    if (zoom > 0) camRadius = zoom;
    if (pitch >= 0) camPitch = pitch;
    if (lightMode >= 0) g_lightMode = lightMode;
    modelRx = rx; modelRy = ry; modelRz = rz;
    modelTx = tx; modelTy = ty; modelTz = tz;

    if (headless) {
        renderScene();
        printStats();
        writePPM(outPath.c_str());
        return 0;
    }

    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(WIN_W, WIN_H);
    glutInitWindowPosition(100, 80);
#if defined(_WIN32)
    // 旧版 Windows GLUT 按 ANSI 显示标题；直接传 UTF-8 中文会乱码。
    glutCreateWindow("PBL: Cabin Showroom - Free Walk");
#else
    glutCreateWindow("PBL: 守林人的陈列室 — 自由行动");
#endif

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutKeyboardUpFunc(keyboardUp);
    glutSpecialFunc(special);
    glutSpecialUpFunc(specialUp);
    glutMouseFunc(mouse);
    glutMotionFunc(motion);
    glutTimerFunc(16, cabinTimer, 0);

    printHelp();
    glutMainLoop();
    return 0;
}
