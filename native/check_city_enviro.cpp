// Hard physical-playspace regression suite for the encounter-free Gothic City & Streets
// navigation prototype across tight and roomy Guardians ({1.40x2.20, 2.0x1.5, 2.4x2.4, 4.0x4.0}),
// 4 seeds ({42, 137, 777, 999}), 100% physical on-foot VR walking (ZERO joystick offset),
// all 12 animated MD3 city props, continuous multi-hop GateVista portals, and all 3 weather modes.
#include "city_run.hpp"
#include "relic_tga.hpp"

#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace vesper;
using namespace vesper::city;
using namespace vesper::vr;

void require(bool cond, const std::string& msg) {
    if (!cond) throw std::runtime_error("check_city_enviro FAILED: " + msg);
}

// Physical VR room-scale walker: moves ONLY via real-room STAGE head coordinates
// strictly inside [-W/2, +W/2] x [-D/2, +D/2] with ZERO joystick offset.
struct PhysicalWalker {
    Vec3 stageHead{0.f, 1.62f, 0.f};
    Playspace area{2.4f, 2.4f};
    double totalMetres = 0.0;
    float maxHorizOffset = 0.f;

    void assertInsideGuardian(Vec3 p, const std::string& label) const {
        const float halfW = area.width * 0.5f;
        const float halfD = area.depth * 0.5f;
        require(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z), label + ": non-finite coord");
        require(std::abs(p.x) <= halfW + 1e-5f && std::abs(p.z) <= halfD + 1e-5f,
                label + ": Guardian breach at (" + std::to_string(p.x) + "," + std::to_string(p.z) +
                ") outside [" + std::to_string(halfW) + " x " + std::to_string(halfD) + "]");
    }

    void walkTo(CityRun& run, Vec3 goal, int expectedDest, const std::string& label, float* peakY = nullptr) {
        constexpr int maxSteps = 260;
        constexpr float stepLen = 0.04f;
        const int startDistrict = run.layout().currentIndex();
        assertInsideGuardian(goal, label + " goal");

        for (int step = 0; step < maxSteps; ++step) {
            const float dx = goal.x - stageHead.x;
            const float dz = goal.z - stageHead.z;
            const float dist = std::hypot(dx, dz);
            const Vec3 next = (dist <= stepLen)
                                  ? Vec3{goal.x, stageHead.y, goal.z}
                                  : Vec3{stageHead.x + dx * (stepLen / dist), stageHead.y,
                                         stageHead.z + dz * (stepLen / dist)};
            assertInsideGuardian(next, label + " stageStep");
            totalMetres += std::hypot(next.x - stageHead.x, next.z - stageHead.z);
            stageHead = next;

            auto ev = run.stepStage(stageHead);
            const Vec3 feet = run.layout().feet();
            const Vec3 off = run.layout().stageOffset();
            assertInsideGuardian(feet, label + " feet");
            require(run.layout().current().room.walkable(feet), label + ": feet left walkable floor");
            const float horizOff = std::hypot(off.x, off.z);
            maxHorizOffset = std::max(maxHorizOffset, horizOff);
            require(horizOff <= 0.025f,
                    label + ": non-1:1 horizontal stage offset detected (" + std::to_string(horizOff) + " m)");
            if (peakY) *peakY = std::max(*peakY, feet.y);

            if (ev) {
                require(expectedDest >= 0, label + ": unexpected early crossing to district " + std::to_string(ev->toDistrict));
                require(ev->fromDistrict == startDistrict, label + ": unexpected fromDistrict");
                require(ev->toDistrict == expectedDest,
                        label + ": expected dest " + std::to_string(expectedDest) +
                        " got " + std::to_string(ev->toDistrict));
                require(std::abs(ev->yawDelta) < 1e-4f, label + ": non-zero VR yaw snap across portal");
                return;
            }
            if (expectedDest < 0 && dist <= stepLen) return;
        }
        if (expectedDest >= 0) {
            throw std::runtime_error("check_city_enviro FAILED: stuck / failed to cross physically in " + label);
        }
    }

    void walkThroughGate(CityRun& run, const std::vector<Vec3>& path, const Gate& gate,
                         bool reversePath, int expectedDest, const std::string& label, float* peakY = nullptr) {
        if (!reversePath) {
            for (size_t i = 1; i + 1 < path.size(); ++i) {
                walkTo(run, path[i], -1, label + " wp", peakY);
            }
        } else {
            for (int i = int(path.size()) - 2; i >= 1; --i) {
                walkTo(run, path[size_t(i)], -1, label + " rev-wp", peakY);
            }
        }
        const Vec3 out = iron::unit(reversePath ? (gate.forward * -1.f) : gate.forward, {0, 0, -1});
        // Step just 0.06 m past the portal threshold — strictly inside the real Guardian!
        const Vec3 pushThrough = gate.center + out * 0.06f;
        walkTo(run, pushThrough, expectedDest, label, peakY);
    }
};

