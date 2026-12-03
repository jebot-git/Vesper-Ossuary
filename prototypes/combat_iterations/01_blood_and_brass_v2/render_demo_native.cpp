// Vesper Ossuary — Iteration 01: Blood & Brass v2 Synthetic Gameplay Renderer (C++20)
//
// Drives the REAL C++20 BloodAndBrassV2Sim (sim.hpp) while loading the real
// PSX MD3 enemies (prototypes/cc0_enemy_roster_psx/) and 10 distinct CC0
// Infirmary Relic MD3 weapons from kRoster24
// (prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/).
//
// Showcases all 3 hard design points visually on screen:
//   1. Real Playspace Locomotion (STAGE Playspace Floor Radar, clearWalkingRoom,
//      neutral anchor, physical sidestep +EVADE, crouch +EVADE, forward lunge,
//      close-range <= 2.4 m Blood-is-Fuel healing, ZERO artificial dash).
//   2. Full 24-Weapon Roster (kRoster24 swaps across 10 distinct weapons, live
//      weapon label, trait, cylinder/magazine count, per-weapon Freshness bars).
//   3. 6DoF 4-Weapon Ultrakill Tech (Sword +PARRY & +PROJECTILE BOOST, Pistol
//      round-preserving cylinder flick & Votive Coins +RICOSHOT, Polearm strict
//      3-mode +SPIN DEFLECT / 0-HP +GUARD SHATTER / +SPIN SHOCKWAVE, Lever Rifle
//      +LEVER SNAP & +RAILCOIN, climbing Style D -> ULTRAKILL with Hard Damage clear).
//
// Streams 600 raw 1280x720 RGB24 frames (20.0s @ 30fps) to stdout for ffmpeg.

#include "sim.hpp"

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
using namespace vesper::vr::iter01;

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
// Visual Effects State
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
    bool toPlayer = false;
};

struct VisualCoin {
    Vec3f pos, vel;
    float spin = 0.0f;
    bool active = true;
};

struct VisualBolt {
    Vec3f pos, vel;
    Color3 col;
    float life = 0.0f;
    bool active = true;
};

struct EnemyVisual {
    int simId = -1;
    std::string archetype;
    const Md3Model* model = nullptr;
    float targetHeight = 1.95f;
    float hitFlash = 0.0f;
    float animTime = 0.0f;
};

// ---------------------------------------------------------------------------
// 6DoF Simulation Helpers (driving real BloodAndBrassV2Sim)
// ---------------------------------------------------------------------------
hands::Pose makePose(float x, float y, float z, iron::Quaternion q = {0, 0, 0, 1}) {
    return {{x, y, z}, iron::normalized(q)};
}

PhysicalRoom makeDemoRoom() {
    PhysicalRoom r;
    r.floor = {
        {-1.5f, 0.f, -1.3f},
        { 1.5f, 0.f, -1.3f},
        { 1.5f, 0.f,  1.3f},
        {-1.5f, 0.f,  1.3f},
    };
    return r;
}

dungeon::Playspace makeDemoStage() {
    dungeon::Playspace s;
    s.width = 2.6f;
    s.depth = 2.4f;
    return s;
}

void perform6DoFCut(BloodAndBrassV2Sim& sim, hands::Side side,
                    iron::Vec3 head_p, iron::Vec3 start_p, iron::Vec3 delta_p,
                    int steps = 10, float dt = 0.016f, bool also_hold_other_grip = false,
                    iron::Vec3 other_p = {-0.25f, 1.25f, -0.35f}) {
    const hands::Pose head = makePose(head_p.x, head_p.y, head_p.z);
    if (side == hands::Side::Right) {
        sim.stepTracking(dt, head,
                         makePose(other_p.x, other_p.y, other_p.z), 0.f, also_hold_other_grip ? 1.f : 0.f,
                         makePose(start_p.x, start_p.y, start_p.z), 0.f, 1.f);
    } else {
        sim.stepTracking(dt, head,
                         makePose(start_p.x, start_p.y, start_p.z), 0.f, 1.f,
                         makePose(other_p.x, other_p.y, other_p.z), 0.f, also_hold_other_grip ? 1.f : 0.f);
    }
    for (int i = 1; i <= steps; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(steps);
        const iron::Vec3 p = start_p + delta_p * u;
        const iron::Vec3 op = also_hold_other_grip ? (other_p + delta_p * (u * 0.85f)) : other_p;
        if (side == hands::Side::Right) {
            sim.stepTracking(dt, head,
                             makePose(op.x, op.y, op.z), 0.f, also_hold_other_grip ? 1.f : 0.f,
                             makePose(p.x, p.y, p.z), 0.f, 1.f);
        } else {
            sim.stepTracking(dt, head,
                             makePose(p.x, p.y, p.z), 0.f, 1.f,
                             makePose(op.x, op.y, op.z), 0.f, also_hold_other_grip ? 1.f : 0.f);
        }
    }
}

ActionResult perform6DoFRifleLeverCycle(BloodAndBrassV2Sim& sim, iron::Vec3 head_p) {
    const hands::Pose head = makePose(head_p.x, head_p.y, head_p.z);
    const hands::Pose supp = makePose(head_p.x, head_p.y - 0.30f, head_p.z - 0.62f);
    const float dt = 0.02f;
    ActionResult res;

    sim.stepTracking(dt, head, supp, 0.f, 1.f,
                     makePose(head_p.x, head_p.y - 0.30f, head_p.z - 0.24f), 1.f, 1.f);
    sim.sampleRifleLever(dt);

    for (int i = 1; i <= 5; ++i) {
        const float u = static_cast<float>(i) / 5.f;
        sim.stepTracking(dt, head, supp, 0.f, 1.f,
                         makePose(head_p.x, head_p.y - 0.30f - 0.11f * u, head_p.z - 0.24f - 0.04f * u), 1.f, 1.f);
        res = sim.sampleRifleLever(dt);
        if (res.accepted) break;
    }
    if (!res.accepted) {
        for (int i = 1; i <= 6; ++i) {
            const float u = static_cast<float>(i) / 6.f;
            sim.stepTracking(dt, head, supp, 0.f, 1.f,
                             makePose(head_p.x, head_p.y - 0.41f + 0.11f * u, head_p.z - 0.28f + 0.04f * u), 1.f, 1.f);
            res = sim.sampleRifleLever(dt);
            if (res.accepted) break;
        }
    }
    // Release trigger so rifle is immediately ready to fire.
    sim.stepTracking(dt, head, supp, 0.f, 1.f,
                     makePose(head_p.x, head_p.y - 0.30f, head_p.z - 0.24f), 0.f, 1.f);
    return res;
}

// ---------------------------------------------------------------------------
// Arena Drawing (with physical clearWalkingRoom floor ward outline!)
// ---------------------------------------------------------------------------
void drawArena(Framebuffer& fb, float worldT, const PlayspaceLocomotion& loco) {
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

// ---------------------------------------------------------------------------
// Style Rank & Formatting Helpers
// ---------------------------------------------------------------------------
Color3 styleRankColor(StyleRank r) {
    switch (r) {
        case StyleRank::D:         return hexColor(0x7fa6c9);
        case StyleRank::C:         return hexColor(0x52c97a);
        case StyleRank::B:         return hexColor(0xe8c44a);
        case StyleRank::A:         return hexColor(0xff9436);
        case StyleRank::S:         return hexColor(0xff4b3a);
        case StyleRank::SS:        return hexColor(0xff2a6d);
        case StyleRank::SSS:       return hexColor(0xff1e56);
        case StyleRank::ULTRAKILL: return hexColor(0xffd84a);
    }
    return hexColor(0xffffff);
}

std::string toUpperAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        if (c == '_') c = ' ';
        else if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return out;
}

std::string shortWeaponCode(int widx) {
    if (widx < 0 || widx >= static_cast<int>(kRosterCount)) return "---";
    const std::string s = toUpperAscii(kRoster24[static_cast<size_t>(widx)].label);
    return s.size() > 8 ? s.substr(0, 8) : s;
}

