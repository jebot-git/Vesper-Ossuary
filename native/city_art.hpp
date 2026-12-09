// Procedural Sega Saturn / PSX gothic city street architecture, continuous
// multi-hop GateVista street portals, and 3-mode outdoor weather/skyline builder.
// Reuses Vesper Ossuary's masonry::Workshop, dungeon_detail/emission atlases,
// and 360-degree roofscape() skyline with zero combat/encounter elements.
#pragma once

#include "city_layout.hpp"
#include "dungeon_art.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace vesper::city {

using iron::Vec3;
using vr::DungeonFixture;
using vr::DungeonLighting;
using vr::FixtureKind;
using vr::GateVista;
using vr::OutdoorWeather;

struct CityArt {
    iron::WorldMesh mesh;          // [0..outdoorSkyStart): solid street architecture; [outdoorSkyStart..end): 360 sky/roofscape/weather
    iron::WorldMesh beyond;        // Adjacent multi-hop street geometry visible through GateVistas
    iron::WorldMesh volumetric;    // Active district volumetric lightbeams (streetlamps, sconces, portal, chest dais)
    iron::WorldMesh beyondVolumetric; // Adjacent multi-hop volumetric lightbeams clipped beyond GateVistas
    size_t outdoorSkyStart = 0;
    OutdoorWeather weather = OutdoorWeather::MoonlitNight;
    std::vector<DungeonFixture> fixtures;
    std::vector<GateVista> vistas;
};

namespace art_detail {

using namespace vesper::vr::masonry;

// World-space adapter over masonry::Workshop. Workshop({0,0,0}, {0,0,1}) uses
// right = {-1,0,0}, so passing raw world points would mirror X -> -X. Converting
// every world point/direction through Workshop::local() guarantees exact identity
// (world(local(p)) == p) for all geometry, arches, windows, lanterns, and fixtures.
class WorldBuilder {
    Workshop w_;
    Vec3 P(Vec3 p) const noexcept { return w_.local(p); }
    Vec3 V(Vec3 v) const noexcept { return {-v.x, v.y, v.z}; }
public:
    WorldBuilder() : w_({0, 0, 0}, {0, 0, 1}) {}
    void tiledQuad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Paint m, float metres) {
        w_.tiledQuad(P(a), P(b), P(c), P(d), m, metres);
    }
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Paint m) {
        w_.quad(P(a), P(b), P(c), P(d), m);
    }
    void tri(Vec3 a, Vec3 b, Vec3 c, Paint m) {
        w_.tri(P(a), P(b), P(c), m);
    }
    void block(Vec3 c, Vec3 half, Paint m, float tileMetres = 0.f) {
        w_.block(P(c), half, m, tileMetres);
    }
    void shaft(Vec3 a, Vec3 b, float r1, float r2, Paint m, int sides = 8) {
        w_.shaft(P(a), P(b), r1, r2, m, sides);
    }
    void rod(Vec3 a, Vec3 b, float r, Paint m) {
        w_.rod(P(a), P(b), r, m);
    }
    void hoop(Vec3 o, Vec3 x, Vec3 y, float r, float width, Paint m, int n = 20) {
        w_.hoop(P(o), V(x), V(y), r, width, m, n);
    }
    void arch(Vec3 center, Vec3 axis, float width, float spring, float rise, float rim, Paint surround,
              bool spandrel = false, float wallTop = 0.f, const Paint* masonry = nullptr, float wallTileM = 1.f) {
        w_.arch(P(center), V(axis), width, spring, rise, rim, surround, spandrel, wallTop, masonry, wallTileM);
    }
    void window(Vec3 o, Vec3 x, Vec3 inward, float width, float h, Paint frame, Paint glass, bool actualLight) {
        w_.window(P(o), V(x), V(inward), width, h, frame, glass, actualLight);
    }
    void lantern(Vec3 foot, FixtureKind kind, float h, bool burn) {
        w_.lantern(P(foot), kind, h, burn);
    }
    void fixture(FixtureKind kind, Vec3 p, Vec3 dir) {
        w_.fixture(kind, P(p), V(dir));
    }
    void volumetricHalo(Vec3 center, Vec3 radii, Vec3 col, float materialTag = 14.f) {
        w_.volumetricHalo(P(center), radii, col, materialTag);
    }
    void volumetricHalo(Vec3 center, float radius, Vec3 col, float materialTag = 14.f) {
        w_.volumetricHalo(P(center), radius, col, materialTag);
    }
    void volumetricCone(Vec3 top, Vec3 bottom, float rTop, float rBot, Vec3 col,
                        float materialTag = 15.f, int sides = 12) {
        w_.volumetricCone(P(top), P(bottom), rTop, rBot, col, materialTag, sides);
    }
    void volumetricPortalColumn(Vec3 baseCenter, Vec3 outward, float halfWidth, float height,
                                Vec3 primaryCol, Vec3 goldCol) {
        w_.volumetricPortalColumn(P(baseCenter), V(outward), halfWidth, height, primaryCol, goldCol);
    }
    static Vec3 archPoint(Vec3 center, Vec3 axis, float width, float spring, float rise, float t) {
        const float q = 0.5f + 0.5f * std::abs(t);
        return center + axis * (width * 0.5f * t) +
               up * (spring + rise * std::sqrt(std::max(0.f, 1.f - q * q)) / 0.8660254f);
    }
    vr::DungeonArt take() { return w_.take(); }
};

struct CityPalette {
    Paint cobble;
    Paint curb;
    Paint lowerStone;
    Paint upperPlaster;
    Paint timber;
    Paint slateRoof;
    Paint darkIron;
    Paint brassTrim;
    Paint oxblood;
    Paint verdigris;
    Paint windowGlow;
    Paint windowAlt;
    Paint parapetCap;
};

inline CityPalette paletteFor(DistrictKind kind, OutdoorWeather weather) noexcept {
    const bool isMisty = (weather == OutdoorWeather::MistyDay);
    const bool isStorm = (weather == OutdoorWeather::RainyStorm);
    const Paint amberWin = isMisty ? Paint{Slate, {.28f, .33f, .38f}, true}
                                   : isStorm ? Paint{Lozenge, {.92f, .64f, .28f}, true}
                                             : Paint{Lozenge, {.98f, .76f, .38f}, true};
    const Paint tealWin = isMisty ? Paint{Slate, {.26f, .34f, .38f}, true}
                                  : isStorm ? Paint{Lozenge, {.34f, .80f, .74f}, true}
                                            : Paint{Lozenge, {.38f, .88f, .80f}, true};
    const Paint roseWin = isMisty ? Paint{Slate, {.34f, .28f, .32f}, true}
                                  : Paint{Lancet, {.90f, .40f, .32f}, true};

    CityPalette p{};
    p.cobble     = {Slate,    isMisty ? Vec3{.44f, .45f, .47f} : isStorm ? Vec3{.28f, .31f, .36f} : Vec3{.32f, .34f, .39f}};
    p.curb       = {Ashlar,   isMisty ? Vec3{.58f, .57f, .54f} : Vec3{.46f, .44f, .42f}};
    p.lowerStone = {Ashlar,   isMisty ? Vec3{.54f, .52f, .49f} : Vec3{.42f, .39f, .38f}};
    p.upperPlaster={Marble,   isMisty ? Vec3{.66f, .64f, .58f} : Vec3{.52f, .48f, .42f}};
    p.timber     = {Oak,      {.25f, .14f, .09f}};
    p.slateRoof  = {Slate,    isMisty ? Vec3{.28f, .32f, .37f} : Vec3{.16f, .19f, .25f}};
    p.darkIron   = {Iron,     {.17f, .19f, .22f}};
    p.brassTrim  = {Copper,   {.66f, .42f, .16f}};
    p.oxblood    = {Linen,    {.48f, .11f, .13f}};
    p.verdigris  = {Copper,   {.22f, .44f, .38f}};
    p.parapetCap = {Ashlar,   isMisty ? Vec3{.64f, .63f, .60f} : Vec3{.54f, .51f, .48f}};
    p.windowGlow = amberWin;
    p.windowAlt  = tealWin;

    switch (kind) {
        case DistrictKind::HighStreet:
            p.cobble = {Brick, isMisty ? Vec3{.46f, .42f, .40f} : Vec3{.34f, .31f, .33f}};
            break;
        case DistrictKind::VaultedAlley:
            p.cobble     = {Slate,  isMisty ? Vec3{.38f, .41f, .43f} : Vec3{.24f, .28f, .32f}};
            p.lowerStone = {Brick,  isMisty ? Vec3{.44f, .38f, .36f} : Vec3{.31f, .25f, .25f}};
            p.windowGlow = tealWin;
            p.windowAlt  = amberWin;
            break;
        case DistrictKind::CisternPlaza:
            p.cobble     = {Tilework, isMisty ? Vec3{.54f, .53f, .50f} : Vec3{.40f, .39f, .38f}};
            p.lowerStone = {Ashlar,   isMisty ? Vec3{.58f, .57f, .54f} : Vec3{.46f, .44f, .43f}};
            p.windowGlow = amberWin;
            p.windowAlt  = roseWin;
            break;
        case DistrictKind::MourningViaduct:
            p.cobble     = {Ashlar, isMisty ? Vec3{.52f, .52f, .53f} : Vec3{.38f, .39f, .42f}};
            p.lowerStone = {Ashlar, isMisty ? Vec3{.50f, .50f, .52f} : Vec3{.37f, .38f, .42f}};
            p.windowGlow = tealWin;
            break;
        case DistrictKind::OssuaryGate:
            p.cobble     = {Inlay,  isMisty ? Vec3{.48f, .46f, .47f} : Vec3{.35f, .32f, .36f}};
            p.lowerStone = {Ashlar, isMisty ? Vec3{.52f, .50f, .50f} : Vec3{.39f, .36f, .38f}};
            p.windowGlow = roseWin;
            p.windowAlt  = amberWin;
            break;
    }
    return p;
}

