//OBJ 文件加载模块
//职责：读文件 -> 解析 v/vt/vn/f -> 解析角点索引（含负索引）-> 组织成 Model3D
//      -> 计算面法向与颜色 -> 平移到原点并缩放到统一半径
//约定：所有索引在解析过程中立刻转成 0 基；负索引按“读到此面时已出现的元素个数”换算。
#pragma once
#include "My_Model3D.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

//一个面的一个角：位置/纹理/法线索引，-1 表示该项不存在
struct ObjCorner {
    int v;
    int vt;
    int vn;
};

//加载报告：用于控制台日志、实验记录和错误定位
struct ObjLoadReport {
    bool ok = false;
    std::string path;
    std::string error;

    int vRead = 0;          //文件中 v 行数
    int vtRead = 0;         //文件中 vt 行数
    int vnRead = 0;         //文件中 vn 行数
    int fRead = 0;          //文件中 f 行数
    int facesKept = 0;      //最终保留的面数
    int facesDegenerate = 0;//退化面（面积≈0）数
    int facesBadIndex = 0;  //索引越界/角点语法错误而丢弃的面数
    int badLines = 0;       //无法解析的数据行数
    int firstBadLine = -1;  //第一个出错面的行号

    float rawMin[3] = {0, 0, 0};//归一化前的包围盒
    float rawMax[3] = {0, 0, 0};
    float center[3] = {0, 0, 0};//平移到原点的中心
    float sphereRadius = 1;     //归一化前包围球半径
    float normalizeScale = 1;   //统一缩放系数
    int verticesAfterNormalSplit = 0;  //按 (v,vn) 拆顶点后的顶点数；0=未拆

    double parseMs = 0;         //解析耗时
    double normalizeMs = 0;     //归一化耗时
};

//把 OBJ 的原始索引换成 0 基。
//positive：1 基绝对索引，直接 -1；
//negative：相对“当前已读到的该类型元素个数”，即 countSoFar + raw。
//注意 countSoFar 必须是读这一行时的计数，不能是文件读完之后的总数。
inline bool objResolveIndex(int raw, int countSoFar, int& zeroBased) {
    if (raw > 0) {
        zeroBased = raw - 1;
        return true;
    }
    if (raw < 0) {
        zeroBased = countSoFar + raw;
        return zeroBased >= 0;
    }
    return false; //0 在 OBJ 中非法
}

//解析 "v"、"v/vt"、"v//vn"、"v/vt/vn" 四种角点写法。
//vCount/vtCount/vnCount 必须是“解析到这一行时”已读入的数量。
inline bool objParseCorner(const std::string& token,
                           int vCount, int vtCount, int vnCount,
                           ObjCorner& c) {
    c.v = -1;
    c.vt = -1;
    c.vn = -1;

    int fields[3] = {0, 0, 0};
    bool has[3] = {false, false, false};

    int slot = 0;
    size_t start = 0;
    while (slot < 3) {
        size_t slash = token.find('/', start);
        std::string part = (slash == std::string::npos)
                               ? token.substr(start)
                               : token.substr(start, slash - start);
        if (!part.empty()) {
            const char* begin = part.c_str();
            char* end = nullptr;
            long value = std::strtol(begin, &end, 10);
            if (end == begin || *end != '\0') return false;
            fields[slot] = static_cast<int>(value);
            has[slot] = true;
        }
        if (slash == std::string::npos) break;
        start = slash + 1;
        ++slot;
    }

    if (!has[0]) return false;
    if (!objResolveIndex(fields[0], vCount, c.v)) return false;
    if (has[1] && !objResolveIndex(fields[1], vtCount, c.vt)) return false;
    if (has[2] && !objResolveIndex(fields[2], vnCount, c.vn)) return false;
    return true;
}

//用前三个顶点叉乘求面法向；长度为 0 视为退化面。
//返回 false 表示面积近似为 0，是退化面。
inline bool objFaceNormal(const Model3D& m, const std::vector<int>& idx, float n[3]) {
    if (idx.size() < 3) return false;

    // 前三个顶点叉乘，和背面剔除用的是同一个算法；长度为 0 视为退化面
    const my_homogeneous_point& p0 = m.vertices[(size_t)idx[0]];
    const my_homogeneous_point& p1 = m.vertices[(size_t)idx[1]];
    const my_homogeneous_point& p2 = m.vertices[(size_t)idx[2]];

    float ax = p1.x - p0.x, ay = p1.y - p0.y, az = p1.z - p0.z;
    float bx = p2.x - p0.x, by = p2.y - p0.y, bz = p2.z - p0.z;

    float nx = ay * bz - az * by;
    float ny = az * bx - ax * bz;
    float nz = ax * by - ay * bx;
    float len = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (len < 1e-8f) return false;

    n[0] = nx / len;
    n[1] = ny / len;
    n[2] = nz / len;
    return true;
}

