// Encounter-free Gothic City & Streets runtime: owns 1:1 playspace-folded CityLayout,
// continuous multi-hop CityArt, 3-mode weather lighting, and live-animated MD3 street props
// loaded from prototypes/psx_city_decor/manifest.json.
#pragma once

#include "city_art.hpp"
#include "relic_weapons.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace vesper::city {

inline constexpr const char* psxCityDecorPath = "prototypes/psx_city_decor";

struct CityPropMeta {
    std::string id;
    std::string role;
    std::string modelRelative;
    std::string skinRelative;
    int frames = 1;
    float fps = 10.f;
    float footprintRadius = 0.25f;
    float heightM = 1.0f;
};

class CityPropCatalog {
    std::filesystem::path root_;
    std::map<std::string, CityPropMeta> metas_;
    std::map<std::string, vr::RelicWeapon> models_;
    std::vector<std::string> orderedIds_;

public:
    explicit CityPropCatalog(const std::filesystem::path& gameRoot) : root_(gameRoot) {
        const auto manifestPath = root_ / psxCityDecorPath / "manifest.json";
        if (!std::filesystem::is_regular_file(manifestPath)) {
            return;
        }
        std::ifstream in(manifestPath);
        if (!in) throw std::runtime_error("Cannot open city decor manifest: " + manifestPath.string());
        const auto doc = Json::parse(in);
        const auto& list = doc.contains("decorations") ? doc.at("decorations")
                         : doc.contains("props")       ? doc.at("props")
                                                       : doc.at("entries");
        for (const auto& rawRow : list) {
            Json row = rawRow;
            const std::string id = row.at("id").get<std::string>();
            const std::string modelRel = row.at("model").get<std::string>();
            const std::filesystem::path relPath(modelRel);
            if (relPath.is_absolute() || relPath.lexically_normal() != relPath ||
                relPath.empty() || *relPath.begin() != "models" || relPath.extension() != ".md3") {
                throw std::runtime_error("Invalid city decor model path: " + modelRel);
            }
            if (!row.contains("skins")) {
                row["skins"] = Json::array({row.at("skin")});
            }
            const int frames = row.value("frames", 1);
            row["frames"] = frames;
            if (!row.contains("clips")) {
                row["clips"] = {{"idle", {{"start", 0}, {"count", std::max(1, frames)}}}};
            } else if (row.at("clips").is_object()) {
                Json normalized = Json::object();
                for (const auto& [k, v] : row.at("clips").items()) {
                    if (v.is_array() && v.size() >= 2) {
                        normalized[k] = {{"start", v[0].get<int>()}, {"count", v[1].get<int>()}};
                    } else {
                        normalized[k] = v;
                    }
                }
                row["clips"] = std::move(normalized);
            }

            CityPropMeta meta{};
            meta.id = id;
            meta.role = row.value("placement_role", std::string("curb"));
            meta.modelRelative = modelRel;
            meta.skinRelative = row.contains("skin")
                                    ? row.at("skin").get<std::string>()
                                    : row.at("skins").at(0).get<std::string>();
            meta.frames = frames;
            meta.fps = row.value("fps", 10.f);
            meta.footprintRadius = std::max(0.08f, row.value("footprint_radius_m", 0.28f));
            meta.heightM = std::max(0.10f, row.value("height_m", 1.2f));

            const auto fullModelPath = root_ / psxCityDecorPath / relPath;
            models_.try_emplace(id, fullModelPath, row, std::filesystem::path(psxCityDecorPath), false);
            metas_.emplace(id, std::move(meta));
            orderedIds_.push_back(id);
        }
    }

    size_t size() const noexcept { return models_.size(); }
    bool empty() const noexcept { return models_.empty(); }
    bool has(const std::string& id) const noexcept { return models_.contains(id); }
    const std::vector<std::string>& ids() const noexcept { return orderedIds_; }
    const CityPropMeta& meta(const std::string& id) const { return metas_.at(id); }
    const vr::RelicWeapon& model(const std::string& id) const { return models_.at(id); }
};

