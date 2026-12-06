// Procedural Sega Saturn / PSX gothic city street architecture, continuous
// GateVista street portals, and 3-mode outdoor weather/skyline builder.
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
    iron::WorldMesh beyond;        // Adjacent street geometry visible through GateVistas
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
    for (const auto& r : d.room.floors) {
        if (r.surface == Surface::Stairs) {
            // Discrete stone stair steps matching the WalkRect slope cleanly.
            const int steps = 8;
            const float dz = (r.maxZ - r.minZ) / float(steps);
            for (int i = 0; i < steps; ++i) {
                const float z0 = r.minZ + float(i) * dz;
                const float z1 = z0 + dz;
                const float y0 = r.height(0.f, z0);
                const float y1 = r.height(0.f, z1);
                const float yTop = std::max(y0, y1);
                const float yBot = std::min(y0, y1);
                // Tread
                w.tiledQuad({r.minX, yTop, z0}, {r.maxX, yTop, z0},
                            {r.maxX, yTop, z1}, {r.minX, yTop, z1}, pal.curb, 1.1f);
                // Riser face
                const float zRiser = (y0 < y1) ? z0 : z1;
                if (y0 < y1) {
                    w.tiledQuad({r.minX, yBot, zRiser}, {r.maxX, yBot, zRiser},
                                {r.maxX, yTop, zRiser}, {r.minX, yTop, zRiser}, pal.lowerStone, 0.9f);
                } else {
                    w.tiledQuad({r.maxX, yBot, zRiser}, {r.minX, yBot, zRiser},
                                {r.minX, yTop, zRiser}, {r.maxX, yTop, zRiser}, pal.lowerStone, 0.9f);
                }
            }
            // Solid masonry underside apron beneath stairs so side views never gap.
            const float yMinZ = r.height(0.f, r.minZ), yMaxZ = r.height(0.f, r.maxZ);
            w.tiledQuad({r.minX, -4.6f, r.minZ}, {r.minX, -4.6f, r.maxZ},
                        {r.minX, yMaxZ, r.maxZ}, {r.minX, yMinZ, r.minZ}, pal.lowerStone, 1.5f);
            w.tiledQuad({r.maxX, -4.6f, r.maxZ}, {r.maxX, -4.6f, r.minZ},
                        {r.maxX, yMinZ, r.minZ}, {r.maxX, yMaxZ, r.maxZ}, pal.lowerStone, 1.5f);
        } else {
            const float y = r.base;
            const Paint& p = (r.surface == Surface::Bridge) ? pal.curb : pal.cobble;
            // Subdivide large floors into crisp 1.5m paving bays for Gouraud lighting fidelity.
            const int sx = std::max(1, int(std::ceil((r.maxX - r.minX) / 1.5f)));
            const int sz = std::max(1, int(std::ceil((r.maxZ - r.minZ) / 1.5f)));
            for (int ix = 0; ix < sx; ++ix) {
                const float x0 = r.minX + (r.maxX - r.minX) * float(ix) / float(sx);
                const float x1 = r.minX + (r.maxX - r.minX) * float(ix + 1) / float(sx);
                for (int iz = 0; iz < sz; ++iz) {
                    const float z0 = r.minZ + (r.maxZ - r.minZ) * float(iz) / float(sz);
                    const float z1 = r.minZ + (r.maxZ - r.minZ) * float(iz + 1) / float(sz);
                    w.tiledQuad({x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}, p, 1.25f);
                }
            }
            if (r.surface == Surface::Bridge) {
                // Deep viaduct stone masonry deck flank & dramatic arches descending into the city mist.
                for (float side : {-1.f, 1.f}) {
                    const float bx = side < 0.f ? r.minX : r.maxX;
                    const Vec3 a0{bx, y - 0.55f, r.minZ}, a1{bx, y - 0.55f, r.maxZ};
                    const Vec3 b0{bx, y, r.minZ}, b1{bx, y, r.maxZ};
                    if (side < 0.f) w.tiledQuad(a0, a1, b1, b0, pal.lowerStone, 1.4f);
                    else w.tiledQuad(a1, a0, b0, b1, pal.lowerStone, 1.4f);
                }
                // Massive underside viaduct piers descending to canal waterline.
                for (float pz : {r.minZ + 0.15f, r.maxZ - 0.15f}) {
                    w.block({0.f, -2.5f, pz}, {r.maxX - 0.08f, 2.45f, 0.36f}, pal.lowerStone, 1.5f);
                }
            }
        }
    }

    // Cistern Plaza inlaid stone paving court + low octagonal fountain dais plinth.
    if (d.kind == DistrictKind::CisternPlaza && d.hasFountainCourt) {
        const Vec3 fc = d.fountainCenter;
        const float rOuter = 0.88f;
        const float rInner = 0.72f;
        constexpr int sides = 8;
        for (int i = 0; i < sides; ++i) {
            const float a0 = 2.f * pi * float(i) / sides;
            const float a1 = 2.f * pi * float(i + 1) / sides;
            const Vec3 p0{fc.x + std::cos(a0) * rOuter, 0.015f, fc.z + std::sin(a0) * rOuter};
            const Vec3 p1{fc.x + std::cos(a1) * rOuter, 0.015f, fc.z + std::sin(a1) * rOuter};
            const Vec3 q0{fc.x + std::cos(a0) * rInner, 0.015f, fc.z + std::sin(a0) * rInner};
            const Vec3 q1{fc.x + std::cos(a1) * rInner, 0.015f, fc.z + std::sin(a1) * rInner};
            w.quad(p0, p1, q1, q0, pal.parapetCap);
        }
    }

    // Centerline stone cobble runner down High Street & Ossuary Gate Forecourt.
    if (d.kind == DistrictKind::HighStreet || d.kind == DistrictKind::OssuaryGate) {
        const Paint runner{Ashlar, d.kind == DistrictKind::OssuaryGate ? Vec3{.46f, .40f, .42f} : Vec3{.48f, .45f, .43f}};
        w.tiledQuad({-0.55f, 0.008f, -d.virtualHalfZ + 0.08f}, {0.55f, 0.008f, -d.virtualHalfZ + 0.08f},
                    {0.55f, 0.008f, d.virtualHalfZ - 0.08f}, {-0.55f, 0.008f, d.virtualHalfZ - 0.08f},
                    runner, 1.35f);
    }
}

