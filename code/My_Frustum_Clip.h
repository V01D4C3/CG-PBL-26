//背面剔除、六平面裁剪
#pragma once
#include "My_Model3D.h"
#include <vector>

//背面剔除，perspective=1用透视判据，0用平行判据
//outwardNormals=false：课程立方体的绕序让法向朝里，点乘<0为背面
//outwardNormals=true ：标准 OBJ 的绕序让法向朝外，点乘>0为背面
inline bool isBackface(const std::vector<my_homogeneous_point>& verts, const Face& face,
                       bool perspective, bool outwardNormals = false) {
    if (face.vIndices.size() < 3) return false;
    my_homogeneous_point v0 = verts[face.vIndices[0]];
    my_homogeneous_point v1 = verts[face.vIndices[1]];
    my_homogeneous_point v2 = verts[face.vIndices[2]];

    float ax = v1.x - v0.x, ay = v1.y - v0.y, az = v1.z - v0.z;
    float bx = v2.x - v0.x, by = v2.y - v0.y, bz = v2.z - v0.z;
    //叉乘求法向量
    float nx = ay * bz - az * by;
    float ny = az * bx - ax * bz;
    float nz = ax * by - ay * bx;

    float dotProduct;
    if (perspective) {
        dotProduct = nx * v0.x + ny * v0.y + nz * v0.z;//面指向相机就是-p
    } else {
        dotProduct = -nz;//平行视线固定(0,0,1)
    }
    return outwardNormals ? (dotProduct > 0) : (dotProduct < 0);
}

//平面ax+by+cz+d=0，大于等于0是内侧
struct Plane {
    float a, b, c, d;
};

//点在平面哪一侧
inline float planeDistance(const Plane& pl, const my_homogeneous_point& p) {
    return pl.a * p.x + pl.b * p.y + pl.c * p.z + pl.d;
}

//按比例求交点
inline my_homogeneous_point lerpPoint(const my_homogeneous_point& p0,
                                      const my_homogeneous_point& p1, float t) {
    return my_homogeneous_point(
        p0.x + t * (p1.x - p0.x),
        p0.y + t * (p1.y - p0.y),
        p0.z + t * (p1.z - p0.z),
        p0.w + t * (p1.w - p0.w));
}

//用一个平面裁剪多边形
inline std::vector<my_homogeneous_point> clipAgainstPlane(
        const std::vector<my_homogeneous_point>& poly, const Plane& pl) {
    std::vector<my_homogeneous_point> out;
    int n = (int)poly.size();
    if (n == 0) return out;

    for (int i = 0; i < n; ++i) {
        const my_homogeneous_point& cur = poly[i];
        const my_homogeneous_point& nxt = poly[(i + 1) % n];//首尾相连

        float dCur = planeDistance(pl, cur);
        float dNxt = planeDistance(pl, nxt);
        bool  curIn = (dCur >= 0.0f);
        bool  nxtIn = (dNxt >= 0.0f);

        if (curIn) out.push_back(cur);//当前点在内
        if (curIn != nxtIn) {//边穿过平面
            float t = dCur / (dCur - dNxt);
            out.push_back(lerpPoint(cur, nxt, t));
        }
    }
    return out;
}

//依次裁六个平面
inline std::vector<my_homogeneous_point> clipAgainstPlanes(
        const std::vector<my_homogeneous_point>& poly, const std::vector<Plane>& planes) {
    std::vector<my_homogeneous_point> result = poly;
    for (const Plane& pl : planes) {
        result = clipAgainstPlane(result, pl);
        if (result.size() < 3) return result;
    }
    return result;
}

//------------------------------------------------------------
//快速裁剪：栈缓冲区 + 只裁“本面确实跨越”的平面
//每帧要处理 3 万多个面，原来的版本每个面都要 new 好几个 vector，
//这里把分配全部去掉（bufA/bufB 由调用方在循环外定义）。
//------------------------------------------------------------

//用一个平面裁剪，输入输出分开，返回顶点数
inline int clipOnePlane(const my_homogeneous_point* in, int n, const Plane& pl,
                        my_homogeneous_point* out) {
    if (n <= 0) return 0;
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const my_homogeneous_point& cur = in[i];
        const my_homogeneous_point& nxt = in[(i + 1) % n];

        float dCur = planeDistance(pl, cur);
        float dNxt = planeDistance(pl, nxt);
        bool curIn = (dCur >= 0.0f);
        bool nxtIn = (dNxt >= 0.0f);

        if (curIn) out[m++] = cur;
        if (curIn != nxtIn) {
            float t = dCur / (dCur - dNxt);
            out[m++] = lerpPoint(cur, nxt, t);
        }
    }
    return m;
}

