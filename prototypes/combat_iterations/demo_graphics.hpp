#pragma once

#include "roster_24.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
namespace {

constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr int kFps = 30;
constexpr double kDurationS = 20.0;
constexpr int kTotalFrames = static_cast<int>(kDurationS * kFps);
constexpr float kPi = 3.14159265358979323846f;
constexpr float kMd3XyzToM = 1.0f / (64.0f * 32.0f);

// ---------------------------------------------------------------------------
// Basic Math
// ---------------------------------------------------------------------------
struct Vec2f {
    float x = 0.0f, y = 0.0f;
};

struct Vec3f {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Vec3f operator+(const Vec3f& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3f operator-(const Vec3f& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3f operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3f operator/(float s) const { return {x / s, y / s, z / s}; }
};

inline Vec3f operator*(float s, const Vec3f& v) { return {v.x * s, v.y * s, v.z * s}; }
inline float dot3(const Vec3f& a, const Vec3f& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3f cross3(const Vec3f& a, const Vec3f& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float len3(const Vec3f& a) { return std::sqrt(dot3(a, a)); }
inline Vec3f norm3(const Vec3f& a) {
    const float l = len3(a);
    return l > 1e-6f ? a / l : Vec3f{0.0f, 1.0f, 0.0f};
}
inline Vec3f lerp3(const Vec3f& a, const Vec3f& b, float t) { return a + (b - a) * t; }
inline float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

struct Color3 {
    float r = 1.0f, g = 1.0f, b = 1.0f;
    Color3 operator+(const Color3& o) const { return {r + o.r, g + o.g, b + o.b}; }
    Color3 operator*(const Color3& o) const { return {r * o.r, g * o.g, b * o.b}; }
    Color3 operator*(float s) const { return {r * s, g * s, b * s}; }
};

inline Color3 hexColor(uint32_t hex) {
    return {
        ((hex >> 16) & 0xFF) / 255.0f,
        ((hex >> 8) & 0xFF) / 255.0f,
        (hex & 0xFF) / 255.0f
    };
}

inline uint8_t toU8(float v) {
    return static_cast<uint8_t>(clampf(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

struct Mat4 {
    float m[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    };

    static Mat4 identity() { return Mat4{}; }

    static Mat4 translate(const Vec3f& t) {
        Mat4 r;
        r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
        return r;
    }

    static Mat4 scale(float s) {
        Mat4 r;
        r.m[0] = s; r.m[5] = s; r.m[10] = s;
        return r;
    }

    static Mat4 rotX(float a) {
        Mat4 r;
        float c = std::cos(a), s = std::sin(a);
        r.m[5] = c;  r.m[9] = -s;
        r.m[6] = s;  r.m[10] = c;
        return r;
    }

    static Mat4 rotY(float a) {
        Mat4 r;
        float c = std::cos(a), s = std::sin(a);
        r.m[0] = c;  r.m[8] = s;
        r.m[2] = -s; r.m[10] = c;
        return r;
    }

    static Mat4 rotZ(float a) {
        Mat4 r;
        float c = std::cos(a), s = std::sin(a);
        r.m[0] = c;  r.m[4] = -s;
        r.m[1] = s;  r.m[5] = c;
        return r;
    }

    static Mat4 lookAt(const Vec3f& eye, const Vec3f& target, const Vec3f& up) {
        const Vec3f f = norm3(target - eye);
        const Vec3f s = norm3(cross3(f, up));
        const Vec3f u = cross3(s, f);
        Mat4 r;
        r.m[0] = s.x;  r.m[4] = s.y;  r.m[8]  = s.z;  r.m[12] = -dot3(s, eye);
        r.m[1] = u.x;  r.m[5] = u.y;  r.m[9]  = u.z;  r.m[13] = -dot3(u, eye);
        r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] = dot3(f, eye);
        r.m[3] = 0;    r.m[7] = 0;    r.m[11] = 0;    r.m[15] = 1;
        return r;
    }

    Mat4 operator*(const Mat4& b) const {
        Mat4 out;
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    sum += m[k * 4 + row] * b.m[col * 4 + k];
                }
                out.m[col * 4 + row] = sum;
            }
        }
        return out;
    }

    Vec3f transformPoint(const Vec3f& p) const {
        return {
            m[0] * p.x + m[4] * p.y + m[8]  * p.z + m[12],
            m[1] * p.x + m[5] * p.y + m[9]  * p.z + m[13],
            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]
        };
    }

    Vec3f transformDir(const Vec3f& d) const {
        return {
            m[0] * d.x + m[4] * d.y + m[8]  * d.z,
            m[1] * d.x + m[5] * d.y + m[9]  * d.z,
            m[2] * d.x + m[6] * d.y + m[10] * d.z
        };
    }
};

// ---------------------------------------------------------------------------
// TGA Texture Loader (24/32-bit uncompressed & RLE)
// ---------------------------------------------------------------------------
struct Texture {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;

    Color3 sampleNearest(float u, float v) const {
        if (w <= 0 || h <= 0 || rgba.empty()) return {0.75f, 0.72f, 0.68f};
        u = u - std::floor(u);
        v = v - std::floor(v);
        int px = std::min(w - 1, std::max(0, static_cast<int>(u * w)));
        int py = std::min(h - 1, std::max(0, static_cast<int>(v * h)));
        const size_t idx = static_cast<size_t>((py * w + px) * 4);
        return {rgba[idx] / 255.0f, rgba[idx + 1] / 255.0f, rgba[idx + 2] / 255.0f};
    }
};

inline bool loadTGA(const std::string& path, Texture& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < 18) return false;

    const uint8_t idLen = data[0];
    const uint8_t colorMapType = data[1];
    const uint8_t imageType = data[2];
    const uint16_t colorMapLen = static_cast<uint16_t>(data[5] | (data[6] << 8));
    const uint8_t colorMapEntry = data[7];
    const int width = static_cast<int>(data[12] | (data[13] << 8));
    const int height = static_cast<int>(data[14] | (data[15] << 8));
    const uint8_t bpp = data[16];
    const uint8_t desc = data[17];

    if ((imageType != 2 && imageType != 10) || (bpp != 24 && bpp != 32) || width <= 0 || height <= 0) {
        return false;
    }

    const int bytesPerPx = bpp >> 3;
    size_t ofs = 18 + idLen;
    if (colorMapType == 1) ofs += static_cast<size_t>(colorMapLen) * ((colorMapEntry + 7) / 8);

    const size_t totalPx = static_cast<size_t>(width) * static_cast<size_t>(height);
    std::vector<uint8_t> raw(totalPx * 4, 255);

    if (imageType == 2) {
        for (size_t i = 0; i < totalPx && ofs + bytesPerPx <= data.size(); ++i) {
            raw[i * 4 + 2] = data[ofs++];
            raw[i * 4 + 1] = data[ofs++];
            raw[i * 4 + 0] = data[ofs++];
            raw[i * 4 + 3] = (bytesPerPx == 4) ? data[ofs++] : 255;
        }
    } else {
        size_t p = 0;
        while (p < totalPx && ofs < data.size()) {
            const uint8_t hdr = data[ofs++];
            const size_t cnt = (hdr & 0x7F) + 1;
            if (hdr & 0x80) {
                if (ofs + bytesPerPx > data.size()) break;
                const uint8_t b = data[ofs++];
                const uint8_t g = data[ofs++];
                const uint8_t r = data[ofs++];
                const uint8_t a = (bytesPerPx == 4) ? data[ofs++] : 255;
                for (size_t k = 0; k < cnt && p < totalPx; ++k, ++p) {
                    raw[p * 4 + 0] = r; raw[p * 4 + 1] = g; raw[p * 4 + 2] = b; raw[p * 4 + 3] = a;
                }
            } else {
                for (size_t k = 0; k < cnt && p < totalPx && ofs + bytesPerPx <= data.size(); ++k, ++p) {
                    raw[p * 4 + 2] = data[ofs++];
                    raw[p * 4 + 1] = data[ofs++];
                    raw[p * 4 + 0] = data[ofs++];
                    raw[p * 4 + 3] = (bytesPerPx == 4) ? data[ofs++] : 255;
                }
            }
        }
    }

    const bool topOrigin = (desc & 0x20) != 0;
    out.w = width;
    out.h = height;
    out.rgba.resize(totalPx * 4);
    for (int y = 0; y < height; ++y) {
        const int srcY = topOrigin ? y : (height - 1 - y);
        std::memcpy(&out.rgba[static_cast<size_t>(y) * width * 4],
                    &raw[static_cast<size_t>(srcY) * width * 4],
                    static_cast<size_t>(width) * 4);
    }
    return true;
}

// ---------------------------------------------------------------------------
// MD3 v15 (IDP3) Loader (Multi-Frame Vertex Animation + Normals + UVs)
// ---------------------------------------------------------------------------
struct Md3Surface {
    std::string name;
    std::string shader_name;
    int num_frames = 0;
    int num_verts = 0;
    std::vector<std::array<int, 3>> tris;
    std::vector<Vec2f> uvs;
    std::vector<Vec3f> pos;
    std::vector<Vec3f> norm;
    int tex_idx = -1;
};

struct Md3Model {
    int num_frames = 0;
    std::vector<Md3Surface> surfaces;
    std::vector<Texture> textures;
    float min_y = 0.0f;
    float max_y = 1.0f;
    Vec3f center{0, 0, 0};
};

inline int32_t rdI32(const std::vector<uint8_t>& b, size_t ofs) {
    int32_t v = 0;
    std::memcpy(&v, &b[ofs], 4);
    return v;
}
inline int16_t rdI16(const std::vector<uint8_t>& b, size_t ofs) {
    int16_t v = 0;
    std::memcpy(&v, &b[ofs], 2);
    return v;
}
inline float rdF32(const std::vector<uint8_t>& b, size_t ofs) {
    float v = 0.0f;
    std::memcpy(&v, &b[ofs], 4);
    return v;
}
inline std::string rdCStr(const std::vector<uint8_t>& b, size_t ofs, size_t maxLen) {
    size_t end = ofs;
    const size_t lim = std::min(b.size(), ofs + maxLen);
    while (end < lim && b[end] != 0) ++end;
    return std::string(reinterpret_cast<const char*>(&b[ofs]), end - ofs);
}

inline bool loadMD3(const std::string& md3Path,
             const std::string& baseDir,
             const std::string& fallbackSkinRel,
             bool isEnemy,
             Md3Model& out) {
    std::ifstream f(md3Path, std::ios::binary);
    if (!f) return false;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < 108) return false;
    if (std::memcmp(data.data(), "IDP3", 4) != 0) return false;