struct PlacedCityProp {
    std::string id;
    std::string role;
    int districtIndex = 0;
    Vec3 position{};
    float yaw = 0.f;
    float scale = 1.f;
    float footprintRadius = 0.25f;
    float phaseOffset = 0.f;
    int frames = 1;
    float fps = 10.f;

    float frameAt(double seconds) const noexcept {
        if (frames <= 1) return 0.f;
        const double span = double(frames - 1);
        const double raw = std::fmod(std::max(0.0, seconds) * double(fps) + double(phaseOffset) * span, span);
        return float(std::clamp(raw, 0.0, span));
    }
};

namespace prop_detail {

inline float pointSegmentDistXZ(Vec3 p, Vec3 a, Vec3 b) noexcept {
    const float dx = b.x - a.x, dz = b.z - a.z;
    const float l2 = dx * dx + dz * dz;
    const float t = (l2 > 1e-7f) ? std::clamp(((p.x - a.x) * dx + (p.z - a.z) * dz) / l2, 0.f, 1.f) : 0.f;
    const float qx = a.x + dx * t, qz = a.z + dz * t;
    return std::hypot(p.x - qx, p.z - qz);
}

inline float minPathDistXZ(const std::vector<Vec3>& path, Vec3 p) noexcept {
    float best = 1e6f;
    for (size_t i = 1; i < path.size(); ++i) {
        best = std::min(best, pointSegmentDistXZ(p, path[i - 1], path[i]));
    }
    return best;
}

inline float yawForWorldDir(Vec3 dir) noexcept {
    // Engine-space MD3 forward is -Z: yaw = atan2(-dx, -dz).
    return std::atan2(-dir.x, -dir.z);
}

// Verify every prop is grounded on a real floor/sidewalk surface and strictly
// clear of physical walkable aisles (except flat flush drain grates along the gutter)
// and every open gate throat — even inside a tight 1.40x2.20 m Guardian playspace!
inline bool isPropClearOfNavigation(const CityDistrict& d, Vec3 pos, float radius,
                                    const std::vector<PlacedCityProp>& existing,
                                    bool allowFlushGround = false,
                                    float fullFootprintRadius = -1.f) {
    const auto& room = d.room;
    if (!d.onVisualFloor({pos.x, 0.f, pos.z})) return false;

    // Standing / bulky props sit strictly on the raised visual sidewalks, plaza courts,
    // or bridge lamp bastions — NEVER inside the physical walkable Guardian lane!
    if (!allowFlushGround && room.walkable({pos.x, 0.f, pos.z})) return false;

    // Flush storm-drain grates sit on level walkable cobblestones, clear of stair slopes.
    if (allowFlushGround) {
        if (!room.walkable({pos.x, 0.f, pos.z})) return false;
        for (const auto& r : room.floors) {
            if (r.surface == Surface::Stairs &&
                pos.x >= r.minX - radius && pos.x <= r.maxX + radius &&
                pos.z >= r.minZ - radius && pos.z <= r.maxZ + radius) {
                return false;
            }
        }
    }

    // Keep every open Gate doorway throat & crossing sweep 100% unobstructed.
    auto checkGate = [&](const Gate& g, bool isEntry) -> bool {
        if (g.destination < 0) return true;
        const Vec3 out = iron::unit(isEntry ? (g.forward * -1.f) : g.forward, {0, 0, -1});
        const Vec3 right{-out.z, 0.f, out.x};
        const Vec3 rel = pos - g.center;
        const float along = iron::dot(rel, out);
        const float lat = std::abs(iron::dot(rel, right));
        const float throatDepth = allowFlushGround ? 0.28f : 0.20f;
        if (along > -(throatDepth + radius) && lat < (g.halfWidth + radius + 0.04f)) return false;
        return true;
    };
    if (!checkGate(room.entry, true)) return false;
    if (!checkGate(room.exit, false)) return false;
    if (room.branch && !checkGate(*room.branch, false)) return false;

    // Keep walkable street centerlines unobstructed.
    const float laneClear = allowFlushGround ? 0.15f : 0.32f;
    if (minPathDistXZ(room.path, pos) < laneClear) return false;

    // Keep Ossuary Gate floor sigils, entry portal trigger, and Storage Chest sanctuary 100% unobstructed.
    if (d.hasStorageChest) {
        const float chestClear = std::max(radius, fullFootprintRadius) + 0.56f;
        if (std::hypot(pos.x - d.storageChestPos.x, pos.z - d.storageChestPos.z) < chestClear) return false;
    }
    if (d.hasOssuaryPortal) {
        if (std::hypot(pos.x - d.ossuaryPortalTriggerCenter.x, pos.z - d.ossuaryPortalTriggerCenter.z) < radius + 0.42f)
            return false;
        for (const auto& fg : d.floorGates) {
            if (std::hypot(pos.x - fg.position.x, pos.z - fg.position.z) < radius + 0.24f) return false;
        }
    }

    // Keep clear of other placed props.
    for (const auto& other : existing) {
        const float dist = std::hypot(pos.x - other.position.x, pos.z - other.position.z);
        if (dist < std::min(radius, 0.18f) + std::min(other.footprintRadius, 0.18f) + 0.04f) return false;
    }
    return true;
}

inline std::vector<PlacedCityProp> placeDistrictProps(
    const CityDistrict& d, const CityPropCatalog& catalog, uint32_t seed) {
    std::vector<PlacedCityProp> placed;
    if (catalog.empty()) return placed;

    const float hu = d.playHalfU;
    const float hv = d.playHalfV;
    const float sw = d.sidewalkDepth;

    auto tryPlaceCanonical = [&](const std::string& id, float u, float v, Vec3 faceDir, float scale = 1.f) {
        if (!catalog.has(id)) return;
        const auto& meta = catalog.meta(id);
        const bool isFlushDrain = (id == "iron_drain_grate");
        const float fullRadius = meta.footprintRadius * scale;
        const float effRadius = std::min(fullRadius, isFlushDrain ? 0.12f : 0.22f);
        Vec3 p = d.canonicalToWorld(u, v, 0.f);
        p.y = d.visualFloorHeight(p.x, p.z);
        if (!isPropClearOfNavigation(d, p, effRadius, placed, isFlushDrain, fullRadius)) return;
        const uint32_t h = cityHash(seed, uint32_t(d.index * 97 + placed.size() * 29 + id.size() * 7));
        placed.push_back({
            id,
            meta.role,
            d.index,
            p,
            yawForWorldDir(faceDir),
            scale,
            effRadius,
            float(h & 0xfffu) / 4095.f,
            meta.frames,
            meta.fps
        });
    };

    const Vec3 dirNegU = d.canonicalDirToWorld(-1.f, 0.f);
    const Vec3 dirPosU = d.canonicalDirToWorld(1.f, 0.f);
    const Vec3 dirNegV = d.canonicalDirToWorld(0.f, -1.f);
    const Vec3 dirPosV = d.canonicalDirToWorld(0.f, 1.f);

    switch (d.kind) {
        case DistrictKind::HighStreet: {
            // Raised East sidewalk [+hu, +hu+sw] x [0, +hv+sw] & South sidewalk [0, +hu] x [+hv, +hv+sw].
            // Seat lamps/signs back along the raised sidewalk so the cobbled avenue breathes wide!
            tryPlaceCanonical("iron_streetlamp",         hu + sw * 0.62f,     +0.26f * hv, dirNegU, 0.94f);
            tryPlaceCanonical("hanging_apothecary_sign", hu + sw * 0.78f,     +0.70f * hv, dirNegU, 0.92f);
            tryPlaceCanonical("plague_handcart",         hu + sw * 0.56f,     +hv + sw * 0.45f, iron::unit(dirNegU + dirNegV), 0.74f);
            tryPlaceCanonical("oxblood_street_banner",   0.46f * hu,          hv + sw * 0.62f,  dirNegV, 0.92f);
            tryPlaceCanonical("cobbled_stone_bollard",   hu + 0.22f,          +0.22f * hv, dirNegU, 0.82f);
            tryPlaceCanonical("iron_streetlamp",         hu + sw * 0.62f,     +hv + 0.14f, dirNegU, 0.92f);
            tryPlaceCanonical("iron_drain_grate",        hu - 0.08f,          +0.24f * hv, dirNegU, 0.78f);
            break;
        }
        case DistrictKind::VaultedAlley: {
            // Raised East alley kerb [+hu, +hu+sw] x [-hv-sw, 0] & North corner alcove.
            tryPlaceCanonical("rain_barrel_cluster",     hu + sw * 0.54f,     -hv - sw * 0.46f, iron::unit(dirNegU + dirPosV), 0.74f);
            tryPlaceCanonical("hanging_apothecary_sign", hu + sw * 0.76f,     -0.36f * hv,      dirNegU, 0.90f);
            tryPlaceCanonical("iron_streetlamp",         hu + sw * 0.62f,     -0.84f * hv,      dirNegU, 0.90f);
            tryPlaceCanonical("iron_drain_grate",        hu - 0.08f,          -0.26f * hv,      dirNegU, 0.78f);
            break;
        }
        case DistrictKind::CisternPlaza: {
            // Hero centerpiece: octagonal gothic stone fountain centered in the wide West plaza court!
            tryPlaceCanonical("gothic_stone_fountain",   -hu - sw * 0.54f,    0.f,              dirPosU, 0.92f);
            tryPlaceCanonical("street_reliquary_shrine", -hu - sw * 0.64f,    -0.96f * hv,      iron::unit(dirPosU + dirPosV * 0.35f), 0.88f);
            tryPlaceCanonical("market_canvas_stall",     -hu - sw * 0.62f,    +0.96f * hv,      iron::unit(dirPosU - dirPosV * 0.35f), 0.82f);
            tryPlaceCanonical("iron_streetlamp",         -hu - sw * 0.32f,    -0.68f * hv,      dirPosU, 0.94f);
            tryPlaceCanonical("iron_streetlamp",         -hu - sw * 0.32f,    +0.68f * hv,      dirPosU, 0.94f);
            tryPlaceCanonical("cobbled_stone_bollard",   -hu - 0.22f,         -0.34f * hv,      dirPosU, 0.84f);
            tryPlaceCanonical("oxblood_street_banner",   -0.55f * hu,         -hv - 0.36f,      dirPosV, 0.92f);
            break;
        }
        case DistrictKind::MourningViaduct: {
            // Elevated East overlook bastion [+hu, +hu+0.46] x [-vDeck, +vDeck] + flush landing drain grate!
            tryPlaceCanonical("iron_streetlamp",         hu + 0.26f,          0.f,              dirNegU, 0.90f);
            tryPlaceCanonical("iron_drain_grate",        hu - 0.08f,          +0.72f * hv,      dirNegU, 0.76f);
            break;
        }
        case DistrictKind::OssuaryGate: {
            // Grand West ceremonial forecourt apron: leave the entire central portal sightline 100% open!
            const float gargV = std::min(hv + 0.20f, d.ossuaryPortalHalfWidth + 0.32f);
            const float gargU = -hu - sw + 0.36f;
            tryPlaceCanonical("chimney_gargoyle_plinth", gargU,               -gargV,           iron::unit(dirPosU + dirPosV * 0.25f), 0.88f);
            tryPlaceCanonical("chimney_gargoyle_plinth", gargU,               +gargV,           iron::unit(dirPosU - dirPosV * 0.25f), 0.88f);
            tryPlaceCanonical("iron_arch_gate",          -hu - sw * 0.42f,    -hv - 0.30f,      dirPosV, 0.80f);
            tryPlaceCanonical("oxblood_street_banner",   -hu - sw * 0.36f,    -0.86f * hv,      dirPosU, 0.92f);
            tryPlaceCanonical("oxblood_street_banner",   -hu - sw * 0.36f,    +0.86f * hv,      dirPosU, 0.92f);
            tryPlaceCanonical("street_reliquary_shrine", -hu - sw * 0.68f,    +hv + 0.14f,      dirPosU, 0.84f);
            tryPlaceCanonical("cobbled_stone_bollard",   -hu - 0.22f,         -0.66f * hv,      dirPosU, 0.82f);
            tryPlaceCanonical("iron_streetlamp",         -hu - sw * 0.42f,    +0.64f * hv,      dirPosU, 0.92f);
            break;
        }
    }
    return placed;
}

} // namespace prop_detail

