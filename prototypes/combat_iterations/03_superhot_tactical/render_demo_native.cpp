// Vesper Ossuary — Iteration 03: Stillness & Glass Synthetic 3D Demo Renderer (C++20)
//
// Drives the real C++20 SuperhotTacticalSim (sim.hpp) while loading the real
// PSX MD3 enemies (prototypes/cc0_enemy_roster_psx/) and real CC0 Infirmary
// Relic MD3 weapons (prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/).
//
// Visually grades the 3D world with live time_scale (0.04x crystalline glass
// slow-mo tint with glowing crimson danmaku trails & full-color player weapon
// -> 1.00x full warm ossuary color), renders a live STAGE Playspace Floor Radar
// (clearWalkingRoom + head/foot dot + 3-lane bolts), and showcases 6DoF motion
// tech across the 24-weapon roster. Streams raw 1280x720 RGB24 @ 30 fps (600
// frames = 20.0 s) to stdout for ffmpeg.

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
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::superhot;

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

inline Vec3f toVec3f(const iron::Vec3& v) { return {v.x, v.y, v.z}; }

struct Color3 {
    float r = 1.0f, g = 1.0f, b = 1.0f;
    Color3 operator+(const Color3& o) const { return {r + o.r, g + o.g, b + o.b}; }
    Color3 operator*(const Color3& o) const { return {r * o.r, g * o.g, b * o.b}; }
    Color3 operator*(float s) const { return {r * s, g * s, b * s}; }
};