    out.num_frames = rdI32(data, 76);
    const int numSurfaces = rdI32(data, 84);
    size_t surfOfs = static_cast<size_t>(rdI32(data, 100));

    std::map<std::string, int> texCache;
    auto getTex = [&](const std::string& rel) -> int {
        std::string key = rel.empty() ? fallbackSkinRel : rel;
        auto it = texCache.find(key);
        if (it != texCache.end()) return it->second;
        Texture tex;
        if (!loadTGA(baseDir + "/" + key, tex)) {
            if (!fallbackSkinRel.empty() && key != fallbackSkinRel) {
                loadTGA(baseDir + "/" + fallbackSkinRel, tex);
            }
        }
        int idx = static_cast<int>(out.textures.size());
        out.textures.push_back(std::move(tex));
        texCache[key] = idx;
        return idx;
    };

    float minY = 1e9f, maxY = -1e9f;
    Vec3f sumP{0, 0, 0};
    int countP = 0;

    for (int s = 0; s < numSurfaces && surfOfs + 108 <= data.size(); ++s) {
        if (std::memcmp(&data[surfOfs], "IDP3", 4) != 0) break;
        Md3Surface surf;
        surf.name = rdCStr(data, surfOfs + 4, 64);
        surf.num_frames = rdI32(data, surfOfs + 72);
        const int numShaders = rdI32(data, surfOfs + 76);
        surf.num_verts = rdI32(data, surfOfs + 80);
        const int numTris = rdI32(data, surfOfs + 84);
        const size_t ofsTris = surfOfs + static_cast<size_t>(rdI32(data, surfOfs + 88));
        const size_t ofsShaders = surfOfs + static_cast<size_t>(rdI32(data, surfOfs + 92));
        const size_t ofsSt = surfOfs + static_cast<size_t>(rdI32(data, surfOfs + 96));
        const size_t ofsXyz = surfOfs + static_cast<size_t>(rdI32(data, surfOfs + 100));
        const size_t ofsEnd = surfOfs + static_cast<size_t>(rdI32(data, surfOfs + 104));

        if (numShaders > 0 && ofsShaders + 64 <= data.size()) {
            surf.shader_name = rdCStr(data, ofsShaders, 64);
        }
        surf.tex_idx = getTex(surf.shader_name);

        surf.tris.resize(static_cast<size_t>(numTris));
        for (int t = 0; t < numTris; ++t) {
            const size_t o = ofsTris + static_cast<size_t>(t) * 12;
            surf.tris[t] = {rdI32(data, o), rdI32(data, o + 4), rdI32(data, o + 8)};
        }

        surf.uvs.resize(static_cast<size_t>(surf.num_verts));
        for (int v = 0; v < surf.num_verts; ++v) {
            const size_t o = ofsSt + static_cast<size_t>(v) * 8;
            surf.uvs[v] = {rdF32(data, o), rdF32(data, o + 4)};
        }

        const size_t totalV = static_cast<size_t>(surf.num_frames) * static_cast<size_t>(surf.num_verts);
        surf.pos.resize(totalV);
        surf.norm.resize(totalV);

        for (int fr = 0; fr < surf.num_frames; ++fr) {
            for (int v = 0; v < surf.num_verts; ++v) {
                const size_t idx = static_cast<size_t>(fr) * static_cast<size_t>(surf.num_verts) + static_cast<size_t>(v);
                const size_t o = ofsXyz + idx * 8;
                const float mx = rdI16(data, o) * kMd3XyzToM;
                const float my = rdI16(data, o + 2) * kMd3XyzToM;
                const float mz = rdI16(data, o + 4) * kMd3XyzToM;
                const uint8_t latB = data[o + 6];
                const uint8_t lngB = data[o + 7];
                const float lat = latB * (2.0f * kPi / 255.0f);
                const float lng = lngB * (2.0f * kPi / 255.0f);
                const float mnx = std::cos(lat) * std::sin(lng);
                const float mny = std::sin(lat) * std::sin(lng);
                const float mnz = std::cos(lng);

                Vec3f p, n;
                if (isEnemy) {
                    p = {my, mz, mx};
                    n = {mny, mnz, mnx};
                } else {
                    p = {-my, mz, -mx};
                    n = {-mny, mnz, -mnx};
                }
                surf.pos[idx] = p;
                surf.norm[idx] = norm3(n);

                if (fr == 0) {
                    minY = std::min(minY, p.y);
                    maxY = std::max(maxY, p.y);
                    sumP = sumP + p;
                    ++countP;
                }
            }
        }

        out.surfaces.push_back(std::move(surf));
        surfOfs = ofsEnd;
    }

