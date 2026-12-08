// Encounter-free, 1:1 physical room-scale non-Euclidean Gothic City & Streets
// navigation graph. Every walkable floor vertex and every gate threshold across
// all 5 gothic districts fits strictly inside the headset's calibrated Guardian
// playspace [-W/2, +W/2] x [-D/2, +D/2] (including tight 1.40x2.20 m rooms!),
// folding continuous streets around clean L-turns, U-turns, and reciprocal
// portals with zero joystick locomotion, zero scale gain, and zero yaw snaps.
#pragma once

#include "dungeon_layout.hpp"
#include "dungeon_light.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace vesper::city {

using iron::Vec3;
using dungeon::DungeonRoom;
using dungeon::Gate;
using dungeon::Playspace;
using dungeon::Surface;
using dungeon::WalkRect;
using dungeon::WallEdge;
using dungeon::seamTolerance;

enum class DistrictKind : uint8_t {
    HighStreet = 0,       // Cobblestone High Street
    VaultedAlley = 1,     // Narrow Alleyway & Vaulted Passage
    CisternPlaza = 2,     // Cathedral Cistern Plaza
    MourningViaduct = 3,  // Mourning Viaduct / Stone Footbridge
    OssuaryGate = 4       // Ossuary Gate Forecourt
};

inline constexpr int cityDistrictCount = 5;

inline constexpr const char* districtName(int index) noexcept {
    switch (index) {
        case 0: return "Cobblestone High Street";
        case 1: return "Narrow Vaulted Alleyway";
        case 2: return "Cathedral Cistern Plaza";
        case 3: return "Mourning Viaduct";
        case 4: return "Ossuary Gate Forecourt";
        default: return "Gothic Quarter";
    }
}

inline constexpr const char* districtSlug(int index) noexcept {
    switch (index) {
        case 0: return "high_street";
        case 1: return "vaulted_alley";
        case 2: return "cistern_plaza";
        case 3: return "mourning_viaduct";
        case 4: return "ossuary_gate";
        default: return "city";
    }
}

// Map each outdoor city street district to a Vesper Ossuary lighting style
// and district soundscape bed so weather selection matches the engine contract.
inline constexpr unsigned districtLightStyle(int index) noexcept {
    switch (index) {
        case 0: return 0u; // Quarantine Close (draft, wind, leaves)
        case 1: return 4u; // Flooded Chancel (damp cobbled wynd, mist, drips)
        case 2: return 3u; // Winter Conservatory (rain, cistern square)
        case 3: return 6u; // Mourning Viaduct (exposed parapet wind, storm)
        case 4: return 5u; // Astral Scriptorium / Ossuary approach
        default: return 0u;
    }
}

inline constexpr std::string_view districtSoundscape(int index) noexcept {
    return vr::districtSoundscape(districtLightStyle(index));
}

inline uint32_t cityHash(uint32_t seed, uint32_t salt) noexcept {
    uint32_t x = seed ^ (salt * 0x9e3779b9u);
    x ^= x >> 16;
    x *= 0x21f0aaadu;
    x ^= x >> 15;
    x *= 0x735a2d97u;
    return x ^ (x >> 15);
}

inline float wrapAngle(float radians) noexcept {
    while (radians > iron::pi) radians -= 2.f * iron::pi;
    while (radians <= -iron::pi) radians += 2.f * iron::pi;
    return radians;
}

// Rigid horizontal portal transform connecting district A's gate to district B's
// reciprocal gate. Because all city districts share the exact 1:1 physical STAGE
// coordinate frame, connected portals sit at identical world positions with
// opposite outward/inward normals (yawDeltaAtoB == 0, pointBtoA(p) == p).
struct PortalTransform {
    int fromDistrict = -1;
    int toDistrict = -1;
    Vec3 centerA{};
    Vec3 outwardA{0, 0, -1};
    Vec3 rightA{1, 0, 0};
    Vec3 centerB{};
    Vec3 inwardB{0, 0, -1};
    Vec3 rightB{1, 0, 0};
    float halfWidth = 0.f;
    float yawDeltaAtoB = 0.f;

    Vec3 pointBtoA(Vec3 pB) const noexcept {
        const Vec3 d = pB - centerB;
        const float x = iron::dot(d, rightB);
        const float z = iron::dot(d, inwardB);
        return centerA + rightA * x + Vec3{0.f, d.y, 0.f} + outwardA * z;
    }
    Vec3 vectorBtoA(Vec3 vB) const noexcept {
        const float x = iron::dot(vB, rightB);
        const float z = iron::dot(vB, inwardB);
        return rightA * x + Vec3{0.f, vB.y, 0.f} + outwardA * z;
    }
    Vec3 pointAtoB(Vec3 pA) const noexcept {
        const Vec3 d = pA - centerA;
        const float x = iron::dot(d, rightA);
        const float z = iron::dot(d, outwardA);
        return centerB + rightB * x + Vec3{0.f, d.y, 0.f} + inwardB * z;
    }
    Vec3 vectorAtoB(Vec3 vA) const noexcept {
        const float x = iron::dot(vA, rightA);
        const float z = iron::dot(vA, outwardA);
        return rightB * x + Vec3{0.f, vA.y, 0.f} + inwardB * z;
    }
};

struct FloorGateAnchor {
    int floor = 0;               // 0..7 (displayed as Roman numerals I..VIII)
    Vec3 position{};             // Grounded base position on the raised forecourt kerb
    Vec3 glyphCenter{};          // Reachable chest-height touch/sigil center (~y = 1.14 m)
    Vec3 standPosition{};        // Nearest walkable floor point directly in front of this glyph
    Vec3 forward{1, 0, 0};       // Inward unit normal facing toward the player in the forecourt
    float interactRadius = 0.18f;
};

struct CityDistrict {
    int index = 0;
    DistrictKind kind = DistrictKind::HighStreet;
    DungeonRoom room{};              // Strictly physical walkable geometry inside [-W/2, +W/2] x [-D/2, +D/2]
    std::vector<WalkRect> visualFloors; // Walkable floors + visual-only raised outer sidewalks/plaza courts
    std::vector<WallEdge> visualEdges;  // Watertight visual facade boundary for city_art.hpp
    std::vector<WallEdge> curbEdges;    // Raised kerb dividers between walkable street and decorative sidewalk
    float streetHalfWidth = 0.65f;
    float facadeHeight = 6.2f;
    float curbWidth = 0.14f;
    float archClearance = 2.60f;
    float turnSign = 1.f;
    float branchSide = 1.f;
    bool swapAxes = false;
    float playHalfU = 0.67f;         // Physical half-span along narrow axis u
    float playHalfV = 1.07f;         // Physical half-span along long axis v
    float sidewalkDepth = 0.f;       // Visual-only outer sidewalk/court margin beyond outer non-portal wall
    float virtualHalfX = 1.2f;       // Physical half-width (hx)
    float virtualHalfZ = 1.2f;       // Physical half-depth (hz)
    bool hasOssuaryPortal = false;
    Vec3 ossuaryPortalCenter{};
    Vec3 ossuaryPortalInward{0, 0, 1};
    float ossuaryPortalHalfWidth = 0.85f;
    Vec3 ossuaryPortalTriggerCenter{};
    float ossuaryPortalTriggerRadius = 0.34f;
    std::array<FloorGateAnchor, 8> floorGates{};
    bool hasStorageChest = false;
    Vec3 storageChestPos{};
    Vec3 storageChestForward{0, 0, -1};
    Vec3 storageChestStandPos{};
    Vec3 fountainCenter{};
    bool hasFountainCourt = false;
    Vec3 defaultSpawn{};
    Vec3 defaultLookDir{0, 0, -1};

