//矩阵、模型变换、视点变换
#pragma once
#include "My_Model3D.h"
#include <cmath>

struct Matrix4 { float m[4][4]; };

//顶点乘矩阵
inline my_homogeneous_point applyMatrix4(const Matrix4& M, const my_homogeneous_point& p) {
    my_homogeneous_point res;
    res.x = M.m[0][0]*p.x + M.m[0][1]*p.y + M.m[0][2]*p.z + M.m[0][3]*p.w;
    res.y = M.m[1][0]*p.x + M.m[1][1]*p.y + M.m[1][2]*p.z + M.m[1][3]*p.w;
    res.z = M.m[2][0]*p.x + M.m[2][1]*p.y + M.m[2][2]*p.z + M.m[2][3]*p.w;
    res.w = M.m[3][0]*p.x + M.m[3][1]*p.y + M.m[3][2]*p.z + M.m[3][3]*p.w;
    return res;
}

inline Matrix4 matIdentity() {
    Matrix4 M = {{ {1,0,0,0}, {0,1,0,0}, {0,0,1,0}, {0,0,0,1} }};
    return M;
}

//矩阵相乘
inline Matrix4 matMultiply(const Matrix4& A, const Matrix4& B) {
    Matrix4 C = {};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            for (int k = 0; k < 4; ++k)
                C.m[i][j] += A.m[i][k] * B.m[k][j];
    return C;
}

//平移
inline Matrix4 matTranslate(float tx, float ty, float tz) {
    Matrix4 M = matIdentity();
    M.m[0][3] = tx; M.m[1][3] = ty; M.m[2][3] = tz;
    return M;
}

//缩放
inline Matrix4 matScale(float sx, float sy, float sz) {
    Matrix4 M = matIdentity();
    M.m[0][0] = sx; M.m[1][1] = sy; M.m[2][2] = sz;
    return M;
}

//绕X轴旋转
inline Matrix4 matRotateX(float a) {
    float c = std::cos(a), s = std::sin(a);
    Matrix4 M = matIdentity();
    M.m[1][1] = c;  M.m[1][2] = -s;
    M.m[2][1] = s;  M.m[2][2] = c;
    return M;
}

//绕Y轴旋转
inline Matrix4 matRotateY(float a) {
    float c = std::cos(a), s = std::sin(a);
    Matrix4 M = matIdentity();
    M.m[0][0] = c;  M.m[0][2] = s;
    M.m[2][0] = -s; M.m[2][2] = c;
    return M;
}

//绕Z轴旋转
inline Matrix4 matRotateZ(float a) {
    float c = std::cos(a), s = std::sin(a);
    Matrix4 M = matIdentity();
    M.m[0][0] = c;  M.m[0][1] = -s;
    M.m[1][0] = s;  M.m[1][1] = c;
    return M;
}

//对一组顶点乘同一个矩阵
inline std::vector<my_homogeneous_point> applyModelTransform(
        const std::vector<my_homogeneous_point>& src, const Matrix4& M) {
    std::vector<my_homogeneous_point> out;
    out.reserve(src.size());
    for (const auto& p : src) out.push_back(applyMatrix4(M, p));
    return out;
}

//用给定视点矩阵变换顶点
inline std::vector<my_homogeneous_point> applyViewTransform(
        const std::vector<my_homogeneous_point>& inputVerts, const Matrix4& V) {
    std::vector<my_homogeneous_point> viewVerts;
    viewVerts.reserve(inputVerts.size());
    for (const auto& p : inputVerts) {
        viewVerts.push_back(applyMatrix4(V, p));
    }
    return viewVerts;
}

//刚体矩阵求逆：旋转转置，平移取反
inline Matrix4 matInverseRigid(const Matrix4& M) {
    Matrix4 inv = matIdentity();
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            inv.m[i][j] = M.m[j][i];

    float tx = M.m[0][3], ty = M.m[1][3], tz = M.m[2][3];
    inv.m[0][3] = -(inv.m[0][0] * tx + inv.m[0][1] * ty + inv.m[0][2] * tz);
    inv.m[1][3] = -(inv.m[1][0] * tx + inv.m[1][1] * ty + inv.m[1][2] * tz);
    inv.m[2][3] = -(inv.m[2][0] * tx + inv.m[2][1] * ty + inv.m[2][2] * tz);
    return inv;
}