    out.min_y = (minY < 1e8f) ? minY : 0.0f;
    out.max_y = (maxY > -1e8f) ? maxY : 1.0f;
    out.center = countP > 0 ? (sumP / static_cast<float>(countP)) : Vec3f{0, 0, 0};
    return !out.surfaces.empty();
}

// ---------------------------------------------------------------------------
// Software 3D Framebuffer + Z-Buffer + 5x7 Pixel HUD Font
// ---------------------------------------------------------------------------
struct LightEnv {
    Vec3f keyDir = norm3({2.8f, 7.0f, 3.2f});
    Color3 keyCol = hexColor(0xffdcb2) * 1.15f;
    Vec3f rimDir = norm3({-4.5f, 3.6f, -4.5f});
    Color3 rimCol = hexColor(0x64b8cf) * 0.72f;
    Color3 hemiSky = hexColor(0x7694b4) * 0.42f;
    Color3 hemiGnd = hexColor(0x2b1714) * 0.32f;
    Color3 fogCol = hexColor(0x090b10);
    float fogDensity = 0.056f;
    std::array<Vec3f, 4> candles;
    std::array<float, 4> candleIntensity{};
};

struct Framebuffer {
    std::vector<uint8_t> rgb;
    std::vector<float> zbuf;
    float fx = 0.0f, fy = 0.0f, cx = 0.0f, cy = 0.0f;
    Mat4 view;
    Vec3f camPos;
    LightEnv env;

    Framebuffer() : rgb(kWidth * kHeight * 3, 0), zbuf(kWidth * kHeight, 1e9f) {
        const float fovY = 68.0f * kPi / 180.0f;
        fy = (kHeight * 0.5f) / std::tan(fovY * 0.5f);
        fx = fy;
        cx = kWidth * 0.5f;
        cy = kHeight * 0.5f;
    }

    void clear(Color3 bgTop, Color3 bgBot) {
        std::fill(zbuf.begin(), zbuf.end(), 1e9f);
        for (int y = 0; y < kHeight; ++y) {
            const float t = static_cast<float>(y) / (kHeight - 1);
            const uint8_t r = toU8(bgTop.r * (1.0f - t) + bgBot.r * t);
            const uint8_t g = toU8(bgTop.g * (1.0f - t) + bgBot.g * t);
            const uint8_t b = toU8(bgTop.b * (1.0f - t) + bgBot.b * t);
            uint8_t* row = &rgb[static_cast<size_t>(y) * kWidth * 3];
            for (int x = 0; x < kWidth; ++x) {
                row[x * 3 + 0] = r;
                row[x * 3 + 1] = g;
                row[x * 3 + 2] = b;
            }
        }
    }

    void clearDepth() {
        std::fill(zbuf.begin(), zbuf.end(), 1e9f);
    }

    inline void blendPixel(int x, int y, Color3 c, float alpha, bool additive = false) {
        if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) return;
        uint8_t* p = &rgb[(static_cast<size_t>(y) * kWidth + x) * 3];
        if (additive) {
            p[0] = toU8(p[0] / 255.0f + c.r * alpha);
            p[1] = toU8(p[1] / 255.0f + c.g * alpha);
            p[2] = toU8(p[2] / 255.0f + c.b * alpha);
        } else {
            const float ia = 1.0f - alpha;
            p[0] = toU8(p[0] / 255.0f * ia + c.r * alpha);
            p[1] = toU8(p[1] / 255.0f * ia + c.g * alpha);
            p[2] = toU8(p[2] / 255.0f * ia + c.b * alpha);
        }
    }

    Color3 shadeVertex(const Vec3f& worldPos, const Vec3f& worldNorm, Color3 emissive = {0, 0, 0}) const {
        const float hemi = clampf(worldNorm.y * 0.5f + 0.5f, 0.0f, 1.0f);
        Color3 light = env.hemiGnd * (1.0f - hemi) + env.hemiSky * hemi + emissive;
        const float nKey = std::max(0.0f, dot3(worldNorm, env.keyDir));
        const float nRim = std::max(0.0f, dot3(worldNorm, env.rimDir));
        light = light + env.keyCol * nKey + env.rimCol * nRim;

        for (int i = 0; i < 4; ++i) {
            const Vec3f d = env.candles[i] - worldPos;
            const float d2 = dot3(d, d) + 0.35f;
            if (d2 < 85.0f) {
                const float invD = 1.0f / std::sqrt(d2);
                const float ndl = std::max(0.0f, dot3(worldNorm, d * invD));
                const float atten = env.candleIntensity[i] / d2;
                light = light + hexColor(0xff8c3a) * (ndl * atten * 2.2f);
            }
        }
        return light;
    }

    struct ClipVert {
        Vec3f cam;
        Vec2f uv;
        Color3 col;
    };

    void rasterTri(const ClipVert& v0, const ClipVert& v1, const ClipVert& v2,
                   const Texture* tex, float alpha, bool additive, bool writeDepth, bool useFog) {
        constexpr float kNear = -0.08f;
        ClipVert poly[6] = {v0, v1, v2};
        int n = 3;
        ClipVert clipped[6];
        int cn = 0;
        for (int i = 0; i < n; ++i) {
            const ClipVert& a = poly[i];
            const ClipVert& b = poly[(i + 1) % n];
            const bool aIn = a.cam.z <= kNear;
            const bool bIn = b.cam.z <= kNear;
            if (aIn) clipped[cn++] = a;
            if (aIn != bIn) {
                const float t = (kNear - a.cam.z) / (b.cam.z - a.cam.z);
                ClipVert m;
                m.cam = lerp3(a.cam, b.cam, t);
                m.uv = {a.uv.x + (b.uv.x - a.uv.x) * t, a.uv.y + (b.uv.y - a.uv.y) * t};
                m.col = {
                    a.col.r + (b.col.r - a.col.r) * t,
                    a.col.g + (b.col.g - a.col.g) * t,
                    a.col.b + (b.col.b - a.col.b) * t
                };
                clipped[cn++] = m;
            }
        }
        if (cn < 3) return;

        for (int i = 1; i + 1 < cn; ++i) {
            rasterClippedTri(clipped[0], clipped[i], clipped[i + 1], tex, alpha, additive, writeDepth, useFog);
        }
    }

