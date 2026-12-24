#ifndef CLIP_UTILS_H
#define CLIP_UTILS_H

#include "GLUT.H"
#include <cmath>
#include <iostream>

struct Point {
    float x, y;
    Point(float _x = 0.0f, float _y = 0.0f) : x(_x), y(_y) {}
};

struct Window {
    float xmin, xmax, ymin, ymax;
};

inline bool clipLine(Point& A, Point& B, const Window& W) {
    //计算dx，dy
    float dx = B.x - A.x;
    float dy = B.y - A.y;
    //计算p，q
    float p[4] = { -dx, dx, -dy, dy };
    float q[4] = { A.x - W.xmin, W.xmax - A.x, A.y - W.ymin, W.ymax - A.y };

    //t属于[0, 1]
    float t_enter = 0.0f;
    float t_exit = 1.0f;

    for (int i = 0; i < 4; i++) {
        if (p[i] == 0.0f) {
            //p=0,q<0, 0t<q恒不成立
            if (q[i] < 0.0f) return false;
        } else {
            float t = q[i] / p[i];
            if (p[i] < 0.0f) {
                if (t > t_enter) t_enter = t;
            } else {
                if (t < t_exit) t_exit = t;
            }
        }
    }

    if (t_enter >= t_exit) return false;//此处修改了符号

    //计算裁剪后的新坐标

    //原始坐标
    float old_ax = A.x;
    float old_ay = A.y;

    //新坐标
    A.x = old_ax + t_enter * dx;
    A.y = old_ay + t_enter * dy;
    B.x = old_ax + t_exit * dx;
    B.y = old_ay + t_exit * dy;

    return true;
}

//Bresenham
inline void Bresenham(const Point& A, const Point& B) {
    int x0 = std::round(A.x);
    int y0 = std::round(A.y);
    int x1 = std::round(B.x);
    int y1 = std::round(B.y);

    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    glBegin(GL_POINTS);
    while (true) {
        // cout << x0 << "," << y0 << endl;
        glVertex2i(x0, y0);
        
        if (x0 == x1 && y0 == y1) break;

        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
    glEnd();
}

inline void drawWindowBorder(const Window& W) {
    glColor3f(0.5f, 0.5f, 0.5f);
    Bresenham(Point(W.xmin, W.ymin), Point(W.xmax, W.ymin));
    Bresenham(Point(W.xmax, W.ymin), Point(W.xmax, W.ymax));
    Bresenham(Point(W.xmax, W.ymax), Point(W.xmin, W.ymax));
    Bresenham(Point(W.xmin, W.ymax), Point(W.xmin, W.ymin));
}

#endif