//读文件并组织 Model3D。成功返回 true，失败时 report.error 给出原因。
inline bool loadObjFile(const std::string& path, Model3D& out, ObjLoadReport& report,
                        bool useAuthoredNormals = false) {
    using Clock = std::chrono::high_resolution_clock;
    Clock::time_point t0 = Clock::now();

    report = ObjLoadReport();
    report.path = path;

    std::ifstream file(path.c_str());
    if (!file.is_open()) {
        report.error = "无法打开文件: " + path;
        return false;
    }

    out.vertices.clear();
    out.normals.clear();
    out.uvs.clear();
    out.faces.clear();
    out.edges.clear();
    out.vertices.reserve(32768);
    out.faces.reserve(65536);

    // vt 用于纹理坐标；vn 默认只做索引校验，需要时可按 (v,vn) 拆顶点后使用
    std::vector<my_homogeneous_point> texcoords;
    std::vector<my_homogeneous_point> normals;
    std::vector<Face> rawFaces;

    std::string line;
    int lineNo = 0;

    while (std::getline(file, line)) {
        ++lineNo;

        //兼容 Windows 的 CRLF
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        //去掉行内注释
        size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);

        std::istringstream ss(line);
        std::string tag;
        if (!(ss >> tag)) continue;

        if (tag == "v") {
            float x = 0, y = 0, z = 0, w = 1;
            if (!(ss >> x >> y >> z)) { ++report.badLines; continue; }
            ss >> w; //可选的第 4 个分量
            out.vertices.push_back(my_homogeneous_point(x, y, z, w));
        } else if (tag == "vt") {
            float u = 0, v = 0;
            if (!(ss >> u)) u = 0;
            if (!(ss >> v)) v = 0;
            texcoords.push_back(my_homogeneous_point(u, v, 0, 0));
        } else if (tag == "vn") {
            float x = 0, y = 0, z = 0;
            if (!(ss >> x >> y >> z)) { ++report.badLines; continue; }
            normals.push_back(my_homogeneous_point(x, y, z, 0));
        } else if (tag == "f") {
            ++report.fRead;

            //关键：这里取的是“读到此行时”的数量，负索引必须用它来换算
            const int vCountNow = static_cast<int>(out.vertices.size());
            const int vtCountNow = static_cast<int>(texcoords.size());
            const int vnCountNow = static_cast<int>(normals.size());

            std::vector<ObjCorner> corners;
            std::string token;
            bool syntaxBad = false;

            while (ss >> token) {
                ObjCorner c;
                if (!objParseCorner(token, vCountNow, vtCountNow, vnCountNow, c)) {
                    syntaxBad = true;
                    break;
                }
                corners.push_back(c);
            }

            if (syntaxBad || corners.size() < 3) {
                ++report.facesBadIndex;
                if (report.firstBadLine < 0) report.firstBadLine = lineNo;
                continue;
            }

            Face f;
            f.id = static_cast<int>(rawFaces.size());
            for (size_t i = 0; i < corners.size(); ++i) {
                f.vIndices.push_back(corners[i].v);
                f.vtIndices.push_back(corners[i].vt);
                f.vnIndices.push_back(corners[i].vn);
            }
            rawFaces.push_back(f);
        }
        //o/g/s/usemtl/mtllib 等行直接忽略
    }
    file.close();

    report.vRead = static_cast<int>(out.vertices.size());
    report.vtRead = static_cast<int>(texcoords.size());
    report.vnRead = static_cast<int>(normals.size());

    //全部读完后统一校验 + 计算法向/颜色。
    //这样正索引可以引用后面才出现的顶点（OBJ 允许），而负索引已经在读面时定死了。
    const int vTotal = static_cast<int>(out.vertices.size());
    const int vtTotal = static_cast<int>(texcoords.size());
    const int vnTotal = static_cast<int>(normals.size());

    out.faces.reserve(rawFaces.size());
    for (size_t i = 0; i < rawFaces.size(); ++i) {
        Face& f = rawFaces[i];
        bool bad = false;

        for (size_t j = 0; j < f.vIndices.size(); ++j) {
            int vi = f.vIndices[j];
            if (vi < 0 || vi >= vTotal) { bad = true; break; }
        }
        if (!bad) {
            for (size_t j = 0; j < f.vtIndices.size(); ++j) {
                int ti = f.vtIndices[j];
                if (ti < -1 || ti >= vtTotal) { bad = true; break; }
            }
        }
        if (!bad) {
            for (size_t j = 0; j < f.vnIndices.size(); ++j) {
                int ni = f.vnIndices[j];
                if (ni < -1 || ni >= vnTotal) { bad = true; break; }
            }
        }

        if (bad) {
            ++report.facesBadIndex;
            continue;
        }

        float n[3] = {0, 0, 1};
        if (!objFaceNormal(out, f.vIndices, n)) {
            ++report.facesDegenerate;
            continue;
        }

        // 不使用光照，统一面颜色；形状靠线框或轮廓观察
        f.color[0] = 0.72f;
        f.color[1] = 0.74f;
        f.color[2] = 0.78f;
        f.id = static_cast<int>(out.faces.size());
        out.faces.push_back(f);
    }

    report.facesKept = static_cast<int>(out.faces.size());

    if (out.vertices.empty() || out.faces.empty()) {
        report.error = "文件中没有可用的顶点或面";
        return false;
    }

    // 每顶点法向：相邻面法向累加后单位化（torus 没有 vn，用平均法向）
    out.normals.assign(out.vertices.size(), my_homogeneous_point(0, 0, 0, 0));
    for (const Face& f : out.faces) {
        float fn[3] = {0, 0, 1};
        if (!objFaceNormal(out, f.vIndices, fn)) continue;
        for (int idx : f.vIndices) {
            if (idx < 0 || idx >= (int)out.normals.size()) continue;
            out.normals[(size_t)idx].x += fn[0];
            out.normals[(size_t)idx].y += fn[1];
            out.normals[(size_t)idx].z += fn[2];
        }
    }
    for (auto& n : out.normals) {
        float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        if (len > 1e-12f) {
            n.x /= len; n.y /= len; n.z /= len; n.w = 0.0f;
        } else {
            n.x = 0.0f; n.y = 0.0f; n.z = 1.0f; n.w = 0.0f;
        }
    }

    // 可选：使用 OBJ 自带的 vn，按 (v, vn) 拆顶点。
    // 硬表面（如保险箱）的每个面角法向可能不同；如果仍把相邻面法向
    // 平均到共享顶点上，平面会被插值成圆滑曲面，Phong 高光会出现假峰。
    // 拆顶点后同一位置可以保留多个法向，渲染器仍只用“每顶点法向”，
    // 不需要改着色/光栅管线。
    if (useAuthoredNormals) {
        std::vector<my_homogeneous_point> oldVertices = out.vertices;
        std::vector<my_homogeneous_point> oldNormals = out.normals;
        std::vector<my_homogeneous_point> newVertices;
        std::vector<my_homogeneous_point> newNormals;
        std::map<std::pair<int, int>, int> cornerToVertex;
        for (Face& f : out.faces) {
            for (size_t j = 0; j < f.vIndices.size(); ++j) {
                int vi = f.vIndices[j];
                int ni = (j < f.vnIndices.size()) ? f.vnIndices[j] : -1;
                bool hasVn = (ni >= 0 && ni < vnTotal);
                std::pair<int, int> key(vi, hasVn ? ni : -1);
                std::map<std::pair<int, int>, int>::iterator it = cornerToVertex.find(key);
                int newIndex;
                if (it == cornerToVertex.end()) {
                    newIndex = static_cast<int>(newVertices.size());
                    cornerToVertex[key] = newIndex;
                    newVertices.push_back(oldVertices[vi]);
                    if (hasVn) {
                        my_homogeneous_point n = normals[(size_t)ni];
                        float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
                        if (len > 1e-12f) {
                            n.x /= len; n.y /= len; n.z /= len; n.w = 0.0f;
                        } else {
                            n = oldNormals[(size_t)vi];
                        }
                        newNormals.push_back(n);
                    } else {
                        newNormals.push_back(oldNormals[(size_t)vi]);
                    }
                } else {
                    newIndex = it->second;
                }
                f.vIndices[j] = newIndex;
            }
            // 法向已经写进 out.normals（每顶点一个），不再按角点引用 vn。
            f.vnIndices.assign(f.vIndices.size(), -1);
        }
        report.verticesAfterNormalSplit = static_cast<int>(newVertices.size());
        out.vertices.swap(newVertices);
        out.normals.swap(newNormals);
    }

    // 纹理坐标：有 vt 就原样复制（Face.vtIndices 按角点索引它）；
    // torus 没有 vt，用柱面参数化生成：u 绕 Z 一圈，v 沿高度。
    // 注意 u 在 ±π 处有接缝；以后贴图时可在接缝按面拆顶点，或采样时对 u 做 wrap。
    out.uvs = texcoords;
    if (out.uvs.empty()) {
        float zmin = 1e30f, zmax = -1e30f;
        for (const auto& p : out.vertices) {
            if (p.z < zmin) zmin = p.z;
            if (p.z > zmax) zmax = p.z;
        }
        float zspan = (zmax - zmin > 1e-8f) ? (zmax - zmin) : 1.0f;
        for (const auto& p : out.vertices) {
            float u = std::atan2(p.y, p.x) / (2.0f * 3.14159265358979f) + 0.5f;
            float v = (p.z - zmin) / zspan;
            out.uvs.push_back(my_homogeneous_point(u, v, 0.0f, 0.0f));
        }
    }

    Clock::time_point t1 = Clock::now();
    report.parseMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    report.ok = true;
    return true;
}