void verifyGuardianBoundsAndReciprocity(const CityLayout& layout, const std::string& tag) {
    const Playspace area = layout.playspace();
    const float halfW = area.width * 0.5f;
    const float halfD = area.depth * 0.5f;

    require(layout.encounterCount() == 0 && layout.enemyCount() == 0,
            tag + ": non-zero encounter/enemy count");
    require(std::abs(layout.gainX() - 1.0f) < 1e-6f && std::abs(layout.gainZ() - 1.0f) < 1e-6f,
            tag + ": artificial scale gain detected (must be exact 1:1 physical metres)");
    require(std::abs(layout.stageYaw()) < 1e-6f, tag + ": non-zero stageYaw");

    for (int i = 0; i < cityDistrictCount; ++i) {
        const auto& d = layout.district(i);
        const auto& r = d.room;
        require(r.outdoors && r.safeRoom && !r.windowAmbushEligible && !r.doppelgangerEligible,
                tag + ": district " + std::to_string(i) + " violates encounter-free safe outdoor invariant");
        require(!r.floors.empty(), tag + ": empty floors");
        require(!r.edges.empty(), tag + ": empty wall edges");

        // 1. Assert EVERY walkable floor vertex fits STRICTLY inside [-W/2, +W/2] x [-D/2, +D/2]!
        for (const auto& fl : r.floors) {
            require(fl.minX > -halfW && fl.maxX < halfW && fl.minZ > -halfD && fl.maxZ < halfD,
                    tag + ": walkable floor in district " + std::to_string(i) + " exceeds Guardian [" +
                    std::to_string(-halfW) + "," + std::to_string(halfW) + "]x[" +
                    std::to_string(-halfD) + "," + std::to_string(halfD) + "]");
        }

        // 2. Assert EVERY WallEdge has exact inward walkable / outward non-walkable polarity.
        for (const auto& e : r.edges) {
            const float len = std::hypot(e.b.x - e.a.x, e.b.z - e.a.z);
            require(std::isfinite(len) && len > 1e-3f, tag + ": degenerate wall edge");
            const Vec3 mid = (e.a + e.b) * 0.5f;
            const Vec3 in = iron::unit({-(e.b.z - e.a.z), 0.f, e.b.x - e.a.x});
            require(r.walkable(mid + in * 0.03f), tag + ": wall edge inward side not walkable in district " + std::to_string(i));
            require(!r.walkable(mid - in * 0.06f), tag + ": wall edge outward side leaked into walkable floor in district " + std::to_string(i));
        }

        // 3. Assert EVERY gate threshold AND both doorway endpoints fit STRICTLY inside [-W/2, +W/2] x [-D/2, +D/2]
        //    and satisfy strict reciprocal identity portal matching!
        auto checkGate = [&](const Gate& g, bool isEntry) {
            if (g.destination < 0) return;
            const Vec3 out = iron::unit(isEntry ? (g.forward * -1.f) : g.forward, {0, 0, -1});
            const Vec3 in = out * -1.f;
            const Vec3 right{-out.z, 0.f, out.x};
            for (float s : {-1.f, 0.f, 1.f}) {
                const Vec3 pt = g.center + right * (s * g.halfWidth);
                require(pt.x > -halfW && pt.x < halfW && pt.z > -halfD && pt.z < halfD,
                        tag + ": gate threshold endpoint outside Guardian in district " + std::to_string(i));
            }
            const auto xf = layout.portalTransform(i, g.destination);
            require(xf.has_value(), tag + ": missing reciprocal portal " + std::to_string(i) + "->" + std::to_string(g.destination));
            const auto rev = layout.portalTransform(g.destination, i);
            require(rev.has_value(), tag + ": missing reverse portal " + std::to_string(g.destination) + "->" + std::to_string(i));
            require(std::abs(xf->halfWidth - rev->halfWidth) < 1e-4f, tag + ": non-reciprocal street gate widths");
            require(std::abs(xf->halfWidth - g.halfWidth) < 1e-4f, tag + ": portal halfWidth mismatch");
            // Exact physical 1:1 co-location of shared portals (zero teleport / zero yaw snap)!
            require(iron::length(xf->centerA - xf->centerB) < 1e-4f,
                    tag + ": shared portal centers not physically co-located in STAGE space");
            require(std::abs(xf->yawDeltaAtoB) < 1e-4f,
                    tag + ": non-zero yaw delta between physical STAGE portals");
            require(r.walkable(g.center + in * 0.03f), tag + ": gate throat not walkable");
            const Vec3 probe = xf->centerB + xf->inwardB * 0.85f + xf->rightB * 0.25f + Vec3{0, 1.1f, 0};
            const Vec3 inA = xf->pointBtoA(probe);
            const Vec3 backB = xf->pointAtoB(inA);
            require(iron::length(backB - probe) < 1e-4f, tag + ": portal transform round-trip drift");
            require(iron::length(inA - probe) < 1e-4f, tag + ": portal transform deviated from exact identity");
        };
        checkGate(r.entry, true);
        checkGate(r.exit, false);
        if (r.branch) checkGate(*r.branch, false);
    }

    // 4. Verify 100% Guardian floor coverage on VR launch across a dense stage grid.
    const float hx = layout.virtualHalfX() - 0.02f;
    const float hz = layout.virtualHalfZ() - 0.02f;
    for (int ix = -4; ix <= 4; ++ix) {
        for (int iz = -4; iz <= 4; ++iz) {
            const Vec3 pt{hx * float(ix) / 4.f, 1.62f, hz * float(iz) / 4.f};
            const int chosen = layout.districtContainingStage(pt, 0);
            require(layout.district(chosen).room.walkable({pt.x, 0.f, pt.z}),
                    tag + ": Guardian startup point not covered by any district");
        }
    }
}

