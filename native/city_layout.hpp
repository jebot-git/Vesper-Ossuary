// Encounter-free, playspace-folded Gothic City & Streets navigation graph.
// Reuses Vesper Ossuary's room-scale WalkRect/WallEdge/Gate traversal primitives
// so any physical playspace (2.0x1.5, 2.4x2.4, 4.0x4.0 m) unfolds into five
// continuous gothic street districts leading to the Ossuary Gate.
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
// reciprocal gate. Maps B-local geometry into A's frame for seamless vistas,
// and maps a crossing walker from A into B without pops or mirroring.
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

struct CityDistrict {
    int index = 0;
    DistrictKind kind = DistrictKind::HighStreet;
    DungeonRoom room{};
    float streetHalfWidth = 1.6f;
    float facadeHeight = 6.2f;
    float curbWidth = 0.34f;
    float archClearance = 2.65f;
    float turnSign = 1.f;
    float branchSide = 1.f;
    float virtualHalfX = 2.8f;
    float virtualHalfZ = 2.9f;
    bool hasOssuaryPortal = false;
    Vec3 ossuaryPortalCenter{};
    Vec3 ossuaryPortalInward{0, 0, 1};
    float ossuaryPortalHalfWidth = 1.15f;
    Vec3 fountainCenter{};
    bool hasFountainCourt = false;
    Vec3 defaultSpawn{};
    Vec3 defaultLookDir{0, 0, -1};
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
    // Horizontal edges (constant z = zs[iz], x in [xs[ix], xs[ix+1]]).
    // Inward normal is {-(b.z-a.z), 0, b.x-a.x}.
    // If interior is +Z (ownerPos >= 0, ownerNeg < 0): b.x > a.x -> inward +Z.
    // If interior is -Z (ownerNeg >= 0, ownerPos < 0): b.x < a.x -> inward -Z.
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
    // Vertical edges (constant x = xs[ix], z in [zs[iz], zs[iz+1]]).
    // If interior is +X (ownerPos >= 0, ownerNeg < 0): -(b.z - a.z) > 0 => b.z < a.z.
    // If interior is -X (ownerNeg >= 0, ownerPos < 0): -(b.z - a.z) < 0 => b.z > a.z.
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

    // Merge collinear contiguous segments that share the same inward normal,
    // surface type, and slope so facades span clean architectural runs.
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
    float gainX_ = 1.f;
    float gainZ_ = 1.f;
    float vx_ = 2.8f;
    float vz_ = 2.9f;
    std::array<CityDistrict, cityDistrictCount> districts_{};

    int current_ = 0;
    int arrivedFrom_ = -1;
    bool armed_ = false;
    Vec3 feet_{};
    Vec3 stageOffset_{};
    float stageYaw_ = 0.f;
    std::optional<Vec3> previousStage_;
    uint64_t revision_ = 1;
    uint32_t visitedMask_ = 1u;
    int crossingCount_ = 0;

    static Vec3 rotateY(Vec3 v, float yaw) noexcept {
        const float c = std::cos(yaw), s = std::sin(yaw);
        return {c * v.x + s * v.z, v.y, -s * v.x + c * v.z};
    }

    Vec3 boundStage(Vec3 s) const noexcept {
        const float mx = std::max(0.25f, area_.width * 0.5f - 0.10f);
        const float mz = std::max(0.25f, area_.depth * 0.5f - 0.10f);
        return {std::clamp(s.x, -mx, mx), s.y, std::clamp(s.z, -mz, mz)};
    }