//求模型包围盒
inline void computeModelBounds(const Model3D& m, float mn[3], float mx[3]) {
    mn[0] = mn[1] = mn[2] = 1e30f;
    mx[0] = mx[1] = mx[2] = -1e30f;
    for (size_t i = 0; i < m.vertices.size(); ++i) {
        const my_homogeneous_point& p = m.vertices[i];
        if (p.x < mn[0]) mn[0] = p.x;
        if (p.y < mn[1]) mn[1] = p.y;
        if (p.z < mn[2]) mn[2] = p.z;
        if (p.x > mx[0]) mx[0] = p.x;
        if (p.y > mx[1]) mx[1] = p.y;
        if (p.z > mx[2]) mx[2] = p.z;
    }
    if (m.vertices.empty()) {
        mn[0] = mn[1] = mn[2] = 0;
        mx[0] = mx[1] = mx[2] = 0;
    }
}

//把模型包围盒中心平移到原点，并把包围球半径缩放到 targetRadius。
//这样轨道相机默认参数（半径、近远平面）不用跟着模型原始尺寸改。
inline void normalizeModelToRadius(Model3D& m, float targetRadius, ObjLoadReport& report) {
    using Clock = std::chrono::high_resolution_clock;
    Clock::time_point t0 = Clock::now();

    float mn[3], mx[3];
    computeModelBounds(m, mn, mx);
    for (int i = 0; i < 3; ++i) {
        report.rawMin[i] = mn[i];
        report.rawMax[i] = mx[i];
        report.center[i] = 0.5f * (mn[i] + mx[i]);
    }

    float dx = mx[0] - mn[0];
    float dy = mx[1] - mn[1];
    float dz = mx[2] - mn[2];
    float radius = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
    if (radius < 1e-8f) radius = 1.0f;

    float s = targetRadius / radius;
    report.sphereRadius = radius;
    report.normalizeScale = s;

    for (size_t i = 0; i < m.vertices.size(); ++i) {
        my_homogeneous_point& p = m.vertices[i];
        p.x = (p.x - report.center[0]) * s;
        p.y = (p.y - report.center[1]) * s;
        p.z = (p.z - report.center[2]) * s;
    }

    computeModelBounds(m, m.boundsMin, m.boundsMax);

    Clock::time_point t1 = Clock::now();
    report.normalizeMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
}

