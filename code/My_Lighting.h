#pragma once
#include "My_View_Transform.h"
#include <cmath>

// 光照：环境光 + Lambert 漫反射 + Phong 高光（线性 RGB，逐通道）
// 约定：N、L、V 都是单位向量，且在同一个空间（本工程用观察空间）。

// ==== reflectDir ====
// 反射方向 R = 2(N·L)N − L
inline Vec3 reflectDir(const Vec3& N, const Vec3& L) {
    float mu = vecDot(N, L);
    Vec3 r = {2.0f * mu * N.x - L.x,
              2.0f * mu * N.y - L.y,
              2.0f * mu * N.z - L.z};
    return r;
}

// ==== clamp01 ====
inline float clamp01(float x) {
    if (x < 0.0f) return 0.0f;
    if (x > 1.0f) return 1.0f;
    return x;
}

// ==== shadeAmbient ====
// C_a = I_a ⊙ K_a
inline void shadeAmbient(const float Ia[3], const float Ka[3], float out[3]) {
    for (int c = 0; c < 3; ++c) out[c] = Ia[c] * Ka[c];
}

// ==== shadeDiffuse ====
// C_d = (I_l ⊙ K_d) · max(0, N·L)
inline void shadeDiffuse(const Vec3& N, const Vec3& L,
                         const float Il[3], const float Kd[3], float out[3]) {
    float mu = vecDot(N, L);
    if (mu < 0.0f) mu = 0.0f;
    for (int c = 0; c < 3; ++c) out[c] = Il[c] * Kd[c] * mu;
}

// ==== shadeSpecular ====
// C_s = (I_l ⊙ K_s) · max(0, R·V)^s，且 N·L ≤ 0 时为 0
inline void shadeSpecular(const Vec3& N, const Vec3& L, const Vec3& V,
                          const float Il[3], const float Ks[3], float s, float out[3]) {
    float mu = vecDot(N, L);
    if (mu <= 0.0f) {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }
    Vec3 R = reflectDir(N, L);
    float rv = vecDot(R, V);
    if (rv < 0.0f) rv = 0.0f;
    float spec = std::pow(rv, s);
    for (int c = 0; c < 3; ++c) out[c] = Il[c] * Ks[c] * spec;
}

// ==== shadeAll ====
// 三项叠加：C = C_a + C_d + C_s（线性 RGB，不在这里限幅）
inline void shadeAll(const Vec3& N, const Vec3& L, const Vec3& V,
                     const float Ia[3], const float Il[3],
                     const float Ka[3], const float Kd[3], const float Ks[3],
                     float s, float out[3]) {
    float ca[3], cd[3], cs[3];
    shadeAmbient(Ia, Ka, ca);
    shadeDiffuse(N, L, Il, Kd, cd);
    shadeSpecular(N, L, V, Il, Ks, s, cs);
    for (int c = 0; c < 3; ++c) out[c] = ca[c] + cd[c] + cs[c];
}

// ==== linearToSRGB ====
// 线性 RGB → sRGB 编码（显示前做一次）
inline float linearToSRGB(float c) {
    c = clamp01(c);
    if (c <= 0.0031308f) return 12.92f * c;
    return 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

// ==== toSRGB8 ====
inline int toSRGB8(float c) {
    return (int)std::lround(linearToSRGB(c) * 255.0f);
}