inline void emitStreetFloors(WorldBuilder& w, const CityDistrict& d, const CityPalette& pal) {
    const auto& floorList = d.visualFloors.empty() ? d.room.floors : d.visualFloors;
    for (const auto& r : floorList) {
        if (r.surface == Surface::Stairs) {
            const bool slopeAlongX = std::abs(r.slopeX) > std::abs(r.slopeZ);
            const int steps = 6;
            if (!slopeAlongX) {
                const float dz = (r.maxZ - r.minZ) / float(steps);
                for (int i = 0; i < steps; ++i) {
                    const float z0 = r.minZ + float(i) * dz;
                    const float z1 = z0 + dz;
                    const float y0 = r.height(0.f, z0);
                    const float y1 = r.height(0.f, z1);
                    const float yTop = std::max(y0, y1);
                    const float yBot = std::min(y0, y1);
                    w.tiledQuad({r.minX, yTop, z0}, {r.maxX, yTop, z0},
                                {r.maxX, yTop, z1}, {r.minX, yTop, z1}, pal.curb, 1.0f);
                    const float zRiser = (y0 < y1) ? z0 : z1;
                    if (y0 < y1) {
                        w.tiledQuad({r.minX, yBot, zRiser}, {r.maxX, yBot, zRiser},
                                    {r.maxX, yTop, zRiser}, {r.minX, yTop, zRiser}, pal.lowerStone, 0.9f);
                    } else {
                        w.tiledQuad({r.maxX, yBot, zRiser}, {r.minX, yBot, zRiser},
                                    {r.minX, yTop, zRiser}, {r.maxX, yTop, zRiser}, pal.lowerStone, 0.9f);
                    }
                    // Seal each discrete stair tread's outer left/right step cheek down into the skirt.
                    const float yBase = yBot - 0.12f;
                    w.tiledQuad({r.minX, yBase, z0}, {r.minX, yBase, z1},
                                {r.minX, yTop, z1}, {r.minX, yTop, z0}, pal.lowerStone, 0.9f);
                    w.tiledQuad({r.maxX, yBase, z1}, {r.maxX, yBase, z0},
                                {r.maxX, yTop, z0}, {r.maxX, yTop, z1}, pal.lowerStone, 0.9f);
                }
                const float yMinZ = r.height(0.f, r.minZ), yMaxZ = r.height(0.f, r.maxZ);
                w.tiledQuad({r.minX, -4.6f, r.minZ}, {r.minX, -4.6f, r.maxZ},
                            {r.minX, yMaxZ, r.maxZ}, {r.minX, yMinZ, r.minZ}, pal.lowerStone, 1.4f);
                w.tiledQuad({r.maxX, -4.6f, r.maxZ}, {r.maxX, -4.6f, r.minZ},
                            {r.maxX, yMinZ, r.minZ}, {r.maxX, yMaxZ, r.maxZ}, pal.lowerStone, 1.4f);
            } else {
                const float dx = (r.maxX - r.minX) / float(steps);
                for (int i = 0; i < steps; ++i) {
                    const float x0 = r.minX + float(i) * dx;
                    const float x1 = x0 + dx;
                    const float y0 = r.height(x0, 0.f);
                    const float y1 = r.height(x1, 0.f);
                    const float yTop = std::max(y0, y1);
                    const float yBot = std::min(y0, y1);
                    w.tiledQuad({x0, yTop, r.minZ}, {x1, yTop, r.minZ},
                                {x1, yTop, r.maxZ}, {x0, yTop, r.maxZ}, pal.curb, 1.0f);
                    const float xRiser = (y0 < y1) ? x0 : x1;
                    if (y0 < y1) {
                        w.tiledQuad({xRiser, yBot, r.maxZ}, {xRiser, yBot, r.minZ},
                                    {xRiser, yTop, r.minZ}, {xRiser, yTop, r.maxZ}, pal.lowerStone, 0.9f);
                    } else {
                        w.tiledQuad({xRiser, yBot, r.minZ}, {xRiser, yBot, r.maxZ},
                                    {xRiser, yTop, r.maxZ}, {xRiser, yTop, r.minZ}, pal.lowerStone, 0.9f);
                    }
                    // Seal each discrete stair tread's outer side cheek down into the skirt.
                    const float yBase = yBot - 0.12f;
                    w.tiledQuad({x0, yBase, r.minZ}, {x1, yBase, r.minZ},
                                {x1, yTop, r.minZ}, {x0, yTop, r.minZ}, pal.lowerStone, 0.9f);
                    w.tiledQuad({x1, yBase, r.maxZ}, {x0, yBase, r.maxZ},
                                {x0, yTop, r.maxZ}, {x1, yTop, r.maxZ}, pal.lowerStone, 0.9f);
                }
                const float yMinX = r.height(r.minX, 0.f), yMaxX = r.height(r.maxX, 0.f);
                w.tiledQuad({r.minX, -4.6f, r.minZ}, {r.maxX, -4.6f, r.minZ},
                            {r.maxX, yMaxX, r.minZ}, {r.minX, yMinX, r.minZ}, pal.lowerStone, 1.4f);
                w.tiledQuad({r.maxX, -4.6f, r.maxZ}, {r.minX, -4.6f, r.maxZ},
                            {r.minX, yMinX, r.maxZ}, {r.maxX, yMaxX, r.maxZ}, pal.lowerStone, 1.4f);
            }
        } else {
            const float y = r.base;
            const bool isSidewalk = (r.surface == Surface::Stone && y > 0.04f);
            const Paint& p = (r.surface == Surface::Bridge || isSidewalk) ? pal.curb : pal.cobble;
            const int sx = std::max(1, int(std::ceil((r.maxX - r.minX) / 1.15f)));
            const int sz = std::max(1, int(std::ceil((r.maxZ - r.minZ) / 1.15f)));
            for (int ix = 0; ix < sx; ++ix) {
                const float x0 = r.minX + (r.maxX - r.minX) * float(ix) / float(sx);
                const float x1 = r.minX + (r.maxX - r.minX) * float(ix + 1) / float(sx);
                for (int iz = 0; iz < sz; ++iz) {
                    const float z0 = r.minZ + (r.maxZ - r.minZ) * float(iz) / float(sz);
                    const float z1 = r.minZ + (r.maxZ - r.minZ) * float(iz + 1) / float(sz);
                    w.tiledQuad({x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}, p, 1.15f);
                }
            }
            if (r.surface == Surface::Bridge) {
                const float cx = 0.5f * (r.minX + r.maxX);
                const float cz = 0.5f * (r.minZ + r.maxZ);
                const float halfW = 0.5f * (r.maxX - r.minX);
                const float halfD = 0.5f * (r.maxZ - r.minZ);
                // Deep masonry bridge flanks & massive viaduct piers descending into the mist.
                w.tiledQuad({r.minX, y - 0.55f, r.minZ}, {r.minX, y - 0.55f, r.maxZ},
                            {r.minX, y, r.maxZ}, {r.minX, y, r.minZ}, pal.lowerStone, 1.4f);
                w.tiledQuad({r.maxX, y - 0.55f, r.maxZ}, {r.maxX, y - 0.55f, r.minZ},
                            {r.maxX, y, r.minZ}, {r.maxX, y, r.maxZ}, pal.lowerStone, 1.4f);
                w.tiledQuad({r.minX, y - 0.55f, r.minZ}, {r.maxX, y - 0.55f, r.minZ},
                            {r.maxX, y, r.minZ}, {r.minX, y, r.minZ}, pal.lowerStone, 1.4f);
                w.tiledQuad({r.maxX, y - 0.55f, r.maxZ}, {r.minX, y - 0.55f, r.maxZ},
                            {r.minX, y, r.maxZ}, {r.maxX, y, r.maxZ}, pal.lowerStone, 1.4f);
                w.block({cx, -2.5f, cz}, {std::max(0.18f, halfW - 0.05f), 2.45f, std::max(0.18f, halfD - 0.05f)},
                        pal.lowerStone, 1.5f);
            }
        }
    }

    // Crisp 8 cm raised granite kerb risers separating the walkable street from
    // decorative outer sidewalks, plaza fountain courts, and forecourt aprons
    // (overlapping 2 cm below cobbles & 6 mm into sidewalk tops for zero grazing cracks).
    for (const auto& ce : d.curbEdges) {
        w.tiledQuad(ce.a - up * 0.02f, ce.b - up * 0.02f,
                    ce.b + up * 0.086f, ce.a + up * 0.086f, pal.parapetCap, 0.85f);
    }

    // Cistern Plaza sculpted octagonal stone fountain dais on the raised fountain court.
    if (d.kind == DistrictKind::CisternPlaza && d.hasFountainCourt) {
        const Vec3 fc = d.fountainCenter;
        const float yDais = fc.y + 0.015f;
        const float rOuter = std::min(0.68f, d.sidewalkDepth * 0.44f);
        const float rInner = rOuter * 0.78f;
        constexpr int sides = 8;
        for (int i = 0; i < sides; ++i) {
            const float a0 = 2.f * pi * float(i) / sides;
            const float a1 = 2.f * pi * float(i + 1) / sides;
            const Vec3 p0{fc.x + std::cos(a0) * rOuter, yDais, fc.z + std::sin(a0) * rOuter};
            const Vec3 p1{fc.x + std::cos(a1) * rOuter, yDais, fc.z + std::sin(a1) * rOuter};
            const Vec3 q0{fc.x + std::cos(a0) * rInner, yDais, fc.z + std::sin(a0) * rInner};
            const Vec3 q1{fc.x + std::cos(a1) * rInner, yDais, fc.z + std::sin(a1) * rInner};
            w.quad(p0, p1, q1, q0, pal.parapetCap);
        }
    }

    // Subtle ashlar stone paving runner down the walkable spine of High Street & Ossuary Gate Forecourt.
    if (d.kind == DistrictKind::HighStreet || d.kind == DistrictKind::OssuaryGate) {
        const Paint runner{Ashlar, d.kind == DistrictKind::OssuaryGate ? Vec3{.46f, .40f, .42f} : Vec3{.48f, .45f, .43f}};
        const float uMid = (d.kind == DistrictKind::HighStreet) ? (0.48f * d.playHalfU) : (-0.48f * d.playHalfU);
        const float rw = std::min(0.20f, d.playHalfU * 0.30f);
        const float v0 = (d.kind == DistrictKind::HighStreet) ? 0.06f : (-d.playHalfV + 0.08f);
        const float v1 = d.playHalfV - 0.08f;
        const Vec3 a = d.canonicalToWorld(uMid - rw, v0, 0.008f);
        const Vec3 b = d.canonicalToWorld(uMid + rw, v0, 0.008f);
        const Vec3 c = d.canonicalToWorld(uMid + rw, v1, 0.008f);
        const Vec3 e = d.canonicalToWorld(uMid - rw, v1, 0.008f);
        w.tiledQuad(a, b, c, e, runner, 1.15f);
    }
}

inline float sharedGateClearance(const CityLayout& layout, int fromIdx, int toIdx) noexcept {
    const float a = layout.district(fromIdx).archClearance;
    if (toIdx < 0 || toIdx >= cityDistrictCount) return a;
    return std::min(a, layout.district(toIdx).archClearance);
}

inline bool pointTouchesOpenGate(const CityDistrict& d, Vec3 pt) noexcept {
    auto check = [&](const Gate& g, bool isEntry) -> bool {
        if (g.destination < 0) return false;
        const Vec3 out = iron::unit(isEntry ? (g.forward * -1.f) : g.forward, {0, 0, -1});
        const Vec3 right{-out.z, 0.f, out.x};
        for (float s : {-1.f, 1.f}) {
            const Vec3 jamb = g.center + right * (s * g.halfWidth);
            if (std::hypot(pt.x - jamb.x, pt.z - jamb.z) < 0.035f) return true;
        }
        return false;
    };
    if (check(d.room.entry, true) || check(d.room.exit, false)) return true;
    return d.room.branch && check(*d.room.branch, false);
}

// Emit a solid 6-sided 3D sloped stone coping beam along a parapet run (zero paper-thin slits!).
inline void emitSolidCopingBeam(WorldBuilder& w, Vec3 a0, Vec3 b0, Vec3 inward, Vec3 outward,
                                float yBotOff, float yTopOff, float inOverhang, float outExtent, Paint cap) {
    const Vec3 aInBot  = a0 + inward * inOverhang + up * yBotOff;
    const Vec3 bInBot  = b0 + inward * inOverhang + up * yBotOff;
    const Vec3 aInTop  = a0 + inward * inOverhang + up * yTopOff;
    const Vec3 bInTop  = b0 + inward * inOverhang + up * yTopOff;
    const Vec3 aOutBot = a0 + outward * outExtent + up * yBotOff;
    const Vec3 bOutBot = b0 + outward * outExtent + up * yBotOff;
    const Vec3 aOutTop = a0 + outward * outExtent + up * yTopOff;
    const Vec3 bOutTop = b0 + outward * outExtent + up * yTopOff;
    // Top, underside soffit, inner fascia, outer fascia, and both end caps.
    w.tiledQuad(aInTop, bInTop, bOutTop, aOutTop, cap, 0.85f);
    w.tiledQuad(bInBot, aInBot, aOutBot, bOutBot, cap, 0.85f);
    w.tiledQuad(aInBot, bInBot, bInTop, aInTop, cap, 0.85f);
    w.tiledQuad(bOutBot, aOutBot, aOutTop, bOutTop, cap, 0.85f);
    w.tiledQuad(aOutBot, aInBot, aInTop, aOutTop, cap, 0.85f);
    w.tiledQuad(bInBot, bOutBot, bOutTop, bInTop, cap, 0.85f);
}

