// Encounter-free Gothic City & Streets VR/Desktop navigation prototype.
// Reuses Vesper Ossuary's Saturn/PSX Gouraud + RGB555 Bayer shader pipeline
// (compatible with both desktop GLSL 330 core and Quest 3 GLES 300 es),
// continuous GateVista street portal streaming, 360-degree roofscape() sky,
// 3-mode weather/lightning, and live-animated MD3 street props.
#if defined(_WIN32)
#include <GL/glew.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#endif

#include "openxr_gl_platform.hpp"
#ifdef None
#undef None
#endif
#ifdef __ANDROID__
#include <android/log.h>
#include "quest_atlas.hpp"
#else
#include <GL/gl.h>
#include <GL/glext.h>
#include <png.h>
#endif

#include "city_run.hpp"
#include "gouraud_normals.hpp"
#include "math.hpp"
#include "matrix.hpp"
#include "mipmap_gl.hpp"
#include "relic_tga.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace vesper;
using namespace vesper::city;
using namespace vesper::vr;
namespace fs = std::filesystem;

void cityLogInfo(const std::string& msg) {
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "VesperCity", "%s", msg.c_str());
#else
    std::cout << msg << std::endl;
#endif
}

void cityLogError(const std::string& msg) {
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_ERROR, "VesperCity", "%s", msg.c_str());
#else
    std::cerr << msg << std::endl;
#endif
}

std::string toLower(std::string s) {
    for (char& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

std::optional<OutdoorWeather> parseWeather(const std::string& raw) {
    const auto s = toLower(raw);
    if (s == "misty" || s == "mistyday" || s == "day" || s == "mist") return OutdoorWeather::MistyDay;
    if (s == "storm" || s == "rainystorm" || s == "rain" || s == "lightning") return OutdoorWeather::RainyStorm;
    if (s == "night" || s == "moonlitnight" || s == "moon" || s == "moonlit") return OutdoorWeather::MoonlitNight;
    return std::nullopt;
}

class CityGL {
    fs::path root_;
    GLuint program_{};
    GLuint stoneVao_{}, stoneVbo_{}, stoneNormVbo_{};
    GLuint propVao_{}, propVbo_{}, propNormVbo_{};
    GLuint stoneTexture_{}, stoneEmission_{};
    std::map<std::string, GLuint> propTextures_;

    struct PropDraw {
        GLuint texture = 0;
        GLint first = 0;
        GLsizei count = 0;
        int vistaDestination = -1;
    };
    std::vector<PropDraw> propDraws_;

    GouraudNormals normals_;
    GLsizei stoneSolidCount_ = 0;
    GLsizei stoneTotalCount_ = 0;
    uint64_t uploadedArtRevision_ = 0;
    std::vector<GateVista> vistas_;
    static constexpr int maxVistas = 4;

    // Uniform locations
    GLint vpLoc_{-1}, eyeLoc_{-1}, paintedLoc_{-1}, archLoc_{-1};
    GLint ambientLoc_{-1}, fogLoc_{-1}, densityLoc_{-1}, countLoc_{-1};
    GLint posLoc_{-1}, dirLoc_{-1}, colLoc_{-1};
    GLint weatherLoc_{-1}, distantFogLoc_{-1}, mistClockLoc_{-1};
    GLint vistaPlaneLoc_{-1}, vistaAxisLoc_{-1}, seamAirLoc_{-1};
    GLint vistaCountLoc_{-1}, vistaPassLoc_{-1};

    static GLuint compileShader(GLenum type, const char* source) {
        GLuint id = glCreateShader(type);
        glShaderSource(id, 1, &source, nullptr);
        glCompileShader(id);
        GLint ok = 0;
        glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048]{};
            glGetShaderInfoLog(id, sizeof(log), nullptr, log);
            glDeleteShader(id);
            throw std::runtime_error(std::string("CityGL shader compile error: ") + log);
        }
        return id;
    }

    static void bindAttributes(GLuint vao, GLuint vbo, GLuint nbo) {
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        using V = iron::WorldVertex;
        for (GLuint i = 0; i < 4; ++i) glEnableVertexAttribArray(i);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, position));
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, color));
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, u));
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, textured));
        glBindBuffer(GL_ARRAY_BUFFER, nbo);
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(iron::Vec3), nullptr);
    }

    static void loadPngTexture(GLuint id, const fs::path& path, bool mask = false) {
#ifdef __ANDROID__
        const auto image = decodeQuestAtlas(path, mask);
        const auto& pixels = image.pixels;
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, mask ? GL_R8 : GL_RGBA8,
                     image.width, image.height, 0,
                     mask ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        filterMipmaps(GL_TEXTURE_2D, 3, GL_NEAREST, path.filename().string());
#else
        png_image image{};
        image.version = PNG_IMAGE_VERSION;
        if (!png_image_begin_read_from_file(&image, path.string().c_str()))
            throw std::runtime_error("Missing PNG atlas: " + path.string());
        image.format = mask ? PNG_FORMAT_GRAY : PNG_FORMAT_RGBA;
        std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(image));
        if (!png_image_finish_read(&image, nullptr, pixels.data(), 0, nullptr)) {
            png_image_free(&image);
            throw std::runtime_error(std::string("Failed PNG read: ") + image.message);
        }
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, mask ? GL_R8 : GL_RGBA8,
                     int(image.width), int(image.height), 0,
                     mask ? GL_RED : GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        filterMipmaps(GL_TEXTURE_2D, 3, GL_NEAREST, path.filename().string());
        png_image_free(&image);
#endif
    }

    GLuint loadPropTexture(const std::string& relSkin) {
        if (auto it = propTextures_.find(relSkin); it != propTextures_.end()) return it->second;
        const fs::path rel = fs::path(relSkin).lexically_normal();
        if (rel.is_absolute() || rel.extension() != ".tga")
            throw std::runtime_error("Invalid city prop skin path: " + relSkin);
        const auto img = decodeRelicTga(root_ / rel);
        GLuint id = 0;
        glGenTextures(1, &id);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.width, img.height, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, img.pixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        filterMipmaps(GL_TEXTURE_2D, 3, GL_NEAREST, relSkin);
        propTextures_.emplace(relSkin, id);
        return id;
    }