struct CityVistaProps {
    int destination = -1;
    vr::RelicBatches batches;
};

class CityRun {
    std::filesystem::path root_;
    CityLayout layout_;
    CityPropCatalog catalog_;
    std::optional<OutdoorWeather> weatherOverride_;
    OutdoorWeather activeWeather_ = OutdoorWeather::MoonlitNight;
    uint8_t unlockedFloorMask_ = 0x01u; // Floor 1 ONLY unlocked initially
    int selectedFloor_ = 0;
    uint32_t weatherRollCounter_ = 0;
    CityArt art_{};
    vr::DungeonArt dungeonArt_{};
    DungeonLighting lighting_{};
    std::array<std::vector<PlacedCityProp>, cityDistrictCount> placedProps_{};
    vr::RelicBatches activePropBatches_{};
    std::vector<CityVistaProps> vistaPropBatches_{};
    double simTime_ = 0.0;
    uint64_t artRevision_ = 0;

    OutdoorWeather resolveWeather(int districtIdx) const noexcept {
        if (weatherOverride_) return *weatherOverride_;
        return vr::outdoorWeatherFor(districtSoundscape(districtIdx), layout_.seed(), districtLightStyle(districtIdx));
    }

    void rebuildArt() {
        const int idx = layout_.currentIndex();
        activeWeather_ = resolveWeather(idx);
        art_ = buildCityArt(layout_, idx, activeWeather_, unlockedFloorMask_, selectedFloor_);
        // Emit centered 360-degree radial volumetric gas-mantle halos on every placed iron_streetlamp MD3 prop.
        for (const auto& p : placedProps_[idx]) {
            if (p.id == "iron_streetlamp") {
                appendStreetlampVolumetric(art_.volumetric, p.position, p.scale, activeWeather_, p.yaw);
            }
        }
        // Append streetlamp volumetrics for adjacent vista districts into art_.beyondVolumetric cleanly.
        if (!art_.vistas.empty()) {
            iron::WorldMesh rebuiltBeyondVol;
            for (auto& v : art_.vistas) {
                const size_t newFirst = rebuiltBeyondVol.size();
                if (v.volumetricCount > 0 && v.volumetricFirst + v.volumetricCount <= art_.beyondVolumetric.size()) {
                    rebuiltBeyondVol.insert(rebuiltBeyondVol.end(),
                                            art_.beyondVolumetric.begin() + ptrdiff_t(v.volumetricFirst),
                                            art_.beyondVolumetric.begin() + ptrdiff_t(v.volumetricFirst + v.volumetricCount));
                }
                if (const auto xf = layout_.portalTransform(idx, v.destination)) {
                    iron::WorldMesh lampVol;
                    for (const auto& p : placedProps_[v.destination]) {
                        if (p.id == "iron_streetlamp") {
                            appendStreetlampVolumetric(lampVol, p.position, p.scale, activeWeather_, p.yaw);
                        }
                    }
                    if (!lampVol.empty()) {
                        art_detail::appendClippedBeyond(rebuiltBeyondVol, lampVol, *xf, 11.5f);
                    }
                }
                v.volumetricFirst = newFirst;
                v.volumetricCount = rebuiltBeyondVol.size() - newFirst;
            }
            art_.beyondVolumetric = std::move(rebuiltBeyondVol);
        }
        lighting_ = buildCityLighting(layout_, idx, art_, simTime_, activeWeather_);
        // Keep unified DungeonArt mirror synchronized for ControlsScene / ControlsGL rendering.
        dungeonArt_ = vr::DungeonArt{};
        dungeonArt_.mesh = art_.mesh;
        dungeonArt_.beyond = art_.beyond;
        dungeonArt_.volumetric = art_.volumetric;
        dungeonArt_.beyondVolumetric = art_.beyondVolumetric;
        dungeonArt_.outdoorSkyStart = art_.outdoorSkyStart;
        dungeonArt_.weather = art_.weather;
        dungeonArt_.fixtures = art_.fixtures;
        dungeonArt_.vistas = art_.vistas;
        ++artRevision_;
    }