// Emit a rich multi-story gothic street facade (plinth, ashlar ground story,
// shop/cathedral windows, overhanging timbered upper story, slate gable eave)
// along a solid visual WallEdge.
inline void emitStreetFacade(WorldBuilder& w, const CityLayout& layout, const CityDistrict& d,
                             const WallEdge& edge, const std::vector<WallEdge>& allEdges,
                             const CityPalette& pal, uint32_t seed, int edgeIdx, bool addLights) {
    const Vec3 ab = edge.b - edge.a;
    const float len = std::hypot(ab.x, ab.z);
    if (len < 0.04f) return;
    const Vec3 along{ab.x / len, 0.f, ab.z / len};
    const Vec3 inward = iron::unit({-(edge.b.z - edge.a.z), 0.f, edge.b.x - edge.a.x});
    const Vec3 outward = inward * -1.f;

    // On Mourning Viaduct:
    //  - The West portal-side wall linking G23 and G34 rises as a unified gothic gatehouse wall
    //    flush with both stone archways (zero awkward narrow sky slot between the two towers!).
    //  - The East, North, and South overlook flanks remain low 0.80 m carved stone parapets with
    //    solid 6-sided 3D coping slabs and unified monolithic corner piers overlooking the 360-deg skyline!
    if (d.kind == DistrictKind::MourningViaduct) {
        const Vec3 westPortalInward = d.canonicalDirToWorld(1.f, 0.f);
        const bool isWestGatehouseWall = iron::dot(inward, westPortalInward) > 0.9f;
        const float thick = 0.22f;

        if (isWestGatehouseWall) {
            const float cEntry = sharedGateClearance(layout, d.index, d.room.entry.destination);
            const float cExit  = sharedGateClearance(layout, d.index, d.room.exit.destination);
            const float gateTop = std::max(cEntry, cExit) + 1.05f;
            const float baseY = std::min(edge.a.y, edge.b.y) - 0.25f;
            const float extA = pointTouchesOpenGate(d, edge.a) ? 0.0f : 0.02f;
            const float extB = pointTouchesOpenGate(d, edge.b) ? 0.0f : 0.02f;
            const Vec3 a0{edge.a.x - along.x * extA, baseY, edge.a.z - along.z * extA};
            const Vec3 b0{edge.b.x + along.x * extB, baseY, edge.b.z + along.z * extB};
            const Vec3 aTop{a0.x, gateTop, a0.z}, bTop{b0.x, gateTop, b0.z};
            const Vec3 aOut = a0 + outward * thick, bOut = b0 + outward * thick;
            const Vec3 aOutTop = aTop + outward * thick, bOutTop = bTop + outward * thick;
            // Inner & outer ashlar faces + end caps + solid 3D coping cap.
            w.tiledQuad(a0, b0, bTop, aTop, pal.lowerStone, 1.15f);
            w.tiledQuad(bOut, aOut, aOutTop, bOutTop, pal.lowerStone, 1.15f);
            w.tiledQuad(aOut, a0, aTop, aOutTop, pal.lowerStone, 1.15f);
            w.tiledQuad(b0, bOut, bOutTop, bTop, pal.lowerStone, 1.15f);
            // Moulded mid-height string-course & solid 3D parapet crest coping.
            emitSolidCopingBeam(w, {a0.x, 0.f, a0.z}, {b0.x, 0.f, b0.z}, inward, outward,
                                2.10f, 2.20f, 0.03f, thick + 0.03f, pal.parapetCap);
            emitSolidCopingBeam(w, {a0.x, 0.f, a0.z}, {b0.x, 0.f, b0.z}, inward, outward,
                                gateTop - 0.02f, gateTop + 0.09f, 0.04f, thick + 0.04f, pal.parapetCap);
            // Recessed arched gothic lancet window centered on the gatehouse wall if wide enough.
            if (len >= 0.72f) {
                const Vec3 mid{(edge.a.x + edge.b.x) * 0.5f, std::max(edge.a.y, edge.b.y) + 1.08f,
                               (edge.a.z + edge.b.z) * 0.5f};
                w.window(mid + inward * 0.055f, along, inward, std::min(0.46f, len * 0.42f), 1.10f,
                         pal.curb, pal.windowGlow, false);
            }
            return;
        }

        const float paraH = 0.80f;
        const bool aGate = pointTouchesOpenGate(d, edge.a);
        const bool bGate = pointTouchesOpenGate(d, edge.b);
        auto hasPerpNeighbor = [&](Vec3 pt) -> bool {
            for (const auto& o : allEdges) {
                if (&o == &edge) continue;
                const Vec3 od = o.b - o.a;
                const float olen = std::hypot(od.x, od.z);
                if (olen < 0.04f) continue;
                const Vec3 oAlong{od.x / olen, 0.f, od.z / olen};
                if (std::abs(iron::dot(along, oAlong)) > 0.2f) continue;
                if (std::hypot(pt.x - o.a.x, pt.z - o.a.z) < 0.02f ||
                    std::hypot(pt.x - o.b.x, pt.z - o.b.z) < 0.02f) return true;
            }
            return false;
        };
        const bool aCorner = !aGate && hasPerpNeighbor(edge.a);
        const bool bCorner = !bGate && hasPerpNeighbor(edge.b);
        const float extA = aGate ? 0.06f : (aCorner ? thick * 0.5f : 0.01f);
        const float extB = bGate ? 0.06f : (bCorner ? thick * 0.5f : 0.01f);
        const float slope = (edge.b.y - edge.a.y) / len;
        const Vec3 a0{edge.a.x - along.x * extA, edge.a.y - slope * extA, edge.a.z - along.z * extA};
        const Vec3 b0{edge.b.x + along.x * extB, edge.b.y + slope * extB, edge.b.z + along.z * extB};
        const Vec3 aBot = a0 - up * 0.25f, bBot = b0 - up * 0.25f;
        const Vec3 aTop = a0 + up * paraH, bTop = b0 + up * paraH;
        const Vec3 aOutBot = aBot + outward * thick, bOutBot = bBot + outward * thick;
        const Vec3 aOutTop = aTop + outward * thick, bOutTop = bTop + outward * thick;

        // Solid parapet wall inner, outer, bottom, and end-cap faces.
        w.tiledQuad(aBot, bBot, bTop, aTop, pal.lowerStone, 1.0f);
        w.tiledQuad(bOutBot, aOutBot, aOutTop, bOutTop, pal.lowerStone, 1.0f);
        w.tiledQuad(aOutBot, aBot, aTop, aOutTop, pal.lowerStone, 1.0f);
        w.tiledQuad(bBot, bOutBot, bOutTop, bTop, pal.lowerStone, 1.0f);
        // Solid 6-sided 3D coping stone slab (fixed +inward overhang, zero slot under coping!).
        emitSolidCopingBeam(w, a0, b0, inward, outward, paraH - 0.015f, paraH + 0.055f,
                            0.025f, thick + 0.030f, pal.parapetCap);

        // Intermediate buttress piers along long parapet runs (corner piers are emitted once
        // monolithically at exact corner intersections in buildDistrictSolid; zero double caps!).
        const int piers = std::max(1, int(std::floor(len / 1.15f)));
        for (int i = 1; i < piers; ++i) {
            const float t = float(i) / float(piers);
            const Vec3 p = edge.a + (edge.b - edge.a) * t + outward * (thick * 0.5f);
            const float shaftBot = p.y - 0.35f;
            const float shaftTop = p.y + paraH + 0.10f;
            w.block({p.x, 0.5f * (shaftBot + shaftTop), p.z},
                    {0.13f, 0.5f * (shaftTop - shaftBot), 0.13f}, pal.lowerStone, 0.9f);
            w.block(p + up * (paraH + 0.13f), {0.16f, 0.05f, 0.16f}, pal.parapetCap, 0.7f);
            if (addLights && i == piers / 2 && len > 0.75f && (edgeIdx % 2 == 0)) {
                w.lantern(p + up * (paraH + 0.18f), FixtureKind::Gas, 0.68f, true);
            }
        }
        if (addLights && piers == 1 && len > 0.75f && (edgeIdx % 2 == 0)) {
            const Vec3 p = (edge.a + edge.b) * 0.5f + outward * (thick * 0.5f);
            w.lantern(p + up * (paraH + 0.06f), FixtureKind::Gas, 0.68f, true);
        }
        return;
    }

    const bool suppressPortalWall =
        d.hasOssuaryPortal &&
        iron::dot(inward, d.ossuaryPortalInward) > 0.9f &&
        std::abs(iron::dot(edge.a - d.ossuaryPortalCenter, d.ossuaryPortalInward)) < 0.15f;

    const float baseY = std::min(edge.a.y, edge.b.y);
    const float wallH = d.facadeHeight;
    const float groundH = 2.80f;
    const float overhang = (d.kind == DistrictKind::HighStreet || d.kind == DistrictKind::VaultedAlley) ? 0.14f : 0.08f;
    const float wallDepth = 0.55f;

    const Vec3 aBase{edge.a.x, baseY, edge.a.z};
    const Vec3 bBase{edge.b.x, baseY, edge.b.z};
    const Vec3 aMid = aBase + up * groundH;
    const Vec3 bMid = bBase + up * groundH;
    const Vec3 aTop = aBase + up * wallH;
    const Vec3 bTop = bBase + up * wallH;
    const Vec3 jetty = inward * overhang;

    // On the Ossuary Gate Forecourt outer facade, leave the central monumental
    // dungeon portal completely open along ANY axis (+X/-X/+Z/-Z), overlapping 2 cm
    // behind the stone arch surround & watchtowers for zero flank seam!
    if (suppressPortalWall) {
        const float portalCut = std::max(0.10f, d.ossuaryPortalHalfWidth - 0.02f);
        const float centerAlong = iron::dot(d.ossuaryPortalCenter - aBase, along);
        auto emitFlank = [&](float t0, float t1) {
            if (t1 - t0 < 0.06f) return;
            const Vec3 p0 = aBase + along * t0;
            const Vec3 p1 = aBase + along * t1;
            w.tiledQuad(p0 - up * 0.05f, p1 - up * 0.05f, p1 + up * 0.42f, p0 + up * 0.42f, pal.curb, 1.0f);
            w.tiledQuad(p0 + up * 0.42f, p1 + up * 0.42f, p1 + up * wallH, p0 + up * wallH, pal.lowerStone, 1.35f);
            w.tiledQuad(p0 + up * wallH + inward * 0.16f, p1 + up * wallH + inward * 0.16f,
                        p1 + up * (wallH + 1.4f) + outward * wallDepth, p0 + up * (wallH + 1.4f) + outward * wallDepth,
                        pal.slateRoof, 1.35f);
        };
        emitFlank(0.f, std::min(len, centerAlong - portalCut));
        emitFlank(std::max(0.f, centerAlong + portalCut), len);
        return;
    }

    // Ground floor ashlar masonry + raised granite plinth course (extended 5 cm below floor/curb for watertight base).
    const Vec3 aPlinth = aBase + up * 0.42f;
    const Vec3 bPlinth = bBase + up * 0.42f;
    w.tiledQuad(aBase - up * 0.05f, bBase - up * 0.05f, bPlinth, aPlinth, pal.curb, 1.0f);
    w.tiledQuad(aPlinth, bPlinth, bMid, aMid, pal.lowerStone, 1.35f);

    // Upper overhanging timbered / ashlar story (inset cleanly from L-corners to prevent Z-fighting).
    const float cornerTrim = std::min(0.03f, len * 0.08f);
    const Vec3 aJetBot = aMid + along * cornerTrim + jetty;
    const Vec3 bJetBot = bMid - along * cornerTrim + jetty;
    const Vec3 aJetTop = aTop + along * cornerTrim + jetty;
    const Vec3 bJetTop = bTop - along * cornerTrim + jetty;
    w.tiledQuad(aMid + along * cornerTrim, bMid - along * cornerTrim, bJetBot, aJetBot, pal.timber, 1.0f);
    const Paint& upperWall = (d.kind == DistrictKind::HighStreet) ? pal.upperPlaster : pal.lowerStone;
    w.tiledQuad(aJetBot, bJetBot, bJetTop, aJetTop, upperWall, 1.45f);
    w.tiledQuad(aMid, bMid, bTop, aTop, pal.lowerStone, 1.45f);

    // Dark oak jetty beam & cornice trim.
    w.rod(aJetBot + up * 0.06f, bJetBot + up * 0.06f, 0.07f, pal.timber);
    w.rod(aJetTop - up * 0.06f, bJetTop - up * 0.06f, 0.08f, pal.timber);

    // Steeply pitched slate roof overhang.
    const float roofH = 1.60f + float(edgeIdx % 2) * 0.24f;
    const Vec3 eaveA = aJetTop + inward * 0.18f - up * 0.10f;
    const Vec3 eaveB = bJetTop + inward * 0.18f - up * 0.10f;
    const Vec3 ridgeA = aTop + along * cornerTrim + outward * (wallDepth * 1.4f) + up * roofH;
    const Vec3 ridgeB = bTop - along * cornerTrim + outward * (wallDepth * 1.4f) + up * roofH;
    w.tiledQuad(eaveA, eaveB, ridgeB, ridgeA, pal.slateRoof, 1.35f);

    // Side returns inset slightly so perpendicular L-corners never coplanar Z-fight.
    const float retInset = std::min(0.025f, len * 0.05f);
    const Vec3 aRet = aBase + along * retInset + outward * 0.025f;
    const Vec3 bRet = bBase - along * retInset + outward * 0.025f;
    const Vec3 aBack = aBase + along * retInset + outward * wallDepth;
    const Vec3 bBack = bBase - along * retInset + outward * wallDepth;
    w.tiledQuad(aBack, aRet, aRet + up * wallH, aBack + up * wallH, pal.lowerStone, 1.4f);
    w.tiledQuad(bRet, bBack, bBack + up * wallH, bRet + up * wallH, pal.lowerStone, 1.4f);

    // Architectural bay division: vertical stone pilasters / timber posts + glowing gothic windows.
    const int bays = std::max(1, int(std::floor(len / 1.45f)));
    for (int i = 0; i <= bays; ++i) {
        const float t = float(i) / float(bays);
        const Vec3 p = aBase + along * (len * t);
        if ((i == 0 || i == bays) && pointTouchesOpenGate(d, p)) continue;
        w.rod(p + inward * 0.025f, p + up * groundH + inward * 0.025f, 0.065f, pal.curb);
        w.rod(p + up * groundH + jetty + inward * 0.02f, p + up * wallH + jetty + inward * 0.02f, 0.058f, pal.timber);
    }

    for (int i = 0; i < bays; ++i) {
        const float t = (float(i) + 0.5f) / float(bays);
        const float bayW = len / float(bays);
        if (bayW < 0.72f) continue;
        const Vec3 mid = aBase + along * (len * t);

        const uint32_t h = cityHash(seed, uint32_t(d.index * 131 + edgeIdx * 31 + i * 7));
        const Paint& winCol = (h % 3 == 0) ? pal.windowAlt : pal.windowGlow;

        const float gw = std::min(0.78f, bayW * 0.48f);
        const float gh = (d.kind == DistrictKind::CisternPlaza) ? 1.50f : 1.14f;
        const float sillY = (d.kind == DistrictKind::CisternPlaza) ? 0.80f : 1.02f;
        const Vec3 winFoot = mid + up * sillY + inward * 0.080f;
        if (d.kind == DistrictKind::HighStreet && (h % 3 == 1) && bayW >= 0.95f) {
            const float dw = std::min(0.76f, bayW * 0.44f);
            const Vec3 dFoot = mid + inward * 0.055f;
            w.arch(dFoot, along, dw, 1.62f, 0.36f, 0.075f, pal.curb);
            w.quad(dFoot - along * (dw * 0.5f) - inward * 0.025f,
                   dFoot + along * (dw * 0.5f) - inward * 0.025f,
                   dFoot + along * (dw * 0.5f) + up * 1.62f - inward * 0.025f,
                   dFoot - along * (dw * 0.5f) + up * 1.62f - inward * 0.025f, pal.timber);
            w.tri(dFoot - along * (dw * 0.44f) + up * 1.62f,
                  dFoot + along * (dw * 0.44f) + up * 1.62f,
                  dFoot + up * 1.94f, winCol);
        } else {
            w.window(winFoot, along, inward, gw, gh, pal.curb, winCol, false);
        }

        if (wallH > 4.5f) {
            const float uw = std::min(0.70f, bayW * 0.42f);
            const float uh = 1.22f;
            const Vec3 uFoot = mid + up * (groundH + 0.68f) + jetty + inward * 0.080f;
            const Paint& uGlow = ((h >> 3) % 4 == 0) ? Paint{Slate, {.18f, .22f, .28f}, true} : winCol;
            w.window(uFoot, along, inward, uw, uh, pal.timber, uGlow, false);
            if (d.kind == DistrictKind::HighStreet) {
                w.rod(mid - along * (bayW * 0.45f) + up * (groundH + 0.10f) + jetty + inward * 0.025f,
                      mid - along * (uw * 0.55f) + up * (groundH + 1.12f) + jetty + inward * 0.025f,
                      0.036f, pal.timber);
                w.rod(mid + along * (bayW * 0.45f) + up * (groundH + 0.10f) + jetty + inward * 0.025f,
                      mid + along * (uw * 0.55f) + up * (groundH + 1.12f) + jetty + inward * 0.025f,
                      0.036f, pal.timber);
            }
        }

        // Wall-mounted gothic streetlamp sconce casting real light onto the cobblestones.
        if (addLights && i == bays / 2 && len > 1.15f && (h % 2 == 0 || edgeIdx < 3)) {
            const Vec3 mount = mid + up * 2.52f + inward * 0.04f;
            const Vec3 tip = mount + inward * 0.34f;
            w.rod(mount, tip, 0.024f, pal.darkIron);
            w.rod(mount - up * 0.30f, tip - inward * 0.08f, 0.020f, pal.darkIron);
            const FixtureKind fk = (d.kind == DistrictKind::VaultedAlley || d.kind == DistrictKind::MourningViaduct)
                                       ? FixtureKind::Gas
                                       : FixtureKind::Sconce;
            const Paint glow{Lancet, fk == FixtureKind::Gas ? Vec3{.36f, .92f, .78f} : Vec3{1.f, .76f, .36f}, true};
            w.shaft(tip - up * 0.25f, tip - up * 0.04f, 0.075f, 0.095f, glow, 6);
            w.shaft(tip - up * 0.04f, tip + up * 0.06f, 0.12f, 0.02f, pal.darkIron, 6);
            w.fixture(fk, tip - up * 0.14f, iron::unit(inward - up * 0.65f));
            const Vec3 haloCol = (fk == FixtureKind::Gas) ? Vec3{.36f, .94f, .80f} : Vec3{1.0f, .82f, .46f};
            w.volumetricHalo(tip - up * 0.145f, 0.24f, haloCol * 0.92f);
        }
    }
}