public:
    explicit CityGL(const fs::path& root) : root_(root) {
#ifdef __ANDROID__
        constexpr char preamble[] = "#version 300 es\nprecision highp float;\nprecision highp int;\n";
#else
        constexpr char preamble[] = "#version 330 core\n";
#endif
        const std::string base = std::string(preamble) + dungeonLightingGLSL;

        const std::string vsSrc = base + R"(
            layout(location=0) in vec3 world;
            layout(location=1) in vec3 color;
            layout(location=2) in vec2 texcoord;
            layout(location=3) in float material;
            layout(location=4) in vec3 cornerNormal;

            uniform mat4 vp;
            uniform vec3 eye;
            uniform int architecture;
            uniform vec4 uWeather;

            out vec3 tint, point, illumination, normal;
            out vec2 uv;
            flat out float glow;

            void main() {
                glow = material;
                tint = color;
                point = world;
                uv = texcoord;
                gl_Position = vp * vec4(world, 1.0);

                vec3 viewLine = eye - world;
                vec3 viewDir = viewLine * inversesqrt(max(dot(viewLine, viewLine), 1e-8));
                float cn2 = dot(cornerNormal, cornerNormal);
                normal = cn2 > 1e-12 ? cornerNormal * inversesqrt(cn2) : vec3(0.0, 1.0, 0.0);
                if (dot(normal, viewDir) < 0.0) normal = -normal;

                // Hemispheric outdoor ambient + active storm lightning surge.
                illumination = dlAmbient * (0.68 + 0.32 * max(0.0, normal.y));
                if (uWeather.x > 0.001 && abs(uWeather.y - 1.0) < 0.5) {
                    illumination += vec3(0.45, 0.58, 0.86) * uWeather.x * (0.45 + 0.55 * max(0.0, normal.y));
                }
                for (int i = 0; i < dlCount; ++i) {
                    vec3 ray;
                    float w = sourceWeight(i, world, ray);
                    illumination += dlColour[i].xyz * (w * diffuseFacing(normal, ray));
                }
            }
        )";

        const std::string fsSrc = base + R"(
            in vec3 tint, point, illumination, normal;
            in vec2 uv;
            flat in float glow;

            uniform sampler2D atlas;
            uniform sampler2D emissionAtlas;
            uniform vec3 eye;
            uniform int painted, architecture;
            uniform vec4 uWeather;      // x: flash, y: weatherId (0 misty, 1 storm, 2 night), z: strikeId, w: exteriorSkyPass
            uniform vec4 uDistantFog;   // x: start, y: rate, z: maxOpacity, w: enabled
            uniform float mistClock;

            uniform vec4 vistaPlane[4];
            uniform vec4 vistaAxis[4];
            uniform vec4 seamAir[4];
            uniform int vistaCount, vistaPass;

            out vec4 frag;

            void main() {
                // Continuous street-to-street portal clipping.
                if (vistaPass != 0) {
                    int owner = -1;
                    float first = 2.0;
                    for (int i = 0; i < vistaCount; ++i) {
                        vec4 plane = vistaPlane[i];
                        vec4 axis = vistaAxis[i];
                        vec3 d = point - plane.xyz;
                        float depth = dot(d, axis.xyz);
                        vec3 across = vec3(axis.z, 0.0, -axis.x);
                        if (depth > 0.003) {
                            float eyeSide = dot(plane.xyz - eye, axis.xyz);
                            if (eyeSide > 0.001) {
                                float t = eyeSide / (eyeSide + depth);
                                vec3 crossing = mix(eye, point, t) - plane.xyz;
                                if (t >= 0.0 && t < first &&
                                    abs(dot(crossing, across)) <= plane.w &&
                                    crossing.y >= -0.02 && crossing.y <= axis.w) {
                                    owner = i;
                                    first = t;
                                }
                            } else if (eyeSide > -0.045) {
                                vec3 eyeRel = eye - plane.xyz;
                                if (abs(dot(eyeRel, across)) <= plane.w &&
                                    eyeRel.y >= -0.02 && eyeRel.y <= axis.w && 0.0 < first) {
                                    owner = i;
                                    first = 0.0;
                                }
                            }
                        }
                    }
                    if ((vistaPass == 1 && owner >= 0) || (vistaPass >= 2 && owner != vistaPass - 2)) discard;
                }

                // Dynamic Weather Overlays (exact parity with Vesper Ossuary controls_gl.hpp).
                if (architecture != 0 && abs(glow - 10.0) < 0.5) {
                    // Active forked sky lightning bolt (RainyStorm only).
                    if (uWeather.x <= 0.02 || abs(uWeather.y - 1.0) > 0.5) discard;
                    float boltParity = step(0.5, uv.x);
                    float strikeParity = mod(floor(uWeather.z + 0.5), 2.0);
                    if (abs(boltParity - strikeParity) > 0.25) discard;
                    float core = step(0.5, uv.y);
                    float alpha = clamp(uWeather.x * (core > 0.5 ? 1.35 : 0.62), 0.0, 1.0);
                    vec3 boltCol = mix(vec3(0.56, 0.78, 1.0), vec3(1.0, 1.0, 1.0), core) *
                                   (core > 0.5 ? (1.25 + 1.65 * uWeather.x) : (0.68 + 0.95 * uWeather.x));
                    frag = vec4(pow(clamp(boltCol, 0.0, 1.0), vec3(1.0 / 2.2)), alpha);
                    return;
                }
                if (architecture != 0 && abs(glow - 11.0) < 0.5) {
                    // Animated slanting storm rain curtains (RainyStorm only).
                    if (abs(uWeather.y - 1.0) > 0.5) discard;
                    float lane = uv.x * 72.0;
                    float colId = floor(lane);
                    float h1 = fract(sin(colId * 127.1 + 31.7) * 43758.5453);
                    float h2 = fract(sin(colId * 269.5 + 18.3) * 43758.5453);
                    float speed = 7.5 + 5.5 * h1;
                    float dropY = fract(uv.y * (3.5 + 2.5 * h2) + mistClock * speed + h1 * 11.0);
                    float streak = smoothstep(0.0, 0.07, dropY) * (1.0 - smoothstep(0.16, 0.34, dropY));
                    float colX = abs(fract(lane) - 0.5);
                    float thin = 1.0 - smoothstep(0.04, 0.16, colX);
                    float alpha = streak * thin * (0.30 + 0.48 * uWeather.x);
                    if (alpha < 0.035) discard;
                    vec3 rainCol = mix(tint, vec3(0.90, 0.95, 1.0), clamp(uWeather.x * 1.15, 0.0, 1.0));
                    frag = vec4(pow(clamp(rainCol, 0.0, 1.0), vec3(1.0 / 2.2)), clamp(alpha, 0.0, 0.84));
                    return;
                }
                if (architecture != 0 && abs(glow - 12.0) < 0.5) {
                    // Soft atmospheric horizon mist veil (MistyDay only).
                    if (uWeather.y > 0.5) discard;
                    float vFade = smoothstep(0.0, 0.22, uv.y) * (1.0 - smoothstep(0.45, 1.0, uv.y));
                    float drift = 0.85 + 0.15 * sin(uv.x * 18.849556 + mistClock * 0.75 + uv.y * 4.0);
                    float alpha = vFade * drift * 0.38;
                    if (alpha < 0.02) discard;
                    frag = vec4(pow(clamp(tint, 0.0, 1.0), vec3(1.0 / 2.2)), clamp(alpha, 0.0, 0.62));
                    return;
                }

                vec4 texel = vec4(1.0);
                if (glow >= 16.0 && painted == 1) {
                    int tile = int(glow) - 16;
                    vec2 cell = vec2(float(tile % 4), float(tile / 4)) * 128.0;
                    vec2 wrapped = (cell + 6.0 + fract(uv) * 116.0) / 512.0;
                    texel = textureGrad(atlas, wrapped, dFdx(uv) * (116.0 / 512.0), dFdy(uv) * (116.0 / 512.0));
                } else if (painted != 0) {
                    texel = texture(atlas, uv);
                }
                if (painted == 7 && texel.a < 0.5) discard;

                vec3 surface = tint * pow(texel.rgb, vec3(2.2));
                float emission = 0.0;
                if (abs(glow - 3.0) < 0.5) {
                    emission = (architecture != 0) ? max(0.85, texture(emissionAtlas, uv).r) : 1.0;
                }
                // Warm/bright lantern glass pixels on MD3 props emit softly at night/storm.
                if (painted == 7 && uWeather.y > 0.5) {
                    float bright = dot(texel.rgb, vec3(0.299, 0.587, 0.114));
                    if (bright > 0.76) emission = max(emission, (bright - 0.74) * 2.8);
                }

                vec3 lit = surface * (illumination + emission);

                // Exterior weather atmosphere & storm sheet-lightning surge.
                if (uWeather.w > 0.5) {
                    vec3 toPt = point - eye;
                    float dist = length(toPt);
                    vec3 skyDir = toPt * inversesqrt(max(dist * dist, 1e-8));
                    if (abs(uWeather.y - 1.0) < 0.5 && uWeather.x > 0.001) {
                        float elev = clamp(skyDir.y * 1.5 + 0.28, 0.0, 1.0);
                        float flashAz = uWeather.z * 1.5707963 + 0.45;
                        vec2 horiz = skyDir.xz;
                        float hLen = length(horiz);
                        vec2 hDir = hLen > 1e-4 ? horiz / hLen : vec2(1.0, 0.0);
                        float dirGlow = 0.58 + 0.42 * max(0.0, dot(hDir, vec2(cos(flashAz), sin(flashAz))));
                        if (abs(glow - 3.0) < 0.5) {
                            lit += vec3(0.50, 0.66, 0.95) * uWeather.x * (0.48 + 0.72 * elev) * dirGlow;
                        } else {
                            lit += surface * vec3(0.78, 0.94, 1.25) * uWeather.x * (0.45 + 0.55 * dirGlow);
                        }
                    } else if (uWeather.y < 0.5) {
                        float mistT = clamp((dist - 6.0) / 24.0, 0.0, 0.74);
                        float horizonBand = 1.0 - smoothstep(0.16, 0.60, skyDir.y);
                        vec3 dayMist = vec3(0.58, 0.64, 0.70);
                        lit = mix(lit, dayMist, mistT * (0.32 + 0.68 * horizonBand));
                    }
                } else if (abs(uWeather.y - 1.0) < 0.5 && uWeather.x > 0.001) {
                    // Wet street cobblestone & gothic facade flash bounce during storm strike.
                    lit += surface * vec3(0.52, 0.68, 0.96) * uWeather.x * (0.50 + 0.50 * max(0.0, normal.y));
                }

                // Exponential outdoor air fog + distant fog-of-war.
                if (uDistantFog.w > 0.5) {
                    float dist = length(point - eye);
                    float airT = 1.0 - exp(-dlDensity * dist);
                    lit = mix(lit, dlFog, clamp(airT * 0.55, 0.0, 0.72));
                    float farDist = max(0.0, dist - uDistantFog.x);
                    if (farDist > 0.0) {
                        float haze = (1.0 - exp(-farDist * uDistantFog.y)) * uDistantFog.z;
                        vec3 mistTone = max(dlFog * 1.45, vec3(0.020, 0.028, 0.044));
                        lit = mix(lit, mistTone, haze);
                    }
                }

                // Gamma-correct + authentic Sega Saturn / PSX RGB555 Bayer dithering.
                vec3 display = pow(clamp(lit, 0.0, 1.0), vec3(1.0 / 2.2));
                const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
                ivec2 pixel = ivec2(gl_FragCoord.xy) & ivec2(3);
                float threshold = (float(bayer[pixel.y * 4 + pixel.x]) + 0.5) / 16.0;
                frag = vec4(floor(display * 31.0 + threshold) / 31.0, 1.0);
            }
        )";

        GLuint vs = compileShader(GL_VERTEX_SHADER, vsSrc.c_str());
        GLuint fs = compileShader(GL_FRAGMENT_SHADER, fsSrc.c_str());
        program_ = glCreateProgram();
        glAttachShader(program_, vs);
        glAttachShader(program_, fs);
        glLinkProgram(program_);
        glDeleteShader(vs);
        glDeleteShader(fs);
        GLint linked = 0;
        glGetProgramiv(program_, GL_LINK_STATUS, &linked);
        if (!linked) {
            char log[1024]{};
            glGetProgramInfoLog(program_, sizeof(log), nullptr, log);
            throw std::runtime_error(std::string("CityGL program link error: ") + log);
        }

        glUseProgram(program_);
        glUniform1i(glGetUniformLocation(program_, "atlas"), 0);
        glUniform1i(glGetUniformLocation(program_, "emissionAtlas"), 1);

        vpLoc_         = glGetUniformLocation(program_, "vp");
        eyeLoc_        = glGetUniformLocation(program_, "eye");
        paintedLoc_    = glGetUniformLocation(program_, "painted");
        archLoc_       = glGetUniformLocation(program_, "architecture");
        ambientLoc_    = glGetUniformLocation(program_, "dlAmbient");
        fogLoc_        = glGetUniformLocation(program_, "dlFog");
        densityLoc_    = glGetUniformLocation(program_, "dlDensity");
        countLoc_      = glGetUniformLocation(program_, "dlCount");
        posLoc_        = glGetUniformLocation(program_, "dlPosition");
        dirLoc_        = glGetUniformLocation(program_, "dlDirection");
        colLoc_        = glGetUniformLocation(program_, "dlColour");
        weatherLoc_    = glGetUniformLocation(program_, "uWeather");
        distantFogLoc_ = glGetUniformLocation(program_, "uDistantFog");
        mistClockLoc_  = glGetUniformLocation(program_, "mistClock");
        vistaPlaneLoc_ = glGetUniformLocation(program_, "vistaPlane");
        vistaAxisLoc_  = glGetUniformLocation(program_, "vistaAxis");
        seamAirLoc_    = glGetUniformLocation(program_, "seamAir");
        vistaCountLoc_ = glGetUniformLocation(program_, "vistaCount");
        vistaPassLoc_  = glGetUniformLocation(program_, "vistaPass");

        glGenVertexArrays(1, &stoneVao_);
        glGenBuffers(1, &stoneVbo_);
        glGenBuffers(1, &stoneNormVbo_);
        bindAttributes(stoneVao_, stoneVbo_, stoneNormVbo_);

        glGenVertexArrays(1, &propVao_);
        glGenBuffers(1, &propVbo_);
        glGenBuffers(1, &propNormVbo_);
        bindAttributes(propVao_, propVbo_, propNormVbo_);

        glGenTextures(1, &stoneTexture_);
        glGenTextures(1, &stoneEmission_);
        glActiveTexture(GL_TEXTURE0);
        loadPngTexture(stoneTexture_, root_ / "textures/dungeon_detail.png", false);
        glActiveTexture(GL_TEXTURE1);
        loadPngTexture(stoneEmission_, root_ / "textures/dungeon_emission.png", true);
        glActiveTexture(GL_TEXTURE0);
    }

    ~CityGL() {
        for (auto& [_, tex] : propTextures_) glDeleteTextures(1, &tex);
        if (stoneTexture_) glDeleteTextures(1, &stoneTexture_);
        if (stoneEmission_) glDeleteTextures(1, &stoneEmission_);
        if (stoneVbo_) glDeleteBuffers(1, &stoneVbo_);
        if (stoneNormVbo_) glDeleteBuffers(1, &stoneNormVbo_);
        if (stoneVao_) glDeleteVertexArrays(1, &stoneVao_);
        if (propVbo_) glDeleteBuffers(1, &propVbo_);
        if (propNormVbo_) glDeleteBuffers(1, &propNormVbo_);
        if (propVao_) glDeleteVertexArrays(1, &propVao_);
        if (program_) glDeleteProgram(program_);
    }

    void upload(const CityRun& run) {
        // Upload static architecture + vistas only when art revision changes.
        if (uploadedArtRevision_ != run.artRevision()) {
            const auto& art = run.art();
            iron::WorldMesh combined;
            combined.reserve(art.mesh.size() + art.beyond.size());
            combined.insert(combined.end(), art.mesh.begin(), art.mesh.end());
            combined.insert(combined.end(), art.beyond.begin(), art.beyond.end());

            stoneSolidCount_ = GLsizei(art.outdoorSkyStart);
            stoneTotalCount_ = GLsizei(art.mesh.size());
            vistas_ = art.vistas;

            const auto& norms = normals_.build(combined, true);
            glBindBuffer(GL_ARRAY_BUFFER, stoneVbo_);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(combined.size() * sizeof(iron::WorldVertex)),
                         combined.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, stoneNormVbo_);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(norms.size() * sizeof(iron::Vec3)),
                         norms.data(), GL_STATIC_DRAW);
            uploadedArtRevision_ = run.artRevision();
        }

        // Upload live vertex-animated MD3 street props (both current street & visible vistas).
        iron::WorldMesh propMesh;
        std::vector<iron::Vec3> propNorms;
        propDraws_.clear();

        auto appendBatches = [&](const vr::RelicBatches& b, int vistaDest) {
            for (const auto& [skin, mesh] : b.meshes) {
                if (mesh.empty()) continue;
                const GLint first = GLint(propMesh.size());
                const GLsizei count = GLsizei(mesh.size());
                propMesh.insert(propMesh.end(), mesh.begin(), mesh.end());
                const auto& n = b.normals.at(skin);
                propNorms.insert(propNorms.end(), n.begin(), n.end());
                propDraws_.push_back({loadPropTexture(skin), first, count, vistaDest});
            }
        };

        appendBatches(run.activePropBatches(), -1);
        for (const auto& vp : run.vistaPropBatches()) {
            appendBatches(vp.batches, vp.destination);
        }

        glBindBuffer(GL_ARRAY_BUFFER, propVbo_);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(propMesh.size() * sizeof(iron::WorldVertex)),
                     propMesh.empty() ? nullptr : propMesh.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, propNormVbo_);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(propNorms.size() * sizeof(iron::Vec3)),
                     propNorms.empty() ? nullptr : propNorms.data(), GL_DYNAMIC_DRAW);
    }

    void draw(const CityRun& run, const XrView& view, int w, int h) const {
        const auto vp = avp::multiply(avp::projection(view.fov, 0.03f, 140.f),
                                      avp::inverseRigid(avp::poseMatrix(view.pose)));
        const iron::Vec3 eye{view.pose.position.x, view.pose.position.y, view.pose.position.z};
        const auto& lights = run.lighting();

        glViewport(0, 0, w, h);
        glClearColor(std::pow(std::clamp(lights.fogColor.x, 0.f, 1.f), 1.f / 2.2f),
                     std::pow(std::clamp(lights.fogColor.y, 0.f, 1.f), 1.f / 2.2f),
                     std::pow(std::clamp(lights.fogColor.z, 0.f, 1.f), 1.f / 2.2f), 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);

        glUseProgram(program_);
        glUniformMatrix4fv(vpLoc_, 1, GL_FALSE, vp.data());
        glUniform3f(eyeLoc_, eye.x, eye.y, eye.z);

        auto setWeather = [&](const DungeonLighting& lt, bool skyPass) {
            glUniform4f(weatherLoc_, lt.flash, float(lt.weather),
                        float(lt.stormStrikeId % 4u), skyPass ? 1.f : 0.f);
        };
        auto setLights = [&](const DungeonLighting& lt) {
            setWeather(lt, false);
            glUniform1f(mistClockLoc_, float(std::fmod(lt.seconds, 40.0 * iron::pi)) * 0.35f);
            glUniform3f(ambientLoc_, lt.ambient.x, lt.ambient.y, lt.ambient.z);
            glUniform3f(fogLoc_, lt.fogColor.x, lt.fogColor.y, lt.fogColor.z);
            glUniform1f(densityLoc_, lt.fogDensity);
            glUniform1i(countLoc_, int(lt.count));
            std::array<float, 40> pos{}, dir{}, col{};
            for (unsigned i = 0; i < lt.count; ++i) {
                const auto& pt = lt.points[i];
                pos[4 * i + 0] = pt.position.x; pos[4 * i + 1] = pt.position.y;
                pos[4 * i + 2] = pt.position.z; pos[4 * i + 3] = pt.radius;
                dir[4 * i + 0] = pt.direction.x; dir[4 * i + 1] = pt.direction.y;
                dir[4 * i + 2] = pt.direction.z; dir[4 * i + 3] = pt.outerCos;
                col[4 * i + 0] = pt.color.x; col[4 * i + 1] = pt.color.y;
                col[4 * i + 2] = pt.color.z; col[4 * i + 3] = pt.innerCos;
            }
            if (lt.count > 0) {
                glUniform4fv(posLoc_, GLsizei(lt.count), pos.data());
                glUniform4fv(dirLoc_, GLsizei(lt.count), dir.data());
                glUniform4fv(colLoc_, GLsizei(lt.count), col.data());
            }
        };
        auto setOutdoorFog = [&](const DungeonLighting& lt) {
            if (lt.weather == OutdoorWeather::MistyDay)
                glUniform4f(distantFogLoc_, 6.8f, 0.12f, 0.46f, 1.f);
            else
                glUniform4f(distantFogLoc_, 9.5f, 0.08f, 0.34f, 1.f);
        };

        // Gather visible street-to-street GateVista portals.
        struct PortalPass {
            const GateVista* gate = nullptr;
            GateVista::Scissor rect{};
            DungeonLighting lights{};
        };
        std::array<PortalPass, maxVistas> passes{};
        std::array<float, 4 * maxVistas> planes{}, axes{}, air{};
        int n = 0;
        for (const auto& g : vistas_) {
            auto rect = g.scissor(eye, vp, w, h);
            if (!rect || n >= maxVistas) continue;
            auto& pass = passes[n];
            pass.gate = &g;
            pass.rect = *rect;
            pass.lights = buildCityLighting(run.layout(), g.destination, run.art(), run.simTime(), run.weather());
            pass.lights.count = 0;
            for (const auto& fx : g.fixtures) {
                if (pass.lights.count >= pass.lights.points.size()) break;
                pass.lights.addFixture(fx);
            }
            planes[4 * n + 0] = g.center.x;   planes[4 * n + 1] = g.center.y;
            planes[4 * n + 2] = g.center.z;   planes[4 * n + 3] = g.halfWidth;
            axes[4 * n + 0]   = g.outward.x;  axes[4 * n + 1]   = g.outward.y;
            axes[4 * n + 2]   = g.outward.z;  axes[4 * n + 3]   = g.height;
            air[4 * n + 0]    = 0.5f * (lights.fogColor.x + pass.lights.fogColor.x);
            air[4 * n + 1]    = 0.5f * (lights.fogColor.y + pass.lights.fogColor.y);
            air[4 * n + 2]    = 0.5f * (lights.fogColor.z + pass.lights.fogColor.z);
            air[4 * n + 3]    = 0.5f * (lights.fogDensity + pass.lights.fogDensity);
            ++n;
        }

        glUniform1i(vistaCountLoc_, n);
        if (n > 0) {
            glUniform4fv(vistaPlaneLoc_, n, planes.data());
            glUniform4fv(vistaAxisLoc_, n, axes.data());
            glUniform4fv(seamAirLoc_, n, air.data());
        }

        // Pass 1: Current district solid gothic street architecture.
        setLights(lights);
        setOutdoorFog(lights);
        glUniform1i(archLoc_, 1);
        glUniform1i(paintedLoc_, 1);
        glUniform1i(vistaPassLoc_, n > 0 ? 1 : 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, stoneEmission_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, stoneTexture_);
        glBindVertexArray(stoneVao_);
        glDrawArrays(GL_TRIANGLES, 0, stoneSolidCount_);

        // Pass 2: Active district's animated MD3 street decorations.
        glUniform1i(archLoc_, 0);
        glUniform1i(paintedLoc_, 7);
        glBindVertexArray(propVao_);
        for (const auto& item : propDraws_) {
            if (item.vistaDestination >= 0) continue;
            glBindTexture(GL_TEXTURE_2D, item.texture);
            glDrawArrays(GL_TRIANGLES, item.first, item.count);
        }

        // Pass 3: Continuous street-to-street GateVistas (adjacent architecture + adjacent MD3 props).
        if (n > 0) {
            glEnable(GL_SCISSOR_TEST);
            for (int i = 0; i < n; ++i) {
                const auto& pass = passes[i];
                glScissor(pass.rect.x, pass.rect.y, pass.rect.width, pass.rect.height);
                setLights(pass.lights);
                setOutdoorFog(pass.lights);
                glUniform1i(vistaPassLoc_, 2 + i);

                glUniform1i(archLoc_, 1);
                glUniform1i(paintedLoc_, 1);
                glBindVertexArray(stoneVao_);
                glBindTexture(GL_TEXTURE_2D, stoneTexture_);
                glDrawArrays(GL_TRIANGLES, stoneTotalCount_ + GLint(pass.gate->first), GLsizei(pass.gate->count));

                glUniform1i(archLoc_, 0);
                glUniform1i(paintedLoc_, 7);
                glBindVertexArray(propVao_);
                for (const auto& item : propDraws_) {
                    if (item.vistaDestination != pass.gate->destination) continue;
                    glBindTexture(GL_TEXTURE_2D, item.texture);
                    glDrawArrays(GL_TRIANGLES, item.first, item.count);
                }
            }
            glDisable(GL_SCISSOR_TEST);
        }

        // Pass 4: Unbroken 360-degree gothic roofscape skyline + active weather dome
        //         (clouds / moon+stars / forked lightning / slanted rain / mist veil).
        if (stoneSolidCount_ < stoneTotalCount_) {
            setLights(lights);
            setWeather(lights, true);
            glUniform1i(vistaPassLoc_, 0);
            glUniform4f(distantFogLoc_, 0.f, 0.f, 0.f, 0.f);
            glUniform1i(archLoc_, 1);
            glUniform1i(paintedLoc_, 1);
            glBindVertexArray(stoneVao_);
            glBindTexture(GL_TEXTURE_2D, stoneTexture_);
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glDrawArrays(GL_TRIANGLES, stoneSolidCount_, stoneTotalCount_ - stoneSolidCount_);
            glDisable(GL_BLEND);
        }
    }
};