    // Map canonical district (u, v) to 1:1 physical world/stage (x, z).
    Vec3 canonicalToWorld(float u, float v, float y = 0.f) const noexcept {
        const float su = turnSign * u;
        if (!swapAxes) return {su, y, v};
        return {-v, y, su};
    }
    Vec3 canonicalDirToWorld(float du, float dv) const noexcept {
        const float sdu = turnSign * du;
        if (!swapAxes) return {sdu, 0.f, dv};
        return {-dv, 0.f, sdu};
    }

    // Check if a point lies on any visual floor (walkable street or raised outer sidewalk/court).
    bool onVisualFloor(Vec3 p) const noexcept {
        for (const auto& r : visualFloors) {
            if (r.contains({p.x, 0.f, p.z})) return true;
        }
        return room.walkable(p);
    }
    float visualFloorHeight(float x, float z) const noexcept {
        if (room.walkable({x, 0.f, z})) return room.height(x, z);
        for (const auto& r : visualFloors) {
            if (r.contains({x, 0.f, z})) return r.height(x, z);
        }
        return room.height(x, z);
    }
};

struct CrossingEvent {
    int fromDistrict = -1;
    int toDistrict = -1;
    Vec3 arrivalWorld{};
    Vec3 arrivalForward{0, 0, -1};
    float yawDelta = 0.f;
};

namespace detail {

// Extract exact watertight boundary WallEdges from an arbitrary union of
// axis-aligned WalkRects, automatically subtracting open Gate spans and merging
// collinear wall runs. Every resulting WallEdge has inward normal
// unit({-(b.z - a.z), 0, b.x - a.x}) matching DungeonRoom's exact contract.
inline std::vector<WallEdge> buildWatertightEdges(
    const std::vector<WalkRect>& floors,
    const std::vector<const Gate*>& openGates) {
    constexpr float eps = 1e-4f;
    std::vector<float> xs, zs;
    xs.reserve(floors.size() * 2 + openGates.size() * 3);
    zs.reserve(floors.size() * 2 + openGates.size() * 3);
    for (const auto& r : floors) {
        xs.push_back(r.minX);
        xs.push_back(r.maxX);
        zs.push_back(r.minZ);
        zs.push_back(r.maxZ);
    }
    for (const Gate* g : openGates) {
        if (!g || g->destination < 0) continue;
        if (std::abs(g->forward.z) > 0.5f) {
            xs.push_back(g->center.x - g->halfWidth);
            xs.push_back(g->center.x + g->halfWidth);
            zs.push_back(g->center.z);
        } else {
            zs.push_back(g->center.z - g->halfWidth);
            zs.push_back(g->center.z + g->halfWidth);
            xs.push_back(g->center.x);
        }
    }
    auto dedupe = [](std::vector<float>& vals) {
        std::sort(vals.begin(), vals.end());
        std::vector<float> out;
        for (float v : vals) {
            if (out.empty() || std::abs(v - out.back()) > 5e-4f) out.push_back(v);
        }
        vals = std::move(out);
    };
    dedupe(xs);
    dedupe(zs);

    const int nx = std::max(0, int(xs.size()) - 1);
    const int nz = std::max(0, int(zs.size()) - 1);
    auto cellOwner = [&](int ix, int iz) -> int {
        if (ix < 0 || ix >= nx || iz < 0 || iz >= nz) return -1;
        const float cx = 0.5f * (xs[ix] + xs[ix + 1]);
        const float cz = 0.5f * (zs[iz] + zs[iz + 1]);
        for (int k = 0; k < int(floors.size()); ++k) {
            const auto& r = floors[k];
            if (cx >= r.minX - eps && cx <= r.maxX + eps &&
                cz >= r.minZ - eps && cz <= r.maxZ + eps) {
                return k;
            }
        }
        return -1;
    };

    auto coveredByGate = [&](Vec3 a, Vec3 b) -> bool {
        const Vec3 mid = (a + b) * 0.5f;
        const bool horiz = std::abs(b.z - a.z) < 1e-3f;
        for (const Gate* g : openGates) {
            if (!g || g->destination < 0) continue;
            if (horiz && std::abs(g->forward.z) > 0.5f) {
                if (std::abs(mid.z - g->center.z) < 2e-3f &&
                    mid.x >= g->center.x - g->halfWidth - 1e-3f &&
                    mid.x <= g->center.x + g->halfWidth + 1e-3f)
                    return true;
            } else if (!horiz && std::abs(g->forward.x) > 0.5f) {
                if (std::abs(mid.x - g->center.x) < 2e-3f &&
                    mid.z >= g->center.z - g->halfWidth - 1e-3f &&
                    mid.z <= g->center.z + g->halfWidth + 1e-3f)
                    return true;
            }
        }
        return false;
    };

    std::vector<WallEdge> raw;
    for (int iz = 0; iz <= nz; ++iz) {
        for (int ix = 0; ix < nx; ++ix) {
            const int ownerPos = cellOwner(ix, iz);
            const int ownerNeg = cellOwner(ix, iz - 1);
            if ((ownerPos >= 0) == (ownerNeg >= 0)) continue;
            const int owner = ownerPos >= 0 ? ownerPos : ownerNeg;
            const auto& fl = floors[owner];
            const float x0 = xs[ix], x1 = xs[ix + 1], z = zs[iz];
            const Vec3 p0{x0, fl.height(x0, z), z};
            const Vec3 p1{x1, fl.height(x1, z), z};
            const Vec3 a = (ownerPos >= 0) ? p0 : p1;
            const Vec3 b = (ownerPos >= 0) ? p1 : p0;
            if (!coveredByGate(a, b)) raw.push_back({a, b, fl.surface});
        }
    }
    for (int ix = 0; ix <= nx; ++ix) {
        for (int iz = 0; iz < nz; ++iz) {
            const int ownerPos = cellOwner(ix, iz);
            const int ownerNeg = cellOwner(ix - 1, iz);
            if ((ownerPos >= 0) == (ownerNeg >= 0)) continue;
            const int owner = ownerPos >= 0 ? ownerPos : ownerNeg;
            const auto& fl = floors[owner];
            const float x = xs[ix], z0 = zs[iz], z1 = zs[iz + 1];
            const Vec3 p0{x, fl.height(x, z0), z0};
            const Vec3 p1{x, fl.height(x, z1), z1};
            const Vec3 a = (ownerPos >= 0) ? p1 : p0;
            const Vec3 b = (ownerPos >= 0) ? p0 : p1;
            if (!coveredByGate(a, b)) raw.push_back({a, b, fl.surface});
        }
    }

    bool merged = true;
    while (merged) {
        merged = false;
        for (size_t i = 0; i < raw.size() && !merged; ++i) {
            for (size_t j = 0; j < raw.size() && !merged; ++j) {
                if (i == j) continue;
                const auto& e0 = raw[i];
                const auto& e1 = raw[j];
                if (e0.surface != e1.surface) continue;
                if (iron::length(e0.b - e1.a) > 2e-3f) continue;
                const Vec3 d0 = iron::unit(e0.b - e0.a);
                const Vec3 d1 = iron::unit(e1.b - e1.a);
                if (iron::dot(d0, d1) > 0.9995f) {
                    raw[i].b = e1.b;
                    raw.erase(raw.begin() + ptrdiff_t(j));
                    merged = true;
                }
            }
        }
    }
    return raw;
}

} // namespace detail