// Emit a solid pointed gothic stone street archway framing every open Gate strictly
// on the CURRENT DISTRICT'S side of the portal plane (depth in [-depthThick, +0.002 m])
// so vistaPass==1 NEVER discards piers, capitals, or intrados soffits, and both sides of
// every reciprocal portal share the exact same arch clearance & profile seamlessly at z=0.
inline void emitStreetArchway(WorldBuilder& w, const CityLayout& layout, const CityDistrict& d,
                              const Gate& gate, bool isEntry, const std::vector<WallEdge>& facadeEdges,
                              const CityPalette& pal, bool addLight) {
    if (gate.destination < 0) return;
    const Vec3 out = iron::unit(isEntry ? (gate.forward * -1.f) : gate.forward, {0, 0, -1});
    const Vec3 right{-out.z, 0.f, out.x};
    const bool alongX = std::abs(out.x) > 0.5f;
    const float hw = gate.halfWidth;
    const float clearH = sharedGateClearance(layout, d.index, gate.destination);
    const float spring = clearH * 0.74f;
    const float rise = clearH - spring;
    const bool isViaduct = (d.kind == DistrictKind::MourningViaduct);
    const float wallTop = isViaduct ? (clearH + 1.05f) : std::max(d.facadeHeight, clearH + 1.55f);
    // Depth stays strictly in [-depthThick, +0.002f] (< 0.003f vista discard plane):
    // 0.052 m on each side forms a solid 0.104 m double-sided stone archway across z=0
    // while fitting cleanly inside tight 1.40x2.20 m corners with zero perpendicular poke-through!
    const float depthThick = 0.052f;
    const float zFront = -depthThick;
    const float zBack  = 0.0015f;
    const Vec3 c = gate.center;

    // Measure available continuous wall length outward from each jamb so piers fit tight
    // L-corners flush to the perpendicular wall without poking past into an adjacent gate.
    auto availWall = [&](float s) -> float {
        const Vec3 jamb = c + right * (s * hw);
        const Vec3 dir = right * s;
        float best = 0.f;
        for (const auto& e : facadeEdges) {
            const Vec3 eb = e.b - e.a;
            const float elen = std::hypot(eb.x, eb.z);
            if (elen < 0.01f) continue;
            const Vec3 eDir{eb.x / elen, 0.f, eb.z / elen};
            if (std::abs(iron::dot(eDir, dir)) < 0.95f) continue;
            if (std::hypot(e.a.x - jamb.x, e.a.z - jamb.z) < 0.025f && iron::dot(eDir, dir) > 0.95f)
                best = std::max(best, elen);
            else if (std::hypot(e.b.x - jamb.x, e.b.z - jamb.z) < 0.025f && iron::dot(eDir, dir) < -0.95f)
                best = std::max(best, elen);
        }
        return best;
    };
    const float leftW  = isViaduct ? std::clamp(availWall(-1.f), 0.12f, 0.22f)
                                   : std::clamp(availWall(-1.f), 0.03f, 0.14f);
    const float rightW = isViaduct ? std::clamp(availWall(1.f),  0.12f, 0.22f)
                                   : std::clamp(availWall(1.f),  0.03f, 0.14f);
    const float rim = isViaduct ? 0.10f : std::min(0.09f, std::max(0.03f, std::min(leftW, rightW)));

    // Front (inward) and back (portal-plane flush) pointed arch faces with full-height spandrels.
    w.arch(c + out * zFront, right, hw * 2.f, spring, rise, rim, pal.curb, true, wallTop, &pal.lowerStone, 1.10f);
    w.arch(c + out * zBack,  right, hw * 2.f, spring, rise, rim, pal.curb, true, wallTop, &pal.lowerStone, 1.10f);

    // Solid flanking stone jamb piers & capitals strictly inside [-depthThick - 0.006, +0.002f].
    const float zMid = 0.5f * (zFront - 0.006f + zBack);
    const float zHalf = 0.5f * (zBack - (zFront - 0.006f));
    const float pierBot = -0.06f;
    const float pierH = wallTop - pierBot;
    for (float s : {-1.f, 1.f}) {
        const float wSide = (s < 0.f) ? leftW : rightW;
        const float halfW = 0.5f * wSide;
        const Vec3 pierBase = c + right * (s * (hw + halfW)) + out * zMid;
        const Vec3 pierHalf = alongX ? Vec3{zHalf, pierH * 0.5f, halfW}
                                     : Vec3{halfW, pierH * 0.5f, zHalf};
        w.block(pierBase + up * (pierBot + pierH * 0.5f), pierHalf, pal.lowerStone, 1.0f);
        // Moulded spring abacus capital & crest coping capped flush to corner width (zero overhang into sky!).
        const float capW = std::min(halfW + 0.015f, wSide * 0.55f);
        const Vec3 capHalf = alongX ? Vec3{zHalf + 0.012f, 0.055f, capW}
                                    : Vec3{capW, 0.055f, zHalf + 0.012f};
        w.block(pierBase + up * spring, capHalf, pal.parapetCap, 0.8f);
        if (isViaduct) {
            const Vec3 topHalf = alongX ? Vec3{zHalf + 0.025f, 0.08f, capW + 0.01f}
                                        : Vec3{capW + 0.01f, 0.08f, zHalf + 0.025f};
            w.block(pierBase + up * (wallTop + 0.06f), topHalf, pal.parapetCap, 0.8f);
        }
    }

    // Continuous vertical inner jamb reveals (y in [-0.04, spring]) + curved intrados soffit
    // spanning from zFront to zBack so grazing doorway views NEVER see any open jamb slit!
    for (float s : {-1.f, 1.f}) {
        const Vec3 jF = c + right * (s * hw) + out * zFront;
        const Vec3 jB = c + right * (s * hw) + out * zBack;
        if (s < 0.f) {
            w.tiledQuad(jF - up * 0.04f, jB - up * 0.04f, jB + up * spring, jF + up * spring, pal.curb, 0.85f);
        } else {
            w.tiledQuad(jB - up * 0.04f, jF - up * 0.04f, jF + up * spring, jB + up * spring, pal.curb, 0.85f);
        }
    }
    for (int i = 0; i < 12; ++i) {
        const float t0 = -1.f + float(i) / 6.f;
        const float t1 = -1.f + float(i + 1) / 6.f;
        const Vec3 p0 = WorldBuilder::archPoint(c + out * zFront, right, hw * 2.f, spring, rise, t0);
        const Vec3 p1 = WorldBuilder::archPoint(c + out * zFront, right, hw * 2.f, spring, rise, t1);
        const Vec3 q0 = p0 + out * (zBack - zFront);
        const Vec3 q1 = p1 + out * (zBack - zFront);
        w.tiledQuad(p0, p1, q1, q0, pal.curb, 0.85f);
    }

    // Solid top stone coping across the archway crown (and slate eave continuation on enclosed facades).
    const Vec3 topL = c - right * (hw + leftW) + up * wallTop;
    const Vec3 topR = c + right * (hw + rightW) + up * wallTop;
    w.tiledQuad(topL + out * zFront, topR + out * zFront, topR + out * zBack, topL + out * zBack, pal.parapetCap, 1.0f);
    if (!isViaduct) {
        const Vec3 eaveL = topL + out * (zFront - 0.16f) - up * 0.08f;
        const Vec3 eaveR = topR + out * (zFront - 0.16f) - up * 0.08f;
        const Vec3 ridgeL = topL + out * (zBack + 0.01f) + up * 1.40f;
        const Vec3 ridgeR = topR + out * (zBack + 0.01f) + up * 1.40f;
        w.tiledQuad(eaveL, eaveR, ridgeR, ridgeL, pal.slateRoof, 1.35f);
    }

    if (addLight) {
        // Keep the suspended keystone lantern and its radial glow halo strictly on the
        // current district's side of the portal plane (visible halo r*0.88 <= 0.203 m,
        // anchored at z = -0.212 m -> max z = -0.009 m < +0.003 m discard) so neither
        // the glass cage nor its halo ever clips against vistaPass == 1.
        const Vec3 anchor = c + up * (clearH - 0.06f) + out * zFront;
        const Vec3 key = c + up * (clearH - 0.06f) + out * (zFront - 0.16f);
        const Vec3 lamp = key - up * 0.22f;
        w.rod(anchor, key, 0.014f, pal.darkIron);
        w.rod(key, lamp + up * 0.06f, 0.015f, pal.darkIron);
        const Paint glow{Lancet, {.98f, .74f, .34f}, true};
        w.shaft(lamp - up * 0.09f, lamp + up * 0.05f, 0.06f, 0.08f, glow, 6);
        w.fixture(FixtureKind::Sconce, lamp, {0, -1, 0});
        w.volumetricHalo(lamp - up * 0.02f, 0.23f, Vec3{1.0f, .82f, .44f} * 0.92f);
    }
}