// Emit a rich multi-story gothic street facade (curb, ashlar ground story,
// shop/cathedral windows, overhanging timbered upper story, slate gable eave)
// along a solid WallEdge.
inline void emitStreetFacade(WorldBuilder& w, const CityDistrict& d, const WallEdge& edge,
                             const CityPalette& pal, uint32_t seed, int edgeIdx, bool addLights) {
    const Vec3 ab = edge.b - edge.a;
    const float len = std::hypot(ab.x, ab.z);
    if (len < 0.08f) return;
    const Vec3 along{ab.x / len, 0.f, ab.z / len};
    const Vec3 inward = iron::unit({-(edge.b.z - edge.a.z), 0.f, edge.b.x - edge.a.x});
    const Vec3 outward = inward * -1.f;

    // On Mourning Viaduct, emit low open carved gothic stone parapets so the
    // 360-degree misty rooftop skyline dominates both sides of the bridge!
    if (d.kind == DistrictKind::MourningViaduct) {
        const float paraH = 0.94f;
        const float thick = 0.24f;
        const Vec3 a0 = edge.a, b0 = edge.b;
        const Vec3 aTop = a0 + up * paraH, bTop = b0 + up * paraH;
        const Vec3 aOut = a0 + outward * thick, bOut = b0 + outward * thick;
        const Vec3 aOutTop = aTop + outward * thick, bOutTop = bTop + outward * thick;
        // Inner & outer parapet wall faces + wide moulded coping rail.
        w.tiledQuad(a0, b0, bTop, aTop, pal.lowerStone, 1.1f);
        w.tiledQuad(bOut, aOut, aOutTop, bOutTop, pal.lowerStone, 1.1f);
        w.tiledQuad(aTop - inward * 0.04f, bTop - inward * 0.04f,
                    bOutTop + outward * 0.04f, aOutTop + outward * 0.04f, pal.parapetCap, 0.9f);
        // Parapet stone balusters / crenellation piers every ~1.4 m.
        const int piers = std::max(1, int(std::floor(len / 1.45f)));
        for (int i = 0; i <= piers; ++i) {
            const float t = float(i) / float(piers);
            const Vec3 p = a0 + (b0 - a0) * t + outward * (thick * 0.5f);
            w.block(p + up * (paraH * 0.56f), {0.16f, paraH * 0.58f, 0.16f}, pal.lowerStone, 0.9f);
            w.block(p + up * (paraH + 0.16f), {0.20f, 0.07f, 0.20f}, pal.parapetCap, 0.7f);
            if (addLights && i == piers / 2 && len > 1.8f && (edgeIdx % 2 == 0)) {
                w.lantern(p + up * (paraH + 0.22f), FixtureKind::Gas, 0.78f, true);
            }
        }
        return;
    }

    const bool suppressNorthPortalWall = (d.hasOssuaryPortal &&
                                          std::abs(inward.z - 1.f) < 0.2f &&
                                          std::abs(edge.a.z - d.ossuaryPortalCenter.z) < 0.15f);

    // Grounded sidewalk curb strip projecting slightly inward ONLY if edge is long enough.
    const float baseY = std::min(edge.a.y, edge.b.y);
    const float wallH = d.facadeHeight;
    const float groundH = 2.85f;
    const float overhang = (d.kind == DistrictKind::HighStreet || d.kind == DistrictKind::VaultedAlley) ? 0.16f : 0.08f;
    const float wallDepth = 0.65f;

    const Vec3 aBase{edge.a.x, baseY, edge.a.z};
    const Vec3 bBase{edge.b.x, baseY, edge.b.z};
    const Vec3 aMid = aBase + up * groundH;
    const Vec3 bMid = bBase + up * groundH;
    const Vec3 aTop = aBase + up * wallH;
    const Vec3 bTop = bBase + up * wallH;
    const Vec3 jetty = inward * overhang;

    // On the Ossuary Gate Forecourt north wall, leave the central monumental
    // dungeon portal completely open so the deep recessed gothic vault & iron
    // portcullis dominate the forecourt unobstructed!
    if (suppressNorthPortalWall) {
        const float portalCut = d.ossuaryPortalHalfWidth + 0.02f;
        const float minX = std::min(aBase.x, bBase.x);
        const float maxX = std::max(aBase.x, bBase.x);
        auto emitFlank = [&](float x0, float x1) {
            if (x1 - x0 < 0.06f) return;
            const Vec3 p0{x0, baseY, aBase.z}, p1{x1, baseY, aBase.z};
            w.tiledQuad(p0, p1, p1 + up * 0.42f, p0 + up * 0.42f, pal.curb, 1.0f);
            w.tiledQuad(p0 + up * 0.42f, p1 + up * 0.42f, p1 + up * wallH, p0 + up * wallH, pal.lowerStone, 1.35f);
            w.tiledQuad(p0 + up * wallH + inward * 0.18f, p1 + up * wallH + inward * 0.18f,
                        p1 + up * (wallH + 1.4f) + outward * wallDepth, p0 + up * (wallH + 1.4f) + outward * wallDepth,
                        pal.slateRoof, 1.35f);
        };
        emitFlank(minX, std::min(maxX, d.ossuaryPortalCenter.x - portalCut));
        emitFlank(std::max(minX, d.ossuaryPortalCenter.x + portalCut), maxX);
        return;
    }

    // Ground floor ashlar masonry + raised granite plinth course.
    const Vec3 aPlinth = aBase + up * 0.42f;
    const Vec3 bPlinth = bBase + up * 0.42f;
    w.tiledQuad(aBase, bBase, bPlinth, aPlinth, pal.curb, 1.0f);
    w.tiledQuad(aPlinth, bPlinth, bMid, aMid, pal.lowerStone, 1.35f);

    // Subtle watertight curbstone apron tucked flush along the wall foot (0.09 m high, 0.13 m out).
    if (len > 0.65f) {
        const float cw = 0.13f, ch = 0.09f;
        const Vec3 cA = aBase + along * 0.02f + inward * cw;
        const Vec3 cB = bBase - along * 0.02f + inward * cw;
        w.tiledQuad(cA, cB, cB + up * ch, cA + up * ch, pal.curb, 0.9f);
        w.tiledQuad(cA + up * ch, cB + up * ch, bBase - along * 0.02f + up * ch, aBase + along * 0.02f + up * ch, pal.curb, 0.9f);
    }

    // Upper overhanging timbered / ashlar story (inset slightly at endpoints so
    // perpendicular L-corner facades never coplanar Z-fight!).
    const float cornerTrim = std::min(0.03f, len * 0.08f);
    const Vec3 aJetBot = aMid + along * cornerTrim + jetty;
    const Vec3 bJetBot = bMid - along * cornerTrim + jetty;
    const Vec3 aJetTop = aTop + along * cornerTrim + jetty;
    const Vec3 bJetTop = bTop - along * cornerTrim + jetty;
    // Jetty underside soffit + dark oak beam.
    w.tiledQuad(aMid + along * cornerTrim, bMid - along * cornerTrim, bJetBot, aJetBot, pal.timber, 1.0f);
    const Paint& upperWall = (d.kind == DistrictKind::HighStreet) ? pal.upperPlaster : pal.lowerStone;
    w.tiledQuad(aJetBot, bJetBot, bJetTop, aJetTop, upperWall, 1.45f);
    // Close the recessed upper corner band behind the jetty trim cleanly.
    w.tiledQuad(aMid, bMid, bTop, aTop, pal.lowerStone, 1.45f);

    // Dark oak jetty beam & cornice trim.
    w.rod(aJetBot + up * 0.06f, bJetBot + up * 0.06f, 0.075f, pal.timber);
    w.rod(aJetTop - up * 0.06f, bJetTop - up * 0.06f, 0.085f, pal.timber);

    // Steeply pitched slate roof overhang (inset cleanly from L-corners to prevent overlap).
    const float roofH = 1.65f + float(edgeIdx % 2) * 0.25f;
    const Vec3 eaveA = aJetTop + inward * 0.20f - up * 0.10f;
    const Vec3 eaveB = bJetTop + inward * 0.20f - up * 0.10f;
    const Vec3 ridgeA = aTop + along * cornerTrim + outward * (wallDepth * 1.4f) + up * roofH;
    const Vec3 ridgeB = bTop - along * cornerTrim + outward * (wallDepth * 1.4f) + up * roofH;
    w.tiledQuad(eaveA, eaveB, ridgeB, ridgeA, pal.slateRoof, 1.35f);
    // Side returns inset slightly along the wall & outward so perpendicular L-corner facades never coplanar Z-fight.
    const float retInset = std::min(0.025f, len * 0.05f);
    const Vec3 aRet = aBase + along * retInset + outward * 0.025f;
    const Vec3 bRet = bBase - along * retInset + outward * 0.025f;
    const Vec3 aBack = aBase + along * retInset + outward * wallDepth;
    const Vec3 bBack = bBase - along * retInset + outward * wallDepth;
    w.tiledQuad(aBack, aRet, aRet + up * wallH, aBack + up * wallH, pal.lowerStone, 1.4f);
    w.tiledQuad(bRet, bBack, bBack + up * wallH, bRet + up * wallH, pal.lowerStone, 1.4f);

    // Architectural bay division: vertical stone pilasters / timber posts + glowing gothic windows.
    const int bays = std::max(1, int(std::floor(len / 1.85f)));
    for (int i = 0; i <= bays; ++i) {
        const float t = float(i) / float(bays);
        const Vec3 p = aBase + along * (len * t);
        // Vertical lower stone pilaster & upper timber framing beam.
        w.rod(p + inward * 0.03f, p + up * groundH + inward * 0.03f, 0.075f, pal.curb);
        w.rod(p + up * groundH + jetty + inward * 0.02f, p + up * wallH + jetty + inward * 0.02f, 0.065f, pal.timber);
    }

    for (int i = 0; i < bays; ++i) {
        const float t = (float(i) + 0.5f) / float(bays);
        const float bayW = len / float(bays);
        if (bayW < 0.95f) continue;
        const Vec3 mid = aBase + along * (len * t);

        const uint32_t h = cityHash(seed, uint32_t(d.index * 131 + edgeIdx * 31 + i * 7));
        const Paint& winCol = (h % 3 == 0) ? pal.windowAlt : pal.windowGlow;

        // Ground-floor glowing shopfront / lancet window (proud of the wall so recessed panes never Z-clip!).
        const float gw = std::min(0.86f, bayW * 0.48f);
        const float gh = (d.kind == DistrictKind::CisternPlaza) ? 1.55f : 1.18f;
        const float sillY = (d.kind == DistrictKind::CisternPlaza) ? 0.82f : 1.05f;
        const Vec3 winFoot = mid + up * sillY + inward * 0.090f;
        if (d.kind == DistrictKind::HighStreet && (h % 3 == 1)) {
            // Gothic timbered shopfront door + mullioned transom window.
            const float dw = std::min(0.84f, bayW * 0.44f);
            const Vec3 dFoot = mid + inward * 0.065f;
            w.arch(dFoot, along, dw, 1.65f, 0.38f, 0.08f, pal.curb);
            w.quad(dFoot - along * (dw * 0.5f) - inward * 0.03f,
                   dFoot + along * (dw * 0.5f) - inward * 0.03f,
                   dFoot + along * (dw * 0.5f) + up * 1.65f - inward * 0.03f,
                   dFoot - along * (dw * 0.5f) + up * 1.65f - inward * 0.03f, pal.timber);
            // Glowing leaded fanlight over shop door.
            w.tri(dFoot - along * (dw * 0.45f) + up * 1.65f,
                  dFoot + along * (dw * 0.45f) + up * 1.65f,
                  dFoot + up * 1.98f, winCol);
        } else {
            w.window(winFoot, along, inward, gw, gh, pal.curb, winCol, false);
        }

        // Upper-story overhanging casement / cathedral lancet window.
        if (wallH > 4.6f) {
            const float uw = std::min(0.76f, bayW * 0.42f);
            const float uh = 1.25f;
            const Vec3 uFoot = mid + up * (groundH + 0.72f) + jetty + inward * 0.090f;
            const Paint& uGlow = ((h >> 3) % 4 == 0) ? Paint{Slate, {.18f, .22f, .28f}, true} : winCol;
            w.window(uFoot, along, inward, uw, uh, pal.timber, uGlow, false);
            // Diagonal half-timber cross-braces on High Street upper facades.
            if (d.kind == DistrictKind::HighStreet) {
                w.rod(mid - along * (bayW * 0.46f) + up * (groundH + 0.10f) + jetty + inward * 0.03f,
                      mid - along * (uw * 0.55f) + up * (groundH + 1.15f) + jetty + inward * 0.03f,
                      0.04f, pal.timber);
                w.rod(mid + along * (bayW * 0.46f) + up * (groundH + 0.10f) + jetty + inward * 0.03f,
                      mid + along * (uw * 0.55f) + up * (groundH + 1.15f) + jetty + inward * 0.03f,
                      0.04f, pal.timber);
            }
        }

        // Wall-mounted gothic streetlamp sconce casting real light onto the cobblestones.
        if (addLights && i == bays / 2 && len > 2.2f && (h % 2 == 0 || edgeIdx < 3)) {
            const Vec3 mount = mid + up * 2.55f + inward * 0.04f;
            const Vec3 tip = mount + inward * 0.42f;
            w.rod(mount, tip, 0.028f, pal.darkIron);
            w.rod(mount - up * 0.34f, tip - inward * 0.10f, 0.022f, pal.darkIron);
            const FixtureKind fk = (d.kind == DistrictKind::VaultedAlley || d.kind == DistrictKind::MourningViaduct)
                                       ? FixtureKind::Gas
                                       : FixtureKind::Sconce;
            const Paint glow{Lancet, fk == FixtureKind::Gas ? Vec3{.36f, .92f, .78f} : Vec3{1.f, .76f, .36f}, true};
            w.shaft(tip - up * 0.28f, tip - up * 0.04f, 0.085f, 0.11f, glow, 6);
            w.shaft(tip - up * 0.04f, tip + up * 0.07f, 0.14f, 0.02f, pal.darkIron, 6);
            w.fixture(fk, tip - up * 0.16f, iron::unit(inward - up * 0.65f));
        }
    }
}

