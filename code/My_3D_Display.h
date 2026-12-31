//颜色缓冲、深度缓冲、画点、画线、填充
#pragma once
#include "GLUT.H"
#include "My_Model3D.h"
#include "My_Lighting.h"
#include <cmath>
#include <algorithm>

const int WIN_W = 600;
const int WIN_H = 600;
// 共享边上的像素在浮点运算下可能得到极小的负数，给重心坐标一点容差，
// 否则两个相邻三角形可能同时跳过同一条边，出现一条漏色的裂缝。
const float RASTER_EDGE_EPS = 1e-5f;

//深度键越大越近：透视是1/w，平行是z
extern float depthBuffer[WIN_H][WIN_W];
extern int colorBuffer[WIN_H][WIN_W][3];

//深度测试开关
extern bool g_depthTestOn;

//画点并做深度测试
inline void putPixel(int x, int y, float depth, int r, int g, int b) {
    int bufX = x + WIN_W / 2;
    int bufY = y + WIN_H / 2;
    if (bufX < 0 || bufX >= WIN_W || bufY < 0 || bufY >= WIN_H) return;

    if (!g_depthTestOn || depth > depthBuffer[bufY][bufX]) {
        depthBuffer[bufY][bufX] = depth;
        colorBuffer[bufY][bufX][0] = r;
        colorBuffer[bufY][bufX][1] = g;
        colorBuffer[bufY][bufX][2] = b;
    }
}

//Bresenham画线，顺带线性插深度
inline void drawLine2D(int x0, int y0, float z0, int x1, int y1, float z1, int r, int g, int b) {
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
    float dz = (steps == 0) ? 0 : (z1 - z0) / steps;
    float currentZ = z0;

    while (true) {
        putPixel(x0, y0, currentZ, r, g, b);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
        currentZ += dz;
    }
}

//屏幕空间顶点
struct ScreenVert {
    float x, y, depth;
};

//活性边表的一条边
struct AETEdge {
    int yStart;//从哪一行进入活性边表
    int yMax;//扫到哪一行
    float x;//当前行交点x
    float dxdy;//x每行增量
    float depth;//当前行深度
    float dDepthDy;//深度每行增量
};

//扫描线多边形填充，ET+AET。
//改成栈上定长数组：每帧 3 万多个面，原来每个面都 new 一堆 vector 太慢。
inline void fillPolygonET(const ScreenVert* poly, int n, int r, int g, int b) {
    if (n < 3 || n > MAX_POLY_VERTS) return;

    //求y范围
    float fyMin = poly[0].y, fyMax = poly[0].y;
    for (int i = 1; i < n; ++i) {
        if (poly[i].y < fyMin) fyMin = poly[i].y;
        if (poly[i].y > fyMax) fyMax = poly[i].y;
    }
    int yStart = (int)std::ceil(fyMin);
    int yEnd   = (int)std::floor(fyMax);
    if (yEnd < yStart) return;

    //建边表。每条边只属于一个起始行，所以存成一个按 yStart 排序的数组即可。
    AETEdge et[MAX_POLY_VERTS];
    int etCount = 0;
    for (int i = 0; i < n; ++i) {
        const ScreenVert& a = poly[i];
        const ScreenVert& b = poly[(i + 1) % n];
        if (a.y == b.y) continue;//水平边跳过

        const ScreenVert* lo = &a;
        const ScreenVert* hi = &b;
        if (lo->y > hi->y) { lo = &b; hi = &a; }

        int yLo = (int)std::ceil(lo->y);
        int yHi = (int)std::ceil(hi->y) - 1;//上端点不算
        if (yLo > yHi) continue;

        float ydiff = hi->y - lo->y;
        float t = (yLo - lo->y) / ydiff;

        AETEdge e;
        e.yStart   = yLo;
        e.yMax     = yHi;
        e.x        = lo->x + t * (hi->x - lo->x);
        e.dxdy     = (hi->x - lo->x) / ydiff;
        e.depth    = lo->depth + t * (hi->depth - lo->depth);
        e.dDepthDy = (hi->depth - lo->depth) / ydiff;
        if (etCount < MAX_POLY_VERTS) et[etCount++] = e;
    }

    //按进入行插入排序（边数很少，插入排序比 std::sort 划算）
    for (int i = 1; i < etCount; ++i) {
        AETEdge key = et[i];
        int j = i - 1;
        while (j >= 0 && et[j].yStart > key.yStart) {
            et[j + 1] = et[j];
            --j;
        }
        et[j + 1] = key;
    }

    //逐行扫
    AETEdge aet[MAX_POLY_VERTS];
    int aetCount = 0;
    int etCursor = 0;

    for (int y = yStart; y <= yEnd; ++y) {
        while (etCursor < etCount && et[etCursor].yStart <= y) {
            aet[aetCount++] = et[etCursor++];
        }

        //删掉已经扫过的边
        for (int i = aetCount - 1; i >= 0; --i) {
            if (y > aet[i].yMax) aet[i] = aet[--aetCount];
        }

        //按x插入排序
        for (int i = 1; i < aetCount; ++i) {
            AETEdge key = aet[i];
            int j = i - 1;
            while (j >= 0 && aet[j].x > key.x) {
                aet[j + 1] = aet[j];
                --j;
            }
            aet[j + 1] = key;
        }

        //两两配对填充
        for (int i = 0; i + 1 < aetCount; i += 2) {
            float xL = aet[i].x;
            float xR = aet[i + 1].x;
            float dL = aet[i].depth;
            float dR = aet[i + 1].depth;

            int ixL = (int)std::ceil(xL);
            int ixR = (int)std::floor(xR);
            if (ixL > ixR) continue;

            for (int x = ixL; x <= ixR; ++x) {
                float t = (ixR > ixL) ? (float)(x - xL) / (xR - xL) : 0.0f;
                float depth = dL + t * (dR - dL);
                putPixel(x, y, depth, r, g, b);
            }
        }

        for (int i = 0; i < aetCount; ++i) {
            aet[i].x     += aet[i].dxdy;
            aet[i].depth += aet[i].dDepthDy;
        }
    }
}