// Emit ONE unified monolithic corner pier per perpendicular parapet L-corner on Mourning Viaduct
// (completely eliminating double-offset stepped corner caps and corner slits!).
inline void emitViaductCornerPiers(WorldBuilder& w, const CityDistrict& d,
                                   const std::vector<WallEdge>& edges, const CityPalette& pal) {
    if (d.kind != DistrictKind::MourningViaduct) return;
    const float paraH = 0.80f;
    const float thick = 0.22f;
    const Vec3 westPortalInward = d.canonicalDirToWorld(1.f, 0.f);
    struct CornerInfo { Vec3 pt; Vec3 outSum; };
    std::vector<CornerInfo> corners;
    for (size_t i = 0; i < edges.size(); ++i) {
        const auto& e0 = edges[i];
        const Vec3 d0 = e0.b - e0.a;
        const float l0 = std::hypot(d0.x, d0.z);
        if (l0 < 0.04f) continue;
        const Vec3 in0 = iron::unit({-(e0.b.z - e0.a.z), 0.f, e0.b.x - e0.a.x});
        if (iron::dot(in0, westPortalInward) > 0.9f) continue;
        const Vec3 out0 = in0 * -1.f;
        for (size_t j = i + 1; j < edges.size(); ++j) {
            const auto& e1 = edges[j];
            const Vec3 d1 = e1.b - e1.a;
            const float l1 = std::hypot(d1.x, d1.z);
            if (l1 < 0.04f) continue;
            const Vec3 in1 = iron::unit({-(e1.b.z - e1.a.z), 0.f, e1.b.x - e1.a.x});
            if (iron::dot(in1, westPortalInward) > 0.9f) continue;
            if (std::abs(iron::dot(in0, in1)) > 0.2f) continue;
            const Vec3 out1 = in1 * -1.f;
            for (const Vec3 p0 : {e0.a, e0.b}) {
                for (const Vec3 p1 : {e1.a, e1.b}) {
                    if (std::hypot(p0.x - p1.x, p0.z - p1.z) < 0.02f && !pointTouchesOpenGate(d, p0)) {
                        const Vec3 pt{0.5f * (p0.x + p1.x), std::min(p0.y, p1.y), 0.5f * (p0.z + p1.z)};
                        bool dup = false;
                        for (const auto& c : corners) {
                            if (std::hypot(c.pt.x - pt.x, c.pt.z - pt.z) < 0.05f) { dup = true; break; }
                        }
                        if (!dup) corners.push_back({pt, out0 + out1});
                    }
                }
            }
        }
    }
    for (const auto& c : corners) {
        const Vec3 center = c.pt + c.outSum * (thick * 0.5f);
        const float botY = c.pt.y - 0.35f;
        const float topY = c.pt.y + paraH + 0.11f;
        w.block({center.x, 0.5f * (botY + topY), center.z},
                {thick * 0.62f, 0.5f * (topY - botY), thick * 0.62f}, pal.lowerStone, 0.9f);
        w.block({center.x, topY + 0.03f, center.z},
                {thick * 0.76f, 0.055f, thick * 0.76f}, pal.parapetCap, 0.7f);
    }
}

// Overhead stone flying arches and timbered skybridge spanning the Narrow Vaulted Alleyway.
// Seated strictly on District 1's side (u >= 0.056 m) and cleanly above the G12 portal arch
// crown (y >= 2.62 m) so zero arch jambs or spandrels ever intersect or sliver across G12.
inline void emitAlleyOverheadArches(WorldBuilder& w, const CityDistrict& d, const CityPalette& pal) {
    const float hu = d.playHalfU;
    const float hv = d.playHalfV;
    const float sw = d.sidewalkDepth;
    const float uMin = 0.056f; // Flush with inside face of G12 stone archway (u = 0.052 m)
    const float rim = 0.12f;
    const float uLeftInner = uMin + rim;
    const float uRightInner = hu + sw - 0.04f;
    const float spanU = std::max(0.45f, uRightInner - uLeftInner);
    const float uCenter = 0.5f * (uLeftInner + uRightInner);
    const float baseY = d.archClearance + 0.18f; // Strictly above G12 arch clearance (2.52 m)
    const float spring = 0.10f;
    const float rise = 0.60f;
    const float wallTopRel = std::max(spring + rise + 0.25f, 4.05f - baseY);
    const Vec3 axisU = d.canonicalDirToWorld(1.f, 0.f);
    const Vec3 axisV = d.canonicalDirToWorld(0.f, 1.f);
    const bool spanAlongX = std::abs(axisU.x) > 0.5f;

    for (float frac : {0.30f, 0.68f}) {
        const float v = std::min(-0.22f, -hv * frac);
        const Vec3 mid = d.canonicalToWorld(uCenter, v, baseY);
        w.arch(mid - axisV * 0.14f, axisU, spanU, spring, rise, rim, pal.curb, true, wallTopRel, &pal.lowerStone, 1.05f);
        w.arch(mid + axisV * 0.14f, axisU, spanU, spring, rise, rim, pal.curb, true, wallTopRel, &pal.lowerStone, 1.05f);
        for (int i = 0; i < 12; ++i) {
            const float t0 = -1.f + float(i) / 6.f;
            const float t1 = -1.f + float(i + 1) / 6.f;
            const Vec3 p0 = WorldBuilder::archPoint(mid - axisV * 0.14f, axisU, spanU, spring, rise, t0);
            const Vec3 p1 = WorldBuilder::archPoint(mid - axisV * 0.14f, axisU, spanU, spring, rise, t1);
            w.tiledQuad(p0, p1, p1 + axisV * 0.28f, p0 + axisV * 0.28f, pal.curb, 0.85f);
        }
        // Solid stone corbel console anchoring the West flying-arch springer above the G12 crown.
        const Vec3 corbelPos = d.canonicalToWorld(uMin + rim * 0.52f, v, baseY - 0.02f);
        const Vec3 corbelHalf = spanAlongX ? Vec3{rim * 0.52f, 0.06f, 0.155f}
                                           : Vec3{0.155f, 0.06f, rim * 0.52f};
        w.block(corbelPos, corbelHalf, pal.parapetCap, 0.7f);

        // Timbered enclosed skybridge gallery atop the deeper flying arch (strictly u >= uMin).
        if (frac > 0.5f) {
            const float bridgeU0 = uMin;
            const float bridgeU1 = hu + sw + 0.08f;
            const float bridgeHalfU = 0.5f * (bridgeU1 - bridgeU0);
            const Vec3 bridgeMid = d.canonicalToWorld(0.5f * (bridgeU0 + bridgeU1), v, 0.f);
            const Vec3 boxHalf = spanAlongX ? Vec3{bridgeHalfU, 0.68f, 0.44f}
                                            : Vec3{0.44f, 0.68f, bridgeHalfU};
            const Vec3 roofHalf = spanAlongX ? Vec3{bridgeHalfU, 0.12f, 0.52f}
                                             : Vec3{0.52f, 0.12f, bridgeHalfU};
            w.block(bridgeMid + up * 4.72f, boxHalf, pal.upperPlaster, 1.2f);
            w.block(bridgeMid + up * 5.48f, roofHalf, pal.slateRoof, 1.1f);
            for (float sV : {-0.46f, 0.46f}) {
                const Vec3 wMid = bridgeMid + axisV * sV + up * 4.72f;
                w.quad(wMid - axisU * 0.24f - up * 0.28f, wMid + axisU * 0.24f - up * 0.28f,
                       wMid + axisU * 0.24f + up * 0.28f, wMid - axisU * 0.24f + up * 0.28f, pal.windowGlow);
            }
        }
    }
}

