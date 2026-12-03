// Vesper Ossuary — Iteration 02: Ossuary Deflection & Posture Duel
// Synthetic Gameplay 3D Renderer (C++20)
//
// Drives the REAL C++20 simulation (02_sekiro_posture_duel/sim.hpp + roster_24.hpp)
// while loading real PSX MD3 enemies (prototypes/cc0_enemy_roster_psx/) and real
// CC0 Infirmary Relic MD3 weapons (prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/).
// Streams 600 raw 1280x720 RGB24 frames (20.0 s @ 30 fps) to stdout for ffmpeg.

#include "sim.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::posture_duel;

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

bool loadTGA(const std::string& path, Texture& out) {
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
// MD3 v15 (IDP3) Loader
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

bool loadMD3(const std::string& md3Path,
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
// Software 3D Framebuffer + Z-Buffer + 5x7 Pixel Font
// ---------------------------------------------------------------------------
struct LightEnv {
    Vec3f keyDir = norm3({2.8f, 7.0f, 3.2f});
    Color3 keyCol = hexColor(0xffdcb2) * 1.18f;
    Vec3f rimDir = norm3({-4.5f, 3.6f, -4.5f});
    Color3 rimCol = hexColor(0x64b8cf) * 0.78f;
    Color3 hemiSky = hexColor(0x7694b4) * 0.44f;
    Color3 hemiGnd = hexColor(0x2b1714) * 0.34f;
    Color3 fogCol = hexColor(0x090b10);
    float fogDensity = 0.052f;
    std::array<Vec3f, 4> candles;
    std::array<float, 4> candleIntensity;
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

    void clearDepth() { std::fill(zbuf.begin(), zbuf.end(), 1e9f); }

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
                    Color3 l = hexColor(0x525a6c) * 0.58f
                             + hexColor(0xffdcb2) * (ndl * 1.18f)
                             + hexColor(0x64b8cf) * (rim * 0.68f)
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
        const float rPx = clampf(worldRadius * fy / depth, 1.5f, 200.0f);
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
    // 2D HUD Primitives & Crisp 5x7 Pixel Font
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

    void fillCircle2D(int cx0, int cy0, int r, Color3 col, float alpha = 1.0f, bool additive = false) {
        const int r2 = r * r;
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dy * dy <= r2) {
                    blendPixel(cx0 + dx, cy0 + dy, col, alpha, additive);
                }
            }
        }
    }

    void drawLine2D(int x0, int y0, int x1, int y1, Color3 col, float alpha = 1.0f, int thickness = 1) {
        const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        if (steps == 0) {
            fillRect(x0, y0, thickness, thickness, col, alpha);
            return;
        }
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / steps;
            const int px = static_cast<int>(std::round(x0 + (x1 - x0) * t));
            const int py = static_cast<int>(std::round(y0 + (y1 - y0) * t));
            fillRect(px - thickness / 2, py - thickness / 2, thickness, thickness, col, alpha);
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
            case '_': return {0x00,0x00,0x00,0x00,0x00,0x00,0x1F};
            case '.': return {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
            case ':': return {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00};
            case '/': return {0x01,0x02,0x02,0x04,0x08,0x08,0x10};
            case '!': return {0x04,0x04,0x04,0x04,0x04,0x00,0x04};
            case '%': return {0x19,0x19,0x02,0x04,0x08,0x13,0x13};
            case '(': return {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
            case ')': return {0x08,0x04,0x02,0x02,0x02,0x04,0x08};
            case '&': return {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D};
            case '|': return {0x04,0x04,0x04,0x04,0x04,0x04,0x04};
            case '#': return {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00};
            case '[': return {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E};
            case ']': return {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E};
            case '>': return {0x10,0x08,0x04,0x02,0x04,0x08,0x10};
            case '<': return {0x02,0x04,0x08,0x10,0x08,0x04,0x02};
            case '=': return {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00};
            case ',': return {0x00,0x00,0x00,0x00,0x04,0x04,0x08};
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
                                     scale, scale, {0.03f, 0.03f, 0.04f}, alpha * 0.88f);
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
// VFX Structs
// ---------------------------------------------------------------------------
struct BeamVfx {
    Vec3f a, b;
    Color3 outerCol, coreCol;
    float thickness = 8.0f;
    float life = 0.0f, maxLife = 0.35f;
};

struct ParticleVfx {
    Vec3f pos, vel;
    Color3 col;
    float radius = 0.05f;
    float life = 0.0f, maxLife = 0.45f;
};

// ---------------------------------------------------------------------------
// Sim Helper Poses (matching check_sim.cpp)
// ---------------------------------------------------------------------------
PhysicalRoom makeOssuaryRoom() {
    PhysicalRoom room{};
    room.floor = {
        {-1.8f, 0.f, -1.8f},
        { 1.8f, 0.f, -1.8f},
        { 1.8f, 0.f,  1.8f},
        {-1.8f, 0.f,  1.8f},
    };
    return room;
}

hands::Pose makePose(iron::Vec3 p, iron::Quaternion q = {0.f, 0.f, 0.f, 1.f}) {
    return {p, iron::normalized(q)};
}

iron::Quaternion verticalBladeQ() {
    return hands::axisAngle({1.f, 0.f, 0.f}, iron::pi * 0.5f);
}

iron::Quaternion horizontalBladeQ() {
    return hands::axisAngle({0.f, 1.f, 0.f}, -iron::pi * 0.5f);
}

iron::Quaternion tiltedVerticalBladeQ(float deg) {
    const float rad = deg * (iron::pi / 180.f);
    return iron::normalized(iron::compose(hands::axisAngle({0.f, 0.f, -1.f}, rad), verticalBladeQ()));
}

// ---------------------------------------------------------------------------
// Ossuary Dueling Arena
// ---------------------------------------------------------------------------
void drawArena(Framebuffer& fb, float worldT, const ClearRoom& clearRoom) {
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

    // Diegetic STAGE clearWalkingRoom floor boundary inlay (desaturated teal)
    const float hw = clearRoom.area.width * 0.5f;
    const float hd = clearRoom.area.depth * 0.5f;
    const Color3 stageCol = hexColor(0x45a8a0);
    fb.drawBox(Mat4::translate({0.0f, 0.014f, -hd}), hw * 2.0f, 0.012f, 0.035f, stageCol, stageCol * 0.35f);
    fb.drawBox(Mat4::translate({0.0f, 0.014f,  hd}), hw * 2.0f, 0.012f, 0.035f, stageCol, stageCol * 0.35f);
    fb.drawBox(Mat4::translate({-hw, 0.014f, 0.0f}), 0.035f, 0.012f, hd * 2.0f, stageCol, stageCol * 0.35f);
    fb.drawBox(Mat4::translate({ hw, 0.014f, 0.0f}), 0.035f, 0.012f, hd * 2.0f, stageCol, stageCol * 0.35f);

    // Oxblood dueling circle
    fb.drawRingXZ({0.0f, 0.014f, -0.75f}, 2.40f, 2.52f, 32, hexColor(0x8e332d), 0.78f, false);

    // 8 Gothic columns, arches & brass candlelight braziers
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

    // Floating ash & candlelight dust motes
    for (int i = 0; i < 36; ++i) {
        const float seed = i * 1.6180339f;
        const float a = seed * 6.28f + worldT * 0.07f;
        const float rad = 1.0f + std::fmod(seed * 3.7f, 4.0f);
        const float y = 0.35f + std::fmod(seed * 2.1f + worldT * 0.18f, 3.2f);
        fb.drawGlowSprite({std::cos(a) * rad, y, std::sin(a) * rad}, 0.042f, hexColor(0xf4cfa0), 0.40f, true);
    }
}

// ---------------------------------------------------------------------------
// First-Person 6DoF Viewmodel (Real CC0 Infirmary Relic MD3 + Hands)
// ---------------------------------------------------------------------------
void drawViewmodel(Framebuffer& fb,
                   const WeaponSpec& spec,
                   const Md3Model& wm,
                   float animT,
                   float guardRaise,      // 0 = idle, 1 = vertical/horizontal deflect guard
                   bool guardHorizontal,  // true for horizontal deflect rail
                   float swingPhase,
                   float thrustPhase,
                   float recoilPhase,
                   bool spinShieldOn,
                   float leverPhase,
                   bool twoHanded,
                   Color3 accentEmissive) {
    fb.clearDepth();

    const Color3 gloveCol = hexColor(0x6b2226);
    const Color3 cuffCol = hexColor(0xc99c4c);

    const float bobX = std::sin(animT * 4.8f) * 0.010f;
    const float bobY = std::abs(std::cos(animT * 4.8f)) * 0.012f;

    Vec3f rPos{0.26f + bobX, -0.23f - bobY, -0.44f};
    float rPitch = 0.0f, rYaw = 0.0f, rRoll = 0.0f;

    if (spec.weapon_class == WeaponClass::Sword) {
        if (thrustPhase > 0.0f) {
            const float s = std::sin(thrustPhase * kPi);
            rPos = {0.26f - s * 0.22f, -0.22f + s * 0.16f, -0.44f - s * 0.28f};
            rPitch = -s * 0.18f;
            rYaw = s * 0.12f;
        } else if (swingPhase > 0.0f) {
            const float s = std::sin(swingPhase * kPi);
            rPos.x -= s * 0.36f;
            rPos.y += s * 0.10f;
            rPos.z -= s * 0.12f;
            rYaw += s * 1.15f;
            rRoll += s * 1.10f;
        } else if (guardRaise > 0.01f) {
            // Raise blade right into 6DoF deflection plane!
            rPos.x -= guardRaise * 0.24f;
            rPos.y += guardRaise * 0.14f;
            rPos.z -= guardRaise * 0.08f;
            if (guardHorizontal) {
                rRoll += guardRaise * 1.38f;
                rPitch += guardRaise * 0.25f;
            } else {
                rPitch += guardRaise * 0.92f;
                rYaw += guardRaise * 0.22f;
            }
        }
    } else if (spec.weapon_class == WeaponClass::Pistol) {
        rPos = {0.22f + bobX * 0.6f, -0.20f - bobY * 0.6f, -0.46f + recoilPhase * 0.09f};
        rPitch += recoilPhase * 0.45f;
    } else if (spec.weapon_class == WeaponClass::Polearm) {
        rPos = {0.20f + bobX, -0.24f - bobY, -0.46f};
        if (spinShieldOn) {
            rPos = {0.0f, -0.10f, -0.58f};
            rRoll = animT * 18.0f;
            rPitch = 0.14f;
        } else if (swingPhase > 0.0f) {
            const float s = std::sin(swingPhase * kPi);
            rPos.x -= s * 0.44f;
            rPos.y += s * 0.18f;
            rYaw += s * 1.30f;
            rRoll += s * 0.85f;
        }
    } else if (spec.weapon_class == WeaponClass::Rifle) {
        rPos = {0.19f + bobX * 0.6f, -0.22f - bobY * 0.6f, -0.42f + recoilPhase * 0.12f};
        rPitch += recoilPhase * 0.34f + std::sin(leverPhase * kPi) * 0.42f;
        rRoll -= std::sin(leverPhase * kPi) * 0.32f;
    }

    const Mat4 rHandM = Mat4::translate(rPos) * Mat4::rotY(rYaw) * Mat4::rotX(rPitch) * Mat4::rotZ(rRoll);
    fb.drawBox(rHandM, 0.080f, 0.062f, 0.125f, gloveCol, {0, 0, 0}, true);
    fb.drawBox(rHandM * Mat4::translate({0.0f, 0.0f, 0.070f}), 0.094f, 0.076f, 0.052f, cuffCol, {0, 0, 0}, true);

    // Left hand
    Vec3f lPos{-0.29f - bobX, -0.27f - bobY, -0.42f};
    if (twoHanded) {
        lPos = {-0.07f + bobX * 0.5f, -0.22f - bobY * 0.5f, -0.58f + recoilPhase * 0.08f};
    }
    const Mat4 lHandM = Mat4::translate(lPos);
    fb.drawBox(lHandM, 0.080f, 0.062f, 0.125f, gloveCol, {0, 0, 0}, true);
    fb.drawBox(lHandM * Mat4::translate({0.0f, 0.0f, 0.070f}), 0.094f, 0.076f, 0.052f, cuffCol, {0, 0, 0}, true);

    float wScale = 0.92f;
    Vec3f wOfs{0.0f, 0.02f, -0.05f};
    if (spec.weapon_class == WeaponClass::Sword) { wScale = 0.90f; wOfs = {0.0f, 0.03f, -0.06f}; }
    else if (spec.weapon_class == WeaponClass::Pistol) { wScale = 1.05f; wOfs = {0.0f, 0.04f, -0.08f}; }
    else if (spec.weapon_class == WeaponClass::Polearm) { wScale = 0.68f; wOfs = {-0.06f, 0.02f, -0.10f}; }
    else if (spec.weapon_class == WeaponClass::Rifle) { wScale = 0.90f; wOfs = {-0.05f, 0.05f, -0.04f}; }

    const Mat4 wepM = rHandM * Mat4::translate(wOfs) * Mat4::scale(wScale);
    fb.drawMd3(wm, wepM, animT * 8.0f, {1.0f, 1.0f, 1.0f}, accentEmissive, true);

    // Polearm Mode 3: Front Pinwheel Spin Shield VFX
    if (spec.weapon_class == WeaponClass::Polearm && spinShieldOn) {
        const Mat4 shM = Mat4::translate({0.0f, -0.05f, -0.76f}) * Mat4::rotZ(animT * 18.0f);
        fb.drawBox(shM, 0.78f, 0.040f, 0.018f, hexColor(0xf5c85b), hexColor(0xf5c85b) * 0.45f, true, true);
        fb.drawBox(shM * Mat4::rotZ(kPi * 0.5f), 0.78f, 0.040f, 0.018f, hexColor(0xf5c85b), hexColor(0xf5c85b) * 0.45f, true, true);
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

// ---------------------------------------------------------------------------
// Iteration 02 Sekiro x Bloodborne Posture Duel HUD
// ---------------------------------------------------------------------------
void drawPostureDuelHud(Framebuffer& fb,
                        const PostureDuelSim& sim,
                        int activeWepIdx,
                        const std::string& actCaption,
                        const std::string& centerBanner,
                        Color3 centerBannerCol,
                        float centerBannerAlpha,
                        const std::vector<Vec2f>& footTrail,
                        float simTimeS,
                        bool showFinaleOverlay) {
    const Color3 panelBg = hexColor(0x0b0c12);
    const Color3 brassBorder = hexColor(0xb8924a);
    const Color3 oxblood = hexColor(0xc92a2a);
    const Color3 amber = hexColor(0xffb830);
    const Color3 crimson = hexColor(0xff2438);
    const Color3 teal = hexColor(0x5ef2d6);
    const Color3 bone = hexColor(0xece3d3);
    const Color3 muted = hexColor(0x9aa4b4);

    // -----------------------------------------------------------------------
    // 1. TOP-LEFT: Title & Act Pill
    // -----------------------------------------------------------------------
    fb.fillRect(18, 16, 365, 58, panelBg, 0.80f);
    fb.drawRectBorder(18, 16, 365, 58, 2, brassBorder, 0.78f);
    fb.fillRect(18, 16, 6, 58, oxblood, 0.95f);
    fb.drawText(32, 24, "ITER 02 // POSTURE DUEL", 2, hexColor(0xe8c47a));
    fb.drawText(32, 48, actCaption, 2, bone);

    // -----------------------------------------------------------------------
    // 2. TOP-CENTER: ENEMY POSTURE BAR (Bright Amber -> Flashing Crimson) + HP
    // -----------------------------------------------------------------------
    const int epW = 420;
    const int epX = kWidth / 2 - epW / 2;
    const int epY = 16;
    const bool eBroken = (sim.enemy.phase == EnemyPhase::PostureBroken);
    const bool flashOn = (std::sin(simTimeS * 24.0f) > 0.0f);
    const float ePostPct = clampf(sim.enemy.posture / std::max(1.0f, sim.enemy.max_posture), 0.0f, 1.0f);
    const float eHpPct = clampf(sim.enemy.hp / std::max(1.0f, sim.enemy.max_hp), 0.0f, 1.0f);

    fb.fillRect(epX - 10, epY, epW + 20, 74, panelBg, 0.82f);
    fb.drawRectBorder(epX - 10, epY, epW + 20, 74, 2,
                      eBroken ? (flashOn ? crimson : hexColor(0xffd84a)) : brassBorder, 0.90f);

    // Enemy name + Deathblow stock pips
    fb.drawText(epX, epY + 8, "SCYTHE WARDEN", 2, bone);
    for (int s = 0; s < 2; ++s) {
        const bool aliveStock = s < sim.enemy.deathblow_stocks;
        fb.fillCircle2D(epX + epW - 12 - s * 22, epY + 14, 7,
                        aliveStock ? crimson : hexColor(0x2a2428), 0.95f);
    }

    // Center-outward Sekiro-style Enemy Posture Bar
    const int pbY = epY + 28;
    const int pbH = 16;
    fb.fillRect(epX, pbY, epW, pbH, hexColor(0x1b1614), 0.95f);
    const Color3 ePostCol = eBroken ? (flashOn ? crimson : hexColor(0xff7838))
                                    : (ePostPct > 0.72f ? hexColor(0xff6b28) : amber);
    const int halfFill = static_cast<int>((epW * 0.5f) * ePostPct);
    fb.fillRect(kWidth / 2 - halfFill, pbY, halfFill * 2, pbH, ePostCol, 0.96f);
    fb.drawRectBorder(epX, pbY, epW, pbH, 1, eBroken ? crimson : brassBorder, 0.90f);

    // Label inside/next to Enemy Posture
    if (eBroken) {
        fb.drawTextCentered(kWidth / 2, pbY + 1, "POSTURE BROKEN! THRUST!", 2, hexColor(0xffffff));
    } else {
        std::ostringstream ps;
        ps << "POSTURE " << static_cast<int>(std::round(ePostPct * 100.0f)) << "%";
        fb.drawTextCentered(kWidth / 2, pbY + 1, ps.str(), 2, hexColor(0x111014));
    }

    // Enemy HP Bar + Armor/Guard Badges beneath Posture
    const int hpBarY = epY + 50;
    fb.fillRect(epX, hpBarY, epW, 10, hexColor(0x1b1214), 0.95f);
    fb.fillRect(epX, hpBarY, static_cast<int>(epW * eHpPct), 10, oxblood, 0.95f);
    fb.drawRectBorder(epX, hpBarY, epW, 10, 1, hexColor(0x7c633b), 0.75f);

    int badgeX = epX;
    if (sim.enemy.armor > 0.05f) {
        fb.fillRect(badgeX, epY + 63, 118, 12, hexColor(0x2d4a5c), 0.95f);
        fb.drawText(badgeX + 6, epY + 65, "ARMORED", 1, hexColor(0x8be8ff));
        badgeX += 126;
    }
    if (sim.enemy.guard_up) {
        fb.fillRect(badgeX, epY + 63, 98, 12, hexColor(0x523b1c), 0.95f);
        fb.drawText(badgeX + 6, epY + 65, "GUARD UP", 1, amber);
        badgeX += 106;
    }
    if (sim.enemy.cinder_burn_s > 0.05f) {
        fb.fillRect(badgeX, epY + 63, 98, 12, hexColor(0x5c2610), 0.95f);
        fb.drawText(badgeX + 6, epY + 65, "CINDER", 1, hexColor(0xff8c3a));
    }

    // -----------------------------------------------------------------------
    // 3. TOP-RIGHT: LIVE STAGE PLAYSPACE FLOOR RADAR (clearWalkingRoom)
    // -----------------------------------------------------------------------
    const int rdW = 228;
    const int rdH = 222;
    const int rdX = kWidth - rdW - 18;
    const int rdY = 16;
    fb.fillRect(rdX, rdY, rdW, rdH, panelBg, 0.84f);
    fb.drawRectBorder(rdX, rdY, rdW, rdH, 2,
                      (sim.locomotion.forward_lunge_active || sim.locomotion.crouched || sim.locomotion.dodge_lean_active)
                          ? teal
                          : brassBorder,
                      0.88f);
    fb.drawText(rdX + 10, rdY + 8, "STAGE FLOOR RADAR", 2, teal);

    // 3.2m x 3.2m clearWalkingRoom map box
    const int mapSize = 140;
    const int mapX = rdX + (rdW - mapSize) / 2;
    const int mapY = rdY + 30;
    fb.fillRect(mapX, mapY, mapSize, mapSize, hexColor(0x121820), 0.95f);
    fb.drawRectBorder(mapX, mapY, mapSize, mapSize, 2, hexColor(0x45a8a0), 0.90f);

    // Crosshairs for neutral anchor
    const int mcx = mapX + mapSize / 2;
    const int mcy = mapY + mapSize / 2;
    fb.drawLine2D(mapX + 4, mcy, mapX + mapSize - 4, mcy, hexColor(0x3a4a58), 0.6f, 1);
    fb.drawLine2D(mcx, mapY + 4, mcx, mapY + mapSize - 4, hexColor(0x3a4a58), 0.6f, 1);

    // Scale: 1.6m radius = mapSize/2 -> pxPerM = (mapSize/2) / 1.6f
    const float pxPerM = (mapSize * 0.5f) / 1.0f; // Zoomed 2.0m x 2.0m view inside 3.2m room for clear cm motion!
    // Mikiri forward lunge line (-0.22 m = up on radar)
    const int mikiriY = mcy - static_cast<int>(PlayspaceLocomotion::kForwardLungeMinM * pxPerM);
    fb.drawLine2D(mapX + 12, mikiriY, mapX + mapSize - 12, mikiriY,
                  sim.locomotion.forward_lunge_active ? hexColor(0xffd84a) : hexColor(0xa6463a), 0.85f, 1);
    // Lateral sidestep lines (+/- 0.16 m)
    const int sideDx = static_cast<int>(PlayspaceLocomotion::kDodgeLeanMinM * pxPerM);
    fb.drawLine2D(mcx - sideDx, mapY + 12, mcx - sideDx, mapY + mapSize - 12,
                  sim.locomotion.dodge_lean_active ? teal : hexColor(0x3b6e6a), 0.70f, 1);
    fb.drawLine2D(mcx + sideDx, mapY + 12, mcx + sideDx, mapY + mapSize - 12,
                  sim.locomotion.dodge_lean_active ? teal : hexColor(0x3b6e6a), 0.70f, 1);

    // Draw foot trail
    for (size_t i = 0; i < footTrail.size(); ++i) {
        const float a = static_cast<float>(i + 1) / static_cast<float>(footTrail.size() + 1);
        const int fx0 = mcx + static_cast<int>(footTrail[i].x * pxPerM);
        const int fy0 = mcy + static_cast<int>(footTrail[i].y * pxPerM);
        fb.fillCircle2D(fx0, fy0, 3, teal, a * 0.55f, true);
    }

    // Live player foot dot in STAGE
    const int dotX = std::clamp(mcx + static_cast<int>(sim.locomotion.head_stage_pos.x * pxPerM), mapX + 6, mapX + mapSize - 6);
    const int dotY = std::clamp(mcy + static_cast<int>(sim.locomotion.head_stage_pos.z * pxPerM), mapY + 6, mapY + mapSize - 6);
    const Color3 dotCol = sim.locomotion.forward_lunge_active ? hexColor(0xffd84a)
                        : (sim.locomotion.crouched ? hexColor(0xff7838)
                        : (sim.locomotion.dodge_lean_active ? teal : hexColor(0xffffff)));
    fb.fillCircle2D(dotX, dotY, 7, dotCol, 0.98f);
    fb.drawRectBorder(dotX - 8, dotY - 8, 16, 16, 1, dotCol, 0.65f);

    // Telemetry text below radar
    std::ostringstream radInfo;
    radInfo << std::fixed << std::setprecision(2)
            << "H:" << sim.locomotion.head_height_m << "M "
            << "FWD:" << static_cast<int>(std::round(sim.locomotion.forward_displacement_m * 100.0f)) << "CM";
    fb.drawText(rdX + 10, rdY + 178, radInfo.str(), 2, bone);

    std::string stanceStr = "STANCE: NEUTRAL";
    Color3 stanceCol = muted;
    if (sim.locomotion.forward_lunge_active) { stanceStr = "MIKIRI LUNGE!"; stanceCol = hexColor(0xffd84a); }
    else if (sim.locomotion.crouched) { stanceStr = "CROUCH <=1.15M"; stanceCol = hexColor(0xff8c3a); }
    else if (sim.locomotion.dodge_lean_active) { stanceStr = "SIDESTEP >=16CM"; stanceCol = teal; }
    fb.drawText(rdX + 10, rdY + 198, stanceStr, 2, stanceCol);

    // -----------------------------------------------------------------------
    // 4. BOTTOM-LEFT: PLAYER POSTURE BAR + HP BAR + 6DoF BLADE ANGLE
    // -----------------------------------------------------------------------
    const int plW = 365;
    const int plH = 112;
    const int plX = 18;
    const int plY = kHeight - plH - 16;
    fb.fillRect(plX, plY, plW, plH, panelBg, 0.84f);
    fb.drawRectBorder(plX, plY, plW, plH, 2,
                      sim.player.stagger_s > 0.0f ? crimson : brassBorder, 0.86f);

    // Player Posture Bar
    const float pPostPct = clampf(sim.player.posture / std::max(1.0f, sim.player.max_posture), 0.0f, 1.0f);
    std::ostringstream ppTxt;
    ppTxt << "PLAYER POSTURE " << static_cast<int>(std::round(pPostPct * 100.0f)) << "%";
    fb.drawText(plX + 14, plY + 10, ppTxt.str(), 2, pPostPct > 0.75f ? crimson : amber);

    const int pbX = plX + 14;
    const int pBarW = plW - 28;
    fb.fillRect(pbX, plY + 30, pBarW, 16, hexColor(0x1b1614), 0.95f);
    const int pHalf = static_cast<int>((pBarW * 0.5f) * pPostPct);
    fb.fillRect(pbX + pBarW / 2 - pHalf, plY + 30, pHalf * 2, 16,
                pPostPct > 0.80f ? crimson : amber, 0.95f);
    fb.drawRectBorder(pbX, plY + 30, pBarW, 16, 1, brassBorder, 0.78f);

    // Player HP Bar
    const float pHpPct = clampf(sim.player.hp / std::max(1.0f, sim.player.max_hp), 0.0f, 1.0f);
    std::ostringstream phTxt;
    phTxt << "HP " << static_cast<int>(std::round(sim.player.hp)) << "/100";
    fb.drawText(plX + 14, plY + 54, phTxt.str(), 2, bone);
    fb.fillRect(pbX, plY + 74, pBarW, 14, hexColor(0x1b1214), 0.95f);
    fb.fillRect(pbX, plY + 74, static_cast<int>(pBarW * pHpPct), 14, oxblood, 0.95f);
    fb.drawRectBorder(pbX, plY + 74, pBarW, 14, 1, brassBorder, 0.72f);

    // 6DoF Blade Alignment telemetry
    const auto angOpt = sim.currentDeflectAngleDeg();
    if (angOpt.has_value()) {
        std::ostringstream as;
        as << "6DOF RAIL: " << static_cast<int>(std::round(*angOpt)) << " DEG";
        fb.drawText(plX + 14, plY + 93, as.str(), 2,
                    (*angOpt <= kPerfectDeflectMaxAngleDeg) ? hexColor(0xffd84a) : muted);
    } else if (sim.rig.two_handed_braced) {
        fb.drawText(plX + 14, plY + 93, "2-HAND FOREGRIP BRACED", 2, teal);
    } else {
        fb.drawText(plX + 14, plY + 93, "1-HAND READY", 2, muted);
    }

    // -----------------------------------------------------------------------
    // 5. BOTTOM-RIGHT: KROSTER24 WEAPON CARD + 24-PIP ROSTER STRIP
    // -----------------------------------------------------------------------
    const auto& spec = weaponByIndex(static_cast<size_t>(activeWepIdx));
    const int wpW = 410;
    const int wpH = 112;
    const int wpX = kWidth - wpW - 18;
    const int wpY = kHeight - wpH - 16;
    fb.fillRect(wpX, wpY, wpW, wpH, panelBg, 0.84f);
    fb.drawRectBorder(wpX, wpY, wpW, wpH, 2, brassBorder, 0.86f);

    std::ostringstream wHdr;
    wHdr << "#" << std::setw(2) << std::setfill('0') << (activeWepIdx + 1)
         << "/24 " << spec.label;
    fb.drawText(wpX + 14, wpY + 10, wHdr.str(), 2, hexColor(0xffd85a));

    std::ostringstream wTrait;
    wTrait << "TRAIT: " << spec.trait_name;
    fb.drawText(wpX + 14, wpY + 34, wTrait.str(), 2, teal);

    std::ostringstream wStats;
    wStats << std::fixed << std::setprecision(2);
    if (spec.capacity > 0) {
        const int loaded = (spec.weapon_class == WeaponClass::Pistol)
                               ? sim.pistol.loadedCount()
                               : sim.rifle.totalRounds();
        wStats << "CAP:" << loaded << "/" << static_cast<int>(spec.capacity)
               << "  PST:" << static_cast<int>(spec.posture_damage)
               << "  " << weaponClassName(spec.weapon_class);
    } else {
        wStats << "REACH:" << spec.length_m << "M"
               << "  PST:" << static_cast<int>(spec.posture_damage)
               << "  WIN:" << static_cast<int>(std::round(spec.parry_window_s * 1000.0f)) << "MS";
    }
    fb.drawText(wpX + 14, wpY + 58, wStats.str(), 2, bone);

    // 24-weapon roster pip strip (highlights all cycled weapons + active weapon)
    fb.drawText(wpX + 14, wpY + 84, "ROSTER24", 1, muted);
    for (int i = 0; i < 24; ++i) {
        const bool used = ((sim.metrics.weapons_used_mask & (uint32_t{1} << i)) != 0u);
        const bool isAct = (i == activeWepIdx);
        const int px = wpX + 76 + i * 13;
        const int py = wpY + 83;
        Color3 c = isAct ? hexColor(0xffd84a) : (used ? teal : hexColor(0x282d38));
        fb.fillRect(px, py, 10, 14, c, 0.95f);
        if (isAct) fb.drawRectBorder(px - 1, py - 1, 12, 16, 1, hexColor(0xffffff), 0.95f);
    }

    // -----------------------------------------------------------------------
    // 6. PERILOUS CRIMSON WARNING CUE (when enemy winds up a Perilous attack)
    // -----------------------------------------------------------------------
    if (sim.enemy.phase == EnemyPhase::WindUp && sim.enemy.attack.isPerilous()) {
        const std::string pLabel =
            (sim.enemy.attack.kind == AttackKind::PerilousThrust)   ? "! PERILOUS THRUST -> MIKIRI LUNGE !" :
            (sim.enemy.attack.kind == AttackKind::PerilousSweep)    ? "! PERILOUS SWEEP -> CROUCH <=1.15M !" :
                                                                      "! PERILOUS OVERHEAD -> SIDESTEP !";
        const int pw = fb.textWidth(pLabel, 2) + 32;
        const int px = kWidth / 2 - pw / 2;
        const int py = 104;
        fb.fillRect(px, py, pw, 34, hexColor(0x3a080e), 0.90f);
        fb.drawRectBorder(px, py, pw, 34, 2, flashOn ? crimson : hexColor(0xff8c3a), 0.98f);
        fb.drawTextCentered(kWidth / 2, py + 10, pLabel, 2, hexColor(0xffd8d8));
    }

    // -----------------------------------------------------------------------
    // 7. CENTER ACTION BANNER
    // -----------------------------------------------------------------------
    if (centerBannerAlpha > 0.05f && !centerBanner.empty()) {
        const int bScale = (fb.textWidth(centerBanner, 3) > 640) ? 2 : 3;
        const int bw = fb.textWidth(centerBanner, bScale) + 32;
        const int bh = (bScale == 3) ? 42 : 32;
        const int by = (sim.enemy.phase == EnemyPhase::WindUp && sim.enemy.attack.isPerilous()) ? 148 : 104;
        fb.fillRect(kWidth / 2 - bw / 2, by, bw, bh, panelBg, 0.82f * centerBannerAlpha);
        fb.drawRectBorder(kWidth / 2 - bw / 2, by, bw, bh, 2, centerBannerCol, 0.94f * centerBannerAlpha);
        fb.drawTextCentered(kWidth / 2, by + (bh - 7 * bScale) / 2, centerBanner, bScale, centerBannerCol, centerBannerAlpha);
    }

    // -----------------------------------------------------------------------
    // 8. DEATHBLOW RETICLE ON EXPOSED WEAK POINT
    // -----------------------------------------------------------------------
    if (sim.enemy.isVisceralExposed()) {
        const auto wp = sim.enemy.weakPointWorld();
        float sx, sy, depth;
        if (fb.projectWorld({wp.x, wp.y, wp.z}, sx, sy, depth)) {
            const int rx = static_cast<int>(sx);
            const int ry = static_cast<int>(sy);
            const int rad = flashOn ? 24 : 20;
            fb.fillCircle2D(rx, ry, rad, crimson, 0.45f, true);
            fb.fillCircle2D(rx, ry, 10, crimson, 0.95f, false);
            fb.fillCircle2D(rx, ry, 4, hexColor(0xffffff), 0.98f, false);
            fb.drawRectBorder(rx - rad, ry - rad, rad * 2, rad * 2, 2, hexColor(0xffd84a), 0.90f);
        }
    }

    // -----------------------------------------------------------------------
    // 9. FINALE SUMMARY CARD (last 1.4 seconds)
    // -----------------------------------------------------------------------
    if (showFinaleOverlay) {
        const int fw = 520, fh = 128;
        const int fx = kWidth / 2 - fw / 2;
        const int fy = kHeight / 2 - fh / 2 + 120;
        fb.fillRect(fx, fy, fw, fh, panelBg, 0.88f);
        fb.drawRectBorder(fx, fy, fw, fh, 2, hexColor(0xffd84a), 0.95f);
        fb.drawTextCentered(kWidth / 2, fy + 14, "SHINOBI EXECUTION // DUEL COMPLETE", 2, hexColor(0xffd84a));
        std::ostringstream l1, l2, l3;
        l1 << "DEFLECTS: " << sim.metrics.perfect_deflections
           << "   MIKIRI: " << sim.metrics.mikiri_counters
           << "   EVADES: " << (sim.metrics.crouch_backstep_evades + sim.metrics.sidestep_evades);
        l2 << "PARRY-INT: " << sim.metrics.pistol_parry_interrupts
           << "   POLEARM: " << (sim.metrics.polearm_guard_sweeps + sim.metrics.polearm_spin_deflects)
           << "   SHATTER: " << sim.metrics.rifle_armor_shatters;
        l3 << "DEATHBLOWS: " << sim.metrics.visceral_deathblows
           << "   ROSTER CYCLED: " << sim.metrics.uniqueWeaponsUsed() << "/24";
        fb.drawTextCentered(kWidth / 2, fy + 44, l1.str(), 2, bone);
        fb.drawTextCentered(kWidth / 2, fy + 70, l2.str(), 2, teal);
        fb.drawTextCentered(kWidth / 2, fy + 96, l3.str(), 2, hexColor(0xff8c3a));
    }
}

} // namespace

int main() {
    // 1. Load real PSX MD3 enemies
    Md3Model mdlWarden, mdlSentinel, mdlButcher;
    const std::string enemyBase = "prototypes/cc0_enemy_roster_psx";
    if (!loadMD3(enemyBase + "/models/scythe_warden.md3", enemyBase, "skins/scythe_warden_9c7208163403.tga", true, mdlWarden) ||
        !loadMD3(enemyBase + "/models/kiru_sentinel.md3", enemyBase, "skins/kiru_sentinel_ba20d6d319e4.tga", true, mdlSentinel) ||
        !loadMD3(enemyBase + "/models/theatre_butcher.md3", enemyBase, "skins/theatre_butcher_a8e4372f2773.tga", true, mdlButcher)) {
        std::cerr << "ERROR: failed to load PSX MD3 enemy models\n";
        return 1;
    }

    // 2. Load 10 real CC0 Infirmary Relic MD3 weapons from kRoster24
    const std::string wepBase = "prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
    std::map<int, Md3Model> wepModels;
    const std::array<int, 10> demoWeaponIndices = {0, 1, 2, 5, 8, 10, 12, 14, 18, 20};
    for (int idx : demoWeaponIndices) {
        const auto& spec = weaponByIndex(static_cast<size_t>(idx));
        Md3Model mdl;
        const std::string fallbackSkin = (spec.weapon_class == WeaponClass::Sword)
                                             ? "skins/d219648097568bdc20d7.tga"
                                             : "skins/439ffc5338cfa9fcf8a1.tga";
        if (!loadMD3(wepBase + "/" + std::string(spec.model_path), wepBase, fallbackSkin, false, mdl)) {
            std::cerr << "ERROR: failed to load weapon MD3: " << spec.model_path << "\n";
            return 1;
        }
        wepModels[idx] = std::move(mdl);
    }

    // 3. Initialize REAL PostureDuelSim
    PostureDuelSim sim;
    sim.configurePlayspace(makeOssuaryRoom(), dungeon::Playspace{3.2f, 3.2f}, {0.f, 1.66f, 0.f});
    sim.enemy.position = {0.f, 0.f, -1.45f};
    sim.enemy.hp = sim.enemy.max_hp = 360.f;
    sim.enemy.posture = 0.f;
    sim.enemy.max_posture = 100.f;
    sim.enemy.deathblow_stocks = 2;

    int activeWepIdx = 2; // #2 Pallid Moon (Sword)
    sim.equipPrimary(activeWepIdx);

    // 4. Visual / VFX State
    Framebuffer fb;
    std::vector<BeamVfx> beams;
    std::vector<ParticleVfx> particles;
    std::vector<Vec2f> footTrail;

    std::string actCaption = "ACT I: 6DOF DEFLECT VS BLOCK";
    std::string centerBanner;
    Color3 centerBannerCol = hexColor(0xffd84a);
    float centerBannerTimer = 0.0f;

    float guardRaise = 0.0f;
    bool guardHorizontal = false;
    float swingPhase = 0.0f;
    float thrustPhase = 0.0f;
    float recoilPhase = 0.0f;
    float leverPhase = 0.0f;
    float enemyHitFlash = 0.0f;
    float screenFlash = 0.0f;
    Color3 screenFlashCol = hexColor(0xffd84a);
    bool spinShieldVis = false;

    auto setBanner = [&](const std::string& txt, Color3 col, float dur = 1.15f) {
        centerBanner = txt;
        centerBannerCol = col;
        centerBannerTimer = dur;
    };

    auto spawnSparks = [&](Vec3f origin, int count, Color3 col, float speed) {
        for (int i = 0; i < count; ++i) {
            const float a = (i * 2.39996f) + sim.sim_time_s * 17.0f;
            const float elev = ((i % 7) - 3) * 0.30f;
            ParticleVfx p;
            p.pos = origin;
            p.vel = Vec3f{std::cos(a), 0.50f + elev, std::sin(a)} * (speed * (0.65f + (i % 5) * 0.16f));
            p.col = col;
            p.radius = 0.055f;
            p.maxLife = 0.45f;
            p.life = p.maxLife;
            particles.push_back(p);
        }
    };

    auto enemyChestPos = [&]() -> Vec3f {
        const auto wp = sim.enemy.weakPointWorld();
        return {wp.x, wp.y, wp.z};
    };

    // Prime tracking
    const hands::Pose neutralHead = makePose({0.f, 1.66f, 0.f});
    const hands::Pose neutralLeft = makePose({-0.26f, 1.24f, -0.32f});
    const hands::Pose lowRight = makePose({0.25f, 1.05f, -0.35f}, horizontalBladeQ());
    sim.step(0.016f, neutralHead, neutralLeft, 0.f, 1.f, lowRight, 0.f, 1.f);

    // State machine flags for one-shot script triggers
    std::array<bool, 48> fired{};
    auto onceAt = [&](int idx, double t, double triggerS) -> bool {
        if (!fired[idx] && t >= triggerS) {
            fired[idx] = true;
            return true;
        }
        return false;
    };

    // Per-substep gesture runners
    bool runPolearmSpin = false;
    float polearmSpinAng = 0.0f;
    bool runPolearmSweep = false;
    float polearmSweepAng = 0.0f;
    bool runRifleLever = false;
    int rifleLeverStep = 0;
    bool runSwordCut = false;
    int swordCutStep = 0;
    bool runDeathblowThrust = false;
    int deathblowStep = 0;

    Vec3f smoothCam{0.0f, 1.66f, 0.72f};
    Vec3f smoothLook{0.0f, 1.32f, -1.45f};

    for (int frame = 0; frame < kTotalFrames; ++frame) {
        const double t = frame / static_cast<double>(kFps);
        constexpr float subDt = 1.0f / (kFps * 2.0f); // 60 Hz physics substeps

        // -------------------------------------------------------------------
        // Choreography Triggers (driving REAL PostureDuelSim)
        // -------------------------------------------------------------------

        // ACT I (0.0s - 3.8s): 6DoF Deflection vs Imperfect Block
        if (onceAt(0, t, 0.45)) {
            sim.startEnemyAttack(AttackKind::HorizontalSlash, 0.52f, 28.f, 36.f);
            setBanner("INCOMING SLASH (OFF-PLANE 50 DEG)", hexColor(0xff8c3a), 0.55f);
        }
        if (onceAt(1, t, 1.35)) {
            activeWepIdx = 5; // #5 Vestry Shard (Quick Parry Dagger, 145ms)
            sim.equipPrimary(activeWepIdx);
            sim.startEnemyAttack(AttackKind::HorizontalSlash, 0.62f, 28.f, 36.f);
        }
        if (onceAt(2, t, 2.55)) {
            sim.startEnemyAttack(AttackKind::OverheadCleave, 0.56f, 30.f, 38.f);
        }

        // ACT II (3.8s - 7.0s): Real Playspace Locomotion & Perilous Counters
        if (onceAt(3, t, 3.85)) {
            activeWepIdx = 0; // #0 Hourhand Rapier
            sim.equipPrimary(activeWepIdx);
            actCaption = "ACT II: PLAYSPACE PERILOUS";
            sim.enemy.posture = 25.f;
            sim.enemy.phase = EnemyPhase::Idle;
            sim.startEnemyAttack(AttackKind::PerilousThrust, 0.72f, 38.f, 48.f);
        }
        if (onceAt(4, t, 4.95)) {
            sim.enemy.phase = EnemyPhase::Idle;
            sim.startEnemyAttack(AttackKind::PerilousSweep, 0.62f, 35.f, 40.f);
        }
        if (onceAt(5, t, 5.95)) {
            sim.enemy.phase = EnemyPhase::Idle;
            sim.startEnemyAttack(AttackKind::PerilousOverhead, 0.60f, 40.f, 44.f);
        }

        // ACT III (7.0s - 10.2s): Bloodborne Pistol Parry-Interrupt & Bolt-Catch
        if (onceAt(6, t, 7.05)) {
            activeWepIdx = 14; // #14 Breathmark Pistol (4-rd Quad Magnum)
            sim.equipPrimary(activeWepIdx, Ammo::Heavy);
            actCaption = "ACT III: PISTOL PARRY-INTERRUPT";
            sim.enemy.phase = EnemyPhase::Idle;
            sim.enemy.posture = 38.f;
            setBanner("EQUIP: BREATHMARK PISTOL (4-RD)", hexColor(0x5ef2d6), 0.75f);
        }
        if (onceAt(7, t, 7.80)) {
            sim.startEnemyAttack(AttackKind::OverheadCleave, 0.68f, 32.f, 38.f);
        }
        // Trigger Pistol Parry-Interrupt at t = 8.28s (inside wind-up window!)
        bool firePistolNow = onceAt(8, t, 8.28);

        if (onceAt(9, t, 9.05)) {
            activeWepIdx = 12; // #12 Grafting Knuckle (6-rd Balanced Six)
            sim.equipPrimary(activeWepIdx, Ammo::Plain);
            sim.enemy.phase = EnemyPhase::Idle;
            sim.enemy.posture = 30.f;
            sim.spawnProjectile({0.f, 1.32f, -1.20f}, {0.f, 0.f, 2.6f}, true);
            setBanner("BOLT-CATCH INTERCEPTION DISK!", hexColor(0xb680ff), 0.65f);
        }
        bool fireRiposteNow = onceAt(10, t, 9.65);

        // ACT IV (10.2s - 13.6s): Polearm 3-Mode (Pinwheel Spin + Guard Sweep)
        if (onceAt(11, t, 10.25)) {
            activeWepIdx = 8; // #8 Mourning Oar (Twin Blade Spin)
            sim.equipPrimary(activeWepIdx);
            actCaption = "ACT IV: POLEARM SPIN & SWEEP";
            sim.enemy.phase = EnemyPhase::Idle;
            sim.enemy.posture = 20.f;
            sim.polearm_spin = {};
            runPolearmSpin = true;
            polearmSpinAng = 0.0f;
            spinShieldVis = true;
            setBanner("MODE 3: FRONT PINWHEEL SHIELD", hexColor(0x5ef2d6), 0.95f);
        }
        if (onceAt(12, t, 11.20)) {
            sim.spawnProjectile({0.f, 1.35f, -1.30f}, {0.f, 0.f, 3.6f}, true);
        }
        if (onceAt(13, t, 12.05)) {
            runPolearmSpin = false;
            spinShieldVis = false;
            activeWepIdx = 10; // #10 Proscenium Shear-Halberd (Shear Cleaver)
            sim.equipPrimary(activeWepIdx);
            sim.enemy.guard_up = true;
            sim.enemy.phase = EnemyPhase::Idle;
            sim.polearm_spin = {};
            runPolearmSweep = true;
            polearmSweepAng = 0.0f;
            setBanner("MODE 2: GUARD-SHATTER SWEEP (0 HP)", hexColor(0xff9838), 0.90f);
        }

        // ACT V (13.6s - 16.8s): Lever Rifle Armor-Shattering Breaker + Manual Lever Cycle
        if (onceAt(14, t, 13.65)) {
            runPolearmSweep = false;
            activeWepIdx = 20; // #20 Comet Brood (Crank Volley)
            sim.equipPrimary(activeWepIdx, Ammo::Heavy);
            actCaption = "ACT V: RIFLE ARMOR BREAKER";
            sim.enemy.phase = EnemyPhase::Idle;
            sim.enemy.posture = 18.f;
            sim.enemy.armor = 0.85f;
            sim.enemy.guard_up = true;
            setBanner("WARDEN ARMORED! FOREGRIP BRACE", hexColor(0x8be8ff), 0.80f);
        }
        bool fireRifleShatterNow = onceAt(15, t, 14.65);

        if (onceAt(16, t, 15.30)) {
            sim.rifle.magazine.clear();
            sim.rifle.loadSidePort(Ammo::Cinder);
            runRifleLever = true;
            rifleLeverStep = 0;
            leverPhase = 1.0f;
        }
        bool fireRifleCinderNow = onceAt(17, t, 16.15);

        if (onceAt(18, t, 16.45)) {
            activeWepIdx = 18; // #18 Abbey Positive
            sim.equipPrimary(activeWepIdx, Ammo::Heavy);
        }

        // ACT VI (16.8s - 20.0s): Posture Break -> Axial-Thrust VISCERAL DEATHBLOW!
        if (onceAt(19, t, 16.85)) {
            activeWepIdx = 1; // #1 Last Processional (Censer Taper)
            sim.equipPrimary(activeWepIdx);
            actCaption = "ACT VI: VISCERAL DEATHBLOW";
            sim.enemy.phase = EnemyPhase::Idle;
            sim.enemy.posture = 80.f;
            sim.enemy.deathblow_stocks = 1;
            sim.player.posture = 45.f;
            runSwordCut = true;
            swordCutStep = 0;
        }
        if (onceAt(20, t, 17.65)) {
            runSwordCut = false;
            // Ensure enemy is PostureBroken for dramatic Visceral Deathblow thrust
            if (sim.enemy.phase != EnemyPhase::PostureBroken) {
                sim.enemy.addPosture(100.f, true);
            }
            sim.rig.primary().resetGestures();
            runDeathblowThrust = true;
            deathblowStep = 0;
        }

        // -------------------------------------------------------------------
        // Compute Real Physical Head Pose inside STAGE (PlayspaceLocomotion)
        // -------------------------------------------------------------------
        iron::Vec3 stageHeadP{0.f, 1.66f, 0.f};
        if (t >= 4.05 && t < 4.88) {
            // Mikiri Forward Lunge (>= 22 cm forward along -Z)
            const float u = clampf(static_cast<float>((t - 4.05) / 0.35), 0.f, 1.f);
            stageHeadP.z = -0.30f * u;
        } else if (t >= 5.05 && t < 5.75) {
            // Physical Crouch (y <= 1.15 m)
            const float u = clampf(static_cast<float>((t - 5.05) / 0.20), 0.f, 1.f);
            stageHeadP.y = 1.66f - 0.64f * u; // drops to 1.02 m!
        } else if (t >= 6.05 && t < 6.85) {
            // Lateral Sidestep (>= 16 cm along +X)
            const float u = clampf(static_cast<float>((t - 6.05) / 0.25), 0.f, 1.f);
            stageHeadP.x = 0.28f * u;
        } else {
            // Subtle natural breathing/weight shift
            stageHeadP.x = std::sin(static_cast<float>(t) * 1.1f) * 0.04f;
            stageHeadP.z = std::cos(static_cast<float>(t) * 0.8f) * 0.03f;
        }
        const hands::Pose stageHead = makePose(stageHeadP);

        // -------------------------------------------------------------------
        // Run 2x 60Hz Substeps of REAL PostureDuelSim
        // -------------------------------------------------------------------
        for (int sub = 0; sub < 2; ++sub) {
            hands::Pose lHand = makePose({stageHeadP.x - 0.25f, stageHeadP.y - 0.40f, stageHeadP.z - 0.32f});
            hands::Pose rHand = lowRight;
            float lTrig = 0.f, lSqz = 1.f;
            float rTrig = 0.f, rSqz = 1.f;

            // Act I: Deflection & Imperfect Block 6DoF Blade Orientation
            if (t < 1.25) {
                // Imperfect Block: off-plane 50 deg
                const float tti = sim.enemy.attack.timeToImpact();
                if (sim.enemy.phase == EnemyPhase::WindUp && tti <= 0.25f) {
                    rHand = makePose({0.22f, 1.30f, -0.42f}, tiltedVerticalBladeQ(50.f));
                    guardRaise = 0.7f;
                    guardHorizontal = false;
                } else {
                    guardRaise = 0.0f;
                }
            } else if (t < 2.45) {
                // Perfect Deflection #1: vertical rail (20 deg) inside 145 ms window
                const float tti = sim.enemy.attack.timeToImpact();
                if (sim.enemy.phase == EnemyPhase::WindUp && tti <= 0.105f) {
                    rHand = makePose({0.20f, 1.32f, -0.42f}, tiltedVerticalBladeQ(18.f));
                    guardRaise = 1.0f;
                    guardHorizontal = false;
                } else {
                    guardRaise = std::max(0.0f, guardRaise - subDt * 4.0f);
                }
            } else if (t < 3.75) {
                // Perfect Deflection #2: OverheadCleave -> horizontal blade rail!
                const float tti = sim.enemy.attack.timeToImpact();
                if (sim.enemy.phase == EnemyPhase::WindUp && tti <= 0.100f) {
                    rHand = makePose({0.18f, 1.38f, -0.42f}, horizontalBladeQ());
                    guardRaise = 1.0f;
                    guardHorizontal = true;
                } else {
                    rHand = makePose({0.25f, 1.05f, -0.35f}, verticalBladeQ());
                    guardRaise = std::max(0.0f, guardRaise - subDt * 4.0f);
                }
            } else if (t >= 7.0 && t < 10.2) {
                // Act III: Pistol aimed directly at Warden weak point
                rHand = makePose({0.0f, 1.32f, -0.45f});
                guardRaise = 0.0f;
                if ((firePistolNow || fireRiposteNow) && sub == 0) {
                    rTrig = 1.0f;
                    recoilPhase = 1.0f;
                }
            } else if (runPolearmSpin) {
                // Act IV Mode 3: Front Pinwheel Spin Shield
                polearmSpinAng += 0.25f;
                const iron::Vec3 center{0.f, 1.35f, -0.45f};
                const iron::Vec3 dir{std::cos(polearmSpinAng), std::sin(polearmSpinAng), 0.f};
                rHand = makePose(center - dir * 0.18f);
                lHand = makePose(center + dir * 0.18f);
                lSqz = 1.f; rSqz = 1.f;
            } else if (runPolearmSweep) {
                // Act IV Mode 2: Overhead Guard-Shatter Sweep
                polearmSweepAng += 0.25f;
                const iron::Vec3 center{0.f, 1.82f, -0.35f};
                const iron::Vec3 dir{std::cos(polearmSweepAng), 0.f, std::sin(polearmSweepAng)};
                rHand = makePose(center - dir * 0.18f);
                lHand = makePose(center + dir * 0.18f);
                lSqz = 1.f; rSqz = 1.f;
            } else if (t >= 13.65 && t < 16.85) {
                // Act V: Lever-Action Rifle (Foregrip Braced)
                lHand = makePose({0.f, 1.32f, -0.72f});
                rHand = makePose({0.f, 1.32f, -0.32f});
                lSqz = 1.f; rSqz = 1.f;
                if ((fireRifleShatterNow || fireRifleCinderNow) && sub == 0) {
                    rTrig = 1.0f;
                    recoilPhase = 1.0f;
                } else if (runRifleLever) {
                    static constexpr std::array<float, 10> kDyPath{
                        0.f, -0.025f, -0.055f, -0.088f, -0.095f, -0.065f, -0.035f, -0.012f, -0.004f, 0.f};
                    const float dy = kDyPath[static_cast<size_t>(std::min(rifleLeverStep, 9))];
                    rHand = makePose({0.f, 1.32f + dy, -0.32f});
                    rTrig = 1.0f;
                    rifleLeverStep++;
                    if (rifleLeverStep >= 10) runRifleLever = false;
                }
            } else if (runSwordCut) {
                // Act VI: Deliberate 6DoF sword cut to trigger Posture Break
                const float x = -0.24f + 0.045f * static_cast<float>(swordCutStep);
                rHand = makePose({x, 1.32f, -0.40f});
                swordCutStep++;
                if (swordCutStep > 12) runSwordCut = false;
            } else if (runDeathblowThrust) {
                // Act VI: Axial Thrust (>= 9.5 cm along -Z) -> VISCERAL DEATHBLOW!
                const float z = -0.30f - 0.028f * static_cast<float>(deathblowStep);
                rHand = makePose({0.f, 1.32f, z});
                deathblowStep++;
                if (deathblowStep > 10) runDeathblowThrust = false;
            } else {
                guardRaise = std::max(0.0f, guardRaise - subDt * 3.0f);
            }

            sim.step(subDt, stageHead, lHand, lTrig, lSqz, rHand, rTrig, rSqz);

            // React to REAL simulation outcomes with crisp VFX & HUD banners
            if (sim.last_defense == DefenseOutcome::ImperfectBlock) {
                screenFlash = 0.45f;
                screenFlashCol = hexColor(0xff7838);
                spawnSparks({0.15f, 1.32f, -0.65f}, 12, hexColor(0xff7838), 2.8f);
                setBanner("IMPERFECT BLOCK (+36 PLAYER POSTURE)", hexColor(0xff8c3a), 0.85f);
            } else if (sim.last_defense == DefenseOutcome::PerfectDeflection) {
                screenFlash = 1.0f;
                screenFlashCol = hexColor(0xffd84a);
                enemyHitFlash = 0.85f;
                spawnSparks({0.0f, 1.34f, -0.78f}, 34, hexColor(0xffd84a), 4.6f);
                beams.push_back({{-0.55f, 1.55f, -0.95f}, {0.55f, 1.15f, -0.95f}, hexColor(0xffd84a), hexColor(0xffffff), 14.0f, 0.34f, 0.34f});
                setBanner("PERFECT DEFLECT! 0 HP CHIP (55MS)", hexColor(0xffd84a), 1.05f);
            } else if (sim.last_defense == DefenseOutcome::MikiriCounter) {
                screenFlash = 1.0f;
                screenFlashCol = hexColor(0xffd84a);
                enemyHitFlash = 1.0f;
                spawnSparks(enemyChestPos(), 32, hexColor(0xffd84a), 4.8f);
                beams.push_back({{0.0f, 1.18f, -0.45f}, enemyChestPos(), hexColor(0xffd84a), hexColor(0xffffff), 16.0f, 0.40f, 0.40f});
                setBanner("MIKIRI COUNTER! +55 ENEMY POSTURE", hexColor(0xffd84a), 0.95f);
            } else if (sim.last_defense == DefenseOutcome::CrouchBackstepEvade) {
                screenFlash = 0.55f;
                screenFlashCol = hexColor(0x5ef2d6);
                setBanner("CROUCH EVADE! +25% COUNTER WINDOW", hexColor(0x5ef2d6), 0.85f);
            } else if (sim.last_defense == DefenseOutcome::SidestepEvade) {
                screenFlash = 0.55f;
                screenFlashCol = hexColor(0x5ef2d6);
                setBanner("SIDESTEP EVADE! +25% COUNTER WINDOW", hexColor(0x5ef2d6), 0.85f);
            }

            if (sim.last_event == ActionEvent::PistolParryInterrupt) {
                screenFlash = 1.0f;
                screenFlashCol = hexColor(0xffd84a);
                enemyHitFlash = 1.0f;
                beams.push_back({{0.18f, 1.28f, -0.35f}, enemyChestPos(), hexColor(0xffd84a), hexColor(0xffffff), 16.0f, 0.48f, 0.48f});
                spawnSparks(enemyChestPos(), 34, hexColor(0xffd84a), 5.0f);
                setBanner("PISTOL PARRY-INTERRUPT! POSTURE BREAK", hexColor(0xffd84a), 1.15f);
            } else if (sim.last_event == ActionEvent::PistolBoltCatch) {
                screenFlash = 0.65f;
                screenFlashCol = hexColor(0xb680ff);
                spawnSparks({0.0f, 1.32f, -0.55f}, 20, hexColor(0xb680ff), 3.6f);
                setBanner("BOLT CAUGHT! FREE AETHER RIPOSTE", hexColor(0xb680ff), 0.70f);
            } else if (sim.last_event == ActionEvent::PistolFreeRiposte) {
                enemyHitFlash = 1.0f;
                beams.push_back({{0.18f, 1.28f, -0.35f}, enemyChestPos(), hexColor(0xb680ff), hexColor(0xffffff), 14.0f, 0.38f, 0.38f});
                spawnSparks(enemyChestPos(), 24, hexColor(0xb680ff), 4.2f);
                setBanner("AETHER RIPOSTE! +POSTURE", hexColor(0xb680ff), 0.75f);
            } else if (sim.last_event == ActionEvent::PolearmSpinDeflect) {
                screenFlash = 0.75f;
                screenFlashCol = hexColor(0x5ef2d6);
                beams.push_back({{0.0f, 1.35f, -0.55f}, enemyChestPos(), hexColor(0x5ef2d6), hexColor(0xffffff), 12.0f, 0.44f, 0.44f});
                spawnSparks({0.0f, 1.35f, -0.55f}, 28, hexColor(0x5ef2d6), 4.5f);
                setBanner("PINWHEEL SPIN DEFLECT! +18 POSTURE", hexColor(0x5ef2d6), 0.95f);
            } else if (sim.last_event == ActionEvent::PolearmGuardSweep) {
                runPolearmSweep = false;
                swingPhase = 1.0f;
                screenFlash = 0.85f;
                screenFlashCol = hexColor(0xff9838);
                enemyHitFlash = 1.0f;
                beams.push_back({{-1.15f, 1.38f, -1.25f}, {1.15f, 1.26f, -1.25f}, hexColor(0xff9838), hexColor(0xfff1c2), 16.0f, 0.45f, 0.45f});
                spawnSparks(enemyChestPos(), 28, hexColor(0xff9838), 4.6f);
                setBanner("POLEARM GUARD SHATTER! (0 HP DMG)", hexColor(0xff9838), 1.05f);
            } else if (sim.last_event == ActionEvent::RifleArmorShatter) {
                screenFlash = 1.0f;
                screenFlashCol = hexColor(0x7be8ff);
                enemyHitFlash = 1.0f;
                beams.push_back({{0.12f, 1.28f, -0.35f}, enemyChestPos() + Vec3f{0.f, 0.f, -1.0f}, hexColor(0x7be8ff), hexColor(0xffffff), 18.0f, 0.52f, 0.52f});
                spawnSparks(enemyChestPos(), 36, hexColor(0x7be8ff), 5.2f);
                setBanner("RIFLE ARMOR SHATTER! +POSTURE BREAKER", hexColor(0x7be8ff), 1.10f);
            } else if (sim.last_event == ActionEvent::RifleLeverCycle) {
                setBanner("MANUAL LEVER CYCLE -> CINDER CHAMBERED", hexColor(0xffb84d), 0.85f);
            } else if (sim.last_event == ActionEvent::RifleShot) {
                enemyHitFlash = 0.9f;
                beams.push_back({{0.12f, 1.28f, -0.35f}, enemyChestPos(), hexColor(0xff7b29), hexColor(0xfff0b3), 14.0f, 0.40f, 0.40f});
                spawnSparks(enemyChestPos(), 24, hexColor(0xff7b29), 4.2f);
            } else if (sim.last_event == ActionEvent::SwordCut) {
                runSwordCut = false;
                swingPhase = 1.0f;
                enemyHitFlash = 0.8f;
                beams.push_back({{-0.75f, 1.55f, -1.25f}, {0.75f, 1.05f, -1.25f}, hexColor(0xffd84a), hexColor(0xffffff), 12.0f, 0.35f, 0.35f});
                spawnSparks(enemyChestPos(), 20, hexColor(0xffd84a), 3.6f);
                if (sim.enemy.phase == EnemyPhase::PostureBroken) {
                    setBanner("POSTURE BROKEN! AXIAL THRUST NOW!", hexColor(0xff2438), 0.90f);
                }
            } else if (sim.last_event == ActionEvent::VisceralDeathblow) {
                runDeathblowThrust = false;
                thrustPhase = 1.0f;
                screenFlash = 1.0f;
                screenFlashCol = hexColor(0xff2438);
                enemyHitFlash = 1.0f;
                beams.push_back({{0.0f, 1.25f, -0.25f}, enemyChestPos() + Vec3f{0.f, 0.f, -0.4f}, hexColor(0xff2438), hexColor(0xffd84a), 22.0f, 0.65f, 0.65f});
                spawnSparks(enemyChestPos(), 48, hexColor(0xff2438), 5.6f);
                spawnSparks(enemyChestPos(), 28, hexColor(0xffd84a), 4.8f);
                setBanner("VISCERAL DEATHBLOW! (75MS HITSTOP)", hexColor(0xff2438), 1.65f);
            }
        }

        // Update foot trail for STAGE Radar
        footTrail.push_back({sim.locomotion.head_stage_pos.x, sim.locomotion.head_stage_pos.z});
        if (footTrail.size() > 18) footTrail.erase(footTrail.begin());

        // Advance visual timers
        const bool inHitstop = sim.hitstop_remaining_s > 0.001f;
        const float dt = 1.0f / kFps;
        const float vfxDt = inHitstop ? 0.004f : dt;
        swingPhase = std::max(0.0f, swingPhase - dt * 2.8f);
        thrustPhase = std::max(0.0f, thrustPhase - dt * 2.4f);
        recoilPhase = std::max(0.0f, recoilPhase - dt * 4.2f);
        leverPhase = std::max(0.0f, leverPhase - dt * 2.4f);
        enemyHitFlash = std::max(0.0f, enemyHitFlash - dt * 3.5f);
        screenFlash = std::max(0.0f, screenFlash - dt * 2.6f);
        centerBannerTimer = std::max(0.0f, centerBannerTimer - dt);

        for (auto& bm : beams) bm.life -= vfxDt;
        beams.erase(std::remove_if(beams.begin(), beams.end(), [](const BeamVfx& b) { return b.life <= 0.0f; }), beams.end());

        for (auto& pt : particles) {
            pt.life -= vfxDt;
            pt.vel.y -= 4.8f * vfxDt;
            pt.pos = pt.pos + pt.vel * vfxDt;
        }
        particles.erase(std::remove_if(particles.begin(), particles.end(), [](const ParticleVfx& p) { return p.life <= 0.0f; }), particles.end());

        // -------------------------------------------------------------------
        // Camera tracks REAL STAGE head position (showing lunge/crouch/sidestep!)
        // -------------------------------------------------------------------
        const Vec3f desiredCam{
            sim.locomotion.head_stage_pos.x,
            sim.locomotion.head_stage_pos.y,
            sim.locomotion.head_stage_pos.z + 0.72f
        };
        const Vec3f desiredLook{
            sim.enemy.position.x,
            (sim.enemy.phase == EnemyPhase::Dead) ? 0.75f : 1.32f,
            sim.enemy.position.z
        };
        if (!inHitstop) {
            smoothCam = lerp3(smoothCam, desiredCam, 0.35f);
            smoothLook = lerp3(smoothLook, desiredLook, 0.25f);
        }
        Vec3f renderCam = smoothCam;
        if (inHitstop || screenFlash > 0.45f) {
            renderCam.x += std::sin(static_cast<float>(frame) * 2.9f) * 0.028f;
            renderCam.y += std::cos(static_cast<float>(frame) * 3.5f) * 0.022f;
        }

        // -------------------------------------------------------------------
        // Render 3D Scene
        // -------------------------------------------------------------------
        fb.camPos = renderCam;
        fb.view = Mat4::lookAt(renderCam, smoothLook, {0.0f, 1.0f, 0.0f});
        const float worldT = sim.sim_time_s;
        for (int i = 0; i < 4; ++i) {
            const float ang = (i / 4.0f) * 2.0f * kPi + kPi * 0.25f;
            fb.env.candles[i] = {std::cos(ang) * 4.5f, 1.7f, std::sin(ang) * 4.5f};
            fb.env.candleIntensity[i] = 2.3f + 0.35f * std::sin(worldT * 8.5f + i * 1.57f);
        }

        fb.clear(hexColor(0x090b12), hexColor(0x131117));
        drawArena(fb, worldT, sim.locomotion.clear_room);

        // Background flanking arena sentinels (depth & Ossuary atmosphere)
        auto drawBgEnemy = [&](const Md3Model& mdl, Vec3f pos, float targetH, float phaseOfs) {
            const float rawH = std::max(0.1f, mdl.max_y - mdl.min_y);
            const float sc = targetH / rawH;
            const float yaw = std::atan2(renderCam.x - pos.x, renderCam.z - pos.z);
            const Mat4 m = Mat4::translate({pos.x, -mdl.min_y * sc, pos.z}) * Mat4::rotY(yaw) * Mat4::scale(sc);
            fb.drawMd3(mdl, m, 1.0f + std::fmod((worldT + phaseOfs) * 6.0f, 10.0f), {0.72f, 0.72f, 0.78f}, {0, 0, 0}, false);
        };
        drawBgEnemy(mdlSentinel, {-2.55f, 0.0f, -3.15f}, 1.95f, 0.2f);
        drawBgEnemy(mdlButcher,  { 2.55f, 0.0f, -3.15f}, 1.98f, 1.1f);

        // Main Boss Duelist: Scythe Warden (real PSX MD3 + 36-frame clip)
        {
            const Vec3f ep{sim.enemy.position.x, 0.0f, sim.enemy.position.z};
            const float rawH = std::max(0.1f, mdlWarden.max_y - mdlWarden.min_y);
            const float targetH = 2.22f;
            const float sc = targetH / rawH;
            const float yaw = std::atan2(renderCam.x - ep.x, renderCam.z - ep.z);

            float md3Frame = 1.0f;
            float collapsePitch = 0.0f;
            float collapseY = 0.0f;
            if (sim.enemy.phase == EnemyPhase::Dead) {
                md3Frame = 34.0f;
                collapsePitch = -0.65f;
                collapseY = -0.35f;
            } else if (sim.enemy.phase == EnemyPhase::PostureBroken) {
                md3Frame = 25.0f + std::fmod(worldT * 10.0f, 10.0f);
            } else if (sim.enemy.phase == EnemyPhase::WindUp) {
                md3Frame = 13.0f + std::fmod(worldT * 16.0f, 11.0f);
            } else {
                md3Frame = 1.0f + std::fmod(worldT * 8.0f, 11.0f);
            }

            Color3 tint{1.0f, 1.0f, 1.0f};
            Color3 emis{0.0f, 0.0f, 0.0f};
            if (sim.enemy.armor > 0.05f) {
                tint = {0.86f, 0.96f, 1.15f};
                emis = hexColor(0x28566e) * 0.42f;
            }
            if (sim.enemy.cinder_burn_s > 0.05f) {
                emis = emis + hexColor(0xff6b24) * 0.45f;
            }
            if (enemyHitFlash > 0.05f) {
                emis = emis + hexColor(0xffd89c) * (enemyHitFlash * 1.1f);
            }
            if (sim.enemy.phase == EnemyPhase::WindUp) {
                if (sim.enemy.attack.isPerilous()) {
                    emis = emis + hexColor(0xff2438) * 0.55f;
                    fb.drawRingXZ({ep.x, 0.03f, ep.z}, 0.62f, 0.82f, 28, hexColor(0xff2438), 0.95f, true);
                    fb.drawGlowSprite({ep.x, 1.75f, ep.z + 0.15f}, 0.48f, hexColor(0xff2438), 0.80f, false);
                } else {
                    emis = emis + hexColor(0xffc933) * 0.42f;
                    fb.drawRingXZ({ep.x, 0.03f, ep.z}, 0.56f, 0.70f, 24, hexColor(0xffd24d), 0.88f, true);
                }
            } else if (sim.enemy.phase == EnemyPhase::PostureBroken) {
                fb.drawRingXZ({ep.x, 0.04f, ep.z}, 0.68f, 0.86f, 28, hexColor(0xff2438), 0.92f, true);
            }

            const Mat4 m = Mat4::translate({ep.x, -mdlWarden.min_y * sc + collapseY, ep.z})
                         * Mat4::rotY(yaw)
                         * Mat4::rotX(collapsePitch)
                         * Mat4::scale(sc);
            fb.drawMd3(mdlWarden, m, md3Frame, tint, emis, false);
        }

        // Draw Live Enemy Projectiles from sim.projectiles
        for (const auto& proj : sim.projectiles) {
            if (!proj.active) continue;
            const Vec3f p{proj.pos.x, proj.pos.y, proj.pos.z};
            fb.drawGlowSprite(p, 0.30f, hexColor(0xff2a7a), 0.96f, true);
            fb.drawGlowSprite(p, 0.12f, {1.0f, 1.0f, 1.0f}, 1.0f, true);
        }

        // Draw Additive Beams & Spark Particles
        for (const auto& bm : beams) {
            const float a = clampf(bm.life / bm.maxLife, 0.0f, 1.0f);
            fb.drawBeam3D(bm.a, bm.b, bm.thickness * (0.55f + 0.45f * a), bm.outerCol, bm.coreCol, a);
        }
        for (const auto& pt : particles) {
            const float a = clampf(pt.life / pt.maxLife, 0.0f, 1.0f);
            fb.drawGlowSprite(pt.pos, pt.radius * (0.6f + 0.6f * a), pt.col, a * 0.95f, true);
        }

        // Draw First-Person 6DoF Viewmodel (Real CC0 MD3 Weapon for activeWepIdx)
        const auto& activeSpec = weaponByIndex(static_cast<size_t>(activeWepIdx));
        Color3 wepGlow{0, 0, 0};
        if (activeSpec.weapon_class == WeaponClass::Polearm && spinShieldVis) wepGlow = hexColor(0x5ef2d6) * 0.35f;
        if (activeSpec.weapon_class == WeaponClass::Rifle && leverPhase > 0.05f) wepGlow = hexColor(0xff9436) * (leverPhase * 0.5f);
        drawViewmodel(fb, activeSpec, wepModels[activeWepIdx], static_cast<float>(t),
                      guardRaise, guardHorizontal, swingPhase, thrustPhase, recoilPhase,
                      spinShieldVis, leverPhase, isTwoHanded(activeSpec.weapon_class), wepGlow);

        // Screen border flash for Hitstop / Deflect / Deathblow
        if (screenFlash > 0.05f || inHitstop) {
            const float fl = std::max(screenFlash * 0.36f, inHitstop ? 0.28f : 0.0f);
            fb.drawRectBorder(0, 0, kWidth, kHeight, 14, inHitstop ? hexColor(0xffd84a) : screenFlashCol, fl);
        }

        // Draw Full Iteration 02 Posture Duel HUD
        drawPostureDuelHud(fb, sim, activeWepIdx, actCaption,
                           centerBanner, centerBannerCol, clampf(centerBannerTimer * 2.0f, 0.0f, 1.0f),
                           footTrail, static_cast<float>(t), t >= 18.6);

        // Write raw RGB24 frame to stdout
        if (std::fwrite(fb.rgb.data(), 1, fb.rgb.size(), stdout) != fb.rgb.size()) {
            std::cerr << "ERROR: failed writing frame " << frame << " to stdout\n";
            return 1;
        }
    }

    std::fflush(stdout);
    std::cerr << "Rendered " << kTotalFrames << " frames (" << kDurationS << "s @ " << kFps
              << " fps). Sim metrics: deflects=" << sim.metrics.perfect_deflections
              << ", imperfect=" << sim.metrics.imperfect_blocks
              << ", mikiri=" << sim.metrics.mikiri_counters
              << ", crouch=" << sim.metrics.crouch_backstep_evades
              << ", sidestep=" << sim.metrics.sidestep_evades
              << ", pistol_parry=" << sim.metrics.pistol_parry_interrupts
              << ", bolt_riposte=" << sim.metrics.bolt_catch_ripostes
              << ", polearm_spin=" << sim.metrics.polearm_spin_deflects
              << ", polearm_sweep=" << sim.metrics.polearm_guard_sweeps
              << ", rifle_shatter=" << sim.metrics.rifle_armor_shatters
              << ", rifle_lever=" << sim.metrics.rifle_lever_cycles
              << ", deathblows=" << sim.metrics.visceral_deathblows
              << ", weapons_used=" << sim.metrics.uniqueWeaponsUsed() << "/24\n";
    return 0;
}