//保留原来的 vector 接口，内部走定长数组版本
inline void fillPolygonET(const std::vector<ScreenVert>& poly, int r, int g, int b) {
    fillPolygonET(poly.data(), (int)poly.size(), r, g, b);
}

//---------------------------------------------------------------------------
// Gouraud / 逐顶点颜色：三角形填充
//---------------------------------------------------------------------------
// Gouraud 需要每个顶点带颜色：x/y 是屏幕坐标，q=1/w，r/g/b 是线性颜色。
// 颜色不能直接按屏幕权重插，必须用 q 做透视修正，否则斜视时颜色会偏。
struct ScreenVertC {
    float x, y, q;       // 屏幕坐标、深度键 q=1/w
    float r, g, b;       // 线性颜色 0..1
};

// 三角形有向面积：用来算重心权重 λ0/λ1/λ2
inline float edgeFn(const ScreenVertC& a, const ScreenVertC& b, const ScreenVertC& p) {
    return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

// 为什么不用 fillPolygonET：ET/AET 只插深度和“单色”，Gouraud 要逐像素插 RGB。
// 这里用三角形重心坐标逐像素算：
//   q = Σλq_i
//   color = (Σλ c_i q_i) / q
// 先乘 q 再除 q，才是透视正确的颜色；直接插 RGB 会随视角偏色。
inline void fillTriangleGouraud(ScreenVertC a, ScreenVertC b, ScreenVertC c) {
    float area = edgeFn(a, b, c);
    if (area < 0.0f) {
        ScreenVertC t = b; b = c; c = t;
        area = -area;
    }
    if (area < 1e-6f) return;

    float xmin = a.x, xmax = a.x, ymin = a.y, ymax = a.y;
    if (b.x < xmin) xmin = b.x; if (b.x > xmax) xmax = b.x;
    if (c.x < xmin) xmin = c.x; if (c.x > xmax) xmax = c.x;
    if (b.y < ymin) ymin = b.y; if (b.y > ymax) ymax = b.y;
    if (c.y < ymin) ymin = c.y; if (c.y > ymax) ymax = c.y;

    int ix0 = (int)std::floor(xmin);
    int ix1 = (int)std::ceil(xmax);
    int iy0 = (int)std::floor(ymin);
    int iy1 = (int)std::ceil(ymax);

    for (int y = iy0; y <= iy1; ++y) {
        for (int x = ix0; x <= ix1; ++x) {
            ScreenVertC p = {(float)x + 0.5f, (float)y + 0.5f, 0.0f, 0.0f, 0.0f, 0.0f};
            float w0 = edgeFn(b, c, p) / area;
            float w1 = edgeFn(c, a, p) / area;
            float w2 = edgeFn(a, b, p) / area;
            if (w0 < -RASTER_EDGE_EPS || w1 < -RASTER_EDGE_EPS ||
                w2 < -RASTER_EDGE_EPS) continue;

            // 先算总 q，再把每个颜色乘自己的 q 后加权，最后除 q
            float q = w0 * a.q + w1 * b.q + w2 * c.q;
            if (q <= 1e-12f) continue;

            float r = (w0 * a.r * a.q + w1 * b.r * b.q + w2 * c.r * c.q) / q;
            float g = (w0 * a.g * a.q + w1 * b.g * b.q + w2 * c.g * c.q) / q;
            float bl = (w0 * a.b * a.q + w1 * b.b * b.q + w2 * c.b * c.q) / q;

            // 显示前做一次 sRGB 编码；线性值不能直接 *255
            auto to8 = [](float v) { return toSRGB8(v); };
            putPixel(x, y, q, to8(r), to8(g), to8(bl));
        }
    }
}

//---------------------------------------------------------------------------
// Phong：逐片元插值位置/法向/UV，光照由回调在片元里算
//---------------------------------------------------------------------------
// 和 Gouraud 的区别：
//   Gouraud 传的是“顶点颜色”，片元只插颜色；
//   Phong 传的是 P/N/UV，片元插完还要单位化 N、再算一次光照。
// 所以这里不直接算颜色，只把插值结果交给 shade(P,N,uv,color)。
struct ScreenVertPN {
    float x, y, q;              // 屏幕坐标、q=1/w
    my_homogeneous_point p;     // 视点空间位置
    my_homogeneous_point n;     // 视点空间法向（未单位化）
    my_homogeneous_point uv;    // 纹理坐标
    float lit[3];               // 混合着色：顶点完整光照颜色（不含纹理）
    float amb[3];               // 混合着色：顶点环境光+自发光（阴影时用）
};

// 当前正在着色的屏幕像素（仅供 main.cpp 的地板反射块缓存使用）
static int g_phongPixelX = -1;
static int g_phongPixelY = -1;

template <typename Shader>
inline void fillTrianglePhong(ScreenVertPN a, ScreenVertPN b, ScreenVertPN c,
                              Shader shade) {
    float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (area < 0.0f) {
        ScreenVertPN t = b; b = c; c = t;
        area = -area;
    }
    if (area < 1e-6f) return;

    float xmin = a.x, xmax = a.x, ymin = a.y, ymax = a.y;
    if (b.x < xmin) xmin = b.x; if (b.x > xmax) xmax = b.x;
    if (c.x < xmin) xmin = c.x; if (c.x > xmax) xmax = c.x;
    if (b.y < ymin) ymin = b.y; if (b.y > ymax) ymax = b.y;
    if (c.y < ymin) ymin = c.y; if (c.y > ymax) ymax = c.y;

    int ix0 = (int)std::floor(xmin);
    int ix1 = (int)std::ceil(xmax);
    int iy0 = (int)std::floor(ymin);
    int iy1 = (int)std::ceil(ymax);

    for (int y = iy0; y <= iy1; ++y) {
        for (int x = ix0; x <= ix1; ++x) {
            float px = (float)x + 0.5f;
            float py = (float)y + 0.5f;

            // 重心权重：与 Gouraud 相同的屏幕空间 λ
            float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area;
            float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < -RASTER_EDGE_EPS || w1 < -RASTER_EDGE_EPS ||
                w2 < -RASTER_EDGE_EPS) continue;

            // 位置、法向、UV 都要透视修正：先乘各自 q，再除总 q
            float q = w0 * a.q + w1 * b.q + w2 * c.q;
            if (q <= 1e-12f) continue;

            auto mix = [&](float va, float vb, float vc) {
                return (w0 * va * a.q + w1 * vb * b.q + w2 * vc * c.q) / q;
            };

            my_homogeneous_point P = {mix(a.p.x, b.p.x, c.p.x),
                                      mix(a.p.y, b.p.y, c.p.y),
                                      mix(a.p.z, b.p.z, c.p.z), 1.0f};
            my_homogeneous_point N = {mix(a.n.x, b.n.x, c.n.x),
                                      mix(a.n.y, b.n.y, c.n.y),
                                      mix(a.n.z, b.n.z, c.n.z), 0.0f};
            my_homogeneous_point UV = {mix(a.uv.x, b.uv.x, c.uv.x),
                                       mix(a.uv.y, b.uv.y, c.uv.y), 0.0f, 0.0f};

            // N 在 shade 里单位化；这里只负责把 P/N/UV 送到片元
            float col[3] = {0.0f, 0.0f, 0.0f};
            g_phongPixelX = x;
            g_phongPixelY = y;
            shade(P, N, UV, col);

            // 显示前做一次 sRGB 编码；线性值不能直接 *255
            auto to8 = [](float v) { return toSRGB8(v); };
            putPixel(x, y, q, to8(col[0]), to8(col[1]), to8(col[2]));
        }
    }
}