    void rebuildPropBatches() {
        activePropBatches_.clear();
        vistaPropBatches_.clear();
        if (catalog_.empty()) return;

        const int cur = layout_.currentIndex();
        for (const auto& p : placedProps_[cur]) {
            if (!catalog_.has(p.id)) continue;
            const auto& model = catalog_.model(p.id);
            const hands::Pose pose{p.position, iron::angles(p.yaw)};
            model.place(activePropBatches_, pose, p.frameAt(simTime_), p.scale, false);
        }

        // Stream adjacent district MD3 props strictly beyond each GateVista plane
        // so looking through every archway shows live swaying lamps/banners/fountains ahead!
        for (const auto& v : art_.vistas) {
            const auto xf = layout_.portalTransform(cur, v.destination);
            if (!xf) continue;
            CityVistaProps vp{};
            vp.destination = v.destination;
            for (const auto& p : placedProps_[v.destination]) {
                if (!catalog_.has(p.id)) continue;
                const Vec3 mappedPos = xf->pointBtoA(p.position);
                const float depth = iron::dot(mappedPos - xf->centerA, xf->outwardA);
                if (depth < 0.06f || depth > 12.5f) continue;
                const float mappedYaw = wrapAngle(p.yaw - xf->yawDeltaAtoB);
                const auto& model = catalog_.model(p.id);
                model.place(vp.batches, {mappedPos, iron::angles(mappedYaw)}, p.frameAt(simTime_), p.scale, false);
            }
            if (!vp.batches.meshes.empty()) {
                vistaPropBatches_.push_back(std::move(vp));
            }
        }
    }

public:
    CityRun(const std::filesystem::path& gameRoot, uint32_t seed = 0u,
            Playspace area = {2.4f, 2.4f},
            std::optional<OutdoorWeather> weatherOverride = std::nullopt)
        : root_(gameRoot), layout_(seed, area), catalog_(gameRoot), weatherOverride_(weatherOverride) {
        for (int i = 0; i < cityDistrictCount; ++i) {
            placedProps_[i] = prop_detail::placeDistrictProps(layout_.district(i), catalog_, layout_.seed());
        }
        rebuildArt();
        rebuildPropBatches();
    }

