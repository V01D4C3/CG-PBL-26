//数据层：齐次点、面、边、模型
#pragma once
#include <vector>

//裁剪后一个多边形最多保留的顶点数（原始顶点数 + 6 个裁剪平面各新增 1 个）
const int MAX_POLY_VERTS = 64;

struct my_homogeneous_point {
    float x, y, z, w;
    my_homogeneous_point(float _x = 0, float _y = 0, float _z = 0, float _w = 1)
        : x(_x), y(_y), z(_z), w(_w) {}
};

struct Face {
    int id;                      //面编号
    std::vector<int> vIndices;   //位置索引（0基）
    std::vector<int> vtIndices;  //纹理坐标索引（0基，-1表示该角没有vt）
    std::vector<int> vnIndices;  //法线索引（0基，-1表示该角没有vn）
    float color[3];              //颜色
};

struct Edge { int v0, v1; };

struct Model3D {
    std::vector<my_homogeneous_point> vertices;
    std::vector<my_homogeneous_point> normals;   // 每顶点法向（w=0）
    std::vector<my_homogeneous_point> uvs;       // 纹理坐标（u,v,0,0）
    std::vector<Face> faces;
    std::vector<Edge> edges;

    //绕序约定：false = 法向朝模型内部（Lesson7 的立方体）
    //          true  = 法向朝模型外部（标准 OBJ）
    //isBackface 用它来决定点乘的符号
    bool outwardNormals = false;

    //包围盒（加载并归一化之后）
    float boundsMin[3] = {0, 0, 0};
    float boundsMax[3] = {0, 0, 0};
};

extern Model3D model;
void initScene();