    void buildAll() {
        const float px = std::max(0.50f, area_.width * 0.5f - 0.10f);
        const float pz = std::max(0.42f, area_.depth * 0.5f - 0.10f);
        const float targetX = std::clamp(2.25f + 0.35f * area_.width, 2.45f, 4.20f);
        const float targetZ = std::clamp(2.45f + 0.35f * area_.depth, 2.65f, 4.40f);
        gainX_ = std::max(1.0f, targetX / px);
        gainZ_ = std::max(1.0f, targetZ / pz);
        vx_ = px * gainX_;
        vz_ = pz * gainZ_;

        // Exact shared reciprocal half-widths between connected districts.
        const float scaleW = std::clamp(std::min(vx_, vz_) / 3.0f, 0.85f, 1.18f);
        const float w01 = std::clamp(0.88f * scaleW, 0.78f, 1.05f); // High Street <-> Vaulted Alley
        const float w12 = std::clamp(0.92f * scaleW, 0.82f, 1.10f); // Vaulted Alley <-> Cistern Plaza
        const float w23 = std::clamp(1.04f * scaleW, 0.90f, 1.24f); // Cistern Plaza <-> Mourning Viaduct
        const float w34 = std::clamp(1.04f * scaleW, 0.90f, 1.24f); // Mourning Viaduct <-> Ossuary Gate
        const float w40 = std::clamp(0.90f * scaleW, 0.80f, 1.08f); // Ossuary Gate <-> High Street return
        const float w02 = std::clamp(0.86f * scaleW, 0.76f, 1.02f); // High Street <-> Cistern Plaza shortcut

        const float branchSide = (cityHash(seed_, 11u) & 1u) ? 1.f : -1.f;
        const float alleyTurn = (cityHash(seed_, 23u) & 1u) ? 1.f : -1.f;
        const float hsBranchZ = (cityHash(seed_, 37u) & 1u) ? (0.14f * vz_) : (-0.10f * vz_);
        const float alleyElbowZ = -0.18f * vz_;
        const float forecourtBranchZ = 0.30f * vz_;

        auto finalizeDistrict = [&](CityDistrict& d, const std::vector<const Gate*>& gates) {
            d.room.outdoors = true;
            d.room.safeRoom = true;
            d.room.windowAmbushEligible = false;
            d.room.doppelgangerEligible = false;
            d.room.level = int(districtLightStyle(d.index));
            d.room.index = d.index;
            d.room.part = d.index;
            d.room.edges = detail::buildWatertightEdges(d.room.floors, gates);
            float minX = 1e6f, maxX = -1e6f, minZ = 1e6f, maxZ = -1e6f;
            for (const auto& r : d.room.floors) {
                minX = std::min(minX, r.minX);
                maxX = std::max(maxX, r.maxX);
                minZ = std::min(minZ, r.minZ);
                maxZ = std::max(maxZ, r.maxZ);
            }
            d.room.navigableBounds = {minX, maxX, minZ, maxZ, 0.f, 0.f, 0.f, Surface::Stone};
            d.room.hasNavigableBounds = true;
            d.virtualHalfX = vx_;
            d.virtualHalfZ = vz_;
        };

        // ------------------------------------------------------------------
        // 0. Cobblestone High Street
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 0;
            d.kind = DistrictKind::HighStreet;
            d.branchSide = branchSide;
            d.turnSign = alleyTurn;
            const float streetHW = std::clamp(vx_ * 0.58f, std::max(w40, w01) + 0.55f, vx_ - 0.38f);
            d.streetHalfWidth = streetHW;
            d.facadeHeight = 6.8f;
            d.curbWidth = 0.38f;
            d.archClearance = 2.85f;
            d.room.halfWidth = streetHW;
            // Broad cobbled main avenue running +vz -> -vz.
            d.room.floors.push_back({-streetHW, streetHW, -vz_, vz_, 0.f, 0.f, 0.f, Surface::Stone});
            // Side wynd spur branching off to Cathedral Cistern Plaza.
            const float spurHW = w02 + 0.24f;
            const float spurMinZ = std::max(-vz_ + 0.45f, hsBranchZ - spurHW);
            const float spurMaxZ = std::min(vz_ - 0.45f, hsBranchZ + spurHW);
            const float actualBranchZ = 0.5f * (spurMinZ + spurMaxZ);
            if (branchSide > 0.f) {
                d.room.floors.push_back({streetHW - 0.20f, vx_, spurMinZ, spurMaxZ, 0.f, 0.f, 0.f, Surface::Stone});
            } else {
                d.room.floors.push_back({-vx_, -streetHW + 0.20f, spurMinZ, spurMaxZ, 0.f, 0.f, 0.f, Surface::Stone});
            }
            d.room.entry = {{0.f, 0.f, vz_}, {0.f, 0.f, -1.f}, w40, 4, 0};
            d.room.exit = {{0.f, 0.f, -vz_}, {0.f, 0.f, -1.f}, w01, 1, 0};
            d.room.branch = Gate{{branchSide * vx_, 0.f, actualBranchZ}, {branchSide, 0.f, 0.f}, w02, 2, 0};
            d.room.path = {d.room.entry.center, {0.f, 0.f, actualBranchZ}, {0.f, 0.f, 0.f}, d.room.exit.center};
            d.room.branchPath = {{0.f, 0.f, actualBranchZ}, d.room.branch->center};
            d.defaultSpawn = {0.f, 0.f, vz_ * 0.62f};
            d.defaultLookDir = {0.f, 0.f, -1.f};
            finalizeDistrict(d, {&d.room.entry, &d.room.exit, &*d.room.branch});
            districts_[0] = std::move(d);
        }

