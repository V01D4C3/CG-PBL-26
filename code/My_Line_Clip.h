// 三维线段裁剪：把视点空间的一段线裁到六平面视景体内。
// 面裁剪用 Sutherland–Hodgman；线段用参数化裁剪（Liang–Barsky 的三维版）。
#pragma once

#include "My_Frustum_Clip.h"
#include "My_Model3D.h"

#include <vector>

inline my_homogeneous_point clipMixPoint(const my_homogeneous_point& a,
                                         const my_homogeneous_point& b, double t) {
    return my_homogeneous_point(
        (float)(a.x + (b.x - a.x) * t),
        (float)(a.y + (b.y - a.y) * t),
        (float)(a.z + (b.z - a.z) * t),
        1.0f);
}

// 返回 false 表示整段在视景体外；否则 outA/outB 是裁剪后的端点（仍在视点空间）。
inline bool clipSegmentToFrustum(const my_homogeneous_point& a,
                                 const my_homogeneous_point& b,
                                 const std::vector<Plane>& planes,
                                 my_homogeneous_point& outA,
                                 my_homogeneous_point& outB) {
    double t0 = 0.0;
    double t1 = 1.0;

    for (const Plane& pl : planes) {
        double f0 = (double)pl.a * a.x + (double)pl.b * a.y + (double)pl.c * a.z + pl.d;
        double f1 = (double)pl.a * b.x + (double)pl.b * b.y + (double)pl.c * b.z + pl.d;

        if (f0 < 0.0 && f1 < 0.0) return false;   // 整段在外
        if (f0 >= 0.0 && f1 >= 0.0) continue;     // 整段在内

        double denom = f0 - f1;
        if (denom == 0.0) return false;

        double t = f0 / denom;                    // 与平面交点对应的参数
        if (f0 < 0.0) {
            if (t > t0) t0 = t;                   // 从这一侧进入
        } else {
            if (t < t1) t1 = t;                   // 从这一侧离开
        }
        if (t0 > t1) return false;
    }

    outA = clipMixPoint(a, b, t0);
    outB = clipMixPoint(a, b, t1);
    return true;
}