    void rasterClippedTri(const ClipVert& a, const ClipVert& b, const ClipVert& c,
                          const Texture* tex, float alpha, bool additive, bool writeDepth, bool useFog) {
        const float iz0 = 1.0f / (-a.cam.z);
        const float iz1 = 1.0f / (-b.cam.z);
        const float iz2 = 1.0f / (-c.cam.z);

        const float sx0 = cx + a.cam.x * fx * iz0;
        const float sy0 = cy - a.cam.y * fy * iz0;
        const float sx1 = cx + b.cam.x * fx * iz1;
        const float sy1 = cy - b.cam.y * fy * iz1;
        const float sx2 = cx + c.cam.x * fx * iz2;
        const float sy2 = cy - c.cam.y * fy * iz2;

        const float area = (sx1 - sx0) * (sy2 - sy0) - (sy1 - sy0) * (sx2 - sx0);
        if (std::abs(area) < 0.25f) return;
        const float invArea = 1.0f / area;

        const int minX = std::max(0, static_cast<int>(std::floor(std::min({sx0, sx1, sx2}))));
        const int maxX = std::min(kWidth - 1, static_cast<int>(std::ceil(std::max({sx0, sx1, sx2}))));
        const int minY = std::max(0, static_cast<int>(std::floor(std::min({sy0, sy1, sy2}))));
        const int maxY = std::min(kHeight - 1, static_cast<int>(std::ceil(std::max({sy0, sy1, sy2}))));
        if (minX > maxX || minY > maxY) return;

        const float u0z = a.uv.x * iz0, v0z = a.uv.y * iz0;
        const float u1z = b.uv.x * iz1, v1z = b.uv.y * iz1;
        const float u2z = c.uv.x * iz2, v2z = c.uv.y * iz2;

        for (int y = minY; y <= maxY; ++y) {
            const float py = y + 0.5f;
            for (int x = minX; x <= maxX; ++x) {
                const float px = x + 0.5f;
                const float w0 = ((sx1 - px) * (sy2 - py) - (sy1 - py) * (sx2 - px)) * invArea;
                const float w1 = ((sx2 - px) * (sy0 - py) - (sy2 - py) * (sx0 - px)) * invArea;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;

                const float iz = w0 * iz0 + w1 * iz1 + w2 * iz2;
                const float depth = 1.0f / iz;
                const size_t pidx = static_cast<size_t>(y) * kWidth + static_cast<size_t>(x);
                if (depth >= zbuf[pidx]) continue;
                if (writeDepth) zbuf[pidx] = depth;

                Color3 col{
                    w0 * a.col.r + w1 * b.col.r + w2 * c.col.r,
                    w0 * a.col.g + w1 * b.col.g + w2 * c.col.g,
                    w0 * a.col.b + w1 * b.col.b + w2 * c.col.b
                };

                if (tex && tex->w > 0) {
                    const float u = (w0 * u0z + w1 * u1z + w2 * u2z) * depth;
                    const float v = (w0 * v0z + w1 * v1z + w2 * v2z) * depth;
                    col = col * tex->sampleNearest(u, v);
                }

                if (useFog && !additive) {
                    const float fogF = std::exp(-env.fogDensity * env.fogDensity * depth * depth);
                    col = col * fogF + env.fogCol * (1.0f - fogF);
                }

                if (alpha >= 0.995f && !additive) {
                    uint8_t* p = &rgb[pidx * 3];
                    p[0] = toU8(col.r);
                    p[1] = toU8(col.g);
                    p[2] = toU8(col.b);
                } else {
                    blendPixel(x, y, col, alpha, additive);
                }
            }
        }
    }

    void drawWorldTri(const Vec3f& p0, const Vec3f& p1, const Vec3f& p2,
                      const Vec3f& n0, const Vec3f& n1, const Vec3f& n2,
                      Color3 tint, Color3 emissive = {0, 0, 0},
                      float alpha = 1.0f, bool additive = false, bool writeDepth = true,
                      bool unlit = false) {
        ClipVert v0, v1, v2;
        v0.cam = view.transformPoint(p0);
        v1.cam = view.transformPoint(p1);
        v2.cam = view.transformPoint(p2);
        v0.col = unlit ? tint : (tint * shadeVertex(p0, n0, emissive));
        v1.col = unlit ? tint : (tint * shadeVertex(p1, n1, emissive));
        v2.col = unlit ? tint : (tint * shadeVertex(p2, n2, emissive));
        rasterTri(v0, v1, v2, nullptr, alpha, additive, writeDepth, !unlit);
    }

    void drawBox(const Mat4& model, float sx, float sy, float sz, Color3 tint,
                 Color3 emissive = {0, 0, 0}, bool inViewSpace = false, bool unlit = false) {
        const float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
        const Vec3f pts[8] = {
            {-hx, -hy, -hz}, { hx, -hy, -hz}, { hx,  hy, -hz}, {-hx,  hy, -hz},
            {-hx, -hy,  hz}, { hx, -hy,  hz}, { hx,  hy,  hz}, {-hx,  hy,  hz}
        };
        const int faces[6][4] = {
            {0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7},
            {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 5, 1, 0}
        };
        const Vec3f norms[6] = {
            {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}
        };
        for (int f = 0; f < 6; ++f) {
            Vec3f wp[4];
            for (int k = 0; k < 4; ++k) wp[k] = model.transformPoint(pts[faces[f][k]]);
            Vec3f wn = norm3(model.transformDir(norms[f]));
            if (inViewSpace) {
                ClipVert cv[4];
                const float ndl = std::max(0.25f, dot3(wn, norm3({0.4f, 0.7f, 0.5f})));
                const Color3 c = unlit ? tint : (tint * (0.45f + 0.85f * ndl) + emissive);
                for (int k = 0; k < 4; ++k) { cv[k].cam = wp[k]; cv[k].col = c; }
                rasterTri(cv[0], cv[1], cv[2], nullptr, 1.0f, false, true, false);
                rasterTri(cv[0], cv[2], cv[3], nullptr, 1.0f, false, true, false);
            } else {
                drawWorldTri(wp[0], wp[1], wp[2], wn, wn, wn, tint, emissive, 1.0f, false, true, unlit);
                drawWorldTri(wp[0], wp[2], wp[3], wn, wn, wn, tint, emissive, 1.0f, false, true, unlit);
            }
        }
    }

