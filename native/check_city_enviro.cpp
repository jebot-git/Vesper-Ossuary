// Comprehensive verification suite for the encounter-free Gothic City & Streets
// navigation prototype across seeds, physical playspaces, all 12 MD3 city props,
// continuous GateVista portals, and all 3 weather modes.
#include "city_run.hpp"
#include "relic_tga.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>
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

void walkToTarget(CityRun& run, Vec3 goal, int expectedDest, const std::string& label) {
    constexpr int maxSteps = 220;
    constexpr float stepLen = 0.08f;
    const int startDistrict = run.layout().currentIndex();
    for (int step = 0; step < maxSteps; ++step) {
        const Vec3 cur = run.layout().feet();
        const Vec3 delta{goal.x - cur.x, 0.f, goal.z - cur.z};
        const float dist = std::hypot(delta.x, delta.z);
        const Vec3 next = (dist <= stepLen)
                              ? Vec3{goal.x, cur.y, goal.z}
                              : Vec3{cur.x + delta.x * (stepLen / dist), cur.y, cur.z + delta.z * (stepLen / dist)};
        auto ev = run.stepWorld(next);
        if (ev) {
            require(ev->fromDistrict == startDistrict, label + ": unexpected fromDistrict");
            require(ev->toDistrict == expectedDest,
                    label + ": expected dest " + std::to_string(expectedDest) +
                    " got " + std::to_string(ev->toDistrict));
            require(std::isfinite(ev->arrivalWorld.x) && std::isfinite(ev->arrivalWorld.y) &&
                    std::isfinite(ev->arrivalWorld.z), label + ": non-finite arrival");
            require(run.layout().current().room.walkable(run.layout().feet()),
                    label + ": arrival not walkable");
            return;
        }
        // If we reached an intermediate waypoint without expecting a crossing, stop.
        if (expectedDest < 0 && dist <= stepLen) return;
    }
    if (expectedDest >= 0) {
        throw std::runtime_error("check_city_enviro FAILED: stuck / failed to cross in " + label);
    }
}

void walkPathThroughGate(CityRun& run, const std::vector<Vec3>& path, const Gate& gate,
                         bool isEntry, int expectedDest, const std::string& label) {
    for (size_t i = 1; i + 1 < path.size(); ++i) {
        walkToTarget(run, path[i], -1, label + " waypoint");
    }
    const Vec3 out = iron::unit(isEntry ? (gate.forward * -1.f) : gate.forward, {0, 0, -1});
    const Vec3 pushThrough = gate.center + out * 0.45f;
    walkToTarget(run, pushThrough, expectedDest, label);
}

void verifyGeometryAndReciprocity(const CityLayout& layout, const std::string& tag) {
    require(layout.encounterCount() == 0 && layout.enemyCount() == 0,
            tag + ": non-zero encounter/enemy count");

    for (int i = 0; i < cityDistrictCount; ++i) {
        const auto& d = layout.district(i);
        const auto& r = d.room;
        require(r.outdoors && r.safeRoom && !r.windowAmbushEligible && !r.doppelgangerEligible,
                tag + ": district " + std::to_string(i) + " violates encounter-free safe outdoor invariant");
        require(!r.floors.empty(), tag + ": empty floors");
        require(!r.edges.empty(), tag + ": empty wall edges");

        // Verify every WallEdge has exact inward walkable / outward non-walkable polarity (zero invisible corners).
        for (const auto& e : r.edges) {
            const float len = std::hypot(e.b.x - e.a.x, e.b.z - e.a.z);
            require(std::isfinite(len) && len > 1e-3f, tag + ": degenerate wall edge");
            const Vec3 mid = (e.a + e.b) * 0.5f;
            const Vec3 in = iron::unit({-(e.b.z - e.a.z), 0.f, e.b.x - e.a.x});
            require(r.walkable(mid + in * 0.04f), tag + ": wall edge inward side not walkable in district " + std::to_string(i));
            require(!r.walkable(mid - in * 0.08f), tag + ": wall edge outward side leaked into walkable floor in district " + std::to_string(i));
        }

        // Verify strict reciprocal gate widths and portal transforms.
        auto checkGate = [&](const Gate& g, bool isEntry) {
            if (g.destination < 0) return;
            const auto xf = layout.portalTransform(i, g.destination);
            require(xf.has_value(), tag + ": missing reciprocal portal " + std::to_string(i) + "->" + std::to_string(g.destination));
            const auto rev = layout.portalTransform(g.destination, i);
            require(rev.has_value(), tag + ": missing reverse portal " + std::to_string(g.destination) + "->" + std::to_string(i));
            require(std::abs(xf->halfWidth - rev->halfWidth) < 1e-4f,
                    tag + ": non-reciprocal street gate widths");
            require(std::abs(xf->halfWidth - g.halfWidth) < 1e-4f,
                    tag + ": portal halfWidth mismatch");
            // Verify center of gate is walkable right inside the throat.
            const Vec3 in = iron::unit(isEntry ? g.forward : (g.forward * -1.f), {0, 0, -1});
            require(r.walkable(g.center + in * 0.03f), tag + ": gate throat not walkable");
            // Round-trip rigid transform test.
            const Vec3 probe = xf->centerB + xf->inwardB * 1.25f + xf->rightB * 0.35f + Vec3{0, 1.1f, 0};
            const Vec3 inA = xf->pointBtoA(probe);
            const Vec3 backB = xf->pointAtoB(inA);
            require(iron::length(backB - probe) < 1e-4f, tag + ": portal transform round-trip drift");
        };
        checkGate(r.entry, true);
        checkGate(r.exit, false);
        if (r.branch) checkGate(*r.branch, false);
    }
}