class CityLayout {
    uint32_t seed_ = 137u;
    Playspace area_{2.4f, 2.4f};
    float margin_ = 0.03f;
    float hx_ = 1.17f;
    float hz_ = 1.17f;
    float hu_ = 1.17f;
    float hv_ = 1.17f;
    bool swapAxes_ = false;
    float chirality_ = 1.f;
    std::array<CityDistrict, cityDistrictCount> districts_{};

    int current_ = 0;
    int arrivedFrom_ = -1;
    bool armed_ = false;
    mutable int jambDeferredGate_ = -1;
    Vec3 feet_{};
    Vec3 stageOffset_{};
    std::optional<Vec3> previousStage_;
    uint64_t revision_ = 1;
    uint32_t visitedMask_ = 1u;
    int crossingCount_ = 0;

    Vec3 toWorld(float u, float v, float y = 0.f) const noexcept {
        const float su = chirality_ * u;
        if (!swapAxes_) return {su, y, v};
        return {-v, y, su};
    }

    Vec3 dirToWorld(float du, float dv) const noexcept {
        const float sdu = chirality_ * du;
        if (!swapAxes_) return {sdu, 0.f, dv};
        return {-dv, 0.f, sdu};
    }

    WalkRect rectToWorld(float u0, float u1, float v0, float v1,
                         float base = 0.f, float slopeU = 0.f, float slopeV = 0.f,
                         Surface surf = Surface::Stone) const noexcept {
        const Vec3 p0 = toWorld(u0, v0);
        const Vec3 p1 = toWorld(u1, v1);
        const float minX = std::min(p0.x, p1.x);
        const float maxX = std::max(p0.x, p1.x);
        const float minZ = std::min(p0.z, p1.z);
        const float maxZ = std::max(p0.z, p1.z);
        const float slopeX = swapAxes_ ? (-slopeV) : (chirality_ * slopeU);
        const float slopeZ = swapAxes_ ? (chirality_ * slopeU) : slopeV;
        return {minX, maxX, minZ, maxZ, base, slopeX, slopeZ, surf};
    }

    Vec3 boundStage(Vec3 s) const noexcept {
        return {std::clamp(s.x, -hx_, hx_), s.y, std::clamp(s.z, -hz_, hz_)};
    }

    void buildAll() {
        // Strict physical Guardian envelope: every walkable vertex and gate
        // threshold fits strictly inside [-W/2, +W/2] x [-D/2, +D/2] with >= margin_ clearance.
        margin_ = std::min(0.03f, 0.05f * std::min(area_.width, area_.depth));
        hx_ = area_.width * 0.5f - margin_;
        hz_ = area_.depth * 0.5f - margin_;
        swapAxes_ = (hx_ > hz_);
        hu_ = swapAxes_ ? hz_ : hx_;
        hv_ = swapAxes_ ? hx_ : hz_;
        chirality_ = (cityHash(seed_, 11u) & 1u) ? 1.f : -1.f;

        // Shared canonical portal geometry inside [-hu_, +hu_] x [-hv_, +hv_]:
        //   G40 (4 -> 0): (0, +vBay),        crossing +u (East)
        //   G01 (0 -> 1): (+0.5*hu_, 0),     crossing -v (North) -- straight-through spine!
        //   G12 (1 -> 2): (0, -vBay),        crossing -u (West)
        //   G23 (2 -> 3): (0, +vBridgeGate), crossing +u (East)
        //   G34 (3 -> 4): (0, -vBridgeGate), crossing -u (West)
        // Zero blind inner-corner jogs, zero protruding corner piers, 100% Guardian coverage,
        // and every doorway sits strictly inside [-hx_, +hx_] x [-hz_, +hz_].
        const float vBay = 0.5f * hv_;
        const float wEW = std::clamp(0.5f * hv_ - 0.06f, 0.24f, 0.78f);

        const float uSpine = 0.5f * hu_;
        const float wNS = std::clamp(0.5f * hu_ - 0.03f, 0.22f, 0.88f);

        const float maxBridgeW = std::min(wEW, std::max(0.18f, 0.28f * hv_));
        const float wBridge = std::clamp(maxBridgeW, 0.18f, 0.62f);
        const float vBridgeGate = hv_ - wBridge - 0.04f;
        const float vStairBot = std::max(0.18f, vBridgeGate - wBridge - 0.02f);
        const float vDeck = vStairBot * 0.34f;
        const float deckY = 0.44f;

        auto finalizeDistrict = [&](CityDistrict& d,
                                    const std::vector<const Gate*>& gates,
                                    const std::vector<WalkRect>& extraVisualFloors) {
            d.turnSign = chirality_;
            d.branchSide = chirality_;
            d.swapAxes = swapAxes_;
            d.playHalfU = hu_;
            d.playHalfV = hv_;
            d.virtualHalfX = hx_;
            d.virtualHalfZ = hz_;

            d.room.outdoors = true;
            d.room.safeRoom = true;
            d.room.windowAmbushEligible = false;
            d.room.doppelgangerEligible = false;
            d.room.level = int(districtLightStyle(d.index));
            d.room.index = d.index;
            d.room.part = d.index;
            d.room.edges = detail::buildWatertightEdges(d.room.floors, gates);

            // Visual envelope = walkable street floors + raised decorative sidewalks/courts.
            d.visualFloors = d.room.floors;
            d.visualFloors.insert(d.visualFloors.end(), extraVisualFloors.begin(), extraVisualFloors.end());
            d.visualEdges = detail::buildWatertightEdges(d.visualFloors, gates);

            // Extract curb divider edges: walkable edges that border a visual-only sidewalk slab.
            d.curbEdges.clear();
            for (const auto& e : d.room.edges) {
                const Vec3 mid = (e.a + e.b) * 0.5f;
                const Vec3 in = iron::unit({-(e.b.z - e.a.z), 0.f, e.b.x - e.a.x});
                const Vec3 probeOut = mid - in * 0.06f;
                bool touchesSidewalk = false;
                for (const auto& sv : extraVisualFloors) {
                    if (sv.contains({probeOut.x, 0.f, probeOut.z}) &&
                        sv.height(probeOut.x, probeOut.z) > std::min(e.a.y, e.b.y) + 0.02f) {
                        touchesSidewalk = true;
                        break;
                    }
                }
                if (touchesSidewalk) d.curbEdges.push_back(e);
            }

            float minX = 1e6f, maxX = -1e6f, minZ = 1e6f, maxZ = -1e6f;
            for (const auto& r : d.room.floors) {
                minX = std::min(minX, r.minX);
                maxX = std::max(maxX, r.maxX);
                minZ = std::min(minZ, r.minZ);
                maxZ = std::max(maxZ, r.maxZ);
            }
            d.room.navigableBounds = {minX, maxX, minZ, maxZ, 0.f, 0.f, 0.f, Surface::Stone};
            d.room.hasNavigableBounds = true;
        };

        // ------------------------------------------------------------------
        // 0. Cobblestone High Street (Clean straight-through L-avenue: G40 East -> G01 North)
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 0;
            d.kind = DistrictKind::HighStreet;
            d.streetHalfWidth = uSpine;
            d.facadeHeight = 6.6f;
            d.curbWidth = 0.14f;
            d.archClearance = 2.75f;
            d.room.halfWidth = uSpine;
            const float sw = std::clamp(1.38f - 0.22f * hu_, 0.65f, 1.24f);
            d.sidewalkDepth = sw;

            // Single clean walkable rectangle [0, +hu_] x [0, +hv_] — zero blind inner jogs!
            d.room.floors.push_back(rectToWorld(0.f, hu_, 0.f, hv_));

            // Visual-only raised outer sidewalks along non-portal East (+hu) & South (+hv) flanks.
            std::vector<WalkRect> visualExtra;
            visualExtra.push_back(rectToWorld(hu_, hu_ + sw, 0.f, hv_ + sw, 0.08f));
            visualExtra.push_back(rectToWorld(0.f, hu_, hv_, hv_ + sw, 0.08f));

            d.room.entry = {toWorld(0.f, vBay),   dirToWorld(1.f, 0.f),  wEW, 4, 0};
            d.room.exit  = {toWorld(uSpine, 0.f), dirToWorld(0.f, -1.f), wNS, 1, 0};
            d.room.path = {
                d.room.entry.center,
                toWorld(uSpine, vBay),
                d.room.exit.center
            };
            d.defaultSpawn = toWorld(uSpine, 0.56f * hv_);
            d.defaultLookDir = dirToWorld(0.f, -1.f);
            finalizeDistrict(d, {&d.room.entry, &d.room.exit}, visualExtra);
            districts_[0] = std::move(d);
        }