    void drawCylinder(const Vec3f& base, float rBot, float rTop, float h, int segs, Color3 tint) {
        for (int i = 0; i < segs; ++i) {
            const float a0 = (i / static_cast<float>(segs)) * 2.0f * kPi;
            const float a1 = ((i + 1) / static_cast<float>(segs)) * 2.0f * kPi;
            const Vec3f b0 = base + Vec3f{std::cos(a0) * rBot, 0.0f, std::sin(a0) * rBot};
            const Vec3f b1 = base + Vec3f{std::cos(a1) * rBot, 0.0f, std::sin(a1) * rBot};
            const Vec3f t0 = base + Vec3f{std::cos(a0) * rTop, h, std::sin(a0) * rTop};
            const Vec3f t1 = base + Vec3f{std::cos(a1) * rTop, h, std::sin(a1) * rTop};
            const Vec3f n = norm3(cross3(b1 - b0, t0 - b0));
            drawWorldTri(b0, b1, t1, n, n, n, tint);
            drawWorldTri(b0, t1, t0, n, n, n, tint);
        }
    }

    void drawRingXZ(const Vec3f& center, float rIn, float rOut, int segs, Color3 col,
                    float alpha, bool additive) {
        for (int i = 0; i < segs; ++i) {
            const float a0 = (i / static_cast<float>(segs)) * 2.0f * kPi;
            const float a1 = ((i + 1) / static_cast<float>(segs)) * 2.0f * kPi;
            const Vec3f p0 = center + Vec3f{std::cos(a0) * rIn, 0, std::sin(a0) * rIn};
            const Vec3f p1 = center + Vec3f{std::cos(a0) * rOut, 0, std::sin(a0) * rOut};
            const Vec3f p2 = center + Vec3f{std::cos(a1) * rOut, 0, std::sin(a1) * rOut};
            const Vec3f p3 = center + Vec3f{std::cos(a1) * rIn, 0, std::sin(a1) * rIn};
            const Vec3f up{0, 1, 0};
            drawWorldTri(p0, p1, p2, up, up, up, col, {0, 0, 0}, alpha, additive, false, true);
            drawWorldTri(p0, p2, p3, up, up, up, col, {0, 0, 0}, alpha, additive, false, true);
        }
    }

    void drawMd3(const Md3Model& mdl, const Mat4& model, float frameF,
                 Color3 tint, Color3 emissive, bool inViewSpace) {
        if (mdl.surfaces.empty()) return;
        const int nf = std::max(1, mdl.num_frames);
        const float wrapped = std::fmod(std::max(0.0f, frameF), static_cast<float>(nf));
        const int f0 = static_cast<int>(std::floor(wrapped)) % nf;
        const int f1 = (f0 + 1) % nf;
        const float frac = wrapped - std::floor(wrapped);

        for (const auto& surf : mdl.surfaces) {
            const int sf0 = std::min(f0, std::max(0, surf.num_frames - 1));
            const int sf1 = std::min(f1, std::max(0, surf.num_frames - 1));
            const size_t base0 = static_cast<size_t>(sf0) * static_cast<size_t>(surf.num_verts);
            const size_t base1 = static_cast<size_t>(sf1) * static_cast<size_t>(surf.num_verts);
            const Texture* tex = (surf.tex_idx >= 0 && surf.tex_idx < static_cast<int>(mdl.textures.size()))
                                 ? &mdl.textures[static_cast<size_t>(surf.tex_idx)]
                                 : nullptr;

            std::vector<ClipVert> vtx(static_cast<size_t>(surf.num_verts));
            for (int v = 0; v < surf.num_verts; ++v) {
                const Vec3f lp = lerp3(surf.pos[base0 + v], surf.pos[base1 + v], frac);
                const Vec3f ln = norm3(lerp3(surf.norm[base0 + v], surf.norm[base1 + v], frac));
                const Vec3f wp = model.transformPoint(lp);
                const Vec3f wn = norm3(model.transformDir(ln));
                vtx[v].uv = surf.uvs[v];
                if (inViewSpace) {
                    vtx[v].cam = wp;
                    const float ndl = std::max(0.0f, dot3(wn, norm3({0.35f, 0.72f, 0.55f})));
                    const float rim = std::max(0.0f, dot3(wn, norm3({-0.6f, 0.35f, 0.4f})));
                    Color3 l = hexColor(0x525a6c) * 0.55f
                             + hexColor(0xffdcb2) * (ndl * 1.15f)
                             + hexColor(0x64b8cf) * (rim * 0.65f)
                             + emissive;
                    vtx[v].col = tint * l;
                } else {
                    vtx[v].cam = view.transformPoint(wp);
                    vtx[v].col = tint * shadeVertex(wp, wn, emissive);
                }
            }

            for (const auto& t : surf.tris) {
                rasterTri(vtx[t[0]], vtx[t[1]], vtx[t[2]], tex, 1.0f, false, true, !inViewSpace);
            }
        }
    }

    bool projectWorld(const Vec3f& wp, float& sx, float& sy, float& depth) const {
        const Vec3f cp = view.transformPoint(wp);
        if (cp.z >= -0.08f) return false;
        depth = -cp.z;
        sx = cx + cp.x * fx / depth;
        sy = cy - cp.y * fy / depth;
        return true;
    }

    void drawGlowSprite(const Vec3f& wp, float worldRadius, Color3 col, float alpha, bool depthTest = true) {
        float sx, sy, depth;
        if (!projectWorld(wp, sx, sy, depth)) return;
        const float rPx = clampf(worldRadius * fy / depth, 1.5f, 180.0f);
        const int minX = std::max(0, static_cast<int>(sx - rPx));
        const int maxX = std::min(kWidth - 1, static_cast<int>(sx + rPx));
        const int minY = std::max(0, static_cast<int>(sy - rPx));
        const int maxY = std::min(kHeight - 1, static_cast<int>(sy + rPx));
        const float invR2 = 1.0f / (rPx * rPx);
        for (int y = minY; y <= maxY; ++y) {
            const float dy = y - sy;
            for (int x = minX; x <= maxX; ++x) {
                if (depthTest && depth > zbuf[static_cast<size_t>(y) * kWidth + x] + 0.15f) continue;
                const float dx = x - sx;
                const float d2 = (dx * dx + dy * dy) * invR2;
                if (d2 >= 1.0f) continue;
                const float fall = (1.0f - d2) * (1.0f - d2);
                blendPixel(x, y, col, alpha * fall, true);
            }
        }
    }