// ---------------------------------------------------------------------------
// Full Iteration 01 HUD:
//   - Top-Left: Title & Act Caption
//   - Left-Middle: STAGE Playspace Floor Radar (clearWalkingRoom + head/foot dot + neutral anchor + sidestep/crouch/lunge)
//   - Top-Right: Style Meter (D..ULTRAKILL) + Bonus Feed + Per-Weapon Freshness (4 recent weapons)
//   - Bottom-Left: HP + Hard Damage + Blood-is-Fuel <= 2.4m + Physical Evade I-Frames (ZERO artificial dash)
//   - Bottom-Right: Full 24-Weapon Roster card (index/24, label, trait, cylinder/mag, ammo, per-weapon freshness)
// ---------------------------------------------------------------------------
void drawIter01Hud(Framebuffer& fb,
                   const BloodAndBrassV2Sim& sim,
                   int activeWepIdx,
                   const std::array<int, 4>& trackedFreshIdx,
                   const std::deque<Vec2f>& headTrail,
                   const std::string& actCaption,
                   const std::string& modeCaption,
                   const std::string& centerBanner,
                   Color3 centerBannerCol,
                   float centerBannerAlpha,
                   float bloodHealFlash,
                   float evadeFlash,
                   float hitmarkerFlash,
                   Ammo activeAmmo,
                   int visualCoinReserve,
                   bool spinShieldOn,
                   float leverSnapGlow,
                   float nearestEnemyDistM) {
    const Color3 panelBg = hexColor(0x0b0c12);
    const Color3 brassBorder = hexColor(0xb8924a);
    const Color3 oxblood = hexColor(0xc92a2a);
    const Color3 bone = hexColor(0xece3d3);
    const Color3 muted = hexColor(0x9aa4b4);
    const Color3 cyan = hexColor(0x5ef2d6);
    const Color3 gold = hexColor(0xffd84a);

    // 1. Top-Left Title & Act Caption
    fb.fillRect(20, 16, 488, 62, panelBg, 0.80f);
    fb.drawRectBorder(20, 16, 488, 62, 2, brassBorder, 0.78f);
    fb.fillRect(20, 16, 6, 62, oxblood, 0.95f);
    fb.drawText(36, 25, "ITER 01 // BLOOD & BRASS V2 (24-WEP 6DOF)", 2, hexColor(0xe8c47a));
    fb.drawText(36, 51, actCaption, 2, bone);

    // 2. Left-Middle: LIVE STAGE PLAYSPACE FLOOR RADAR (Hard Point 1)
    const int rdX = 20;
    const int rdY = 92;
    const int rdW = 240;
    const int rdH = 248;
    const auto& loco = sim.locomotion();
    const bool evadingNow = sim.evadeIFramesRemaining() > 0.005 || evadeFlash > 0.15f;

    fb.fillRect(rdX, rdY, rdW, rdH, panelBg, 0.82f);
    fb.drawRectBorder(rdX, rdY, rdW, rdH, 2, evadingNow ? cyan : brassBorder, 0.88f);
    fb.drawText(rdX + 12, rdY + 10, "STAGE PLAYSPACE RADAR", 2, cyan);

    // Floor map box representing clearWalkingRoom
    const int mapX = rdX + 22;
    const int mapY = rdY + 34;
    const int mapW = rdW - 44;
    const int mapH = 114;
    fb.fillRect(mapX, mapY, mapW, mapH, hexColor(0x111720), 0.96f);
    fb.drawRectBorder(mapX, mapY, mapW, mapH, 2, hexColor(0x3a9eb0), 0.90f);

    // Subtle internal 0.5 m grid lines
    for (int gx = 1; gx < 4; ++gx) {
        fb.fillRect(mapX + (mapW * gx) / 4, mapY + 2, 1, mapH - 4, hexColor(0x1f313d), 0.8f);
    }
    for (int gy = 1; gy < 4; ++gy) {
        fb.fillRect(mapX + 2, mapY + (mapH * gy) / 4, mapW - 4, 1, hexColor(0x1f313d), 0.8f);
    }

    const float roomW = loco.has_clear_room ? std::max(0.5f, loco.clear_room.area.width) : 2.6f;
    const float roomD = loco.has_clear_room ? std::max(0.5f, loco.clear_room.area.depth) : 2.4f;
    const float roomCx = loco.has_clear_room ? loco.clear_room.center.x : 0.0f;
    const float roomCz = loco.has_clear_room ? loco.clear_room.center.z : 0.0f;

    auto toRadar = [&](float wx, float wz, int& ox, int& oy) {
        const float nx = clampf((wx - roomCx) / (roomW * 0.5f), -1.0f, 1.0f);
        const float nz = clampf((wz - roomCz) / (roomD * 0.5f), -1.0f, 1.0f);
        ox = mapX + mapW / 2 + static_cast<int>(nx * (mapW * 0.44f));
        oy = mapY + mapH / 2 + static_cast<int>(nz * (mapH * 0.42f));
    };

    // Neutral Anchor crosshair
    int ax = 0, ay = 0;
    toRadar(loco.neutral_head_xz.x, loco.neutral_head_xz.z, ax, ay);
    fb.fillRect(ax - 7, ay, 15, 1, gold, 0.85f);
    fb.fillRect(ax, ay - 7, 1, 15, gold, 0.85f);
    fb.drawRectBorder(ax - 4, ay - 4, 9, 9, 1, gold, 0.70f);

    // Physical head/foot path trail
    for (size_t i = 0; i < headTrail.size(); ++i) {
        int tx = 0, ty = 0;
        toRadar(headTrail[i].x, headTrail[i].y, tx, ty);
        const float a = static_cast<float>(i + 1) / static_cast<float>(std::max<size_t>(1, headTrail.size()));
        fb.drawCircleFilled(tx, ty, 2, cyan, a * 0.55f, true);
    }

    // Live physical head/foot dot
    int px = 0, py = 0;
    toRadar(loco.head_stage_pos.x, loco.head_stage_pos.z, px, py);
    const Color3 dotCol = loco.crouched ? hexColor(0xb680ff)
                        : (loco.dodge_lean_active ? cyan : (loco.forward_lunge_active ? hexColor(0xff9436) : gold));
    fb.drawCircleFilled(px, py, 8, dotCol, 0.35f, true);
    fb.drawCircleFilled(px, py, 5, dotCol, 1.0f, false);
    fb.drawCircleFilled(px, py, 2, {1.0f, 1.0f, 1.0f}, 1.0f, false);

    // ClearRoom dimensions + Head Height + Blood Fuel distance
    {
        std::ostringstream rs;
        rs << std::fixed << std::setprecision(1) << "ROOM " << roomW << "X" << roomD << "M  H:" << loco.head_height_m << "M";
        fb.drawText(rdX + 12, rdY + 156, rs.str(), 1, muted);
    }
    {
        std::ostringstream ds;
        ds << std::fixed << std::setprecision(1) << "NEAREST FOE: " << nearestEnemyDistM << "M";
        const bool inBloodRange = nearestEnemyDistM <= kBloodHealRangeM;
        fb.drawText(rdX + 12, rdY + 170, ds.str(), 1, inBloodRange ? hexColor(0xff5252) : muted);
        if (inBloodRange) {
            fb.drawText(rdX + 132, rdY + 170, "[<=2.4M FUEL]", 1, hexColor(0xff5252));
        }
    }

    // Physical Locomotion Status Pills (SIDESTEP / CROUCH / LUNGE)
    const int pillY = rdY + 186;
    const bool stepOn = loco.dodge_lean_active;
    const bool crouchOn = loco.crouched;
    const bool lungeOn = loco.forward_lunge_active;
    fb.fillRect(rdX + 12, pillY, 70, 20, stepOn ? cyan * 0.35f : hexColor(0x161a24), 0.95f);
    fb.drawRectBorder(rdX + 12, pillY, 70, 20, 1, stepOn ? cyan : muted, stepOn ? 1.0f : 0.4f);
    fb.drawText(rdX + 18, pillY + 6, "STEP", 1, stepOn ? cyan : muted);

    fb.fillRect(rdX + 86, pillY, 70, 20, crouchOn ? hexColor(0xb680ff) * 0.35f : hexColor(0x161a24), 0.95f);
    fb.drawRectBorder(rdX + 86, pillY, 70, 20, 1, crouchOn ? hexColor(0xb680ff) : muted, crouchOn ? 1.0f : 0.4f);
    fb.drawText(rdX + 92, pillY + 6, "CROUCH", 1, crouchOn ? hexColor(0xb680ff) : muted);

    fb.fillRect(rdX + 160, pillY, 68, 20, lungeOn ? hexColor(0xff9436) * 0.35f : hexColor(0x161a24), 0.95f);
    fb.drawRectBorder(rdX + 160, pillY, 68, 20, 1, lungeOn ? hexColor(0xff9436) : muted, lungeOn ? 1.0f : 0.4f);
    fb.drawText(rdX + 168, pillY + 6, "LUNGE", 1, lungeOn ? hexColor(0xff9436) : muted);

    // Zero Artificial Dash badge + Evades count
    std::ostringstream evLine;
    evLine << "NO ARTIFICIAL DASH | EVADES:" << sim.evadesLanded();
    fb.drawText(rdX + 12, rdY + 216, evLine.str(), 1, evadingNow ? cyan : hexColor(0xc8b27c));
    fb.drawText(rdX + 12, rdY + 230, "STAGE ANCHOR DRIFT: 0.00M", 1, muted);

    // 3. Top-Right: STYLE METER + BONUS FEED + PER-WEAPON FRESHNESS (24-SLOT)
    const int spX = kWidth - 344;
    const int spY = 16;
    const int spW = 324;
    const int spH = 330;
    const StyleRank rank = sim.styleRank();
    const Color3 rCol = styleRankColor(rank);

    fb.fillRect(spX, spY, spW, spH, panelBg, 0.82f);
    fb.drawRectBorder(spX, spY, spW, spH, 2, rank == StyleRank::ULTRAKILL ? gold : brassBorder, 0.88f);
    if (rank == StyleRank::ULTRAKILL) {
        fb.fillRect(spX + 2, spY + 2, spW - 4, 62, hexColor(0x4a1216), 0.78f);
    }

    const std::string rLabel = styleRankName(rank);
    const int rScale = (rank == StyleRank::ULTRAKILL) ? 4 : 6;
    fb.drawText(spX + 14, spY + 14, rLabel, rScale, rCol);
    if (rank != StyleRank::ULTRAKILL) {
        fb.drawText(spX + 150, spY + 18, "STYLE RANK", 2, muted);
        std::ostringstream ss;
        ss << static_cast<int>(sim.stylePoints()) << " PTS";
        fb.drawText(spX + 150, spY + 42, ss.str(), 2, bone);
    } else {
        fb.drawText(spX + 14, spY + 48, "NO HARD DAMAGE CAP!", 2, hexColor(0xffb84d));
    }

    constexpr float kHudStyleThresholds[8] = {0.f, 150.f, 350.f, 650.f, 1050.f, 1550.f, 2200.f, 3000.f};
    const float nextThr = (rank == StyleRank::ULTRAKILL) ? 3000.0f : kHudStyleThresholds[static_cast<size_t>(rank) + 1];
    const float prevThr = kHudStyleThresholds[static_cast<size_t>(rank)];
    const float prog = (rank == StyleRank::ULTRAKILL)
                       ? 1.0f
                       : clampf((static_cast<float>(sim.stylePoints()) - prevThr) / std::max(1.0f, nextThr - prevThr), 0.0f, 1.0f);
    fb.fillRect(spX + 14, spY + 68, spW - 28, 10, hexColor(0x1b1e27), 0.95f);
    fb.fillRect(spX + 14, spY + 68, static_cast<int>((spW - 28) * prog), 10, rCol, 0.95f);

    // Scrolling Style Bonus Feed (most recent 5 events)
    const auto& log = sim.styleLog();
    int feedY = spY + 86;
    const int startIdx = std::max(0, static_cast<int>(log.size()) - 5);
    for (int i = static_cast<int>(log.size()) - 1; i >= startIdx; --i) {
        const auto& ev = log[static_cast<size_t>(i)];
        Color3 tc = bone;
        if (ev.tag.find("PARRY") != std::string::npos || ev.tag.find("RICOSHOT") != std::string::npos ||
            ev.tag.find("RAILCOIN") != std::string::npos) {
            tc = hexColor(0xffd85a);
        } else if (ev.tag.find("EVADE") != std::string::npos || ev.tag.find("SPIN") != std::string::npos) {
            tc = cyan;
        } else if (ev.tag.find("BILE") != std::string::npos) {
            tc = hexColor(0x7ce84b);
        } else if (ev.tag.find("SHATTER") != std::string::npos || ev.tag.find("BOOST") != std::string::npos ||
                   ev.tag.find("LEVER") != std::string::npos || ev.tag.find("SWITCH") != std::string::npos) {
            tc = hexColor(0xff8c3a);
        }
        std::ostringstream line;
        line << ev.tag << " +" << static_cast<int>(ev.awarded_points);
        fb.drawText(spX + 14, feedY, line.str(), 2, tc);
        feedY += 20;
    }

    // Per-Weapon Freshness Bars (4 recent/active weapons from the 24-weapon roster!)
    const int frBaseY = spY + 198;
    fb.fillRect(spX + 14, frBaseY - 6, spW - 28, 2, brassBorder, 0.45f);
    {
        std::ostringstream fs;
        fs << "PER-WEAPON FRESHNESS (" << sim.distinctWeaponsUsed() << "/24 USED)";
        fb.drawText(spX + 14, frBaseY, fs.str(), 1, muted);
    }
    for (int r = 0; r < 4; ++r) {
        const int wi = trackedFreshIdx[static_cast<size_t>(r)];
        const float val = static_cast<float>(sim.weaponFreshnessValue(static_cast<size_t>(wi)));
        const FreshnessTier tier = sim.weaponFreshnessTier(static_cast<size_t>(wi));
        Color3 fCol = hexColor(0x4fe8cc);
        const char* tStr = "1.5X";
        if (tier == FreshnessTier::Used) { fCol = hexColor(0xe8c44a); tStr = "1.0X"; }
        else if (tier == FreshnessTier::Stale) { fCol = hexColor(0xff8c3a); tStr = "0.5X"; }
        else if (tier == FreshnessTier::Dull) { fCol = hexColor(0xd93a3a); tStr = "0.0X"; }

        const int ry = frBaseY + 16 + r * 26;
        const bool isAct = (wi == activeWepIdx);
        fb.drawText(spX + 14, ry + 2, shortWeaponCode(wi), 1, isAct ? gold : bone);
        fb.fillRect(spX + 116, ry + 1, 134, 12, hexColor(0x181c24), 0.95f);
        fb.fillRect(spX + 116, ry + 1, static_cast<int>(134 * clampf(val, 0.0f, 1.0f)), 12, fCol, 0.95f);
        if (isAct) fb.drawRectBorder(spX + 115, ry, 136, 14, 1, gold, 0.95f);
        fb.drawText(spX + 258, ry, tStr, 2, fCol);
    }

    // 4. Bottom-Left: HP + HARD DAMAGE + BLOOD-IS-FUEL + PHYSICAL EVADE I-FRAMES
    const int hpX = 20;
    const int hpY = kHeight - 122;
    const int hpW = 376;
    const int hpH = 104;
    fb.fillRect(hpX, hpY, hpW, hpH, panelBg, 0.84f);
    fb.drawRectBorder(hpX, hpY, hpW, hpH, 2,
                      bloodHealFlash > 0.1f ? hexColor(0xff3b3b) : (evadingNow ? cyan : brassBorder), 0.88f);

    const float hpPct = clampf(static_cast<float>(sim.playerHp() / kMaxPlayerHp), 0.0f, 1.0f);
    const float hdPct = clampf(static_cast<float>(sim.hardDamage() / kMaxPlayerHp), 0.0f, 0.75f);
    const int barX = hpX + 16;
    const int barY = hpY + 34;
    const int barW = hpW - 32;
    const int barH = 22;

    std::ostringstream hpTxt;
    hpTxt << "HP " << static_cast<int>(std::round(sim.playerHp()))
          << "/" << static_cast<int>(std::round(sim.effectiveMaxHp()));
    fb.drawText(hpX + 16, hpY + 12, hpTxt.str(), 2, bone);
    if (sim.hardDamage() >= 1.0) {
        std::ostringstream hdTxt;
        hdTxt << "HARD DMG -" << static_cast<int>(std::round(sim.hardDamage()));
        fb.drawText(hpX + 174, hpY + 12, hdTxt.str(), 2, hexColor(0xb0b8c5));
    } else if (bloodHealFlash > 0.08f) {
        fb.drawText(hpX + 156, hpY + 12, "BLOOD IS FUEL!", 2, hexColor(0xff4a4a), clampf(bloodHealFlash * 1.4f, 0.0f, 1.0f));
    }

    fb.fillRect(barX, barY, barW, barH, hexColor(0x1b1214), 0.95f);
    fb.fillRect(barX, barY, static_cast<int>(barW * hpPct), barH,
                bloodHealFlash > 0.1f ? hexColor(0xff3e3e) : oxblood, 0.95f);
    if (hdPct > 0.005f) {
        const int hdW = static_cast<int>(barW * hdPct);
        fb.drawHatchedRect(barX + barW - hdW, barY, hdW, barH, hexColor(0x474c57), hexColor(0x282c34), 0.95f);
        fb.drawRectBorder(barX + barW - hdW, barY, hdW, barH, 1, hexColor(0x9aa4b4), 0.9f);
    }
    fb.drawRectBorder(barX, barY, barW, barH, 1, brassBorder, 0.75f);

    // Physical Evade I-Frames indicator (NO artificial dash!)
    fb.drawText(hpX + 16, hpY + 68, "6DOF EVADE", 2, evadingNow ? cyan : muted);
    const float evFill = clampf(static_cast<float>(sim.evadeIFramesRemaining() / kEvadeIFramesS), 0.0f, 1.0f);
    fb.fillRect(hpX + 150, hpY + 68, 210, 16, hexColor(0x132028), 0.95f);
    fb.fillRect(hpX + 150, hpY + 68, static_cast<int>(210 * std::max(evFill, evadeFlash * 0.85f)), 16, cyan, 0.95f);
    fb.drawRectBorder(hpX + 150, hpY + 68, 210, 16, 1, cyan, 0.65f);
    if (evadingNow) {
        fb.drawText(hpX + 188, hpY + 72, "I-FRAMES ACTIVE!", 1, {0.03f, 0.05f, 0.07f}, 1.0f, false);
    } else {
        fb.drawText(hpX + 164, hpY + 72, "STEP / CROUCH TO EVADE", 1, muted, 0.9f, false);
    }

    // 5. Bottom-Right: ACTIVE WEAPON FROM 24-WEAPON ROSTER + TRAIT + MAG/CYL + AMMO
    const int wpX = kWidth - 420;
    const int wpY = kHeight - 134;
    const int wpW = 400;
    const int wpH = 116;
    fb.fillRect(wpX, wpY, wpW, wpH, panelBg, 0.84f);
    fb.drawRectBorder(wpX, wpY, wpW, wpH, 2, brassBorder, 0.88f);

    const auto& spec = kRoster24[static_cast<size_t>(activeWepIdx)];
    {
        std::ostringstream wl;
        wl << "#" << std::setw(2) << std::setfill('0') << (activeWepIdx + 1) << "/24 "
           << toUpperAscii(spec.label);
        fb.drawText(wpX + 14, wpY + 10, wl.str(), 2, gold);
    }
    {
        std::ostringstream tl;
        tl << "TRAIT: " << toUpperAscii(spec.trait_name);
        fb.drawText(wpX + 14, wpY + 32, tl.str(), 1, cyan);
    }
    fb.drawText(wpX + 14, wpY + 46, modeCaption, 2, bone);

    // Colored Ammo Glyphs (P H C B A)
    const Ammo ammos[5] = {Ammo::Plain, Ammo::Heavy, Ammo::Cinder, Ammo::Bile, Ammo::Aether};
    const char* glyphs[5] = {"P", "H", "C", "B", "A"};
    const uint32_t aHex[5] = {0xc4c9d4, 0xd6c5a3, 0xff7b29, 0x7ce84b, 0xb680ff};
    for (int i = 0; i < 5; ++i) {
        const int gx = wpX + 14 + i * 36;
        const int gy = wpY + 74;
        const bool sel = (ammos[i] == activeAmmo);
        fb.fillRect(gx, gy, 28, 26, sel ? hexColor(aHex[i]) * 0.35f : hexColor(0x161820), 0.95f);
        fb.drawRectBorder(gx, gy, 28, 26, sel ? 2 : 1, hexColor(aHex[i]), sel ? 1.0f : 0.45f);
        fb.drawText(gx + 9, gy + 6, glyphs[i], 2, hexColor(aHex[i]));
    }

    // Class-specific cylinder/magazine/spin status on right half
    if (spec.weapon_class == WeaponClass::Pistol) {
        const auto& pst = sim.pistolState(activeWepIdx);
        std::ostringstream cs;
        cs << "CYL " << pst.loadedCount() << "/" << pst.capacity
           << (pst.cylinder_open ? " [OPEN]" : " [LOCK]");
        fb.drawText(wpX + 206, wpY + 70, cs.str(), 1, pst.cylinder_open ? gold : bone);
        fb.drawText(wpX + 206, wpY + 84, "COINS", 1, muted);
        for (int c = 0; c < 4; ++c) {
            const bool avail = c < visualCoinReserve;
            fb.fillRect(wpX + 252 + c * 32, wpY + 84, 24, 14,
                        avail ? gold : hexColor(0x2b2518), 0.95f);
            fb.drawRectBorder(wpX + 252 + c * 32, wpY + 84, 24, 14, 1, gold, 0.8f);
        }
    } else if (spec.weapon_class == WeaponClass::Polearm) {
        if (spinShieldOn) {
            fb.drawText(wpX + 206, wpY + 76, "MODE 3: SHIELD", 2, cyan);
        } else if (sim.polearmState().spin_charged) {
            fb.drawText(wpX + 206, wpY + 76, "SPIN CHARGED!", 2, gold);
        } else {
            fb.drawText(wpX + 206, wpY + 76, "2-HAND BRACED", 2, muted);
        }
    } else if (spec.weapon_class == WeaponClass::Rifle) {
        const auto& rst = sim.rifleState(activeWepIdx);
        const int tot = static_cast<int>(rst.magazine.size()) + (rst.chamber.has_value() ? 1 : 0);
        std::ostringstream rs;
        rs << "MAG " << tot << "/" << rst.capacity << " [" << rst.ammoGlyphs() << "]";
        fb.drawText(wpX + 206, wpY + 70, rs.str(), 1, bone);
        if (leverSnapGlow > 0.05f || rst.overcharge_mult > 1.01) {
            fb.drawText(wpX + 206, wpY + 86, "LEVER SNAP!", 2, hexColor(0xffb84d));
        } else {
            fb.drawText(wpX + 206, wpY + 86, rst.chamber.has_value() ? "CHAMBERED" : "CYCLE LEVER", 1, muted);
        }
    } else {
        std::ostringstream sws;
        sws << std::fixed << std::setprecision(0) << "PARRY WIN: " << (spec.parry_window_s * 1000.f) << "MS";
        fb.drawText(wpX + 206, wpY + 72, sws.str(), 1, gold);
        fb.drawText(wpX + 206, wpY + 88, "6DOF CUT / PARRY", 1, muted);
    }

    // 6. Center Crosshair + Hitmarker + Center Event Banner
    const int cx = kWidth / 2, cy = kHeight / 2;
    fb.fillRect(cx - 10, cy - 1, 7, 2, bone, 0.85f);
    fb.fillRect(cx + 4, cy - 1, 7, 2, bone, 0.85f);
    fb.fillRect(cx - 1, cy - 10, 2, 7, bone, 0.85f);
    fb.fillRect(cx - 1, cy + 4, 2, 7, bone, 0.85f);
    if (hitmarkerFlash > 0.05f) {
        for (int d = 6; d <= 14; ++d) {
            fb.blendPixel(cx - d, cy - d, gold, hitmarkerFlash, true);
            fb.blendPixel(cx + d, cy - d, gold, hitmarkerFlash, true);
            fb.blendPixel(cx - d, cy + d, gold, hitmarkerFlash, true);
            fb.blendPixel(cx + d, cy + d, gold, hitmarkerFlash, true);
        }
    }

    if (centerBannerAlpha > 0.05f && !centerBanner.empty()) {
        // Fit cleanly between Radar (x=260) and Style panel (x=936), centered at x=598
        const int maxBannerW = 640;
        const int bScale = (fb.textWidth(centerBanner, 3) + 28 <= maxBannerW) ? 3 : 2;
        const int bw = fb.textWidth(centerBanner, bScale) + 28;
        const int bh = (bScale == 3) ? 40 : 30;
        const int bcx = 598;
        fb.fillRect(bcx - bw / 2, 92, bw, bh, panelBg, 0.82f * centerBannerAlpha);
        fb.drawRectBorder(bcx - bw / 2, 92, bw, bh, 2, centerBannerCol, 0.94f * centerBannerAlpha);
        fb.drawTextCentered(bcx, 92 + (bh - 7 * bScale) / 2, centerBanner, bScale, centerBannerCol, centerBannerAlpha);
    }
}