        // ------------------------------------------------------------------
        // 1. Narrow Alleyway & Vaulted Passage (Clean straight-through L-wynd: G01 North -> G12 West)
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 1;
            d.kind = DistrictKind::VaultedAlley;
            d.streetHalfWidth = uSpine;
            d.facadeHeight = 7.2f;
            d.curbWidth = 0.12f;
            d.archClearance = 2.52f;
            d.room.halfWidth = uSpine;
            const float sw = std::clamp(1.12f - 0.18f * hu_, 0.52f, 1.00f);
            d.sidewalkDepth = sw;

            // Single clean walkable rectangle [0, +hu_] x [-hv_, 0] — unbroken straight vista from D0!
            d.room.floors.push_back(rectToWorld(0.f, hu_, -hv_, 0.f));

            // Visual-only raised alley kerbs along non-portal East (+hu) & North (-hv) walls.
            std::vector<WalkRect> visualExtra;
            visualExtra.push_back(rectToWorld(hu_, hu_ + sw, -hv_ - sw, 0.f, 0.08f));
            visualExtra.push_back(rectToWorld(0.f, hu_, -hv_ - sw, -hv_, 0.08f));

            d.room.entry = {toWorld(uSpine, 0.f), dirToWorld(0.f, -1.f), wNS, 0, 0};
            d.room.exit  = {toWorld(0.f, -vBay),  dirToWorld(-1.f, 0.f), wEW, 2, int(chirality_)};
            d.room.path = {
                d.room.entry.center,
                toWorld(uSpine, -vBay),
                d.room.exit.center
            };
            d.defaultSpawn = toWorld(uSpine, -0.18f * hv_);
            d.defaultLookDir = dirToWorld(0.f, -1.f);
            finalizeDistrict(d, {&d.room.entry, &d.room.exit}, visualExtra);
            districts_[1] = std::move(d);
        }

        // ------------------------------------------------------------------
        // 2. Cathedral Cistern Plaza (Grand open-air cloister & fountain court: G12 West -> G23 East)
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 2;
            d.kind = DistrictKind::CisternPlaza;
            d.streetHalfWidth = hu_ * 0.5f;
            d.facadeHeight = 7.4f;
            d.curbWidth = 0.16f;
            d.archClearance = 2.95f;
            d.room.halfWidth = hu_ * 0.5f;
            const float sw = std::clamp(2.05f - 0.22f * hu_, 1.25f, 1.90f);
            const float endMargin = 0.65f;
            d.sidewalkDepth = sw;

            // Walkable plaza promenade strictly inside [-hu_, 0] x [-hv_, +hv_].
            d.room.floors.push_back(rectToWorld(-hu_, 0.f, -hv_, hv_));

            // Visual-only grand Cathedral Fountain Court along the outer West flank!
            std::vector<WalkRect> visualExtra;
            visualExtra.push_back(rectToWorld(-hu_ - sw, -hu_, -hv_ - endMargin, hv_ + endMargin, 0.08f));
            visualExtra.push_back(rectToWorld(-hu_, 0.f, -hv_ - endMargin, -hv_, 0.08f));
            visualExtra.push_back(rectToWorld(-hu_, 0.f, hv_, hv_ + endMargin, 0.08f));

            d.room.entry = {toWorld(0.f, -vBay),       dirToWorld(-1.f, 0.f), wEW,     1, 0};
            d.room.exit  = {toWorld(0.f, vBridgeGate), dirToWorld(1.f, 0.f),  wBridge, 3, 0};
            const float uLane = -0.48f * hu_;
            d.room.path = {
                d.room.entry.center,
                toWorld(uLane, -vBay),
                toWorld(uLane, 0.f),
                toWorld(uLane, vBridgeGate),
                d.room.exit.center
            };
            d.hasFountainCourt = true;
            d.fountainCenter = toWorld(-hu_ - sw * 0.54f, 0.f, 0.08f);

            // Dedicated grounded 20-Slot City Storage Chest Sanctuary on the raised South plaza
            // apron (relocated out of District 4 Ossuary Gate Forecourt!): strictly clear of
            // physical walking lanes, open gates, and all 12 MD3 city props even at 1.40x2.20 m,
            // with comfortable 0.38 m arm reach from storageChestStandPos!
            const float chestU = -0.72f * hu_;
            const float chestV = hv_ + 0.24f;
            d.hasStorageChest = true;
            d.storageChestPos = toWorld(chestU, chestV, 0.08f);
            d.storageChestForward = dirToWorld(0.f, -1.f);
            d.storageChestStandPos = toWorld(chestU, hv_ - 0.14f, 0.f);

            d.defaultSpawn = toWorld(uLane, -0.58f * hv_);
            d.defaultLookDir = iron::unit(dirToWorld(-0.78f, 0.58f));
            finalizeDistrict(d, {&d.room.entry, &d.room.exit}, visualExtra);
            districts_[2] = std::move(d);
        }

        // ------------------------------------------------------------------
        // 3. Mourning Viaduct (Elevated stone footbridge spanning the long axis: G23 East -> G34 West)
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 3;
            d.kind = DistrictKind::MourningViaduct;
            d.streetHalfWidth = hu_ * 0.5f;
            d.facadeHeight = 1.00f; // Low carved stone parapet overlooking the 360-deg skyline!
            d.curbWidth = 0.12f;
            d.archClearance = 2.95f;
            d.room.halfWidth = hu_ * 0.5f;
            d.sidewalkDepth = 0.f;

            // Five watertight slabs spanning the full long axis [-hv_, +hv_] inside [0, +hu_]:
            //   1. South level landing [vStairBot, +hv_] (y = 0)
            d.room.floors.push_back(rectToWorld(0.f, hu_, vStairBot, hv_, 0.f, 0.f, 0.f, Surface::Stone));
            //   2. South ascending stair ramp [vDeck, vStairBot] (v decreases -> y: 0 -> deckY)
            const float slopeUp = deckY / (vDeck - vStairBot); // negative since vDeck < vStairBot
            const float baseUp = -slopeUp * vStairBot;
            d.room.floors.push_back(rectToWorld(0.f, hu_, vDeck, vStairBot, baseUp, 0.f, slopeUp, Surface::Stairs));
            //   3. Elevated central viaduct span [-vDeck, +vDeck] (y = deckY)
            d.room.floors.push_back(rectToWorld(0.f, hu_, -vDeck, vDeck, deckY, 0.f, 0.f, Surface::Bridge));
            //   4. North descending stair ramp [-vStairBot, -vDeck] (v decreases -> y: deckY -> 0)
            const float slopeDn = -deckY / (-vStairBot - (-vDeck)); // positive
            const float baseDn = -slopeDn * (-vStairBot);
            d.room.floors.push_back(rectToWorld(0.f, hu_, -vStairBot, -vDeck, baseDn, 0.f, slopeDn, Surface::Stairs));
            //   5. North level landing [-hv_, -vStairBot] (y = 0)
            d.room.floors.push_back(rectToWorld(0.f, hu_, -hv_, -vStairBot, 0.f, 0.f, 0.f, Surface::Stone));

            d.room.entry = {toWorld(0.f, vBridgeGate),  dirToWorld(1.f, 0.f),  wBridge, 2, 0};
            d.room.exit  = {toWorld(0.f, -vBridgeGate), dirToWorld(-1.f, 0.f), wBridge, 4, 0};
            const float uLane = 0.48f * hu_;
            d.room.path = {
                d.room.entry.center,
                toWorld(uLane, vBridgeGate),
                toWorld(uLane, vStairBot),
                toWorld(uLane, 0.f, deckY),
                toWorld(uLane, -vStairBot),
                toWorld(uLane, -vBridgeGate),
                d.room.exit.center
            };
            d.defaultSpawn = toWorld(uLane, 0.12f * vDeck, deckY);
            d.defaultLookDir = dirToWorld(0.f, -1.f);
            // Visual-only outer East stone viaduct deck & ramp apron (+0.58 m) so the bridge
            // opens expansively toward the 360-deg misty city skyline instead of feeling like a narrow trough!
            const float bridgeApron = std::clamp(0.72f - 0.10f * hu_, 0.48f, 0.64f);
            d.sidewalkDepth = bridgeApron;
            std::vector<WalkRect> viaductApron;
            viaductApron.push_back(rectToWorld(hu_, hu_ + bridgeApron, vStairBot, hv_, 0.f, 0.f, 0.f, Surface::Stone));
            viaductApron.push_back(rectToWorld(hu_, hu_ + bridgeApron, vDeck, vStairBot, baseUp, 0.f, slopeUp, Surface::Stairs));
            viaductApron.push_back(rectToWorld(hu_, hu_ + bridgeApron, -vDeck, vDeck, deckY, 0.f, 0.f, Surface::Bridge));
            viaductApron.push_back(rectToWorld(hu_, hu_ + bridgeApron, -vStairBot, -vDeck, baseDn, 0.f, slopeDn, Surface::Stairs));
            viaductApron.push_back(rectToWorld(hu_, hu_ + bridgeApron, -hv_, -vStairBot, 0.f, 0.f, 0.f, Surface::Stone));
            finalizeDistrict(d, {&d.room.entry, &d.room.exit}, viaductApron);
            districts_[3] = std::move(d);
        }

        // ------------------------------------------------------------------
        // 4. Ossuary Gate Forecourt (Grand dungeon entrance + return loop: G34 West -> G40 East)
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 4;
            d.kind = DistrictKind::OssuaryGate;
            d.streetHalfWidth = hu_ * 0.5f;
            d.facadeHeight = 7.6f;
            d.curbWidth = 0.16f;
            d.archClearance = 3.05f;
            d.room.halfWidth = hu_ * 0.5f;
            const float sw = std::clamp(1.75f - 0.22f * hu_, 1.05f, 1.60f);
            const float endMargin = 0.55f;
            d.sidewalkDepth = sw;

            // Walkable forecourt strictly inside [-hu_, 0] x [-hv_, +hv_].
            d.room.floors.push_back(rectToWorld(-hu_, 0.f, -hv_, hv_));

            // Visual-only ceremonial forecourt apron framing the Monumental Ossuary Dungeon Portal!
            std::vector<WalkRect> visualExtra;
            visualExtra.push_back(rectToWorld(-hu_ - sw, -hu_, -hv_ - endMargin, hv_ + endMargin, 0.08f));
            visualExtra.push_back(rectToWorld(-hu_, 0.f, -hv_ - endMargin, -hv_, 0.08f));
            visualExtra.push_back(rectToWorld(-hu_, 0.f, hv_, hv_ + endMargin, 0.08f));

            d.room.entry = {toWorld(0.f, -vBridgeGate), dirToWorld(-1.f, 0.f), wBridge, 3, 0};
            d.room.exit  = {toWorld(0.f, vBay),         dirToWorld(1.f, 0.f),  wEW,     0, 0};
            const float uLane = -0.48f * hu_;
            d.room.path = {
                d.room.entry.center,
                toWorld(uLane, -vBridgeGate),
                toWorld(uLane, 0.f),
                toWorld(uLane, vBay),
                d.room.exit.center
            };
            d.hasOssuaryPortal = true;
            d.ossuaryPortalCenter = toWorld(-hu_ - sw, 0.f, 0.08f);
            d.ossuaryPortalInward = dirToWorld(1.f, 0.f);
            d.ossuaryPortalHalfWidth = std::clamp(0.72f * hv_, 0.68f, 1.15f);
            // Walkable Dungeon Entry Portal trigger right at the central forecourt brink.
            d.ossuaryPortalTriggerCenter = toWorld(-hu_ + 0.08f, 0.f, 0.f);
            d.ossuaryPortalTriggerRadius = std::clamp(0.30f * hv_, 0.24f, 0.44f);

            // Eight diegetic Floor Gate Glyph Alcoves (I..VIII) seated along the raised West
            // forecourt kerb flanking the central Ossuary Portal — 100% outside walkable aisles
            // yet comfortably within natural 1-arm VR reach even inside a 1.40x2.20 m Guardian!
            // Floors I..IV flank the North side (-v); Floors V..VIII flank the South side (+v).
            const float innerV = std::clamp(0.30f * hv_, 0.27f, 0.44f);
            const float outerV = std::clamp(0.88f * hv_, 0.72f, 1.32f);
            for (int f = 0; f < 8; ++f) {
                const bool northFlank = (f < 4);
                const int idxInFlank = northFlank ? f : (f - 4);
                const float frac = float(idxInFlank) / 3.f;
                const float vPos = northFlank ? -(innerV + (outerV - innerV) * frac)
                                              : +(innerV + (outerV - innerV) * frac);
                FloorGateAnchor fg{};
                fg.floor = f;
                fg.position = toWorld(-hu_ - 0.15f, vPos, 0.08f);
                fg.glyphCenter = toWorld(-hu_ - 0.12f, vPos, 1.14f);
                fg.standPosition = toWorld(-hu_ + 0.09f, std::clamp(vPos, -hv_ + 0.08f, hv_ - 0.08f), 0.f);
                fg.forward = dirToWorld(1.f, 0.f);
                fg.interactRadius = 0.18f;
                d.floorGates[size_t(f)] = fg;
            }

            // District 4 stays clean and dedicated exclusively to the Ossuary Dungeon
            // Entry Gate and Floor Steles I..VIII (20-Slot Storage Chest lives in District 2).
            d.hasStorageChest = false;

            d.defaultSpawn = toWorld(uLane, 0.f);
            d.defaultLookDir = dirToWorld(-1.f, 0.f);
            finalizeDistrict(d, {&d.room.entry, &d.room.exit}, visualExtra);
            districts_[4] = std::move(d);
        }
    }

    struct GateRef {
        const Gate* gate = nullptr;
        Vec3 outward{};
        Vec3 inward{};
        bool isEntry = false;
    };

    static std::vector<GateRef> openGatesOf(const DungeonRoom& room) {
        std::vector<GateRef> out;
        if (room.entry.destination >= 0) {
            const Vec3 in = iron::unit(room.entry.forward, {0, 0, -1});
            out.push_back({&room.entry, in * -1.f, in, true});
        }
        if (room.exit.destination >= 0) {
            const Vec3 fw = iron::unit(room.exit.forward, {0, 0, -1});
            out.push_back({&room.exit, fw, fw * -1.f, false});
        }
        if (room.branch && room.branch->destination >= 0) {
            const Vec3 fw = iron::unit(room.branch->forward, {1, 0, 0});
            out.push_back({&*room.branch, fw, fw * -1.f, false});
        }
        if (room.crossroad && room.crossroad->destination >= 0) {
            const Vec3 fw = iron::unit(room.crossroad->forward, {1, 0, 0});
            out.push_back({&*room.crossroad, fw, fw * -1.f, false});
        }
        return out;
    }

    // Port of DungeonLayout::crossed() with jamb-slide & threshold-hysteresis recovery
    // so continuous physical walking across every corner/archway never gets stuck or bounces.
    bool crossedGate(const DungeonRoom& room, const GateRef& gr,
                     Vec3 oldPos, Vec3 nextPos, Vec3 boundedNext, bool armed) const {
        const Gate& gate = *gr.gate;
        const Vec3 out = gr.outward;
        const Vec3 right{-out.z, 0.f, out.x};
        const float a = iron::dot(oldPos - gate.center, out);
        const float b = iron::dot(nextPos - gate.center, out);
        const float progress = b - a;
        const float travelLen = std::hypot(nextPos.x - oldPos.x, nextPos.z - oldPos.z);
        if (travelLen <= 1e-6f) return false;

        if (!armed && gate.destination == arrivedFrom_) {
            // Threshold hysteresis: resting/swaying near the just-crossed doorway never
            // bounces back; only a deliberate deep retreat (>= 0.14 m) re-enters.
            const float deepBack = std::max(0.14f, std::min(0.22f, gate.halfWidth * 0.36f));
            if (b < deepBack || progress <= 1e-5f) return false;
        }

        auto throatReachable = [&](Vec3 at) -> bool {
            const float fOut = iron::dot(feet_ - gate.center, out);
            const float fLat = std::abs(iron::dot(feet_ - gate.center, right));
            const float maxBack = std::max(0.45f, travelLen + 0.18f);
            if (fOut < -maxBack || fLat > gate.halfWidth + 0.35f) return false;
            if (room.lineOfSight(feet_, at)) return true;
            const float safeLat = std::clamp(iron::dot(at - gate.center, right),
                                             -std::max(0.f, gate.halfWidth - 0.02f),
                                              std::max(0.f, gate.halfWidth - 0.02f));
            const Vec3 inset = gate.center + right * safeLat - out * 0.02f;
            if (room.walkable(inset) && room.lineOfSight(feet_, inset)) return true;
            const Vec3 reached = room.walk(feet_, inset);
            return std::hypot(reached.x - inset.x, reached.z - inset.z) <= 0.08f;
        };

        // 1. Standard plane crossing (including slow & diagonal steps).
        const float jambBand = std::min(0.35f, gate.halfWidth * 0.55f);
        if (a < seamTolerance && b >= -seamTolerance && progress > 1e-6f) {
            const float t = std::clamp(-a / progress, 0.f, 1.f);
            const Vec3 at = oldPos + (nextPos - oldPos) * t;
            const float lat = std::abs(iron::dot(at - gate.center, right));
            if (lat <= gate.halfWidth + 0.03f && throatReachable(at)) return true;
        }

        // Track jamb-shoulder contact so sliding sideways into the opening completes cleanly.
        if (gate.destination >= 0 && b >= -seamTolerance && b <= 0.95f) {
            const float latNow = std::abs(iron::dot(nextPos - gate.center, right));
            if (latNow > gate.halfWidth + seamTolerance && latNow <= gate.halfWidth + jambBand &&
                std::abs(iron::dot(feet_ - gate.center, right)) <= gate.halfWidth + jambBand &&
                iron::dot(feet_ - gate.center, out) >= -0.40f) {
                const Vec3 hitWall = room.walk(feet_, boundedNext);
                if (std::hypot(nextPos.x - hitWall.x, nextPos.z - hitWall.z) >= 0.005f) {
                    jambDeferredGate_ = gate.destination;
                }
            }
        }
        if (gate.destination >= 0 && jambDeferredGate_ == gate.destination && b < -0.12f) {
            jambDeferredGate_ = -1;
        }

        // 2. Jamb-slide / clamped-push recovery crossing.
        if (b >= -seamTolerance && a <= 0.95f) {
            const float latOld = iron::dot(oldPos - gate.center, right);
            const float latNext = iron::dot(nextPos - gate.center, right);
            const float fOut = iron::dot(feet_ - gate.center, out);
            const float fLat = std::abs(iron::dot(feet_ - gate.center, right));
            if (std::abs(latNext) <= gate.halfWidth + 0.03f && fLat <= gate.halfWidth + 0.25f) {
                const Vec3 walked = room.walk(feet_, boundedNext);
                const float wOut = iron::dot(walked - gate.center, out);
                const bool clampedPush = wOut >= -0.35f && wOut <= 0.95f && b >= wOut + 0.005f;
                const bool movingIntoDoor = progress > 1e-5f || std::abs(latOld) > gate.halfWidth + seamTolerance ||
                                            (std::abs(latNext) < std::abs(latOld) - 1e-5f && b > 0.005f);
                const bool jambSlide = gate.destination >= 0 && jambDeferredGate_ == gate.destination &&
                                       fOut >= -0.35f && fOut <= 0.95f && movingIntoDoor;
                if ((clampedPush && movingIntoDoor) || jambSlide) {
                    const Vec3 at = gate.center + right * std::clamp(latNext, -gate.halfWidth, gate.halfWidth);
                    if (throatReachable(at)) return true;
                }
            }
        }
        return false;
    }

    void updateArming(const DungeonRoom& room) {
        if (!armed_ && arrivedFrom_ >= 0) {
            for (const auto& gr : openGatesOf(room)) {
                if (gr.gate->destination == arrivedFrom_) {
                    const float band = std::min(0.08f, gr.gate->halfWidth * 0.35f);
                    if (iron::dot(feet_ - gr.gate->center, gr.inward) >= band) {
                        armed_ = true;
                    }
                    break;
                }
            }
        }
    }

