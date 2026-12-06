// Encounter-free Gothic City & Streets runtime: owns playspace-folded CityLayout,
// continuous CityArt, 3-mode weather lighting, and live-animated MD3 street props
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

inline bool isPropClearOfNavigation(const CityDistrict& d, Vec3 pos, float radius,
                                    const std::vector<PlacedCityProp>& existing,
                                    bool allowFlushGround = false) {
    const auto& room = d.room;
    // Must sit on walkable street floor (not clipped through walls into void).
    if (!room.walkable({pos.x, 0.f, pos.z})) return false;
    // Keep props clear of stair slopes on Mourning Viaduct.
    for (const auto& r : room.floors) {
        if (r.surface == Surface::Stairs &&
            pos.x >= r.minX - radius && pos.x <= r.maxX + radius &&
            pos.z >= r.minZ - radius && pos.z <= r.maxZ + radius) {
            return false;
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
        // Gate throat exclusion zone extends 0.95 m into the street across the full gate width + margin.
        if (along > -(0.95f + radius) && lat < (g.halfWidth + radius + 0.18f)) return false;
        return true;
    };
    if (!checkGate(room.entry, true)) return false;
    if (!checkGate(room.exit, false)) return false;
    if (room.branch && !checkGate(*room.branch, false)) return false;

    // Keep walkable street centerlines & branch paths wide and clear.
    const float laneClear = allowFlushGround ? 0.38f
                          : (d.kind == DistrictKind::VaultedAlley || d.kind == DistrictKind::MourningViaduct) ? 0.52f
                                                                                                              : 0.64f;
    if (minPathDistXZ(room.path, pos) < laneClear + (allowFlushGround ? 0.f : radius)) return false;
    if (!room.branchPath.empty() &&
        minPathDistXZ(room.branchPath, pos) < laneClear + (allowFlushGround ? 0.f : radius))
        return false;

    // Keep clear of other placed props.
    for (const auto& other : existing) {
        const float dist = std::hypot(pos.x - other.position.x, pos.z - other.position.z);
        if (dist < radius + other.footprintRadius + 0.14f) return false;
    }
    return true;
}

inline std::vector<PlacedCityProp> placeDistrictProps(
    const CityDistrict& d, const CityPropCatalog& catalog, uint32_t seed) {
    std::vector<PlacedCityProp> placed;
    if (catalog.empty()) return placed;

    const auto& room = d.room;
    const float vx = d.virtualHalfX;
    const float vz = d.virtualHalfZ;

    auto tryPlace = [&](const std::string& id, Vec3 candidate, float yaw, float scale = 1.f) {
        if (!catalog.has(id)) return;
        const auto& meta = catalog.meta(id);
        const bool isFlushDrain = (id == "iron_drain_grate");
        const float effRadius = std::min(meta.footprintRadius * scale, isFlushDrain ? 0.18f : 0.44f);
        // Clamp gently inside walkable surface if close to edge.
        Vec3 p = room.closest({candidate.x, 0.f, candidate.z});
        p.y = room.height(p.x, p.z);
        if (!isPropClearOfNavigation(d, p, effRadius, placed, isFlushDrain)) return;
        const uint32_t h = cityHash(seed, uint32_t(d.index * 97 + placed.size() * 29 + id.size() * 7));
        placed.push_back({
            id,
            meta.role,
            d.index,
            p,
            yaw,
            scale,
            effRadius,
            float(h & 0xfffu) / 4095.f,
            meta.frames,
            meta.fps
        });
    };

    const float s = d.branchSide;
    const float t = d.turnSign;
    const float hw = d.streetHalfWidth;

    // Engine-space MD3 forward is -Z:
    //   yaw = -pi/2 faces +X (inward from left curb x < 0)
    //   yaw = +pi/2 faces -X (inward from right curb x > 0)
    switch (d.kind) {
        case DistrictKind::HighStreet: {
            const float curbX = std::max(1.18f, hw - 0.30f);
            // Tall wrought-iron gas streetlamps lining both curbs, lantern arms reaching inward.
            tryPlace("iron_streetlamp", {-s * curbX, 0.f,  vz * 0.42f}, s > 0 ? -iron::pi * 0.5f : iron::pi * 0.5f);
            tryPlace("iron_streetlamp", { s * curbX, 0.f, -vz * 0.44f}, s > 0 ?  iron::pi * 0.5f : -iron::pi * 0.5f);
            // Hanging apothecary guild sign projecting inward from the facade curb.
            tryPlace("hanging_apothecary_sign", {-s * (hw - 0.24f), 0.f, -vz * 0.38f}, s > 0 ? -iron::pi * 0.5f : iron::pi * 0.5f);
            // Billowing oxblood infirmary street banner flanking the avenue.
            tryPlace("oxblood_street_banner", { s * curbX, 0.f, vz * 0.46f}, s > 0 ? iron::pi * 0.5f : -iron::pi * 0.5f);
            // Plague handcart parked cleanly along the opposite curb from the side branch (well spaced from lamps!).
            tryPlace("plague_handcart", {-s * (hw - 0.34f), 0.f, 0.f}, 0.08f * s, 0.76f);
            // Carved stone bollards & iron storm-drain grate along the cobble gutter.
            tryPlace("cobbled_stone_bollard", {-s * curbX, 0.f, -vz * 0.42f}, s > 0 ? -iron::pi * 0.5f : iron::pi * 0.5f, 0.84f);
            tryPlace("iron_drain_grate", { s * (curbX - 0.10f), 0.f, -vz * 0.52f}, s > 0 ? iron::pi * 0.5f : -iron::pi * 0.5f, 0.88f);
            break;
        }
        case DistrictKind::VaultedAlley: {
            const float elbowZ = (room.path.size() >= 2) ? room.path[1].z : -0.18f * vz;
            const float curbX = std::max(1.06f, hw - 0.22f);
            // Tucked hooped oak rain barrels & crates in the alley elbow.
            tryPlace("rain_barrel_cluster", {-t * (hw - 0.28f), 0.f, elbowZ - 0.42f}, t > 0 ? -0.45f : 0.45f, 0.78f);
            // Hanging apothecary sign projecting inward in the dim cobbled wynd.
            tryPlace("hanging_apothecary_sign", {-t * (hw - 0.20f), 0.f, vz * 0.32f}, t > 0 ? -iron::pi * 0.5f : iron::pi * 0.5f);
            // Gas streetlamp illuminating the alley turn.
            tryPlace("iron_streetlamp", {t * curbX, 0.f, vz * 0.34f}, t > 0 ? iron::pi * 0.5f : -iron::pi * 0.5f, 0.92f);
            // Recessed culvert iron drain grate in the cobbled gutter.
            tryPlace("iron_drain_grate", {t * (hw - 0.26f), 0.f, elbowZ + 0.52f}, t > 0 ? iron::pi * 0.5f : -iron::pi * 0.5f, 0.85f);
            break;
        }
        case DistrictKind::CisternPlaza: {
            // Hero centerpiece: octagonal gothic stone fountain on the sculpted court dais!
            tryPlace("gothic_stone_fountain", d.fountainCenter, 0.25f, 0.96f);
            // Wayside gothic reliquary candle shrine on the opposite quadrant facing center.
            tryPlace("street_reliquary_shrine", {-s * (vx - 0.52f), 0.f, -vz * 0.62f}, s > 0 ? -iron::pi * 0.65f : iron::pi * 0.65f, 0.94f);
            // Timber market canvas stall tucked along the south-east guildhall wall facing the square.
            tryPlace("market_canvas_stall", {s * (vx - 0.56f), 0.f, vz * 0.74f}, s > 0 ? iron::pi * 0.35f : -iron::pi * 0.35f, 0.86f);
            // Gas streetlamps framing opposite flanks of the square.
            tryPlace("iron_streetlamp", {-s * (vx - 0.42f), 0.f, vz * 0.74f}, s > 0 ? -iron::pi * 0.5f : iron::pi * 0.5f);
            tryPlace("iron_streetlamp", { s * (vx - 0.40f), 0.f, vz * 0.22f}, s > 0 ?  iron::pi * 0.5f : -iron::pi * 0.5f);
            // Linked stone bollards & billowing oxblood banner framing the plaza approaches.
            tryPlace("cobbled_stone_bollard", { s * (vx - 0.48f), 0.f, -vz * 0.80f}, s > 0 ? iron::pi * 0.5f : -iron::pi * 0.5f, 0.90f);
            tryPlace("oxblood_street_banner", {-s * (vx - 0.42f), 0.f, -vz * 0.84f}, s > 0 ? -iron::pi * 0.5f : iron::pi * 0.5f);
            tryPlace("iron_drain_grate", {s * (vx * 0.42f), 0.f, vz * 0.36f}, 0.f, 0.88f);
            break;
        }
        case DistrictKind::MourningViaduct: {
            // Elevated bridge deck: keep stair ramps 100% clear!
            const float railX = std::max(1.06f, hw - 0.24f);
            tryPlace("iron_streetlamp", {-railX, 0.f,  0.16f * vz}, -iron::pi * 0.5f, 0.92f);
            tryPlace("iron_streetlamp", { railX, 0.f, -0.16f * vz},  iron::pi * 0.5f, 0.92f);
            tryPlace("oxblood_street_banner", {-railX, 0.f, -0.22f * vz}, -iron::pi * 0.5f, 0.92f);
            tryPlace("cobbled_stone_bollard", { railX, 0.f,  0.22f * vz},  iron::pi * 0.5f, 0.82f);
            tryPlace("iron_drain_grate", {-railX + 0.14f, 0.f, -0.02f * vz}, -iron::pi * 0.5f, 0.82f);
            break;
        }
        case DistrictKind::OssuaryGate: {
            const float courtX = d.streetHalfWidth;
            // Twin angular perched stone gargoyle plinths guarding the Grand Ossuary Portal!
            const float gargX = std::min(courtX - 0.42f, d.ossuaryPortalHalfWidth + 0.58f);
            tryPlace("chimney_gargoyle_plinth", {-gargX, 0.f, -vz + 0.58f},  iron::pi - 0.32f, 0.96f);
            tryPlace("chimney_gargoyle_plinth", { gargX, 0.f, -vz + 0.58f}, -iron::pi + 0.32f, 0.96f);
            // Ornate wrought-iron spear-railing fence sections framing the forecourt sides.
            tryPlace("iron_arch_gate", { t * (courtX - 0.34f), 0.f, -vz * 0.18f}, t > 0 ?  iron::pi * 0.5f : -iron::pi * 0.5f, 0.88f);
            tryPlace("iron_arch_gate", {-t * (courtX - 0.34f), 0.f, -vz * 0.36f}, t > 0 ? -iron::pi * 0.5f :  iron::pi * 0.5f, 0.88f);
            // Ceremonial oxblood infirmary banners flanking the forecourt approach.
            tryPlace("oxblood_street_banner", {-gargX + 0.08f, 0.f, vz * 0.10f}, -iron::pi * 0.5f);
            tryPlace("oxblood_street_banner", { gargX - 0.08f, 0.f, vz * 0.10f},  iron::pi * 0.5f);
            // Forecourt wayside reliquary shrine, bollards & gas streetlamp.
            tryPlace("street_reliquary_shrine", { t * (courtX - 0.48f), 0.f, vz * 0.44f}, t > 0 ?  iron::pi * 0.5f : -iron::pi * 0.5f, 0.90f);
            tryPlace("cobbled_stone_bollard",   { t * (courtX - 0.52f), 0.f, vz * 0.08f}, t > 0 ?  iron::pi * 0.5f : -iron::pi * 0.5f, 0.88f);
            tryPlace("iron_streetlamp", {-t * (courtX - 0.38f), 0.f, vz * 0.58f}, t > 0 ? -iron::pi * 0.5f : iron::pi * 0.5f);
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
    CityArt art_{};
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
        art_ = buildCityArt(layout_, idx, activeWeather_);
        lighting_ = buildCityLighting(layout_, idx, art_, simTime_, activeWeather_);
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

        // Also stream adjacent district MD3 props strictly beyond each GateVista plane
        // so looking down every street shows live swaying lamps/banners/fountains ahead!
        for (const auto& v : art_.vistas) {
            const auto xf = layout_.portalTransform(cur, v.destination);
            if (!xf) continue;
            CityVistaProps vp{};
            vp.destination = v.destination;
            for (const auto& p : placedProps_[v.destination]) {
                if (!catalog_.has(p.id)) continue;
                const Vec3 mappedPos = xf->pointBtoA(p.position);
                const float depth = iron::dot(mappedPos - xf->centerA, xf->outwardA);
                if (depth < 0.08f || depth > 12.5f) continue;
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

    void setWeather(std::optional<OutdoorWeather> weatherOverride) {
        weatherOverride_ = weatherOverride;
        rebuildArt();
        rebuildPropBatches();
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