// ---------------------------------------------------------------------------
// First-Person Viewmodel (Real CC0 MD3 Weapon from kRoster24 + Oxblood/Brass Hands)
// ---------------------------------------------------------------------------
void drawViewmodel(Framebuffer& fb,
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

int main() {
    // 1. Load real PSX MD3 enemies
    Md3Model mdlHusk, mdlWarden, mdlButcher;
    const std::string enemyBase = "prototypes/cc0_enemy_roster_psx";
    if (!loadMD3(enemyBase + "/models/ward_husk.md3", enemyBase, "skins/ward_husk_ccb3a6d39d14.tga", true, mdlHusk) ||
        !loadMD3(enemyBase + "/models/scythe_warden.md3", enemyBase, "skins/scythe_warden_9c7208163403.tga", true, mdlWarden) ||
        !loadMD3(enemyBase + "/models/theatre_butcher.md3", enemyBase, "skins/theatre_butcher_a8e4372f2773.tga", true, mdlButcher)) {
        std::cerr << "ERROR: failed to load PSX MD3 enemy models\n";
        return 1;
    }

    // 2. Load 10 distinct real CC0 Infirmary Relic MD3 weapons from kRoster24
    const std::string wepBase = "prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
    const std::array<int, 10> demoWeaponIndices = {5, 3, 4, 14, 15, 12, 8, 10, 21, 19};
    std::map<int, Md3Model> wepModels;
    for (int wi : demoWeaponIndices) {
        const auto& spec = kRoster24[static_cast<size_t>(wi)];
        const std::string fallbackSkin = (spec.weapon_class == WeaponClass::Sword)
                                         ? "skins/d219648097568bdc20d7.tga"
                                         : "skins/439ffc5338cfa9fcf8a1.tga";
        Md3Model m;
        if (!loadMD3(wepBase + "/" + std::string(spec.model_path), wepBase, fallbackSkin, false, m)) {
            std::cerr << "ERROR: failed to load CC0 MD3 weapon: " << spec.model_path << "\n";
            return 1;
        }
        wepModels[wi] = std::move(m);
    }

    // 3. Initialize REAL BloodAndBrassV2Sim with real PlayspaceLocomotion (clearWalkingRoom)
    BloodAndBrassV2Sim sim;
    if (!sim.configurePlayspace(makeDemoRoom(), makeDemoStage(), iron::Vec3{0.0f, 1.66f, 0.35f})) {
        std::cerr << "ERROR: failed to configure clearWalkingRoom playspace\n";
        return 1;
    }
    sim.setNeutralAnchor({0.0f, 1.66f, 0.35f}, 0.0f);

    // Enemies positioned around the 2.4m Blood-is-Fuel ring
    Enemy eHusk;
    eHusk.archetype = "ward_husk";
    eHusk.pos = {-1.55, 0.0, -2.05};
    eHusk.hp = eHusk.max_hp = 680.0;
    eHusk.guard = eHusk.max_guard = 100.0;
    const int idHusk = sim.addEnemy(eHusk);

    Enemy eWarden;
    eWarden.archetype = "scythe_warden";
    eWarden.pos = {0.0, 0.0, -2.35};
    eWarden.hp = eWarden.max_hp = 920.0;
    eWarden.guard = eWarden.max_guard = 100.0;
    const int idWarden = sim.addEnemy(eWarden);

    Enemy eButcher;
    eButcher.archetype = "theatre_butcher";
    eButcher.pos = {1.55, 0.0, -2.05};
    eButcher.hp = eButcher.max_hp = 780.0;
    eButcher.guard = eButcher.max_guard = 100.0;
    const int idButcher = sim.addEnemy(eButcher);

    std::vector<EnemyVisual> enemyVis = {
        {idHusk,    "ward_husk",       &mdlHusk,    1.78f, 0.0f, 0.0f},
        {idWarden,  "scythe_warden",   &mdlWarden,  2.22f, 0.0f, 0.4f},
        {idButcher, "theatre_butcher", &mdlButcher, 1.95f, 0.0f, 0.8f}
    };

    // Preload Dolmen Oracle (21, 4-rd) and Chimes of Ice (19, 5-rd)
    sim.loadRifleSidePort(21, Ammo::Plain);
    sim.loadRifleSidePort(21, Ammo::Cinder);
    sim.loadRifleSidePort(21, Ammo::Heavy);
    sim.loadRifleSidePort(21, Ammo::Aether);

    sim.loadRifleSidePort(19, Ammo::Cinder);
    sim.loadRifleSidePort(19, Ammo::Heavy);
    sim.loadRifleSidePort(19, Ammo::Aether);
    sim.loadRifleSidePort(19, Ammo::Plain);

    // Start with Vestry Shard (index 5, QuickParryDagger)
    int activeWepIdx = 5;
    sim.equipWeapon(hands::Side::Right, activeWepIdx);
    sim.equipWeapon(hands::Side::Left, 12); // Baroness Glass offhand for boost
    std::array<int, 4> trackedFreshIdx = {5, 15, 8, 21};

    auto pushTrackedWeapon = [&](int wi) {
        for (int i = 0; i < 4; ++i) {
            if (trackedFreshIdx[static_cast<size_t>(i)] == wi) return;
        }
        trackedFreshIdx[3] = trackedFreshIdx[2];
        trackedFreshIdx[2] = trackedFreshIdx[1];
        trackedFreshIdx[1] = trackedFreshIdx[0];
        trackedFreshIdx[0] = wi;
    };

    // 4. Choreography & VFX State
    Framebuffer fb;
    std::vector<BeamVfx> beams;
    std::vector<ParticleVfx> particles;
    std::vector<VisualCoin> vCoins;
    std::vector<VisualBolt> vBolts;
    std::deque<Vec2f> headTrail;

    Ammo activeAmmo = Ammo::Plain;
    std::string actCaption = "ACT I: REAL PLAYSPACE EVADE & SWORD PARRY";
    std::string modeCaption = "6DOF PARRY / PHYSICAL SIDESTEP";
    std::string centerBanner;
    Color3 centerBannerCol = hexColor(0xffd84a);
    float centerBannerTimer = 0.0f;

    float swingPhase = 0.0f;
    float recoilPhase = 0.0f;
    float coinTossPhase = 0.0f;
    float cylFlickPhase = 0.0f;
    float leverPhase = 0.0f;
    float leverSnapGlow = 0.0f;
    float bloodHealFlash = 0.0f;
    float evadeFlash = 0.0f;
    float hitmarkerFlash = 0.0f;
    float parryScreenFlash = 0.0f;
    bool spinShieldOn = false;
    int visualCoinReserve = 4;

    auto setBanner = [&](const std::string& txt, Color3 col, float dur = 1.25f) {
        centerBanner = txt;
        centerBannerCol = col;
        centerBannerTimer = dur;
    };

    auto spawnBurst = [&](Vec3f origin, int count, Color3 col, float speed, bool toPlayer) {
        for (int i = 0; i < count; ++i) {
            const float a = (i * 2.39996f) + static_cast<float>(sim.realTime() * 13.0);
            const float elev = ((i % 7) - 3) * 0.28f;
            ParticleVfx p;
            p.pos = origin;
            p.vel = Vec3f{std::cos(a), 0.55f + elev, std::sin(a)} * (speed * (0.6f + (i % 5) * 0.18f));
            p.col = col;
            p.radius = toPlayer ? 0.065f : 0.055f;
            p.maxLife = toPlayer ? 0.52f : 0.45f;
            p.life = p.maxLife;
            p.toPlayer = toPlayer;
            particles.push_back(p);
        }
    };

    auto enemyWorldPos = [&](int eid) -> Vec3f {
        const Enemy* e = sim.findEnemyById(eid);
        if (!e) return {0.0f, 1.3f, -2.35f};
        return {static_cast<float>(e->pos.x), 1.35f, static_cast<float>(e->pos.z)};
    };

    Vec3f camPos{0.0f, 1.66f, 0.35f};
    Vec3f lookTarget{-0.6f, 1.35f, -2.25f};

    std::array<bool, 48> fired{};
    auto onceAt = [&](int idx, double t, double triggerS) -> bool {
        if (!fired[static_cast<size_t>(idx)] && t >= triggerS) {
            fired[static_cast<size_t>(idx)] = true;
            return true;
        }
        return false;
    };

    // Initial tracking sample at neutral center
    sim.stepTracking(0.02f, makePose(0.0f, 1.66f, 0.35f),
                     makePose(-0.25f, 1.30f, 0.0f), 0.f, 1.f,
                     makePose(0.25f, 1.30f, 0.0f), 0.f, 1.f);

    for (int frame = 0; frame < kTotalFrames; ++frame) {
        const double t = frame / static_cast<double>(kFps);
        constexpr double dt = 1.0 / kFps;

        // -------------------------------------------------------------------
        // Physical Room-Scale Head Trajectory inside clearWalkingRoom (ZERO dash!)
        // -------------------------------------------------------------------
        iron::Vec3 desiredHead{0.0f, 1.66f, 0.35f};
        Vec3f desiredLook{0.0f, 1.35f, -2.30f};

        if (t < 3.6) {
            // Act I: Physical lateral sidestep left -> forward lunge to close range
            if (t < 1.1) {
                const float u = static_cast<float>(t / 1.1);
                desiredHead = {-0.48f * u, 1.66f, 0.30f - 0.35f * u};
                desiredLook = {-1.40f, 1.30f, -2.05f};
            } else if (t < 2.6) {
                desiredHead = {-0.52f, 1.64f, -0.18f};
                desiredLook = {-1.45f, 1.30f, -2.05f};
            } else {
                const float u = static_cast<float>((t - 2.6) / 1.0);
                desiredHead = {-0.52f + 0.52f * u, 1.65f, -0.18f - 0.15f * u};
                desiredLook = {-0.20f, 1.38f, -2.35f};
            }
        } else if (t < 6.4) {
            // Act II: Physical Crouch (y = 1.02m) +EVADE -> stand & Projectile Boost
            if (t < 4.9) {
                const float u = clampf(static_cast<float>((t - 3.6) / 0.55), 0.0f, 1.0f);
                desiredHead = {0.10f, 1.65f - 0.63f * u, -0.25f};
                desiredLook = {0.0f, 1.35f, -2.35f};
            } else {
                const float u = clampf(static_cast<float>((t - 4.9) / 0.55), 0.0f, 1.0f);
                desiredHead = {0.10f + 0.25f * u, 1.02f + 0.64f * u, -0.25f + 0.35f * u};
                desiredLook = {0.05f, 1.42f, -2.35f};
            }
        } else if (t < 10.0) {
            // Act III: Pistol Cylinder Flick + 3-Coin Ricoshot + Bile Detonation
            const float u = static_cast<float>((t - 6.4) / 3.6);
            desiredHead = {0.35f + 0.35f * std::sin(u * kPi), 1.66f, 0.25f - 0.20f * u};
            desiredLook = (t < 8.7) ? Vec3f{0.05f, 1.50f, -2.30f} : Vec3f{1.45f, 1.32f, -2.05f};
        } else if (t < 13.6) {
            // Act IV: Polearm 3-Mode Separation (Pinwheel Shield -> Guard Shatter -> Lunge Fluid Shockwave)
            const float u = static_cast<float>((t - 10.0) / 3.6);
            desiredHead = {0.20f - 0.35f * u, 1.64f, 0.15f - 0.72f * u};
            desiredLook = {0.0f, 1.38f, -2.35f};
        } else if (t < 16.8) {
            // Act V: Lever Rifle (Dolmen Oracle) Lever Snap + Railcoin
            const float u = static_cast<float>((t - 13.6) / 3.2);
            desiredHead = {-0.25f + 0.45f * u, 1.66f, 0.35f - 0.25f * u};
            desiredLook = {0.10f, 1.40f, -2.35f};
        } else {
            // Act VI: Finale — Forward Lunge into <= 2.4m Blood-is-Fuel & ULTRAKILL!
            const float u = static_cast<float>((t - 16.8) / 3.2);
            desiredHead = {0.20f - 0.25f * u, 1.62f, 0.10f - 0.78f * u};
            desiredLook = {0.0f, 1.38f, -2.30f};
        }

        // Feed real physical head tracking into BloodAndBrassV2Sim every frame
        const bool inHitstop = sim.hitstopRemaining() > 0.001;
        if (!inHitstop) {
            sim.stepTracking(static_cast<float>(dt),
                             makePose(desiredHead.x, desiredHead.y, desiredHead.z),
                             makePose(desiredHead.x - 0.24f, desiredHead.y - 0.34f, desiredHead.z - 0.36f), 0.f, 1.f,
                             makePose(desiredHead.x + 0.24f, desiredHead.y - 0.34f, desiredHead.z - 0.36f), 0.f, 1.f);
        }

        const iron::Vec3 actualHead = sim.locomotion().headWorldPos();
        if (frame % 2 == 0) {
            headTrail.push_back({sim.locomotion().head_stage_pos.x, sim.locomotion().head_stage_pos.z});
            if (headTrail.size() > 36) headTrail.pop_front();
        }

        // -------------------------------------------------------------------
        // Scripted Gameplay Events driving REAL BloodAndBrassV2Sim
        // -------------------------------------------------------------------

        // --- ACT I: REAL PLAYSPACE SIDESTEP +EVADE & SWORD +PARRY (0.0s - 3.6s) ---
        if (!fired[0] && t >= 0.30 && sim.locomotion().dodge_lean_active && sim.evadeIFramesRemaining() > 0.05) {
            fired[0] = true;
            // Incoming enemy attack during live physical sidestep i-frames -> +EVADE!
            sim.applyIncomingEnemyAttack(28.0);
            evadeFlash = 1.0f;
            setBanner("PHYSICAL SIDESTEP +EVADE!", hexColor(0x5ef2d6), 1.05f);
        }
        if (onceAt(1, t, 1.30)) {
            // Player takes a heavy hit when evade cooldown is active -> Hard Damage grey cap locks!
            sim.tick(0.50);
            sim.applyIncomingEnemyAttack(42.0);
            setBanner("HARD DAMAGE LOCKED!", hexColor(0xb0b8c5), 0.65f);
        }
        if (onceAt(2, t, 1.70)) {
            if (auto* e = sim.findEnemyById(idHusk)) {
                e->melee_tell_active = true;
                e->melee_tell_remaining_s = 0.14;
            }
            setBanner("PARRY WINDOW (145MS)!", hexColor(0xffd84a), 0.45f);
        }
        if (onceAt(3, t, 1.95)) {
            // 6DoF Sword Cut +PARRY with Vestry Shard (#06/24, QuickParryDagger) -> Full HP + Hitstop!
            perform6DoFCut(sim, hands::Side::Right, actualHead,
                           {actualHead.x - 0.25f, actualHead.y - 0.30f, actualHead.z - 0.45f},
                           {0.55f, 0.0f, 0.0f});
            auto res = sim.resolveSwordCut(hands::Side::Right, idHusk);
            swingPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            parryScreenFlash = 1.0f;
            bloodHealFlash = 1.0f;
            enemyVis[0].hitFlash = 1.0f;
            spawnBurst(enemyWorldPos(idHusk), 26, hexColor(0xffd84a), 4.2f, false);
            spawnBurst(enemyWorldPos(idHusk), 18, hexColor(0xe62e2e), 3.4f, true);
            beams.push_back({{actualHead.x + 0.15f, actualHead.y - 0.15f, actualHead.z - 0.45f},
                             enemyWorldPos(idHusk), hexColor(0xffd84a), hexColor(0xffffff), 16.0f, 0.45f, 0.45f});
            setBanner("+PARRY! FULL HEAL + HITSTOP", hexColor(0xffd84a), 1.25f);
            (void)res;
        }

        // --- ACT II: PHYSICAL CROUCH +EVADE & +PROJECTILE BOOST (3.6s - 6.4s) ---
        if (onceAt(4, t, 3.65)) {
            // Swap to Sainted Sabre (#04/24, BelliedCut) — same class, still 1.5X FRESH!
            activeWepIdx = 3;
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            pushTrackedWeapon(activeWepIdx);
            actCaption = "ACT II: PHYSICAL CROUCH & PROJECTILE BOOST";
            modeCaption = "BELLIED CUT / PISTOL BOOST";
            sim.setNeutralAnchor(actualHead, 0.0f);
        }
        if (!fired[5] && t >= 3.70 && sim.locomotion().crouched && sim.evadeIFramesRemaining() > 0.05) {
            fired[5] = true;
            // Incoming attack negated by live physical crouch (y <= 1.15m) i-frames -> +EVADE!
            sim.applyIncomingEnemyAttack(26.0);
            evadeFlash = 1.0f;
            setBanner("PHYSICAL CROUCH +EVADE!", hexColor(0xb680ff), 0.90f);
        }
        if (onceAt(6, t, 5.10)) {
            // Fire off-hand Baroness Glass (#13/24) boostable round, immediately cut with Sainted Sabre (#04/24)!
            sim.equipWeapon(hands::Side::Left, 12);
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(actualHead.x - 0.10f, actualHead.y - 0.30f, actualHead.z - 0.30f), 1.f, 1.f,
                             makePose(actualHead.x + 0.20f, actualHead.y - 0.30f, actualHead.z - 0.40f), 0.f, 1.f);
            sim.firePistol(hands::Side::Left, true, Vec3d{0.0, 0.0, -1.0});
            perform6DoFCut(sim, hands::Side::Right, actualHead,
                           {actualHead.x - 0.30f, actualHead.y - 0.30f, actualHead.z - 0.85f},
                           {0.50f, 0.0f, 0.0f});
            auto boost = sim.resolveSwordCut(hands::Side::Right);
            swingPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            parryScreenFlash = 0.80f;
            bloodHealFlash = 0.85f;
            enemyVis[1].hitFlash = 1.0f;
            beams.push_back({{actualHead.x + 0.12f, actualHead.y - 0.12f, actualHead.z - 0.55f},
                             enemyWorldPos(idWarden), hexColor(0xff7b29), hexColor(0xfff1a8), 18.0f, 0.50f, 0.50f});
            spawnBurst(enemyWorldPos(idWarden), 28, hexColor(0xff8c2b), 4.8f, false);
            spawnBurst(enemyWorldPos(idWarden), 16, hexColor(0xe02828), 3.2f, true);
            setBanner("+PROJECTILE BOOST 2.2X! (FRESH 1.5X)", hexColor(0xff9436), 1.25f);
            (void)boost;
        }

        // --- ACT III: PISTOL CYLINDER FLICK, VOTIVE COINS +RICOSHOT & BILE (6.4s - 10.0s) ---
        if (onceAt(7, t, 6.45)) {
            // Swap to Breathmark Pistol (#15/24, QuadMagnum, 4-rd) and perform round-preserving cylinder flick!
            activeWepIdx = 14;
            activeAmmo = Ammo::Bile;
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            pushTrackedWeapon(activeWepIdx);
            actCaption = "ACT III: CYLINDER FLICK & VOTIVE RICOSHOT";
            modeCaption = "4-RD QUAD MAGNUM / CYLINDER FLICK";

            // Sideways 6DoF wrist flick opens cylinder while preserving all 4 rounds!
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(actualHead.x - 0.25f, actualHead.y - 0.34f, actualHead.z - 0.35f), 0.f, 0.f,
                             makePose(actualHead.x + 0.20f, actualHead.y - 0.34f, actualHead.z - 0.35f), 0.f, 1.f);
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(actualHead.x - 0.25f, actualHead.y - 0.34f, actualHead.z - 0.35f), 0.f, 0.f,
                             makePose(actualHead.x + 0.24f, actualHead.y - 0.34f, actualHead.z - 0.35f), 0.f, 1.f);
            sim.tryPistolCylinderFlick(hands::Side::Right);
            cylFlickPhase = 1.0f;
            setBanner("CYLINDER FLICK! 4/4 ROUNDS PRESERVED", hexColor(0xffd84a), 0.90f);
        }
        if (onceAt(8, t, 7.15)) {
            // Load Bile + Cinder, flick closed, swap to Azimuth Palm (#16/24, CompassSight, 5-rd) for 3-Coin Ricoshot!
            sim.emptyPistolCylinder(14);
            sim.loadPistolRound(14, Ammo::Bile);
            sim.loadPistolRound(14, Ammo::Cinder);
            sim.loadPistolRound(14, Ammo::Heavy);
            sim.loadPistolRound(14, Ammo::Aether);
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(actualHead.x - 0.25f, actualHead.y - 0.34f, actualHead.z - 0.35f), 0.f, 0.f,
                             makePose(actualHead.x + 0.20f, actualHead.y - 0.34f, actualHead.z - 0.35f), 0.f, 1.f);
            sim.tryPistolCylinderFlick(hands::Side::Right);

            activeWepIdx = 15; // Azimuth Palm (5-rd CompassSight)
            activeAmmo = Ammo::Plain;
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            pushTrackedWeapon(activeWepIdx);
            modeCaption = "5-RD COMPASS / 3 VOTIVE COINS";
        }
        if (onceAt(9, t, 7.45)) {
            // Off-hand upward 6DoF flick tosses Coin 1
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(-0.45f, 1.45f, -0.95f), 0.f, 0.f,
                             makePose(actualHead.x + 0.18f, actualHead.y - 0.22f, actualHead.z - 0.32f), 0.f, 1.f);
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(-0.45f, 1.50f, -1.00f), 0.f, 0.f,
                             makePose(actualHead.x + 0.18f, actualHead.y - 0.22f, actualHead.z - 0.32f), 0.f, 1.f);
            sim.tryTossVotiveCoinFromHand(hands::Side::Left);
            vCoins.push_back({{-0.45f, 1.56f, -1.10f}, {0.0f, 0.30f, -0.10f}, 0.0f, true});
            coinTossPhase = 1.0f;
            visualCoinReserve = 3;
        }
        if (onceAt(10, t, 7.75)) {
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(0.05f, 1.65f, -1.25f), 0.f, 0.f,
                             makePose(actualHead.x + 0.18f, actualHead.y - 0.22f, actualHead.z - 0.32f), 0.f, 1.f);
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(0.05f, 1.70f, -1.30f), 0.f, 0.f,
                             makePose(actualHead.x + 0.18f, actualHead.y - 0.22f, actualHead.z - 0.32f), 0.f, 1.f);
            sim.tryTossVotiveCoinFromHand(hands::Side::Left);
            vCoins.push_back({{0.05f, 1.76f, -1.35f}, {0.0f, 0.30f, -0.10f}, 1.2f, true});
            coinTossPhase = 1.0f;
            visualCoinReserve = 2;
        }
        if (onceAt(11, t, 8.05)) {
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(0.55f, 1.52f, -1.45f), 0.f, 0.f,
                             makePose(actualHead.x + 0.18f, actualHead.y - 0.22f, actualHead.z - 0.32f), 0.f, 1.f);
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(0.55f, 1.58f, -1.50f), 0.f, 0.f,
                             makePose(actualHead.x + 0.18f, actualHead.y - 0.22f, actualHead.z - 0.32f), 0.f, 1.f);
            sim.tryTossVotiveCoinFromHand(hands::Side::Left);
            vCoins.push_back({{0.55f, 1.64f, -1.55f}, {0.0f, 0.30f, -0.10f}, 2.4f, true});
            coinTossPhase = 1.0f;
            visualCoinReserve = 1;
            setBanner("3 VOTIVE COINS AIRBORNE!", hexColor(0xffd84a), 0.45f);
        }
        if (onceAt(12, t, 8.35)) {
            // Fire Azimuth Palm (#16/24) through Coin 1 -> +RICOSHOT X3 chain!
            const Vec3d muzzle = fromIron(sim.rig().right().pose.p + sim.rig().right().forwardAxis() * kRoster24[15].length_m);
            Vec3d aimDir{0.0, 0.0, -1.0};
            for (const auto& c : sim.coins()) {
                if (c.active) { aimDir = c.pos - muzzle; break; }
            }
            auto rico = sim.firePistol(hands::Side::Right, false, aimDir);
            recoilPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            parryScreenFlash = 0.65f;
            enemyVis[1].hitFlash = 1.0f;

            Vec3f pPrev{actualHead.x + 0.18f, actualHead.y - 0.16f, actualHead.z - 0.36f};
            for (auto& vc : vCoins) {
                if (!vc.active) continue;
                beams.push_back({pPrev, vc.pos, hexColor(0xffd24d), hexColor(0xffffff), 12.0f, 0.60f, 0.60f});
                spawnBurst(vc.pos, 10, hexColor(0xffe066), 3.0f, false);
                pPrev = vc.pos;
                vc.active = false;
            }
            beams.push_back({pPrev, enemyWorldPos(idWarden) + Vec3f{0.0f, 0.30f, 0.0f}, hexColor(0xffc933), hexColor(0xffffff), 16.0f, 0.65f, 0.65f});
            spawnBurst(enemyWorldPos(idWarden), 24, hexColor(0xffd84a), 4.2f, false);
            setBanner("+RICOSHOT X3! WEAKPOINT CHAIN", hexColor(0xffd84a), 1.15f);
            (void)rico;
        }
        if (onceAt(13, t, 9.15)) {
            // Swap back to Breathmark Pistol (#15/24) and fire Bile + Cinder -> +BILE DETONATION!
            activeWepIdx = 14;
            activeAmmo = Ammo::Cinder;
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            pushTrackedWeapon(activeWepIdx);
            modeCaption = "BILE + CINDER -> DETONATION";
            const Vec3f target = enemyWorldPos(idButcher);
            const Vec3d muzzle{actualHead.x + 0.18, actualHead.y - 0.16, actualHead.z - 0.35};
            const Vec3d dir = Vec3d{target.x, target.y, target.z} - muzzle;
            sim.firePistol(hands::Side::Right, false, dir);
            sim.firePistol(hands::Side::Right, false, dir);
            recoilPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            enemyVis[2].hitFlash = 1.0f;
            beams.push_back({{actualHead.x + 0.18f, actualHead.y - 0.16f, actualHead.z - 0.35f},
                             target, hexColor(0x7ce84b), hexColor(0xfff0b3), 12.0f, 0.48f, 0.48f});
            spawnBurst(target, 24, hexColor(0x7ce84b), 5.0f, false);
            spawnBurst(target, 18, hexColor(0xff7b29), 4.5f, false);
            setBanner("+BILE DETONATION!", hexColor(0x7ce84b), 0.90f);
        }

        // --- ACT IV: POLEARM STRICT 3-MODE SEPARATION (10.0s - 13.6s) ---
        if (onceAt(14, t, 10.05)) {
            // Equip Mourning Oar (#09/24, TwinBladeSpin) and spin up Mode 3 Front Pinwheel Shield!
            activeWepIdx = 8;
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            pushTrackedWeapon(activeWepIdx);
            actCaption = "ACT IV: POLEARM 3-MODE SEPARATION";
            modeCaption = "MODE 3: PINWHEEL SHIELD (0 DMG)";
            spinShieldOn = true;

            const hands::Pose head = makePose(actualHead.x, actualHead.y, actualHead.z);
            const iron::Vec3 pivot{actualHead.x, actualHead.y - 0.30f, actualHead.z - 0.48f};
            for (int i = 0; i < 20; ++i) {
                const float a = static_cast<float>(i) * 0.24f;
                const iron::Vec3 d{std::cos(a), std::sin(a), 0.f};
                sim.stepTracking(0.02f, head,
                                 makePose(pivot.x + d.x * 0.24f, pivot.y + d.y * 0.24f, pivot.z), 0.f, 1.f,
                                 makePose(pivot.x - d.x * 0.24f, pivot.y - d.y * 0.24f, pivot.z), 0.f, 1.f);
                sim.stepPolearmSpin(0.02f);
            }
            vBolts.push_back({enemyWorldPos(idWarden) + Vec3f{0.0f, 0.16f, 0.30f}, {0.0f, -0.10f, 4.4f}, hexColor(0xff2a7a), 1.0f, true});
            setBanner("MODE 3: PINWHEEL SHIELD ENGAGED", hexColor(0x5ef2d6), 0.75f);
        }
        if (onceAt(15, t, 10.55)) {
            // Deflect bolt in real sim (+SPIN DEFLECT, 0 HP / 0 Guard dmg, charges spin shockwave!)
            const hands::Pose head = makePose(actualHead.x, actualHead.y, actualHead.z);
            const iron::Vec3 pivot{actualHead.x, actualHead.y - 0.30f, actualHead.z - 0.48f};
            sim.spawnEnemyBolt(idWarden, Vec3d{pivot.x, pivot.y, pivot.z - 0.12}, Vec3d{0.0, 0.0, 12.0}, true);
            sim.tick(0.02);
            const iron::Vec3 d{std::cos(4.8f), std::sin(4.8f), 0.f};
            sim.stepTracking(0.02f, head,
                             makePose(pivot.x + d.x * 0.24f, pivot.y + d.y * 0.24f, pivot.z), 0.f, 1.f,
                             makePose(pivot.x - d.x * 0.24f, pivot.y - d.y * 0.24f, pivot.z), 0.f, 1.f);
            auto spinRes = sim.stepPolearmSpin(0.02f);

            for (auto& b : vBolts) b.active = false;
            parryScreenFlash = 0.65f;
            hitmarkerFlash = 1.0f;
            const Vec3f shieldPt{actualHead.x, actualHead.y - 0.08f, actualHead.z - 0.80f};
            spawnBurst(shieldPt, 24, hexColor(0x5ef2d6), 4.4f, false);
            beams.push_back({shieldPt, enemyWorldPos(idWarden), hexColor(0x5ef2d6), hexColor(0xffffff), 10.0f, 0.42f, 0.42f});
            setBanner("+SPIN DEFLECT! 0 DMG -> CHARGED", hexColor(0x5ef2d6), 1.05f);
            (void)spinRes;
        }
        if (onceAt(16, t, 11.45)) {
            // Swap to Proscenium Shear-Halberd (#11/24, ShearCleaver) for Mode 2 Guard-Only Sweep (0 HP dmg)!
            spinShieldOn = false;
            activeWepIdx = 10;
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            pushTrackedWeapon(activeWepIdx);
            modeCaption = "MODE 2: GUARD SWEEP (0 HP DMG)";

            // Take a grazing hit first so Mode 1 Blood-is-Fuel heal shines!
            sim.tick(0.50);
            sim.applyIncomingEnemyAttack(26.0);

            const hands::Pose head = makePose(actualHead.x, actualHead.y, actualHead.z);
            for (int i = 0; i < 40; ++i) {
                const float a = static_cast<float>(i) * 0.22f;
                const iron::Vec3 c{actualHead.x, actualHead.y + 0.12f, actualHead.z - 0.10f};
                const iron::Vec3 d{std::cos(a), 0.f, std::sin(a)};
                sim.stepTracking(0.02f, head,
                                 makePose(c.x + d.x * 0.22f, c.y, c.z + d.z * 0.22f), 0.f, 1.f,
                                 makePose(c.x - d.x * 0.22f, c.y, c.z - d.z * 0.22f), 0.f, 1.f);
                auto sw = sim.stepPolearmSpin(0.02f);
                if (sw.guard_shattered) break;
            }
            swingPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            enemyVis[1].hitFlash = 1.0f;
            beams.push_back({{-1.35f, 1.35f, -2.15f}, {1.35f, 1.25f, -2.15f}, hexColor(0xff9838), hexColor(0xfff1c2), 15.0f, 0.50f, 0.50f});
            spawnBurst(enemyWorldPos(idWarden), 24, hexColor(0xff9838), 4.2f, false);
            setBanner("+GUARD SHATTER! (0 HP DMG -> 2X STAGGER)", hexColor(0xff9838), 1.15f);
        }
        if (onceAt(17, t, 12.60)) {
            // Mode 1: Long Fluid Stroke consuming spin charge -> +SPIN SHOCKWAVE + Blood-is-Fuel heal!
            activeWepIdx = 8; // Back to Mourning Oar for TwinBladeSpin shockwave
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            modeCaption = "MODE 1: FLUID CUT + SHOCKWAVE";
            // Reset spin state cleanly by briefly unbracing
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(actualHead.x - 0.30f, actualHead.y - 0.34f, actualHead.z - 0.35f), 0.f, 0.f,
                             makePose(actualHead.x + 0.20f, actualHead.y - 0.34f, actualHead.z - 0.35f), 0.f, 1.f);
            sim.stepPolearmSpin(0.02f);

            perform6DoFCut(sim, hands::Side::Right, actualHead,
                           {actualHead.x - 0.20f, actualHead.y - 0.30f, actualHead.z - 0.35f},
                           {0.58f, 0.0f, 0.0f}, 10, 0.016f, true,
                           {actualHead.x - 0.20f, actualHead.y - 0.30f, actualHead.z - 0.65f});
            auto cutRes = sim.resolvePolearmFluidCut(idWarden);
            swingPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            bloodHealFlash = 1.0f;
            parryScreenFlash = 0.60f;
            enemyVis[1].hitFlash = 1.0f;
            beams.push_back({{-1.10f, 1.85f, -2.15f}, {1.10f, 0.85f, -2.15f}, hexColor(0x5ef2d6), hexColor(0xffd84a), 16.0f, 0.50f, 0.50f});
            spawnBurst(enemyWorldPos(idWarden), 24, hexColor(0x5ef2d6), 4.6f, false);
            spawnBurst(enemyWorldPos(idWarden), 20, hexColor(0xe62929), 3.6f, true);
            setBanner("+SPIN SHOCKWAVE! +BLOOD FUEL HEAL", hexColor(0x5ef2d6), 1.05f);
            (void)cutRes;
        }

        // --- ACT V: LEVER RIFLE +LEVER SNAP & +RAILCOIN (13.6s - 16.8s) ---
        if (onceAt(18, t, 13.65)) {
            // Equip Dolmen Oracle (#22/24, OraclePierce, 4-rd)
            activeWepIdx = 21;
            activeAmmo = Ammo::Plain;
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            pushTrackedWeapon(activeWepIdx);
            actCaption = "ACT V: LEVER RIFLE SNAP & RAILCOIN";
            modeCaption = "DOLMEN ORACLE / 6DOF LEVER CYCLE";

            // Grazing hit so Hard Damage grey cap is visible before ULTRAKILL clears it!
            sim.tick(0.50);
            sim.applyIncomingEnemyAttack(42.0);
            perform6DoFRifleLeverCycle(sim, actualHead);
            leverPhase = 1.0f;
            setBanner("SWAP -> DOLMEN ORACLE (FRESH 1.5X)", hexColor(0x4fe8cc), 0.70f);
        }
        if (onceAt(19, t, 14.15)) {
            // Fire piercing Choir Lance
            const Vec3f target = enemyWorldPos(idWarden);
            const Vec3d muzzle{actualHead.x + 0.10, actualHead.y - 0.14, actualHead.z - 0.40};
            sim.fireRifle(Vec3d{target.x, target.y, target.z} - muzzle);
            recoilPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            enemyVis[1].hitFlash = 1.0f;
            beams.push_back({{actualHead.x + 0.10f, actualHead.y - 0.14f, actualHead.z - 0.40f},
                             target + Vec3f{0.0f, 0.10f, -2.0f}, hexColor(0x7be8ff), hexColor(0xffffff), 12.0f, 0.42f, 0.42f});
            spawnBurst(target, 18, hexColor(0x7be8ff), 4.0f, false);
        }
        if (onceAt(20, t, 14.55)) {
            // Immediate trigger-held lever cycle -> +LEVER SNAP (+15% Cinder overcharge!)
            activeAmmo = Ammo::Cinder;
            modeCaption = "+LEVER SNAP (+15% CINDER)";
            auto snap = perform6DoFRifleLeverCycle(sim, actualHead);
            leverPhase = 1.0f;
            leverSnapGlow = 1.0f;
            setBanner("+LEVER SNAP! +15% CINDER OVERCHARGE", hexColor(0xffb84d), 0.80f);
            (void)snap;
        }
        if (onceAt(21, t, 15.05)) {
            // Off-hand Votive Coin toss directly in front of Scythe Warden for +RAILCOIN!
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(0.0f, 1.44f, -1.25f), 0.f, 0.f,
                             makePose(actualHead.x + 0.16f, actualHead.y - 0.24f, actualHead.z - 0.26f), 0.f, 1.f);
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(0.0f, 1.50f, -1.30f), 0.f, 0.f,
                             makePose(actualHead.x + 0.16f, actualHead.y - 0.24f, actualHead.z - 0.26f), 0.f, 1.f);
            sim.tryTossVotiveCoinFromHand(hands::Side::Left);
            vCoins.push_back({{0.0f, 1.52f, -1.35f}, {0.0f, 0.10f, 0.0f}, 0.0f, true});
            coinTossPhase = 1.0f;
        }
        if (onceAt(22, t, 15.35)) {
            // Brace foregrip & fire Cinder Choir Lance through airborne coin -> +RAILCOIN + MALICIOUS BURST!
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(actualHead.x, actualHead.y - 0.30f, actualHead.z - 0.62f), 0.f, 1.f,
                             makePose(actualHead.x, actualHead.y - 0.30f, actualHead.z - 0.24f), 0.f, 1.f);
            const Vec3d origin = fromIron(sim.rig().support().pose.p);
            Vec3d aimDir{0.0, 0.0, -1.0};
            for (const auto& c : sim.coins()) {
                if (c.active) { aimDir = c.pos - origin; break; }
            }
            auto rail = sim.fireRifle(aimDir);
            for (auto& vc : vCoins) vc.active = false;
            recoilPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            parryScreenFlash = 1.0f;
            enemyVis[1].hitFlash = 1.0f;
            enemyVis[2].hitFlash = 0.85f;
            const Vec3f coinPt{0.0f, 1.52f, -1.35f};
            const Vec3f target = enemyWorldPos(idWarden);
            beams.push_back({{actualHead.x + 0.08f, actualHead.y - 0.14f, actualHead.z - 0.42f},
                             coinPt, hexColor(0xffd84a), hexColor(0xffffff), 18.0f, 0.65f, 0.65f});
            beams.push_back({coinPt, target, hexColor(0xff5a2b), hexColor(0xfff7c2), 22.0f, 0.65f, 0.65f});
            beams.push_back({target, enemyWorldPos(idButcher), hexColor(0xffd84a), hexColor(0xffffff), 14.0f, 0.55f, 0.55f});
            spawnBurst(coinPt, 18, hexColor(0xffd84a), 4.5f, false);
            spawnBurst(target, 34, hexColor(0xff6b2b), 5.6f, false);
            setBanner("+RAILCOIN 2.5X + MALICIOUS BURST!", hexColor(0xffd84a), 1.30f);
            (void)rail;
        }

        // --- ACT VI: FINALE — FORWARD LUNGE BLOOD-IS-FUEL & ULTRAKILL (16.8s - 20.0s) ---
        if (onceAt(23, t, 16.85)) {
            // Swap to Twilight Shear (#05/24, SerratedBleed +35% Blood Heal!) and lunge into <= 2.4m
            activeWepIdx = 4;
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            pushTrackedWeapon(activeWepIdx);
            actCaption = "FINALE: ULTRAKILL // BLOOD IS FUEL";
            modeCaption = "SERRATED BLEED / <=2.4M BLOOD HEAL";
            sim.setNeutralAnchor({0.20f, 1.62f, 0.10f}, 0.0f);

            if (auto* e = sim.findEnemyById(idButcher)) {
                e->hp = std::max(e->hp, 420.0);
                e->melee_tell_active = true;
                e->melee_tell_remaining_s = 0.09;
            }
            perform6DoFCut(sim, hands::Side::Right, actualHead,
                           {actualHead.x - 0.25f, actualHead.y - 0.30f, actualHead.z - 0.45f},
                           {0.58f, 0.0f, 0.0f});
            sim.resolveSwordCut(hands::Side::Right, idButcher);
            swingPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            bloodHealFlash = 1.0f;
            parryScreenFlash = 0.90f;
            enemyVis[2].hitFlash = 1.0f;
            beams.push_back({{0.95f, 1.85f, -1.95f}, {2.15f, 0.85f, -2.05f}, hexColor(0xffd84a), hexColor(0xffffff), 16.0f, 0.60f, 0.60f});
            spawnBurst(enemyWorldPos(idButcher), 32, hexColor(0xe82424), 4.5f, true);
            spawnBurst(enemyWorldPos(idButcher), 24, hexColor(0xffd84a), 4.8f, false);
        }
        if (onceAt(24, t, 17.85)) {
            // Swap to Chimes of Ice (#20/24, FrostLodestone) + Railcoin finisher -> GUARANTEES ULTRAKILL (3000+ pts)!
            activeWepIdx = 19;
            activeAmmo = Ammo::Cinder;
            sim.equipWeapon(hands::Side::Right, activeWepIdx);
            pushTrackedWeapon(activeWepIdx);
            modeCaption = "ULTRAKILL / CHIMES OF ICE";

            if (auto* e = sim.findEnemyById(idWarden)) e->hp = std::max(e->hp, 520.0);
            perform6DoFRifleLeverCycle(sim, actualHead);
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(0.0f, 1.44f, -1.30f), 0.f, 0.f,
                             makePose(actualHead.x + 0.16f, actualHead.y - 0.24f, actualHead.z - 0.26f), 0.f, 1.f);
            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(0.0f, 1.50f, -1.35f), 0.f, 0.f,
                             makePose(actualHead.x + 0.16f, actualHead.y - 0.24f, actualHead.z - 0.26f), 0.f, 1.f);
            sim.tryTossVotiveCoinFromHand(hands::Side::Left);

            sim.stepTracking(0.02f, makePose(actualHead.x, actualHead.y, actualHead.z),
                             makePose(actualHead.x, actualHead.y - 0.30f, actualHead.z - 0.62f), 0.f, 1.f,
                             makePose(actualHead.x, actualHead.y - 0.30f, actualHead.z - 0.24f), 0.f, 1.f);
            const Vec3d origin = fromIron(sim.rig().support().pose.p);
            Vec3d aimDir{0.0, 0.0, -1.0};
            for (const auto& c : sim.coins()) {
                if (c.active) { aimDir = c.pos - origin; break; }
            }
            sim.fireRifle(aimDir);

            // Extra close-range Grafting Knuckle (#13/24) Counter-Ricoshot if needed to lock ULTRAKILL
            if (sim.styleRank() != StyleRank::ULTRAKILL) {
                sim.equipWeapon(hands::Side::Right, 12);
                const Vec3d diskPos = fromIron(sim.rig().right().pose.p + sim.rig().right().forwardAxis() * 0.12f);
                const int bid = sim.spawnEnemyBolt(idWarden, diskPos, Vec3d{0.0, 0.0, 6.0}, true);
                sim.tryPistolInterceptBolt(hands::Side::Right, bid);
                sim.firePistol(hands::Side::Right, false, Vec3d{0.0, 0.0, -1.0});
                sim.equipWeapon(hands::Side::Right, activeWepIdx);
            }

            recoilPhase = 1.0f;
            leverPhase = 1.0f;
            hitmarkerFlash = 1.0f;
            bloodHealFlash = 1.0f;
            parryScreenFlash = 1.0f;
            enemyVis[1].hitFlash = 1.0f;
            const Vec3f coinPt{0.0f, 1.50f, -1.35f};
            const Vec3f target = enemyWorldPos(idWarden);
            beams.push_back({{actualHead.x + 0.08f, actualHead.y - 0.12f, actualHead.z - 0.40f},
                             coinPt, hexColor(0x5ef2d6), hexColor(0xffffff), 16.0f, 0.85f, 0.85f});
            beams.push_back({coinPt, target, hexColor(0xffd84a), hexColor(0xffffff), 22.0f, 0.85f, 0.85f});
            spawnBurst(target, 34, hexColor(0xe62929), 4.4f, true);
            spawnBurst(target, 28, hexColor(0xffd84a), 5.2f, false);
            setBanner("ULTRAKILL! HARD DAMAGE CLEARED", hexColor(0xffd84a), 2.2f);
        }

        // Advance real simulation
        sim.tick(dt);
        const float worldT = static_cast<float>(sim.worldTime());
        const float vfxDt = inHitstop ? 0.004f : static_cast<float>(dt);

        // Smooth camera follows actual physical STAGE head pose
        const Vec3f physCam{actualHead.x, actualHead.y, actualHead.z};
        if (!inHitstop) {
            camPos = lerp3(camPos, physCam, 0.35f);
            lookTarget = lerp3(lookTarget, desiredLook, 0.18f);
        }
        Vec3f renderCam = camPos;
        if (inHitstop || parryScreenFlash > 0.25f) {
            renderCam.x += std::sin(static_cast<float>(frame) * 2.7f) * 0.028f;
            renderCam.y += std::cos(static_cast<float>(frame) * 3.3f) * 0.022f;
        }

        // Update animated timers
        swingPhase = std::max(0.0f, swingPhase - static_cast<float>(dt) * 2.8f);
        recoilPhase = std::max(0.0f, recoilPhase - static_cast<float>(dt) * 4.5f);
        coinTossPhase = std::max(0.0f, coinTossPhase - static_cast<float>(dt) * 3.8f);
        cylFlickPhase = std::max(0.0f, cylFlickPhase - static_cast<float>(dt) * 2.4f);
        leverPhase = std::max(0.0f, leverPhase - static_cast<float>(dt) * 2.6f);
        leverSnapGlow = std::max(0.0f, leverSnapGlow - static_cast<float>(dt) * 0.7f);
        bloodHealFlash = std::max(0.0f, bloodHealFlash - static_cast<float>(dt) * 1.3f);
        evadeFlash = std::max(0.0f, evadeFlash - static_cast<float>(dt) * 1.4f);
        hitmarkerFlash = std::max(0.0f, hitmarkerFlash - static_cast<float>(dt) * 3.5f);
        parryScreenFlash = std::max(0.0f, parryScreenFlash - static_cast<float>(dt) * 2.8f);
        centerBannerTimer = std::max(0.0f, centerBannerTimer - static_cast<float>(dt));

        for (auto& vc : vCoins) {
            if (!vc.active) continue;
            vc.pos = vc.pos + vc.vel * vfxDt;
            vc.vel.y -= 1.25f * vfxDt;
            vc.spin += vfxDt * 12.0f;
        }
        for (auto& vb : vBolts) {
            if (!vb.active) continue;
            vb.pos = vb.pos + vb.vel * vfxDt;
            vb.life -= vfxDt;
            if (vb.life <= 0.0f) vb.active = false;
        }
        for (auto& bm : beams) bm.life -= vfxDt;
        beams.erase(std::remove_if(beams.begin(), beams.end(), [](const BeamVfx& b) { return b.life <= 0.0f; }), beams.end());

        for (auto& pt : particles) {
            pt.life -= vfxDt;
            if (pt.toPlayer) {
                const Vec3f dir = norm3((renderCam + Vec3f{0.0f, -0.25f, 0.0f}) - pt.pos);
                pt.vel = lerp3(pt.vel, dir * 6.5f, vfxDt * 5.5f);
            } else {
                pt.vel.y -= 4.8f * vfxDt;
            }
            pt.pos = pt.pos + pt.vel * vfxDt;
        }
        particles.erase(std::remove_if(particles.begin(), particles.end(), [](const ParticleVfx& p) { return p.life <= 0.0f; }), particles.end());

        // Compute nearest living enemy XZ distance for Blood-is-Fuel indicator
        float nearestDist = 99.0f;
        const Vec3d pW = sim.playerWorldPos();
        for (const auto& e : sim.enemies()) {
            if (!e.alive()) continue;
            nearestDist = std::min(nearestDist, static_cast<float>(lengthXZ(e.pos - pW)));
        }

        // -------------------------------------------------------------------
        // Render 3D Frame
        // -------------------------------------------------------------------
        fb.camPos = renderCam;
        fb.view = Mat4::lookAt(renderCam, lookTarget, {0.0f, 1.0f, 0.0f});
        for (int i = 0; i < 4; ++i) {
            const float ang = (i / 4.0f) * 2.0f * kPi + kPi * 0.25f;
            fb.env.candles[i] = {std::cos(ang) * 4.5f, 1.7f, std::sin(ang) * 4.5f};
            fb.env.candleIntensity[i] = 2.2f + 0.35f * std::sin(worldT * 8.5f + i * 1.57f);
        }

        fb.clear(hexColor(0x090b12), hexColor(0x131117));
        drawArena(fb, worldT, sim.locomotion());

        // Draw Real PSX MD3 Enemies
        for (auto& ev : enemyVis) {
            ev.hitFlash = std::max(0.0f, ev.hitFlash - static_cast<float>(dt) * 3.8f);
            const Enemy* e = sim.findEnemyById(ev.simId);
            if (!e) continue;

            const Vec3f ep{static_cast<float>(e->pos.x), 0.0f, static_cast<float>(e->pos.z)};
            const float yaw = std::atan2(renderCam.x - ep.x, renderCam.z - ep.z);
            const float rawH = std::max(0.1f, ev.model->max_y - ev.model->min_y);
            const float sc = ev.targetHeight / rawH;

            float md3Frame = 1.0f;
            if (e->staggered) {
                md3Frame = 25.0f + std::fmod(worldT * 10.0f, 10.0f);
            } else if (e->melee_tell_active) {
                md3Frame = 13.0f + std::fmod(worldT * 14.0f, 11.0f);
            } else {
                md3Frame = 1.0f + std::fmod((worldT + ev.animTime) * 8.0f, 11.0f);
            }

            Color3 tint{1.0f, 1.0f, 1.0f};
            Color3 emis{0.0f, 0.0f, 0.0f};
            if (e->bile_coated) {
                tint = {0.72f, 1.25f, 0.65f};
                emis = hexColor(0x2e7a1c) * 0.45f;
            }
            if (ev.hitFlash > 0.05f) {
                emis = emis + hexColor(0xffd89c) * (ev.hitFlash * 1.1f);
            }
            if (e->melee_tell_active) {
                emis = emis + hexColor(0xffc933) * 0.45f;
                fb.drawRingXZ({ep.x, 0.03f, ep.z}, 0.58f, 0.72f, 24, hexColor(0xffd24d), 0.92f, true);
                fb.drawGlowSprite({ep.x, ev.targetHeight * 0.78f, ep.z}, 0.42f, hexColor(0xffd84a), 0.75f, false);
            }
            if (e->staggered) {
                fb.drawRingXZ({ep.x, 0.04f, ep.z}, 0.65f, 0.80f, 24, hexColor(0xff9838), 0.88f, true);
            }

            const Mat4 m = Mat4::translate({ep.x, -ev.model->min_y * sc, ep.z})
                         * Mat4::rotY(yaw)
                         * Mat4::scale(sc);
            fb.drawMd3(*ev.model, m, md3Frame, tint, emis, false);

            // Diegetic 3D HP & Guard bar above enemy head
            float bx, by, bDepth;
            if (fb.projectWorld({ep.x, ev.targetHeight + 0.30f, ep.z}, bx, by, bDepth)) {
                const int bw = static_cast<int>(clampf(220.0f / bDepth, 46.0f, 118.0f));
                const int bh = 8;
                const int x0 = static_cast<int>(bx) - bw / 2;
                const int y0 = static_cast<int>(by);
                fb.fillRect(x0 - 2, y0 - 2, bw + 4, bh + 9, hexColor(0x0b0c12), 0.80f);
                const float eHpPct = clampf(static_cast<float>(e->hp / e->max_hp), 0.0f, 1.0f);
                const float eGdPct = clampf(static_cast<float>(e->guard / e->max_guard), 0.0f, 1.0f);
                fb.fillRect(x0, y0, static_cast<int>(bw * eHpPct), bh, hexColor(0xe03a35), 0.95f);
                fb.fillRect(x0, y0 + bh + 2, static_cast<int>(bw * eGdPct), 4,
                            e->staggered ? hexColor(0xff9838) : hexColor(0x62d9e8), 0.95f);
            }
        }

        // Draw Airborne Votive Coins
        for (const auto& vc : vCoins) {
            if (!vc.active) continue;
            const Mat4 cm = Mat4::translate(vc.pos) * Mat4::rotY(vc.spin) * Mat4::rotX(0.35f);
            fb.drawBox(cm, 0.14f, 0.14f, 0.025f, hexColor(0xffd84a), hexColor(0xffd84a) * 0.75f, false, true);
            fb.drawGlowSprite(vc.pos, 0.26f, hexColor(0xffe066), 0.85f, true);
        }

        // Draw Incoming Enemy Bolts
        for (const auto& vb : vBolts) {
            if (!vb.active) continue;
            fb.drawGlowSprite(vb.pos, 0.28f, vb.col, 0.95f, true);
            fb.drawGlowSprite(vb.pos, 0.12f, {1.0f, 1.0f, 1.0f}, 1.0f, true);
        }

        // Draw Additive Beams
        for (const auto& bm : beams) {
            const float a = clampf(bm.life / bm.maxLife, 0.0f, 1.0f);
            fb.drawBeam3D(bm.a, bm.b, bm.thickness * (0.55f + 0.45f * a), bm.outerCol, bm.coreCol, a);
        }

        // Draw Ichor & Spark Particles
        for (const auto& pt : particles) {
            const float a = clampf(pt.life / pt.maxLife, 0.0f, 1.0f);
            fb.drawGlowSprite(pt.pos, pt.radius * (0.6f + 0.6f * a), pt.col, a * 0.95f, !pt.toPlayer);
        }

        // Draw First-Person Viewmodel (actual CC0 MD3 weapon from kRoster24)
        const WeaponClass activeCls = kRoster24[static_cast<size_t>(activeWepIdx)].weapon_class;
        Color3 wepGlow{0, 0, 0};
        if (activeCls == WeaponClass::Rifle && leverSnapGlow > 0.05f) wepGlow = hexColor(0xff9436) * (leverSnapGlow * 0.65f);
        if (activeCls == WeaponClass::Polearm && sim.polearmState().spin_charged) wepGlow = hexColor(0x5ef2d6) * 0.35f;
        drawViewmodel(fb, activeCls, wepModels[activeWepIdx], static_cast<float>(t),
                      swingPhase, recoilPhase, coinTossPhase, cylFlickPhase, spinShieldOn, leverPhase, wepGlow);

        // Hitstop / Parry Golden Vignette or Evade Cyan Border Flash
        if (parryScreenFlash > 0.05f || inHitstop) {
            const float fl = std::max(parryScreenFlash * 0.32f, inHitstop ? 0.22f : 0.0f);
            fb.drawRectBorder(0, 0, kWidth, kHeight, 14, hexColor(0xffd84a), fl);
        } else if (evadeFlash > 0.10f) {
            fb.drawRectBorder(0, 0, kWidth, kHeight, 10, hexColor(0x5ef2d6), evadeFlash * 0.32f);
        }

        // Draw Full Iteration 01 HUD
        drawIter01Hud(fb, sim, activeWepIdx, trackedFreshIdx, headTrail,
                      actCaption, modeCaption,
                      centerBanner, centerBannerCol, clampf(centerBannerTimer * 2.0f, 0.0f, 1.0f),
                      bloodHealFlash, evadeFlash, hitmarkerFlash, activeAmmo, visualCoinReserve,
                      spinShieldOn, leverSnapGlow, nearestDist);

        // Write raw RGB24 frame to stdout
        if (std::fwrite(fb.rgb.data(), 1, fb.rgb.size(), stdout) != fb.rgb.size()) {
            std::cerr << "ERROR: failed writing frame " << frame << " to stdout\n";
            return 1;
        }
    }

    std::fflush(stdout);
    std::cerr << "Rendered " << kTotalFrames << " frames (" << kDurationS << "s @ " << kFps
              << " fps). Final Style Rank: " << styleRankName(sim.styleRank())
              << " (" << static_cast<int>(sim.stylePoints()) << " pts), HP: "
              << sim.playerHp() << ", HardDmg: " << sim.hardDamage()
              << ", Evades: " << sim.evadesLanded()
              << ", Distinct Weapons Used: " << sim.distinctWeaponsUsed() << "/24\n";
    return 0;
}