void verifyFullCityTraversal(const std::filesystem::path& root, uint32_t seed, Playspace area) {
    const std::string tag = "seed=" + std::to_string(seed) + " area=" +
                            std::to_string(area.width) + "x" + std::to_string(area.depth);
    CityRun run(root, seed, area, OutdoorWeather::MoonlitNight);
    verifyGeometryAndReciprocity(run.layout(), tag);

    // 1. Walk full 5-district progression loop: 0 -> 1 -> 2 -> 3 -> 4 -> 0!
    run.enterDistrict(0);
    walkPathThroughGate(run, run.layout().district(0).room.path,
                        run.layout().district(0).room.exit, false, 1, tag + " 0->1");
    walkPathThroughGate(run, run.layout().district(1).room.path,
                        run.layout().district(1).room.exit, false, 2, tag + " 1->2");
    walkPathThroughGate(run, run.layout().district(2).room.path,
                        run.layout().district(2).room.exit, false, 3, tag + " 2->3");

    // Verify Mourning Viaduct rises cleanly to elevated bridge deck (y > 0.40m) mid-crossing!
    float peakViaductY = 0.f;
    {
        const auto& vPath = run.layout().district(3).room.path;
        for (size_t i = 1; i + 1 < vPath.size(); ++i) {
            walkToTarget(run, vPath[i], -1, tag + " viaduct climb");
            peakViaductY = std::max(peakViaductY, run.layout().feet().y);
        }
        require(peakViaductY >= 0.42f, tag + ": Mourning Viaduct bridge deck did not elevate (" + std::to_string(peakViaductY) + ")");
        const auto& g = run.layout().district(3).room.exit;
        walkToTarget(run, g.center + g.forward * 0.45f, 4, tag + " 3->4");
    }

    // Ossuary Gate Forecourt -> return loop via side postern branch back to Cobblestone High Street (4 -> 0).
    {
        const auto& d4 = run.layout().district(4);
        require(d4.hasOssuaryPortal, tag + ": Ossuary Gate Forecourt missing grand dungeon portal");
        require(d4.room.branch.has_value(), tag + ": Ossuary Gate Forecourt missing return branch");
        walkPathThroughGate(run, d4.room.branchPath, *d4.room.branch, false, 0, tag + " 4->0");
    }

    // All 5 districts visited!
    require(run.layout().visitedMask() == 0x1fu, tag + ": did not visit all 5 districts");

    // 2. Verify side-wynd shortcut 0 <-> 2 in both directions!
    {
        const auto& d0 = run.layout().district(0);
        walkPathThroughGate(run, d0.room.branchPath, *d0.room.branch, false, 2, tag + " 0->2 branch");
        // Walk into plaza center then return back through branch 2 -> 0.
        walkToTarget(run, {0.f, 0.f, 0.f}, -1, tag + " plaza center");
        const auto& d2 = run.layout().district(2);
        walkPathThroughGate(run, d2.room.branchPath, *d2.room.branch, false, 0, tag + " 2->0 return");
    }

    // 3. Verify physical VR room-scale stepStage() stays finite and smoothly slides inside bounds.
    run.enterDistrict(0);
    for (int k = 0; k <= 20; ++k) {
        const float z = 0.35f - 0.03f * float(k);
        run.stepStage({0.12f * std::sin(float(k) * 0.3f), 0.f, z});
        const Vec3 f = run.layout().feet();
        require(std::isfinite(f.x) && std::isfinite(f.y) && std::isfinite(f.z), tag + ": non-finite stage step");
        require(run.layout().current().room.walkable(f), tag + ": stage step left walkable floor");
    }

    // 4. Verify every placed MD3 prop across all 5 districts is grounded and strictly clear of navigation!
    std::set<std::string> placedIds;
    for (int i = 0; i < cityDistrictCount; ++i) {
        const auto& d = run.layout().district(i);
        const auto& props = run.districtProps(i);
        require(!props.empty(), tag + ": district " + std::to_string(i) + " has zero placed MD3 props");
        for (const auto& p : props) {
            placedIds.insert(p.id);
            require(d.room.walkable({p.position.x, 0.f, p.position.z}),
                    tag + ": prop " + p.id + " outside walkable floor");
            const float floorY = d.room.height(p.position.x, p.position.z);
            require(std::abs(p.position.y - floorY) < 1e-3f,
                    tag + ": prop " + p.id + " not grounded on floorY");
            // Verify clear of every open gate throat!
            auto checkThroat = [&](const Gate& g, bool isEntry) {
                if (g.destination < 0) return;
                const Vec3 out = iron::unit(isEntry ? (g.forward * -1.f) : g.forward, {0, 0, -1});
                const Vec3 right{-out.z, 0.f, out.x};
                const Vec3 rel = p.position - g.center;
                const float along = iron::dot(rel, out);
                const float lat = std::abs(iron::dot(rel, right));
                require(!(along > -0.75f && lat < g.halfWidth + 0.08f),
                        tag + ": prop " + p.id + " intrudes on gate throat in district " + std::to_string(i));
            };
            checkThroat(d.room.entry, true);
            checkThroat(d.room.exit, false);
            if (d.room.branch) checkThroat(*d.room.branch, false);
            // Verify clear of walking centerline!
            const float pathDist = prop_detail::minPathDistXZ(d.room.path, p.position);
            require(pathDist >= 0.36f,
                    tag + ": prop " + p.id + " too close to street centerline (" + std::to_string(pathDist) + " m)");
        }
    }
    std::string missing;
    for (const auto& id : run.catalog().ids()) {
        if (!placedIds.contains(id)) missing += (missing.empty() ? "" : ", ") + id;
    }
    require(placedIds.size() == 12u,
            tag + ": expected all 12 unique MD3 props placed across the city, got " +
            std::to_string(placedIds.size()) + " (missing: " + missing + ")");
}