// Emit a solid pointed gothic stone street archway framing every open Gate so
// the portal scissor aligns flush with real masonry piers and spandrels.
inline void emitStreetArchway(WorldBuilder& w, const CityDistrict& d, const Gate& gate, bool isEntry,
                              const CityPalette& pal, bool addLight) {
    if (gate.destination < 0) return;
    const Vec3 out = iron::unit(isEntry ? (gate.forward * -1.f) : gate.forward, {0, 0, -1});
    const Vec3 right{-out.z, 0.f, out.x};
    const bool alongX = std::abs(out.x) > 0.5f;
    const float hw = gate.halfWidth;
    const float clearH = d.archClearance;
    const float spring = clearH * 0.72f;
    const float rise = clearH - spring;
    const float wallTop = std::max(clearH + 1.15f, (d.kind == DistrictKind::MourningViaduct) ? (clearH + 0.95f) : (clearH + 1.65f));
    const float depthThick = 0.42f;
    const Vec3 c = gate.center;

    // Front and rear pointed arch faces with solid spandrels above the arch curve.
    w.arch(c - out * 0.02f, right, hw * 2.f, spring, rise, 0.16f, pal.curb, true, wallTop, &pal.lowerStone, 1.15f);
    w.arch(c + out * depthThick, right, hw * 2.f, spring, rise, 0.16f, pal.curb, true, wallTop, &pal.lowerStone, 1.15f);

    // Thick jamb pillars oriented properly for both ±Z and ±X street portals!
    const Vec3 pierHalf = alongX ? Vec3{depthThick * 0.54f, wallTop * 0.5f, 0.20f}
                                 : Vec3{0.20f, wallTop * 0.5f, depthThick * 0.54f};
    const Vec3 capHalf  = alongX ? Vec3{depthThick * 0.62f, 0.08f, 0.25f}
                                 : Vec3{0.25f, 0.08f, depthThick * 0.62f};
    const Vec3 topHalf  = alongX ? Vec3{depthThick * 0.64f, 0.14f, 0.26f}
                                 : Vec3{0.26f, 0.14f, depthThick * 0.64f};
    for (float s : {-1.f, 1.f}) {
        const Vec3 pierBase = c + right * (s * (hw + 0.18f)) + out * (depthThick * 0.5f);
        w.block(pierBase + up * (wallTop * 0.5f), pierHalf, pal.lowerStone, 1.1f);
        // Moulded impost capital at springline.
        w.block(pierBase + up * spring, capHalf, pal.parapetCap, 0.8f);
        // Crenellated capstone turret atop pier.
        w.block(pierBase + up * (wallTop + 0.14f), topHalf, pal.parapetCap, 0.8f);
    }

    // Intrados soffit lining the inside curve of the stone arch so looking up
    // while stepping under the arch shows solid carved stonework!
    for (int i = 0; i < 12; ++i) {
        const float t0 = -1.f + float(i) / 6.f;
        const float t1 = -1.f + float(i + 1) / 6.f;
        const Vec3 p0 = WorldBuilder::archPoint(c - out * 0.02f, right, hw * 2.f, spring, rise, t0);
        const Vec3 p1 = WorldBuilder::archPoint(c - out * 0.02f, right, hw * 2.f, spring, rise, t1);
        const Vec3 q0 = p0 + out * (depthThick + 0.02f);
        const Vec3 q1 = p1 + out * (depthThick + 0.02f);
        w.tiledQuad(p0, p1, q1, q0, pal.curb, 0.9f);
    }
    // Top coping bridge across the archway crown.
    const Vec3 topL = c - right * (hw + 0.36f) + up * wallTop;
    const Vec3 topR = c + right * (hw + 0.36f) + up * wallTop;
    w.tiledQuad(topL, topR, topR + out * depthThick, topL + out * depthThick, pal.parapetCap, 1.0f);

    // Suspended wrought-iron archway lantern right under the keystone (above head height).
    if (addLight) {
        const Vec3 key = c + up * (clearH - 0.08f) - out * 0.04f;
        const Vec3 lamp = key - up * 0.24f;
        w.rod(key, lamp + up * 0.06f, 0.016f, pal.darkIron);
        const Paint glow{Lancet, {.98f, .74f, .34f}, true};
        w.shaft(lamp - up * 0.10f, lamp + up * 0.06f, 0.065f, 0.085f, glow, 6);
        w.fixture(FixtureKind::Sconce, lamp, {0, -1, 0});
    }
}