// Emit clean carved Roman numeral glyph strokes (I..VIII) on a floor gate tablet.
inline void emitRomanNumeralGlyph(WorldBuilder& w, Vec3 center, Vec3 right, Vec3 normal,
                                  int floorIndex, float halfW, float halfH, Paint paint) {
    // Pattern strings for Floors 1..8 (indices 0..7): I, II, III, IV, V, VI, VII, VIII.
    static constexpr std::array<const char*, 8> numerals{"I", "II", "III", "IV", "V", "VI", "VII", "VIII"};
    const char* s = numerals[size_t(std::clamp(floorIndex, 0, 7))];
    int len = 0;
    while (s[len] != '\0') ++len;
    const float cellW = (2.f * halfW) / float(std::max(1, len));
    const float strokeR = std::clamp(cellW * 0.14f, 0.0055f, 0.0095f);
    const Vec3 face = center + normal * 0.008f;
    for (int i = 0; i < len; ++i) {
        const float cx = -halfW + cellW * (float(i) + 0.5f);
        const Vec3 mid = face + right * cx;
        if (s[i] == 'I') {
            w.rod(mid - up * halfH, mid + up * halfH, strokeR, paint);
            w.rod(mid - right * (cellW * 0.24f) + up * halfH, mid + right * (cellW * 0.24f) + up * halfH, strokeR * 0.75f, paint);
            w.rod(mid - right * (cellW * 0.24f) - up * halfH, mid + right * (cellW * 0.24f) - up * halfH, strokeR * 0.75f, paint);
        } else if (s[i] == 'V') {
            const float vw = cellW * 0.34f;
            w.rod(mid - right * vw + up * halfH, mid - up * halfH, strokeR, paint);
            w.rod(mid + right * vw + up * halfH, mid - up * halfH, strokeR, paint);
        }
    }
}

// Monumental Vesper Ossuary Dungeon Portal & diegetic Floor Gate Alcoves (I..VIII)
// anchoring District 4 (Ossuary Gate Forecourt), oriented cleanly along ANY
// horizontal inward direction (+X, -X, +Z, -Z).
inline void emitOssuaryDungeonPortal(WorldBuilder& w, const CityDistrict& d, const CityPalette& pal,
                                     bool addLights, uint8_t unlockedFloorMask = 0x01u, int selectedFloor = 0) {
    if (!d.hasOssuaryPortal) return;
    const Vec3 c = d.ossuaryPortalCenter;
    const Vec3 in = iron::unit(d.ossuaryPortalInward, {0, 0, 1});
    const Vec3 right{-in.z, 0.f, in.x};
    const bool inAlongX = std::abs(in.x) > 0.5f;
    const float hw = d.ossuaryPortalHalfWidth;
    const float spring = 2.48f, rise = 1.15f;
    const float gateTop = 5.35f;

    const Vec3 back = c - in * 1.85f;
    const Paint voidDark{Slate, {.024f, .028f, .038f}};
    const Paint tunnelStone{Ashlar, {.11f, .11f, .13f}};
    const Paint deepGlow{Lozenge, {.32f, .86f, .78f}, true};
    const Paint portalGold{Gilt, {1.0f, .84f, .42f}, true};
    const float tunnelH = gateTop + 0.15f;

    // Fully enclosed dark recessed dungeon portal tunnel (zero sky leak above the arch!).
    w.tiledQuad(c - right * hw, c + right * hw, back + right * hw, back - right * hw, pal.cobble, 1.1f);
    w.tiledQuad(back - right * (hw + 0.25f), back + right * (hw + 0.25f),
                back + right * (hw + 0.25f) + up * tunnelH, back - right * (hw + 0.25f) + up * tunnelH, voidDark, 1.2f);
    w.tiledQuad(c - right * hw, back - right * hw, back - right * hw + up * tunnelH, c - right * hw + up * tunnelH, tunnelStone, 1.2f);
    w.tiledQuad(back + right * hw, c + right * hw, c + right * hw + up * tunnelH, back + right * hw + up * tunnelH, tunnelStone, 1.2f);
    const float capY = spring + rise + 0.12f;
    w.tiledQuad(c - right * (hw + 0.25f) + up * capY, c + right * (hw + 0.25f) + up * capY,
                back + right * (hw + 0.25f) + up * capY, back - right * (hw + 0.25f) + up * capY, voidDark, 1.2f);
    w.tiledQuad(c - right * (hw + 0.45f) + up * gateTop + in * 0.08f,
                c + right * (hw + 0.45f) + up * gateTop + in * 0.08f,
                back + right * (hw + 0.45f) + up * gateTop,
                back - right * (hw + 0.45f) + up * gateTop, pal.parapetCap, 1.1f);

    // Beckoning luminous ossuary portal veil deep inside the dungeon archway.
    const float portalW = std::max(0.32f, hw * 0.64f);
    w.quad(back - right * portalW + up * 0.35f + in * 0.08f,
           back + right * portalW + up * 0.35f + in * 0.08f,
           back + right * portalW + up * 2.30f + in * 0.08f,
           back - right * portalW + up * 2.30f + in * 0.08f, deepGlow);
    w.hoop(back + up * 1.48f + in * 0.12f, right, up, std::min(0.46f, portalW * 0.78f), 0.055f, portalGold, 16);

    // Double-stepped gothic stone archivolt & solid intrados soffit.
    w.arch(c + in * 0.06f, right, hw * 2.f, spring, rise, 0.20f, pal.parapetCap, true, gateTop, &pal.lowerStone, 1.15f);
    w.arch(c - in * 0.34f, right, hw * 1.82f, spring - 0.08f, rise - 0.08f, 0.16f, pal.curb, true, gateTop, &pal.lowerStone, 1.15f);
    for (int i = 0; i < 12; ++i) {
        const float t0 = -1.f + float(i) / 6.f;
        const float t1 = -1.f + float(i + 1) / 6.f;
        const Vec3 p0 = WorldBuilder::archPoint(c + in * 0.06f, right, hw * 2.f, spring, rise, t0);
        const Vec3 p1 = WorldBuilder::archPoint(c + in * 0.06f, right, hw * 2.f, spring, rise, t1);
        w.tiledQuad(p0, p1, p1 - in * 0.42f, p0 - in * 0.42f, pal.curb, 0.9f);
    }

    // Heavy raised wrought-iron portcullis teeth & lattice hanging in the upper arch.
    const float portBot = 2.20f;
    for (int i = -4; i <= 4; ++i) {
        const float x = float(i) * (hw * 0.21f);
        const float topY = WorldBuilder::archPoint(c, right, hw * 1.9f, spring, rise, x / hw).y;
        w.rod(c + right * x + up * portBot - in * 0.14f,
              c + right * x + up * topY - in * 0.14f, 0.025f, pal.darkIron);
        w.shaft(c + right * x + up * portBot - in * 0.14f,
                c + right * x + up * (portBot - 0.18f) - in * 0.14f, 0.030f, 0.0f, pal.darkIron, 4);
    }
    for (float barY : {portBot + 0.06f, portBot + 0.54f, portBot + 1.02f}) {
        w.rod(c - right * (hw * 0.92f) + up * barY - in * 0.14f,
              c + right * (hw * 0.92f) + up * barY - in * 0.14f, 0.030f, pal.darkIron);
    }

    // Twin monumental flanking stone gatehouse watch-towers with steep slate spires.
    const Vec3 towHalf = inAlongX ? Vec3{0.58f, 3.4f, 0.54f} : Vec3{0.54f, 3.4f, 0.58f};
    const Vec3 capHalf = inAlongX ? Vec3{0.66f, 0.18f, 0.62f} : Vec3{0.62f, 0.18f, 0.66f};
    for (float s : {-1.f, 1.f}) {
        const Vec3 towerBase = c + right * (s * (hw + 0.52f)) - in * 0.26f;
        w.block(towerBase + up * 3.4f, towHalf, pal.lowerStone, 1.3f);
        w.block(towerBase + up * 6.95f, capHalf, pal.parapetCap, 0.9f);
        w.shaft(towerBase + up * 7.12f, towerBase + up * 9.75f, 0.66f, 0.04f, pal.slateRoof, 6);
        w.shaft(towerBase + up * 9.75f, towerBase + up * 10.25f, 0.055f, 0.0f, pal.brassTrim, 4);

        const Vec3 slit = towerBase + in * 0.60f + up * 4.20f;
        w.quad(slit - right * 0.13f - up * 0.58f, slit + right * 0.13f - up * 0.58f,
               slit + right * 0.13f + up * 0.58f, slit - right * 0.13f + up * 0.58f, pal.windowGlow);
        const Vec3 ban = towerBase + in * 0.62f + up * 2.50f;
        w.quad(ban - right * 0.24f - up * 0.90f, ban + right * 0.24f - up * 0.90f,
               ban + right * 0.24f + up * 0.60f, ban - right * 0.24f + up * 0.60f, pal.oxblood);
        w.rod(ban - right * 0.30f + up * 0.62f, ban + right * 0.30f + up * 0.62f, 0.030f, pal.brassTrim);

        // Twin glowing bronze sanctuary braziers seated on the raised forecourt apron.
        const Vec3 braz = c + right * (s * (hw + 0.22f)) + in * 0.34f;
        w.shaft(braz, braz + up * 0.88f, 0.19f, 0.14f, pal.curb, 6);
        w.shaft(braz + up * 0.88f, braz + up * 1.12f, 0.14f, 0.23f, pal.darkIron, 6);
        const Paint emberGlow{Copper, {1.0f, .44f, .10f}, true};
        w.shaft(braz + up * 1.08f, braz + up * 1.34f, 0.16f, 0.02f, emberGlow, 6);
        if (addLights) {
            w.fixture(FixtureKind::Ember, braz + up * 1.28f, {0, -1, 0});
            w.volumetricHalo(braz + up * 1.24f, 0.25f, Vec3{1.0f, .52f, .20f} * 0.92f);
        }
    }

    // Carved stone reliquary tympanum plaque above the Ossuary Gate crown.
    const Vec3 crown = c + up * (spring + rise + 0.68f) + in * 0.12f;
    const Vec3 plaqueHalf = inAlongX ? Vec3{0.12f, 0.38f, 0.85f} : Vec3{0.85f, 0.38f, 0.12f};
    w.block(crown, plaqueHalf, pal.parapetCap, 0.8f);
    w.hoop(crown + in * 0.14f, right, up, 0.28f, 0.05f, pal.brassTrim, 12);

    // Walkable Dungeon Entry Portal floor sigil + shimmering volumetric entry portal column!
    const bool selectedUnlocked = (selectedFloor >= 0 && selectedFloor < 8) &&
                                  ((unlockedFloorMask & uint8_t(1u << selectedFloor)) != 0u);
    const Vec3 trig = d.ossuaryPortalTriggerCenter;
    const float sigR = std::clamp(d.ossuaryPortalTriggerRadius * 0.92f, 0.22f, 0.42f);
    w.hoop(trig + up * 0.010f, right, in, sigR, 0.036f, selectedUnlocked ? portalGold : pal.darkIron, 16);
    w.hoop(trig + up * 0.013f, right, in, sigR * 0.66f, 0.026f, selectedUnlocked ? deepGlow : pal.curb, 14);
    if (selectedUnlocked) {
        w.volumetricPortalColumn(c + in * 0.16f, in * -1.f, hw * 0.66f, 2.75f,
                                 Vec3{.36f, .94f, .86f}, Vec3{1.0f, .84f, .44f});
        // Soft beckoning volumetric floor ring at the walkable trigger brink.
        w.volumetricCone(trig + up * 0.02f, trig + up * 1.85f, sigR * 0.72f, sigR * 0.42f,
                         Vec3{.36f, .94f, .86f} * 0.65f, 15.f, 12);
    }

    // Diegetic Floor Gate Alcoves / Carved Stone Sigil Steles (Floors I..VIII):
    // Unlocked floors glow bright teal-gold; selected floor emits a golden beacon halo;
    // locked floors sit dim behind vertical wrought-iron bars!
    const Paint sealedBar = pal.darkIron;
    const Paint sealedGlyph{Slate, {.20f, .23f, .28f}};
    const Paint unlockedGlyph{Lozenge, {.38f, .94f, .84f}, true};
    const Paint selectedGlyph{Gilt, {1.0f, .88f, .44f}, true};
    for (const auto& fg : d.floorGates) {
        const bool unlocked = (unlockedFloorMask & uint8_t(1u << fg.floor)) != 0u;
        const bool selected = (fg.floor == selectedFloor) && unlocked;
        const Vec3 fFwd = iron::unit(fg.forward, in);
        const Vec3 fRight{-fFwd.z, 0.f, fFwd.x};
        const bool fAlongX = std::abs(fFwd.x) > 0.5f;
        const Vec3 base = fg.position;
        const Vec3 pedHalf = fAlongX ? Vec3{0.065f, 0.44f, 0.068f} : Vec3{0.068f, 0.44f, 0.065f};
        const Vec3 tabHalf = fAlongX ? Vec3{0.036f, 0.13f, 0.078f} : Vec3{0.078f, 0.13f, 0.036f};
        // Grounded carved stone pedestal + recessed gothic glyph tablet at chest height (y ~ 1.14 m).
        w.block(base + up * 0.44f, pedHalf, pal.lowerStone, 0.8f);
        w.block(base + up * 0.90f, fAlongX ? Vec3{0.078f, 0.030f, 0.084f} : Vec3{0.084f, 0.030f, 0.078f},
                selected ? portalGold : pal.parapetCap, 0.7f);
        const Vec3 tabCenter{base.x, fg.glyphCenter.y, base.z};
        w.block(tabCenter - fFwd * 0.015f, tabHalf, unlocked ? pal.curb : pal.darkIron, 0.7f);
        // Roman numeral I..VIII on the front face of the tablet.
        emitRomanNumeralGlyph(w, tabCenter + fFwd * 0.024f, fRight, fFwd, fg.floor,
                              0.056f, 0.075f, selected ? selectedGlyph : unlocked ? unlockedGlyph : sealedGlyph);
        if (unlocked) {
            // Luminous top sigil crystal + golden rim on selected floor.
            const Vec3 crystalBase = tabCenter + up * 0.145f;
            w.shaft(crystalBase, crystalBase + up * 0.085f, 0.026f, 0.004f,
                    selected ? selectedGlyph : unlockedGlyph, 6);
            if (selected) {
                w.hoop(tabCenter + fFwd * 0.036f, fRight, up, 0.095f, 0.014f, selectedGlyph, 12);
                w.volumetricCone(crystalBase + up * 0.04f, crystalBase + up * 0.88f,
                                 0.045f, 0.18f, Vec3{1.0f, .86f, .44f} * 0.75f, 15.f, 10);
            }
        } else {
            // Sealed floor: vertical wrought-iron bars + horizontal lock bar sealing the glyph!
            for (float u : {-0.048f, -0.016f, 0.016f, 0.048f}) {
                w.rod(tabCenter + fFwd * 0.042f + fRight * u - up * 0.115f,
                      tabCenter + fFwd * 0.042f + fRight * u + up * 0.115f, 0.0055f, sealedBar);
            }
            w.rod(tabCenter + fFwd * 0.046f - fRight * 0.062f,
                  tabCenter + fFwd * 0.046f + fRight * 0.062f, 0.0075f, sealedBar);
        }
    }
}

