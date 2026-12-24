// 张量积曲面：双三次 Bézier、双三次 B 样条、采样网格与三角索引
// 网格规则：u 分 nu 段、v 分 nv 段 → (nu+1)(nv+1) 顶点，2·nu·nv 三角形。
// 顶点编号 k(i,j) = i·(nv+1) + j；每个格子拆 (a,b,c) 与 (a,c,d)，绕序一致。
#pragma once

#include "My_Bezier.h"
#include "My_BSpline.h"
#include "My_Model3D.h"

#include <functional>
#include <vector>

// 一行日志，报告里要贴“首格/末格”的索引
struct MeshStats {
    int vertexCount = 0;
    int cellCount = 0;
    int triCount = 0;
    int first[4] = {0, 0, 0, 0};  // a,b,c,d
    int last[4] = {0, 0, 0, 0};
};

// 双三次 Bézier 曲面：两个方向各做一次 Bernstein 加权
inline my_homogeneous_point evalBezierSurface(
        const std::vector<my_homogeneous_point>& net,
        int ncu, int ncv, float u, float v) {
    std::vector<double> Bu, Bv;
    bernsteinAll(ncu, u, Bu);
    bernsteinAll(ncv, v, Bv);

    my_homogeneous_point r(0, 0, 0, 1);
    int cols = ncv + 1;
    for (int i = 0; i <= ncu; ++i) {
        for (int j = 0; j <= ncv; ++j) {
            double w = Bu[(size_t)i] * Bv[(size_t)j];
            const my_homogeneous_point& p = net[(size_t)(i * cols + j)];
            r.x += (float)(w * p.x);
            r.y += (float)(w * p.y);
            r.z += (float)(w * p.z);
        }
    }
    return r;
}

// 双三次 B 样条曲面：两个方向各算一次 Cox–de Boor 基函数
inline my_homogeneous_point evalBSplineSurface(
        const std::vector<my_homogeneous_point>& net,
        int ncu, int ncv, int pu, int pv,
        const std::vector<float>& U, const std::vector<float>& V,
        float u, float v) {
    std::vector<float> Nu, Nv;
    bsplineBasis(ncu, pu, U, u, Nu);
    bsplineBasis(ncv, pv, V, v, Nv);

    my_homogeneous_point r(0, 0, 0, 1);
    int cols = ncv + 1;
    for (int i = 0; i <= ncu; ++i) {
        for (int j = 0; j <= ncv; ++j) {
            float w = Nu[(size_t)i] * Nv[(size_t)j];
            const my_homogeneous_point& p = net[(size_t)(i * cols + j)];
            r.x += w * p.x;
            r.y += w * p.y;
            r.z += w * p.z;
        }
    }
    return r;
}

// 用求值函数生成三角网格。
// eval(u,v) 返回模型空间点；nu/nv 是参数域细分区间数（含端点采样）。
inline Model3D buildParametricMesh(
        const std::function<my_homogeneous_point(float, float)>& eval,
        int nu, int nv, const float color[3], MeshStats* stats) {
    if (nu < 1) nu = 1;
    if (nv < 1) nv = 1;

    Model3D mesh;
    const int cols = nv + 1;
    const int rows = nu + 1;
    mesh.vertices.reserve((size_t)rows * cols);

    for (int i = 0; i <= nu; ++i) {
        for (int j = 0; j <= nv; ++j) {
            mesh.vertices.push_back(eval((float)i / (float)nu, (float)j / (float)nv));
        }
    }

    mesh.faces.reserve((size_t)(2 * nu * nv));
    for (int i = 0; i < nu; ++i) {
        for (int j = 0; j < nv; ++j) {
            int a = i * cols + j;
            int b = (i + 1) * cols + j;
            int c = (i + 1) * cols + j + 1;
            int d = i * cols + j + 1;

            Face f1;
            f1.id = (int)mesh.faces.size();
            f1.vIndices = {a, b, c};
            f1.vtIndices.assign(3, -1);
            f1.vnIndices.assign(3, -1);
            for (int k = 0; k < 3; ++k) f1.color[k] = color[k];
            mesh.faces.push_back(f1);

            Face f2;
            f2.id = (int)mesh.faces.size();
            f2.vIndices = {a, c, d};
            f2.vtIndices.assign(3, -1);
            f2.vnIndices.assign(3, -1);
            for (int k = 0; k < 3; ++k) f2.color[k] = color[k];
            mesh.faces.push_back(f2);
        }
    }

    // 记录首格、末格的四个角索引，报告里直接引用
    if (stats) {
        stats->vertexCount = (int)mesh.vertices.size();
        stats->cellCount = nu * nv;
        stats->triCount = (int)mesh.faces.size();
        stats->first[0] = 0;
        stats->first[1] = cols;
        stats->first[2] = cols + 1;
        stats->first[3] = 1;
        int li = nu - 1, lj = nv - 1;
        stats->last[0] = li * cols + lj;
        stats->last[1] = (li + 1) * cols + lj;
        stats->last[2] = (li + 1) * cols + lj + 1;
        stats->last[3] = li * cols + lj + 1;
    }

    // 包围盒
    if (!mesh.vertices.empty()) {
        mesh.boundsMin[0] = mesh.boundsMin[1] = mesh.boundsMin[2] = 1e30f;
        mesh.boundsMax[0] = mesh.boundsMax[1] = mesh.boundsMax[2] = -1e30f;
        for (const auto& p : mesh.vertices) {
            if (p.x < mesh.boundsMin[0]) mesh.boundsMin[0] = p.x;
            if (p.y < mesh.boundsMin[1]) mesh.boundsMin[1] = p.y;
            if (p.z < mesh.boundsMin[2]) mesh.boundsMin[2] = p.z;
            if (p.x > mesh.boundsMax[0]) mesh.boundsMax[0] = p.x;
            if (p.y > mesh.boundsMax[1]) mesh.boundsMax[1] = p.y;
            if (p.z > mesh.boundsMax[2]) mesh.boundsMax[2] = p.z;
        }
    }

    return mesh;
}