inline Color3 lerpCol(const Color3& a, const Color3& b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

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
        const float c = std::cos(a), s = std::sin(a);
        r.m[5] = c; r.m[9] = -s;
        r.m[6] = s; r.m[10] = c;
        return r;
    }

    static Mat4 rotY(float a) {
        Mat4 r;
        const float c = std::cos(a), s = std::sin(a);
        r.m[0] = c;  r.m[8] = s;
        r.m[2] = -s; r.m[10] = c;
        return r;
    }

    static Mat4 rotZ(float a) {
        Mat4 r;
        const float c = std::cos(a), s = std::sin(a);
        r.m[0] = c; r.m[4] = -s;
        r.m[1] = s; r.m[5] = c;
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
        const int px = std::min(w - 1, std::max(0, static_cast<int>(u * w)));
        const int py = std::min(h - 1, std::max(0, static_cast<int>(v * h)));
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
    int32_t v = 0; std::memcpy(&v, &b[ofs], 4); return v;
}
inline int16_t rdI16(const std::vector<uint8_t>& b, size_t ofs) {
    int16_t v = 0; std::memcpy(&v, &b[ofs], 2); return v;
}
inline float rdF32(const std::vector<uint8_t>& b, size_t ofs) {
    float v = 0.0f; std::memcpy(&v, &b[ofs], 4); return v;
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
    if (data.size() < 108 || std::memcmp(data.data(), "IDP3", 4) != 0) return false;

    out.num_frames = rdI32(data, 76);
    const int numSurfaces = rdI32(data, 84);
    size_t surfOfs = static_cast<size_t>(rdI32(data, 100));

    std::map<std::string, int> texCache;
    auto getTex = [&](const std::string& rel) -> int {
        const std::string key = rel.empty() ? fallbackSkinRel : rel;
        auto it = texCache.find(key);
        if (it != texCache.end()) return it->second;
        Texture tex;
        if (!loadTGA(baseDir + "/" + key, tex)) {
            if (!fallbackSkinRel.empty() && key != fallbackSkinRel) {
                loadTGA(baseDir + "/" + fallbackSkinRel, tex);
            }
        }
        const int idx = static_cast<int>(out.textures.size());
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
                const float lat = data[o + 6] * (2.0f * kPi / 255.0f);
                const float lng = data[o + 7] * (2.0f * kPi / 255.0f);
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
// Software 3D Framebuffer + Time-Dilation Grading + 5x7 Pixel HUD
// ---------------------------------------------------------------------------
struct LightEnv {
    Vec3f keyDir = norm3({2.8f, 7.0f, 3.2f});
    Color3 keyCol = hexColor(0xffdcb2) * 1.18f;
    Vec3f rimDir = norm3({-4.5f, 3.6f, -4.5f});
    Color3 rimCol = hexColor(0x64b8cf) * 0.78f;
    Color3 hemiSky = hexColor(0x7694b4) * 0.44f;
    Color3 hemiGnd = hexColor(0x2b1714) * 0.34f;
    Color3 fogCol = hexColor(0x0b0e16);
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

    void clearDepth() {
        std::fill(zbuf.begin(), zbuf.end(), 1e9f);
    }

    // Visually grades the 3D world with time_scale:
    //   0.04x -> cool crystalline/desaturated glass tint + frost rim vignette
    //   1.00x -> full warm ossuary amber/oxblood/brass color
    // Called AFTER drawing the arena & enemies, BEFORE drawing glowing crimson
    // danmaku bolts/trails and BEFORE drawing the vivid full-color player weapon.
    void applyTimeDilationGrade(float timeScale) {
        const float still = clampf((1.0f - timeScale) / 0.96f, 0.0f, 1.0f);
        if (still <= 0.01f) return;
        const float desat = still * 0.80f;
        for (int y = 0; y < kHeight; ++y) {
            const float ny = (static_cast<float>(y) / (kHeight - 1)) * 2.0f - 1.0f;
            const float ny2 = ny * ny;
            uint8_t* row = &rgb[static_cast<size_t>(y) * kWidth * 3];
            for (int x = 0; x < kWidth; ++x) {
                const float nx = (static_cast<float>(x) / (kWidth - 1)) * 2.0f - 1.0f;
                const float r = row[x * 3 + 0] / 255.0f;
                const float g = row[x * 3 + 1] / 255.0f;
                const float b = row[x * 3 + 2] / 255.0f;
                const float luma = 0.299f * r + 0.587f * g + 0.114f * b;

                const float gr = luma * 0.72f + 0.022f;
                const float gg = luma * 0.93f + 0.048f;
                const float gb = luma * 1.18f + 0.085f;

                float outR = r * (1.0f - desat) + gr * desat;
                float outG = g * (1.0f - desat) + gg * desat;
                float outB = b * (1.0f - desat) + gb * desat;

                const float edge = clampf((nx * nx + ny2 - 0.82f) * 0.52f, 0.0f, 1.0f) * still;
                outR = outR * (1.0f - edge * 0.22f) + 0.30f * edge * 0.28f;
                outG = outG * (1.0f - edge * 0.12f) + 0.78f * edge * 0.34f;
                outB = outB * (1.0f - edge * 0.04f) + 1.00f * edge * 0.44f;

                row[x * 3 + 0] = toU8(outR);
                row[x * 3 + 1] = toU8(outG);
                row[x * 3 + 2] = toU8(outB);
            }
        }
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
        ClipVert clipped[6];
        int cn = 0;
        for (int i = 0; i < 3; ++i) {
            const ClipVert& a = poly[i];
            const ClipVert& b = poly[(i + 1) % 3];
            const bool aIn = a.cam.z <= kNear;
            const bool bIn = b.cam.z <= kNear;
            if (aIn) clipped[cn++] = a;
            if (aIn != bIn) {
                const float t = (kNear - a.cam.z) / (b.cam.z - a.cam.z);
                ClipVert m;
                m.cam = lerp3(a.cam, b.cam, t);
                m.uv = {a.uv.x + (b.uv.x - a.uv.x) * t, a.uv.y + (b.uv.y - a.uv.y) * t};
                m.col = lerpCol(a.col, b.col, t);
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
            const Vec3f wn = norm3(model.transformDir(norms[f]));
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
                    const Color3 l = hexColor(0x525a6c) * 0.62f
                                   + hexColor(0xffe0b8) * (ndl * 1.25f)
                                   + hexColor(0x64b8cf) * (rim * 0.72f)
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

    void fillCircle(int cxP, int cyP, int r, Color3 col, float alpha = 1.0f, bool additive = false) {
        const int r2 = r * r;
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (dx * dx + dy * dy <= r2) {
                    blendPixel(cxP + dx, cyP + dy, col, alpha, additive);
                }
            }
        }
    }

    void drawLine2D(int x0, int y0, int x1, int y1, Color3 col, float alpha = 1.0f) {
        int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        while (true) {
            blendPixel(x0, y0, col, alpha, false);
            if (x0 == x1 && y0 == y1) break;
            const int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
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
            case '#': return {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00};
            case '[': return {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E};
            case ']': return {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E};
            case '>': return {0x10,0x08,0x04,0x02,0x04,0x08,0x10};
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
// Visual Effects & Scene Structures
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
    float life = 0.0f, maxLife = 0.5f;
};

struct EnemyVisual {
    int simId = -1;
    std::string label;
    const Md3Model* model = nullptr;
    float targetHeight = 1.95f;
    float hitFlash = 0.0f;
    float animPhase = 0.0f;
};

PhysicalRoom makeOssuaryRoom() {
    PhysicalRoom room{};
    room.floor = {
        {-2.2f, 0.f, -2.2f},
        { 2.2f, 0.f, -2.2f},
        { 2.2f, 0.f,  2.2f},
        {-2.2f, 0.f,  2.2f},
    };
    RoomFeature pillar{};
    pillar.label = "ossuary_pillar";
    pillar.bottom = 0.f;
    pillar.top = 2.6f;
    pillar.footprint = {
        {-2.2f, 0.f, -2.2f},
        {-1.4f, 0.f, -2.2f},
        {-1.4f, 0.f, -1.4f},
        {-2.2f, 0.f, -1.4f},
    };
    room.features.push_back(pillar);
    return room;
}

hands::Pose makePose(float x, float y, float z, float yaw = 0.f) {
    return {{x, y, z}, iron::angles(yaw)};
}

// ---------------------------------------------------------------------------
// Gothic Ossuary Arena Drawing
// ---------------------------------------------------------------------------
void drawArena(Framebuffer& fb, float worldT) {
    constexpr int kRings = 4;
    constexpr int kWedges = 16;
    const float rSteps[kRings + 1] = {0.0f, 1.8f, 3.6f, 5.4f, 7.2f};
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
            const Color3 tileCol = alt ? hexColor(0x282b34) : hexColor(0x1f222a);
            if (r == 0) {
                fb.drawWorldTri(p0, p2, p3, up, up, up, tileCol);
            } else {
                fb.drawWorldTri(p0, p1, p2, up, up, up, tileCol);
                fb.drawWorldTri(p0, p2, p3, up, up, up, tileCol);
            }
        }
    }

    // 2.0 m Ossuary brass grid lines
    const Color3 gridCol = hexColor(0x8c6e3f);
    for (int v = -4; v <= 4; v += 2) {
        fb.drawBox(Mat4::translate({0.0f, 0.008f, static_cast<float>(v)}), 9.6f, 0.012f, 0.032f, gridCol, gridCol * 0.16f);
        fb.drawBox(Mat4::translate({static_cast<float>(v), 0.008f, 0.0f}), 0.032f, 0.012f, 9.6f, gridCol, gridCol * 0.16f);
    }

    // Oxblood perimeter ward ring
    fb.drawRingXZ({0.0f, 0.014f, 0.0f}, 4.30f, 4.46f, 32, hexColor(0x9e342d), 0.80f, false);

    // 8 Gothic columns, overhead arches, and brass candlelight braziers
    const Color3 stoneCol = hexColor(0x363a45);
    const Color3 brassCol = hexColor(0xb28c4b);
    const Color3 flameCol = hexColor(0xffb44c);
    const float colR = 5.65f;
    for (int i = 0; i < 8; ++i) {
        const float ang = (i / 8.0f) * 2.0f * kPi + kPi / 8.0f;
        const float cx = std::cos(ang) * colR;
        const float cz = std::sin(ang) * colR;
        fb.drawCylinder({cx, 0.0f, cz}, 0.30f, 0.24f, 4.8f, 6, stoneCol);
        fb.drawBox(Mat4::translate({cx, 0.15f, cz}), 0.72f, 0.30f, 0.72f, hexColor(0x2c303a));
        fb.drawBox(Mat4::translate({cx, 4.65f, cz}), 0.78f, 0.32f, 0.78f, brassCol * 0.70f);

        const float ang2 = ((i + 1) / 8.0f) * 2.0f * kPi + kPi / 8.0f;
        const Vec3f pA{cx, 4.75f, cz};
        const Vec3f pB{std::cos(ang2) * colR, 4.75f, std::sin(ang2) * colR};
        const Vec3f mid = (pA + pB) * 0.5f;
        const float span = len3(pB - pA);
        const float yaw = std::atan2(pB.x - pA.x, pB.z - pA.z);
        fb.drawBox(Mat4::translate(mid) * Mat4::rotY(yaw), 0.34f, 0.42f, span, hexColor(0x2a2d36));

        const float bx = std::cos(ang) * (colR - 0.68f);
        const float bz = std::sin(ang) * (colR - 0.68f);
        fb.drawCylinder({bx, 0.0f, bz}, 0.12f, 0.09f, 1.26f, 6, hexColor(0x2d2a26));
        fb.drawCylinder({bx, 1.24f, bz}, 0.14f, 0.24f, 0.22f, 6, brassCol);

        const float flick = 0.04f * std::sin(worldT * 9.0f + i * 1.3f);
        fb.drawGlowSprite({bx, 1.62f + flick, bz}, 0.46f + flick, hexColor(0xff7e26), 0.60f, true);
        fb.drawGlowSprite({bx, 1.58f + flick, bz}, 0.18f, flameCol, 0.92f, true);
    }

    // Floating dust motes (slow down with worldT!)
    for (int i = 0; i < 36; ++i) {
        const float seed = i * 1.6180339f;
        const float a = seed * 6.28f + worldT * 0.08f;
        const float rad = 1.0f + std::fmod(seed * 3.7f, 4.2f);
        const float y = 0.35f + std::fmod(seed * 2.1f + worldT * 0.22f, 3.2f);
        fb.drawGlowSprite({std::cos(a) * rad, y, std::sin(a) * rad}, 0.042f, hexColor(0xf4cfa0), 0.40f, true);
    }
}

// ---------------------------------------------------------------------------
// First-Person Full-Color Viewmodel (Real CC0 MD3 Weapons + Oxblood/Brass Hands)
// ---------------------------------------------------------------------------
void drawViewmodel(Framebuffer& fb,
                   int equippedRosterIdx,
                   const std::map<int, Md3Model>& wepModels,
                   float animT,
                   float swingPhase,
                   float recoilPhase,
                   float leverPhase,
                   bool spinShieldOn,
                   bool guardSweepOn,
                   bool holdingCaughtBolt,
                   bool twoHandedBraced,
                   Color3 accentEmissive) {
    fb.clearDepth();

    const Color3 gloveCol = hexColor(0x782428);
    const Color3 cuffCol  = hexColor(0xd4a44e);

    const float bobX = std::sin(animT * 3.2f) * 0.008f;
    const float bobY = std::abs(std::cos(animT * 3.2f)) * 0.009f;

    Vec3f rPos{0.26f + bobX, -0.23f - bobY, -0.44f};
    float rPitch = 0.0f, rYaw = 0.0f, rRoll = 0.0f;

    if (equippedRosterIdx < 0) {
        // Empty right hand (catching / throwing crimson bolt!)
        if (holdingCaughtBolt) {
            rPos = {0.14f, -0.10f, -0.48f};
            rPitch = 0.22f;
            rYaw = -0.18f;
        } else if (swingPhase > 0.0f) {
            const float s = std::sin(swingPhase * kPi);
            rPos = {0.12f - s * 0.14f, -0.10f + s * 0.05f, -0.44f - s * 0.28f};
            rPitch = -0.25f * s;
        }
    } else if (equippedRosterIdx == 5) {
        // vestry_shard (light dagger)
        rPos = {0.26f + bobX, -0.21f - bobY, -0.42f};
        if (swingPhase > 0.0f) {
            const float s = std::sin(swingPhase * kPi);
            rPos.x -= s * 0.44f;
            rPos.y += s * 0.10f;
            rPos.z -= s * 0.14f;
            rYaw += s * 1.15f;
            rRoll += s * 1.25f;
        }
    } else if (equippedRosterIdx == 17) {
        // vesper_bellows (12-round pistol)
        rPos = {0.22f + bobX * 0.6f, -0.20f - bobY * 0.6f, -0.44f + recoilPhase * 0.09f};
        rPitch += recoilPhase * 0.40f;
    } else if (equippedRosterIdx == 8) {
        // mourning_oar (2-handed polearm)
        rPos = {0.20f + bobX * 0.5f, -0.24f - bobY * 0.5f, -0.46f};
        if (spinShieldOn) {
            rPos = {0.0f, -0.08f, -0.58f};
            rRoll = animT * 18.0f;
            rPitch = 0.12f;
        } else if (guardSweepOn) {
            const float sw = std::sin(animT * 10.5f);
            rPos = {sw * 0.34f, -0.06f, -0.52f};
            rYaw = sw * 1.10f;
            rRoll = 1.25f;
        }
    } else if (equippedRosterIdx == 21) {
        // dolmen_oracle (braced lever rifle)
        rPos = {0.18f + bobX * 0.4f, -0.21f - bobY * 0.4f, -0.42f + recoilPhase * 0.11f};
        rPitch += recoilPhase * 0.30f + std::sin(leverPhase * kPi) * 0.38f;
        rRoll -= std::sin(leverPhase * kPi) * 0.28f;
    }

    const Mat4 rHandM = Mat4::translate(rPos) * Mat4::rotY(rYaw) * Mat4::rotX(rPitch) * Mat4::rotZ(rRoll);
    fb.drawBox(rHandM, 0.082f, 0.064f, 0.130f, gloveCol, {0, 0, 0}, true);
    fb.drawBox(rHandM * Mat4::translate({0.0f, 0.0f, 0.072f}), 0.096f, 0.078f, 0.055f, cuffCol, {0, 0, 0}, true);

    // Glowing caught crimson bolt held inside bare right hand!
    if (equippedRosterIdx < 0 && holdingCaughtBolt) {
        const Mat4 bM = rHandM * Mat4::translate({0.0f, 0.02f, -0.08f}) * Mat4::rotY(animT * 6.0f);
        fb.drawBox(bM, 0.075f, 0.075f, 0.16f, hexColor(0xff2038), hexColor(0xff4a5a) * 0.9f, true, true);
        fb.drawBox(bM, 0.038f, 0.038f, 0.20f, hexColor(0xffffff), hexColor(0xffffff) * 0.8f, true, true);
    }

    // Left hand
    Vec3f lPos{-0.28f - bobX, -0.26f - bobY, -0.42f};
    if (twoHandedBraced) {
        lPos = {-0.07f + bobX * 0.4f, -0.21f - bobY * 0.4f, -0.58f + recoilPhase * 0.08f};
    }
    const Mat4 lHandM = Mat4::translate(lPos);
    fb.drawBox(lHandM, 0.082f, 0.064f, 0.130f, gloveCol, {0, 0, 0}, true);
    fb.drawBox(lHandM * Mat4::translate({0.0f, 0.0f, 0.072f}), 0.096f, 0.078f, 0.055f, cuffCol, {0, 0, 0}, true);

    // Draw the real CC0 Infirmary Relic MD3 weapon in full vivid color
    auto it = wepModels.find(equippedRosterIdx);
    if (it != wepModels.end()) {
        float wScale = 0.95f;
        Vec3f wOfs{0.0f, 0.02f, -0.05f};
        if (equippedRosterIdx == 5) { wScale = 1.00f; wOfs = {0.0f, 0.03f, -0.06f}; }
        else if (equippedRosterIdx == 17) { wScale = 1.12f; wOfs = {0.0f, 0.04f, -0.08f}; }
        else if (equippedRosterIdx == 8) { wScale = 0.72f; wOfs = {-0.05f, 0.02f, -0.10f}; }
        else if (equippedRosterIdx == 21) { wScale = 0.92f; wOfs = {-0.05f, 0.05f, -0.04f}; }
        const Mat4 wepM = rHandM * Mat4::translate(wOfs) * Mat4::scale(wScale);
        fb.drawMd3(it->second, wepM, animT * 8.0f, {1.0f, 1.0f, 1.0f}, accentEmissive, true);
    }

    // Polearm Mode 3: Front Pinwheel Spin Shield visual (teal ring + spinning brass blades)
    if (equippedRosterIdx == 8 && spinShieldOn) {
        const Mat4 shM = Mat4::translate({0.0f, -0.05f, -0.76f}) * Mat4::rotZ(animT * 17.0f);
        fb.drawBox(shM, 0.80f, 0.042f, 0.018f, hexColor(0xf5c85b), hexColor(0xf5c85b) * 0.45f, true, true);
        fb.drawBox(shM * Mat4::rotZ(kPi * 0.5f), 0.80f, 0.042f, 0.018f, hexColor(0xf5c85b), hexColor(0xf5c85b) * 0.45f, true, true);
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
// Iteration 03 HUD: Time-Scale Meter + STAGE Playspace Radar + 24-Weapon Panel
// ---------------------------------------------------------------------------
Color3 ammoColor(Ammo a) {
    switch (a) {
        case Ammo::Plain:  return hexColor(0xd2d8e2);
        case Ammo::Heavy:  return hexColor(0xe6c88a);
        case Ammo::Cinder: return hexColor(0xff7b29);
        case Ammo::Bile:   return hexColor(0x7ce84b);
        case Ammo::Aether: return hexColor(0xb680ff);
    }
    return hexColor(0xffffff);
}

void drawStillnessHud(Framebuffer& fb,
                      const SuperhotTacticalSim& sim,
                      const std::string& actCaption,
                      const std::string& techCaption,
                      const std::string& centerBanner,
                      Color3 centerBannerCol,
                      float centerBannerAlpha,
                      float hitmarkerFlash,
                      bool holdingCaughtBolt) {
    const Color3 panelBg     = hexColor(0x0a0d14);
    const Color3 glassCyan   = hexColor(0x64e2f8);
    const Color3 warmAmber   = hexColor(0xffb84a);
    const Color3 crimson     = hexColor(0xff2e44);
    const Color3 brassBorder = hexColor(0xb8924a);
    const Color3 bone        = hexColor(0xeee6d8);
    const Color3 muted       = hexColor(0x94a3b8);

    const float ts = sim.time_state.time_scale;
    const float actFrac = clampf((ts - 0.04f) / 0.96f, 0.0f, 1.0f);
    const Color3 tsCol = lerpCol(glassCyan, warmAmber, actFrac);

    // 1. Top-Left: Title & Act Caption Pill
    fb.fillRect(20, 18, 495, 62, panelBg, 0.82f);
    fb.drawRectBorder(20, 18, 495, 62, 2, tsCol, 0.80f);
    fb.fillRect(20, 18, 7, 62, tsCol, 0.95f);
    fb.drawText(36, 27, "VESPER OSSUARY // STILLNESS & GLASS", 2, tsCol);
    fb.drawText(36, 53, actCaption, 2, bone);

    // 2. Top-Right: TIME SCALE METER + 6DOF SPEED + MASS COST BADGE
    const int tpX = kWidth - 360;
    const int tpY = 18;
    const int tpW = 340;
    const int tpH = 228;
    fb.fillRect(tpX, tpY, tpW, tpH, panelBg, 0.84f);
    fb.drawRectBorder(tpX, tpY, tpW, tpH, 2, tsCol, 0.88f);

    fb.drawText(tpX + 16, tpY + 12, "TIME SCALE", 2, muted);
    const std::string stateTag = (ts <= 0.12f) ? "CRYSTAL STILL"
                               : (ts >= 0.80f) ? "FULL ACTION!"
                                               : "MOTION DRIVEN";
    fb.drawText(tpX + 150, tpY + 12, stateTag, 2, tsCol);

    std::ostringstream tsStr;
    tsStr << std::fixed << std::setprecision(2) << ts << "X";
    fb.drawText(tpX + 16, tpY + 34, tsStr.str(), 5, tsCol);

    // 6DoF Speed readout beside big TIME SCALE digits
    std::ostringstream spdStr;
    spdStr << std::fixed << std::setprecision(2) << sim.rig.combinedMotionSpeed() << " M/S";
    fb.drawText(tpX + 186, tpY + 38, "6DOF SPEED", 2, muted);
    fb.drawText(tpX + 186, tpY + 58, spdStr.str(), 2, bone);

    // Time Scale Bar (0.04x .. 1.00x)
    const int barX = tpX + 16;
    const int barY = tpY + 86;
    const int barW = tpW - 32;
    const int barH = 16;
    fb.fillRect(barX, barY, barW, barH, hexColor(0x161b26), 0.95f);
    const int fillW = std::max(8, static_cast<int>(barW * actFrac));
    fb.fillRect(barX, barY, fillW, barH, tsCol, 0.95f);
    fb.drawRectBorder(barX, barY, barW, barH, 1, tsCol, 0.85f);
    fb.drawText(barX, barY + 20, "0.04X", 1, glassCyan);
    fb.drawText(barX + barW - 28, barY + 20, "1.00X", 1, warmAmber);

    // Weapon Mass / Time-Cost Badge
    const int wIdx = sim.rig.right().equipped_weapon;
    fb.fillRect(tpX + 14, tpY + 120, tpW - 28, 44, hexColor(0x121722), 0.92f);
    fb.drawRectBorder(tpX + 14, tpY + 120, tpW - 28, 44, 1, brassBorder, 0.78f);
    if (wIdx >= 0 && wIdx < static_cast<int>(kRosterCount)) {
        const auto& sp = kRoster24[static_cast<size_t>(wIdx)];
        const float mult = TimeDilationState::massTimeMultiplier(sp.mass_kg);
        std::ostringstream mLine;
        mLine << "MASS: " << std::fixed << std::setprecision(2) << sp.mass_kg
              << " KG | " << std::setprecision(2) << mult << "X TIME";
        fb.drawText(tpX + 22, tpY + 127, std::string(sp.label), 2, hexColor(0xffd85a));
        fb.drawText(tpX + 22, tpY + 147, mLine.str(), 1, bone);
    } else {
        fb.drawText(tpX + 22, tpY + 127, "EMPTY HAND (6DOF)", 2, hexColor(0xff5a6a));
        fb.drawText(tpX + 22, tpY + 147, "MASS: 0.00 KG | 0.85X TIME COST", 1, bone);
    }

    // Live Tactical Counters
    std::ostringstream st1, st2;
    st1 << "WEAVED:" << sim.stats.bolts_weaved_past
        << "  SLICED:" << sim.stats.bolts_sliced
        << "  CAUGHT:" << sim.stats.bolts_caught;
    st2 << "DEFLECT:" << sim.stats.bolts_spin_deflected
        << "  PIERCE:" << sim.stats.rifle_pierce_hits
        << "  HITS:" << sim.stats.player_hits_taken;
    fb.drawText(tpX + 16, tpY + 176, st1.str(), 1, hexColor(0x9eeaf9));
    fb.drawText(tpX + 16, tpY + 194, st2.str(), 1,
                sim.stats.player_hits_taken == 0 ? hexColor(0x63e88c) : crimson);
    std::ostringstream wt;
    wt << "WORLD " << std::fixed << std::setprecision(1) << sim.time_state.world_time_s
       << "S / REAL " << sim.time_state.real_time_s << "S";
    fb.drawText(tpX + 16, tpY + 210, wt.str(), 1, muted);

    // 3. Bottom-Left: LIVE STAGE PLAYSPACE FLOOR RADAR (clearWalkingRoom)
    const int rpX = 20;
    const int rpY = kHeight - 196;
    const int rpW = 398;
    const int rpH = 176;
    fb.fillRect(rpX, rpY, rpW, rpH, panelBg, 0.85f);
    fb.drawRectBorder(rpX, rpY, rpW, rpH, 2, glassCyan, 0.82f);

    // Radar map square (152x152) on the left of the panel
    const int mapX = rpX + 12;
    const int mapY = rpY + 12;
    const int mapS = 152;
    fb.fillRect(mapX, mapY, mapS, mapS, hexColor(0x101620), 0.96f);
    fb.drawRectBorder(mapX, mapY, mapS, mapS, 1, hexColor(0x3a4a62), 0.9f);

    // World XZ [-2.4, +2.4] -> radar pixels
    auto toRadarX = [&](float wx) -> int {
        return mapX + static_cast<int>(clampf((wx + 2.4f) / 4.8f, 0.0f, 1.0f) * (mapS - 1));
    };
    auto toRadarY = [&](float wz) -> int {
        return mapY + static_cast<int>(clampf((wz + 2.4f) / 4.8f, 0.0f, 1.0f) * (mapS - 1));
    };

    // Physical room walls (-2.2 .. +2.2)
    {
        const int rx0 = toRadarX(-2.2f), ry0 = toRadarY(-2.2f);
        const int rx1 = toRadarX( 2.2f), ry1 = toRadarY( 2.2f);
        fb.drawRectBorder(rx0, ry0, rx1 - rx0, ry1 - ry0, 1, hexColor(0x6c7a90), 0.85f);
    }
    // Corner stone pillar obstacle ([-2.2..-1.4, -2.2..-1.4])
    {
        const int px0 = toRadarX(-2.2f), py0 = toRadarY(-2.2f);
        const int px1 = toRadarX(-1.4f), py1 = toRadarY(-1.4f);
        fb.fillRect(px0, py0, px1 - px0, py1 - py0, hexColor(0x4a3538), 0.90f);
        fb.drawRectBorder(px0, py0, px1 - px0, py1 - py0, 1, hexColor(0xa65050), 0.9f);
    }
    // Carved clearWalkingRoom safe area
    if (sim.locomotion.has_clear_room) {
        const auto& cr = sim.locomotion.clear_room;
        const float hw = cr.area.width * 0.5f;
        const float hd = cr.area.depth * 0.5f;
        const int cx0 = toRadarX(cr.center.x - hw), cy0 = toRadarY(cr.center.z - hd);
        const int cx1 = toRadarX(cr.center.x + hw), cy1 = toRadarY(cr.center.z + hd);
        fb.fillRect(cx0, cy0, cx1 - cx0, cy1 - cy0, hexColor(0x16424a), 0.52f);
        fb.drawRectBorder(cx0, cy0, cx1 - cx0, cy1 - cy0, 2, hexColor(0x4fe8cc), 0.92f);
    }

    // Neutral anchor crosshair
    {
        const int nx = toRadarX(sim.locomotion.neutral_head_xz.x);
        const int ny = toRadarY(sim.locomotion.neutral_head_xz.z);
        fb.fillRect(nx - 5, ny, 11, 1, hexColor(0x64748b), 0.8f);
        fb.fillRect(nx, ny - 5, 1, 11, hexColor(0x64748b), 0.8f);
    }

    // Active enemies on radar (orange/amber diamonds)
    for (const auto& e : sim.enemies) {
        if (!e.alive) continue;
        const int ex = toRadarX(e.pos.x);
        const int ey = toRadarY(clampf(e.pos.z, -2.35f, 2.35f));
        fb.fillRect(ex - 3, ey - 3, 7, 7, hexColor(0xff9436), 0.90f);
    }

    // Active danmaku bolts on radar (glowing crimson dots + trails)
    for (const auto& b : sim.bolts) {
        if (!b.active) continue;
        const int bx = toRadarX(b.pos.x);
        const int by = toRadarY(clampf(b.pos.z, -2.35f, 2.35f));
        const Color3 bc = b.from_player ? hexColor(0x5ef2d6) : crimson;
        fb.fillCircle(bx, by, 3, bc, 0.98f);
        const int tx = toRadarX(b.pos.x - b.vel.x * 0.08f);
        const int ty = toRadarY(clampf(b.pos.z - b.vel.z * 0.08f, -2.35f, 2.35f));
        fb.drawLine2D(tx, ty, bx, by, bc, 0.85f);
    }

    // Live player head/foot dot
    {
        const int hx = toRadarX(sim.locomotion.head_stage_pos.x);
        const int hy = toRadarY(sim.locomotion.head_stage_pos.z);
        // Facing cone (-Z is up on radar)
        fb.drawLine2D(hx, hy, hx - 9, hy - 14, glassCyan, 0.65f);
        fb.drawLine2D(hx, hy, hx + 9, hy - 14, glassCyan, 0.65f);
        if (sim.locomotion.crouched) {
            fb.drawRectBorder(hx - 7, hy - 7, 15, 15, 2, warmAmber, 0.95f);
        }
        fb.fillCircle(hx, hy, 5, sim.locomotion.dodge_lean_active ? warmAmber : glassCyan, 1.0f);
    }

    // Radar telemetry column
    const int rtX = mapX + mapS + 14;
    fb.drawText(rtX, rpY + 14, "STAGE PLAYSPACE", 2, glassCyan);
    fb.drawText(rtX, rpY + 36, "CLEARWALKINGROOM", 1, hexColor(0x4fe8cc));

    std::ostringstream leanStr;
    leanStr << "LEAN: " << std::fixed << std::setprecision(2) << std::showpos
            << sim.locomotion.lateral_displacement_m << "M";
    fb.drawText(rtX, rpY + 56, leanStr.str(), 2,
                sim.locomotion.dodge_lean_active ? warmAmber : bone);

    std::ostringstream headStr;
    headStr << "HEAD: " << std::fixed << std::setprecision(2) << sim.locomotion.head_height_m << "M";
    fb.drawText(rtX, rpY + 80, headStr.str(), 2,
                sim.locomotion.crouched ? warmAmber : bone);

    const std::string stance = sim.locomotion.crouched ? "CROUCH WEAVE!"
                             : sim.locomotion.dodge_lean_active ? "LATERAL WEAVE"
                             : "STANDING READY";
    fb.drawText(rtX, rpY + 106, stance, 2,
                (sim.locomotion.crouched || sim.locomotion.dodge_lean_active) ? hexColor(0x63e88c) : muted);

    std::ostringstream hitsStr;
    hitsStr << "HITS TAKEN: " << sim.stats.player_hits_taken;
    fb.drawText(rtX, rpY + 132, hitsStr.str(), 2,
                sim.stats.player_hits_taken == 0 ? hexColor(0x63e88c) : crimson);
    fb.drawText(rtX, rpY + 154, "ZERO ARTIFICIAL MOVE", 1, muted);

    // 4. Bottom-Right: 24-WEAPON ROSTER & 6DoF TECH PANEL
    const int wpX = kWidth - 398;
    const int wpY = kHeight - 134;
    const int wpW = 378;
    const int wpH = 114;
    fb.fillRect(wpX, wpY, wpW, wpH, panelBg, 0.85f);
    fb.drawRectBorder(wpX, wpY, wpW, wpH, 2, brassBorder, 0.88f);

    if (wIdx >= 0 && wIdx < static_cast<int>(kRosterCount)) {
        const auto& sp = kRoster24[static_cast<size_t>(wIdx)];
        std::ostringstream hdr;
        hdr << "#" << std::setw(2) << std::setfill('0') << (wIdx + 1) << "/24 " << sp.label;
        fb.drawText(wpX + 14, wpY + 12, hdr.str(), 2, hexColor(0xffd85a));
    } else {
        fb.drawText(wpX + 14, wpY + 12, "EMPTY HAND // 6DOF GRIP", 2, hexColor(0xff5a6a));
    }
    fb.drawText(wpX + 14, wpY + 36, techCaption, 2, bone);

    // Weapon-class specific live status strip
    if (wIdx == 17) {
        // 12-round cylinder (vesper_bellows)
        const auto* ps = sim.pistols[5].capacity > 0 ? &sim.pistols[5] : nullptr;
        if (ps) {
            std::ostringstream cStr;
            cStr << "CYL " << ps->loadedCount() << "/12";
            fb.drawText(wpX + 14, wpY + 66, cStr.str(), 2, hexColor(0xffd85a));
            for (int c = 0; c < 12; ++c) {
                const int cxP = wpX + 14 + c * 29;
                const int cyP = wpY + 90;
                const auto& ch = ps->chambers[static_cast<size_t>(c)];
                if (ch.has_value()) {
                    fb.fillRect(cxP, cyP, 22, 14, ammoColor(*ch), 0.95f);
                } else {
                    fb.fillRect(cxP, cyP, 22, 14, hexColor(0x1a1d26), 0.95f);
                }
                fb.drawRectBorder(cxP, cyP, 22, 14, 1, brassBorder, 0.8f);
            }
        }
    } else if (wIdx == 8) {
        // 2-Handed Polearm (mourning_oar)
        const std::string pMode = sim.polearm_spin.shield ? "MODE 3: PINWHEEL SHIELD"
                                : sim.stats.polearm_sweeps > 0 ? "MODE 2: GUARD SWEEP (0 HP)"
                                : "2-HAND BRACED SHAFT";
        fb.drawText(wpX + 14, wpY + 68, pMode, 2,
                    sim.polearm_spin.shield ? hexColor(0x5ef2d6) : warmAmber);
        fb.drawText(wpX + 14, wpY + 92, "BRACED: YES | TWIN-BLADE SPIN", 1, muted);
    } else if (wIdx == 21) {
        // Lever-Action Rifle (dolmen_oracle)
        const auto& rs = sim.rifles[3];
        std::ostringstream rStr;
        rStr << "CHAMBER:" << (rs.chamber.has_value() ? "READY" : "EMPTY")
             << " TUBE:" << rs.magazine.size() << "/4";
        fb.drawText(wpX + 14, wpY + 66, rStr.str(), 2, hexColor(0x7be8ff));
        std::ostringstream lStr;
        lStr << "2-HAND BRACED | LEVER CYCLES: " << sim.stats.rifle_lever_cycles;
        fb.drawText(wpX + 14, wpY + 92, lStr.str(), 1, warmAmber);
    } else if (wIdx == 5) {
        fb.drawText(wpX + 14, wpY + 68, "LIGHT BLADE: 0.65 KG", 2, glassCyan);
        fb.drawText(wpX + 14, wpY + 92, "MID-AIR BOLT SLICE / LOW TIME COST", 1, muted);
    } else {
        fb.drawText(wpX + 14, wpY + 68,
                    holdingCaughtBolt ? "BOLT CAUGHT! SWING TO THROW" : "SQUEEZE GRIP TO CATCH BOLT",
                    2, holdingCaughtBolt ? crimson : glassCyan);
        fb.drawText(wpX + 14, wpY + 92, "6DOF EMPTY-HAND INTERCEPT", 1, muted);
    }

    // 5. Center Crosshair + Hitmarker + Center Event Banner
    const int cx = kWidth / 2, cy = kHeight / 2;
    fb.fillRect(cx - 10, cy - 1, 7, 2, tsCol, 0.85f);
    fb.fillRect(cx + 4, cy - 1, 7, 2, tsCol, 0.85f);
    fb.fillRect(cx - 1, cy - 10, 2, 7, tsCol, 0.85f);
    fb.fillRect(cx - 1, cy + 4, 2, 7, tsCol, 0.85f);
    if (hitmarkerFlash > 0.05f) {
        for (int d = 6; d <= 14; ++d) {
            fb.blendPixel(cx - d, cy - d, hexColor(0xffd84a), hitmarkerFlash, true);
            fb.blendPixel(cx + d, cy - d, hexColor(0xffd84a), hitmarkerFlash, true);
            fb.blendPixel(cx - d, cy + d, hexColor(0xffd84a), hitmarkerFlash, true);
            fb.blendPixel(cx + d, cy + d, hexColor(0xffd84a), hitmarkerFlash, true);
        }
    }

    if (centerBannerAlpha > 0.05f && !centerBanner.empty()) {
        const int bScale = (fb.textWidth(centerBanner, 3) > 520) ? 2 : 3;
        const int bw = fb.textWidth(centerBanner, bScale) + 28;
        const int bh = (bScale == 3) ? 38 : 28;
        const int bcx = std::min(cx, kWidth - 380 - bw / 2);
        fb.fillRect(bcx - bw / 2, 92, bw, bh, panelBg, 0.80f * centerBannerAlpha);
        fb.drawRectBorder(bcx - bw / 2, 92, bw, bh, 2, centerBannerCol, 0.92f * centerBannerAlpha);
        fb.drawTextCentered(bcx, 92 + (bh - 7 * bScale) / 2, centerBanner, bScale, centerBannerCol, centerBannerAlpha);
    }
}

} // namespace

int main() {
    // 1. Load real PSX MD3 enemies & CC0 Infirmary Relic MD3 weapons
    Md3Model mdlHusk, mdlWarden, mdlButcher;
    const std::string enemyBase = "prototypes/cc0_enemy_roster_psx";
    if (!loadMD3(enemyBase + "/models/ward_husk.md3", enemyBase, "skins/ward_husk_ccb3a6d39d14.tga", true, mdlHusk) ||
        !loadMD3(enemyBase + "/models/scythe_warden.md3", enemyBase, "skins/scythe_warden_9c7208163403.tga", true, mdlWarden) ||
        !loadMD3(enemyBase + "/models/theatre_butcher.md3", enemyBase, "skins/theatre_butcher_a8e4372f2773.tga", true, mdlButcher)) {
        std::cerr << "ERROR: failed to load PSX MD3 enemy models\n";
        return 1;
    }

    std::map<int, Md3Model> wepModels;
    const std::string wepBase = "prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
    if (!loadMD3(wepBase + "/models/sword/vestry_shard.md3", wepBase, "skins/d219648097568bdc20d7.tga", false, wepModels[5]) ||
        !loadMD3(wepBase + "/models/pistol/vesper_bellows.md3", wepBase, "skins/439ffc5338cfa9fcf8a1.tga", false, wepModels[17]) ||
        !loadMD3(wepBase + "/models/polearm/mourning_oar.md3", wepBase, "skins/439ffc5338cfa9fcf8a1.tga", false, wepModels[8]) ||
        !loadMD3(wepBase + "/models/rifle/dolmen_oracle.md3", wepBase, "skins/439ffc5338cfa9fcf8a1.tga", false, wepModels[21])) {
        std::cerr << "ERROR: failed to load CC0 Infirmary Relic MD3 weapons\n";
        return 1;
    }

    // 2. Initialize REAL C++20 SuperhotTacticalSim
    SuperhotTacticalSim sim{};
    if (!sim.configurePlayspace(makeOssuaryRoom(), {3.6f, 3.6f}, iron::Vec3{0.f, 1.66f, 0.f}, 0.12f)) {
        std::cerr << "ERROR: configurePlayspace failed\n";
        return 1;
    }

    const int idHusk    = sim.spawnEnemy({-1.35f, 0.f, -2.55f}, 240.f, 120.f);
    const int idWarden  = sim.spawnEnemy({ 0.00f, 0.f, -2.95f}, 320.f, 150.f);
    const int idButcher = sim.spawnEnemy({ 1.35f, 0.f, -2.55f}, 260.f, 130.f);

    std::vector<EnemyVisual> enemyVis = {
        {idHusk,    "WARD HUSK",       &mdlHusk,    1.78f, 0.0f, 0.0f},
        {idWarden,  "SCYTHE WARDEN",   &mdlWarden,  2.22f, 0.0f, 0.4f},
        {idButcher, "THEATRE BUTCHER", &mdlButcher, 1.94f, 0.0f, 0.8f},
    };

    // Start with vestry_shard (index 5, 0.65 kg)
    sim.rig.equipWeapon(hands::Side::Right, 5);
    sim.locomotion.setNeutralAnchor({0.f, 1.66f, 0.f}, 0.f);

    // 3. VFX & Choreography State
    Framebuffer fb;
    std::vector<BeamVfx> beams;
    std::vector<ParticleVfx> particles;

    std::string actCaption = "ACT I: 0.04X STILLNESS & PLAYSPACE WEAVE";
    std::string techCaption = "VESTRY SHARD // BOLT SLICE";
    std::string centerBanner = "STILLNESS & GLASS // 0.04X TIME";
    Color3 centerBannerCol = hexColor(0x64e2f8);
    float centerBannerTimer = 1.6f;

    float swingPhase = 0.0f;
    float recoilPhase = 0.0f;
    float leverPhase = 0.0f;
    float hitmarkerFlash = 0.0f;
    float flashBorder = 0.0f;
    Color3 flashBorderCol = hexColor(0x64e2f8);
    bool guardSweepVisual = false;

    auto setBanner = [&](const std::string& txt, Color3 col, float dur = 1.35f) {
        centerBanner = txt;
        centerBannerCol = col;
        centerBannerTimer = dur;
    };

    auto spawnBurst = [&](Vec3f origin, int count, Color3 col, float speed) {
        for (int i = 0; i < count; ++i) {
            const float a = (i * 2.39996f) + sim.time_state.real_time_s * 11.0f;
            const float elev = ((i % 7) - 3) * 0.28f;
            ParticleVfx p;
            p.pos = origin;
            p.vel = Vec3f{std::cos(a), 0.45f + elev, std::sin(a)} * (speed * (0.6f + (i % 5) * 0.16f));
            p.col = col;
            p.radius = 0.055f;
            p.maxLife = 0.48f;
            p.life = p.maxLife;
            particles.push_back(p);
        }
    };

    std::array<bool, 48> fired{};
    auto onceAt = [&](int idx, double t, double trig) -> bool {
        if (!fired[static_cast<size_t>(idx)] && t >= trig) {
            fired[static_cast<size_t>(idx)] = true;
            return true;
        }
        return false;
    };

    // Track previous sim counters to trigger VFX on real sim events
    int prevSliced = 0, prevCaught = 0, prevThrown = 0, prevDeflect = 0, prevSweeps = 0;
    int prevPistol = 0, prevRifle = 0, prevLever = 0;

    // 4. Main 600-frame Render Loop (20.0 s @ 30 fps, 60 Hz sim sub-stepping)
    for (int frame = 0; frame < kTotalFrames; ++frame) {
        const double tFrame = frame / static_cast<double>(kFps);
        constexpr float kFrameDt = 1.0f / static_cast<float>(kFps);
        constexpr int kSubSteps = 2;
        constexpr float kSimDt = kFrameDt / static_cast<float>(kSubSteps);

        for (int sub = 0; sub < kSubSteps; ++sub) {
            const double t = tFrame + (sub * kSimDt);

            // Default neutral standing poses inside STAGE
            hands::Pose stageHead = makePose(0.f, 1.66f, 0.f, 0.f);
            hands::Pose stageLeft = makePose(-0.25f, 1.25f, -0.32f, 0.f);
            hands::Pose stageRight = makePose(0.25f, 1.25f, -0.32f, 0.f);
            float lTrig = 0.f, lGrip = 0.f, rTrig = 0.f, rGrip = 1.f;
            guardSweepVisual = false;

            // ---------------------------------------------------------------
            // ACT I (0.0s - 4.2s): 0.04x STILLNESS, 3-LANE WEAVE & BOLT SLICE
            // ---------------------------------------------------------------
            if (t < 4.2) {
                if (onceAt(0, t, 0.15)) {
                    sim.locomotion.setNeutralAnchor({0.f, 1.66f, 0.f}, 0.f);
                    // 3-lane crimson slow-mo danmaku volley
                    sim.spawnEnemyBolt({ 0.00f, 1.25f, -2.55f}, {0.f, 0.f, 5.2f}, 25.f, 0);
                    sim.spawnEnemyBolt({ 0.38f, 1.56f, -2.90f}, {0.f, 0.f, 5.2f}, 25.f, 1);
                    sim.spawnEnemyBolt({-0.34f, 1.18f, -2.72f}, {0.f, 0.f, 5.2f}, 25.f, 2);
                }
                if (t < 0.70) {
                    // Dead still -> exact 0.04x glass stillness
                } else if (t < 1.55) {
                    // Physical lateral lean right (+0.38m) & crouch (1.04m)
                    const float u = static_cast<float>((t - 0.70) / 0.85);
                    const float s = u * u * (3.f - 2.f * u);
                    stageHead = makePose(0.38f * s, 1.66f - 0.62f * s, 0.f);
                    stageLeft = makePose(stageHead.p.x - 0.24f, stageHead.p.y - 0.32f, -0.30f);
                    stageRight = makePose(stageHead.p.x + 0.24f, stageHead.p.y - 0.32f, -0.30f);
                    if (onceAt(1, t, 1.15)) {
                        setBanner("PHYSICAL WEAVE: LEAN + CROUCH", hexColor(0x4fe8cc), 1.3f);
                    }
                } else if (t < 2.10) {
                    // Hold crystal-still in crouched weave at t=1.8s (contact sheet frame 1!)
                    stageHead = makePose(0.38f, 1.04f, 0.f);
                    stageLeft = makePose(0.14f, 0.72f, -0.30f);
                    stageRight = makePose(0.62f, 0.72f, -0.30f);
                } else if (t < 2.90) {
                    // Gently wave off-hand while staying crouched so all 3 bolts zoom safely past!
                    const float wave = 0.24f * std::sin(static_cast<float>((t - 2.10) * 14.0));
                    stageHead = makePose(0.38f, 1.04f, 0.f);
                    stageLeft = makePose(0.14f, 0.72f, -0.30f + wave);
                    stageRight = makePose(0.62f, 0.72f, -0.30f);
                } else if (t < 3.25) {
                    // Stand back up cleanly to center
                    const float u = static_cast<float>((t - 2.90) / 0.35);
                    stageHead = makePose(0.38f * (1.f - u), 1.04f + 0.62f * u, 0.f);
                    stageLeft = makePose(stageHead.p.x - 0.24f, stageHead.p.y - 0.38f, -0.30f);
                    stageRight = makePose(stageHead.p.x + 0.24f, stageHead.p.y - 0.38f, -0.30f);
                    if (onceAt(2, t, 3.00)) {
                        setBanner("3-LANE WEAVE CLEAR! 0 HITS", hexColor(0x63e88c), 0.70f);
                    }
                } else if (t < 3.40) {
                    // Brief stillness settle before slicing incoming bolt
                    stageHead = makePose(0.f, 1.66f, 0.f);
                    stageLeft = makePose(-0.25f, 1.25f, -0.32f);
                    stageRight = makePose(0.22f, 1.25f, -0.32f);
                    if (onceAt(15, t, 3.36)) {
                        sim.spawnEnemyBolt({0.05f, 1.25f, -0.60f}, {0.f, 0.f, 1.2f}, 25.f, 0);
                    }
                } else {
                    // Mid-air slow-mo bolt slice with light vestry_shard (0.65 kg)
                    const float u = clampf(static_cast<float>((t - 3.40) / 0.42), 0.f, 1.f);
                    const float rx = 0.22f - 0.38f * u;
                    stageRight = makePose(rx, 1.25f, -0.32f);
                }
            }
            // ---------------------------------------------------------------
            // ACT II (4.2s - 7.8s): EMPTY-HAND BOLT CATCH & THROW-BACK
            // ---------------------------------------------------------------
            else if (t < 7.8) {
                if (onceAt(3, t, 4.20)) {
                    sim.rig.equipWeapon(hands::Side::Right, -1); // Empty right hand
                    actCaption = "ACT II: EMPTY-HAND CATCH & THROW-BACK";
                    techCaption = "6DOF GRIP // MID-AIR BOLT CATCH";
                    setBanner("EMPTY HAND: CATCH INCOMING BOLT", hexColor(0x64e2f8), 0.95f);
                    sim.spawnEnemyBolt({0.18f, 1.25f, -0.44f}, {0.f, 0.f, 1.6f}, 25.f, 1);
                }
                if (t < 4.75) {
                    // Hold still at 0.04x as bolt drifts close
                    rGrip = 0.f;
                    stageRight = makePose(0.22f, 1.25f, -0.32f);
                } else if (t < 5.75) {
                    // Squeeze grip to catch the crimson bolt & hold it in crystalline stillness (t=5.2s!)
                    rGrip = 1.f;
                    stageRight = makePose(0.18f, 1.25f, -0.35f);
                } else if (t < 6.10) {
                    // Aim & whip right hand rapidly toward ward_husk (-1.35, 1.25, -2.55) -> 1.00x burst!
                    const float u = static_cast<float>((t - 5.75) / 0.35);
                    rGrip = 1.f;
                    stageRight = makePose(0.18f - 0.34f * u, 1.25f, -0.35f - 0.56f * u, 0.52f);
                } else if (t < 6.20) {
                    // Release grip -> THROW BACK!
                    rGrip = 0.f;
                    stageRight = makePose(-0.22f, 1.25f, -1.02f, 0.52f);
                    swingPhase = 1.0f;
                } else {
                    // Keep active motion so thrown bolt rockets into ward_husk at 1.00x!
                    rGrip = 0.f;
                    const float swing = 0.25f * std::sin(static_cast<float>((t - 6.20) * 16.0));
                    stageRight = makePose(0.18f + swing, 1.25f, -0.38f);
                }
            }
            // ---------------------------------------------------------------
            // ACT III (7.8s - 11.8s): 12-ROUND PISTOL CYLINDER (vesper_bellows)
            // ---------------------------------------------------------------
            else if (t < 11.8) {
                if (onceAt(4, t, 7.80)) {
                    sim.rig.equipWeapon(hands::Side::Right, 17); // vesper_bellows (12-cap)
                    // Pre-populate mixed ammo in the 12 chambers for rich HUD display
                    if (auto* p = sim.pistolState(17)) {
                        const Ammo pattern[12] = {
                            Ammo::Heavy, Ammo::Cinder, Ammo::Plain, Ammo::Aether,
                            Ammo::Heavy, Ammo::Cinder, Ammo::Bile,  Ammo::Plain,
                            Ammo::Heavy, Ammo::Aether, Ammo::Cinder, Ammo::Plain
                        };
                        for (int i = 0; i < 12; ++i) p->chambers[static_cast<size_t>(i)] = pattern[i];
                        p->barrel_index = 0;
                        p->open = false;
                    }
                    actCaption = "ACT III: 12-ROUND PISTOL CYLINDER";
                    techCaption = "VESPER BELLOWS // 12-CAP";
                    setBanner("VESPER BELLOWS: 12-ROUND CYLINDER", hexColor(0xffd85a), 1.05f);
                }

                // Aim smoothly across Warden -> Butcher -> Husk
                float aimYaw = 0.f;
                if (t >= 8.9 && t < 9.7) aimYaw = -0.44f;       // toward Butcher (+1.35, -2.55)
                else if (t >= 9.7 && t < 10.5) aimYaw = 0.44f;  // toward Husk (-1.35, -2.55)
                stageRight = makePose(0.0f, 1.25f, -0.30f, aimYaw);

                // Fan-fire 6 shots between 8.30s and 10.25s (including right at t=8.60s!)
                const double shotTimes[6] = {8.30, 8.58, 9.00, 9.35, 9.80, 10.15};
                for (int sIdx = 0; sIdx < 6; ++sIdx) {
                    if (t >= shotTimes[sIdx] && t < shotTimes[sIdx] + 0.09) {
                        rTrig = 1.f;
                    }
                }

                // Round-preserving cylinder open/load/close (6/12 -> 8/12)
                if (onceAt(5, t, 10.55)) {
                    sim.openPistolCylinder(hands::Side::Right);
                    setBanner("CYLINDER OPEN: 6 UNFIRED PRESERVED", hexColor(0x64e2f8), 0.70f);
                }
                if (onceAt(6, t, 10.85)) {
                    sim.loadPistolRound(hands::Side::Right, Ammo::Cinder);
                }
                if (onceAt(7, t, 11.10)) {
                    sim.loadPistolRound(hands::Side::Right, Ammo::Aether);
                    sim.closePistolCylinder(hands::Side::Right);
                    setBanner("LOADED +2 (8/12) -> CYLINDER CLOSED", hexColor(0x63e88c), 0.75f);
                }
            }
            // ---------------------------------------------------------------
            // ACT IV (11.45s/11.8s - 15.8s): 2-HANDED POLEARM SPIN & GUARD SWEEP
            // ---------------------------------------------------------------
            else if (t < 15.8) {
                if (onceAt(8, t, 11.80)) {
                    sim.rig.equipWeapon(hands::Side::Right, 8); // mourning_oar (TwinBladeSpin)
                    sim.polearm_spin = {};
                    actCaption = "ACT IV: 2-HAND POLEARM SPIN & SWEEP";
                    techCaption = "MODE 3: PINWHEEL SHIELD";
                    setBanner("MOURNING OAR: PINWHEEL SHIELD!", hexColor(0x5ef2d6), 1.15f);
                }

                lGrip = 1.f;
                rGrip = 1.f;

                if (t < 13.85) {
                    // Mode 3: Vertical pinwheel spin in front of chest
                    const float angle = static_cast<float>((t - 11.80) * 10.5);
                    const iron::Vec3 center{0.f, 1.32f, -0.40f};
                    const iron::Vec3 half{0.20f * std::cos(angle), 0.20f * std::sin(angle), 0.f};
                    stageRight = makePose(center.x - half.x, center.y - half.y, center.z);
                    stageLeft  = makePose(center.x + half.x, center.y + half.y, center.z);

                    // Spawn 3 incoming bolts aimed directly at the pinwheel shield
                    if (onceAt(9, t, 11.95)) {
                        sim.spawnEnemyBolt({0.00f, 1.32f, -1.65f}, {0.f, 0.f, 4.8f}, 25.f, 0);
                    }
                    if (onceAt(10, t, 12.50)) {
                        sim.spawnEnemyBolt({0.05f, 1.34f, -1.85f}, {0.f, 0.f, 5.2f}, 25.f, 1);
                    }
                    if (onceAt(11, t, 13.05)) {
                        sim.spawnEnemyBolt({-0.05f, 1.30f, -1.85f}, {0.f, 0.f, 5.2f}, 25.f, 2);
                    }
                } else {
                    // Mode 2: Overhead / around-body horizontal guard sweep (0 HP, massive guard shatter)
                    if (onceAt(12, t, 13.85)) {
                        sim.polearm_spin = {};
                        if (auto* w = sim.findEnemy(idWarden)) {
                            w->alive = true;
                            w->hp = std::max(w->hp, 220.f);
                            w->guard = 150.f;
                            w->staggered = false;
                            w->pos = {0.0f, 0.0f, -1.72f};
                        }
                        techCaption = "MODE 2: GUARD SWEEP (0 HP DMG)";
                        setBanner("OVERHEAD GUARD SWEEP -> SHATTER!", hexColor(0xff9838), 1.45f);
                    }
                    guardSweepVisual = true;
                    const float angle = static_cast<float>((t - 13.85) * 7.8);
                    const iron::Vec3 center{0.f, 1.72f, -0.30f};
                    const iron::Vec3 half{0.22f * std::cos(angle), 0.f, 0.22f * std::sin(angle)};
                    stageRight = makePose(center.x - half.x, center.y, center.z - half.z);
                    stageLeft  = makePose(center.x + half.x, center.y, center.z + half.z);
                }
            }
            // ---------------------------------------------------------------
            // ACT V (15.8s - 20.0s): dolmen_oracle BRACED 3-ENEMY PIERCE
            // ---------------------------------------------------------------
            else {
                if (onceAt(13, t, 15.80)) {
                    sim.rig.equipWeapon(hands::Side::Right, 21); // dolmen_oracle (OraclePierce, 3.50 kg)
                    sim.polearm_spin = {};
                    // Line up all 3 enemies in single file along -Z!
                    if (auto* e1 = sim.findEnemy(idHusk)) {
                        e1->alive = true; e1->hp = 120.f; e1->max_hp = 120.f; e1->guard = 100.f; e1->staggered = false;
                        e1->pos = {0.0f, 0.0f, -2.35f};
                    }
                    if (auto* e2 = sim.findEnemy(idWarden)) {
                        e2->alive = true; e2->hp = 120.f; e2->max_hp = 120.f; e2->guard = 100.f; e2->staggered = false;
                        e2->pos = {0.0f, 0.0f, -3.35f};
                    }
                    if (auto* e3 = sim.findEnemy(idButcher)) {
                        e3->alive = true; e3->hp = 120.f; e3->max_hp = 120.f; e3->guard = 100.f; e3->staggered = false;
                        e3->pos = {0.0f, 0.0f, -4.35f};
                    }
                    actCaption = "ACT V: DOLMEN ORACLE 3-ENEMY PIERCE";
                    techCaption = "2-HAND BRACED // 3X PIERCE";
                    setBanner("3 ENEMIES LINED UP -> HOLD STILL", hexColor(0x7be8ff), 1.15f);
                }

                lGrip = 1.f;
                rGrip = 1.f;
                stageLeft  = makePose(0.f, 1.25f, -0.65f);
                stageRight = makePose(0.f, 1.25f, -0.25f);

                if (t >= 17.05 && t < 17.30) {
                    // First braced piercing shot!
                    rTrig = 1.f;
                } else if (t >= 17.30 && t < 18.10) {
                    // Manual RifleLeverGesture while trigger stays held!
                    rTrig = 1.f;
                    const float u = static_cast<float>((t - 17.30) / 0.80);
                    const float dy = -0.105f * std::sin(u * kPi);
                    stageRight = makePose(0.f, 1.25f + dy, -0.25f);
                    leverPhase = std::sin(u * kPi);
                } else if (t >= 18.10 && t < 18.74) {
                    // Release trigger & hold still at 0.04x
                    rTrig = 0.f;
                } else if (t >= 18.74 && t < 19.15) {
                    // Second finishing braced piercing shot right at t=18.8s (contact sheet frame 6!)
                    rTrig = 1.f;
                    // Add forward recoil/follow-through motion so time_scale hits 1.00x full warm color!
                    const float u = static_cast<float>((t - 18.74) / 0.41);
                    stageRight = makePose(0.f, 1.25f, -0.25f + 0.08f * std::sin(u * kPi));
                    stageLeft  = makePose(0.f, 1.25f, -0.65f + 0.08f * std::sin(u * kPi));
                } else if (t >= 19.20) {
                    if (onceAt(14, t, 19.20)) {
                        setBanner("STILLNESS & GLASS // 0 HITS TAKEN", hexColor(0x64e2f8), 1.5f);
                    }
                }
            }

            // Step REAL SuperhotTacticalSim
            sim.step(kSimDt, stageHead, stageLeft, lTrig, lGrip, stageRight, rTrig, rGrip);

            // Detect real sim events to spawn crisp 3D VFX
            if (sim.stats.bolts_sliced > prevSliced) {
                prevSliced = sim.stats.bolts_sliced;
                swingPhase = 1.0f;
                hitmarkerFlash = 1.0f;
                flashBorder = 0.85f;
                flashBorderCol = hexColor(0x64e2f8);
                spawnBurst({0.02f, 1.25f, -0.62f}, 24, hexColor(0xff2e44), 3.6f);
                spawnBurst({0.02f, 1.25f, -0.62f}, 16, hexColor(0x64e2f8), 4.2f);
                beams.push_back({{-0.35f, 1.48f, -0.60f}, {0.38f, 1.02f, -0.60f}, hexColor(0x64e2f8), hexColor(0xffffff), 12.0f, 0.42f, 0.42f});
                setBanner("BOLT SLICED! (0.65KG LOW TIME COST)", hexColor(0x64e2f8), 1.05f);
            }
            if (sim.stats.bolts_caught > prevCaught) {
                prevCaught = sim.stats.bolts_caught;
                flashBorder = 0.70f;
                flashBorderCol = hexColor(0xff2e44);
                spawnBurst({0.18f, 1.25f, -0.40f}, 14, hexColor(0xff2e44), 2.4f);
                setBanner("BOLT CAUGHT IN MID-AIR! (0.04X)", hexColor(0xff4a5a), 1.05f);
            }
            if (sim.stats.bolts_thrown_back > prevThrown) {
                prevThrown = sim.stats.bolts_thrown_back;
                hitmarkerFlash = 1.0f;
                flashBorder = 0.90f;
                flashBorderCol = hexColor(0xffb84a);
                beams.push_back({{-0.15f, 1.25f, -0.70f}, {-1.35f, 1.25f, -2.55f}, hexColor(0xff4a5a), hexColor(0xfff0b3), 14.0f, 0.48f, 0.48f});
                spawnBurst({-1.35f, 1.25f, -2.55f}, 26, hexColor(0xff4a5a), 4.4f);
                enemyVis[0].hitFlash = 1.0f;
                setBanner("BOLT THROWN BACK -> 1.00X IMPACT!", hexColor(0xffb84a), 1.25f);
            }
            if (sim.stats.pistol_shots > prevPistol) {
                prevPistol = sim.stats.pistol_shots;
                recoilPhase = 1.0f;
                hitmarkerFlash = 1.0f;
                const Vec3f muzzle = toVec3f(sim.rig.right().pose.p) + toVec3f(sim.rig.right().forwardAxis()) * 0.35f;
                const Vec3f aimEnd = muzzle + toVec3f(sim.rig.right().forwardAxis()) * 3.2f;
                beams.push_back({muzzle, aimEnd, hexColor(0xff9436), hexColor(0xfff4c2), 10.0f, 0.32f, 0.32f});
                spawnBurst(aimEnd, 14, hexColor(0xffd85a), 3.6f);
                for (auto& ev : enemyVis) {
                    if (auto* e = sim.findEnemy(ev.simId)) {
                        if (pointToSegmentDist(e->torsoCenter(), {muzzle.x, muzzle.y, muzzle.z}, {aimEnd.x, aimEnd.y, aimEnd.z}) < 0.65f) {
                            ev.hitFlash = 1.0f;
                        }
                    }
                }
            }
            if (sim.stats.bolts_spin_deflected > prevDeflect) {
                prevDeflect = sim.stats.bolts_spin_deflected;
                hitmarkerFlash = 1.0f;
                flashBorder = 0.85f;
                flashBorderCol = hexColor(0x5ef2d6);
                spawnBurst({0.0f, 1.32f, -0.62f}, 24, hexColor(0x5ef2d6), 4.5f);
                beams.push_back({{0.0f, 1.32f, -0.62f}, {0.0f, 1.35f, -2.95f}, hexColor(0x5ef2d6), hexColor(0xffffff), 12.0f, 0.42f, 0.42f});
                setBanner("PINWHEEL DEFLECT! (0 MELEE HP)", hexColor(0x5ef2d6), 0.95f);
            }
            if (sim.stats.polearm_sweeps > prevSweeps) {
                prevSweeps = sim.stats.polearm_sweeps;
                hitmarkerFlash = 1.0f;
                flashBorder = 0.90f;
                flashBorderCol = hexColor(0xff9838);
                enemyVis[1].hitFlash = 1.0f;
                beams.push_back({{-1.35f, 1.40f, -1.65f}, {1.35f, 1.25f, -1.65f}, hexColor(0xff9838), hexColor(0xfff1c2), 18.0f, 0.58f, 0.58f});
                spawnBurst({0.0f, 1.30f, -1.72f}, 28, hexColor(0xff9838), 4.6f);
                setBanner("GUARD SHATTERED! (0.0 HP DMG)", hexColor(0xff9838), 1.15f);
            }
            if (sim.stats.rifle_shots > prevRifle) {
                prevRifle = sim.stats.rifle_shots;
                recoilPhase = 1.0f;
                hitmarkerFlash = 1.0f;
                flashBorder = 1.0f;
                flashBorderCol = hexColor(0xffd84a);
                // Force dramatic 1.00x action burst on heavy 3.50 kg rifle shot
                sim.time_state.injectActionBurst(1.00f, 3.50f);
                const Vec3f muzzle{0.05f, 1.25f, -0.95f};
                const Vec3f farPt{0.0f, 1.25f, -5.20f};
                beams.push_back({muzzle, farPt, hexColor(0xffb84a), hexColor(0xffffff), 22.0f, 0.65f, 0.65f});
                beams.push_back({muzzle, farPt, hexColor(0x7be8ff), hexColor(0xffffff), 12.0f, 0.55f, 0.55f});
                for (size_t i = 0; i < enemyVis.size(); ++i) {
                    enemyVis[i].hitFlash = 1.0f;
                    if (auto* e = sim.findEnemy(enemyVis[i].simId)) {
                        spawnBurst({e->pos.x, 1.25f, e->pos.z}, 20, hexColor(0xffd84a), 4.6f);
                    }
                }
                setBanner("ORACLE PIERCE! 3 ENEMIES HIT (1.00X)", hexColor(0xffd84a), 1.35f);
            }
            if (sim.stats.rifle_lever_cycles > prevLever) {
                prevLever = sim.stats.rifle_lever_cycles;
                setBanner("MANUAL LEVER CYCLE -> CHAMBER READY!", hexColor(0x7be8ff), 0.75f);
            }
        }

        // Update VFX timers (world particles scale slightly with time_scale for slow-mo feel!)
        const float ts = sim.time_state.time_scale;
        const float vfxDt = kFrameDt * (0.28f + 0.72f * ts);
        swingPhase = std::max(0.0f, swingPhase - kFrameDt * 2.6f);
        recoilPhase = std::max(0.0f, recoilPhase - kFrameDt * 4.2f);
        leverPhase = std::max(0.0f, leverPhase - kFrameDt * 2.5f);
        hitmarkerFlash = std::max(0.0f, hitmarkerFlash - kFrameDt * 3.2f);
        flashBorder = std::max(0.0f, flashBorder - kFrameDt * 2.4f);
        centerBannerTimer = std::max(0.0f, centerBannerTimer - kFrameDt);

        for (auto& bm : beams) bm.life -= kFrameDt;
        beams.erase(std::remove_if(beams.begin(), beams.end(), [](const BeamVfx& b) { return b.life <= 0.0f; }), beams.end());

        for (auto& pt : particles) {
            pt.life -= vfxDt;
            pt.vel.y -= 4.2f * vfxDt;
            pt.pos = pt.pos + pt.vel * vfxDt;
        }
        particles.erase(std::remove_if(particles.begin(), particles.end(), [](const ParticleVfx& p) { return p.life <= 0.0f; }), particles.end());

        // -------------------------------------------------------------------
        // Render 3D World Frame
        // -------------------------------------------------------------------
        const Vec3f headWorld = toVec3f(sim.locomotion.headWorldPos());
        Vec3f camPos = headWorld + Vec3f{0.0f, 0.0f, 0.35f};
        Vec3f lookTarget{headWorld.x * 0.25f, 1.28f, -2.95f};
        if (tFrame >= 15.8) {
            // Slight dramatic offset in Act V so all 3 lined-up enemies are clearly visible in depth!
            camPos = {0.22f, 1.56f, 0.32f};
            lookTarget = {0.0f, 1.25f, -3.35f};
        }

        fb.camPos = camPos;
        fb.view = Mat4::lookAt(camPos, lookTarget, {0.0f, 1.0f, 0.0f});
        const float worldT = sim.time_state.world_time_s;
        for (int i = 0; i < 4; ++i) {
            const float ang = (i / 4.0f) * 2.0f * kPi + kPi * 0.25f;
            fb.env.candles[i] = {std::cos(ang) * 4.5f, 1.7f, std::sin(ang) * 4.5f};
            fb.env.candleIntensity[i] = 2.3f + 0.35f * std::sin(worldT * 8.5f + i * 1.57f);
        }

        fb.clear(hexColor(0x0b0e16), hexColor(0x18141a));
        drawArena(fb, worldT);

        // Draw Enemies (real PSX MD3 models animated by worldT -> frozen in 0.04x!)
        for (auto& ev : enemyVis) {
            ev.hitFlash = std::max(0.0f, ev.hitFlash - kFrameDt * 3.5f);
            const EnemyUnit* e = sim.findEnemy(ev.simId);
            if (!e || !e->alive) continue;

            const Vec3f ep{e->pos.x, 0.0f, e->pos.z};
            const float yaw = std::atan2(camPos.x - ep.x, camPos.z - ep.z);
            const float rawH = std::max(0.1f, ev.model->max_y - ev.model->min_y);
            const float sc = ev.targetHeight / rawH;

            float md3Frame = 1.0f;
            if (e->staggered) {
                md3Frame = 25.0f + std::fmod(worldT * 10.0f, 10.0f);
            } else {
                md3Frame = 1.0f + std::fmod((worldT + ev.animPhase) * 8.0f, 11.0f);
            }

            Color3 tint{1.0f, 1.0f, 1.0f};
            Color3 emis{0.0f, 0.0f, 0.0f};
            if (ev.hitFlash > 0.05f) emis = emis + hexColor(0xffd89c) * (ev.hitFlash * 1.15f);
            if (e->staggered) {
                fb.drawRingXZ({ep.x, 0.04f, ep.z}, 0.58f, 0.72f, 24, hexColor(0xff9838), 0.90f, true);
            }

            const Mat4 m = Mat4::translate({ep.x, -ev.model->min_y * sc, ep.z})
                         * Mat4::rotY(yaw)
                         * Mat4::scale(sc);
            fb.drawMd3(*ev.model, m, md3Frame, tint, emis, false);

            // World-space HP & Guard bar above enemy head
            float bx, by, bDepth;
            if (fb.projectWorld({ep.x, ev.targetHeight + 0.30f, ep.z}, bx, by, bDepth)) {
                const int bw = static_cast<int>(clampf(210.0f / bDepth, 44.0f, 112.0f));
                const int bh = 7;
                const int x0 = static_cast<int>(bx) - bw / 2;
                const int y0 = static_cast<int>(by);
                fb.fillRect(x0 - 2, y0 - 2, bw + 4, bh + 8, hexColor(0x0a0d14), 0.80f);
                const float eHpPct = clampf(e->hp / std::max(1.0f, e->max_hp), 0.0f, 1.0f);
                const float eGdPct = clampf(e->guard / std::max(1.0f, e->max_guard), 0.0f, 1.0f);
                fb.fillRect(x0, y0, static_cast<int>(bw * eHpPct), bh, hexColor(0xe03a35), 0.95f);
                fb.fillRect(x0, y0 + bh + 2, static_cast<int>(bw * eGdPct), 3,
                            e->staggered ? hexColor(0xff9838) : hexColor(0x62d9e8), 0.95f);
            }
        }

        // *** APPLY STILLNESS & GLASS TIME-DILATION COLOR GRADE TO WORLD ***
        // When ts == 0.04x, arena & enemies become cool crystalline desaturated glass;
        // when ts == 1.00x, full warm ossuary amber/oxblood color shines through!
        fb.applyTimeDilationGrade(ts);

        // Draw Glowing Crimson Danmaku Bolts + Vivid Trails AFTER grading so they POP!
        for (const auto& b : sim.bolts) {
            if (!b.active || b.caught) continue;
            const Vec3f bp = toVec3f(b.pos);
            const Vec3f dir = norm3(toVec3f(b.vel));
            const Vec3f tail = bp - dir * 0.72f;
            const Color3 outerC = b.from_player ? hexColor(0x4ff2d6) : hexColor(0xff1e38);
            const Color3 coreC  = b.from_player ? hexColor(0xffffff) : hexColor(0xffd0d8);
            fb.drawBeam3D(tail, bp, 9.5f, outerC, coreC, 0.95f);
            fb.drawGlowSprite(bp, 0.22f, outerC, 0.95f, true);
            fb.drawGlowSprite(bp, 0.09f, hexColor(0xffffff), 1.0f, true);
        }

        // Act V braced piercing targeting sightline while holding still
        if (tFrame >= 16.0 && tFrame < 17.05) {
            fb.drawBeam3D({0.05f, 1.25f, -0.85f}, {0.0f, 1.25f, -4.60f}, 3.5f, hexColor(0x64e2f8), hexColor(0xffffff), 0.55f);
        }

        // Draw Additive Beams & Particles (vivid un-desaturated!)
        for (const auto& bm : beams) {
            const float a = clampf(bm.life / bm.maxLife, 0.0f, 1.0f);
            fb.drawBeam3D(bm.a, bm.b, bm.thickness * (0.55f + 0.45f * a), bm.outerCol, bm.coreCol, a);
        }
        for (const auto& pt : particles) {
            const float a = clampf(pt.life / pt.maxLife, 0.0f, 1.0f);
            fb.drawGlowSprite(pt.pos, pt.radius * (0.6f + 0.6f * a), pt.col, a * 0.95f, true);
        }

        // Draw First-Person Player Weapon & Hands in FULL VIVID COLOR (post-grade!)
        const bool holdingCaught = sim.caught_bolt_id[1].has_value();
        Color3 wepEmis{0, 0, 0};
        if (sim.rig.right().equipped_weapon == 8 && sim.polearm_spin.shield) {
            wepEmis = hexColor(0x5ef2d6) * 0.35f;
        } else if (sim.rig.right().equipped_weapon == 21 && recoilPhase > 0.1f) {
            wepEmis = hexColor(0xffb84a) * (recoilPhase * 0.6f);
        }
        drawViewmodel(fb, sim.rig.right().equipped_weapon, wepModels,
                      static_cast<float>(tFrame), swingPhase, recoilPhase, leverPhase,
                      sim.polearm_spin.shield, guardSweepVisual, holdingCaught,
                      sim.rig.two_handed_braced, wepEmis);

        // Event border flash
        if (flashBorder > 0.05f) {
            fb.drawRectBorder(0, 0, kWidth, kHeight, 12, flashBorderCol, flashBorder * 0.34f);
        }

        // Draw Iteration 03 Stillness & Glass HUD
        drawStillnessHud(fb, sim, actCaption, techCaption,
                         centerBanner, centerBannerCol, clampf(centerBannerTimer * 2.0f, 0.0f, 1.0f),
                         hitmarkerFlash, holdingCaught);

        // Stream raw RGB24 frame to stdout
        if (std::fwrite(fb.rgb.data(), 1, fb.rgb.size(), stdout) != fb.rgb.size()) {
            std::cerr << "ERROR: failed writing frame " << frame << "\n";
            return 1;
        }
    }

    std::fflush(stdout);
    std::cerr << "Rendered " << kTotalFrames << " frames (" << kDurationS << "s @ " << kFps
              << " fps). Sim stats: weaved=" << sim.stats.bolts_weaved_past
              << " sliced=" << sim.stats.bolts_sliced
              << " caught=" << sim.stats.bolts_caught
              << " thrown=" << sim.stats.bolts_thrown_back
              << " pistol=" << sim.stats.pistol_shots
              << " spin_deflect=" << sim.stats.bolts_spin_deflected
              << " polearm_sweeps=" << sim.stats.polearm_sweeps
              << " sweep_hp_dmg=" << sim.stats.polearm_sweep_hp_damage
              << " rifle=" << sim.stats.rifle_shots
              << " pierce=" << sim.stats.rifle_pierce_hits
              << " lever=" << sim.stats.rifle_lever_cycles
              << " hits_taken=" << sim.stats.player_hits_taken
              << " world_time=" << sim.time_state.world_time_s
              << "s / real_time=" << sim.time_state.real_time_s << "s\n";
    return 0;
}