// Dedicated raised stone Sanctuary Dais & warm radial lantern halo framing the
// 20-Slot City Storage Chest in its own sanctuary room (District 2: Cathedral Cistern Plaza).
inline void emitStorageChestSanctuary(WorldBuilder& w, const CityDistrict& d, const CityPalette& pal, bool addLights) {
    if (!d.hasStorageChest) return;
    const Vec3 sc = d.storageChestPos;
    const Vec3 sf = iron::unit(d.storageChestForward, {0, 0, -1});
    const Vec3 sr{-sf.z, 0.f, sf.x};
    const bool sfAlongZ = std::abs(sf.z) > 0.5f;
    // Two-tier carved stone sanctuary dais with warm bronze/gilt corner studs.
    const Vec3 lowerHalf = sfAlongZ ? Vec3{0.58f, 0.016f, 0.34f} : Vec3{0.34f, 0.016f, 0.58f};
    const Vec3 upperHalf = sfAlongZ ? Vec3{0.50f, 0.016f, 0.28f} : Vec3{0.28f, 0.016f, 0.50f};
    w.block(sc + up * 0.016f, lowerHalf, pal.curb, 0.8f);
    w.block(sc + up * 0.036f, upperHalf, pal.parapetCap, 0.8f);
    const Paint giltStud{Gilt, {0.86f, 0.68f, 0.34f}};
    for (float sx : {-1.f, 1.f}) {
        for (float sz : {-1.f, 1.f}) {
            const Vec3 corner = sc + sr * (sx * 0.46f) + sf * (sz * 0.24f) + up * 0.054f;
            w.block(corner, {0.024f, 0.008f, 0.024f}, giltStud, 0.4f);
        }
    }
    // Warm overhanging lantern post seated strictly on the visual stone apron,
    // automatically choosing whichever side of the dais stays inside the plaza!
    const Vec3 postA = sc - sf * 0.30f + sr * 0.56f;
    const Vec3 postB = sc - sf * 0.30f - sr * 0.56f;
    const Vec3 postBase = d.onVisualFloor({postA.x, 0.f, postA.z}) ? postA : postB;
    w.shaft(postBase, postBase + up * 2.28f, 0.036f, 0.024f, pal.darkIron, 6);
    const Vec3 armTip = sc + up * 2.24f;
    w.rod(postBase + up * 2.24f, armTip, 0.018f, pal.darkIron);
    w.rod(postBase + up * 1.92f, (postBase + up * 2.24f + armTip) * 0.5f, 0.014f, pal.darkIron);
    const Paint warmLamp{Lancet, {1.0f, .82f, .42f}, true};
    w.shaft(armTip - up * 0.22f, armTip - up * 0.04f, 0.065f, 0.080f, warmLamp, 6);
    w.shaft(armTip - up * 0.04f, armTip + up * 0.04f, 0.10f, 0.018f, pal.darkIron, 6);
    if (addLights) {
        w.fixture(FixtureKind::Sconce, armTip - up * 0.14f, {0, -1, 0});
    }
    w.volumetricHalo(armTip - up * 0.13f, 0.25f, Vec3{1.0f, .84f, .48f} * 0.94f);
}

inline vr::DungeonArt buildDistrictSolid(const CityLayout& layout, const CityDistrict& d,
                                         uint32_t seed, OutdoorWeather weather, bool addLights,
                                         uint8_t unlockedFloorMask = 0x01u, int selectedFloor = 0) {
    WorldBuilder w;
    const CityPalette pal = paletteFor(d.kind, weather);

    emitStreetFloors(w, d, pal);

    const auto& facadeEdges = d.visualEdges.empty() ? d.room.edges : d.visualEdges;
    for (size_t i = 0; i < facadeEdges.size(); ++i) {
        emitStreetFacade(w, layout, d, facadeEdges[i], facadeEdges, pal, seed, int(i), addLights);
    }
    emitViaductCornerPiers(w, d, facadeEdges, pal);

    // Frame every open street portal with a solid gothic stone archway strictly on the
    // current district's side of the portal plane with symmetric shared arch clearance.
    // Emit the suspended archway keystone lantern ONLY on exit portals (!isEntry) so
    // reciprocal doorways never double-stack two overlapping lanterns in GateVistas!
    emitStreetArchway(w, layout, d, d.room.entry, true, facadeEdges, pal, false);
    emitStreetArchway(w, layout, d, d.room.exit, false, facadeEdges, pal, addLights);
    if (d.room.branch) {
        emitStreetArchway(w, layout, d, *d.room.branch, false, facadeEdges, pal, false);
    }

    // District architectural set-pieces.
    if (d.kind == DistrictKind::VaultedAlley) {
        emitAlleyOverheadArches(w, d, pal);
    } else if (d.kind == DistrictKind::OssuaryGate) {
        emitOssuaryDungeonPortal(w, d, pal, addLights, unlockedFloorMask, selectedFloor);
    }
    if (d.hasStorageChest) {
        emitStorageChestSanctuary(w, d, pal, addLights);
    }

    return w.take();
}

// Clip a triangle mesh strictly beyond a portal plane (dot(p - origin, out) >= zMin)
// and within maxDepth, ensuring zero triangles poke backward into the viewer's street
// while overlapping District A's archway (+0.002 m) by 1 mm for a watertight portal threshold.
inline void appendClippedBeyond(iron::WorldMesh& dst, const iron::WorldMesh& src,
                                const PortalTransform& xf, float maxDepth = 12.5f) {
    constexpr float zMin = 0.0016f;
    for (size_t i = 0; i + 2 < src.size(); i += 3) {
        std::array<iron::WorldVertex, 3> tri;
        float minZ = 1e8f, maxZ = -1e8f;
        for (int k = 0; k < 3; ++k) {
            tri[k] = src[i + k];
            tri[k].position = xf.pointBtoA(tri[k].position);
            const float z = iron::dot(tri[k].position - xf.centerA, xf.outwardA);
            minZ = std::min(minZ, z);
            maxZ = std::max(maxZ, z);
        }
        if (maxZ <= zMin || minZ >= maxDepth) continue;
        if (minZ >= zMin) {
            dst.insert(dst.end(), tri.begin(), tri.end());
            continue;
        }
        std::array<iron::WorldVertex, 4> poly{};
        int polyN = 0;
        for (int k = 0; k < 3; ++k) {
            const auto& a = tri[k];
            const auto& b = tri[(k + 1) % 3];
            const float za = iron::dot(a.position - xf.centerA, xf.outwardA) - zMin;
            const float zb = iron::dot(b.position - xf.centerA, xf.outwardA) - zMin;
            if (za >= 0.f) poly[polyN++] = a;
            if ((za >= 0.f) != (zb >= 0.f)) {
                const float t = za / (za - zb);
                auto v = a;
                v.position = a.position + (b.position - a.position) * t;
                v.color = a.color + (b.color - a.color) * t;
                v.u = a.u + (b.u - a.u) * t;
                v.v = a.v + (b.v - a.v) * t;
                poly[polyN++] = v;
            }
        }
        for (int k = 1; k + 1 < polyN; ++k) {
            dst.insert(dst.end(), {poly[0], poly[k], poly[k + 1]});
        }
    }
}