void verifyPhysicalPlayspaceTraversal(const std::filesystem::path& root, uint32_t seed, Playspace area,
                                      double& outLoopMetres) {
    std::ostringstream oss;
    oss << "seed=" << seed << " area=" << std::fixed << std::setprecision(2) << area.width << "x" << area.depth;
    const std::string tag = oss.str();

    CityRun run(root, seed, area, OutdoorWeather::MoonlitNight);
    verifyGuardianBoundsAndReciprocity(run.layout(), tag);

    // 1. 100% physical on-foot VR walker loop: HighStreet(0) -> VaultedAlley(1) -> CisternPlaza(2)
    //    -> MourningViaduct(3) -> OssuaryGate(4) -> HighStreet(0), NEVER leaving [-W/2,+W/2]x[-D/2,+D/2]!
    run.enterDistrict(0);
    PhysicalWalker walker{};
    walker.area = area;
    const Vec3 startPt = run.layout().district(0).defaultSpawn;
    walker.stageHead = {startPt.x, 1.62f, startPt.z};
    run.stepStage(walker.stageHead);

    walker.walkThroughGate(run, run.layout().district(0).room.path,
                           run.layout().district(0).room.exit, false, 1, tag + " phys 0->1");

    // Verify threshold hysteresis: slight 2cm sway right after crossing 0->1 must NOT bounce back to 0!
    {
        const Vec3 swayBack = walker.stageHead - run.layout().district(1).room.entry.forward * 0.02f;
        if (std::abs(swayBack.x) <= area.width * 0.5f && std::abs(swayBack.z) <= area.depth * 0.5f) {
            auto bounce = run.stepStage(swayBack);
            require(!bounce.has_value(), tag + ": threshold hysteresis failed (bounced immediately back to 0)");
            run.stepStage(walker.stageHead);
        }
    }

    walker.walkThroughGate(run, run.layout().district(1).room.path,
                           run.layout().district(1).room.exit, false, 2, tag + " phys 1->2");
    walker.walkThroughGate(run, run.layout().district(2).room.path,
                           run.layout().district(2).room.exit, false, 3, tag + " phys 2->3");

    float peakViaductY = 0.f;
    walker.walkThroughGate(run, run.layout().district(3).room.path,
                           run.layout().district(3).room.exit, false, 4, tag + " phys 3->4", &peakViaductY);
    require(peakViaductY >= 0.42f,
            tag + ": Mourning Viaduct bridge deck did not elevate (" + std::to_string(peakViaductY) + ")");

    require(run.layout().district(4).hasOssuaryPortal, tag + ": Ossuary Gate Forecourt missing grand dungeon portal");
    walker.walkThroughGate(run, run.layout().district(4).room.path,
                           run.layout().district(4).room.exit, false, 0, tag + " phys 4->0");

    require(run.layout().visitedMask() == 0x1fu, tag + ": did not visit all 5 districts on foot");
    require(run.layout().crossingCount() == 5, tag + ": expected 5 physical portal crossings on forward loop");
    outLoopMetres = walker.totalMetres;

    // 2. Verify FULL REVERSE physical loop on foot: 0 -> 4 -> 3 -> 2 -> 1 -> 0!
    walker.walkTo(run, run.layout().district(0).room.path[1], -1, tag + " rev-prep");
    walker.walkThroughGate(run, run.layout().district(0).room.path,
                           run.layout().district(0).room.entry, true, 4, tag + " phys rev 0->4");
    walker.walkThroughGate(run, run.layout().district(4).room.path,
                           run.layout().district(4).room.entry, true, 3, tag + " phys rev 4->3");
    float revPeakY = 0.f;
    walker.walkThroughGate(run, run.layout().district(3).room.path,
                           run.layout().district(3).room.entry, true, 2, tag + " phys rev 3->2", &revPeakY);
    require(revPeakY >= 0.42f, tag + ": Reverse Mourning Viaduct crossing did not elevate");
    walker.walkThroughGate(run, run.layout().district(2).room.path,
                           run.layout().district(2).room.entry, true, 1, tag + " phys rev 2->1");
    walker.walkThroughGate(run, run.layout().district(1).room.path,
                           run.layout().district(1).room.entry, true, 0, tag + " phys rev 1->0");
    require(run.layout().crossingCount() == 10, tag + ": expected 10 total crossings after forward+reverse loops");

    // 3. Verify jamb-slide recovery on G23 (District 2 -> District 3): graze slightly
    //    off-center past the stone jamb, then slide sideways into the opening.
    {
        run.enterDistrict(2);
        const auto& g = run.layout().district(2).room.exit;
        const Vec3 out = g.forward;
        const Vec3 right{-out.z, 0.f, out.x};
        bool tested = false;
        for (float s : {-1.f, 1.f}) {
            const float grazeLat = s * (g.halfWidth + 0.06f);
            const Vec3 approach = g.center - out * 0.10f + right * grazeLat;
            const Vec3 graze    = g.center + out * 0.04f + right * grazeLat;
            const Vec3 slideIn  = g.center + out * 0.05f + right * (s * g.halfWidth * 0.5f);
            if (run.layout().district(2).room.walkable({approach.x, 0.f, approach.z}) &&
                std::abs(graze.x) <= area.width * 0.5f && std::abs(graze.z) <= area.depth * 0.5f) {
                run.stepStage({approach.x, 1.62f, approach.z});
                run.stepStage({graze.x, 1.62f, graze.z});
                auto ev = run.stepStage({slideIn.x, 1.62f, slideIn.z});
                require(ev.has_value() && ev->toDistrict == 3, tag + ": jamb-slide recovery failed");
                tested = true;
                break;
            }
        }
        require(tested, tag + ": could not exercise jamb-slide recovery");
    }

    // 4. Verify EVERY placed MD3 prop across all 5 districts is grounded, ALL 12 unique props appear,
    //    and ZERO props ever obstruct the physical walkable aisle or any gate throat (even at 1.40x2.20 m)!
    std::set<std::string> placedIds;
    for (int i = 0; i < cityDistrictCount; ++i) {
        const auto& d = run.layout().district(i);
        const auto& props = run.districtProps(i);
        require(!props.empty(), tag + ": district " + std::to_string(i) + " has zero placed MD3 props");
        for (const auto& p : props) {
            placedIds.insert(p.id);
            require(d.onVisualFloor({p.position.x, 0.f, p.position.z}),
                    tag + ": prop " + p.id + " outside visual floor/sidewalk");
            const float expectedY = d.visualFloorHeight(p.position.x, p.position.z);
            require(std::abs(p.position.y - expectedY) < 1e-3f,
                    tag + ": prop " + p.id + " not grounded on floor/sidewalk height");
            const bool isFlushDrain = (p.id == "iron_drain_grate");
            if (!isFlushDrain) {
                require(!d.room.walkable({p.position.x, 0.f, p.position.z}),
                        tag + ": standing prop " + p.id + " intrudes into physical walkable aisle in district " + std::to_string(i));
            }
            // Verify clear of every open gate throat!
            auto checkThroat = [&](const Gate& g, bool isEntry) {
                if (g.destination < 0) return;
                const Vec3 out = iron::unit(isEntry ? (g.forward * -1.f) : g.forward, {0, 0, -1});
                const Vec3 right{-out.z, 0.f, out.x};
                const Vec3 rel = p.position - g.center;
                const float along = iron::dot(rel, out);
                const float lat = std::abs(iron::dot(rel, right));
                require(!(along > -0.35f && lat < g.halfWidth + 0.06f),
                        tag + ": prop " + p.id + " intrudes on gate throat in district " + std::to_string(i));
            };
            checkThroat(d.room.entry, true);
            checkThroat(d.room.exit, false);
            if (d.room.branch) checkThroat(*d.room.branch, false);
            // Verify clear of walking centerline!
            const float pathDist = prop_detail::minPathDistXZ(d.room.path, p.position);
            require(pathDist >= (isFlushDrain ? 0.15f : 0.32f),
                    tag + ": prop " + p.id + " too close to street centerline (" + std::to_string(pathDist) + " m)");
        }
    }
    std::string missing;
    for (const auto& id : run.catalog().ids()) {
        if (id == "city_storage_chest") continue; // placed uniquely on Ossuary Gate sanctuary dais
        if (!placedIds.contains(id)) missing += (missing.empty() ? "" : ", ") + id;
    }
    require(placedIds.size() == 12u,
            tag + ": expected all 12 unique MD3 props placed across the city, got " +
            std::to_string(placedIds.size()) + " (missing: " + missing + ")");
}