public:
    CityLayout(uint32_t seed = 0u, Playspace area = {2.4f, 2.4f})
        : seed_(seed ? seed : dungeon::generateRunSeed()), area_(area) {
        if (!area_.valid()) throw std::invalid_argument("Invalid city playspace dimensions");
        buildAll();
        enter(0);
    }

    uint32_t seed() const noexcept { return seed_; }
    Playspace playspace() const noexcept { return area_; }
    float margin() const noexcept { return margin_; }
    // Strict 1:1 physical room-scale tracking: zero artificial locomotion gain or yaw snap!
    static constexpr float gainX() noexcept { return 1.0f; }
    static constexpr float gainZ() noexcept { return 1.0f; }
    static constexpr float stageYaw() noexcept { return 0.0f; }
    float virtualHalfX() const noexcept { return hx_; }
    float virtualHalfZ() const noexcept { return hz_; }
    int currentIndex() const noexcept { return current_; }
    const CityDistrict& current() const noexcept { return districts_[current_]; }
    const CityDistrict& district(int index) const { return districts_.at(size_t(index)); }
    const std::array<CityDistrict, cityDistrictCount>& districts() const noexcept { return districts_; }
    Vec3 feet() const noexcept { return feet_; }
    Vec3 stageOffset() const noexcept { return stageOffset_; }
    uint64_t revision() const noexcept { return revision_; }
    uint32_t visitedMask() const noexcept { return visitedMask_; }
    int crossingCount() const noexcept { return crossingCount_; }

    // Strict zero-encounter invariant.
    static constexpr int encounterCount() noexcept { return 0; }
    static constexpr int enemyCount() noexcept { return 0; }

    // Dedicated City Storage Sanctuary (District 2: Cathedral Cistern Plaza) &
    // Ossuary Dungeon Gate Forecourt (District 4: Floor Steles I..VIII + Portal).
    static constexpr int storageChestDistrict() noexcept { return int(DistrictKind::CisternPlaza); }
    static constexpr int ossuaryGateDistrict() noexcept { return int(DistrictKind::OssuaryGate); }
    Vec3 storageChestPos() const noexcept { return districts_[storageChestDistrict()].storageChestPos; }
    Vec3 storageChestForward() const noexcept { return districts_[storageChestDistrict()].storageChestForward; }
    Vec3 storageChestStandPos() const noexcept { return districts_[storageChestDistrict()].storageChestStandPos; }
    const std::array<FloorGateAnchor, 8>& floorGates() const noexcept { return districts_[ossuaryGateDistrict()].floorGates; }
    Vec3 dungeonEntryPortalPos() const noexcept { return districts_[ossuaryGateDistrict()].ossuaryPortalTriggerCenter; }
    Vec3 dungeonEntryPortalInward() const noexcept { return districts_[ossuaryGateDistrict()].ossuaryPortalInward; }
    float dungeonEntryPortalTriggerRadius() const noexcept { return districts_[ossuaryGateDistrict()].ossuaryPortalTriggerRadius; }

    // Pure 1:1 rigid stage-to-world transform (matching controls_xr.cpp / dungeon_layout.hpp).
    Vec3 stageToWorld(Vec3 stage) const noexcept {
        return {stageOffset_.x + stage.x, stageOffset_.y + stage.y, stageOffset_.z + stage.z};
    }

    hands::Pose stagePoseToWorld(hands::Pose stage) const noexcept {
        return {stageToWorld(stage.p), stage.q};
    }

    // Choose a starting district whose walkable floor already contains the player's
    // live physical STAGE position (preferring District 0 when covered) so VR launch
    // begins with exact zero horizontal offset anywhere inside the Guardian room.
    int districtContainingStage(Vec3 stageHead, int preferred = 0) const noexcept {
        const Vec3 bounded = boundStage(stageHead);
        if (preferred >= 0 && preferred < cityDistrictCount &&
            districts_[preferred].room.walkable({bounded.x, 0.f, bounded.z})) {
            return preferred;
        }
        for (int i = 0; i < cityDistrictCount; ++i) {
            if (districts_[i].room.walkable({bounded.x, 0.f, bounded.z})) return i;
        }
        return std::clamp(preferred, 0, cityDistrictCount - 1);
    }

    std::optional<PortalTransform> portalTransform(int fromIdx, int toIdx) const {
        if (fromIdx < 0 || fromIdx >= cityDistrictCount || toIdx < 0 || toIdx >= cityDistrictCount)
            return std::nullopt;
        const auto& roomA = districts_[fromIdx].room;
        const auto& roomB = districts_[toIdx].room;
        std::optional<GateRef> gA, gB;
        for (const auto& g : openGatesOf(roomA))
            if (g.gate->destination == toIdx) { gA = g; break; }
        for (const auto& g : openGatesOf(roomB))
            if (g.gate->destination == fromIdx) { gB = g; break; }
        if (!gA || !gB) return std::nullopt;

        PortalTransform xf{};
        xf.fromDistrict = fromIdx;
        xf.toDistrict = toIdx;
        xf.centerA = gA->gate->center;
        xf.outwardA = gA->outward;
        xf.rightA = {-gA->outward.z, 0.f, gA->outward.x};
        xf.centerB = gB->gate->center;
        xf.inwardB = gB->inward;
        xf.rightB = {-gB->inward.z, 0.f, gB->inward.x};
        xf.halfWidth = std::min(gA->gate->halfWidth, gB->gate->halfWidth);
        const float aA = std::atan2(-xf.outwardA.x, -xf.outwardA.z);
        const float aB = std::atan2(-xf.inwardB.x, -xf.inwardB.z);
        xf.yawDeltaAtoB = wrapAngle(aB - aA);
        return xf;
    }

    void interruptTracking() noexcept {
        previousStage_.reset();
        jambDeferredGate_ = -1;
    }

    void enter(int districtIndex) {
        if (districtIndex < 0 || districtIndex >= cityDistrictCount)
            throw std::out_of_range("City district index out of range");
        current_ = districtIndex;
        arrivedFrom_ = -1;
        armed_ = true;
        jambDeferredGate_ = -1;
        previousStage_.reset();
        const auto& d = districts_[current_];
        feet_ = d.room.closest(d.defaultSpawn);
        feet_.y = d.room.height(feet_.x, feet_.z);
        stageOffset_ = {0.f, feet_.y, 0.f};
        visitedMask_ |= (1u << uint32_t(current_));
        ++revision_;
    }

    void placeAt(int districtIndex, Vec3 worldPos) {
        if (districtIndex < 0 || districtIndex >= cityDistrictCount)
            throw std::out_of_range("City district index out of range");
        current_ = districtIndex;
        arrivedFrom_ = -1;
        armed_ = true;
        jambDeferredGate_ = -1;
        previousStage_.reset();
        const auto& r = districts_[current_].room;
        feet_ = r.closest({worldPos.x, 0.f, worldPos.z});
        feet_.y = r.height(feet_.x, feet_.z);
        stageOffset_ = {0.f, feet_.y, 0.f};
        visitedMask_ |= (1u << uint32_t(current_));
        ++revision_;
    }

    // Desktop flat-screen WASD walkthrough step (world space == stage space).
    std::optional<CrossingEvent> stepWorld(Vec3 targetWorld) {
        const auto& room = districts_[current_].room;
        const Vec3 oldPos = feet_;
        const Vec3 desired{targetWorld.x, oldPos.y, targetWorld.z};
        const Vec3 bounded = boundStage(desired);

        updateArming(room);

        for (const auto& gr : openGatesOf(room)) {
            if (crossedGate(room, gr, oldPos, desired, bounded, armed_)) {
                const int dest = gr.gate->destination;
                const auto xf = portalTransform(current_, dest);
                if (!xf) continue;
                const Vec3 mapped = xf->pointAtoB(desired);
                const auto& nextRoom = districts_[dest].room;
                const float intoDepth = std::max(0.03f, iron::dot(mapped - xf->centerB, xf->inwardB));
                const float lateral = std::clamp(
                    iron::dot(mapped - xf->centerB, xf->rightB),
                    -std::max(0.f, xf->halfWidth - 0.02f),
                     std::max(0.f, xf->halfWidth - 0.02f));
                Vec3 arrival = xf->centerB + xf->rightB * lateral + xf->inwardB * intoDepth;
                arrival = nextRoom.closest(arrival);
                arrival.y = nextRoom.height(arrival.x, arrival.z);

                const int prev = current_;
                current_ = dest;
                arrivedFrom_ = prev;
                armed_ = false;
                jambDeferredGate_ = -1;
                feet_ = arrival;
                stageOffset_ = {0.f, feet_.y, 0.f};
                visitedMask_ |= (1u << uint32_t(current_));
                ++crossingCount_;
                ++revision_;
                return CrossingEvent{prev, dest, arrival, xf->inwardB, xf->yawDeltaAtoB};
            }
        }

        feet_ = room.walk(oldPos, bounded);
        feet_.y = room.height(feet_.x, feet_.z);
        stageOffset_ = {0.f, feet_.y, 0.f};
        return std::nullopt;
    }

    // 100% physical VR room-scale step driven directly by OpenXR STAGE head coordinates.
    // Zero artificial gain, zero yaw snap, zero joystick offset: walking in real space
    // maps 1:1 into the active playspace-folded street and crosses portals seamlessly.
    std::optional<CrossingEvent> stepStage(Vec3 stageHead) {
        if (!std::isfinite(stageHead.x) || !std::isfinite(stageHead.y) || !std::isfinite(stageHead.z)) {
            interruptTracking();
            return std::nullopt;
        }
        const Vec3 bounded = boundStage(stageHead);
        const auto& room = districts_[current_].room;

        // Re-anchor cleanly on tracking loss or Guardian recenter jumps (> 0.65 m).
        if (previousStage_ && std::hypot(stageHead.x - previousStage_->x, stageHead.z - previousStage_->z) > 0.65f) {
            interruptTracking();
        }

        std::optional<CrossingEvent> event;
        if (!previousStage_) {
            feet_ = room.closest({bounded.x, 0.f, bounded.z});
            feet_.y = room.height(feet_.x, feet_.z);
            updateArming(room);
        } else {
            const Vec3 rawOld = *previousStage_;
            const Vec3 rawNext = stageHead;
            updateArming(room);

            const bool walking = std::hypot(rawNext.x - rawOld.x, rawNext.z - rawOld.z) > 1e-5f;
            if (walking) {
                for (const auto& gr : openGatesOf(room)) {
                    if (crossedGate(room, gr, rawOld, rawNext, bounded, armed_)) {
                        const int dest = gr.gate->destination;
                        const auto xf = portalTransform(current_, dest);
                        if (!xf) continue;
                        const auto& nextRoom = districts_[dest].room;
                        Vec3 arrival = nextRoom.closest({bounded.x, 0.f, bounded.z});
                        arrival.y = nextRoom.height(arrival.x, arrival.z);

                        const int prev = current_;
                        current_ = dest;
                        arrivedFrom_ = prev;
                        armed_ = false;
                        jambDeferredGate_ = -1;
                        feet_ = arrival;
                        visitedMask_ |= (1u << uint32_t(current_));
                        ++crossingCount_;
                        ++revision_;
                        event = CrossingEvent{prev, dest, arrival, xf->inwardB, xf->yawDeltaAtoB};
                        break;
                    }
                }
            }

            if (!event) {
                feet_ = room.walk(feet_, {bounded.x, feet_.y, bounded.z});
                feet_.y = room.height(feet_.x, feet_.z);
            }
        }

        previousStage_ = stageHead;
        // Pure 1:1 rigid stage-to-world offset (exact match to DungeonLayout::stepChart).
        // When feet_ == stageHead horizontally (normal clear walking), horizontal offset is 0!
        stageOffset_ = {
            feet_.x - stageHead.x,
            feet_.y + std::max(0.f, 0.045f - stageHead.y),
            feet_.z - stageHead.z
        };
        return event;
    }
};

} // namespace vesper::city