// Overhead stone flying arches and timbered skybridges spanning the Narrow Vaulted Alleyway.
inline void emitAlleyOverheadArches(WorldBuilder& w, const CityDistrict& d, const CityPalette& pal) {
    const float hw = d.streetHalfWidth;
    const float elbowZ = (d.room.path.size() >= 2) ? d.room.path[1].z : -0.18f * d.virtualHalfZ;
    // Flying stone buttress arches along the north-south alley leg.
    for (float frac : {0.22f, 0.58f}) {
        const float z = elbowZ + (d.virtualHalfZ - elbowZ) * frac;
        const float spring = 2.65f, rise = 0.72f;
        w.arch({0.f, 0.f, z - 0.18f}, {1, 0, 0}, hw * 2.f, spring, rise, 0.16f, pal.curb, true, 4.15f, &pal.lowerStone, 1.1f);
        w.arch({0.f, 0.f, z + 0.18f}, {1, 0, 0}, hw * 2.f, spring, rise, 0.16f, pal.curb, true, 4.15f, &pal.lowerStone, 1.1f);
        for (int i = 0; i < 12; ++i) {
            const float t0 = -1.f + float(i) / 6.f;
            const float t1 = -1.f + float(i + 1) / 6.f;
            const Vec3 p0 = WorldBuilder::archPoint({0.f, 0.f, z - 0.18f}, {1, 0, 0}, hw * 2.f, spring, rise, t0);
            const Vec3 p1 = WorldBuilder::archPoint({0.f, 0.f, z - 0.18f}, {1, 0, 0}, hw * 2.f, spring, rise, t1);
            w.tiledQuad(p0, p1, p1 + Vec3{0, 0, 0.36f}, p0 + Vec3{0, 0, 0.36f}, pal.curb, 0.9f);
        }
        // Timbered enclosed skybridge gallery atop the second flying arch!
        if (frac > 0.4f) {
            w.block({0.f, 4.85f, z}, {hw + 0.35f, 0.72f, 0.56f}, pal.upperPlaster, 1.2f);
            w.block({0.f, 5.65f, z}, {hw + 0.42f, 0.14f, 0.68f}, pal.slateRoof, 1.1f);
            // Glowing skybridge casement panes on both sides.
            for (float faceZ : {-0.58f, 0.58f}) {
                w.quad({-0.28f, 4.55f, z + faceZ}, {0.28f, 4.55f, z + faceZ},
                       {0.28f, 5.18f, z + faceZ}, {-0.28f, 5.18f, z + faceZ}, pal.windowGlow);
            }
        }
    }
    // Flying arch across the turned east-west alley leg (on true world d.turnSign side!).
    const float midX = d.turnSign * (hw + (d.virtualHalfX - hw) * 0.52f);
    const float spring = 2.65f, rise = 0.70f;
    w.arch({midX - 0.18f, 0.f, elbowZ}, {0, 0, 1}, hw * 2.f, spring, rise, 0.16f, pal.curb, true, 4.05f, &pal.lowerStone, 1.1f);
    w.arch({midX + 0.18f, 0.f, elbowZ}, {0, 0, 1}, hw * 2.f, spring, rise, 0.16f, pal.curb, true, 4.05f, &pal.lowerStone, 1.1f);
    for (int i = 0; i < 12; ++i) {
        const float t0 = -1.f + float(i) / 6.f;
        const float t1 = -1.f + float(i + 1) / 6.f;
        const Vec3 p0 = WorldBuilder::archPoint({midX - 0.18f, 0.f, elbowZ}, {0, 0, 1}, hw * 2.f, spring, rise, t0);
        const Vec3 p1 = WorldBuilder::archPoint({midX - 0.18f, 0.f, elbowZ}, {0, 0, 1}, hw * 2.f, spring, rise, t1);
        w.tiledQuad(p0, p1, p1 + Vec3{0.36f, 0, 0}, p0 + Vec3{0.36f, 0, 0}, pal.curb, 0.9f);
    }
}