void verifyMd3Catalog(const std::filesystem::path& root) {
    CityPropCatalog catalog(root);
    require(catalog.size() == 12u, "Expected 12 city MD3 props in manifest, got " + std::to_string(catalog.size()));

    const std::vector<std::string> expected{
        "iron_streetlamp", "hanging_apothecary_sign", "oxblood_street_banner",
        "plague_handcart", "gothic_stone_fountain", "street_reliquary_shrine",
        "cobbled_stone_bollard", "rain_barrel_cluster", "iron_arch_gate",
        "chimney_gargoyle_plinth", "market_canvas_stall", "iron_drain_grate"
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

        RelicBatches b0, b1;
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
    require(animatedCount >= 5, "Expected multiple animated city MD3 props");
}

void verifyWeatherModes(const std::filesystem::path& root) {
    constexpr uint32_t seed = 137u;
    for (OutdoorWeather w : {OutdoorWeather::MistyDay, OutdoorWeather::RainyStorm, OutdoorWeather::MoonlitNight}) {
        CityRun run(root, seed, {2.4f, 2.4f}, w);
        for (int idx = 0; idx < cityDistrictCount; ++idx) {
            run.enterDistrict(idx);
            const auto& art = run.art();
            require(art.outdoorSkyStart > 0 && art.outdoorSkyStart < art.mesh.size(),
                    "Missing outdoor sky geometry in district " + std::to_string(idx));
            require(!art.vistas.empty(), "Missing GateVista portals in district " + std::to_string(idx));
            require(!art.beyond.empty(), "Empty beyond vista geometry in district " + std::to_string(idx));

            bool hasBolt = false, hasRain = false, hasMist = false;
            for (const auto& v : art.mesh) {
                require(std::isfinite(v.position.x) && std::isfinite(v.position.y) && std::isfinite(v.position.z),
                        "Non-finite city art vertex");
                if (std::abs(v.textured - 10.f) < 0.2f) hasBolt = true;
                if (std::abs(v.textured - 11.f) < 0.2f) hasRain = true;
                if (std::abs(v.textured - 12.f) < 0.2f) hasMist = true;
            }
            if (w == OutdoorWeather::RainyStorm) {
                require(hasBolt && hasRain, "RainyStorm missing 3D lightning bolts or slanted rain curtains");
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
    for (uint32_t seed : {42u, 137u, 777u}) {
        CityRun run(root, seed, {2.4f, 2.4f}, OutdoorWeather::MoonlitNight);
        const std::string tag = "art seed=" + std::to_string(seed);

        // 1. HighStreet side-wynd spur architecture must match d.branchSide (no X mirroring).
        {
            run.enterDistrict(0);
            const auto& d = run.layout().district(0);
            const auto& art = run.art();
            int rightSide = 0, wrongSide = 0;
            for (size_t i = 0; i < art.outdoorSkyStart; ++i) {
                const Vec3 p = art.mesh[i].position;
                if (p.y < 0.005f && std::abs(p.x) > d.streetHalfWidth + 0.72f) {
                    if (p.x * d.branchSide > 0.f) ++rightSide;
                    else ++wrongSide;
                }
            }
            require(rightSide > 0 && wrongSide == 0,
                    tag + ": HighStreet side-wynd floor architecture mirrored on X");
        }

        // 2. VaultedAlley turned east-west leg architecture must match d.turnSign (no X mirroring).
        {
            run.enterDistrict(1);
            const auto& d = run.layout().district(1);
            const auto& art = run.art();
            int rightSide = 0, wrongSide = 0;
            for (size_t i = 0; i < art.outdoorSkyStart; ++i) {
                const Vec3 p = art.mesh[i].position;
                if (p.y < 0.005f && std::abs(p.x) > d.streetHalfWidth + 0.72f) {
                    if (p.x * d.turnSign > 0.f) ++rightSide;
                    else ++wrongSide;
                }
            }
            require(rightSide > 0 && wrongSide == 0,
                    tag + ": VaultedAlley turned corridor architecture mirrored on X");
        }

        // 3. CisternPlaza stone fountain dais must center on d.fountainCenter (matching MD3 fountain!).
        {
            run.enterDistrict(2);
            const auto& d = run.layout().district(2);
            const auto& art = run.art();
            double sumX = 0.0, sumZ = 0.0;
            int daisVerts = 0;
            for (size_t i = 0; i < art.outdoorSkyStart; ++i) {
                const Vec3 p = art.mesh[i].position;
                if (p.y > 0.010f && p.y < 0.020f) {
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

        // 4. Verify roofscape() near piers/parapet rods stay strictly outside ALL GateVista street geometry!
        for (int idx = 0; idx < cityDistrictCount; ++idx) {
            run.enterDistrict(idx);
            const auto& art = run.art();
            float maxBeyondR = 0.f;
            for (const auto& v : art.beyond) {
                maxBeyondR = std::max(maxBeyondR, std::hypot(v.position.x, v.position.z));
            }
            float minRoofPierR = 1e6f;
            for (size_t i = art.outdoorSkyStart; i < art.mesh.size(); ++i) {
                const auto& v = art.mesh[i];
                // Ignore weather overlays & high sky dome zenith/waterline below street.
                if (v.textured >= 9.5f && v.textured <= 12.5f) continue;
                if (v.position.y < -0.5f || v.position.y > 8.0f) continue;
                const float r = std::hypot(v.position.x, v.position.z);
                if (r > 0.1f) minRoofPierR = std::min(minRoofPierR, r);
            }
            require(minRoofPierR > maxBeyondR + 0.4f,
                    tag + " district=" + std::to_string(idx) +
                    ": roofscape near pier (r=" + std::to_string(minRoofPierR) +
                    ") intrudes into GateVista (maxR=" + std::to_string(maxBeyondR) + ")");
        }
    }
}

} // namespace

int main(int argc, char** argv) try {
    const std::filesystem::path root = (argc >= 2) ? std::filesystem::path(argv[1]) : std::filesystem::current_path();

    // Verify unseeded runs randomize cleanly via generateRunSeed().
    const CityLayout randA(0u, {2.4f, 2.4f});
    const CityLayout randB(0u, {2.4f, 2.4f});
    require(randA.seed() != 0u && randB.seed() != 0u && randA.seed() != randB.seed(),
            "Unseeded CityLayout runs must generate distinct non-zero seeds");

    // Verify all 12 MD3 city props + TGA skins.
    verifyMd3Catalog(root);

    // Verify full traversal, reciprocity, zero encounters, and prop clearances
    // across all 3 seeds and all 3 playspace sizes!
    for (uint32_t seed : {42u, 137u, 777u}) {
        for (Playspace area : {Playspace{2.0f, 1.5f}, Playspace{2.4f, 2.4f}, Playspace{4.0f, 4.0f}}) {
            verifyFullCityTraversal(root, seed, area);
        }
    }

    // Verify world-space architecture alignment (no X mirroring) & sky clearance past GateVistas!
    verifyArtAlignmentAndSkyClearance(root);

    // Verify all 3 weather modes & live lightning strike dynamics.
    verifyWeatherModes(root);

    std::cout << "check_city_enviro PASS: 5 gothic street districts, 3 seeds x 3 playspaces, "
              << "12 MD3 city props grounded & clear, 3 weather modes + lightning, 0 encounters.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << "\n";
    return 1;
}