void saveFramebuffer(const fs::path& outputPath, int w, int h) {
    if (outputPath.has_parent_path()) fs::create_directories(outputPath.parent_path());
    std::vector<unsigned char> rgba(size_t(w) * size_t(h) * 4u);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());

    const auto ext = toLower(outputPath.extension().string());
    if (ext == ".ppm") {
        std::ofstream out(outputPath, std::ios::binary);
        if (!out) throw std::runtime_error("Cannot open shot output: " + outputPath.string());
        out << "P6\n" << w << " " << h << "\n255\n";
        std::vector<unsigned char> row(size_t(w) * 3u);
        for (int y = h - 1; y >= 0; --y) {
            const unsigned char* src = rgba.data() + size_t(y) * size_t(w) * 4u;
            for (int x = 0; x < w; ++x) {
                row[3 * x + 0] = src[4 * x + 0];
                row[3 * x + 1] = src[4 * x + 1];
                row[3 * x + 2] = src[4 * x + 2];
            }
            out.write(reinterpret_cast<const char*>(row.data()), std::streamsize(row.size()));
        }
        return;
    }

#ifndef __ANDROID__
    std::vector<unsigned char> flipped(rgba.size());
    for (int y = 0; y < h; ++y) {
        std::copy_n(rgba.data() + size_t(h - 1 - y) * size_t(w) * 4u, size_t(w) * 4u,
                    flipped.data() + size_t(y) * size_t(w) * 4u);
    }
    png_image img{};
    img.version = PNG_IMAGE_VERSION;
    img.width = uint32_t(w);
    img.height = uint32_t(h);
    img.format = PNG_FORMAT_RGBA;
    if (!png_image_write_to_file(&img, outputPath.string().c_str(), 0, flipped.data(), 0, nullptr))
        throw std::runtime_error(std::string("Failed PNG write: ") + img.message);