// Monumental Vesper Ossuary Dungeon Portal anchoring District 4 (Ossuary Gate Forecourt).
inline void emitOssuaryDungeonPortal(WorldBuilder& w, const CityDistrict& d, const CityPalette& pal, bool addLights) {
    if (!d.hasOssuaryPortal) return;
    const Vec3 c = d.ossuaryPortalCenter;
    const Vec3 in = d.ossuaryPortalInward; // {0, 0, +1}
    const Vec3 right{1.f, 0.f, 0.f};
    const float hw = d.ossuaryPortalHalfWidth;
    const float spring = 2.55f, rise = 1.25f;
    const float gateTop = 5.45f;

    // Deep recessed dark stone dungeon portal threshold — fully enclosed floor,
    // side walls, ceiling vault cap, and tall backing wall so ZERO sky leaks above the arch!
    const Vec3 back = c - in * 1.95f;
    const Paint voidDark{Slate, {.024f, .028f, .038f}};
    const Paint tunnelStone{Ashlar, {.11f, .11f, .13f}};
    const Paint deepGlow{Lozenge, {.24f, .52f, .48f}, true};
    const float tunnelH = gateTop + 0.15f;
    // Floor
    w.tiledQuad(c - right * hw, c + right * hw, back + right * hw, back - right * hw, pal.cobble, 1.1f);
    // Tall dark backing wall
    w.tiledQuad(back - right * (hw + 0.25f), back + right * (hw + 0.25f),
                back + right * (hw + 0.25f) + up * tunnelH, back - right * (hw + 0.25f) + up * tunnelH, voidDark, 1.2f);
    // Left & right dark tunnel return walls
    w.tiledQuad(c - right * hw, back - right * hw, back - right * hw + up * tunnelH, c - right * hw + up * tunnelH, tunnelStone, 1.2f);
    w.tiledQuad(back + right * hw, c + right * hw, c + right * hw + up * tunnelH, back + right * hw + up * tunnelH, tunnelStone, 1.2f);
    // Solid dark ceiling vault cap sealing the top of the recessed tunnel completely
    const float capY = spring + rise + 0.12f;
    w.tiledQuad(c - right * (hw + 0.25f) + up * capY, c + right * (hw + 0.25f) + up * capY,
                back + right * (hw + 0.25f) + up * capY, back - right * (hw + 0.25f) + up * capY, voidDark, 1.2f);
    // Top coping roof slab sealing the gatehouse wall above the portal crown
    w.tiledQuad(c - right * (hw + 0.45f) + up * gateTop + in * 0.08f,
                c + right * (hw + 0.45f) + up * gateTop + in * 0.08f,
                back + right * (hw + 0.45f) + up * gateTop,
                back - right * (hw + 0.45f) + up * gateTop, pal.parapetCap, 1.1f);
    // Faint beckoning teal ossuary lantern glow deep inside the dark dungeon portal.
    w.quad(back - right * 0.24f + up * 1.45f + in * 0.04f,
           back + right * 0.24f + up * 1.45f + in * 0.04f,
           back + right * 0.24f + up * 2.25f + in * 0.04f,
           back - right * 0.24f + up * 2.25f + in * 0.04f, deepGlow);

    // Triple-stepped gothic stone archivolt & gatehouse wall!
    w.arch(c + in * 0.06f, right, hw * 2.f, spring, rise, 0.22f, pal.parapetCap, true, gateTop, &pal.lowerStone, 1.2f);
    w.arch(c - in * 0.35f, right, hw * 1.82f, spring - 0.08f, rise - 0.08f, 0.18f, pal.curb, true, gateTop, &pal.lowerStone, 1.2f);
    // Solid curved intrados stone soffit between outer and inner arch faces.
    for (int i = 0; i < 12; ++i) {
        const float t0 = -1.f + float(i) / 6.f;
        const float t1 = -1.f + float(i + 1) / 6.f;
        const Vec3 p0 = WorldBuilder::archPoint(c + in * 0.06f, right, hw * 2.f, spring, rise, t0);
        const Vec3 p1 = WorldBuilder::archPoint(c + in * 0.06f, right, hw * 2.f, spring, rise, t1);
        w.tiledQuad(p0, p1, p1 - in * 0.44f, p0 - in * 0.44f, pal.curb, 0.9f);
    }

    // Heavy raised wrought-iron portcullis teeth & lattice hanging in the upper arch.
    const float portBot = 2.25f;
    for (int i = -4; i <= 4; ++i) {
        const float x = float(i) * (hw * 0.21f);
        const float topY = WorldBuilder::archPoint(c, right, hw * 1.9f, spring, rise, x / hw).y;
        w.rod(c + right * x + up * portBot - in * 0.14f,
              c + right * x + up * topY - in * 0.14f, 0.028f, pal.darkIron);
        // Sharp iron spike tip
        w.shaft(c + right * x + up * portBot - in * 0.14f,
                c + right * x + up * (portBot - 0.20f) - in * 0.14f, 0.032f, 0.0f, pal.darkIron, 4);
    }
    for (float barY : {portBot + 0.06f, portBot + 0.56f, portBot + 1.06f}) {
        w.rod(c - right * (hw * 0.92f) + up * barY - in * 0.14f,
              c + right * (hw * 0.92f) + up * barY - in * 0.14f, 0.032f, pal.darkIron);
    }

    // Twin monumental flanking stone gatehouse watch-towers with steep slate spires.
    for (float s : {-1.f, 1.f}) {
        const Vec3 towerBase = c + right * (s * (hw + 0.68f)) - in * 0.28f;
        w.block(towerBase + up * 3.4f, {0.58f, 3.4f, 0.62f}, pal.lowerStone, 1.3f);
        w.block(towerBase + up * 6.95f, {0.66f, 0.18f, 0.70f}, pal.parapetCap, 0.9f);
        // Steep gothic octagonal slate spire + brass finial.
        w.shaft(towerBase + up * 7.12f, towerBase + up * 9.85f, 0.72f, 0.04f, pal.slateRoof, 6);
        w.shaft(towerBase + up * 9.85f, towerBase + up * 10.35f, 0.06f, 0.0f, pal.brassTrim, 4);
        // Tall glowing arrow-slit lancet on tower face.
        const Vec3 slit = towerBase + in * 0.64f + up * 4.25f;
        w.quad(slit - right * 0.14f - up * 0.62f, slit + right * 0.14f - up * 0.62f,
               slit + right * 0.14f + up * 0.62f, slit - right * 0.14f + up * 0.62f, pal.windowGlow);
        // Oxblood infirmary heraldic banner hung flat on tower masonry.
        const Vec3 ban = towerBase + in * 0.66f + up * 2.55f;
        w.quad(ban - right * 0.26f - up * 0.95f, ban + right * 0.26f - up * 0.95f,
               ban + right * 0.26f + up * 0.65f, ban - right * 0.26f + up * 0.65f, pal.oxblood);
        w.rod(ban - right * 0.34f + up * 0.66f, ban + right * 0.34f + up * 0.66f, 0.032f, pal.brassTrim);

        // Twin glowing bronze sanctuary braziers flanking the Ossuary threshold.
        const Vec3 braz = c + right * (s * (hw + 0.34f)) + in * 0.42f;
        w.shaft(braz, braz + up * 0.92f, 0.22f, 0.16f, pal.curb, 6);
        w.shaft(braz + up * 0.92f, braz + up * 1.16f, 0.15f, 0.26f, pal.darkIron, 6);
        const Paint emberGlow{Copper, {1.0f, .44f, .10f}, true};
        w.shaft(braz + up * 1.12f, braz + up * 1.38f, 0.18f, 0.02f, emberGlow, 6);
        if (addLights) {
            w.fixture(FixtureKind::Ember, braz + up * 1.32f, {0, -1, 0});
        }
    }

    // Carved stone reliquary tympanum plaque above the Ossuary Gate crown.
    const Vec3 crown = c + up * (spring + rise + 0.72f) + in * 0.14f;
    w.block(crown, {0.95f, 0.42f, 0.14f}, pal.parapetCap, 0.8f);
    w.hoop(crown + in * 0.16f, right, up, 0.30f, 0.055f, pal.brassTrim, 12);
}