// Clip triangles against TWO planes (primary vista plane + 2nd-hop far gate plane)
// so real 2nd-hop street geometry recedes naturally behind far archways without
// ever overlapping the 1st-hop district.
inline void appendClippedSecondHop(iron::WorldMesh& dst, const iron::WorldMesh& src,
                                   const PortalTransform& xf1, const PortalTransform& xf2,
                                   float maxDepth = 11.5f) {
    constexpr float zMin = 0.006f;
    const Vec3 farOriginA = xf1.pointBtoA(xf2.centerA);
    const Vec3 farOutA = iron::unit(xf1.vectorBtoA(xf2.outwardA), xf1.outwardA);
    for (size_t i = 0; i + 2 < src.size(); i += 3) {
        std::array<iron::WorldVertex, 3> tri;
        bool allOk = true;
        for (int k = 0; k < 3; ++k) {
            tri[k] = src[i + k];
            tri[k].position = xf1.pointBtoA(xf2.pointBtoA(tri[k].position));
            const float z1 = iron::dot(tri[k].position - xf1.centerA, xf1.outwardA);
            const float z2 = iron::dot(tri[k].position - farOriginA, farOutA);
            if (z1 <= zMin || z1 >= maxDepth || z2 <= zMin) {
                allOk = false;
                break;
            }
        }
        if (allOk) dst.insert(dst.end(), tri.begin(), tri.end());
    }
}

} // namespace art_detail

inline void appendStreetlampVolumetric(iron::WorldMesh& dst, Vec3 basePos, float scale,
                                       OutdoorWeather weather, float yaw = 0.f) {
    art_detail::WorldBuilder w;
    // Center the 360-degree radial gas-mantle glow halo directly on the swaying 4-sided glass
    // lantern cage of iron_streetlamp.md3 (MD3 +X=0.31, +Z=1.86 -> engine local (0, 1.86, -0.31)).
    const Vec3 localFlame{0.f, 1.86f * scale, -0.31f * scale};
    const Vec3 flamePos = basePos + iron::rotate(iron::angles(yaw), localFlame);
    const Vec3 col = (weather == OutdoorWeather::MistyDay)
        ? Vec3{0.96f, 0.86f, 0.62f} * 0.58f
        : (weather == OutdoorWeather::RainyStorm)
            ? Vec3{0.44f, 0.90f, 0.82f} * 0.92f
            : Vec3{1.0f, 0.84f, 0.50f} * 0.92f;
    w.volumetricHalo(flamePos, 0.27f * scale, col);
    auto part = w.take();
    dst.insert(dst.end(), part.volumetric.begin(), part.volumetric.end());
}

inline CityArt buildCityArt(const CityLayout& layout, int districtIndex, OutdoorWeather weather,
                            uint8_t unlockedFloorMask = 0x01u, int selectedFloor = 0) {
    const auto& d = layout.district(districtIndex);
    const uint32_t seed = layout.seed();

    // 1. Active district's solid street architecture (walkable cobbles + raised sidewalks + facades).
    auto solid = art_detail::buildDistrictSolid(layout, d, seed, weather, true, unlockedFloorMask, selectedFloor);

    CityArt result{};
    result.weather = weather;
    result.mesh = std::move(solid.mesh);
    result.volumetric = std::move(solid.volumetric);
    result.fixtures = std::move(solid.fixtures);
    result.outdoorSkyStart = result.mesh.size();

    // 2. Multi-hop continuous street-to-street GateVista portals for every connected gate.
    auto addVistaFor = [&](const Gate& gate, bool isEntry) {
        if (gate.destination < 0) return;
        const auto xf = layout.portalTransform(districtIndex, gate.destination);
        if (!xf) return;
        const auto& dest = layout.district(gate.destination);
        auto nextSolid = art_detail::buildDistrictSolid(layout, dest, seed, weather, true, unlockedFloorMask, selectedFloor);

        const size_t first = result.beyond.size();
        art_detail::appendClippedBeyond(result.beyond, nextSolid.mesh, *xf, 11.5f);
        const size_t volFirst = result.beyondVolumetric.size();
        art_detail::appendClippedBeyond(result.beyondVolumetric, nextSolid.volumetric, *xf, 11.5f);

        // 2nd-hop street continuation past the destination's far open gates:
        // render both real 2nd-hop district geometry AND a deep gothic receding street vista!
        auto extendHop = [&](const Gate& farGate, bool farEntry) {
            if (farGate.destination < 0 || farGate.destination == districtIndex) return;
            const auto xf2 = layout.portalTransform(gate.destination, farGate.destination);
            if (xf2) {
                const auto& hopDest = layout.district(farGate.destination);
                auto hopSolid = art_detail::buildDistrictSolid(layout, hopDest, seed, weather, false, unlockedFloorMask, selectedFloor);
                art_detail::appendClippedSecondHop(result.beyond, hopSolid.mesh, *xf, *xf2, 11.2f);
            }
            const Vec3 farOut = iron::unit(farEntry ? (farGate.forward * -1.f) : farGate.forward, {0, 0, -1});
            const Vec3 farOriginA = xf->pointBtoA(farGate.center);
            const Vec3 farOutA = iron::unit(xf->vectorBtoA(farOut), xf->outwardA);
            if (iron::dot(farOriginA - xf->centerA, xf->outwardA) <= 0.08f) return;
            const auto farPal = art_detail::paletteFor(layout.district(farGate.destination).kind, weather);
            vr::masonry::Workshop hop(farOriginA, farOutA);
            const float hw = farGate.halfWidth + 0.35f;
            const float run = 4.6f;
            const float wallH = 6.2f;
            hop.tiledQuad({-hw, 0, 0}, {hw, 0, 0}, {hw, 0, run}, {-hw, 0, run}, farPal.cobble, 1.3f);
            hop.tiledQuad({-hw, 0, run}, {-hw, 0, 0}, {-hw, wallH, 0}, {-hw, wallH, run}, farPal.lowerStone, 1.4f);
            hop.tiledQuad({hw, 0, 0}, {hw, 0, run}, {hw, wallH, run}, {hw, wallH, 0}, farPal.lowerStone, 1.4f);
            hop.arch({0, 0, run * 0.42f}, {1, 0, 0}, hw * 1.85f, 2.25f, 0.68f, 0.16f, farPal.curb, true, 4.3f, &farPal.lowerStone, 1.2f);
            hop.arch({0, 0, run * 0.82f}, {1, 0, 0}, hw * 1.85f, 2.25f, 0.68f, 0.16f, farPal.curb, true, 4.3f, &farPal.lowerStone, 1.2f);
            auto hopMesh = hop.take().mesh;
            for (size_t hi = 0; hi + 2 < hopMesh.size(); hi += 3) {
                float minZ = 1e8f, maxZ = -1e8f;
                for (int k = 0; k < 3; ++k) {
                    const float z = iron::dot(hopMesh[hi + k].position - xf->centerA, xf->outwardA);
                    minZ = std::min(minZ, z);
                    maxZ = std::max(maxZ, z);
                }
                if (minZ >= 0.004f && maxZ <= 11.2f)
                    result.beyond.insert(result.beyond.end(), hopMesh.begin() + ptrdiff_t(hi), hopMesh.begin() + ptrdiff_t(hi + 3));
            }
        };
        extendHop(dest.room.entry, true);
        extendHop(dest.room.exit, false);
        if (dest.room.branch) extendHop(*dest.room.branch, false);

        std::vector<DungeonFixture> mappedFixtures;
        mappedFixtures.reserve(nextSolid.fixtures.size());
        for (auto f : nextSolid.fixtures) {
            f.position = xf->pointBtoA(f.position);
            f.inward = iron::unit(xf->vectorBtoA(f.inward), {0, -1, 0});
            mappedFixtures.push_back(f);
        }

        const float sharedClear = art_detail::sharedGateClearance(layout, districtIndex, gate.destination);
        const float vistaHeight = sharedClear + 0.006f;
        result.vistas.push_back({
            xf->centerA,
            xf->outwardA,
            xf->halfWidth + 0.003f,
            vistaHeight,
            gate.destination,
            first,
            result.beyond.size() - first,
            seed,
            std::move(mappedFixtures),
            true,
            0,
            0,
            volFirst,
            result.beyondVolumetric.size() - volFirst
        });
    };

    addVistaFor(d.room.entry, true);
    addVistaFor(d.room.exit, false);
    if (d.room.branch) addVistaFor(*d.room.branch, false);

    // 3. Unbroken 360-degree gothic city roofscape skyline + active weather dome
    //    sized strictly outside ALL solid facades AND ALL GateVista street geometry
    //    so roofscape piers and parapet rods NEVER intersect any street or vista!
    float maxSolidRadius = std::hypot(d.virtualHalfX, d.virtualHalfZ) + 2.0f;
    for (size_t i = 0; i < result.outdoorSkyStart; ++i) {
        maxSolidRadius = std::max(maxSolidRadius, std::hypot(result.mesh[i].position.x, result.mesh[i].position.z));
    }
    for (const auto& v : result.beyond) {
        maxSolidRadius = std::max(maxSolidRadius, std::hypot(v.position.x, v.position.z));
    }
    const float desiredBaseR = std::max(14.5f, maxSolidRadius - 0.8f);
    const float skyArg = desiredBaseR * 0.70710678f;
    vr::masonry::Workshop sky({0, 0, 0}, {0, 0, 1});
    vr::masonry::roofscape(sky, skyArg, skyArg, int(districtLightStyle(districtIndex)), weather, seed);
    const auto skyArt = sky.take();
    result.mesh.insert(result.mesh.end(), skyArt.mesh.begin(), skyArt.mesh.end());

    return result;
}

inline DungeonLighting buildCityLighting(const CityLayout& layout, int districtIndex,
                                         const CityArt& art, double seconds,
                                         std::optional<OutdoorWeather> weatherOverride = std::nullopt) {
    const unsigned style = districtLightStyle(districtIndex);
    const uint32_t seed = layout.seed();
    const OutdoorWeather weather = weatherOverride.value_or(art.weather);
    auto lights = vr::dungeonLighting(style, seed, seconds, 0, weather);
    lights.openSky();
    if (weather == OutdoorWeather::MistyDay) {
        lights.ambient = {std::max(lights.ambient.x, 0.34f),
                          std::max(lights.ambient.y, 0.37f),
                          std::max(lights.ambient.z, 0.41f)};
        lights.fogColor = {0.48f, 0.53f, 0.58f};
        lights.fogDensity = 0.036f;
    } else if (weather == OutdoorWeather::RainyStorm) {
        lights.ambient = lights.ambient + Vec3{0.05f, 0.06f, 0.08f};
    } else {
        lights.ambient = {std::max(lights.ambient.x, 0.115f),
                          std::max(lights.ambient.y, 0.135f),
                          std::max(lights.ambient.z, 0.195f)};
        lights.fogColor = {0.036f, 0.050f, 0.088f};
        lights.fogDensity = 0.018f;
    }
    lights.fixtureFlux = (weather == OutdoorWeather::MistyDay) ? 0.55f : 1.0f;
    lights.roomAnchor = {0.f, 0.f, 0.f};
    for (const auto& f : art.fixtures) {
        if (lights.count >= lights.points.size()) break;
        lights.addFixture(f);
    }
    return lights;
}

} // namespace vesper::city