        // ------------------------------------------------------------------
        // 1. Narrow Alleyway & Vaulted Passage (90-degree gothic wynd)
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 1;
            d.kind = DistrictKind::VaultedAlley;
            d.turnSign = alleyTurn;
            d.branchSide = branchSide;
            const float alleyHW = std::clamp(std::max(w01, w12) + 0.42f, 1.32f, vx_ * 0.50f);
            d.streetHalfWidth = alleyHW;
            d.facadeHeight = 7.4f;
            d.curbWidth = 0.26f;
            d.archClearance = 2.55f;
            d.room.halfWidth = alleyHW;
            const float zCornerMin = std::max(-vz_ + 0.35f, alleyElbowZ - alleyHW);
            const float zCornerMax = std::min(vz_ - 0.85f, alleyElbowZ + alleyHW);
            const float actualElbowZ = 0.5f * (zCornerMin + zCornerMax);
            // North-south alley leg from entry (+vz) to elbow.
            d.room.floors.push_back({-alleyHW, alleyHW, zCornerMin, vz_, 0.f, 0.f, 0.f, Surface::Stone});
            // East-west vaulted leg turning 90 degrees toward Cistern Plaza.
            if (alleyTurn > 0.f) {
                d.room.floors.push_back({-alleyHW, vx_, zCornerMin, zCornerMax, 0.f, 0.f, 0.f, Surface::Stone});
            } else {
                d.room.floors.push_back({-vx_, alleyHW, zCornerMin, zCornerMax, 0.f, 0.f, 0.f, Surface::Stone});
            }
            d.room.entry = {{0.f, 0.f, vz_}, {0.f, 0.f, -1.f}, w01, 0, 0};
            d.room.exit = {{alleyTurn * vx_, 0.f, actualElbowZ}, {alleyTurn, 0.f, 0.f}, w12, 2, int(alleyTurn)};
            d.room.path = {d.room.entry.center, {0.f, 0.f, actualElbowZ}, d.room.exit.center};
            d.defaultSpawn = {0.f, 0.f, vz_ * 0.65f};
            d.defaultLookDir = {0.f, 0.f, -1.f};
            finalizeDistrict(d, {&d.room.entry, &d.room.exit});
            districts_[1] = std::move(d);
        }

        // ------------------------------------------------------------------
        // 2. Cathedral Cistern Plaza
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 2;
            d.kind = DistrictKind::CisternPlaza;
            d.branchSide = branchSide;
            d.turnSign = alleyTurn;
            const float plazaX = vx_;
            const float plazaZ = vz_;
            d.streetHalfWidth = plazaX;
            d.facadeHeight = 7.6f;
            d.curbWidth = 0.42f;
            d.archClearance = 3.05f;
            d.room.halfWidth = plazaX;
            d.room.floors.push_back({-plazaX, plazaX, -plazaZ, plazaZ, 0.f, 0.f, 0.f, Surface::Stone});
            const float plazaBranchZ = 0.08f * vz_;
            const float westSide = -branchSide;
            d.room.entry = {{0.f, 0.f, plazaZ}, {0.f, 0.f, -1.f}, w12, 1, 0};
            d.room.exit = {{0.f, 0.f, -plazaZ}, {0.f, 0.f, -1.f}, w23, 3, 0};
            d.room.branch = Gate{{westSide * plazaX, 0.f, plazaBranchZ}, {westSide, 0.f, 0.f}, w02, 0, 0};
            d.room.path = {d.room.entry.center, {0.f, 0.f, plazaBranchZ}, {0.f, 0.f, -0.35f * plazaZ}, d.room.exit.center};
            d.room.branchPath = {{0.f, 0.f, plazaBranchZ}, d.room.branch->center};
            // Offset fountain court so the central thoroughfare & side wynd stay 100% clear.
            d.hasFountainCourt = true;
            d.fountainCenter = {branchSide * std::min(plazaX - 1.05f, std::max(1.35f, plazaX * 0.56f)), 0.f, -0.18f * plazaZ};
            d.defaultSpawn = {0.f, 0.f, plazaZ * 0.66f};
            d.defaultLookDir = iron::unit({branchSide * 0.25f, 0.f, -1.f});
            finalizeDistrict(d, {&d.room.entry, &d.room.exit, &*d.room.branch});
            districts_[2] = std::move(d);
        }

        // ------------------------------------------------------------------
        // 3. Mourning Viaduct / Stone Footbridge (elevated parapeted span)
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 3;
            d.kind = DistrictKind::MourningViaduct;
            d.branchSide = branchSide;
            d.turnSign = alleyTurn;
            const float bridgeHW = std::clamp(vx_ * 0.50f, std::max(w23, w34) + 0.34f, vx_ - 0.45f);
            d.streetHalfWidth = bridgeHW;
            d.facadeHeight = 1.02f; // Low carved stone parapet overlooking the skyline!
            d.curbWidth = 0.24f;
            d.archClearance = 3.10f;
            d.room.halfWidth = bridgeHW;

            const float zA = vz_;
            const float zB = 0.64f * vz_;
            const float zC = 0.28f * vz_;
            const float zD = -0.28f * vz_;
            const float zE = -0.64f * vz_;
            const float zF = -vz_;
            const float deckY = 0.46f;
            // South landing (y = 0)
            d.room.floors.push_back({-bridgeHW, bridgeHW, zB, zA, 0.f, 0.f, 0.f, Surface::Stone});
            // South ascending stone stair ramp (zB -> zC, y: 0 -> deckY)
            const float slopeUp = deckY / (zC - zB); // negative since zC < zB
            const float baseUp = -slopeUp * zB;
            d.room.floors.push_back({-bridgeHW, bridgeHW, zC, zB, baseUp, 0.f, slopeUp, Surface::Stairs});
            // Elevated central viaduct span (y = deckY)
            d.room.floors.push_back({-bridgeHW, bridgeHW, zD, zC, deckY, 0.f, 0.f, Surface::Bridge});
            // North descending stone stair ramp (zD -> zE, y: deckY -> 0)
            const float slopeDn = -deckY / (zE - zD); // positive since zE < zD
            const float baseDn = -slopeDn * zE;
            d.room.floors.push_back({-bridgeHW, bridgeHW, zE, zD, baseDn, 0.f, slopeDn, Surface::Stairs});
            // North landing (y = 0)
            d.room.floors.push_back({-bridgeHW, bridgeHW, zF, zE, 0.f, 0.f, 0.f, Surface::Stone});

            d.room.entry = {{0.f, 0.f, zA}, {0.f, 0.f, -1.f}, w23, 2, 0};
            d.room.exit = {{0.f, 0.f, zF}, {0.f, 0.f, -1.f}, w34, 4, 0};
            d.room.path = {
                d.room.entry.center,
                {0.f, 0.f, zB},
                {0.f, deckY, 0.f},
                {0.f, 0.f, zE},
                d.room.exit.center
            };
            d.defaultSpawn = {0.f, deckY, 0.22f * vz_};
            d.defaultLookDir = {0.f, 0.f, -1.f};
            finalizeDistrict(d, {&d.room.entry, &d.room.exit});
            districts_[3] = std::move(d);
        }

        // ------------------------------------------------------------------
        // 4. Ossuary Gate Forecourt (grand dungeon entrance + side return loop)
        // ------------------------------------------------------------------
        {
            CityDistrict d{};
            d.index = 4;
            d.kind = DistrictKind::OssuaryGate;
            d.branchSide = branchSide;
            d.turnSign = alleyTurn;
            const float courtX = std::clamp(vx_ * 0.86f, w34 + 0.85f, vx_);
            d.streetHalfWidth = courtX;
            d.facadeHeight = 7.8f;
            d.curbWidth = 0.44f;
            d.archClearance = 3.25f;
            d.room.halfWidth = courtX;
            d.room.floors.push_back({-courtX, courtX, -vz_, vz_, 0.f, 0.f, 0.f, Surface::Stone});

            // Flanking postern return lane back to High Street.
            const float retSide = -alleyTurn;
            const float retHW = w40 + 0.22f;
            const float retMinZ = std::max(-vz_ + 1.15f, forecourtBranchZ - retHW);
            const float retMaxZ = std::min(vz_ - 0.45f, forecourtBranchZ + retHW);
            const float actualRetZ = 0.5f * (retMinZ + retMaxZ);
            if (courtX < vx_ - 0.02f) {
                if (retSide > 0.f) {
                    d.room.floors.push_back({courtX - 0.15f, vx_, retMinZ, retMaxZ, 0.f, 0.f, 0.f, Surface::Stone});
                } else {
                    d.room.floors.push_back({-vx_, -courtX + 0.15f, retMinZ, retMaxZ, 0.f, 0.f, 0.f, Surface::Stone});
                }
            }
            d.room.entry = {{0.f, 0.f, vz_}, {0.f, 0.f, -1.f}, w34, 3, 0};
            d.room.exit = {{0.f, 0.f, -vz_}, {0.f, 0.f, -1.f}, 1.15f, -1, 0}; // Monumental Ossuary Dungeon Portal (focal landmark)
            d.room.branch = Gate{{retSide * vx_, 0.f, actualRetZ}, {retSide, 0.f, 0.f}, w40, 0, 0};
            d.room.path = {d.room.entry.center, {0.f, 0.f, actualRetZ}, {0.f, 0.f, -vz_ * 0.55f}};
            d.room.branchPath = {{0.f, 0.f, actualRetZ}, d.room.branch->center};
            d.hasOssuaryPortal = true;
            d.ossuaryPortalCenter = {0.f, 0.f, -vz_};
            d.ossuaryPortalInward = {0.f, 0.f, 1.f};
            d.ossuaryPortalHalfWidth = std::min(1.22f, courtX - 0.65f);
            d.defaultSpawn = {0.f, 0.f, vz_ * 0.62f};
            d.defaultLookDir = {0.f, 0.f, -1.f};
            finalizeDistrict(d, {&d.room.entry, &*d.room.branch});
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

    bool crossedGate(const DungeonRoom& room, const GateRef& gr, Vec3 oldPos, Vec3 nextPos, bool armed) const {
        const Gate& gate = *gr.gate;
        const Vec3 out = gr.outward;
        const Vec3 right{-out.z, 0.f, out.x};
        const float a = iron::dot(oldPos - gate.center, out);
        const float b = iron::dot(nextPos - gate.center, out);
        const float progress = b - a;
        if (progress <= 1e-5f) return false;
        if (!armed && gate.destination == arrivedFrom_) {
            // Require deliberate retreat past hysteresis band before re-entering the gate just arrived from.
            if (b < 0.14f) return false;
        }
        if (a < seamTolerance && b >= -seamTolerance) {
            const float t = std::clamp(-a / progress, 0.f, 1.f);
            const Vec3 at = oldPos + (nextPos - oldPos) * t;
            const float lat = std::abs(iron::dot(at - gate.center, right));
            if (lat <= gate.halfWidth + 0.04f) return true;
        }
        // Recovery when sliding flush against a doorway jamb while pushing through.
        if (b >= -seamTolerance && a <= 0.65f) {
            const float lat = std::abs(iron::dot(nextPos - gate.center, right));
            const float fOut = iron::dot(feet_ - gate.center, out);
            if (lat <= gate.halfWidth + 0.04f && fOut >= -0.45f) return true;
        }
        return false;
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
    float gainX() const noexcept { return gainX_; }
    float gainZ() const noexcept { return gainZ_; }
    float virtualHalfX() const noexcept { return vx_; }
    float virtualHalfZ() const noexcept { return vz_; }
    int currentIndex() const noexcept { return current_; }
    const CityDistrict& current() const noexcept { return districts_[current_]; }
    const CityDistrict& district(int index) const { return districts_.at(size_t(index)); }
    const std::array<CityDistrict, cityDistrictCount>& districts() const noexcept { return districts_; }
    Vec3 feet() const noexcept { return feet_; }
    float stageYaw() const noexcept { return stageYaw_; }
    Vec3 stageOffset() const noexcept { return stageOffset_; }
    uint64_t revision() const noexcept { return revision_; }
    uint32_t visitedMask() const noexcept { return visitedMask_; }
    int crossingCount() const noexcept { return crossingCount_; }

    // Strict zero-encounter invariant.
    static constexpr int encounterCount() noexcept { return 0; }
    static constexpr int enemyCount() noexcept { return 0; }

    Vec3 stageToWorld(Vec3 stage) const noexcept {
        const Vec3 scaled{stage.x * gainX_, stage.y, stage.z * gainZ_};
        const Vec3 rotated = rotateY(scaled, stageYaw_);
        return {stageOffset_.x + rotated.x, stage.y, stageOffset_.z + rotated.z};
    }

    hands::Pose stagePoseToWorld(hands::Pose stage) const noexcept {
        Vec3 p = stageToWorld(stage.p);
        p.y = current().room.height(p.x, p.z) + stage.p.y;
        return {p, iron::compose(iron::angles(stageYaw_), stage.q)};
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

    void enter(int districtIndex) {
        if (districtIndex < 0 || districtIndex >= cityDistrictCount)
            throw std::out_of_range("City district index out of range");
        current_ = districtIndex;
        arrivedFrom_ = -1;
        armed_ = true;
        previousStage_.reset();
        const auto& d = districts_[current_];
        feet_ = d.room.closest(d.defaultSpawn);
        feet_.y = d.room.height(feet_.x, feet_.z);
        stageYaw_ = 0.f;
        stageOffset_ = {feet_.x, 0.f, feet_.z};
        visitedMask_ |= (1u << uint32_t(current_));
        ++revision_;
    }

    void placeAt(int districtIndex, Vec3 worldPos) {
        if (districtIndex < 0 || districtIndex >= cityDistrictCount)
            throw std::out_of_range("City district index out of range");
        current_ = districtIndex;
        arrivedFrom_ = -1;
        armed_ = true;
        previousStage_.reset();
        const auto& r = districts_[current_].room;
        feet_ = r.closest({worldPos.x, 0.f, worldPos.z});
        feet_.y = r.height(feet_.x, feet_.z);
        stageYaw_ = 0.f;
        stageOffset_ = {feet_.x, 0.f, feet_.z};
        visitedMask_ |= (1u << uint32_t(current_));
        ++revision_;
    }

    // Direct world-space navigation step (desktop WASD walkthrough & automated
    // traversal tests) with smooth corner sliding and seamless portal crossing.
    std::optional<CrossingEvent> stepWorld(Vec3 targetWorld) {
        const auto& room = districts_[current_].room;
        const Vec3 oldPos = feet_;
        const Vec3 desired{targetWorld.x, oldPos.y, targetWorld.z};

        // Re-arm once walker moves >= 0.24 m clear of the gate just arrived through.
        if (!armed_ && arrivedFrom_ >= 0) {
            for (const auto& gr : openGatesOf(room)) {
                if (gr.gate->destination == arrivedFrom_) {
                    if (iron::dot(oldPos - gr.gate->center, gr.inward) >= 0.24f) armed_ = true;
                    break;
                }
            }
        }

        for (const auto& gr : openGatesOf(room)) {
            if (crossedGate(room, gr, oldPos, desired, armed_)) {
                const int dest = gr.gate->destination;
                const auto xf = portalTransform(current_, dest);
                if (!xf) continue;
                const Vec3 mapped = xf->pointAtoB(desired);
                const auto& nextRoom = districts_[dest].room;
                // Push cleanly inside destination threshold (at least 0.04m past plane).
                const float intoDepth = std::max(0.04f, iron::dot(mapped - xf->centerB, xf->inwardB));
                const float lateral = std::clamp(
                    iron::dot(mapped - xf->centerB, xf->rightB),
                    -std::max(0.f, xf->halfWidth - 0.04f),
                    std::max(0.f, xf->halfWidth - 0.04f));
                Vec3 arrival = xf->centerB + xf->rightB * lateral + xf->inwardB * intoDepth;
                arrival = nextRoom.closest(arrival);
                arrival.y = nextRoom.height(arrival.x, arrival.z);

                const int prev = current_;
                current_ = dest;
                arrivedFrom_ = prev;
                armed_ = false;
                feet_ = arrival;
                stageYaw_ = wrapAngle(stageYaw_ + xf->yawDeltaAtoB);
                stageOffset_ = {feet_.x, 0.f, feet_.z};
                visitedMask_ |= (1u << uint32_t(current_));
                ++crossingCount_;
                ++revision_;
                return CrossingEvent{prev, dest, arrival, xf->inwardB, xf->yawDeltaAtoB};
            }
        }

        feet_ = room.walk(oldPos, desired);
        feet_.y = room.height(feet_.x, feet_.z);
        return std::nullopt;
    }

    // Physical VR room-scale step driven by OpenXR stage head coordinates.
    std::optional<CrossingEvent> stepStage(Vec3 stageHead) {
        const Vec3 bounded = boundStage(stageHead);
        if (!previousStage_) {
            previousStage_ = bounded;
            // Align stageOffset so current stage position matches current feet.
            const Vec3 scaled{bounded.x * gainX_, 0.f, bounded.z * gainZ_};
            const Vec3 rot = rotateY(scaled, stageYaw_);
            stageOffset_ = {feet_.x - rot.x, 0.f, feet_.z - rot.z};
            return std::nullopt;
        }
        const Vec3 deltaStage{bounded.x - previousStage_->x, 0.f, bounded.z - previousStage_->z};
        previousStage_ = bounded;
        const Vec3 deltaWorld = rotateY({deltaStage.x * gainX_, 0.f, deltaStage.z * gainZ_}, stageYaw_);
        const Vec3 target{feet_.x + deltaWorld.x, feet_.y, feet_.z + deltaWorld.z};
        auto ev = stepWorld(target);
        // Re-anchor stageOffset_ so stageToWorld(bounded) stays exact after sliding/crossing.
        const Vec3 scaled{bounded.x * gainX_, 0.f, bounded.z * gainZ_};
        const Vec3 rot = rotateY(scaled, stageYaw_);
        stageOffset_ = {feet_.x - rot.x, 0.f, feet_.z - rot.z};
        return ev;
    }
};

} // namespace vesper::city