    void drawBeam3D(const Vec3f& a, const Vec3f& b, float thicknessPx, Color3 outerCol, Color3 coreCol, float alpha) {
        Vec3f ca = view.transformPoint(a);
        Vec3f cb = view.transformPoint(b);
        constexpr float kNear = -0.10f;
        if (ca.z > kNear && cb.z > kNear) return;
        if (ca.z > kNear) {
            const float t = (kNear - ca.z) / (cb.z - ca.z);
            ca = lerp3(ca, cb, t);
        } else if (cb.z > kNear) {
            const float t = (kNear - cb.z) / (ca.z - cb.z);
            cb = lerp3(cb, ca, t);
        }
        const float x0 = cx + ca.x * fx / (-ca.z);
        const float y0 = cy - ca.y * fy / (-ca.z);
        const float x1 = cx + cb.x * fx / (-cb.z);
        const float y1 = cy - cb.y * fy / (-cb.z);

        const float dx = x1 - x0, dy = y1 - y0;
        const float len = std::hypot(dx, dy);
        if (len < 1.0f) return;
        const int pad = static_cast<int>(std::ceil(thicknessPx * 2.2f));
        const int minX = std::max(0, static_cast<int>(std::min(x0, x1)) - pad);
        const int maxX = std::min(kWidth - 1, static_cast<int>(std::max(x0, x1)) + pad);
        const int minY = std::max(0, static_cast<int>(std::min(y0, y1)) - pad);
        const int maxY = std::min(kHeight - 1, static_cast<int>(std::max(y0, y1)) + pad);
        const float invLen2 = 1.0f / (len * len);

        for (int y = minY; y <= maxY; ++y) {
            for (int x = minX; x <= maxX; ++x) {
                const float t = clampf(((x - x0) * dx + (y - y0) * dy) * invLen2, 0.0f, 1.0f);
                const float px = x0 + dx * t;
                const float py = y0 + dy * t;
                const float dist = std::hypot(x - px, y - py);
                if (dist > thicknessPx * 2.1f) continue;
                const float halo = clampf(1.0f - dist / (thicknessPx * 2.1f), 0.0f, 1.0f);
                blendPixel(x, y, outerCol, alpha * halo * halo * 0.85f, true);
                if (dist < thicknessPx * 0.65f) {
                    const float core = 1.0f - dist / (thicknessPx * 0.65f);
                    blendPixel(x, y, coreCol, alpha * core, true);
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // 2D HUD Drawing & Crisp 5x7 Pixel Font
    // -----------------------------------------------------------------------
    void fillRect(int x, int y, int w, int h, Color3 col, float alpha = 1.0f, bool additive = false) {
        const int x0 = std::max(0, x), y0 = std::max(0, y);
        const int x1 = std::min(kWidth, x + w), y1 = std::min(kHeight, y + h);
        for (int py = y0; py < y1; ++py) {
            for (int px = x0; px < x1; ++px) {
                blendPixel(px, py, col, alpha, additive);
            }
        }
    }

    void drawRectBorder(int x, int y, int w, int h, int t, Color3 col, float alpha = 1.0f) {
        fillRect(x, y, w, t, col, alpha);
        fillRect(x, y + h - t, w, t, col, alpha);
        fillRect(x, y, t, h, col, alpha);
        fillRect(x + w - t, y, t, h, col, alpha);
    }

    void drawCircleFilled(int cxp, int cyp, int r, Color3 col, float alpha = 1.0f, bool additive = false) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dy * dy <= r * r) {
                    blendPixel(cxp + dx, cyp + dy, col, alpha, additive);
                }
            }
        }
    }

    void drawHatchedRect(int x, int y, int w, int h, Color3 baseCol, Color3 stripeCol, float alpha = 0.92f) {
        const int x0 = std::max(0, x), y0 = std::max(0, y);
        const int x1 = std::min(kWidth, x + w), y1 = std::min(kHeight, y + h);
        for (int py = y0; py < y1; ++py) {
            for (int px = x0; px < x1; ++px) {
                const bool stripe = (((px + py) / 4) & 1) == 0;
                blendPixel(px, py, stripe ? stripeCol : baseCol, alpha, false);
            }
        }
    }

