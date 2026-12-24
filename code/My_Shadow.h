#pragma once
#include "My_View_Transform.h"
#include <cmath>
#include <vector>

// 观察空间三角形，用于阴影测试线求交
struct Tri {
    Vec3 a, b, c;
};

// ==== segmentHitsTriangle ====
// Möller–Trumbore：线段 p→q 是否穿过三角形（t 在 (eps, 1-eps) 内）
inline bool segmentHitsTriangle(const Vec3& p, const Vec3& q, const Tri& tri,
                                float eps = 1e-4f) {
    Vec3 d = vecSub(q, p);
    Vec3 e1 = vecSub(tri.b, tri.a);
    Vec3 e2 = vecSub(tri.c, tri.a);
    Vec3 h = vecCross(d, e2);
    float a = vecDot(e1, h);
    if (std::fabs(a) < 1e-8f) return false;

    float f = 1.0f / a;
    Vec3 s = vecSub(p, tri.a);
    float u = f * vecDot(s, h);
    if (u < 0.0f || u > 1.0f) return false;

    Vec3 qv = vecCross(s, e1);
    float v = f * vecDot(d, qv);
    if (v < 0.0f || u + v > 1.0f) return false;

    float t = f * vecDot(e2, qv);
    return t > eps && t < 1.0f - eps;
}

// ==== isShadowed ====
// 线段 P→光源 是否被场景三角形挡住
inline bool isShadowed(const Vec3& p, const Vec3& light,
                       const std::vector<Tri>& tris) {
    for (const Tri& t : tris) {
        if (segmentHitsTriangle(p, light, t)) return true;
    }
    return false;
}