void verifyMd3Catalog(const std::filesystem::path& root) {
    CityPropCatalog catalog(root);
    require(catalog.size() == 13u,
            "Expected 13 city MD3 entries (12 street props + city_storage_chest) in manifest, got " +
            std::to_string(catalog.size()));

    const std::vector<std::string> expected{
        "iron_streetlamp", "hanging_apothecary_sign", "oxblood_street_banner",
        "plague_handcart", "gothic_stone_fountain", "street_reliquary_shrine",
        "cobbled_stone_bollard", "rain_barrel_cluster", "iron_arch_gate",
        "chimney_gargoyle_plinth", "market_canvas_stall", "iron_drain_grate",
        "city_storage_chest"
    };
    int animatedCount = 0;
    for (const auto& id : expected) {
        require(catalog.has(id), "Missing required city MD3 prop: " + id);
        const auto& meta = catalog.meta(id);
        const auto& model = catalog.model(id);
        require(model.extent > 0.1f && std::isfinite(model.extent), "Invalid model extent for " + id);

        const auto skinPath = root / psxCityDecorPath / meta.skinRelative;
        const auto img = decodeRelicTga(skinPath);
        require(img.width > 0 && img.height > 0 && !img.pixels.empty(), "Invalid TGA skin for " + id);

        RelicBatches b0;
        model.place(b0, {{0, 0, 0}, {}}, 0.f, 1.f, false);
        require(!b0.meshes.empty(), "Empty mesh batch for " + id);
        for (const auto& [_, mesh] : b0.meshes) {
            require(!mesh.empty() && mesh.size() % 3 == 0, "Invalid triangle count for " + id);
            for (const auto& v : mesh) {
                require(std::isfinite(v.position.x) && std::isfinite(v.position.y) && std::isfinite(v.position.z),
                        "Non-finite vertex in " + id);
            }
        }
        if (meta.frames > 1) {
            ++animatedCount;
            float maxDelta = 0.f;
            const auto& m0 = b0.meshes.begin()->second;
            for (int f = 1; f < meta.frames; ++f) {
                RelicBatches bf;
                model.place(bf, {{0, 0, 0}, {}}, float(f), 1.f, false);
                const auto& mf = bf.meshes.begin()->second;
                require(m0.size() == mf.size(), "Frame vertex count mismatch in " + id);
                for (size_t k = 0; k < m0.size(); ++k) {
                    maxDelta = std::max(maxDelta, iron::length(mf[k].position - m0[k].position));
                }
            }
            require(maxDelta > 1e-4f, "Animated city prop has zero vertex motion: " + id);
        }
    }
    require(animatedCount >= 6, "Expected multiple animated city MD3 props + city_storage_chest");

    // Verify dedicated 24-frame Saturn/PSX City Storage Vault Chest tags & hinged lid motion
    {
        const auto& meta = catalog.meta("city_storage_chest");
        const auto& chest = catalog.model("city_storage_chest");
        require(meta.frames == 24, "city_storage_chest must have 24 animation frames");
        const auto tOrigin = chest.tag("tag_origin", 0.f);
        const auto tTray = chest.tag("tag_tray", 23.f);
        const auto tLidClosed = chest.tag("tag_lid", 0.f);
        const auto tLidOpen = chest.tag("tag_lid", 23.f);
        require(tOrigin.has_value() && tTray.has_value() && tLidClosed.has_value() && tLidOpen.has_value(),
                "city_storage_chest missing required tag_origin / tag_tray / tag_lid tags");
        require(iron::length(*tLidOpen - *tLidClosed) > 0.15f,
                "city_storage_chest tag_lid must swing cleanly open from frame 0 to frame 23");
        require(tTray->y >= 0.50f && tTray->z <= 0.05f,
                "city_storage_chest tag_tray must sit unobstructed above chest rim and clear of open lid");
    }
}

void verifyWeatherModes(const std::filesystem::path& root) {
    constexpr uint32_t seed = 137u;
    for (OutdoorWeather w : {OutdoorWeather::MistyDay, OutdoorWeather::RainyStorm, OutdoorWeather::MoonlitNight}) {
        CityRun run(root, seed, {1.40f, 2.20f}, w);
        for (int idx = 0; idx < cityDistrictCount; ++idx) {
            run.enterDistrict(idx);
            const auto& art = run.art();
            require(art.outdoorSkyStart > 0 && art.outdoorSkyStart < art.mesh.size(),
                    "Missing outdoor sky geometry in district " + std::to_string(idx));
            require(!art.vistas.empty(), "Missing GateVista portals in district " + std::to_string(idx));
            require(!art.beyond.empty(), "Empty beyond vista geometry in district " + std::to_string(idx));

            bool hasBolt = false, hasRain = false, hasMist = false;
            int rainVerts = 0;
            float maxRainY = -1e9f, minRainY = 1e9f;
            for (const auto& v : art.mesh) {
                require(std::isfinite(v.position.x) && std::isfinite(v.position.y) && std::isfinite(v.position.z),
                        "Non-finite city art vertex");
                if (std::abs(v.textured - 10.f) < 0.2f) hasBolt = true;
                if (std::abs(v.textured - 11.f) < 0.2f) {
                    hasRain = true;
                    ++rainVerts;
                    maxRainY = std::max(maxRainY, v.position.y);
                    minRainY = std::min(minRainY, v.position.y);
                    require(v.u >= 0.f && v.u <= 1.f && v.v >= 0.f && v.v <= 1.f,
                            "RainyStorm rain curtain UV out of [0,1] in district " + std::to_string(idx));
                }
                if (std::abs(v.textured - 12.f) < 0.2f) hasMist = true;
            }
            if (w == OutdoorWeather::RainyStorm) {
                require(hasBolt && hasRain && rainVerts >= 600,
                        "RainyStorm missing 3D lightning bolts or multi-ring high-density rain curtains");
                require(maxRainY >= 30.f && minRainY <= -3.f,
                        "RainyStorm rain curtain starts too low or ends too high (y=" +
                        std::to_string(minRainY) + ".." + std::to_string(maxRainY) + ") in district " + std::to_string(idx));
            } else if (w == OutdoorWeather::MistyDay) {
                require(hasMist && !hasBolt && !hasRain, "MistyDay weather overlay mismatch");
            } else {
                require(!hasBolt && !hasRain && !hasMist, "MoonlitNight should not emit storm/day overlays");
            }
        }

        // Verify live RainyStorm lightning peak surge vs ambient baseline!
        run.enterDistrict(3);
        if (w == OutdoorWeather::RainyStorm) {
            const double peakT = nextLightningPeakTime(seed, 0.0);
            run.setTime(peakT);
            const float peakFlash = run.lighting().flash;
            const float peakLuma = lightLuminance(run.lighting().ambient);
            run.setTime(peakT + 4.5);
            const float calmFlash = run.lighting().flash;
            const float calmLuma = lightLuminance(run.lighting().ambient);
            require(peakFlash >= 0.80f, "RainyStorm peak lightning flash too weak: " + std::to_string(peakFlash));
            require(calmFlash < 0.01f, "RainyStorm inter-strike flash did not decay: " + std::to_string(calmFlash));
            require(peakLuma > calmLuma * 2.0f, "RainyStorm lightning peak did not brightly surge sky ambient");
        } else {
            run.setTime(1.0);
            require(run.lighting().flash == 0.f, "Non-storm weather unexpectedly produced lightning flash");
        }
    }
}