#else
    throw std::runtime_error("Only .ppm output supported on Android");
#endif
}

constexpr auto cityStereo = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr XrSpaceLocationFlags cityPoseValid =
    XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
constexpr XrViewStateFlags cityViewsValid =
    XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;

void xrCheck(XrResult r, const char* call) {
    if (XR_FAILED(r))
        throw std::runtime_error(std::string(call) + " failed (" + std::to_string(r) + ")");
}
#define CITY_XR_CALL(expr) xrCheck((expr), #expr)

OutdoorWeather cycleWeatherMode(OutdoorWeather current, int delta) noexcept {
    constexpr std::array<OutdoorWeather, 3> order{
        OutdoorWeather::MistyDay, OutdoorWeather::RainyStorm, OutdoorWeather::MoonlitNight
    };
    int idx = 0;
    for (int i = 0; i < 3; ++i) {
        if (order[i] == current) { idx = i; break; }
    }
    return order[(idx + delta + 3) % 3];
}

struct CityWindow {
    SDL_Window* window{};
    SDL_GLContext ctx{};

    void open(int w, int h, bool hidden, bool xrMode) {
        if (SDL_Init(SDL_INIT_VIDEO) != 0)
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
#ifdef __ANDROID__
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
        window = SDL_CreateWindow(
            "Vesper City — Gothic Streets",
            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            w, h,
            SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | (hidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN));
        if (!window) {
            SDL_Quit();
            throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
        }
        ctx = SDL_GL_CreateContext(window);
        if (!ctx) {
            SDL_DestroyWindow(window);
            window = nullptr;
            SDL_Quit();
            throw std::runtime_error(std::string("SDL_GL_CreateContext failed: ") + SDL_GetError());
        }
#if defined(_WIN32)
        glewExperimental = GL_TRUE;
        if (glewInit() != GLEW_OK) throw std::runtime_error("GLEW init failed");
#endif
        SDL_GL_SetSwapInterval((hidden || xrMode) ? 0 : 1);
    }

    bool closeRequested() const {
        SDL_Event ev{};
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) return true;
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_w && (ev.key.keysym.mod & KMOD_CTRL))
                return true;
        }
        return false;
    }

    ~CityWindow() {
        if (ctx) SDL_GL_DeleteContext(ctx);
        if (window) SDL_DestroyWindow(window);
        if (ctx || window) SDL_Quit();
    }
};

struct CityEye {
    XrSwapchain chain{};
    std::vector<xr_platform::SwapchainImage> images;
    GLuint fbo{}, depth{};
    int w{}, h{};

    void create(XrSession session, const XrViewConfigurationView& view, int64_t format) {
        w = int(view.recommendedImageRectWidth);
        h = int(view.recommendedImageRectHeight);
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        ci.format = format;
        ci.sampleCount = 1;
        ci.width = uint32_t(w);
        ci.height = uint32_t(h);
        ci.faceCount = 1;
        ci.arraySize = 1;
        ci.mipCount = 1;
        CITY_XR_CALL(xrCreateSwapchain(session, &ci, &chain));

        uint32_t count = 0;
        CITY_XR_CALL(xrEnumerateSwapchainImages(chain, 0, &count, nullptr));
        images.resize(count, {xr_platform::imageType});
        CITY_XR_CALL(xrEnumerateSwapchainImages(
            chain, count, &count, reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())));

