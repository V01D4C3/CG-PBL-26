//投影：透视、平行、深度键
#pragma once
#include "My_Model3D.h"
#include <cmath>

//透视投影，d是投影面位置
inline my_homogeneous_point applyProjection(const my_homogeneous_point& p_view, float d) {
    my_homogeneous_point p_clip;
    p_clip.x = p_view.x;
    p_clip.y = p_view.y;
    p_clip.z = p_view.z;
    p_clip.w = -p_view.z / (-d);//齐次w
    my_homogeneous_point p_ndc;
    p_ndc.x = p_clip.x / p_clip.w;
    p_ndc.y = p_clip.y / p_clip.w;
    p_ndc.z = 1.0f / p_clip.w;//深度键1/w
    p_ndc.w = 1.0f;
    return p_ndc;
}

//平行投影
inline my_homogeneous_point applyParallelProjection(const my_homogeneous_point& p_view,
                                                    float halfW, float halfH) {
    my_homogeneous_point p_ndc;
    p_ndc.x = p_view.x / halfW;
    p_ndc.y = p_view.y / halfH;
    p_ndc.z = p_view.z;//深度键直接用z
    p_ndc.w = 1.0f;
    return p_ndc;
}

//按模式选择投影
inline my_homogeneous_point projectPoint(const my_homogeneous_point& p_view,
                                         bool perspective,
                                         float d, float halfW, float halfH) {
    if (perspective) return applyProjection(p_view, d);
    return applyParallelProjection(p_view, halfW, halfH);
}
