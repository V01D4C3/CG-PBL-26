// B 样条：节点向量、找 span、Cox–de Boor 基函数、求值、等参数采样
// 重点处理两件事：重复节点导致的 0 分母、有效域右端点的左极限。
#pragma once

#include "My_Model3D.h"

#include <cmath>
#include <vector>

// 节点个数必须等于 控制点数 + 次数 + 1
inline bool bsplineKnotsValid(int numCtrl, int p, const std::vector<float>& U) {
    return (int)U.size() == numCtrl + p + 1;
}

// 夹持：两端各重复 p+1 次
inline bool bsplineIsClamped(int numCtrl, int p, const std::vector<float>& U) {
    int n = numCtrl - 1;
    if ((int)U.size() < n + p + 2) return false;
    for (int i = 0; i <= p; ++i) {
        if (U[(size_t)i] != U[0]) return false;
    }
    for (int i = n + 1; i <= n + p + 1; ++i) {
        if (U[(size_t)i] != U[(size_t)(n + 1)]) return false;
    }
    return true;
}

// 有效域 [U_p, U_{n+1}]，返回左右端点
inline void bsplineDomain(int n, int p, const std::vector<float>& U,
                          float& lo, float& hi) {
    lo = U[(size_t)p];
    hi = U[(size_t)(n + 1)];
}

// 找 span：满足 U[k] <= u < U[k+1]；到右端点时归到最后一个 span。
inline int bsplineFindSpan(int n, int p, const std::vector<float>& U, float u) {
    if (u >= U[(size_t)(n + 1)]) return n;
    if (u <= U[(size_t)p]) return p;

    int low = p;
    int high = n + 1;
    int mid = (low + high) / 2;
    while (u < U[(size_t)mid] || u >= U[(size_t)(mid + 1)]) {
        if (u < U[(size_t)mid]) high = mid;
        else low = mid;
        mid = (low + high) / 2;
    }
    return mid;
}

// 在 u 处算全部 n+1 个 p 次基函数。
// 0 次基函数用左闭右开；u 落在有效域右端时，把最后一段当闭区间取左极限。
inline void bsplineBasis(int n, int p, const std::vector<float>& U, float u,
                         std::vector<float>& N) {
    N.assign((size_t)n + 1, 0.0f);

    float lo = U[(size_t)p], hi = U[(size_t)(n + 1)];
    bool atRightEnd = (u >= hi);
    if (u < lo) u = lo;
    if (u > hi) u = hi;

    const int cols = n + p + 1;  // 0 次基函数下标 0..n+p
    std::vector<std::vector<float>> Nk((size_t)p + 1,
                                       std::vector<float>((size_t)cols, 0.0f));

    if (atRightEnd) {
        Nk[0][(size_t)n] = 1.0f;  // 最后一段 [U_n, U_{n+1}] 闭区间
    } else {
        for (int i = 0; i < cols; ++i) {
            if (U[(size_t)i] <= u && u < U[(size_t)(i + 1)]) {
                Nk[0][(size_t)i] = 1.0f;
            }
        }
    }

    for (int k = 1; k <= p; ++k) {
        for (int i = 0; i + k < cols; ++i) {
            float d1 = U[(size_t)(i + k)] - U[(size_t)i];
            float d2 = U[(size_t)(i + k + 1)] - U[(size_t)(i + 1)];
            // 分母为 0 的项直接取 0（重复节点必然遇到）
            float t1 = (d1 > 0.0f)
                           ? (u - U[(size_t)i]) / d1 * Nk[(size_t)k - 1][(size_t)i]
                           : 0.0f;
            float t2 = (d2 > 0.0f)
                           ? (U[(size_t)(i + k + 1)] - u) / d2 *
                                 Nk[(size_t)k - 1][(size_t)(i + 1)]
                           : 0.0f;
            Nk[(size_t)k][(size_t)i] = t1 + t2;
        }
    }

    for (int i = 0; i <= n; ++i) N[(size_t)i] = Nk[(size_t)p][(size_t)i];
}

// C(u) = Σ N_i,p(u)·P_i
inline my_homogeneous_point evalBSpline(const std::vector<my_homogeneous_point>& cps,
                                        int p, const std::vector<float>& U, float u) {
    int n = (int)cps.size() - 1;
    std::vector<float> N;
    bsplineBasis(n, p, U, u, N);

    my_homogeneous_point r(0, 0, 0, 1);
    for (int i = 0; i <= n; ++i) {
        r.x += N[(size_t)i] * cps[(size_t)i].x;
        r.y += N[(size_t)i] * cps[(size_t)i].y;
        r.z += N[(size_t)i] * cps[(size_t)i].z;
    }
    return r;
}

// 在有效域上等参数采样，得到 segments+1 个点。
inline std::vector<my_homogeneous_point> sampleBSpline(
        const std::vector<my_homogeneous_point>& cps, int p,
        const std::vector<float>& U, int segments) {
    if (segments < 1) segments = 1;
    int n = (int)cps.size() - 1;
    float lo = U[(size_t)p], hi = U[(size_t)(n + 1)];

    std::vector<my_homogeneous_point> pts;
    pts.reserve((size_t)segments + 1);
    for (int i = 0; i <= segments; ++i) {
        float u = lo + (hi - lo) * (float)i / (float)segments;
        pts.push_back(evalBSpline(cps, p, U, u));
    }
    return pts;
}