        glGenFramebuffers(1, &fbo);
        glGenRenderbuffers(1, &depth);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void draw(const CityGL& renderer, const CityRun& run, const XrView& worldView, SDL_Window* mirror) const {
        uint32_t index = 0;
        XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        CITY_XR_CALL(xrAcquireSwapchainImage(chain, &acquire, &index));
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout = XR_INFINITE_DURATION;
        CITY_XR_CALL(xrWaitSwapchainImage(chain, &wait));

        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, images.at(index).image, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Incomplete city stereo eye framebuffer");

        renderer.draw(run, worldView, w, h);

        if (mirror) {
            int dw = 0, dh = 0;
            SDL_GL_GetDrawableSize(mirror, &dw, &dh);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glBlitFramebuffer(0, 0, w, h, 0, 0, dw, dh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glFlush();

        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        CITY_XR_CALL(xrReleaseSwapchainImage(chain, &release));
    }

    void close() {
        if (fbo) { glDeleteFramebuffers(1, &fbo); fbo = 0; }
        if (depth) { glDeleteRenderbuffers(1, &depth); depth = 0; }
        if (chain) { xrDestroySwapchain(chain); chain = XR_NULL_HANDLE; }
    }
};

struct CityXR {
    XrInstance instance{};
    XrSession session{};
    XrActionSet actionSet{};
    XrAction moveAction{};
    XrAction turnAction{};
    XrAction weatherNextAction{};
    XrAction weatherPrevAction{};
    XrAction reseedXAction{};
    XrAction reseedYAction{};
    XrSpace floor{}, head{};
    XrReferenceSpaceCreateInfo baseFloor{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    XrEnvironmentBlendMode blend{};
    std::array<CityEye, 2> eyes{};
    bool running = false;
    bool done = false;
    bool stageFloor = false;
    bool autoBounds = true;
    bool latchedBounds = false;
    XrTime lastTime = 0;
    std::optional<Vec3> prevStageHead;
    float comfortYaw = 0.f;
    bool prevA = false, prevB = false, prevX = false, prevY = false;
    std::vector<XrEventDataReferenceSpaceChangePending> referenceChanges;

    static XrPath makePath(XrInstance inst, const char* text) {
        XrPath p = XR_NULL_PATH;
        CITY_XR_CALL(xrStringToPath(inst, text, &p));
        return p;
    }

    static XrAction createAction(XrActionSet set, XrActionType type, const char* name, const char* localized) {
        XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};
        info.actionType = type;
        std::snprintf(info.actionName, sizeof(info.actionName), "%s", name);
        std::snprintf(info.localizedActionName, sizeof(info.localizedActionName), "%s", localized);
        XrAction act = XR_NULL_HANDLE;
        CITY_XR_CALL(xrCreateAction(set, &info, &act));
        return act;
    }

    std::optional<Playspace> measuredPlayspace() const {
        if (!stageFloor || !instance || !session) return std::nullopt;
        XrExtent2Df size{};
        PFN_xrGetReferenceSpaceBoundsRect query = nullptr;
        if (XR_FAILED(xrGetInstanceProcAddr(instance, "xrGetReferenceSpaceBoundsRect",
                                            reinterpret_cast<PFN_xrVoidFunction*>(&query))) || !query)
            return std::nullopt;
        const auto r = query(session, XR_REFERENCE_SPACE_TYPE_STAGE, &size);
        const Playspace bounds{size.width, size.height};
        if (r == XR_SUCCESS && bounds.valid()) return bounds;
        return std::nullopt;
    }

    void resetTracking() {
        lastTime = 0;
        prevStageHead.reset();
        prevA = prevB = prevX = prevY = false;
    }

    void open(SDL_Window* window, float fallbackHeight) {
        xr_platform::Binding binding(window);
        std::vector<const char*> extensions;
        extensions.reserve(4);
        extensions.push_back(xr_platform::graphicsExtension);
#if defined(__ANDROID__)
        extensions.push_back(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME);
#elif defined(XR_USE_PLATFORM_EGL)
        if (binding.egl) extensions.push_back(XR_MNDX_EGL_ENABLE_EXTENSION_NAME);
#endif
        uint32_t count = 0;
        CITY_XR_CALL(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr));
        std::vector<XrExtensionProperties> available(count, {XR_TYPE_EXTENSION_PROPERTIES});
        CITY_XR_CALL(xrEnumerateInstanceExtensionProperties(nullptr, count, &count, available.data()));
        if (std::any_of(available.begin(), available.end(), [](const auto& ext) {
                return std::strcmp(ext.extensionName, XR_EXT_LOCAL_FLOOR_EXTENSION_NAME) == 0;
            })) {
            extensions.push_back(XR_EXT_LOCAL_FLOOR_EXTENSION_NAME);
        }
        auto enabled = [&](const char* name) {
            return std::any_of(extensions.begin(), extensions.end(), [&](const char* e) {
                return std::strcmp(e, name) == 0;
            });
        };

        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        std::strcpy(ci.applicationInfo.applicationName, "Vesper City");
        ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
#ifdef __ANDROID__
        ci.next = &binding.instance;
#endif
        ci.enabledExtensionCount = uint32_t(extensions.size());
        ci.enabledExtensionNames = extensions.data();
        CITY_XR_CALL(xrCreateInstance(&ci, &instance));

        XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};
        si.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XrSystemId system = XR_NULL_SYSTEM_ID;
        CITY_XR_CALL(xrGetSystem(instance, &si, &system));

        xr_platform::RequirementsFn requirements = nullptr;
        CITY_XR_CALL(xrGetInstanceProcAddr(
            instance, xr_platform::requirementsName, reinterpret_cast<PFN_xrVoidFunction*>(&requirements)));
        xr_platform::Requirements limits{xr_platform::requirementsType};
        CITY_XR_CALL(requirements(instance, system, &limits));
        GLint major = 0, minor = 0;
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &minor);
        if (XR_MAKE_VERSION(major, minor, 0) < limits.minApiVersionSupported)
            throw std::runtime_error("OpenGL/GLES context below OpenXR runtime minimum");

        XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO};
        sci.next = binding.get();
        sci.systemId = system;
        CITY_XR_CALL(xrCreateSession(instance, &sci, &session));

        CITY_XR_CALL(xrEnumerateReferenceSpaces(session, 0, &count, nullptr));
        std::vector<XrReferenceSpaceType> spaces(count);
        CITY_XR_CALL(xrEnumerateReferenceSpaces(session, count, &count, spaces.data()));
        auto supports = [&](XrReferenceSpaceType type) {
            return std::find(spaces.begin(), spaces.end(), type) != spaces.end();
        };

        XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        space.poseInReferenceSpace.orientation.w = 1.f;
        space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
        CITY_XR_CALL(xrCreateReferenceSpace(session, &space, &head));

        if (supports(XR_REFERENCE_SPACE_TYPE_STAGE)) {
            space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
        } else if (enabled(XR_EXT_LOCAL_FLOOR_EXTENSION_NAME) && supports(XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT)) {
            space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT;
        } else {
            space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
            space.poseInReferenceSpace.position.y = -fallbackHeight;
            cityLogInfo("Using LOCAL space with assumed floor " + std::to_string(fallbackHeight) + " m below origin.");
        }
        baseFloor = space;
        stageFloor = (space.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_STAGE);
        CITY_XR_CALL(xrCreateReferenceSpace(session, &space, &floor));

        // Optional comfort controls: left thumbstick walk, right thumbstick turn,
        // A/B cycle weather (MistyDay / RainyStorm / MoonlitNight), X/Y roll fresh city seed.
        XrActionSetCreateInfo asi{XR_TYPE_ACTION_SET_CREATE_INFO};
        std::strcpy(asi.actionSetName, "vesper_city");
        std::strcpy(asi.localizedActionSetName, "Vesper City");
        CITY_XR_CALL(xrCreateActionSet(instance, &asi, &actionSet));

        moveAction        = createAction(actionSet, XR_ACTION_TYPE_VECTOR2F_INPUT, "city_move", "Walk");
        turnAction        = createAction(actionSet, XR_ACTION_TYPE_VECTOR2F_INPUT, "city_turn", "Turn");
        weatherNextAction = createAction(actionSet, XR_ACTION_TYPE_BOOLEAN_INPUT, "city_weather_next", "Next Weather");
        weatherPrevAction = createAction(actionSet, XR_ACTION_TYPE_BOOLEAN_INPUT, "city_weather_prev", "Previous Weather");
        reseedXAction     = createAction(actionSet, XR_ACTION_TYPE_BOOLEAN_INPUT, "city_reseed_x", "Roll City Seed X");
        reseedYAction     = createAction(actionSet, XR_ACTION_TYPE_BOOLEAN_INPUT, "city_reseed_y", "Roll City Seed Y");

        std::array<XrActionSuggestedBinding, 6> bindings{{
            {moveAction,        makePath(instance, "/user/hand/left/input/thumbstick")},
            {turnAction,        makePath(instance, "/user/hand/right/input/thumbstick")},
            {weatherNextAction, makePath(instance, "/user/hand/right/input/a/click")},
            {weatherPrevAction, makePath(instance, "/user/hand/right/input/b/click")},
            {reseedXAction,     makePath(instance, "/user/hand/left/input/x/click")},
            {reseedYAction,     makePath(instance, "/user/hand/left/input/y/click")},
        }};
        XrInteractionProfileSuggestedBinding profile{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        profile.interactionProfile = makePath(instance, "/interaction_profiles/oculus/touch_controller");
        profile.countSuggestedBindings = uint32_t(bindings.size());
        profile.suggestedBindings = bindings.data();
        CITY_XR_CALL(xrSuggestInteractionProfileBindings(instance, &profile));

        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets = 1;
        attach.actionSets = &actionSet;
        CITY_XR_CALL(xrAttachSessionActionSets(session, &attach));

        CITY_XR_CALL(xrEnumerateEnvironmentBlendModes(instance, system, cityStereo, 0, &count, nullptr));
        std::vector<XrEnvironmentBlendMode> blends(count);
        CITY_XR_CALL(xrEnumerateEnvironmentBlendModes(instance, system, cityStereo, count, &count, blends.data()));
        if (blends.empty()) throw std::runtime_error("No OpenXR environment blend mode");
        blend = (std::find(blends.begin(), blends.end(), XR_ENVIRONMENT_BLEND_MODE_OPAQUE) != blends.end())
                    ? XR_ENVIRONMENT_BLEND_MODE_OPAQUE
                    : blends.front();

        CITY_XR_CALL(xrEnumerateSwapchainFormats(session, 0, &count, nullptr));
        std::vector<int64_t> formats(count);
        CITY_XR_CALL(xrEnumerateSwapchainFormats(session, count, &count, formats.data()));
        int64_t format = 0;
        for (auto choice : {GL_RGBA8, GL_SRGB8_ALPHA8}) {
            if (std::find(formats.begin(), formats.end(), choice) != formats.end()) {
                format = choice;
                break;
            }
        }
        if (!format) throw std::runtime_error("OpenXR runtime requires unsupported swapchain format");

        CITY_XR_CALL(xrEnumerateViewConfigurationViews(instance, system, cityStereo, 0, &count, nullptr));
        if (count != eyes.size()) throw std::runtime_error("Expected two OpenXR stereo views");
        std::array<XrViewConfigurationView, 2> viewConfigs{};
        viewConfigs.fill({XR_TYPE_VIEW_CONFIGURATION_VIEW});
        CITY_XR_CALL(xrEnumerateViewConfigurationViews(instance, system, cityStereo, count, &count, viewConfigs.data()));
        for (size_t i = 0; i < eyes.size(); ++i) eyes[i].create(session, viewConfigs[i], format);
    }

    void pollEvents() {
        while (true) {
            XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
            const auto r = xrPollEvent(instance, &event);
            if (r == XR_EVENT_UNAVAILABLE) return;
            CITY_XR_CALL(r);
            if (event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
                const auto& change = reinterpret_cast<const XrEventDataReferenceSpaceChangePending&>(event);
                if (change.referenceSpaceType == baseFloor.referenceSpaceType) referenceChanges.push_back(change);
            } else if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
                done = true;
                return;
            } else if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                state = reinterpret_cast<const XrEventDataSessionStateChanged&>(event).state;
                if (state != XR_SESSION_STATE_FOCUSED) resetTracking();
                if (state == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};
                    begin.primaryViewConfigurationType = cityStereo;
                    CITY_XR_CALL(xrBeginSession(session, &begin));
                    running = true;
                } else if (state == XR_SESSION_STATE_STOPPING) {
                    CITY_XR_CALL(xrEndSession(session));
                    running = false;
                } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) {
                    done = true;
                    return;
                }
            }
        }
    }

    bool readBoolAction(XrAction action) const {
        XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
        info.action = action;
        XrActionStateBoolean st{XR_TYPE_ACTION_STATE_BOOLEAN};
        if (XR_SUCCEEDED(xrGetActionStateBoolean(session, &info, &st)) && st.isActive) {
            return st.currentState == XR_TRUE;
        }
        return false;
    }

    XrVector2f readVec2Action(XrAction action) const {
        XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
        info.action = action;
        XrActionStateVector2f st{XR_TYPE_ACTION_STATE_VECTOR2F};
        if (XR_SUCCEEDED(xrGetActionStateVector2f(session, &info, &st)) && st.isActive) {
            return st.currentState;
        }
        return {0.f, 0.f};
    }

    void maybeSyncPlayspace(CityRun& run) {
        if (!autoBounds) return;
        const auto area = measuredPlayspace();
        if (!area) return;
        const auto cur = run.layout().playspace();
        if (!latchedBounds || std::abs(area->width - cur.width) > 0.05f || std::abs(area->depth - cur.depth) > 0.05f) {
            latchedBounds = true;
            if (std::abs(area->width - cur.width) > 0.02f || std::abs(area->depth - cur.depth) > 0.02f) {
                run.rebuildCity(run.layout().seed(), *area, run.layout().currentIndex());
                prevStageHead.reset();
            }
            std::ostringstream oss;
            oss << "Vesper City Guardian playspace: " << area->width << " x " << area->depth
                << " m (seed " << run.layout().seed() << ")";
            cityLogInfo(oss.str());
        }
    }

    bool frame(CityRun& run, CityGL& renderer, SDL_Window* mirror) {
        XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
        XrFrameState fs{XR_TYPE_FRAME_STATE};
        CITY_XR_CALL(xrWaitFrame(session, &wait, &fs));
        XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
        CITY_XR_CALL(xrBeginFrame(session, &begin));

        const XrTime time = fs.predictedDisplayTime;
        std::array<XrCompositionLayerProjectionView, 2> projectionViews{};
        projectionViews.fill({XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW});
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        layer.space = floor;
        layer.viewCount = uint32_t(projectionViews.size());
        layer.views = projectionViews.data();
        const auto* header = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
        XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
        end.displayTime = time;
        end.environmentBlendMode = blend;

        while (!referenceChanges.empty() && time >= referenceChanges.front().changeTime) {
            referenceChanges.erase(referenceChanges.begin());
            resetTracking();
            latchedBounds = false;
            maybeSyncPlayspace(run);
        }

        if (fs.shouldRender) {
            std::array<XrView, 2> views{};
            views.fill({XR_TYPE_VIEW});
            XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
            locate.space = floor;
            locate.displayTime = time;
            locate.viewConfigurationType = cityStereo;
            XrViewState vs{XR_TYPE_VIEW_STATE};
            uint32_t count = 0;
            CITY_XR_CALL(xrLocateViews(session, &locate, &vs, uint32_t(views.size()), &count, views.data()));

            XrSpaceLocation tracked{XR_TYPE_SPACE_LOCATION};
            CITY_XR_CALL(xrLocateSpace(head, floor, time, &tracked));

            if (count == 2 && (vs.viewStateFlags & cityViewsValid) == cityViewsValid &&
                (tracked.locationFlags & cityPoseValid) == cityPoseValid) {
                const Vec3 stageHead{tracked.pose.position.x, tracked.pose.position.y, tracked.pose.position.z};
                const iron::Quaternion stageHeadQ{
                    tracked.pose.orientation.x, tracked.pose.orientation.y,
                    tracked.pose.orientation.z, tracked.pose.orientation.w
                };

                if (state == XR_SESSION_STATE_FOCUSED) {
                    if (!latchedBounds) maybeSyncPlayspace(run);

                    if (lastTime && (time <= lastTime || time - lastTime > 200000000LL)) {
                        lastTime = 0;
                        prevStageHead.reset();
                    }
                    const float dt = std::clamp(
                        float((lastTime ? (time - lastTime) : fs.predictedDisplayPeriod) * 1.e-9),
                        0.0f, 0.05f);
                    lastTime = time;

                    XrActiveActionSet active{actionSet, XR_NULL_PATH};
                    XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
                    sync.countActiveActionSets = 1;
                    sync.activeActionSets = &active;
                    const XrResult syncStatus = xrSyncActions(session, &sync);
                    CITY_XR_CALL(syncStatus);

                    if (syncStatus == XR_SUCCESS) {
                        const bool btnA = readBoolAction(weatherNextAction);
                        const bool btnB = readBoolAction(weatherPrevAction);
                        const bool btnX = readBoolAction(reseedXAction);
                        const bool btnY = readBoolAction(reseedYAction);

                        if (btnA && !prevA) {
                            const auto nextW = cycleWeatherMode(run.weather(), +1);
                            run.setWeather(nextW);
                            cityLogInfo(std::string("Weather -> ") + outdoorWeatherName(nextW));
                        }
                        if (btnB && !prevB) {
                            const auto prevW = cycleWeatherMode(run.weather(), -1);
                            run.setWeather(prevW);
                            cityLogInfo(std::string("Weather -> ") + outdoorWeatherName(prevW));
                        }
                        if ((btnX && !prevX) || (btnY && !prevY)) {
                            uint32_t nextSeed = dungeon::generateRunSeed();
                            if (nextSeed == run.layout().seed()) nextSeed ^= 0x9e3779b9u;
                            run.rebuildCity(nextSeed, run.layout().playspace(), 0);
                            comfortYaw = 0.f;
                            prevStageHead = stageHead;
                            cityLogInfo("Rolled fresh city seed " + std::to_string(run.layout().seed()) +
                                        " | weather=" + outdoorWeatherName(run.weather()));
                        }
                        prevA = btnA; prevB = btnB; prevX = btnX; prevY = btnY;

                        // Right thumbstick X: smooth comfort yaw turn.
                        const auto turnStick = readVec2Action(turnAction);
                        if (std::abs(turnStick.x) > 0.22f) {
                            comfortYaw = wrapAngle(comfortYaw - turnStick.x * 1.85f * dt);
                        }

                        // Physical Guardian room-scale walking with playspace folding + portal crossings.
                        if (!prevStageHead) {
                            prevStageHead = stageHead;
                            run.stepStage(stageHead);
                        } else {
                            const Vec3 deltaStage{
                                stageHead.x - prevStageHead->x, 0.f, stageHead.z - prevStageHead->z
                            };
                            prevStageHead = stageHead;
                            if (iron::length(deltaStage) < 0.75f) {
                                const float totalYaw = wrapAngle(run.layout().stageYaw() + comfortYaw);
                                const float gx = run.layout().gainX();
                                const float gz = run.layout().gainZ();
                                const Vec3 scaled = (std::abs(comfortYaw) < 1e-4f)
                                    ? Vec3{deltaStage.x * gx, 0.f, deltaStage.z * gz}
                                    : Vec3{deltaStage.x * (0.5f * (gx + gz)), 0.f, deltaStage.z * (0.5f * (gx + gz))};
                                const float c = std::cos(totalYaw), s = std::sin(totalYaw);
                                const Vec3 deltaWorld{
                                    c * scaled.x + s * scaled.z, 0.f, -s * scaled.x + c * scaled.z
                                };
                                if (auto crossed = run.stepWorld(run.layout().feet() + deltaWorld)) {
                                    cityLogInfo("Crossed into district " + std::to_string(crossed->toDistrict) +
                                                ": " + districtName(crossed->toDistrict));
                                }
                            }
                        }

                        // Left thumbstick: optional smooth walk aligned to gaze direction.
                        const auto moveStick = readVec2Action(moveAction);
                        if (std::hypot(moveStick.x, moveStick.y) > 0.15f) {
                            const float totalYaw = wrapAngle(run.layout().stageYaw() + comfortYaw);
                            const auto worldHeadQ = iron::compose(iron::angles(totalYaw), stageHeadQ);
                            Vec3 fwd = iron::rotate(worldHeadQ, {0.f, 0.f, -1.f});
                            fwd.y = 0.f;
                            fwd = (iron::length(fwd) > 1e-4f) ? iron::unit(fwd) : Vec3{0.f, 0.f, -1.f};
                            const Vec3 right{-fwd.z, 0.f, fwd.x};
                            Vec3 moveDir = fwd * moveStick.y + right * moveStick.x;
                            const float len = iron::length(moveDir);
                            if (len > 1.f) moveDir = moveDir * (1.f / len);
                            if (auto crossed = run.stepWorld(run.layout().feet() + moveDir * (2.4f * dt))) {
                                cityLogInfo("Crossed into district " + std::to_string(crossed->toDistrict) +
                                            ": " + districtName(crossed->toDistrict));
                            }
                        }
                    }

                    run.update(dt);
                } else {
                    resetTracking();
                }

                // Upload architecture & live-animated MD3 street props once, shared across both eyes.
                renderer.upload(run);

                const Vec3 feet = run.layout().feet();
                const float totalYaw = wrapAngle(run.layout().stageYaw() + comfortYaw);
                const auto yawQ = iron::angles(totalYaw);

                for (size_t i = 0; i < eyes.size(); ++i) {
                    // Rigid 1:1 natural-scale IPD transform around tracked head so stereo depth is exact.
                    const Vec3 eyeOffsetStage{
                        views[i].pose.position.x - tracked.pose.position.x,
                        views[i].pose.position.y - tracked.pose.position.y,
                        views[i].pose.position.z - tracked.pose.position.z
                    };
                    const Vec3 eyeOffsetWorld = iron::rotate(yawQ, eyeOffsetStage);
                    const iron::Quaternion eyeStageQ{
                        views[i].pose.orientation.x, views[i].pose.orientation.y,
                        views[i].pose.orientation.z, views[i].pose.orientation.w
                    };
                    const auto eyeWorldQ = iron::compose(yawQ, eyeStageQ);

                    XrView worldView = views[i];
                    worldView.pose.position = {
                        feet.x + eyeOffsetWorld.x,
                        feet.y + tracked.pose.position.y + eyeOffsetWorld.y,
                        feet.z + eyeOffsetWorld.z
                    };
                    worldView.pose.orientation = {eyeWorldQ.x, eyeWorldQ.y, eyeWorldQ.z, eyeWorldQ.w};

                    eyes[i].draw(renderer, run, worldView, i == 0 ? mirror : nullptr);

                    auto& pv = projectionViews[i];
                    pv.pose = views[i].pose;
                    pv.fov = views[i].fov;
                    pv.subImage.swapchain = eyes[i].chain;
                    pv.subImage.imageRect.extent = {eyes[i].w, eyes[i].h};
                }
                end.layerCount = 1;
                end.layers = &header;
            } else {
                resetTracking();
            }
        } else {
            resetTracking();
        }

        CITY_XR_CALL(xrEndFrame(session, &end));
        if (end.layerCount && mirror) SDL_GL_SwapWindow(mirror);
        return end.layerCount != 0;
    }

    ~CityXR() {
        for (auto& e : eyes) e.close();
        if (head) xrDestroySpace(head);
        if (floor) xrDestroySpace(floor);
        if (session) xrDestroySession(session);
        if (moveAction) xrDestroyAction(moveAction);
        if (turnAction) xrDestroyAction(turnAction);
        if (weatherNextAction) xrDestroyAction(weatherNextAction);
        if (weatherPrevAction) xrDestroyAction(weatherPrevAction);
        if (reseedXAction) xrDestroyAction(reseedXAction);
        if (reseedYAction) xrDestroyAction(reseedYAction);
        if (actionSet) xrDestroyActionSet(actionSet);
        if (instance) xrDestroyInstance(instance);
    }
};

