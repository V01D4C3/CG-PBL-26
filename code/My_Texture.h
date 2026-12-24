// 纹理：PPM 加载、sRGB 解码、最近邻/双线性采样
// 约定：v=0 是底行；Texture 内部 row 0 也存底行，所以 PPM 读入时上下翻转。
#pragma once
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

struct Texture {
    int w = 0;
    int h = 0;
    std::vector<float> rgb;   // 线性 RGB，3 个 float / 纹素

    bool valid() const { return w > 0 && h > 0 && (int)rgb.size() == w * h * 3; }
};

// 8 位 sRGB 分量 → 线性 [0,1]
inline float srgbToLinear(float c) {
    if (c <= 0.04045f) return c / 12.92f;
    return std::pow((c + 0.055f) / 1.055f, 2.4f);
}

// PPM 头里的一个 token；跳过空白和 # 注释
inline bool ppmToken(FILE* f, std::string& out) {
    out.clear();
    int c = std::fgetc(f);
    while (c != EOF) {
        if (c == '#') {
            while (c != EOF && c != '\n') c = std::fgetc(f);
        } else if (std::isspace(c)) {
            c = std::fgetc(f);
        } else {
            break;
        }
    }
    if (c == EOF) return false;
    while (c != EOF && !std::isspace(c) && c != '#') {
        out.push_back((char)c);
        c = std::fgetc(f);
    }
    // Windows 检出时文本文件可能从 LF 变成 CRLF；把 CRLF 当成一个换行吃掉，
    // 否则 P6 的最大值后面会多留下一个 '\n'，被误当成第一个像素字节。
    if (c == '\r') {
        int next = std::fgetc(f);
        if (next != '\n' && next != EOF) std::ungetc(next, f);
    }
    if (c == '#') {
        while (c != EOF && c != '\n') c = std::fgetc(f);
    }
    return !out.empty();
}

// 只支持 P6/P3、maxval=255；读入时 sRGB 解码，并把行翻转成 v=0 底行
inline bool loadPPM(const char* path, Texture& tex, std::string& err) {
    FILE* f = std::fopen(path, "rb");
    if (!f) { err = "打不开"; return false; }

    std::string magic, sw, sh, smax;
    if (!ppmToken(f, magic) || (magic != "P6" && magic != "P3")) {
        std::fclose(f); err = "不是 P6/P3"; return false;
    }
    if (!ppmToken(f, sw) || !ppmToken(f, sh) || !ppmToken(f, smax)) {
        std::fclose(f); err = "头不完整"; return false;
    }
    int w = std::atoi(sw.c_str());
    int h = std::atoi(sh.c_str());
    int maxv = std::atoi(smax.c_str());
    if (w <= 0 || h <= 0 || maxv != 255) {
        std::fclose(f); err = "尺寸/maxval 不支持"; return false;
    }

    tex.w = w;
    tex.h = h;
    tex.rgb.assign((size_t)w * h * 3, 0.0f);

    if (magic == "P6") {
        // ppmToken 读 maxval 时已经把后面的那个空白字符吃掉，这里直接读二进制像素
        for (int y = 0; y < h; ++y) {
            int dstY = h - 1 - y;   // PPM 顶行 → 纹理底行
            for (int x = 0; x < w; ++x) {
                int r = std::fgetc(f), g = std::fgetc(f), b = std::fgetc(f);
                if (r == EOF || g == EOF || b == EOF) {
                    std::fclose(f); err = "数据不完整"; return false;
                }
                size_t i = ((size_t)dstY * w + x) * 3;
                tex.rgb[i + 0] = srgbToLinear(r / 255.0f);
                tex.rgb[i + 1] = srgbToLinear(g / 255.0f);
                tex.rgb[i + 2] = srgbToLinear(b / 255.0f);
            }
        }
    } else {
        for (int y = 0; y < h; ++y) {
            int dstY = h - 1 - y;
            for (int x = 0; x < w; ++x) {
                int r = 0, g = 0, b = 0;
                if (std::fscanf(f, "%d %d %d", &r, &g, &b) != 3) {
                    std::fclose(f); err = "P3 数据不完整"; return false;
                }
                size_t i = ((size_t)dstY * w + x) * 3;
                tex.rgb[i + 0] = srgbToLinear(r / 255.0f);
                tex.rgb[i + 1] = srgbToLinear(g / 255.0f);
                tex.rgb[i + 2] = srgbToLinear(b / 255.0f);
            }
        }
    }

    std::fclose(f);
    err.clear();
    return true;
}

// 最近邻：取离 (u,v) 最近的纹素中心
inline void sampleNearest(const Texture& t, float u, float v, float out[3]) {
    if (!t.valid()) { out[0] = out[1] = out[2] = 1.0f; return; }
    if (u < 0.0f) u = 0.0f; if (u > 1.0f) u = 1.0f;
    if (v < 0.0f) v = 0.0f; if (v > 1.0f) v = 1.0f;
    int x = (int)std::floor(u * (t.w - 1) + 0.5f);
    int y = (int)std::floor(v * (t.h - 1) + 0.5f);
    size_t i = ((size_t)y * t.w + x) * 3;
    out[0] = t.rgb[i + 0];
    out[1] = t.rgb[i + 1];
    out[2] = t.rgb[i + 2];
}

// 双线性：先 x 后 y；颜色已在线性空间，直接加权
inline void sampleBilinear(const Texture& t, float u, float v, float out[3]) {
    if (!t.valid()) { out[0] = out[1] = out[2] = 1.0f; return; }
    if (u < 0.0f) u = 0.0f; if (u > 1.0f) u = 1.0f;
    if (v < 0.0f) v = 0.0f; if (v > 1.0f) v = 1.0f;

    float fx = u * (t.w - 1);
    float fy = v * (t.h - 1);
    int x0 = (int)std::floor(fx);
    int y0 = (int)std::floor(fy);
    int x1 = (x0 + 1 < t.w) ? x0 + 1 : x0;
    int y1 = (y0 + 1 < t.h) ? y0 + 1 : y0;
    float tx = fx - x0;
    float ty = fy - y0;

    size_t i00 = ((size_t)y0 * t.w + x0) * 3;
    size_t i10 = ((size_t)y0 * t.w + x1) * 3;
    size_t i01 = ((size_t)y1 * t.w + x0) * 3;
    size_t i11 = ((size_t)y1 * t.w + x1) * 3;

    for (int c = 0; c < 3; ++c) {
        float a = t.rgb[i00 + c] * (1 - tx) + t.rgb[i10 + c] * tx;
        float b = t.rgb[i01 + c] * (1 - tx) + t.rgb[i11 + c] * tx;
        out[c] = a * (1 - ty) + b * ty;
    }
}