//用 planes[0..planeCount) 依次裁剪。
//返回结果指针（可能指向 src，也可能指向 bufA/bufB），outCount 是顶点数。
//返回 nullptr 表示裁剪后不足 3 个顶点。
inline const my_homogeneous_point* clipAgainstPlanesFast(
        const my_homogeneous_point* src, int n,
        const Plane* planes, int planeCount,
        my_homogeneous_point* bufA, my_homogeneous_point* bufB,
        int capacity, int& outCount) {
    outCount = 0;
    if (n < 3) return nullptr;
    //每个平面最多让顶点数 +1，先确保缓冲区够用
    if (n + planeCount > capacity) return nullptr;

    if (planeCount == 0) {
        outCount = n;
        return src;
    }

    const my_homogeneous_point* in = src;
    my_homogeneous_point* out = bufA;
    int count = n;

    for (int p = 0; p < planeCount; ++p) {
        int m = clipOnePlane(in, count, planes[p], out);
        if (m < 3) return nullptr;
        in = out;
        out = (out == bufA) ? bufB : bufA;
        count = m;
    }

    outCount = count;
    return in;
}

// 带法向和 UV 的顶点：裁剪交点用同一个 t 插值位置、法向、UV。
// UV 必须跟着一起插；只补位置、UV 不补，切口处的纹理就会错位/拉伸。
struct VertexPN {
    my_homogeneous_point p;
    my_homogeneous_point n;
    my_homogeneous_point uv;
};

inline int clipOnePlanePN(const VertexPN* in, int n, const Plane& pl,
                          VertexPN* out, int maxOut) {
    if (n <= 0) return 0;
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const VertexPN& a = in[i];
        const VertexPN& b = in[(i + 1) % n];
        float da = planeDistance(pl, a.p);
        float db = planeDistance(pl, b.p);
        bool ina = da >= 0.0f;
        bool inb = db >= 0.0f;

        if (ina && m < maxOut) out[m++] = a;
        if (ina != inb) {
            float t = da / (da - db);
            VertexPN v;
            v.p.x = a.p.x + t * (b.p.x - a.p.x);
            v.p.y = a.p.y + t * (b.p.y - a.p.y);
            v.p.z = a.p.z + t * (b.p.z - a.p.z);
            v.p.w = 1.0f;
            v.n.x = a.n.x + t * (b.n.x - a.n.x);
            v.n.y = a.n.y + t * (b.n.y - a.n.y);
            v.n.z = a.n.z + t * (b.n.z - a.n.z);
            v.n.w = 0.0f;
            v.uv.x = a.uv.x + t * (b.uv.x - a.uv.x);
            v.uv.y = a.uv.y + t * (b.uv.y - a.uv.y);
            v.uv.z = 0.0f;
            v.uv.w = 0.0f;
            if (m < maxOut) out[m++] = v;
        }
    }
    return m;
}

inline const VertexPN* clipAgainstPlanesFastPN(
        const VertexPN* in, int n, const Plane* planes, int planeCount,
        VertexPN* bufA, VertexPN* bufB, int maxOut, int& outCount) {
    const VertexPN* src = in;
    VertexPN* dst = bufA;
    int count = n;
    for (int c = 0; c < planeCount; ++c) {
        int m = clipOnePlanePN(src, count, planes[c], dst, maxOut);
        if (m < 3) { outCount = 0; return nullptr; }
        src = dst;
        dst = (dst == bufA) ? bufB : bufA;
        count = m;
    }
    outCount = count;
    return src;
}

//透视视景体六平面
inline std::vector<Plane> buildPerspectiveFrustum(
        float nearZ, float farZ, float tanHalf, float aspect) {
    float tanW = tanHalf * aspect;
    std::vector<Plane> planes;
    planes.push_back({ 0,  0, -1, -nearZ});//近
    planes.push_back({ 0,  0,  1,  farZ});//远
    planes.push_back({ 1,  0, -tanW, 0});//左
    planes.push_back({-1,  0, -tanW, 0});//右
    planes.push_back({ 0,  1, -tanHalf, 0});//下
    planes.push_back({ 0, -1, -tanHalf, 0});//上
    return planes;
}

//平行视景体是一个长方体
inline std::vector<Plane> buildParallelFrustum(
        float nearZ, float farZ, float halfW, float halfH) {
    std::vector<Plane> planes;
    planes.push_back({ 0,  0, -1, -nearZ});//近
    planes.push_back({ 0,  0,  1,  farZ});//远
    planes.push_back({ 1,  0,  0,  halfW});//左
    planes.push_back({-1,  0,  0,  halfW});//右
    planes.push_back({ 0,  1,  0,  halfH});//下
    planes.push_back({ 0, -1,  0,  halfH});//上
    return planes;
}