    const CityLayout& layout() const noexcept { return layout_; }
    CityLayout& layout() noexcept { return layout_; }
    const CityPropCatalog& catalog() const noexcept { return catalog_; }
    const CityArt& art() const noexcept { return art_; }
    const vr::DungeonArt& dungeonArt() const noexcept { return dungeonArt_; }
    const DungeonLighting& lighting() const noexcept { return lighting_; }
    OutdoorWeather weather() const noexcept { return activeWeather_; }
    double simTime() const noexcept { return simTime_; }
    uint64_t artRevision() const noexcept { return artRevision_; }
    const std::vector<PlacedCityProp>& districtProps(int idx) const { return placedProps_.at(size_t(idx)); }
    const vr::RelicBatches& activePropBatches() const noexcept { return activePropBatches_; }
    const std::vector<CityVistaProps>& vistaPropBatches() const noexcept { return vistaPropBatches_; }

    // Strict zero-encounter / zero-enemy guarantee.
    static constexpr int encounterCount() noexcept { return 0; }
    static constexpr int enemyCount() noexcept { return 0; }

    // City Hub Dungeon Entry Gate (District 4) & 20-Slot Storage Chest Sanctuary (District 2) Anchor APIs.
    static constexpr int storageChestDistrict() noexcept { return CityLayout::storageChestDistrict(); }
    static constexpr int ossuaryGateDistrict() noexcept { return CityLayout::ossuaryGateDistrict(); }
    Vec3 storageChestPos() const noexcept { return layout_.storageChestPos(); }
    Vec3 storageChestForward() const noexcept { return layout_.storageChestForward(); }
    Vec3 storageChestStandPos() const noexcept { return layout_.storageChestStandPos(); }
    const std::array<FloorGateAnchor, 8>& floorGates() const noexcept { return layout_.floorGates(); }
    Vec3 dungeonEntryPortalPos() const noexcept { return layout_.dungeonEntryPortalPos(); }
    Vec3 dungeonEntryPortalInward() const noexcept { return layout_.dungeonEntryPortalInward(); }
    float dungeonEntryPortalTriggerRadius() const noexcept { return layout_.dungeonEntryPortalTriggerRadius(); }