// 混合着色：光照在顶点算（Gouraud），但 P/N/UV 仍逐像素插值，
// 由回调逐像素做纹理采样/阴影/反射，避免 Gouraud 只有 4 个角采样纹理。
template <typename Shader>
inline void fillTriangleHybrid(ScreenVertPN a, ScreenVertPN b, ScreenVertPN c,
                               Shader shade) {
    float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (area < 0.0f) {
        ScreenVertPN t = b; b = c; c = t;
        area = -area;
    }
    if (area < 1e-6f) return;

    float xmin = a.x, xmax = a.x, ymin = a.y, ymax = a.y;
    if (b.x < xmin) xmin = b.x; if (b.x > xmax) xmax = b.x;
    if (c.x < xmin) xmin = c.x; if (c.x > xmax) xmax = c.x;
    if (b.y < ymin) ymin = b.y; if (b.y > ymax) ymax = b.y;
    if (c.y < ymin) ymin = c.y; if (c.y > ymax) ymax = c.y;

    int ix0 = (int)std::floor(xmin);
    int ix1 = (int)std::ceil(xmax);
    int iy0 = (int)std::floor(ymin);
    int iy1 = (int)std::ceil(ymax);

    for (int y = iy0; y <= iy1; ++y) {
        for (int x = ix0; x <= ix1; ++x) {
            float px = (float)x + 0.5f;
            float py = (float)y + 0.5f;
            float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area;
            float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < -RASTER_EDGE_EPS || w1 < -RASTER_EDGE_EPS ||
                w2 < -RASTER_EDGE_EPS) continue;
            float q = w0 * a.q + w1 * b.q + w2 * c.q;
            if (q <= 1e-12f) continue;
            auto mix = [&](float va, float vb, float vc) {
                return (w0 * va * a.q + w1 * vb * b.q + w2 * vc * c.q) / q;
            };
            my_homogeneous_point P = {mix(a.p.x, b.p.x, c.p.x),
                                      mix(a.p.y, b.p.y, c.p.y),
                                      mix(a.p.z, b.p.z, c.p.z), 1.0f};
            my_homogeneous_point N = {mix(a.n.x, b.n.x, c.n.x),
                                      mix(a.n.y, b.n.y, c.n.y),
                                      mix(a.n.z, b.n.z, c.n.z), 0.0f};
            my_homogeneous_point UV = {mix(a.uv.x, b.uv.x, c.uv.x),
                                       mix(a.uv.y, b.uv.y, c.uv.y), 0.0f, 0.0f};
            float lit[3] = {mix(a.lit[0], b.lit[0], c.lit[0]),
                            mix(a.lit[1], b.lit[1], c.lit[1]),
                            mix(a.lit[2], b.lit[2], c.lit[2])};
            float amb[3] = {mix(a.amb[0], b.amb[0], c.amb[0]),
                            mix(a.amb[1], b.amb[1], c.amb[1]),
                            mix(a.amb[2], b.amb[2], c.amb[2])};
            float col[3] = {0.0f, 0.0f, 0.0f};
            g_phongPixelX = x;
            g_phongPixelY = y;
            shade(P, N, UV, lit, amb, col);
            auto to8 = [](float v) { return toSRGB8(v); };
            putPixel(x, y, q, to8(col[0]), to8(col[1]), to8(col[2]));
        }
    }
}