    static std::array<uint8_t, 7> glyph5x7(char c) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        switch (c) {
            case 'A': return {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11};
            case 'B': return {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E};
            case 'C': return {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E};
            case 'D': return {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C};
            case 'E': return {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F};
            case 'F': return {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10};
            case 'G': return {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F};
            case 'H': return {0x11,0x11,0x11,0x1F,0x11,0x11,0x11};
            case 'I': return {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E};
            case 'J': return {0x07,0x02,0x02,0x02,0x12,0x12,0x0C};
            case 'K': return {0x11,0x12,0x14,0x18,0x14,0x12,0x11};
            case 'L': return {0x10,0x10,0x10,0x10,0x10,0x10,0x1F};
            case 'M': return {0x11,0x1B,0x15,0x15,0x11,0x11,0x11};
            case 'N': return {0x11,0x19,0x15,0x13,0x11,0x11,0x11};
            case 'O': return {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E};
            case 'P': return {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10};
            case 'Q': return {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D};
            case 'R': return {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11};
            case 'S': return {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E};
            case 'T': return {0x1F,0x04,0x04,0x04,0x04,0x04,0x04};
            case 'U': return {0x11,0x11,0x11,0x11,0x11,0x11,0x0E};
            case 'V': return {0x11,0x11,0x11,0x11,0x11,0x0A,0x04};
            case 'W': return {0x11,0x11,0x11,0x15,0x15,0x1B,0x11};
            case 'X': return {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11};
            case 'Y': return {0x11,0x11,0x0A,0x04,0x04,0x04,0x04};
            case 'Z': return {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F};
            case '0': return {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E};
            case '1': return {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E};
            case '2': return {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F};
            case '3': return {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E};
            case '4': return {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02};
            case '5': return {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E};
            case '6': return {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E};
            case '7': return {0x1F,0x01,0x02,0x04,0x08,0x08,0x08};
            case '8': return {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E};
            case '9': return {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C};
            case '+': return {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
            case '-': return {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
            case '.': return {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
            case ':': return {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00};
            case '/': return {0x01,0x02,0x02,0x04,0x08,0x08,0x10};
            case '!': return {0x04,0x04,0x04,0x04,0x04,0x00,0x04};
            case '%': return {0x19,0x19,0x02,0x04,0x08,0x13,0x13};
            case '(': return {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
            case ')': return {0x08,0x04,0x02,0x02,0x02,0x04,0x08};
            case '&': return {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D};
            case '|': return {0x04,0x04,0x04,0x04,0x04,0x04,0x04};
            case '*': return {0x00,0x04,0x15,0x0E,0x15,0x04,0x00};
            case '[': return {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E};
            case ']': return {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E};
            case '>': return {0x10,0x08,0x04,0x02,0x04,0x08,0x10};
            case '<': return {0x02,0x04,0x08,0x10,0x08,0x04,0x02};
            case '=': return {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00};
            case '#': return {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00};
            case '_': return {0x00,0x00,0x00,0x00,0x00,0x00,0x1F};
            case ',': return {0x00,0x00,0x00,0x00,0x04,0x04,0x08};
            case '\'': return {0x04,0x04,0x08,0x00,0x00,0x00,0x00};
            default:  return {0x00,0x00,0x00,0x00,0x00,0x00,0x00};
        }
    }

    void drawText(int x, int y, const std::string& text, int scale, Color3 col, float alpha = 1.0f, bool shadow = true) {
        int curX = x;
        for (char c : text) {
            const auto g = glyph5x7(c);
            for (int r = 0; r < 7; ++r) {
                for (int b = 0; b < 5; ++b) {
                    if (g[r] & (1 << (4 - b))) {
                        if (shadow) {
                            fillRect(curX + b * scale + std::max(1, scale / 2),
                                     y + r * scale + std::max(1, scale / 2),
                                     scale, scale, {0.03f, 0.03f, 0.04f}, alpha * 0.85f);
                        }
                        fillRect(curX + b * scale, y + r * scale, scale, scale, col, alpha);
                    }
                }
            }
            curX += 6 * scale;
        }
    }

    int textWidth(const std::string& text, int scale) const {
        return text.empty() ? 0 : static_cast<int>(text.size()) * 6 * scale - scale;
    }

    void drawTextCentered(int cxPos, int y, const std::string& text, int scale, Color3 col, float alpha = 1.0f) {
        drawText(cxPos - textWidth(text, scale) / 2, y, text, scale, col, alpha, true);
    }
};

// ---------------------------------------------------------------------------
// Arena Drawing (with physical clearWalkingRoom floor ward outline!)
// ---------------------------------------------------------------------------
inline void drawArena(Framebuffer& fb, float worldT, const PlayspaceLocomotion& loco) {
    constexpr int kRings = 4;
    constexpr int kWedges = 16;
    const float rSteps[kRings + 1] = {0.0f, 1.8f, 3.6f, 5.4f, 7.0f};
    const Vec3f up{0, 1, 0};

    for (int r = 0; r < kRings; ++r) {
        for (int w = 0; w < kWedges; ++w) {
            const float a0 = (w / static_cast<float>(kWedges)) * 2.0f * kPi;
            const float a1 = ((w + 1) / static_cast<float>(kWedges)) * 2.0f * kPi;
            const float r0 = rSteps[r], r1 = rSteps[r + 1];
            const Vec3f p0{std::cos(a0) * r0, 0.0f, std::sin(a0) * r0};
            const Vec3f p1{std::cos(a1) * r0, 0.0f, std::sin(a1) * r0};
            const Vec3f p2{std::cos(a1) * r1, 0.0f, std::sin(a1) * r1};
            const Vec3f p3{std::cos(a0) * r1, 0.0f, std::sin(a0) * r1};
            const bool alt = ((r + w) & 1) == 0;
            const Color3 tileCol = alt ? hexColor(0x23262e) : hexColor(0x1b1e26);
            if (r == 0) {
                fb.drawWorldTri(p0, p2, p3, up, up, up, tileCol);
            } else {
                fb.drawWorldTri(p0, p1, p2, up, up, up, tileCol);
                fb.drawWorldTri(p0, p2, p3, up, up, up, tileCol);
            }
        }
    }

    // 2.0 m Ossuary brass grid lines
    const Color3 gridCol = hexColor(0x7c633b);
    for (int v = -4; v <= 4; v += 2) {
        fb.drawBox(Mat4::translate({0.0f, 0.008f, static_cast<float>(v)}), 9.6f, 0.012f, 0.032f, gridCol, gridCol * 0.15f);
        fb.drawBox(Mat4::translate({static_cast<float>(v), 0.008f, 0.0f}), 0.032f, 0.012f, 9.6f, gridCol, gridCol * 0.15f);
    }

    // Diegetic teal clearWalkingRoom STAGE boundary on the ossuary floor
    if (loco.has_clear_room) {
        const float cx = loco.clear_room.center.x;
        const float cz = loco.clear_room.center.z;
        const float w = loco.clear_room.area.width;
        const float d = loco.clear_room.area.depth;
        const Color3 stageCol = hexColor(0x45c8d6);
        fb.drawBox(Mat4::translate({cx, 0.014f, cz - d * 0.5f}), w, 0.012f, 0.038f, stageCol, stageCol * 0.45f, false, true);
        fb.drawBox(Mat4::translate({cx, 0.014f, cz + d * 0.5f}), w, 0.012f, 0.038f, stageCol, stageCol * 0.45f, false, true);
        fb.drawBox(Mat4::translate({cx - w * 0.5f, 0.014f, cz}), 0.038f, 0.012f, d, stageCol, stageCol * 0.45f, false, true);
        fb.drawBox(Mat4::translate({cx + w * 0.5f, 0.014f, cz}), 0.038f, 0.012f, d, stageCol, stageCol * 0.45f, false, true);
    }

    // Oxblood perimeter ward ring
    fb.drawRingXZ({0.0f, 0.014f, 0.0f}, 4.30f, 4.46f, 32, hexColor(0x8e332d), 0.78f, false);

    // 8 Gothic columns, overhead arches, and brass candlelight braziers
    const Color3 stoneCol = hexColor(0x323640);
    const Color3 brassCol = hexColor(0xa68348);
    const Color3 flameCol = hexColor(0xffb44c);
    const float colR = 5.65f;
    for (int i = 0; i < 8; ++i) {
        const float ang = (i / 8.0f) * 2.0f * kPi + kPi / 8.0f;
        const float cx = std::cos(ang) * colR;
        const float cz = std::sin(ang) * colR;
        fb.drawCylinder({cx, 0.0f, cz}, 0.30f, 0.24f, 4.8f, 6, stoneCol);
        fb.drawBox(Mat4::translate({cx, 0.15f, cz}), 0.72f, 0.30f, 0.72f, hexColor(0x292d36));
        fb.drawBox(Mat4::translate({cx, 4.65f, cz}), 0.78f, 0.32f, 0.78f, brassCol * 0.65f);

        const float ang2 = ((i + 1) / 8.0f) * 2.0f * kPi + kPi / 8.0f;
        const Vec3f pA{cx, 4.75f, cz};
        const Vec3f pB{std::cos(ang2) * colR, 4.75f, std::sin(ang2) * colR};
        const Vec3f mid = (pA + pB) * 0.5f;
        const float span = len3(pB - pA);
        const float yaw = std::atan2(pB.x - pA.x, pB.z - pA.z);
        fb.drawBox(Mat4::translate(mid) * Mat4::rotY(yaw), 0.34f, 0.42f, span, hexColor(0x272a33));

        const float bx = std::cos(ang) * (colR - 0.68f);
        const float bz = std::sin(ang) * (colR - 0.68f);
        fb.drawCylinder({bx, 0.0f, bz}, 0.12f, 0.09f, 1.26f, 6, hexColor(0x2a2724));
        fb.drawCylinder({bx, 1.24f, bz}, 0.14f, 0.24f, 0.22f, 6, brassCol);

        const float flick = 0.05f * std::sin(worldT * 9.0f + i * 1.3f);
        fb.drawGlowSprite({bx, 1.62f + flick, bz}, 0.46f + flick, hexColor(0xff7e26), 0.58f, true);
        fb.drawGlowSprite({bx, 1.58f + flick, bz}, 0.18f, flameCol, 0.92f, true);
    }

    // Floating dust motes
    for (int i = 0; i < 42; ++i) {
        const float seed = i * 1.6180339f;
        const float a = seed * 6.28f + worldT * 0.07f;
        const float rad = 1.0f + std::fmod(seed * 3.7f, 4.2f);
        const float y = 0.35f + std::fmod(seed * 2.1f + worldT * 0.18f, 3.2f);
        fb.drawGlowSprite({std::cos(a) * rad, y, std::sin(a) * rad}, 0.045f, hexColor(0xf4cfa0), 0.42f, true);
    }
}

inline std::string toUpperAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        if (c == '_') c = ' ';
        else if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return out;
}


// ---------------------------------------------------------------------------
// First-Person Viewmodel (Real CC0 MD3 Weapon from kRoster24 + Oxblood/Brass Hands)
// ---------------------------------------------------------------------------
inline void drawViewmodel(Framebuffer& fb,
                   WeaponClass activeCls,
                   const Md3Model& wm,
                   float animT,
                   float swingPhase,
                   float recoilPhase,
                   float coinTossPhase,
                   float cylFlickPhase,
                   bool spinShieldOn,
                   float leverPhase,
                   Color3 accentEmissive) {
    fb.clearDepth();

    const Color3 gloveCol = hexColor(0x6b2226);
    const Color3 cuffCol = hexColor(0xc99c4c);

    const float bobX = std::sin(animT * 5.2f) * 0.012f;
    const float bobY = std::abs(std::cos(animT * 5.2f)) * 0.014f;

    Vec3f rPos{0.27f + bobX, -0.24f - bobY, -0.44f};
    float rPitch = 0.0f, rYaw = 0.0f, rRoll = 0.0f;

    if (activeCls == WeaponClass::Sword) {
        if (swingPhase > 0.0f) {
            const float s = std::sin(swingPhase * kPi);
            rPos.x -= s * 0.36f;
            rPos.y += s * 0.10f;
            rPos.z -= s * 0.14f;
            rYaw += s * 1.15f;
            rRoll += s * 1.25f;
            rPitch -= s * 0.35f;
        }
    } else if (activeCls == WeaponClass::Pistol) {
        rPos.z += recoilPhase * 0.08f;
        rPitch += recoilPhase * 0.42f;
        if (cylFlickPhase > 0.0f) {
            const float f = std::sin(cylFlickPhase * kPi);
            rRoll -= f * 1.15f;
            rPos.x += f * 0.07f;
        }
    } else if (activeCls == WeaponClass::Polearm) {
        rPos = {0.22f + bobX, -0.26f - bobY, -0.46f};
        if (spinShieldOn) {
            rPos = {0.0f, -0.10f, -0.58f};
            rRoll = animT * 18.0f;
            rPitch = 0.15f;
        } else if (swingPhase > 0.0f) {
            const float s = std::sin(swingPhase * kPi);
            rPos.x -= s * 0.44f;
            rYaw += s * 1.35f;
            rRoll += s * 0.75f;
        }
    } else if (activeCls == WeaponClass::Rifle) {
        rPos = {0.20f + bobX * 0.7f, -0.23f - bobY * 0.7f, -0.42f + recoilPhase * 0.11f};
        rPitch += recoilPhase * 0.32f + std::sin(leverPhase * kPi) * 0.38f;
        rRoll -= std::sin(leverPhase * kPi) * 0.28f;
    }

    const Mat4 rHandM = Mat4::translate(rPos) * Mat4::rotY(rYaw) * Mat4::rotX(rPitch) * Mat4::rotZ(rRoll);
    fb.drawBox(rHandM, 0.082f, 0.064f, 0.130f, gloveCol, {0, 0, 0}, true);
    fb.drawBox(rHandM * Mat4::translate({0.0f, 0.0f, 0.072f}), 0.096f, 0.078f, 0.055f, cuffCol, {0, 0, 0}, true);

    Vec3f lPos{-0.29f - bobX, -0.27f - bobY, -0.42f};
    float lPitch = 0.0f;
    if (coinTossPhase > 0.0f) {
        const float s = std::sin(coinTossPhase * kPi);
        lPos.y += s * 0.24f;
        lPos.z -= s * 0.14f;
        lPitch += s * 0.65f;
    } else if (activeCls == WeaponClass::Polearm || activeCls == WeaponClass::Rifle) {
        lPos = {-0.08f + bobX * 0.5f, -0.23f - bobY * 0.5f, -0.58f + recoilPhase * 0.08f};
    }
    const Mat4 lHandM = Mat4::translate(lPos) * Mat4::rotX(lPitch);
    fb.drawBox(lHandM, 0.082f, 0.064f, 0.130f, gloveCol, {0, 0, 0}, true);
    fb.drawBox(lHandM * Mat4::translate({0.0f, 0.0f, 0.072f}), 0.096f, 0.078f, 0.055f, cuffCol, {0, 0, 0}, true);

    float wScale = 0.95f;
    Vec3f wOfs{0.0f, 0.02f, -0.05f};
    if (activeCls == WeaponClass::Sword) { wScale = 0.92f; wOfs = {0.0f, 0.03f, -0.06f}; }
    else if (activeCls == WeaponClass::Pistol) { wScale = 1.05f; wOfs = {0.0f, 0.04f, -0.08f}; }
    else if (activeCls == WeaponClass::Polearm) { wScale = 0.72f; wOfs = {-0.06f, 0.02f, -0.10f}; }
    else if (activeCls == WeaponClass::Rifle) { wScale = 0.92f; wOfs = {-0.05f, 0.05f, -0.04f}; }

    const Mat4 wepM = rHandM * Mat4::translate(wOfs) * Mat4::scale(wScale);
    fb.drawMd3(wm, wepM, animT * 8.0f, {1.0f, 1.0f, 1.0f}, accentEmissive, true);

    if (activeCls == WeaponClass::Polearm && spinShieldOn) {
        const Mat4 shM = Mat4::translate({0.0f, -0.05f, -0.76f}) * Mat4::rotZ(animT * 16.0f);
        fb.drawBox(shM, 0.78f, 0.042f, 0.018f, hexColor(0xf5c85b), hexColor(0xf5c85b) * 0.4f, true, true);
        fb.drawBox(shM * Mat4::rotZ(kPi * 0.5f), 0.78f, 0.042f, 0.018f, hexColor(0xf5c85b), hexColor(0xf5c85b) * 0.4f, true, true);
        for (int i = 0; i < 24; ++i) {
            const float a0 = (i / 24.0f) * 2.0f * kPi;
            const float a1 = ((i + 1) / 24.0f) * 2.0f * kPi;
            const Vec3f p0{std::cos(a0) * 0.30f, -0.05f + std::sin(a0) * 0.30f, -0.76f};
            const Vec3f p1{std::cos(a0) * 0.37f, -0.05f + std::sin(a0) * 0.37f, -0.76f};
            const Vec3f p2{std::cos(a1) * 0.37f, -0.05f + std::sin(a1) * 0.37f, -0.76f};
            const Vec3f p3{std::cos(a1) * 0.30f, -0.05f + std::sin(a1) * 0.30f, -0.76f};
            Framebuffer::ClipVert c0{p0, {0, 0}, hexColor(0x5ef2d6)};
            Framebuffer::ClipVert c1{p1, {0, 0}, hexColor(0x5ef2d6)};
            Framebuffer::ClipVert c2{p2, {0, 0}, hexColor(0x5ef2d6)};
            Framebuffer::ClipVert c3{p3, {0, 0}, hexColor(0x5ef2d6)};
            fb.rasterTri(c0, c1, c2, nullptr, 0.72f, true, false, false);
            fb.rasterTri(c0, c2, c3, nullptr, 0.72f, true, false, false);
        }
    }
}

} // namespace