struct Vec3 { float x, y, z; };

inline Vec3 vecSub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

inline Vec3 vecCross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}

inline float vecDot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline Vec3 vecNormalize(const Vec3& a) {
    float len = std::sqrt(vecDot(a, a));
    if (len < 1e-8f) return {0, 0, 0};
    return {a.x / len, a.y / len, a.z / len};
}

// ==== normalToView ====
// 法向变换：M 的逆转置（处理非均匀缩放）→ V → 单位化
inline Vec3 normalToView(const Vec3& n, const Matrix4& M, const Matrix4& V) {
    float a00 = M.m[0][0], a01 = M.m[0][1], a02 = M.m[0][2];
    float a10 = M.m[1][0], a11 = M.m[1][1], a12 = M.m[1][2];
    float a20 = M.m[2][0], a21 = M.m[2][1], a22 = M.m[2][2];

    float det = a00 * (a11 * a22 - a12 * a21)
              - a01 * (a10 * a22 - a12 * a20)
              + a02 * (a10 * a21 - a11 * a20);
    if (std::fabs(det) < 1e-12f) return vecNormalize(n);

    // A^{-T} = 余子式矩阵 / det
    float c00 =  (a11 * a22 - a12 * a21);
    float c01 = -(a10 * a22 - a12 * a20);
    float c02 =  (a10 * a21 - a11 * a20);
    float c10 = -(a01 * a22 - a02 * a21);
    float c11 =  (a00 * a22 - a02 * a20);
    float c12 = -(a00 * a21 - a01 * a20);
    float c20 =  (a01 * a12 - a02 * a11);
    float c21 = -(a00 * a12 - a02 * a10);
    float c22 =  (a00 * a11 - a01 * a10);

    Vec3 w = {
        (c00 * n.x + c01 * n.y + c02 * n.z) / det,
        (c10 * n.x + c11 * n.y + c12 * n.z) / det,
        (c20 * n.x + c21 * n.y + c22 * n.z) / det
    };
    Vec3 r = {
        V.m[0][0] * w.x + V.m[0][1] * w.y + V.m[0][2] * w.z,
        V.m[1][0] * w.x + V.m[1][1] * w.y + V.m[1][2] * w.z,
        V.m[2][0] * w.x + V.m[2][1] * w.y + V.m[2][2] * w.z
    };
    return vecNormalize(r);
}

//look-at矩阵
inline Matrix4 buildLookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
    Vec3 f = vecNormalize(vecSub(target, eye));//前
    Vec3 s = vecNormalize(vecCross(f, up));//右
    Vec3 u = vecCross(s, f);//上

    Matrix4 V = matIdentity();
    V.m[0][0] = s.x; V.m[0][1] = s.y; V.m[0][2] = s.z; V.m[0][3] = -vecDot(s, eye);
    V.m[1][0] = u.x; V.m[1][1] = u.y; V.m[1][2] = u.z; V.m[1][3] = -vecDot(u, eye);
    V.m[2][0] = -f.x; V.m[2][1] = -f.y; V.m[2][2] = -f.z; V.m[2][3] = vecDot(f, eye);
    return V;
}

//轨道相机
inline Matrix4 buildOrbitView(float yaw, float pitch, float radius,
                              const my_homogeneous_point& target) {
    Vec3 eye;
    eye.x = target.x + radius * std::sin(yaw) * std::cos(pitch);
    eye.y = target.y + radius * std::sin(pitch);
    eye.z = target.z + radius * std::cos(yaw) * std::cos(pitch);
    Vec3 t = {target.x, target.y, target.z};
    Vec3 up = {0, 1, 0};
    return buildLookAt(eye, t, up);
}