//控制台日志：加载器到底读到了什么
inline void printObjReport(const ObjLoadReport& r) {
    std::cout << "[OBJ] file        : " << r.path << "\n";
    std::cout << "[OBJ] v/vt/vn/f   : " << r.vRead << " / " << r.vtRead << " / "
              << r.vnRead << " / " << r.fRead << "\n";
    std::cout << "[OBJ] faces kept  : " << r.facesKept
              << "  degenerate=" << r.facesDegenerate
              << "  badIndex=" << r.facesBadIndex;
    if (r.firstBadLine > 0) std::cout << "  firstBadLine=" << r.firstBadLine;
    std::cout << "\n";
    std::cout << "[OBJ] raw bbox    : min=(" << r.rawMin[0] << ", " << r.rawMin[1] << ", "
              << r.rawMin[2] << ")  max=(" << r.rawMax[0] << ", " << r.rawMax[1] << ", "
              << r.rawMax[2] << ")\n";
    std::cout << "[OBJ] center/scale: center=(" << r.center[0] << ", " << r.center[1] << ", "
              << r.center[2] << ")  R=" << r.sphereRadius
              << "  scale=" << r.normalizeScale << "\n";
    std::cout << "[OBJ] time        : parse=" << r.parseMs
              << " ms  normalize=" << r.normalizeMs << " ms\n";
}