struct CityOptions {
    fs::path root = ".";
    std::optional<uint32_t> seed;
    Playspace playspace{2.4f, 2.4f};
    bool explicitPlayspace = false;
    int district = 0;
    std::optional<OutdoorWeather> weather;
    double timeSec = 0.0;
    std::optional<float> yawDeg;
    float pitchDeg = 0.f;
    std::optional<std::pair<float, float>> posXZ;
    fs::path shotPath;
    int width = 960;
    int height = 720;
    bool xr = false;
    int frames = 0;
    float localEyeHeight = 1.66f;
};

void printUsage() {
    std::cout
        << "Usage: city_xr [--root DIR] [--seed N] [--playspace W D] [--district 0..4]\n"
        << "               [--weather misty|storm|night] [--time SEC]\n"
        << "               [--yaw DEG] [--pitch DEG] [--pos X Z]\n"
        << "               [--size W H] [--shot OUT.ppm|OUT.png]\n"
        << "               [--xr] [--frames N] [--local-eye-height METRES]\n"
        << "Districts:\n";
    for (int i = 0; i < cityDistrictCount; ++i) {
        std::cout << "  " << i << ": " << districtName(i) << " (" << districtSlug(i) << ")\n";
    }
}

} // namespace

int main(int argc, char** argv) try {
    CityOptions opt{};
#ifdef __ANDROID__
    opt.xr = true;
#endif
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto need = [&](int count) {
            if (i + count >= argc) throw std::invalid_argument("Missing value for " + arg);
        };
        if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        } else if (arg == "--root") {
            need(1); opt.root = argv[++i];
        } else if (arg == "--seed") {
            need(1);
            const unsigned long v = std::stoul(argv[++i]);
            opt.seed = uint32_t(v);
        } else if (arg == "--playspace") {
            need(2);
            opt.playspace.width = std::stof(argv[++i]);
            opt.playspace.depth = std::stof(argv[++i]);
            if (!opt.playspace.valid()) throw std::invalid_argument("Invalid --playspace dimensions");
            opt.explicitPlayspace = true;
        } else if (arg == "--district") {
            need(1);
            opt.district = std::stoi(argv[++i]);
            if (opt.district < 0 || opt.district >= cityDistrictCount)
                throw std::invalid_argument("--district must be 0..4");
        } else if (arg == "--weather") {
            need(1);
            auto w = parseWeather(argv[++i]);
            if (!w) throw std::invalid_argument("--weather must be misty, storm, or night");
            opt.weather = *w;
        } else if (arg == "--time") {
            need(1);
            opt.timeSec = std::stod(argv[++i]);
        } else if (arg == "--yaw") {
            need(1);
            opt.yawDeg = std::stof(argv[++i]);
        } else if (arg == "--pitch") {
            need(1);
            opt.pitchDeg = std::clamp(std::stof(argv[++i]), -80.f, 80.f);
        } else if (arg == "--pos") {
            need(2);
            const float x = std::stof(argv[++i]);
            const float z = std::stof(argv[++i]);
            opt.posXZ = {x, z};
        } else if (arg == "--shot" || arg == "--preview") {
            need(1);
            opt.shotPath = argv[++i];
        } else if (arg == "--size") {
            need(2);
            opt.width = std::clamp(std::stoi(argv[++i]), 160, 3840);
            opt.height = std::clamp(std::stoi(argv[++i]), 120, 2160);
        } else if (arg == "--xr") {
            opt.xr = true;
        } else if (arg == "--frames") {
            need(1);
            opt.frames = std::stoi(argv[++i]);
            if (opt.frames < 1) throw std::invalid_argument("--frames must be positive");
        } else if (arg == "--local-eye-height") {
            need(1);
            opt.localEyeHeight = std::stof(argv[++i]);
            if (!std::isfinite(opt.localEyeHeight) || opt.localEyeHeight < 0.4f || opt.localEyeHeight > 2.5f)
                throw std::invalid_argument("Invalid --local-eye-height");
        } else {
            printUsage();
            return 2;
        }
    }

    const bool headless = !opt.shotPath.empty();
    const bool xrMode = opt.xr && !headless;

    CityWindow win;
    win.open(opt.width, opt.height, headless, xrMode);

    CityGL renderer(opt.root);

    if (xrMode) {
        CityXR xr;
        xr.autoBounds = !opt.explicitPlayspace;
        xr.open(win.window, opt.localEyeHeight);

        Playspace initialArea = opt.playspace;
        if (xr.autoBounds) {
            if (auto measured = xr.measuredPlayspace()) {
                initialArea = *measured;
                xr.latchedBounds = true;
            }
        }

        const uint32_t runSeed = opt.seed.value_or(dungeon::generateRunSeed());
        CityRun run(opt.root, runSeed, initialArea, opt.weather);
        if (opt.posXZ) {
            run.placeAt(opt.district, {opt.posXZ->first, 0.f, opt.posXZ->second});
        } else {
            run.enterDistrict(opt.district);
        }
        run.setTime(opt.timeSec);

        {
            std::ostringstream oss;
            oss << "Vesper City OpenXR started: seed=" << run.layout().seed()
                << " playspace=" << initialArea.width << "x" << initialArea.depth << "m"
                << " district=" << run.layout().currentIndex() << " (" << districtName(run.layout().currentIndex()) << ")"
                << " weather=" << outdoorWeatherName(run.weather())
                << " propsCatalog=" << run.catalog().size()
                << " encounters=" << run.encounterCount();
            cityLogInfo(oss.str());
        }

#ifdef __ANDROID__
        SDL_Window* mirror = nullptr;
#else
        SDL_Window* mirror = win.window;
#endif
        int limit = opt.frames;
        bool exitRequested = false;
        while (!xr.done) {
            if (win.closeRequested() && !exitRequested) {
                if (!xr.running) break;
                CITY_XR_CALL(xrRequestExitSession(xr.session));
                exitRequested = true;
            }
            xr.pollEvents();
            if (xr.running && !xr.done) {
                if (xr.frame(run, renderer, mirror) && limit && --limit == 0) break;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        return 0;
    }

    const uint32_t runSeed = opt.seed.value_or(dungeon::generateRunSeed());
    CityRun run(opt.root, runSeed, opt.playspace, opt.weather);
    if (opt.posXZ) {
        run.placeAt(opt.district, {opt.posXZ->first, 0.f, opt.posXZ->second});
    } else {
        run.enterDistrict(opt.district);
    }
    run.setTime(opt.timeSec);

    float camYawRad = 0.f;
    if (opt.yawDeg) {
        camYawRad = (*opt.yawDeg) * iron::pi / 180.f;
    } else {
        const Vec3 look = run.layout().current().defaultLookDir;
        camYawRad = std::atan2(-look.x, -look.z);
    }
    float camPitchRad = opt.pitchDeg * iron::pi / 180.f;
    constexpr float eyeHeight = 1.58f;

    auto makeView = [&](int w, int h) {
        XrView view{XR_TYPE_VIEW};
        const Vec3 feet = run.layout().feet();
        view.pose.position = {feet.x, feet.y + eyeHeight, feet.z};
        const auto q = iron::angles(camYawRad, camPitchRad);
        view.pose.orientation = {q.x, q.y, q.z, q.w};
        const float aspect = float(std::max(1, w)) / float(std::max(1, h));
        const float vHalf = 0.56f; // ~64 deg vertical FOV
        const float hHalf = std::atan(std::tan(vHalf) * aspect);
        view.fov = {-hHalf, hHalf, vHalf, -vHalf};
        return view;
    };

    if (headless) {
        // Use an explicit offscreen FBO sized to opt.width x opt.height so
        // SDL_VIDEODRIVER=offscreen always captures crisp exact dimensions.
        GLuint fbo = 0, colorTex = 0, depthRb = 0;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenTextures(1, &colorTex);
        glBindTexture(GL_TEXTURE_2D, colorTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, opt.width, opt.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
        glGenRenderbuffers(1, &depthRb);
        glBindRenderbuffer(GL_RENDERBUFFER, depthRb);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, opt.width, opt.height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Incomplete offscreen city_xr framebuffer");

        renderer.upload(run);
        renderer.draw(run, makeView(opt.width, opt.height), opt.width, opt.height);
        glFinish();
        saveFramebuffer(opt.shotPath, opt.width, opt.height);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteRenderbuffers(1, &depthRb);
        glDeleteTextures(1, &colorTex);
        glDeleteFramebuffers(1, &fbo);

        const Vec3 f = run.layout().feet();
        std::cout << "city_xr shot: district=" << run.layout().currentIndex()
                  << " (" << districtName(run.layout().currentIndex()) << ")"
                  << " seed=" << run.layout().seed()
                  << " playspace=" << opt.playspace.width << "x" << opt.playspace.depth
                  << " weather=" << outdoorWeatherName(run.weather())
                  << " flash=" << run.lighting().flash
                  << " pos=(" << f.x << "," << f.y << "," << f.z << ")"
                  << " props=" << run.districtProps(run.layout().currentIndex()).size()
                  << " encounters=" << run.encounterCount()
                  << " -> " << opt.shotPath.string() << "\n";
    } else {
        std::cout << "Vesper Ossuary Gothic City Walkthrough — seed " << run.layout().seed()
                  << " | WASD walk, Q/E or mouse drag look, 1-5 districts, M/R/N weather, Esc quit\n";
        bool running = true;
        bool mouseDrag = false;
        auto lastTick = std::chrono::steady_clock::now();
        while (running) {
            SDL_Event ev{};
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) running = false;
                else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) mouseDrag = true;
                else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) mouseDrag = false;
                else if (ev.type == SDL_MOUSEMOTION && mouseDrag) {
                    camYawRad = wrapAngle(camYawRad - float(ev.motion.xrel) * 0.005f);
                    camPitchRad = std::clamp(camPitchRad - float(ev.motion.yrel) * 0.005f, -1.25f, 1.25f);
                } else if (ev.type == SDL_KEYDOWN) {
                    const auto k = ev.key.keysym.sym;
                    if (k == SDLK_ESCAPE) running = false;
                    else if (k >= SDLK_1 && k <= SDLK_5) {
                        run.enterDistrict(int(k - SDLK_1));
                        const Vec3 look = run.layout().current().defaultLookDir;
                        camYawRad = std::atan2(-look.x, -look.z);
                        std::cout << "District " << run.layout().currentIndex() << ": "
                                  << districtName(run.layout().currentIndex()) << "\n";
                    } else if (k == SDLK_m) run.setWeather(OutdoorWeather::MistyDay);
                    else if (k == SDLK_r) run.setWeather(OutdoorWeather::RainyStorm);
                    else if (k == SDLK_n) run.setWeather(OutdoorWeather::MoonlitNight);
                }
            }
            const auto now = std::chrono::steady_clock::now();
            const float dt = std::min(0.05f, std::chrono::duration<float>(now - lastTick).count());
            lastTick = now;

            const Uint8* keys = SDL_GetKeyboardState(nullptr);
            if (keys[SDL_SCANCODE_Q]) camYawRad = wrapAngle(camYawRad + 1.6f * dt);
            if (keys[SDL_SCANCODE_E]) camYawRad = wrapAngle(camYawRad - 1.6f * dt);
            float fwdInput = (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP] ? 1.f : 0.f) -
                             (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN] ? 1.f : 0.f);
            float strafeInput = (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT] ? 1.f : 0.f) -
                                (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT] ? 1.f : 0.f);
            if (std::abs(fwdInput) > 0.01f || std::abs(strafeInput) > 0.01f) {
                const Vec3 fwd{-std::sin(camYawRad), 0.f, -std::cos(camYawRad)};
                const Vec3 right{std::cos(camYawRad), 0.f, -std::sin(camYawRad)};
                const Vec3 dir = iron::unit(fwd * fwdInput + right * strafeInput);
                const float speed = 2.4f;
                const Vec3 target = run.layout().feet() + dir * (speed * dt);
                if (auto crossed = run.stepWorld(target)) {
                    camYawRad = wrapAngle(camYawRad + crossed->yawDelta);
                    std::cout << "Entered district " << crossed->toDistrict << ": "
                              << districtName(crossed->toDistrict) << "\n";
                }
            }

            run.update(dt);
            renderer.upload(run);
            int dw = opt.width, dh = opt.height;
            SDL_GL_GetDrawableSize(win.window, &dw, &dh);
            renderer.draw(run, makeView(dw, dh), dw, dh);
            SDL_GL_SwapWindow(win.window);
        }
    }

    return 0;
} catch (const std::exception& e) {
    cityLogError(std::string("city_xr error: ") + e.what());
    return 1;
}