void verifyArtAlignmentAndSkyClearance(const std::filesystem::path& root) {
    for (Playspace area : {Playspace{1.40f, 2.20f}, Playspace{2.0f, 1.5f}, Playspace{2.4f, 2.4f}, Playspace{4.0f, 4.0f}}) {
        for (uint32_t seed : {42u, 137u, 777u, 999u}) {
            CityRun run(root, seed, area, OutdoorWeather::MoonlitNight);
            const std::string tag = "art seed=" + std::to_string(seed) + " area=" +
                                    std::to_string(area.width) + "x" + std::to_string(area.depth);

            // 1. HighStreet raised outer sidewalk must sit on canonical +u side (no X mirroring).
            {
                run.enterDistrict(0);
                const auto& d = run.layout().district(0);
                const auto& art = run.art();
                const Vec3 posU = d.canonicalDirToWorld(1.f, 0.f);
                int rightSide = 0, wrongSide = 0;
                for (size_t i = 0; i < art.outdoorSkyStart; ++i) {
                    const Vec3 p = art.mesh[i].position;
                    if (std::abs(p.y - 0.08f) < 0.005f) {
                        const float proj = iron::dot({p.x, 0.f, p.z}, posU);
                        if (proj > d.playHalfU + 0.05f) ++rightSide;
                        else if (proj < -d.playHalfU - 0.05f) ++wrongSide;
                    }
                }
                require(rightSide > 0 && wrongSide == 0,
                        tag + ": HighStreet raised sidewalk architecture mirrored on X");
            }

            // 2. CisternPlaza stone fountain dais must center on d.fountainCenter (matching MD3 fountain!).
            {
                run.enterDistrict(2);
                const auto& d = run.layout().district(2);
                const auto& art = run.art();
                double sumX = 0.0, sumZ = 0.0;
                int daisVerts = 0;
                const float daisY = d.fountainCenter.y + 0.015f;
                for (size_t i = 0; i < art.outdoorSkyStart; ++i) {
                    const Vec3 p = art.mesh[i].position;
                    if (std::abs(p.y - daisY) < 0.004f) {
                        sumX += p.x;
                        sumZ += p.z;
                        ++daisVerts;
                    }
                }
                require(daisVerts >= 24, tag + ": CisternPlaza fountain dais vertices missing");
                const float avgX = float(sumX / double(daisVerts));
                const float avgZ = float(sumZ / double(daisVerts));
                require(std::hypot(avgX - d.fountainCenter.x, avgZ - d.fountainCenter.z) < 0.05f,
                        tag + ": CisternPlaza fountain dais misaligned with fountainCenter (X mirror bug)");
            }

            // 3. OssuaryGate recessed dungeon portal tunnel must sit strictly behind d.ossuaryPortalCenter!
            {
                run.enterDistrict(4);
                const auto& d = run.layout().district(4);
                const auto& art = run.art();
                int deepPortalVerts = 0;
                int deepGlowVerts = 0;
                for (size_t i = 0; i < art.outdoorSkyStart; ++i) {
                    const Vec3 p = art.mesh[i].position;
                    const float behind = iron::dot(p - d.ossuaryPortalCenter, d.ossuaryPortalInward * -1.f);
                    if (behind > 1.70f && behind < 2.05f && p.y >= 0.f && p.y <= 6.0f) {
                        ++deepPortalVerts;
                        if (p.y > 1.2f && p.y < 2.5f) ++deepGlowVerts;
                    }
                }
                require(deepPortalVerts >= 18 && deepGlowVerts >= 6,
                        tag + ": OssuaryGate recessed dungeon portal misaligned or mirrored");
            }

            // 4. Verify roofscape() near piers/parapet rods stay strictly outside ALL street & GateVista geometry!
            for (int idx = 0; idx < cityDistrictCount; ++idx) {
                run.enterDistrict(idx);
                const auto& art = run.art();
                float maxSolidR = 0.f;
                for (size_t i = 0; i < art.outdoorSkyStart; ++i) {
                    maxSolidR = std::max(maxSolidR, std::hypot(art.mesh[i].position.x, art.mesh[i].position.z));
                }
                for (const auto& v : art.beyond) {
                    maxSolidR = std::max(maxSolidR, std::hypot(v.position.x, v.position.z));
                }
                float minRoofPierR = 1e6f;
                for (size_t i = art.outdoorSkyStart; i < art.mesh.size(); ++i) {
                    const auto& v = art.mesh[i];
                    if (v.textured >= 9.5f && v.textured <= 12.5f) continue;
                    if (v.position.y < -0.5f || v.position.y > 8.0f) continue;
                    const float r = std::hypot(v.position.x, v.position.z);
                    if (r > 0.1f) minRoofPierR = std::min(minRoofPierR, r);
                }
                require(minRoofPierR > maxSolidR + 0.35f,
                        tag + " district=" + std::to_string(idx) +
                        ": roofscape near pier (r=" + std::to_string(minRoofPierR) +
                        ") intrudes into street/GateVista (maxR=" + std::to_string(maxSolidR) + ")");
            }
        }
    }
}

bool segHitsMeshRange(const iron::WorldMesh& mesh, size_t count, Vec3 a, Vec3 b) {
    const Vec3 d = b - a;
    for (size_t i = 0; i + 2 < count; i += 3) {
        const Vec3 p0 = mesh[i].position;
        const Vec3 e1 = mesh[i + 1].position - p0;
        const Vec3 e2 = mesh[i + 2].position - p0;
        const Vec3 h = iron::cross(d, e2);
        const float det = iron::dot(e1, h);
        if (std::abs(det) < 1e-7f) continue;
        const float inv = 1.f / det;
        const Vec3 s = a - p0;
        const float u = iron::dot(s, h) * inv;
        if (u < -1e-4f || u > 1.f + 1e-4f) continue;
        const Vec3 q = iron::cross(s, e1);
        const float v = iron::dot(d, q) * inv;
        if (v < -1e-4f || u + v > 1.f + 1e-4f) continue;
        const float t = iron::dot(e2, q) * inv;
        if (t >= -1e-4f && t <= 1.f + 1e-4f) return true;
    }
    return false;
}