inline vr::DungeonArt buildDistrictSolid(const CityDistrict& d, uint32_t seed, OutdoorWeather weather, bool addLights) {
    WorldBuilder w;
    const CityPalette pal = paletteFor(d.kind, weather);

    emitStreetFloors(w, d, pal);

    for (size_t i = 0; i < d.room.edges.size(); ++i) {
        emitStreetFacade(w, d, d.room.edges[i], pal, seed, int(i), addLights);
    }

    // Frame every open street portal with a solid gothic stone archway.
    emitStreetArchway(w, d, d.room.entry, true, pal, addLights && d.kind != DistrictKind::MourningViaduct);
    emitStreetArchway(w, d, d.room.exit, false, pal, addLights);
    if (d.room.branch) {
        emitStreetArchway(w, d, *d.room.branch, false, pal, false);
    }

    // District architectural set-pieces.
    if (d.kind == DistrictKind::VaultedAlley) {
        emitAlleyOverheadArches(w, d, pal);
    } else if (d.kind == DistrictKind::OssuaryGate) {
        emitOssuaryDungeonPortal(w, d, pal, addLights);
    }

    return w.take();
}

// Clip a triangle mesh strictly beyond a portal plane (dot(p - origin, out) >= zMin)
// and within maxDepth, ensuring zero triangles poke backward into the viewer's street.
inline void appendClippedBeyond(iron::WorldMesh& dst, const iron::WorldMesh& src,
                                const PortalTransform& xf, float maxDepth = 12.5f) {
    constexpr float zMin = 0.004f;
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
        // Clip triangle against plane z = zMin.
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

} // namespace art_detail

