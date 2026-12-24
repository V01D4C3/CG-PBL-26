// Bézier：Bernstein 基函数、直接求值、de Casteljau 逐层插值、等参数采样
// 全部在模型空间计算，不碰 OpenGL。
#pragma once

#include "My_Model3D.h"

#include <cmath>
#include <vector>

// 二项式系数 C(n,k)。n 很小，直接连乘，避免阶乘溢出。
inline double binomCoeff(int n, int k) {
    if (k < 0 || k > n) return 0.0;
    double r = 1.0;
    for (int i = 1; i <= k; ++i) {
        r = r * (double)(n - k + i) / (double)i;
    }
    return r;
}

// 第 i 个 n 次 Bernstein 基函数 B_i,n(t)
inline double bernsteinBasis(int n, int i, double t) {
    return binomCoeff(n, i) * std::pow(t, i) * std::pow(1.0 - t, n - i);
}

// 一次算出 n+1 个基函数值，供曲面复用
inline void bernsteinAll(int n, double t, std::vector<double>& out) {
    out.resize((size_t)n + 1);
    for (int i = 0; i <= n; ++i) out[(size_t)i] = bernsteinBasis(n, i, t);
}

// 两点按参数混合（曲线专用，避免和裁剪模块的 lerpPoint 重名）
inline my_homogeneous_point curveMix(const my_homogeneous_point& a,
                                     const my_homogeneous_point& b,
                                     double t) {
    return my_homogeneous_point(
        (float)(a.x + (b.x - a.x) * t),
        (float)(a.y + (b.y - a.y) * t),
        (float)(a.z + (b.z - a.z) * t),
        1.0f);
}

// 按定义直接求值：C(t) = Σ B_i,n(t)·P_i
// 这条路径用来和 de Casteljau 互相对照。
inline my_homogeneous_point evalBezier(const std::vector<my_homogeneous_point>& cps, double t) {
    int n = (int)cps.size() - 1;
    if (n < 0) return my_homogeneous_point();
    my_homogeneous_point r(0, 0, 0, 1);
    for (int i = 0; i <= n; ++i) {
        double b = bernsteinBasis(n, i, t);
        r.x += (float)(b * cps[(size_t)i].x);
        r.y += (float)(b * cps[(size_t)i].y);
        r.z += (float)(b * cps[(size_t)i].z);
    }
    return r;
}

// de Casteljau：反复对相邻点做 (1-t)/t 插值，每轮少一个点。
inline my_homogeneous_point evalBezierDeCasteljau(const std::vector<my_homogeneous_point>& cps,
                                                  double t) {
    if (cps.empty()) return my_homogeneous_point();
    std::vector<my_homogeneous_point> cur = cps;
    while (cur.size() > 1) {
        std::vector<my_homogeneous_point> nxt;
        nxt.reserve(cur.size() - 1);
        for (size_t i = 0; i + 1 < cur.size(); ++i) {
            nxt.push_back(curveMix(cur[i], cur[i + 1], t));
        }
        cur.swap(nxt);
    }
    return cur[0];
}

// 等参数采样：得到 segments+1 个点，含 t=0 和 t=1。
inline std::vector<my_homogeneous_point> sampleBezier(
        const std::vector<my_homogeneous_point>& cps, int segments) {
    if (segments < 1) segments = 1;
    std::vector<my_homogeneous_point> pts;
    pts.reserve((size_t)segments + 1);
    for (int i = 0; i <= segments; ++i) {
        double t = (double)i / (double)segments;
        pts.push_back(evalBezier(cps, t));
    }
    return pts;
}