void verifySealedCityMasonry(const std::filesystem::path& root) {
    for (Playspace area : {Playspace{1.40f, 2.20f}, Playspace{2.4f, 2.4f}, Playspace{4.0f, 4.0f}}) {
        for (uint32_t seed : {42u, 137u, 777u, 999u}) {
            CityRun run(root, seed, area, OutdoorWeather::MistyDay);
            const std::string tag = "masonry seed=" + std::to_string(seed) + " area=" +
                                    std::to_string(area.width) + "x" + std::to_string(area.depth);

            std::array<std::vector<GateVista>, cityDistrictCount> allVistas;
            for (int idx = 0; idx < cityDistrictCount; ++idx) {
                run.enterDistrict(idx);
                const auto& d = run.layout().district(idx);
                const auto& art = run.art();
                allVistas[idx] = art.vistas;

                // 1. Every solid visualEdge & L-corner must be watertight (zero gaps along walls,
                //    parapets, coping slabs, or perpendicular corners).
                const auto& edges = d.visualEdges.empty() ? d.room.edges : d.visualEdges;
                const Vec3 westPortalInward = d.canonicalDirToWorld(1.f, 0.f);
                for (size_t ei = 0; ei < edges.size(); ++ei) {
                    const auto& e = edges[ei];
                    const Vec3 ab = e.b - e.a;
                    const float len = std::hypot(ab.x, ab.z);
                    if (len < 0.06f) continue;
                    const Vec3 in = iron::unit({-(e.b.z - e.a.z), 0.f, e.b.x - e.a.x});
                    const Vec3 mid = (e.a + e.b) * 0.5f;
                    const bool skipOssuaryOpening =
                        d.hasOssuaryPortal &&
                        iron::dot(in, d.ossuaryPortalInward) > 0.9f &&
                        std::abs(iron::dot(e.a - d.ossuaryPortalCenter, d.ossuaryPortalInward)) < 0.15f;
                    if (!skipOssuaryOpening) {
                        const float probeY = mid.y + 0.45f;
                        require(segHitsMeshRange(art.mesh, art.outdoorSkyStart,
                                                 {mid.x + in.x * 0.12f, probeY, mid.z + in.z * 0.12f},
                                                 {mid.x - in.x * 0.28f, probeY, mid.z - in.z * 0.28f}),
                                tag + " d=" + std::to_string(idx) + ": wall/parapet seam gap at edge " + std::to_string(ei));
                    }
                    // On Mourning Viaduct:
                    //  - Open overlook parapets must have a solid 3D coping cap seated FLUSH across the
                    //    inner parapet face (zero 3 cm coping slot!).
                    //  - The West portal-side wall between G23 and G34 must rise continuously as a solid
                    //    gatehouse wall (zero awkward tall sky slot between the two archways!).
                    if (d.kind == DistrictKind::MourningViaduct) {
                        if (iron::dot(in, westPortalInward) > 0.9f) {
                            require(segHitsMeshRange(art.mesh, art.outdoorSkyStart,
                                                     {mid.x + in.x * 0.14f, 2.55f, mid.z + in.z * 0.14f},
                                                     {mid.x - in.x * 0.30f, 2.55f, mid.z - in.z * 0.30f}),
                                    tag + ": MourningViaduct West gatehouse wall missing upper masonry between archways");
                        } else {
                            // Vertical downward ray right over the inner parapet lip (1 cm outward from inner face):
                            // catches the old `-inward * 0.03f` coping slot bug!
                            const Vec3 lip = mid - in * 0.01f;
                            require(segHitsMeshRange(art.mesh, art.outdoorSkyStart,
                                                     {lip.x, lip.y + 0.95f, lip.z},
                                                     {lip.x, lip.y + 0.72f, lip.z}),
                                    tag + ": MourningViaduct parapet coping slot detected at inner wall lip");
                        }
                    }

                    // Check every perpendicular L-corner bisector for watertight corner masonry!
                    for (size_t ej = ei + 1; ej < edges.size(); ++ej) {
                        const auto& o = edges[ej];
                        const Vec3 od = o.b - o.a;
                        if (std::hypot(od.x, od.z) < 0.06f) continue;
                        const Vec3 inO = iron::unit({-(o.b.z - o.a.z), 0.f, o.b.x - o.a.x});
                        if (std::abs(iron::dot(in, inO)) > 0.2f) continue;
                        for (Vec3 p0 : {e.a, e.b}) {
                            for (Vec3 p1 : {o.a, o.b}) {
                                if (std::hypot(p0.x - p1.x, p0.z - p1.z) < 0.02f) {
                                    const Vec3 bis = iron::unit(in + inO);
                                    const float cy = std::min(p0.y, p1.y) + 0.45f;
                                    require(segHitsMeshRange(art.mesh, art.outdoorSkyStart,
                                                             {p0.x + bis.x * 0.14f, cy, p0.z + bis.z * 0.14f},
                                                             {p0.x - bis.x * 0.32f, cy, p0.z - bis.z * 0.32f}),
                                            tag + " d=" + std::to_string(idx) + ": open masonry L-corner detected");
                                }
                            }
                        }
                    }
                }

                // 2. Every open Gate archway must have solid jamb reveals, full-height spandrels
                //    (zero sky notch above doorways on enclosed districts!), and tight GateVista masks.
                auto checkArchway = [&](const Gate& g, bool isEntry) {
                    if (g.destination < 0) return;
                    const Vec3 out = iron::unit(isEntry ? (g.forward * -1.f) : g.forward, {0, 0, -1});
                    const Vec3 right{-out.z, 0.f, out.x};
                    const float sharedClear = art_detail::sharedGateClearance(run.layout(), idx, g.destination);
                    // Solid spandrel above the arch crown!
                    const float spandrelY = sharedClear + 0.45f;
                    require(segHitsMeshRange(art.mesh, art.outdoorSkyStart,
                                             g.center - out * 0.14f + Vec3{0, spandrelY, 0},
                                             g.center + out * 0.06f + Vec3{0, spandrelY, 0}),
                            tag + " d=" + std::to_string(idx) + ": missing archway spandrel masonry above gate");
                    // Enclosed street districts must extend over-gate masonry cleanly to full facadeHeight!
                    if (d.kind != DistrictKind::MourningViaduct) {
                        const float upperY = d.facadeHeight - 0.35f;
                        require(segHitsMeshRange(art.mesh, art.outdoorSkyStart,
                                                 g.center - out * 0.14f + Vec3{0, upperY, 0},
                                                 g.center + out * 0.06f + Vec3{0, upperY, 0}),
                                tag + " d=" + std::to_string(idx) + ": sky notch above doorway below facadeHeight");
                    }
                    // Solid vertical jamb reveal on both left and right sides strictly on viewer side (z in [-0.052, +0.002])!
                    for (float s : {-1.f, 1.f}) {
                        const Vec3 insideJamb = g.center + right * (s * (g.halfWidth - 0.04f)) - out * 0.025f + Vec3{0, 1.35f, 0};
                        const Vec3 outsideJamb = g.center + right * (s * (g.halfWidth + 0.06f)) - out * 0.025f + Vec3{0, 1.35f, 0};
                        require(segHitsMeshRange(art.mesh, art.outdoorSkyStart, insideJamb, outsideJamb),
                                tag + " d=" + std::to_string(idx) + ": open archway vertical jamb slit");
                    }
                    // Tight GateVista portal mask (<= halfWidth + 0.005 m, preventing 2 cm fog bleed beside jambs!).
                    bool foundVista = false;
                    for (const auto& v : art.vistas) {
                        if (v.destination == g.destination) {
                            foundVista = true;
                            require(v.halfWidth <= g.halfWidth + 0.005f,
                                    tag + " d=" + std::to_string(idx) + ": GateVista mask too wide past stone jamb");
                            require(std::abs(v.height - (sharedClear + 0.006f)) < 0.002f,
                                    tag + " d=" + std::to_string(idx) + ": GateVista height mismatches shared arch clearance");
                        }
                    }
                    require(foundVista, tag + " d=" + std::to_string(idx) + ": missing GateVista for open gate");
                };
                checkArchway(d.room.entry, true);
                checkArchway(d.room.exit, false);
                if (d.room.branch) checkArchway(*d.room.branch, false);
            }

            // 3. Every reciprocal GateVista pair across districts must have identical height & width!
            for (int a = 0; a < cityDistrictCount; ++a) {
                for (const auto& va : allVistas[a]) {
                    bool matched = false;
                    for (const auto& vb : allVistas[va.destination]) {
                        if (vb.destination == a) {
                            require(std::abs(va.height - vb.height) < 1e-4f &&
                                    std::abs(va.halfWidth - vb.halfWidth) < 1e-4f,
                                    tag + ": asymmetric GateVista dimensions between districts " +
                                    std::to_string(a) + " and " + std::to_string(va.destination));
                            matched = true;
                        }
                    }
                    require(matched, tag + ": missing reciprocal GateVista");
                }
            }
        }
    }
}