    uint8_t unlockedFloorMask() const noexcept { return unlockedFloorMask_; }
    bool isFloorUnlocked(int floor) const noexcept {
        return floor >= 0 && floor < 8 && ((unlockedFloorMask_ & uint8_t(1u << floor)) != 0u);
    }
    void setUnlockedFloorMask(uint8_t mask) {
        const uint8_t effective = static_cast<uint8_t>(mask | 0x01u); // Floor 1 is always unlocked
        if (effective == unlockedFloorMask_) return;
        unlockedFloorMask_ = effective;
        if (!isFloorUnlocked(selectedFloor_)) selectedFloor_ = 0;
        rebuildArt();
    }
    int selectedFloor() const noexcept { return selectedFloor_; }
    void setSelectedFloor(int floor) {
        const int clamped = std::clamp(floor, 0, 7);
        if (clamped == selectedFloor_) return;
        selectedFloor_ = clamped;
        rebuildArt();
    }

    void setWeather(std::optional<OutdoorWeather> weatherOverride) {
        weatherOverride_ = weatherOverride;
        rebuildArt();
        rebuildPropBatches();
    }

    OutdoorWeather rollRandomWeather(uint32_t entropySeed) {
        ++weatherRollCounter_;
        const uint32_t h = cityHash(entropySeed ^ layout_.seed(), 0x57454154u + weatherRollCounter_ * 17u);
        const OutdoorWeather chosen = static_cast<OutdoorWeather>(h % 3u);
        setWeather(chosen);
        return chosen;
    }

