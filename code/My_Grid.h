#pragma once
#include <vector>

// 一条地面格子线：只看平面，y 统一为 0
struct GridSegment {
    float x1, z1;   // 起点
    float x2, z2;   // 终点
};

// 生成 7 列 × 4 行的地面格线。
//
// 约定：
//   房间是 7 × 4 个单位，x ∈ [0,7]，z ∈ [0,4]；
//   竖线：x = 0..7，共 8 条，z 从 0 到 4；
//   横线：z = 0..4，共 5 条，x 从 0 到 7。
//
// TODO(user): 清空 segs，然后用两个循环生成：
//   8 条竖线 + 5 条横线，一共 13 条 GridSegment。
//   不要在这里写渲染、OpenGL、纹理或四边形厚度。
inline void buildGridSegments(std::vector<GridSegment>& segs) {
    segs.clear();

    // 8 条竖线：x 固定，从 (x, 0) 到 (x, 4)
    for (int col = 0; col <= 7; ++col) {
        GridSegment g;
        g.x1 = (float)col;
        g.z1 = 0.0f;
        g.x2 = (float)col;
        g.z2 = 4.0f;
        segs.push_back(g);
    }

    // 5 条横线：z 固定，从 (0, z) 到 (7, z)
    for (int row = 0; row <= 4; ++row) {
        GridSegment g;
        g.x1 = 0.0f;
        g.z1 = (float)row;
        g.x2 = 7.0f;
        g.z2 = (float)row;
        segs.push_back(g);
    }
}