void verifyOssuaryGateStorageAndVolumetrics(const std::filesystem::path& root) {
    const std::array<Playspace, 4> playspaces{{
        {1.40f, 2.20f}, {2.0f, 1.5f}, {2.4f, 2.4f}, {4.0f, 4.0f}
    }};
    for (Playspace area : playspaces) {
        for (uint32_t seed : {42u, 137u}) {
            CityRun run(root, seed, area, OutdoorWeather::MoonlitNight);
            require(run.unlockedFloorMask() == 0x01u, "CityRun must start with ONLY Floor 1 unlocked (0x01)");
            require(run.isFloorUnlocked(0), "Floor 1 must be unlocked initially");
            for (int f = 1; f < 8; ++f) {
                require(!run.isFloorUnlocked(f), "Floors II..VIII must start locked");
            }
            require(run.selectedFloor() == 0, "Selected floor must default to Floor 1 (0)");
            require(run.storageChestDistrict() != int(DistrictKind::OssuaryGate),
                    "Storage chest must be relocated OUT of District 4 (Ossuary Gate Forecourt)");
            require(run.storageChestDistrict() == int(DistrictKind::CisternPlaza),
                    "Storage chest must anchor in District 2 (Cathedral Cistern Plaza sanctuary)");

            run.enterDistrict(int(DistrictKind::OssuaryGate));
            const auto& d = run.layout().current();
            require(d.hasOssuaryPortal && !d.hasStorageChest,
                    "District 4 must hold Ossuary Portal exclusively with NO Storage Chest");

            // 1. Dungeon Entry Portal trigger sits strictly inside walkable forecourt.
            const Vec3 trig = run.dungeonEntryPortalPos();
            require(d.room.walkable({trig.x, 0.f, trig.z}), "Dungeon Entry Portal trigger outside walkable floor");
            require(run.dungeonEntryPortalTriggerRadius() >= 0.22f, "Dungeon Entry Portal trigger radius too narrow");

            // 2. All 8 Floor Gate Alcoves (I..VIII) sit off-aisle on raised kerb, mutually non-overlapping,
            //    and within natural VR reach from their walkable standPosition even at 1.40x2.20 m!
            const auto& gates = run.floorGates();
            for (int f = 0; f < 8; ++f) {
                const auto& fg = gates[size_t(f)];
                require(fg.floor == f, "FloorGateAnchor floor index mismatch");
                require(!d.room.walkable({fg.position.x, 0.f, fg.position.z}),
                        "FloorGateAnchor pedestal intrudes into physical walkable floor");
                require(d.onVisualFloor({fg.position.x, 0.f, fg.position.z}),
                        "FloorGateAnchor pedestal not grounded on forecourt apron");
                require(d.room.walkable({fg.standPosition.x, 0.f, fg.standPosition.z}),
                        "FloorGateAnchor standPosition not walkable");
                const float reach = std::hypot(fg.glyphCenter.x - fg.standPosition.x,
                                               fg.glyphCenter.z - fg.standPosition.z);
                require(reach >= 0.12f && reach <= 0.45f, "FloorGateAnchor outside comfortable VR arm reach");
                for (int g = f + 1; g < 8; ++g) {
                    const float sep = std::hypot(fg.position.x - gates[size_t(g)].position.x,
                                                 fg.position.z - gates[size_t(g)].position.z);
                    require(sep >= 0.16f, "Adjacent FloorGateAnchor pedestals overlap");
                }
            }

            // 3. Dedicated 20-Slot City Storage Chest Sanctuary in District 2 (Cathedral Cistern Plaza):
            //    grounded off-aisle on its raised sanctuary dais with a warm radial lantern halo,
            //    clear of walking lanes, open gates, and all 12 MD3 city props even at 1.40x2.20 m!
            run.enterDistrict(run.storageChestDistrict());
            const auto& dChest = run.layout().current();
            require(dChest.hasStorageChest && !dChest.hasOssuaryPortal,
                    "Storage Chest Sanctuary district must have hasStorageChest and NO Ossuary Portal");
            const Vec3 sc = run.storageChestPos();
            const Vec3 scStand = run.storageChestStandPos();
            require(!dChest.room.walkable({sc.x, 0.f, sc.z}), "Storage Chest anchor intrudes into walkable aisle");
            require(dChest.onVisualFloor({sc.x, 0.f, sc.z}), "Storage Chest anchor outside visual sanctuary dais");
            require(dChest.room.walkable({scStand.x, 0.f, scStand.z}), "Storage Chest standPosition not walkable");
            const float chestReach = std::hypot(sc.x - scStand.x, sc.z - scStand.z);
            require(chestReach >= 0.20f && chestReach <= 0.48f, "Storage Chest outside comfortable VR reach");
            require(prop_detail::minPathDistXZ(dChest.room.path, sc) >= 0.40f, "Storage Chest crowds street centerline");
            // Verify warm radial lantern halo emits above the sanctuary dais in District 2!
            bool hasSanctuaryHalo = false;
            for (const auto& v : run.art().volumetric) {
                if (std::abs(v.textured - 14.f) < 0.5f &&
                    std::hypot(v.position.x - sc.x, v.position.z - sc.z) < 0.85f &&
                    v.position.y > 1.3f) {
                    hasSanctuaryHalo = true;
                    break;
                }
            }
            require(hasSanctuaryHalo, "Storage Chest Sanctuary missing warm radial volumetric lantern halo");
            for (const auto& p : run.districtProps(run.storageChestDistrict())) {
                const float dProp = std::hypot(p.position.x - sc.x, p.position.z - sc.z);
                const float fullRad = run.catalog().meta(p.id).footprintRadius * p.scale;
                require(dProp >= std::max(0.45f, fullRad + 0.54f),
                        "City MD3 prop " + p.id + " overlaps Storage Chest sanctuary (dist=" +
                        std::to_string(dProp) + " m, req>=" + std::to_string(fullRad + 0.54f) + " m)");
            }

            // 4. Verify dynamic unlock & floor selection updates CityArt & DungeonArt mirror cleanly on District 4.
            run.enterDistrict(int(DistrictKind::OssuaryGate));
            const uint64_t rev0 = run.artRevision();
            const size_t vol0 = run.art().volumetric.size();
            require(vol0 > 0 && run.dungeonArt().volumetric.size() == vol0,
                    "Ossuary Gate Forecourt missing volumetric lightbeams or DungeonArt mirror");
            run.setUnlockedFloorMask(0x03u);
            require(run.isFloorUnlocked(0) && run.isFloorUnlocked(1) && !run.isFloorUnlocked(2),
                    "setUnlockedFloorMask(0x03) unlock bitmask mismatch");
            require(run.artRevision() > rev0, "setUnlockedFloorMask did not rebuild art");
            run.setSelectedFloor(1);
            require(run.selectedFloor() == 1, "setSelectedFloor(1) failed");
        }
    }

    // 5. Verify random weather rolling hits all 3 OutdoorWeather modes & volumetric lights exist
    //    across every district and weather mode (lamps/sconces glow==14, portal/beacon glow==15).
    CityRun weatherRun(root, 137u, {1.40f, 2.20f});
    std::set<int> rolled;
    for (uint32_t s = 1u; s <= 24u; ++s) {
        rolled.insert(int(weatherRun.rollRandomWeather(s * 977u)));
    }
    require(rolled.size() == 3u, "rollRandomWeather did not cover all 3 OutdoorWeather modes");

    for (OutdoorWeather w : {OutdoorWeather::MistyDay, OutdoorWeather::RainyStorm, OutdoorWeather::MoonlitNight}) {
        weatherRun.setWeather(w);
        for (int idx = 0; idx < cityDistrictCount; ++idx) {
            weatherRun.enterDistrict(idx);
            const auto& art = weatherRun.art();
            const auto& dArt = weatherRun.dungeonArt();
            require(!art.volumetric.empty(), "Missing volumetric lightbeams in city district " + std::to_string(idx));
            require(dArt.volumetric.size() == art.volumetric.size() &&
                    dArt.beyondVolumetric.size() == art.beyondVolumetric.size(),
                    "CityRun::dungeonArt() volumetric mirror out of sync");
            bool hasLampHalo = false, hasPortalCol = false;
            std::vector<iron::WorldVertex> cityHalos;
            float portalMinY = 1e8f, portalMaxY = -1e8f;
            for (const auto& v : art.volumetric) {
                require(std::isfinite(v.position.x) && std::isfinite(v.position.y) && std::isfinite(v.position.z),
                        "Non-finite city volumetric vertex");
                require(v.u >= -1e-4f && v.u <= 1.0001f && v.v >= -1e-4f && v.v <= 1.0001f,
                        "City volumetric UV outside [0, 1]");
                if (std::abs(v.textured - 14.f) < 0.5f) { hasLampHalo = true; cityHalos.push_back(v); }
                if (std::abs(v.textured - 15.f) < 0.5f) {
                    hasPortalCol = true;
                    portalMinY = std::min(portalMinY, v.position.y);
                    portalMaxY = std::max(portalMaxY, v.position.y);
                }
            }
            require(hasLampHalo, "Missing streetlamp/sconce volumetric halos (glow=14) in district " + std::to_string(idx));
            require(cityHalos.size() % 36u == 0u,
                    "City glow=14 halos must be 36-vert icosahedral clusters in district " + std::to_string(idx));
            std::vector<Vec3> haloCenters;
            for (size_t off = 0; off < cityHalos.size(); off += 36u) {
                Vec3 lo{1e8f, 1e8f, 1e8f}, hi{-1e8f, -1e8f, -1e8f};
                float minU = 1e8f, maxU = -1e8f, minV = 1e8f, maxV = -1e8f;
                for (size_t k = 0; k < 36u; ++k) {
                    const auto& p = cityHalos[off + k];
                    lo = {std::min(lo.x, p.position.x), std::min(lo.y, p.position.y), std::min(lo.z, p.position.z)};
                    hi = {std::max(hi.x, p.position.x), std::max(hi.y, p.position.y), std::max(hi.z, p.position.z)};
                    minU = std::min(minU, p.u); maxU = std::max(maxU, p.u);
                    minV = std::min(minV, p.v); maxV = std::max(maxV, p.v);
                }
                const float dx = hi.x - lo.x, dy = hi.y - lo.y, dz = hi.z - lo.z;
                const float mn = std::min({dx, dy, dz}), mx = std::max({dx, dy, dz});
                require(minU <= 0.01f && maxU >= 0.99f && minV <= 0.01f && maxV >= 0.99f,
                        "City glow=14 halo missing [0,1]^2 radial quad UVs in district " + std::to_string(idx));
                require(mn >= 0.45f && mx <= 1.85f && (mx / mn) <= 1.25f,
                        "City glow=14 halo has elongated directional cone aspect ratio in district " + std::to_string(idx));
                haloCenters.push_back((lo + hi) * 0.5f);
            }
            // Verify every placed iron_streetlamp prop has a glow=14 radial halo centered directly on its glass flame cage!
            for (const auto& p : weatherRun.districtProps(idx)) {
                if (p.id != "iron_streetlamp") continue;
                const Vec3 flame = p.position + iron::rotate(iron::angles(p.yaw), Vec3{0.f, 1.86f * p.scale, -0.31f * p.scale});
                bool matched = false;
                for (const Vec3& c : haloCenters) {
                    if (iron::length(c - flame) < 0.08f) { matched = true; break; }
                }
                require(matched, "iron_streetlamp missing centered glow=14 radial halo on glass lantern cage in district " + std::to_string(idx));
            }
            if (idx == int(DistrictKind::OssuaryGate)) {
                require(hasPortalCol && (portalMaxY - portalMinY) >= 1.80f,
                        "Missing vertical Ossuary Entry Portal volumetric column (glow=15) in District 4");
            }
        }
    }
}

} // namespace