    OutdoorWeather rollRandomWeather() {
        std::random_device rd;
        const uint32_t entropy = rd() ^ (uint32_t(weatherRollCounter_ + 1u) * 0x9e3779b9u);
        return rollRandomWeather(entropy);
    }

    void setTime(double seconds) {
        simTime_ = std::isfinite(seconds) ? std::max(0.0, seconds) : 0.0;
        lighting_ = buildCityLighting(layout_, layout_.currentIndex(), art_, simTime_, activeWeather_);
        rebuildPropBatches();
    }

    void update(double dt) {
        if (std::isfinite(dt) && dt > 0.0) simTime_ += dt;
        lighting_ = buildCityLighting(layout_, layout_.currentIndex(), art_, simTime_, activeWeather_);
        rebuildPropBatches();
    }

    void enterDistrict(int districtIndex) {
        layout_.enter(districtIndex);
        rebuildArt();
        rebuildPropBatches();
    }

    // Align the active district on VR startup to whichever district's walkable floor
    // already contains the live headset STAGE coordinates (preferring preferredIdx).
    void alignToStage(Vec3 stageHead, int preferredIdx = 0) {
        const int chosen = layout_.districtContainingStage(stageHead, preferredIdx);
        if (chosen != layout_.currentIndex()) {
            layout_.enter(chosen);
            rebuildArt();
            rebuildPropBatches();
        }
        layout_.stepStage(stageHead);
    }

    void rebuildCity(uint32_t newSeed, Playspace area, int districtIndex = 0) {
        layout_ = CityLayout(newSeed, area);
        for (int i = 0; i < cityDistrictCount; ++i) {
            placedProps_[i] = prop_detail::placeDistrictProps(layout_.district(i), catalog_, layout_.seed());
        }
        if (districtIndex > 0 && districtIndex < cityDistrictCount) {
            layout_.enter(districtIndex);
        }
        rebuildArt();
        rebuildPropBatches();
    }

    void placeAt(int districtIndex, Vec3 worldPos) {
        layout_.placeAt(districtIndex, worldPos);
        rebuildArt();
        rebuildPropBatches();
    }

    std::optional<CrossingEvent> stepWorld(Vec3 targetWorld) {
        auto ev = layout_.stepWorld(targetWorld);
        if (ev) {
            rebuildArt();
            rebuildPropBatches();
        }
        return ev;
    }

    std::optional<CrossingEvent> stepStage(Vec3 stageHead) {
        auto ev = layout_.stepStage(stageHead);
        if (ev) {
            rebuildArt();
            rebuildPropBatches();
        }
        return ev;
    }
};

} // namespace vesper::city