inline CityArt buildCityArt(const CityLayout& layout, int districtIndex, OutdoorWeather weather) {
    const auto& d = layout.district(districtIndex);
    const uint32_t seed = layout.seed();

    // 1. Active district's solid street architecture.
    auto solid = art_detail::buildDistrictSolid(d, seed, weather, true);

    CityArt result{};
    result.weather = weather;
    result.mesh = std::move(solid.mesh);
    result.fixtures = std::move(solid.fixtures);
    result.outdoorSkyStart = result.mesh.size();

    // 2. Continuous street-to-street GateVista portals for every connected gate.
    auto addVistaFor = [&](const Gate& gate, bool isEntry) {
        if (gate.destination < 0) return;
        const auto xf = layout.portalTransform(districtIndex, gate.destination);
        if (!xf) return;
        const auto& dest = layout.district(gate.destination);
        auto nextSolid = art_detail::buildDistrictSolid(dest, seed, weather, true);

        const size_t first = result.beyond.size();
        art_detail::appendClippedBeyond(result.beyond, nextSolid.mesh, *xf, 10.5f);

        // 2nd-hop street continuation past the destination's far open gates so
        // straight-through sightlines recede cleanly into gothic streets instead of ending abruptly.
        auto extendHop = [&](const Gate& farGate, bool farEntry) {
            if (farGate.destination < 0 || farGate.destination == districtIndex) return;
            const Vec3 farOut = iron::unit(farEntry ? (farGate.forward * -1.f) : farGate.forward, {0, 0, -1});
            const Vec3 farOriginA = xf->pointBtoA(farGate.center);
            const Vec3 farOutA = iron::unit(xf->vectorBtoA(farOut), xf->outwardA);
            if (iron::dot(farOriginA - xf->centerA, xf->outwardA) <= 0.10f) return;
            const auto farPal = art_detail::paletteFor(layout.district(farGate.destination).kind, weather);
            vr::masonry::Workshop hop(farOriginA, farOutA);
            const float hw = farGate.halfWidth + 0.25f;
            const float run = 3.8f;
            const float wallH = 5.8f;
            hop.tiledQuad({-hw, 0, 0}, {hw, 0, 0}, {hw, 0, run}, {-hw, 0, run}, farPal.cobble, 1.3f);
            hop.tiledQuad({-hw, 0, run}, {-hw, 0, 0}, {-hw, wallH, 0}, {-hw, wallH, run}, farPal.lowerStone, 1.4f);
            hop.tiledQuad({hw, 0, 0}, {hw, 0, run}, {hw, wallH, run}, {hw, wallH, 0}, farPal.lowerStone, 1.4f);
            hop.arch({0, 0, run * 0.55f}, {1, 0, 0}, hw * 1.85f, 2.2f, 0.68f, 0.16f, farPal.curb, true, 4.2f, &farPal.lowerStone, 1.2f);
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

        // Vista portal opening matches the stone archway throat cleanly.
        const float vistaHeight = d.archClearance + 0.06f;
        result.vistas.push_back({
            xf->centerA,
            xf->outwardA,
            xf->halfWidth + 0.02f,
            vistaHeight,
            gate.destination,
            first,
            result.beyond.size() - first,
            seed,
            std::move(mappedFixtures),
            true, // All city districts are outdoor sky-lit streets!
            0,
            0
        });
    };

    addVistaFor(d.room.entry, true);
    addVistaFor(d.room.exit, false);
    if (d.room.branch) addVistaFor(*d.room.branch, false);

    // 3. Unbroken 360-degree gothic city roofscape skyline + active weather dome
    //    (MistyDay horizon mist / RainyStorm forked lightning & slanted rain / MoonlitNight moon & stars)
    //    sized strictly outside ALL GateVista street geometry so roofscape piers and
    //    parapet rods NEVER intersect an adjacent street vista!
    float maxVistaRadius = std::hypot(d.virtualHalfX, d.virtualHalfZ) + 1.5f;
    for (const auto& v : result.beyond) {
        maxVistaRadius = std::max(maxVistaRadius, std::hypot(v.position.x, v.position.z));
    }
    // roofscape() places its innermost pier ring at nearR = hypot(x,z) + 3.6f (quay wall at nearR - 1.4f).
    // Ensure quay wall & near piers sit safely outside maxVistaRadius with >= 1.2m buffer.
    const float desiredBaseR = std::max(14.5f, maxVistaRadius - 1.0f);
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
    // Ensure crisp readable outdoor twilight/mist/storm exposure across all 5 streets.
    if (weather == OutdoorWeather::MistyDay) {
        lights.ambient = {std::max(lights.ambient.x, 0.34f),
                          std::max(lights.ambient.y, 0.37f),
                          std::max(lights.ambient.z, 0.41f)};
        lights.fogColor = {0.48f, 0.53f, 0.58f};
        lights.fogDensity = 0.036f;
    } else if (weather == OutdoorWeather::RainyStorm) {
        lights.ambient = lights.ambient + Vec3{0.05f, 0.06f, 0.08f};
    } else {
        // MoonlitNight: rich indigo moonlight so silhouettes, wet cobbles & glowing lamps pop!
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