int main(int argc, char** argv) try {
    const std::filesystem::path root = (argc >= 2) ? std::filesystem::path(argv[1]) : std::filesystem::current_path();

    // Verify unseeded runs randomize cleanly via generateRunSeed().
    const CityLayout randA(0u, {1.40f, 2.20f});
    const CityLayout randB(0u, {1.40f, 2.20f});
    require(randA.seed() != 0u && randB.seed() != 0u && randA.seed() != randB.seed(),
            "Unseeded CityLayout runs must generate distinct non-zero seeds");

    // Verify all 12 MD3 city props + TGA skins.
    verifyMd3Catalog(root);

    // Hard physical-playspace regression across ALL 4 Guardian sizes x ALL 4 seeds!
    const std::array<Playspace, 4> playspaces{{
        {1.40f, 2.20f}, {2.0f, 1.5f}, {2.4f, 2.4f}, {4.0f, 4.0f}
    }};
    const std::array<uint32_t, 4> seeds{{42u, 137u, 777u, 999u}};

    for (Playspace area : playspaces) {
        double loopMetres = 0.0;
        for (uint32_t seed : seeds) {
            verifyPhysicalPlayspaceTraversal(root, seed, area, loopMetres);
        }
        std::cout << "  [OK] playspace " << std::fixed << std::setprecision(2)
                  << area.width << "x" << area.depth << " m (4 seeds): "
                  << "1:1 physical loop=" << loopMetres << " m, 0 Guardian breaches, 12/12 MD3 props clear\n";
    }

    // Verify world-space architecture alignment (no X mirroring) & sky clearance past GateVistas!
    verifyArtAlignmentAndSkyClearance(root);

    // Verify all 3 weather modes, high-altitude fine rain curtains, & live lightning strike dynamics.
    verifyWeatherModes(root);

    // Verify sealed watertight masonry (parapet coping, L-corners, viaduct gatehouse, archway jambs/spandrels).
    verifySealedCityMasonry(root);

    // Verify Ossuary Gate Floor-Entry Area (Floors I..VIII), 20-Slot Storage Chest anchor, random weather & volumetrics!
    verifyOssuaryGateStorageAndVolumetrics(root);

    std::cout << "check_city_enviro PASS: 100% physical 1:1 room-scale playspace folding across "
              << "4 Guardians (incl. 1.40x2.20 m) x 4 seeds, 5 districts forward+reverse on foot, "
              << "12/12 MD3 props grounded & aisle-clear, Ossuary Gate + Storage Chest + Volumetrics verified.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << "\n";
    return 1;
}
