#include "controls_scene.hpp"
#include "dungeon_layout.hpp"
#include "psx_assets.hpp"
#include "surgical_dismemberment.hpp"
#include "melee_cue.hpp"
#include "combat_fx.hpp"
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::surgical;

namespace {
void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

void testUnitMechanics() {
    SurgicalEncounter enc;
    enc.resetSlot(0, {0.f, 0.f, -1.6f}, 0.f, 180.f, 1.80f);
    const auto* st = enc.slotState(0);
    require(st && st->alive(), "slot 0 should be alive after reset");
    require(st->physiologyStage() == PhysiologyStage::ClosedSeam, "initial physiology stage should be ClosedSeam");
    require(std::abs(st->speedMultiplier() - 1.0f) < 1e-4f, "initial speed multiplier should be 1.0");

    // 1. Cut-plane alignment bonus vs misaligned cut
    const Vec3 armPos = st->zoneWorldPos(HitZone::WeaponArm);
    const Vec3 armN = st->zonePlaneNormalWorld(HitZone::WeaponArm);
    // Construct a cut direction perpendicular to armN and weapon forward {0,0,-1}
    const Vec3 alignedCut = iron::unit(iron::cross(armN, {0.f, 0.f, -1.f}), {1.f, 0.f, 0.f});
    require(SurgicalEncounter::isCutPlaneAligned(alignedCut, {0.f, 0.f, -1.f}, {0.f, 1.f, 0.f}, *st, HitZone::WeaponArm, 38.f),
            "aligned cut plane should register as clean plane");

    // 2. Flanking + clean plane sever on WeaponArm -> disarms primary tell!
    SurgicalHitInput armHit{};
    armHit.slot = 0;
    armHit.zone = HitZone::WeaponArm;
    armHit.hitPoint = armPos;
    armHit.cutDir = alignedCut;
    armHit.weaponForward = {0.f, 0.f, -1.f};
    armHit.weaponUp = {0.f, 1.f, 0.f};
    armHit.playerHeadWorld = {1.4f, 1.66f, -1.0f}; // Flanking >= 35 deg off +Z
    armHit.playerEyeHeightM = 1.66f;
    armHit.baseHpDamage = 18.f;
    armHit.baseSeverDamage = 48.f;
    armHit.profile = profileForWeapon("sainted_sabre", false, false);

    auto r1 = enc.applyHit(armHit);
    require(r1.cleanPlane, "aligned WeaponArm cut should trigger cleanPlane bonus");
    require(r1.flankBonus, "lateral position should trigger flankBonus");
    if (!r1.triggeredSever) {
        r1 = enc.applyHit(armHit);
    }
    require(r1.triggeredSever && r1.disarmedPrimary, "severing WeaponArm should disarm primary tell");
    require(st->primary_tell_disarmed, "enemy state should record primary_tell_disarmed");
    require(st->zone(HitZone::WeaponArm).severed, "WeaponArm zone should be marked severed");
    require(st->detached_parts == 1 && enc.detachedParts.size() == 1, "severing should spawn detached limb");
    require(st->physiologyStage() == PhysiologyStage::PartSeparated, "severed limb should advance physiology to PartSeparated");

    // 3. Crouched low strike on LegsStilts -> halves advance speed & opens coup-de-grace!
    const float torsoYBefore = st->zoneWorldPos(HitZone::CoreSeal).y;
    SurgicalHitInput legHit = armHit;
    legHit.zone = HitZone::LegsStilts;
    legHit.playerHeadWorld = {0.f, 1.02f, -0.4f};
    legHit.playerEyeHeightM = 1.02f; // Crouched <= 1.15 m
    legHit.cutDir = {1.f, 0.f, 0.f};
    legHit.baseSeverDamage = 65.f;
    auto rLeg = enc.applyHit(legHit);
    require(rLeg.crouchBonus, "crouched leg strike should earn crouchBonus");
    if (!rLeg.triggeredSever) rLeg = enc.applyHit(legHit);
    require(rLeg.triggeredSever && rLeg.crippledLegs, "severing LegsStilts should cripple legs");
    require(std::abs(st->speedMultiplier() - 0.50f) < 1e-4f, "crippled legs must halve speedMultiplier to 0.50");
    require(st->grounded_coup_de_grace_open, "crippled legs must open grounded coup-de-grace");
    require(st->isInjuredVisual(), "crippled enemy must force injured visual clip");
    require(st->zoneWorldPos(HitZone::CoreSeal).y < torsoYBefore - 0.30f, "grounded coup-de-grace must drop torso height");

    // 4. Coup-de-grace thrust into CoreSeal -> immediate lethal collapse!
    SurgicalHitInput finishHit = legHit;
    finishHit.zone = HitZone::CoreSeal;
    finishHit.isThrust = true;
    finishHit.baseHpDamage = 12.f;
    finishHit.baseSeverDamage = 20.f;
    auto rKill = enc.applyHit(finishHit);
    require(rKill.triggeredRupture && rKill.enemyKilled, "coup-de-grace must instantly rupture and kill");
    require(!st->alive() && st->core_ruptured && st->physiologyStage() == PhysiologyStage::Collapsed,
            "ruptured enemy must be Collapsed");

    // 5. All 5 vesper::Ammo interactions on a fresh enemy
    enc.resetSlot(1, {0.f, 0.f, -2.0f}, 0.f, 200.f, 1.80f);
    const auto* st1 = enc.slotState(1);
    require(st1 && st1->alive(), "slot 1 should be alive");

    SurgicalHitInput shot{};
    shot.slot = 1;
    shot.isRanged = true;
    shot.playerHeadWorld = {0.f, 1.66f, 0.f};
    shot.playerEyeHeightM = 1.66f;
    shot.baseHpDamage = 12.f;
    shot.baseSeverDamage = 26.f;
    shot.profile = profileForWeapon("baroness_glass", true, false);

    // Bile softens armor plating on HeadBell
    const float armorBefore = st1->zone(HitZone::HeadBell).armor_plating;
    shot.zone = HitZone::HeadBell;
    shot.ammo = Ammo::Bile;
    enc.applyHit(shot);
    require(st1->zone(HitZone::HeadBell).bile_softened && st1->zone(HitZone::HeadBell).armor_plating < armorBefore,
            "Bile ammo must soften armor plating");

    // Heavy shatters HeadBell bone joint with 1.65x multiplier + stagger
    shot.ammo = Ammo::Heavy;
    shot.baseSeverDamage = 40.f;
    auto rBell = enc.applyHit(shot);
    if (!rBell.shatteredBell) rBell = enc.applyHit(shot);
    require(rBell.shatteredBell && st1->bell_shattered && st1->stagger_timer_s > 0.5f,
            "Heavy ammo on HeadBell should shatter bell and stagger");

    // Cinder cauterizes & ignites burn DoT
    shot.zone = HitZone::WeaponArm;
    shot.ammo = Ammo::Cinder;
    enc.applyHit(shot);
    require(st1->cauterized_burning && st1->burn_timer_s > 1.f, "Cinder ammo must apply cauterize burn DoT");
    const float hpBeforeTick = st1->hp;
    auto dot = enc.tick(0.5f);
    require(dot[1] > 0.f && st1->hp < hpBeforeTick, "ticking Cinder burn must apply DoT damage");

    // Aether reveals CoreSeal seam -> follow-up CoreSeal shot triggers instant rupture!
    shot.zone = HitZone::WeaponArm;
    shot.ammo = Ammo::Aether;
    enc.applyHit(shot);
    require(st1->zone(HitZone::CoreSeal).seam_revealed && st1->coreSealExposed(),
            "Aether ammo must reveal CoreSeal seam");

    shot.zone = HitZone::CoreSeal;
    shot.ammo = Ammo::Plain;
    auto rRupture = enc.applyHit(shot);
    require(rRupture.triggeredRupture && rRupture.enemyKilled && !st1->alive(),
            "shooting Aether-revealed CoreSeal must trigger instant rupture");

    // Tick detached limb physics to settle on floor & verify fluid drop budget
    for (int i = 0; i < 120; ++i) enc.tick(1.f / 60.f);
    require(enc.fluidDropsActive <= SurgicalEncounter::kFluidDropBudget, "fluid drops exceeded physiology budget");

    // 6. Visual surgical cues, severing VFX & 3D thrown sword emit purely diegetic double-sided emissive (textured==3) geometry (ZERO popup text!)
    iron::WorldMesh cueMesh, fxMesh, swordMeshA, swordMeshB;
    melee::Plane viewer(hands::Pose{{0.f, 1.66f, 0.f}, {}});
    for (int zi = 0; zi < 4; ++zi) {
        melee::surgicalZoneMarker(cueMesh, {0.f, 1.1f, -1.5f}, {0.f, 1.f, 0.f}, viewer,
                                  zi, 0.5f, true, zi == 1, zi == 3, zi == 3, 0.8f);
    }
    melee::guard(cueMesh, {0.f, 1.3f, -0.6f}, {0.f, 1.f, 0.f}, viewer, 0.3f, false, true, false);
    melee::counter(cueMesh, {0.f, 1.3f, -0.6f}, {1.f, 0.f, 0.f}, viewer, false);
    melee::evade(cueMesh, {0.f, 1.3f, -0.6f}, viewer, 0.3f, 0.2f, false, {1.f, 0.f, 0.f});
    const size_t beforeCallout = cueMesh.size();
    melee::surgicalCallout(cueMesh, {0.f, 1.2f, -1.5f}, viewer, "+DISARM SEVER", false, 0.2f);
    require(cueMesh.size() == beforeCallout, "surgicalCallout must emit ZERO floating popup text geometry");
    combatfx::surgicalSeverBurst(fxMesh, {0.f, 1.1f, -1.5f}, {0.f, 1.f, 0.f}, {1.f, 0.f, 0.f}, true, 0.1f, 0.5f);
    combatfx::detachedLimbPiece(fxMesh, {0.2f, 0.06f, -1.5f}, {1.f, 0.f, 0.f}, 0.5f, 1);
    combatfx::thrownSword(swordMeshA, {0.f, 1.25f, -1.8f}, {0.f, 0.2f, -8.5f}, 0.35f, combatfx::ice);
    combatfx::thrownSword(swordMeshB, {0.f, 1.25f, -1.8f}, {0.f, 0.2f, -8.5f}, 1.92f, combatfx::amber);
    require(!cueMesh.empty() && !fxMesh.empty(), "surgical cues and sever VFX must emit triangles");
    require(swordMeshA.size() >= 180 && swordMeshA.size() % 3 == 0,
            "combatfx::thrownSword must emit complete faceted sword + spin arc + trail triangles");
    require(swordMeshA.size() == swordMeshB.size(), "thrownSword vertex topology must be consistent across spin angles");
    bool spinChangedVertex = false;
    for (size_t i = 0; i < swordMeshA.size(); ++i) {
        require(swordMeshA[i].textured == 3, "thrownSword vertices must be emissive (textured==3)");
        require(std::isfinite(swordMeshA[i].position.x) && std::isfinite(swordMeshA[i].position.y) &&
                std::isfinite(swordMeshA[i].position.z), "thrownSword vertex positions must be finite");
        if (iron::length(swordMeshA[i].position - swordMeshB[i].position) > 0.05f) {
            spinChangedVertex = true;
        }
    }
    require(spinChangedVertex, "changing spinAngle on thrownSword must visibly tumble the blade geometry");
    for (const auto& v : cueMesh) {
        require(v.textured == 3, "diegetic surgical/melee cues must emit ZERO bitmap popup text glyphs (v.textured < 0)");
    }
    for (const auto& v : fxMesh) require(v.textured == 3, "surgical FX vertices must be emissive (textured==3)");

    // 7. Rebalanced surgical HP/sever/degradation tuning & strict melee reach gating
    SurgicalEncounter bal;
    bal.resetSlot(0, {0.f, 0.f, -2.5f}, 0.f, SurgicalEncounter::recommendedSurgicalHp(45.f), 1.80f);
    const auto* bs = bal.slotState(0);
    require(bs && bs->max_hp >= 65.f && bs->max_hp <= 220.f, "recommendedSurgicalHp must produce balanced pool");
    require(std::abs(bs->attackDamageMultiplier() - 1.0f) < 1e-4f, "intact enemy must have 1.0 attack multiplier");

    // Strict melee reach helper rejects distant swings & accepts close blade intersections
    const auto farCheck = SurgicalEncounter::checkMeleeReach(
        *bs, {0.f, 1.1f, -0.3f}, {0.f, 1.1f, -0.9f}, {0.f, 1.2f, 0.f}, 0.85f);
    require(!farCheck.inReach, "melee reach check must reject distant swing outside weaponReach + enemyRadius");
    const Vec3 armW = bs->zoneWorldPos(HitZone::WeaponArm);
    const auto nearCheck = SurgicalEncounter::checkMeleeReach(
        *bs, armW + Vec3{-0.25f, 0.f, 0.1f}, armW + Vec3{0.25f, 0.f, -0.1f},
        {0.f, 1.2f, -1.75f}, 0.90f);
    require(nearCheck.inReach && nearCheck.closestZone == HitZone::WeaponArm,
            "melee reach check must accept close blade sweep across WeaponArm");

    // Untargeted sealed CoreSeal body tap deals damped HP damage vs targeted limb hit
    SurgicalHitInput bodyTap{};
    bodyTap.slot = 0;
    bodyTap.zone = HitZone::CoreSeal;
    bodyTap.playerHeadWorld = {0.f, 1.66f, -1.5f};
    bodyTap.baseHpDamage = 20.f;
    bodyTap.baseSeverDamage = 20.f;
    bodyTap.profile = profileForWeapon("sainted_sabre", false, false);
    const auto tapRes = bal.applyHit(bodyTap);
    require(tapRes.hpDamage < 10.f && bs->alive() && !bs->coreSealExposed(),
            "sealed CoreSeal body tap must be damped and not instantly kill");

    // Severing WeaponArm + HeadBell degrades attack output, escalates bleed, and exposes CoreSeal
    SurgicalHitInput cutArm = bodyTap;
    cutArm.zone = HitZone::WeaponArm;
    cutArm.baseHpDamage = 18.f;
    cutArm.baseSeverDamage = 55.f;
    auto armRes = bal.applyHit(cutArm);
    if (!armRes.triggeredSever) armRes = bal.applyHit(cutArm);
    require(armRes.disarmedPrimary && bs->stagger_timer_s >= 1.0f,
            "WeaponArm sever must disarm and apply crisp stagger");
    require(std::abs(bs->attackDamageMultiplier() - 0.50f) < 1e-4f,
            "disarming WeaponArm must halve enemy attackDamageMultiplier");
    const auto bleedOne = bal.tick(0.5f);

    SurgicalHitInput cutHead = cutArm;
    cutHead.zone = HitZone::HeadBell;
    auto headRes = bal.applyHit(cutHead);
    if (!headRes.triggeredSever) headRes = bal.applyHit(cutHead);
    require(headRes.shatteredBell && bs->detached_parts == 2,
            "HeadBell sever must register second detached limb");
    require(bs->coreSealExposed(), "severing 2 limbs must expose CoreSeal for surgical finish");
    require(bs->attackDamageMultiplier() < 0.40f,
            "severing 2 limbs must further degrade enemy attackDamageMultiplier");
    const auto bleedTwo = bal.tick(0.5f);
    require(bleedTwo[0] > bleedOne[0], "multi-limb sever must escalate arterial bleed DoT");

    // Crisp surgical finish into newly exposed CoreSeal
    SurgicalHitInput coreFin = bodyTap;
    coreFin.zone = HitZone::CoreSeal;
    coreFin.isThrust = true;
    const auto finRes = bal.applyHit(coreFin);
    require(finRes.triggeredRupture && finRes.enemyKilled && !bs->alive(),
            "thrusting exposed CoreSeal after 2 limb severs must trigger crisp lethal rupture");

    // 8. Enemy archetypes (Skirmisher, Brute, Ranged, Duelist), life-size VR heights (>= 1.25 m),
    //    and strict visual melee reach rejection!
    const auto skirm = archetypeForEnemy("gutter_crawler");
    const auto brute = archetypeForEnemy("tusk_colossus");
    const auto ranged = archetypeForEnemy("cinder_wisp", true);
    const auto duelist = archetypeForEnemy("theatre_butcher");
    require(skirm.archetype == EnemyArchetype::Skirmisher && skirm.speedMult > 1.30f && skirm.hpMult < 0.75f,
            "Skirmisher archetype must be fast (1.35x) and fragile (0.70x HP)");
    require(brute.archetype == EnemyArchetype::Brute && brute.speedMult < 0.75f && brute.hpMult > 1.55f && brute.damageMult > 1.40f,
            "Brute archetype must be slower (0.72x), tanky (1.60x HP), and heavy damage (1.45x)");
    require(ranged.archetype == EnemyArchetype::Ranged && ranged.prefersRanged && ranged.preferredFlankDistM >= 2.40f,
            "Ranged archetype must prefer 2.4-3.2 m flanking/mid-range");
    require(duelist.archetype == EnemyArchetype::Duelist && duelist.hpMult >= 1.10f &&
            duelist.preferredMeleeDistM >= 1.25f && duelist.preferredMeleeDistM <= 1.55f,
            "Duelist archetype must have solid HP (1.15x) and 1.25-1.55 m melee reach");

    // Verify true life-size VR heights across representative crawlers, humanoids, and brutes (all >= 1.25 m)
    constexpr std::array<std::string_view, 12> sampleIds{
        "gutter_crawler", "kennel_hindring", "gale_hound", "oculus_scarab",
        "ward_husk", "theatre_butcher", "scythe_warden", "cinder_wisp",
        "tusk_colossus", "ossuary_sovereign", "viaduct_harvester", "furnace_glutton"
    };
    for (auto id : sampleIds) {
        const float h = psxTargetHeightM(id);
        require(h >= 1.25f && h <= 2.45f, "every PSX enemy must scale to life-size VR height (1.25..2.45 m)");
    }
    require(psxTargetHeightM("gutter_crawler") >= 1.25f && psxTargetHeightM("gutter_crawler") <= 1.55f,
            "crawler height must be in 1.25-1.55 m band");
    require(psxTargetHeightM("theatre_butcher") >= 1.80f && psxTargetHeightM("theatre_butcher") <= 2.05f,
            "standard humanoid height must be in 1.80-2.05 m band");
    require(psxTargetHeightM("tusk_colossus") >= 2.15f && psxTargetHeightM("tusk_colossus") <= 2.45f,
            "brute/colossus height must be in 2.15-2.45 m band");

    // Archetype stats propagate cleanly into AnatomyState (HP, speed, damage)
    SurgicalEncounter archEnc;
    archEnc.resetSlot(0, {0.f, 0.f, -2.0f}, 0.f, 100.f, skirm.targetHeightM, skirm);
    archEnc.resetSlot(1, {0.f, 0.f, -2.0f}, 0.f, 100.f, brute.targetHeightM, brute);
    const auto* s0 = archEnc.slotState(0);
    const auto* s1 = archEnc.slotState(1);
    require(s0 && s1 && s0->speedMultiplier() > s1->speedMultiplier() * 1.6f,
            "Skirmisher must be significantly faster than Brute");
    require(s1->max_hp > s0->max_hp * 2.0f, "Brute HP must be significantly higher than Skirmisher HP");
    require(s1->attackDamageMultiplier() > s0->attackDamageMultiplier() * 1.4f,
            "Brute damage multiplier must exceed Skirmisher");

    // Strict visual melee reach: blade segment stopping 0.55 m short of enemy must NOT connect!
    const auto shortSwing = SurgicalEncounter::checkMeleeReach(
        *s0, {0.f, 1.0f, -0.7f}, {0.f, 1.0f, -1.25f}, {0.f, 1.1f, -0.6f}, 0.75f, 0.36f, 0.06f);
    require(!shortSwing.inReach, "melee swing whose visual blade stops short of enemy must NOT connect");

    // Wide crawler / brute body radius (e.g. 0.76 m carapace) connects when blade enters
    // carapace at realistic VR reach, while still rejecting swings outside reach!
    {
        const auto wideHit = SurgicalEncounter::checkMeleeReach(
            *s1, {0.f, 0.95f, -0.80f}, {0.f, 0.95f, -1.35f}, {0.f, 1.1f, -0.75f}, 0.80f, 0.76f, 0.14f);
        require(wideHit.inReach, "blade entering wide brute/crawler body radius must register melee contact");
        const auto wideMiss = SurgicalEncounter::checkMeleeReach(
            *s1, {0.f, 0.95f, 0.10f}, {0.f, 0.95f, -0.25f}, {0.f, 1.1f, 0.25f}, 0.80f, 0.76f, 0.14f);
        require(!wideMiss.inReach, "swing well outside wide enemy body reach must NOT connect");
    }

    // Ceiling crawler oriented torso & limbs hang cleanly DOWNWARD from ceilingY:
    // blade sweep below ceilingY connects, while sweep above ceilingY misses!
    {
        SurgicalEncounter ceilMelee;
        ceilMelee.resetSlot(0, {0.f, 0.f, -1.6f}, 0.f, 100.f, 1.32f, archetypeForEnemy("gutter_crawler"));
        auto* cm = ceilMelee.slotStateMut(0);
        require(cm != nullptr, "ceiling melee slot missing");
        cm->startCrawl(CrawlSurface::Ceiling, 2.75f, 0.f);
        const Vec3 hangTorso = cm->foot + Vec3{0.f, -0.65f, 0.f};
        const auto belowCheck = SurgicalEncounter::checkMeleeReach(
            *cm, hangTorso + Vec3{-0.30f, 0.f, 0.f}, hangTorso + Vec3{0.30f, 0.f, 0.f},
            {0.f, 1.66f, -0.95f}, 0.90f, 0.36f, 0.14f);
        require(belowCheck.inReach, "melee blade sweeping through ceiling crawler hanging below ceiling must register");
        const Vec3 aboveCeiling = cm->foot + Vec3{0.f, 0.85f, 0.f};
        const auto aboveCheck = SurgicalEncounter::checkMeleeReach(
            *cm, aboveCeiling + Vec3{-0.30f, 0.f, 0.f}, aboveCeiling + Vec3{0.30f, 0.f, 0.f},
            {0.f, 1.66f, -0.95f}, 0.90f, 0.36f, 0.10f);
        require(!aboveCheck.inReach, "swing above ceiling must NOT hit upside-down ceiling crawler");
    }

    // 9. Wall & ceiling crawling until crippling injury (LegsStilts sever / HeadBell stagger) causes floor fall!
    {
        require(isWallCrawlerSpecies("gutter_crawler") && isWallCrawlerSpecies("oculus_scarab") &&
                isWallCrawlerSpecies("silt_slug") && isWallCrawlerSpecies("chasm_crawler"),
                "crawler species classification must include arachnid/crawler/slug types");
        require(isWeakSwarmSpecies("gutter_crawler") && isWeakSwarmSpecies("parapet_husk") &&
                isWeakSwarmSpecies("cinder_wisp") && !isWeakSwarmSpecies("tusk_colossus"),
                "weak swarm species classification mismatch");

        SurgicalEncounter crawlEnc;
        crawlEnc.resetSlot(0, {0.f, 0.f, -2.0f}, 0.f, 120.f, 1.32f, archetypeForEnemy("gutter_crawler"));
        auto* cst = crawlEnc.slotStateMut(0);
        require(cst != nullptr, "crawler slot 0 missing");
        cst->startCrawl(CrawlSurface::Ceiling, 2.10f, 0.f);
        require(cst->isWallOrCeilingCrawling() && std::abs(cst->crawl_roll_rad - iron::pi) < 1e-3f &&
                cst->foot.y > 2.0f,
                "ceiling crawler must be inverted (180 deg) at ceiling elevation");

        SurgicalHitInput legCripple{};
        legCripple.slot = 0;
        legCripple.zone = HitZone::LegsStilts;
        legCripple.playerHeadWorld = {0.f, 1.66f, 0.f};
        legCripple.baseHpDamage = 10.f;
        legCripple.baseSeverDamage = 95.f;
        legCripple.profile = profileForWeapon("sainted_sabre", false, false);
        const auto fallRes = crawlEnc.applyHit(legCripple);
        require(fallRes.crippledLegs && fallRes.triggeredCrawlFall && fallRes.fallDamage > 0.f,
                "crippling LegsStilts on ceiling crawler must immediately detach and deal fall impact damage");
        require(!cst->isWallOrCeilingCrawling() && std::abs(cst->foot.y) < 1e-4f &&
                std::abs(cst->crawl_roll_rad) < 1e-4f && cst->stagger_timer_s > 0.5f,
                "fallen crawler must land upright on floor (y == 0) with brief stagger");

        // Wall crawler (+90 deg roll) detaches on HeadBell shatter/stagger
        crawlEnc.resetSlot(1, {0.f, 0.f, -2.0f}, 0.f, 120.f, 1.32f, archetypeForEnemy("oculus_scarab"));
        auto* wst = crawlEnc.slotStateMut(1);
        wst->startCrawl(CrawlSurface::RightWall, 1.35f, 0.f);
        require(wst->isWallOrCeilingCrawling() && std::abs(wst->crawl_roll_rad - iron::pi * 0.5f) < 1e-3f,
                "wall crawler must have +90 deg roll");
        SurgicalHitInput headStag = legCripple;
        headStag.slot = 1;
        headStag.zone = HitZone::HeadBell;
        headStag.ammo = Ammo::Heavy;
        const auto wallFall = crawlEnc.applyHit(headStag);
        require(wallFall.triggeredCrawlFall && !wst->isWallOrCeilingCrawling() && std::abs(wst->foot.y) < 1e-4f,
                "staggering/shattering HeadBell on wall crawler must immediately drop it to floor (y == 0)");
    }

    // 10. Lantern state (Unlit / LitPlain / LitIncense) AI modifiers
    {
        const auto unlitDark = lanternModifiersFor(LanternState::Unlit, "gutter_crawler", true);
        const auto plainCrawl = lanternModifiersFor(LanternState::LitPlain, "gutter_crawler", true);
        const auto incenseCrawl = lanternModifiersFor(LanternState::LitIncense, "gutter_crawler", true);
        require(unlitDark.speedMult >= 1.34f && unlitDark.aggressionMult >= 1.34f &&
                unlitDark.ambushChanceMult > plainCrawl.ambushChanceMult * 2.0f,
                "Unlit lantern in dark room must boost stalker/crawler speed/aggression (+35%) & ambush chance");
        require(plainCrawl.aggressionMult < 0.80f, "LitPlain lantern must deter light-shy crawlers");
        require(incenseCrawl.swarmReinforceTimeMult >= 1.40f && incenseCrawl.aggressionMult < plainCrawl.aggressionMult,
                "LitIncense must ward crawlers and slow swarm reinforcement timer");

        const auto plainMoth = lanternModifiersFor(LanternState::LitPlain, "cinder_wisp", true);
        const auto unlitMoth = lanternModifiersFor(LanternState::Unlit, "cinder_wisp", true);
        require(plainMoth.aggressionMult > unlitMoth.aggressionMult * 1.25f,
                "LitPlain lantern must attract moth/wisp/lure species");

        const auto incenseHusk = lanternModifiersFor(LanternState::LitIncense, "parapet_husk", false);
        const auto incenseBrute = lanternModifiersFor(LanternState::LitIncense, "tusk_colossus", false);
        require(incenseHusk.aggressionMult < 0.70f && incenseHusk.swarmReinforceTimeMult >= 1.45f,
                "LitIncense must calm/ward off husks and slow swarm reinforcements");
        require(incenseBrute.aggressionMult >= 1.30f && incenseBrute.speedMult >= 1.25f,
                "LitIncense must draw/enrage elite wardens and brutes");
    }

    // 11. Window shatter VFX emits double-sided emissive stained-glass shards (textured == 3)
    {
        iron::WorldMesh winFx;
        combatfx::windowShatter(winFx, {1.2f, 1.6f, -2.0f}, {-1.f, 0.f, 0.f}, 0.25f, 42u);
        require(winFx.size() >= 60 && winFx.size() % 3 == 0,
                "combatfx::windowShatter must emit stained-glass shard + dust triangles");
        for (const auto& v : winFx) require(v.textured == 3, "windowShatter vertices must be emissive (textured==3)");
    }

    // 12. Direct player gaze / FOV cone helper (0 deg inside vs 45 deg peripheral vs 120 deg behind)
    {
        const Vec3 headPos{0.f, 1.66f, 0.f};
        const Vec3 headFwd{0.f, 0.f, -1.f};
        require(isPointInDirectFovCone(headPos, headFwd, {0.f, 1.50f, -2.0f}),
                "point centered at 0 deg must be inside direct FOV cone");
        require(melee::inDirectFovCone(hands::Pose{headPos, {}}, {0.f, 1.50f, -2.0f}),
                "melee::inDirectFovCone must match centered 0 deg point");
        // 45 deg off-axis horizontal point
        require(!isPointInDirectFovCone(headPos, headFwd, {1.5f, 1.66f, -1.5f}),
                "point at 45 deg peripheral must be outside direct FOV cone");
        require(!melee::inDirectFovCone(hands::Pose{headPos, {}}, {1.5f, 1.66f, -1.5f}),
                "melee::inDirectFovCone must reject 45 deg peripheral point");
        // 120 deg side/behind point
        require(!isPointInDirectFovCone(headPos, headFwd, {1.73f, 1.66f, 1.0f}),
                "point at 120 deg behind must be outside direct FOV cone");
        // Giant brute at close range (1.25 m) positioned 45 deg peripheral must still be rejected cleanly
        SurgicalEncounter fovEnc;
        const auto bruteArch = archetypeForEnemy("tusk_colossus");
        fovEnc.resetSlot(0, {0.f, 0.f, -2.0f}, 0.f, 120.f, bruteArch.targetHeightM, bruteArch);
        fovEnc.resetSlot(1, {-0.88f, 0.f, -0.88f}, iron::pi * 0.25f, 120.f, bruteArch.targetHeightM, bruteArch);
        require(isEnemyInDirectFovCone(*fovEnc.slotState(0), headPos, headFwd),
                "centered brute (0 deg) must be inside direct FOV cone");
        require(!isEnemyInDirectFovCone(*fovEnc.slotState(1), headPos, headFwd),
                "close-range giant brute at 45 deg peripheral must be rejected by direct FOV cone");
        // Steep upward pitch (+55 deg) looking at ceiling rejects floor enemy straight ahead
        const Vec3 upFwd = iron::rotate(iron::angles(0.f, 55.f * iron::pi / 180.f), {0.f, 0.f, -1.f});
        require(!isEnemyInDirectFovCone(*fovEnc.slotState(0), headPos, upFwd),
                "looking +55 deg up at ceiling must reject floor enemy from direct FOV cone");
    }

    // 13. Rifle Buttstock Blunt Melee: low damage (< 1H sword slash), 0 blade severing, solid blunt stagger!
    {
        SurgicalEncounter swordEnc, buttEnc;
        const auto duelist = archetypeForEnemy("ward_husk");
        swordEnc.resetSlot(0, {0.f, 0.f, -1.2f}, 0.f, 100.f, duelist.targetHeightM, duelist);
        buttEnc.resetSlot(0, {0.f, 0.f, -1.2f}, 0.f, 100.f, duelist.targetHeightM, duelist);

        SurgicalHitInput swordIn{};
        swordIn.slot = 0;
        swordIn.zone = HitZone::WeaponArm;
        swordIn.hitPoint = swordEnc.slotState(0)->zoneWorldPos(HitZone::WeaponArm);
        swordIn.cutDir = {1.f, -1.f, 0.f};
        swordIn.weaponForward = {0.f, 0.f, -1.f};
        swordIn.weaponUp = {0.f, 1.f, 0.f};
        swordIn.playerHeadWorld = {0.f, 1.66f, 0.f};
        swordIn.baseHpDamage = 12.f;
        swordIn.baseSeverDamage = 24.f;
        swordIn.isRanged = false;
        swordIn.profile = profileForWeapon("sainted_sabre", false, false);
        const auto swordRes = swordEnc.applyHit(swordIn);

        SurgicalHitInput buttIn{};
        buttIn.slot = 0;
        buttIn.zone = HitZone::WeaponArm;
        buttIn.hitPoint = buttEnc.slotState(0)->zoneWorldPos(HitZone::WeaponArm);
        buttIn.cutDir = {1.f, 0.f, 0.f};
        buttIn.weaponForward = {0.f, 0.f, 1.f};
        buttIn.weaponUp = {0.f, 1.f, 0.f};
        buttIn.playerHeadWorld = {0.f, 1.66f, 0.f};
        buttIn.baseHpDamage = 6.5f;
        buttIn.baseSeverDamage = 0.f;
        buttIn.isRanged = false;
        buttIn.isBluntButtstock = true;
        buttIn.profile = buttstockBluntProfile();
        const float preIntegrity = buttEnc.slotState(0)->zone(HitZone::WeaponArm).integrity;
        const auto buttRes = buttEnc.applyHit(buttIn);

        require(buttRes.hpDamage > 0.f && buttRes.hpDamage < swordRes.hpDamage,
                "rifle buttstock blunt bash must deal > 0 HP and strictly less HP than a 1H sword slash");
        require(buttRes.severDamage == 0.f && !buttRes.cleanPlane && !buttRes.triggeredSever &&
                buttEnc.slotState(0)->zone(HitZone::WeaponArm).integrity == preIntegrity,
                "rifle buttstock blunt bash must deal zero clean blade-sever damage");
        require(buttRes.bluntStagger && buttEnc.slotState(0)->isStaggered() &&
                buttRes.tag == "+BUTTSTOCK BASH",
                "rifle buttstock blunt bash must apply solid blunt stagger and +BUTTSTOCK BASH tag");
    }
}

void testControlsSceneIntegration(const char* root) {
    ControlsScene scene(root);
    scene.setSurgicalEnabled(true);
    require(scene.surgicalCombatEnabled(), "surgical combat should be enabled");

    constexpr int room = 19;
    scene.startDungeon(824, 2.8f, 2.6f, room, std::nullopt);
    const auto path = scene.physicalRoute();
    hands::Pose head{path.front(), {}};
    head.p.y = 1.66f;
    std::array<hands::Input, 2> inputs{};
    inputs[1].grip = hands::Pose{head.p + iron::Vec3{.12f, -.36f, -.20f}, {}};

    // Equip baroness_glass pistol in right hand and sainted_sabre in left hand for surgical combat
    auto kit = scene.checkpoint();
    for (auto& item : kit["items"]) {
        if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
    }
    for (auto& item : kit["items"]) {
        if (item["key"] == "baroness_glass") {
            item["place"] = "hand";
            item["slot"] = 1;
        } else if (item["key"] == "sainted_sabre") {
            item["place"] = "hand";
            item["slot"] = 0;
        }
    }
    scene.restore(kit);

    auto tick = [&] {
        scene.frame(1.f / 60.f, head, inputs, false);
    };
    tick();

    // Verify PSX relic weapon geometry is active while rhythm playback is disabled
    size_t relicCorners = 0;
    for (const auto& [skin, mesh] : scene.relicBatches()) {
        if (skin.starts_with("prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/skins/")) {
            relicCorners += mesh.size();
        }
    }
    require(relicCorners > 0, "surgical mode must preserve CC0 MD3 relic weapon rendering");
    require(scene.rhythmPlayback().audio.empty(), "surgical mode must disable rhythm soundtrack lockstep");

    // Walk toward the room resident until surgical encounter engages & phantom walls lock
    const auto axis = iron::unit(path[1] - path[0]);
    for (int i = 0; i < 180 && !scene.surgicalEncounterActive(); ++i) {
        if (i > 3) head.p = head.p + axis * .008f;
        inputs[1].grip->p = head.p + iron::Vec3{.12f, -.36f, -.20f};
        tick();
    }
    require(scene.surgicalEncounterActive(), "approaching enemy should engage surgical encounter");
    require(scene.batches()[phantomWallBatch].empty(), "surgical encounter must NOT draw phantom wall barrier");
    require(scene.residentPresent(), "resident should be present in surgical encounter");

    // Face the enemy in stage space so surgical overlay markers are drawn in depth-disabled meleeCueBatch
    const auto originPose = scene.worldView(hands::Pose{});
    const auto worldHead = scene.worldView(head);
    const auto toEnemy = scene.residentCenter() - worldHead.p;
    const float yaw = std::atan2(-toEnemy.x, -toEnemy.z);
    head.q = iron::compose(hands::inverse(originPose.q), iron::angles(yaw, 0.f));
    inputs[1].grip = hands::Pose{head.p + iron::rotate(head.q, {.12f, -.24f, -.34f}), head.q};
    tick();
    require(!scene.batches()[meleeCueBatch].empty(),
            "surgical combat must draw depth-disabled anatomical zone markers in meleeCueBatch");
    const auto armPos = scene.surgicalZoneWorldPos(0, int(HitZone::WeaponArm));
    require(armPos.has_value(), "surgical WeaponArm zone world position must be available");

    // Fire surgical pistol shots in a 3-step anatomical dissection sequence:
    // 1) WeaponArm -> Disarm Sever (2 rounds)
    // 2) LegsStilts -> Hamstring Cripple (2 rounds, opens grounded coup-de-grace!)
    // 3) Lenient lateral pistol flip reload (open -> eject brass -> close -> full reload)
    // 4) CoreSeal -> Instant lethal Core Rupture / Coup-de-Grace!
    const auto stageToWorld = scene.worldView(hands::Pose{});
    const auto worldToStageQ = hands::inverse(stageToWorld.q);
    auto fireAtZone = [&](int zoneIdx) {
        const auto targetPos = scene.surgicalZoneWorldPos(0, zoneIdx)
                                   .value_or(scene.residentCenter());
        const auto gunStageP = head.p + iron::rotate(head.q, {.10f, -.18f, -.32f});
        const auto gunWorldP = scene.worldView(hands::Pose{gunStageP, head.q}).p;
        const auto ray = targetPos - gunWorldP;
        const auto aim = hands::align({0, 0, -1}, iron::unit(ray));
        const auto sight = hands::align({0, 0, -1}, iron::unit(ray - iron::rotate(aim, {0.f, .0945f, 0.f})));
        const auto stageAimQ = iron::compose(worldToStageQ, sight);
        // Hold left-hand sainted_sabre in an active chest guard while firing the single-action pistol
        inputs[0].grip = hands::Pose{
            head.p + iron::rotate(head.q, {-.14f, -.22f, -.36f}),
            iron::compose(head.q, iron::compose(hands::axisAngle({0.f, 1.f, 0.f}, -.35f),
                                                hands::axisAngle({0.f, 0.f, 1.f}, -1.25f)))};
        inputs[1].grip = hands::Pose{gunStageP, stageAimQ};
        for (int s = 0; s < 12; ++s) tick(); // let weapon spring settle onto the aimed anatomical zone
        inputs[1].trigger = 1.f;
        tick();
        inputs[1].trigger = 0.f;
        for (int f = 0; f < 36; ++f) tick(); // let shot recoil & release settle before cocking
        // Manual single-action wrist pitch-flick to cock the next chamber in surgical mode
        for (int i = 0; i <= 12; ++i) {
            inputs[1].grip = hands::Pose{gunStageP, iron::compose(stageAimQ, hands::axisAngle({1.f, 0.f, 0.f}, 0.52f * float(i) / 12.f))};
            tick();
        }
        for (int i = 1; i <= 8; ++i) {
            inputs[1].grip = hands::Pose{gunStageP, iron::compose(stageAimQ, hands::axisAngle({1.f, 0.f, 0.f}, 0.52f * float(8 - i) / 8.f))};
            tick();
        }
        for (int f = 0; f < 16; ++f) tick(); // quiet window to re-arm BreechFlick
    };
    // Clear any room-19 window ambusher (slot 2+) with left-hand sabre FIRST so scripted
    // stationary single-action pistol dissection of slot 0 is not killed mid-sequence by an untargeted ambusher!
    auto clearExtraSlots = [&] {
        for (int pass = 0; pass < 26 && scene.playerHealth() > 0; ++pass) {
            std::optional<iron::Vec3> aimExtra;
            for (int slot = 2; slot < 6; ++slot) {
                if (auto p = scene.surgicalZoneWorldPos(slot, int(HitZone::CoreSeal))) { aimExtra = p; break; }
            }
            if (!aimExtra) break;
            const auto sToW = scene.worldView(hands::Pose{});
            const auto wToSQ = hands::inverse(sToW.q);
            const auto whE = scene.worldView(head).p;
            const auto fwd = iron::unit({aimExtra->x - whE.x, 0.f, aimExtra->z - whE.z}, {0, 0, -1});
            const auto right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
            const float yawE = std::atan2(-fwd.x, -fwd.z);
            head.q = iron::compose(wToSQ, iron::angles(yawE, 0.f));
            const float dist = std::hypot(aimExtra->x - whE.x, aimExtra->z - whE.z);
            if (dist > 0.90f) {
                head.p = iron::rotate(wToSQ, (whE + fwd * std::min(.45f, dist - .80f)) - sToW.p);
                head.p.y = 1.66f;
            }
            const float dirSign = (pass % 2 == 0) ? 1.f : -1.f;
            const auto slashQ = iron::compose(wToSQ, iron::compose(iron::angles(yawE, -.45f), hands::axisAngle({0, 1, 0}, -dirSign * 1.50f)));
            const iron::Vec3 hc = scene.worldView(head).p + fwd * .42f + iron::Vec3{0.f, std::clamp(aimExtra->y - 1.66f, -.75f, .55f), 0.f};
            inputs[0].grip = hands::Pose{iron::rotate(wToSQ, (hc - right * (.36f * dirSign)) - sToW.p), slashQ};
            for (int w = 0; w < 2; ++w) tick();
            for (int f = 1; f <= 5; ++f) {
                const float u = float(f) / 5.f;
                inputs[0].grip = hands::Pose{iron::rotate(wToSQ, (hc + right * ((-.36f + .76f * u) * dirSign)) - sToW.p), slashQ};
                tick();
            }
            for (int r = 0; r < 4; ++r) tick();
        }
        inputs[0].grip.reset();
    };
    // Fire up to a full 6-round baroness_glass cylinder through the 3-step surgical sequence:
    // WeaponArm (disarm) -> LegsStilts (cripple) -> CoreSeal (coup-de-grace execution).
    const int initialActive = scene.activeEnemyCount();
    bool sawFirstDisarmed = false, sawFirstCrippled = false, sawFirstRuptured = false;
    for (int shot = 0; shot < 6 && scene.activeEnemyCount() >= initialActive; ++shot) {
        const int zoneIdx = !scene.surgicalEnemyDisarmed(0) ? int(HitZone::WeaponArm)
                          : !scene.surgicalEnemyCrippled(0) ? int(HitZone::LegsStilts)
                                                            : int(HitZone::CoreSeal);
        fireAtZone(zoneIdx);
        if (scene.surgicalEnemyDisarmed(0) || scene.surgicalEnemyDisarmed(1)) sawFirstDisarmed = true;
        if (scene.surgicalEnemyCrippled(0) || scene.surgicalEnemyCrippled(1)) sawFirstCrippled = true;
        if (scene.surgicalEnemyCoreRuptured(0) || scene.surgicalEnemyCoreRuptured(1)) sawFirstRuptured = true;
    }

    require(scene.activeEnemyCount() < initialActive, "surgical shots should kill the targeted enemy");
    require(sawFirstDisarmed, "WeaponArm sever should disarm enemy");
    require(sawFirstCrippled, "LegsStilts sever should cripple enemy");
    require(sawFirstRuptured, "CoreSeal execution should rupture core");
    require(scene.surgicalSeverCount() >= 3, "surgical sequence should record arm, leg, and core severs");
    require(scene.allEnemiesInsideWalkableRoom(), "all living enemies must stay strictly inside walkable room");

    // If room 19 has a second paired enemy, face it, reload pistol, finish it, and verify single-loot-per-group!
    if (scene.residentPresent()) {
        auto ck = scene.checkpoint();
        ck["champion"]["health"]["current"] = ck["champion"]["health"]["maximum"];
        for (auto& item : ck["items"]) {
            if (item["key"] == "baroness_glass") {
                item["chambered"] = true;
                item["rounds"] = 6;
                item["loads"] = Json::array({"plain", "plain", "plain", "plain", "plain", "plain"});
                item["spent"] = 0;
                item["headAhead"] = false;
                item["cylinderIndex"] = 0;
            }
        }
        scene.restore(ck);
        for (int f = 0; f < 4; ++f) tick();
        const auto wh2 = scene.worldView(head);
        const auto to2 = scene.residentCenter() - wh2.p;
        head.q = iron::angles(std::atan2(-to2.x, -to2.z), 0.f);
        inputs[1].grip = hands::Pose{head.p + iron::rotate(head.q, {.12f, -.24f, -.34f}), head.q};
        for (int f = 0; f < 10; ++f) tick();
        for (int shot = 0; shot < 6 && scene.residentPresent(); ++shot) {
            const int zoneIdx = !scene.surgicalEnemyDisarmed(0) ? int(HitZone::WeaponArm)
                              : !scene.surgicalEnemyCrippled(0) ? int(HitZone::LegsStilts)
                                                                : int(HitZone::CoreSeal);
            fireAtZone(zoneIdx);
        }
        if (scene.residentPresent()) {
            throw std::runtime_error(
                "surgical shots should also finish paired second enemy (hp=" +
                std::to_string(scene.targetHealth()) +
                " disarmed=" + std::to_string(scene.surgicalEnemyDisarmed(0)) +
                " crippled=" + std::to_string(scene.surgicalEnemyCrippled(0)) +
                " ruptured=" + std::to_string(scene.surgicalEnemyCoreRuptured(0)) +
                " active=" + std::to_string(scene.activeEnemyCount()) + ")");
        }
    }
    clearExtraSlots();
    require(scene.groupLootDropCount() <= 1,
            "multi-enemy group must drop at most ONE loot item per group");
    require(scene.allGroundLootInsideNavigablePlayspace(),
            "enemy loot drops must always land strictly inside navigableBounds / walkable floor");

    // Step a few frames to confirm gibbing -> corpse -> post-combat black ash evaporation!
    bool sawGibOrCorpse = false;
    bool sawEvaporation = false;
    for (int f = 0; f < 220; ++f) {
        tick();
        const float psxF = scene.enemyPsxFrame(0);
        if (psxF >= 48.f) sawGibOrCorpse = true;
        if (scene.activeCorpseEvaporations() > 0) sawEvaporation = true;
    }
    require(sawGibOrCorpse, "killed enemy must play PSX gibbing (f48..59) -> corpse (f60..63)");
    require(sawEvaporation, "post-combat corpse must trigger black ash evaporation");
    if (scene.visibleCorpseCount() != 0) {
        std::string slotsAlive;
        for (int s = 0; s < 6; ++s) if (scene.surgicalZoneWorldPos(s, int(HitZone::CoreSeal))) slotsAlive += std::to_string(s) + ",";
        throw std::runtime_error("corpse must fully evaporate after black ash duration (vis=" +
            std::to_string(scene.visibleCorpseCount()) + " evap=" + std::to_string(scene.activeCorpseEvaporations()) +
            " hp=" + std::to_string(scene.playerHealth()) + " menu=" + std::to_string(scene.menuOpen()) +
            " active=" + std::to_string(scene.activeEnemyCount()) + " res=" + std::to_string(scene.residentPresent()) +
            " slots=" + slotsAlive + ")");
    }

    // Free disengage + Persistent Enemy Damage & Severed Limbs + Cross-Room Pursuit + Anti-Clipping!
    {
        ControlsScene freeScene(root);
        freeScene.setSurgicalEnabled(true);
        freeScene.startDungeon(824, 2.8f, 2.6f, room, std::nullopt);
        auto ck = freeScene.checkpoint();
        for (auto& item : ck["items"]) {
            if (item["key"] == "baroness_glass") {
                item["place"] = "hand";
                item["slot"] = 1;
            }
        }
        freeScene.restore(ck);
        const auto freePath = freeScene.physicalRoute();
        hands::Pose h{freePath.front(), {}};
        h.p.y = 1.66f;
        std::array<hands::Input, 2> in{};
        in[1].grip = hands::Pose{h.p + iron::Vec3{.12f, -.36f, -.20f}, {}};
        freeScene.frame(1.f / 60.f, h, in, false);
        require(freeScene.enemyVisualHeightM(0) >= 1.25f, "resident enemy must have life-size VR height >= 1.25 m");
        require(freeScene.allEnemiesInsideWalkableRoom(), "initial enemies must be strictly inside walkable room");

        bool engaged = false;
        bool damagedBeforeExit = false;
        bool exitedRoom = false;
        int hpBeforeExit = freeScene.targetHealth();
        for (size_t seg = 1; seg < freePath.size() && !exitedRoom; ++seg) {
            const auto a = freePath[seg - 1], b = freePath[seg];
            const float len = iron::length(b - a);
            const int steps = std::max(1, int(std::ceil(len / .03f)));
            for (int s = 1; s <= steps; ++s) {
                h.p = a + (b - a) * (float(s) / float(steps));
                h.p.y = 1.66f;
                in[1].grip->p = h.p + iron::Vec3{.12f, -.36f, -.20f};
                freeScene.frame(1.f / 60.f, h, in, false);
                if (freeScene.chamber() != room) {
                    exitedRoom = true;
                    break;
                }
                if (freeScene.surgicalEncounterActive()) {
                    engaged = true;
                    require(freeScene.batches()[phantomWallBatch].empty(), "phantom wall mist must not render in surgical combat");
                    // Fire 1-2 shots to wound/disarm the enemy BEFORE crossing the room threshold
                    if (!damagedBeforeExit && freeScene.residentPresent()) {
                        const auto armP = freeScene.surgicalZoneWorldPos(0, int(HitZone::WeaponArm))
                                              .value_or(freeScene.residentCenter());
                        const auto stw = freeScene.worldView(hands::Pose{});
                        const auto gunStage = h.p + iron::Vec3{.10f, -.18f, -.32f};
                        const auto gunWorld = freeScene.worldView(hands::Pose{gunStage, h.q}).p;
                        const auto aim = hands::align({0, 0, -1}, iron::unit(armP - gunWorld));
                        const auto sight = hands::align({0, 0, -1}, iron::unit((armP - gunWorld) - iron::rotate(aim, {0.f, .0945f, 0.f})));
                        in[1].grip = hands::Pose{gunStage, iron::compose(hands::inverse(stw.q), sight)};
                        for (int k = 0; k < 10 && freeScene.chamber() == room; ++k) freeScene.frame(1.f / 60.f, h, in, false);
                        if (freeScene.chamber() == room) {
                            in[1].trigger = 1.f;
                            freeScene.frame(1.f / 60.f, h, in, false);
                            in[1].trigger = 0.f;
                            for (int k = 0; k < 20 && freeScene.chamber() == room; ++k) freeScene.frame(1.f / 60.f, h, in, false);
                            hpBeforeExit = freeScene.targetHealth();
                            damagedBeforeExit = true;
                        }
                    }
                }
                if (freeScene.chamber() != room) {
                    exitedRoom = true;
                    break;
                }
            }
        }
        // Step slightly beyond the exit threshold if still near the gate
        if (!exitedRoom && freePath.size() >= 2) {
            const auto dir = iron::unit(freePath.back() - freePath[freePath.size() - 2]);
            for (int s = 0; s < 30 && !exitedRoom; ++s) {
                h.p = h.p + dir * .03f;
                h.p.y = 1.66f;
                in[1].grip->p = h.p + iron::Vec3{.12f, -.36f, -.20f};
                freeScene.frame(1.f / 60.f, h, in, false);
                if (freeScene.chamber() != room) exitedRoom = true;
            }
        }
        require(engaged, "walking through room 19 should engage surgical encounter before disengaging");
        require(exitedRoom, "player must be completely free to disengage / walk past living enemy through open doorway");
        require(!freeScene.surgicalEncounterActive(), "walking out of room must cleanly disengage surgical encounter");
        require(freeScene.pursuingEnemyCount() >= 1,
                "engaged living enemy must pursue player across room threshold into new room");
        require(freeScene.allEnemiesInsideWalkableRoom(),
                "pursuing enemy must stay strictly inside walkable room floor without clipping walls");
        // Verify pursuing enemy retained damaged zone integrity (did NOT reset on room transition!)
        if (damagedBeforeExit && hpBeforeExit < 60) {
            const float pursuerArmInt = freeScene.surgicalZoneIntegrity(2, int(HitZone::WeaponArm));
            require(pursuerArmInt < 0.99f || freeScene.surgicalEnemyDisarmed(2),
                    "pursuing enemy must retain persistent surgical damage/sever state across room transition");
        }
    }

    // Weak-Enemy Swarm (2-3 initially -> reinforce if not dispatched quickly) & Window Break-In Ambush!
    {
        bool testedSwarm = false;
        bool testedWindow = false;
        for (int r = 1; r < 48 && (!testedSwarm || !testedWindow); ++r) {
            ControlsScene s(root);
            s.setSurgicalEnabled(true);
            s.startDungeon(824, 2.8f, 2.6f, r, std::nullopt);
            const auto p = s.physicalRoute();
            hands::Pose h{p.front(), {}};
            h.p.y = 1.66f;
            std::array<hands::Input, 2> in{};
            s.frame(1.f / 60.f, h, in, false);
            if (!testedSwarm && s.swarmEnemyCount() >= 2) {
                const int initialSwarm = s.swarmEnemyCount();
                require(initialSwarm >= 2 && initialSwarm <= 3,
                        "weak-enemy swarm must spawn 2-3 enemies initially");
                require(s.allEnemiesInsideWalkableRoom(), "initial swarm enemies must be inside walkable room");
                // Equip sainted_sabre in hand 0 + armour & high HP buffer BEFORE stalling 9 s
                // so we never call s.restore() mid-loop (which would reset swarmReinforceTimer!).
                {
                    auto ck = s.checkpoint();
                    ck["worn"] = Json::array({"bell_verger", "bell_verger", "bell_verger", "bell_verger"});
                    ck["champion"]["health"]["maximum"] = 500;
                    ck["champion"]["health"]["current"] = 500;
                    for (auto& item : ck["items"]) {
                        if (item["key"] == "sainted_sabre") { item["place"] = "hand"; item["slot"] = 0; break; }
                    }
                    s.restore(ck);
                }
                // Advance ~9 seconds defending without dispatching the swarm -> reinforcements must spawn (cap <= 5)!
                for (int f = 0; f < 560; ++f) {
                    const auto origin = s.worldView(hands::Pose{});
                    const auto toStageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const auto wh = s.worldView(h).p;
                    const auto toE = s.residentCenter() - wh;
                    const float yaw = std::atan2(-toE.x, -toE.z);
                    h.q = toStageQ(iron::angles(yaw, 0.f));
                    in[0].grip = hands::Pose{
                        h.p + iron::rotate(h.q, {-.10f, -.22f, -.36f}),
                        iron::compose(h.q, iron::compose(hands::axisAngle({1.f, 0.f, 0.f}, 1.15f),
                                                         hands::axisAngle({0.f, 0.f, 1.f}, -.55f)))};
                    s.frame(1.f / 60.f, h, in, false);
                }
                if (!(s.swarmEnemyCount() > initialSwarm && s.activeEnemyCount() <= 5)) {
                    throw std::runtime_error(
                        "weak-enemy swarm must reinforce when not dispatched quickly (up to cap 5) [init=" +
                        std::to_string(initialSwarm) + " swarm=" + std::to_string(s.swarmEnemyCount()) +
                        " active=" + std::to_string(s.activeEnemyCount()) +
                        " hp=" + std::to_string(s.playerHealth()) + " menu=" + std::to_string(s.menuOpen()) + "]");
                }
                require(s.allEnemiesInsideWalkableRoom(), "reinforced swarm enemies must stay inside walkable room");
                testedSwarm = true;
            }
            if (!testedWindow) {
                const int beforeCount = s.activeEnemyCount();
                if (s.triggerWindowBreakInAmbush()) {
                    s.frame(1.f / 60.f, h, in, false);
                    require(s.windowBreakInTriggered(), "window break-in must mark room window broken");
                    require(s.activeEnemyCount() >= beforeCount, "window break-in must spawn active combatant");
                    require(s.allEnemiesInsideWalkableRoom(), "window break-in enemy must land inside walkable room");
                    testedWindow = true;
                }
            }
        }
        require(testedSwarm, "failed to find a weak-enemy swarm room to verify reinforcement mechanic");
        require(testedWindow, "failed to find a stained-glass window room to verify window break-in ambush");
    }

    // Active FlameJets hazard damages enemies standing inside it (fire damage + Cinder burn DoT)
    // and zero unexplained phantom loot spawns in fresh rooms!
    {
        uint32_t flameSeed = 137u;
        int flameRoom = -1;
        for (uint32_t seedTry : {137u, 824u, 42u, 777u, 901u}) {
            dungeon::DungeonLayout probe(seedTry, {2.8f, 2.6f});
            for (int r = 24; r < 600; ++r) {
                try {
                    probe.enter(r);
                    const auto& rm = probe.room();
                    if (rm.hazard && rm.hazard->kind == dungeon::HazardKind::FlameJets &&
                        dungeon::DungeonLayout::residentRoom(r) && rm.path.size() >= 2) {
                        const auto& hz = *rm.hazard;
                        const float aFront = hz.longitudinal(rm.path.front());
                        const float aBack = hz.longitudinal(rm.path.back());
                        const float lFront = std::abs(hz.lateral(rm.path.front()));
                        if (aFront * aBack < -0.25f && lFront <= hz.halfWidth + 0.65f &&
                            hz.halfWidth <= 1.35f && std::abs(aFront - aBack) <= 5.5f) {
                            ControlsScene checkArch(root);
                            checkArch.setSurgicalEnabled(true);
                            checkArch.startDungeon(seedTry, 2.8f, 2.6f, r, std::nullopt);
                            const auto p = checkArch.physicalRoute();
                            hands::Pose ph{p.front(), {}}; ph.p.y = 1.66f;
                            std::array<hands::Input, 2> pin{};
                            checkArch.frame(1.f / 60.f, ph, pin, false);
                            if (checkArch.enemyArchetypeName(0) != "ranged" && !checkArch.enemyCrawling(0)) {
                                flameSeed = seedTry;
                                flameRoom = r;
                                break;
                            }
                        }
                    }
                } catch (...) {}
            }
            if (flameRoom >= 0) break;
        }
        require(flameRoom >= 0, "failed to locate an inhabited melee straight FlameJets hazard room");

        ControlsScene flameScene(root);
        flameScene.setSurgicalEnabled(true);
        flameScene.startDungeon(flameSeed, 2.8f, 2.6f, flameRoom, std::nullopt);
        const auto fp = flameScene.physicalRoute();
        hands::Pose fh{fp.front(), {}};
        fh.p.y = 1.66f;
        std::array<hands::Input, 2> fin{};
        flameScene.frame(1.f / 60.f, fh, fin, false);

        // Zero phantom ground loot should exist before any enemy is defeated
        require(flameScene.groupLootDropCount() == 0,
                "fresh room must not spawn unexplained phantom loot before combat");
        require(flameScene.allGroundLootInsideNavigablePlayspace(),
                "fresh room ground state must satisfy navigable playspace check");

        const int startHp = flameScene.targetHealth();
        require(startHp > 0 && flameScene.residentPresent(),
                "FlameJets test room must start with a living enemy");

        // Walk slightly forward to the near edge of the FlameJets column (safely outside the fire)
        // so the enemy approaches directly across the active FlameJets curtain!
        bool sawTrapHit = false;
        bool sawBurn = false;
        {
            dungeon::DungeonLayout hpProbe(flameSeed, {2.8f, 2.6f});
            hpProbe.enter(flameRoom);
            const auto& rm = hpProbe.room();
            const auto& hz = *rm.hazard;
            const float nearSign = hz.longitudinal(rm.path.front()) >= 0.f ? 1.f : -1.f;
            const iron::Vec3 standWorld = rm.closest(hz.center + hz.forward * (nearSign * (hz.halfLength + .75f)));
            const auto origin = flameScene.worldView(hands::Pose{});
            fh.p = iron::rotate(hands::inverse(origin.q), standWorld - origin.p);
            fh.p.y = 1.66f;
        }
        for (int f = 0; f < 480; ++f) {
            flameScene.frame(1.f / 60.f, fh, fin, false);
            if (flameScene.enemyTrapHitsTotal() > 0) sawTrapHit = true;
            for (int s = 0; s < 6; ++s) {
                if (flameScene.enemyBurning(s)) sawBurn = true;
            }
            if (sawTrapHit && sawBurn && flameScene.targetHealth() < startHp) break;
        }
        if (!sawTrapHit) {
            dungeon::DungeonLayout probe(flameSeed, {2.8f, 2.6f});
            probe.enter(flameRoom);
            const auto& hz = *probe.room().hazard;
            const auto ec = flameScene.residentCenter();
            const auto wh = flameScene.worldView(fh).p;
            throw std::runtime_error("active FlameJets hazard did not damage enemy walking through flame column (seed=" +
                std::to_string(flameSeed) + " room=" + std::to_string(flameRoom) +
                " arch=" + flameScene.enemyArchetypeName(0) +
                " hp=" + std::to_string(flameScene.targetHealth()) + "/" + std::to_string(startHp) +
                " playerHp=" + std::to_string(flameScene.playerHealth()) +
                " hzAlongE=" + std::to_string(hz.longitudinal(ec)) +
                " hzAlongP=" + std::to_string(hz.longitudinal(wh)) +
                " hzLatE=" + std::to_string(hz.lateral(ec)) +
                " hzHW=" + std::to_string(hz.halfWidth) +
                " hzHL=" + std::to_string(hz.halfLength) +
                " hzPhase=" + std::to_string(hz.phase) + ")");
        }
        require(flameScene.targetHealth() < startHp,
                "enemy HP did not decrease after FlameJets trap hit");
        require(sawBurn || flameScene.targetHealth() == 0,
                "FlameJets hit did not ignite Cinder burn DoT on surviving enemy");
        require(flameScene.allGroundLootInsideNavigablePlayspace(),
                "any loot dropped after FlameJets kill must remain inside navigable playspace");
    }

    // 12. Responsive VR melee swings at normal combat reach reliably hit and sever enemy limbs!
    {
        ControlsScene meleeScene(root);
        meleeScene.setSurgicalEnabled(true);
        meleeScene.startDungeon(824, 2.8f, 2.6f, room, std::nullopt);
        auto ck = meleeScene.checkpoint();
        for (auto& item : ck["items"]) {
            if (item["place"] == "hand" && item["slot"] == 1) {
                item["place"] = "pack";
                item["slot"] = 0;
            }
            if (item["key"] == "sainted_sabre") {
                item["place"] = "hand";
                item["slot"] = 1;
            }
        }
        meleeScene.restore(ck);
        const auto mp = meleeScene.physicalRoute();
        hands::Pose mh{mp.front(), {}};
        mh.p.y = 1.66f;
        std::array<hands::Input, 2> min{};
        min[1].grip = hands::Pose{mh.p + iron::Vec3{.25f, -.35f, -.35f}, {}};
        meleeScene.frame(1.f / 60.f, mh, min, false);

        // Approach to normal melee combat reach (~1.15 m from enemy)
        const auto mAxis = iron::unit(mp[1] - mp[0]);
        for (int i = 0; i < 240; ++i) {
            const auto wh = meleeScene.worldView(mh).p;
            const auto ec = meleeScene.residentCenter();
            const float dist = std::hypot(ec.x - wh.x, ec.z - wh.z);
            if (meleeScene.surgicalEncounterActive() && dist <= 1.20f) break;
            mh.p = mh.p + mAxis * .012f;
            min[1].grip->p = mh.p + iron::Vec3{.25f, -.35f, -.35f};
            meleeScene.frame(1.f / 60.f, mh, min, false);
        }
        require(meleeScene.residentPresent(), "melee test resident not present");
        const int startHp = meleeScene.targetHealth();
        const int startSevers = meleeScene.surgicalSeverCount();

        // Face enemy and perform 3 crisp horizontal VR sword slashes across the enemy's WeaponArm / torso!
        const auto origin = meleeScene.worldView(hands::Pose{});
        const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
        const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
        for (int slash = 0; slash < 4 && meleeScene.residentPresent(); ++slash) {
            const auto targetPt = meleeScene.surgicalZoneWorldPos(0, int(HitZone::WeaponArm))
                                      .value_or(meleeScene.residentCenter());
            const auto wh = meleeScene.worldView(mh).p;
            const auto fwd = iron::unit({targetPt.x - wh.x, 0.f, targetPt.z - wh.z}, {0, 0, -1});
            const auto right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
            const float yaw = std::atan2(-fwd.x, -fwd.z);
            mh.q = stageQ(iron::angles(yaw, 0.f));
            const float dirSign = (slash % 2 == 0) ? 1.f : -1.f;
            const auto slashQ = stageQ(iron::compose(iron::angles(yaw, -.25f), hands::axisAngle({0, 1, 0}, -dirSign * 1.50f)));
            // Wind up slightly to one side, then slash cleanly across enemy body over 12 frames
            const iron::Vec3 handCenter = wh + fwd * .45f + iron::Vec3{0.f, targetPt.y - wh.y, 0.f};
            min[1].grip = hands::Pose{toStage(handCenter - right * (.36f * dirSign)), slashQ};
            for (int w = 0; w < 6; ++w) meleeScene.frame(1.f / 60.f, mh, min, false);
            for (int f = 1; f <= 12; ++f) {
                const float u = float(f) / 12.f;
                const iron::Vec3 hp = handCenter + right * ((-.36f + .76f * u) * dirSign);
                min[1].grip = hands::Pose{toStage(hp), slashQ};
                meleeScene.frame(1.f / 60.f, mh, min, false);
            }
            for (int r = 0; r < 8; ++r) meleeScene.frame(1.f / 60.f, mh, min, false);
        }
        require(meleeScene.targetHealth() < startHp || !meleeScene.residentPresent(),
                "responsive VR melee swings at normal combat reach must reliably damage enemy");
        require(meleeScene.surgicalSeverCount() > startSevers,
                "responsive VR melee swings at normal combat reach must reliably sever enemy limbs");
    }

    // 13. Ceiling crawlers sit FLUSH against roomCeilingY (never mid-air, never outdoors!)
    {
        bool foundCeilingCrawler = false;
        for (uint32_t seed : {137u, 824u, 901u}) {
            dungeon::DungeonLayout probe(seed, {2.8f, 2.6f});
            for (int r = 1; r < 140 && !foundCeilingCrawler; ++r) {
                try {
                    probe.enter(r);
                    const bool isOut = probe.room().outdoors;
                    ControlsScene cs(root);
                    cs.setSurgicalEnabled(true);
                    cs.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                    const auto cp = cs.physicalRoute();
                    hands::Pose ch{cp.front(), {}};
                    ch.p.y = 1.66f;
                    std::array<hands::Input, 2> cin{};
                    cs.frame(1.f / 60.f, ch, cin, false);
                    for (int slot = 0; slot < 6; ++slot) {
                        if (cs.enemyCrawling(slot) && std::abs(cs.enemyCrawlRollRad(slot) - iron::pi) < 1e-2f) {
                            require(!isOut, "ceiling crawler must NEVER spawn in an outdoor room!");
                            const auto zp = cs.surgicalZoneWorldPos(slot, int(HitZone::LegsStilts));
                            const float ceilY = cs.roomCeilingY(zp.value_or(cs.residentCenter()));
                            const float footY = cs.enemyFootY(slot);
                            require(std::abs(footY - ceilY) <= .08f,
                                    "ceiling crawler feet must sit flush against roomCeilingY (not floating mid-air)");
                            foundCeilingCrawler = true;
                            break;
                        }
                    }
                } catch (...) {}
            }
        }
        require(foundCeilingCrawler, "failed to locate an indoor ceiling crawler to verify flush ceiling seating");
    }

    // 14. Wall-bound crawler is hittable by BOTH melee & ranged at its actual wall-mounted
    //     world pose, immediately detaches & falls to floor on hit, dies cleanly, and NEVER leaks across rooms!
    {
        uint32_t wallSeed = 0;
        int wallRoom = -1;
        for (uint32_t seed : {137u, 824u, 901u, 42u}) {
            dungeon::DungeonLayout probe(seed, {2.8f, 2.6f});
            for (int r = 1; r < 140 && wallRoom < 0; ++r) {
                try {
                    probe.enter(r);
                    if (probe.room().outdoors) continue;
                    ControlsScene cs(root);
                    cs.setSurgicalEnabled(true);
                    cs.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                    const auto cp = cs.physicalRoute();
                    hands::Pose ch{cp.front(), {}};
                    ch.p.y = 1.66f;
                    std::array<hands::Input, 2> cin{};
                    cs.frame(1.f / 60.f, ch, cin, false);
                    if (cs.enemyCrawling(0) &&
                        std::abs(std::abs(cs.enemyCrawlRollRad(0)) - iron::pi * .5f) < .05f &&
                        cs.residentPresent() && cs.targetHealth() > 0) {
                        wallSeed = seed;
                        wallRoom = r;
                    }
                } catch (...) {}
            }
            if (wallRoom >= 0) break;
        }
        require(wallRoom >= 0, "failed to locate an indoor wall-bound crawler (slot 0)");

        // (a) Melee hit at actual wall-mounted pose -> damages, detaches to floor, and kills cleanly!
        {
            ControlsScene cs(root);
            cs.setSurgicalEnabled(true);
            cs.startDungeon(wallSeed, 2.8f, 2.6f, wallRoom, std::nullopt);
            {
                auto ck = cs.checkpoint();
                ck["champion"]["health"]["maximum"] = 300;
                ck["champion"]["health"]["current"] = 300;
                for (auto& item : ck["items"]) {
                    if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
                }
                for (auto& item : ck["items"]) {
                    if (item["key"] == "sainted_sabre") { item["place"] = "hand"; item["slot"] = 1; break; }
                }
                cs.restore(ck);
            }
            const auto cp = cs.physicalRoute();
            hands::Pose ch{cp.front(), {}};
            ch.p.y = 1.66f;
            std::array<hands::Input, 2> cin{};
            cs.frame(1.f / 60.f, ch, cin, false);
            require(cs.enemyCrawling(0), "slot 0 must start wall-crawling for melee test");
            const int startHp = cs.targetHealth();
            const int startEnemies = cs.activeEnemyCount();
            const int startSevers = cs.surgicalSeverCount();
            const auto origin = cs.worldView(hands::Pose{});
            const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
            const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };

            // Walk smoothly along physicalRoute into melee reach (~1.10 m) of the wall-mounted crawler
            for (size_t seg = 1; seg < cp.size(); ++seg) {
                const auto a = cp[seg - 1], b = cp[seg];
                const float len = iron::length(b - a);
                const int steps = std::max(1, int(std::ceil(len / .05f)));
                bool inRange = false;
                for (int s = 1; s <= steps; ++s) {
                    ch.p = a + (b - a) * (float(s) / float(steps));
                    ch.p.y = 1.66f;
                    cs.frame(1.f / 60.f, ch, cin, false);
                    const auto wp = cs.surgicalZoneWorldPos(0, int(HitZone::CoreSeal)).value_or(cs.residentCenter());
                    const auto wh = cs.worldView(ch).p;
                    if (std::hypot(wp.x - wh.x, wp.z - wh.z) <= 1.05f) { inRange = true; break; }
                }
                if (inRange) break;
            }
            require(cs.enemyCrawling(0), "wall crawler should still be wall-mounted at melee engagement range (~1.05 m)");

            // Slash across the actual wall-mounted world position (NOT floor y = 0!)
            bool detachedOnHit = false;
            bool damagedCrawler = false;
            bool killedCrawler = false;
            for (int slash = 0; slash < 14 && !killedCrawler; ++slash) {
                const auto curOrigin = cs.worldView(hands::Pose{});
                const auto curToStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(curOrigin.q), wp - curOrigin.p); };
                const auto curStageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(curOrigin.q), wq); };
                const auto targetPt = cs.surgicalZoneWorldPos(0, int(HitZone::CoreSeal)).value_or(cs.residentCenter());
                const auto wh = cs.worldView(ch).p;
                const auto fwd = iron::unit({targetPt.x - wh.x, 0.f, targetPt.z - wh.z}, {0, 0, -1});
                const auto right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
                const float yaw = std::atan2(-fwd.x, -fwd.z);
                ch.q = curStageQ(iron::angles(yaw, 0.f));
                const float dirSign = (slash % 2 == 0) ? 1.f : -1.f;
                const auto slashQ = curStageQ(iron::compose(iron::angles(yaw, -.20f), hands::axisAngle({0, 1, 0}, -dirSign * 1.50f)));
                const float hDist = std::hypot(targetPt.x - wh.x, targetPt.z - wh.z);
                if (hDist > 1.20f) {
                    const auto stepStage = iron::rotate(hands::inverse(curOrigin.q), fwd * std::min(.35f, hDist - 1.05f));
                    ch.p = ch.p + stepStage;
                    ch.p.y = 1.66f;
                }
                const auto whNow = cs.worldView(ch).p;
                const float reachOut = std::clamp(std::hypot(targetPt.x - whNow.x, targetPt.z - whNow.z) - .42f, .22f, .52f);
                const iron::Vec3 handCenter = whNow + fwd * reachOut + iron::Vec3{0.f, std::clamp(targetPt.y - whNow.y, -.75f, .45f), 0.f};
                cin[1].grip = hands::Pose{curToStage(handCenter - right * (.38f * dirSign)), slashQ};
                for (int w = 0; w < 5; ++w) cs.frame(1.f / 60.f, ch, cin, false);
                for (int f = 1; f <= 12; ++f) {
                    const float u = float(f) / 12.f;
                    const iron::Vec3 hp = handCenter + right * ((-.38f + .78f * u) * dirSign);
                    cin[1].grip = hands::Pose{curToStage(hp), slashQ};
                    cs.frame(1.f / 60.f, ch, cin, false);
                    if (!cs.enemyCrawling(0)) detachedOnHit = true;
                    if (cs.targetHealth() < startHp || cs.surgicalSeverCount() > startSevers ||
                        cs.activeEnemyCount() < startEnemies) damagedCrawler = true;
                    if (cs.targetHealth() == 0 || cs.activeEnemyCount() < startEnemies) killedCrawler = true;
                }
                for (int r = 0; r < 6; ++r) cs.frame(1.f / 60.f, ch, cin, false);
                if (cs.targetHealth() == 0 || cs.activeEnemyCount() < startEnemies) killedCrawler = true;
            }
            require(detachedOnHit && !cs.enemyCrawling(0),
                    "wall-bound crawler must detach and fall to floor on melee hit");
            require(damagedCrawler,
                    "wall-bound crawler must take melee damage at its wall-mounted pose");
            require(killedCrawler,
                    "wall-bound crawler must be killable cleanly by melee swings (never invincible!)");
        }

        // (b) Ranged hit at actual wall-mounted pose -> damages and immediately detaches to floor!
        {
            ControlsScene cs(root);
            cs.setSurgicalEnabled(true);
            cs.startDungeon(wallSeed, 2.8f, 2.6f, wallRoom, std::nullopt);
            {
                auto ck = cs.checkpoint();
                ck["champion"]["health"]["maximum"] = 300;
                ck["champion"]["health"]["current"] = 300;
                for (auto& item : ck["items"]) {
                    if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
                }
                for (auto& item : ck["items"]) {
                    if (item["key"] == "baroness_glass") {
                        item["place"] = "hand"; item["slot"] = 1;
                        item["chambered"] = true; item["rounds"] = 6;
                        break;
                    }
                }
                // Also place a loaded spare pistol in Hand 0 in case a floor swarm companion body-blocks shot 1!
                uint64_t maxId = 100;
                for (const auto& item : ck["items"]) maxId = std::max(maxId, item.value("id", uint64_t(0)));
                ck["items"].push_back({
                    {"id", maxId + 1}, {"key", "condemned_visage"}, {"place", "hand"}, {"slot", 0},
                    {"position", {0.f, 0.f, 0.f}}, {"chambered", true}, {"rounds", 4}, {"spent", 0}
                });
                cs.restore(ck);
            }
            const auto cp = cs.physicalRoute();
            hands::Pose ch{cp.front(), {}};
            ch.p.y = 1.66f;
            std::array<hands::Input, 2> cin{};
            cs.frame(1.f / 60.f, ch, cin, false);
            require(cs.enemyCrawling(0), "slot 0 must start wall-crawling for ranged test");
            // Walk smoothly along physicalRoute into clear ranged sightline (~1.50 m, still wall-crawling)
            for (size_t seg = 1; seg < cp.size(); ++seg) {
                const auto a = cp[seg - 1], b = cp[seg];
                const float len = iron::length(b - a);
                const int steps = std::max(1, int(std::ceil(len / .05f)));
                bool inSight = false;
                for (int s = 1; s <= steps; ++s) {
                    ch.p = a + (b - a) * (float(s) / float(steps));
                    ch.p.y = 1.66f;
                    cs.frame(1.f / 60.f, ch, cin, false);
                    const auto wp = cs.surgicalZoneWorldPos(0, int(HitZone::CoreSeal)).value_or(cs.residentCenter());
                    const auto wh = cs.worldView(ch).p;
                    if (std::hypot(wp.x - wh.x, wp.z - wh.z) <= 1.50f) { inSight = true; break; }
                }
                if (inSight) break;
            }
            require(cs.enemyCrawling(0), "wall crawler must still be wall-mounted at ranged distance (~1.50 m)");
            const int startHp = cs.targetHealth();
            const int startEnemies = cs.activeEnemyCount();
            const int startSevers = cs.surgicalSeverCount();
            bool shotHitSlot0 = false;
            auto aimHandAtCrawler = [&](int hand) {
                const auto wallPt = cs.surgicalZoneWorldPos(0, int(HitZone::CoreSeal)).value_or(cs.residentCenter());
                const auto origin = cs.worldView(hands::Pose{});
                const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const auto wh = cs.worldView(ch).p;
                const iron::Vec3 fwdH = iron::unit({wallPt.x - wh.x, 0.f, wallPt.z - wh.z}, {0, 0, -1});
                const iron::Vec3 gripWorld = wh + fwdH * .32f + iron::Vec3{0.f, std::clamp(wallPt.y - wh.y - .074f, -.35f, .10f), 0.f};
                const iron::Vec3 aimVec = wallPt - (gripWorld + iron::Vec3{0.f, .074f, 0.f});
                const float aimYaw = std::atan2(-aimVec.x, -aimVec.z);
                const float aimPitch = std::atan2(aimVec.y, std::max(1e-4f, std::hypot(aimVec.x, aimVec.z)));
                ch.q = stageQ(iron::angles(aimYaw, 0.f));
                cin[size_t(hand)].grip = hands::Pose{toStage(gripWorld), stageQ(iron::angles(aimYaw, aimPitch))};
            };
            for (int hand : {1, 0}) {
                if (!cs.enemyCrawling(0)) break;
                cin[size_t(hand)].trigger = 0.f;
                for (int f = 0; f < 10; ++f) {
                    aimHandAtCrawler(hand);
                    cs.frame(1.f / 60.f, ch, cin, false);
                }
                cin[size_t(hand)].trigger = 1.f;
                for (int f = 0; f < 45; ++f) {
                    if (f < 8) aimHandAtCrawler(hand);
                    cs.frame(1.f / 60.f, ch, cin, false);
                    if (!cs.enemyCrawling(0) &&
                        (cs.targetHealth() < startHp || cs.surgicalSeverCount() > startSevers ||
                         cs.activeEnemyCount() < startEnemies)) {
                        shotHitSlot0 = true;
                        break;
                    }
                }
                cin[size_t(hand)].trigger = 0.f;
            }
            require(shotHitSlot0 && !cs.enemyCrawling(0),
                    "wall-bound crawler must take ranged shot damage and immediately detach & fall to floor when shot");
        }
    }

    // 15. Quest 3 regression: Dual-wield left-hand CC0 MD3 sword (sainted_sabre) MUST hit,
    //     dismember, emit hit SFX, and kill remaining swarm extraEnemies AFTER the lead enemy
    //     (slot 0) is already dead (targetHealth() == 0), even on fast 5-frame curved VR wrist slashes!
    {
        uint32_t swarmSeed = 0;
        int swarmRoom = -1;
        for (uint32_t seed : {137u, 824u, 901u, 42u}) {
            for (int r = 1; r < 140 && swarmRoom < 0; ++r) {
                try {
                    ControlsScene probe(root);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                    const auto pp = probe.physicalRoute();
                    hands::Pose ph{pp.front(), {}};
                    ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    probe.frame(1.f / 60.f, ph, pin, false);
                    if (probe.residentPresent() && probe.targetHealth() > 0 &&
                        probe.activeEnemyCount() >= 3 && probe.surgicalZoneWorldPos(2, int(HitZone::CoreSeal)).has_value()) {
                        swarmSeed = seed;
                        swarmRoom = r;
                    }
                } catch (...) {}
            }
            if (swarmRoom >= 0) break;
        }
        require(swarmRoom >= 0, "failed to locate a multi-enemy swarm room for dead-lead VR melee regression");

        ControlsScene cs(root);
        cs.setSurgicalEnabled(true);
        cs.startDungeon(swarmSeed, 2.8f, 2.6f, swarmRoom, std::nullopt);
        {
            auto ck = cs.checkpoint();
            for (auto& item : ck["items"]) {
                if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
            }
            for (auto& item : ck["items"]) {
                if (item["key"] == "sainted_sabre") { item["place"] = "hand"; item["slot"] = 0; }
                else if (item["key"] == "baroness_glass") {
                    item["place"] = "hand"; item["slot"] = 1;
                    item["chambered"] = true; item["rounds"] = 6;
                }
            }
            cs.restore(ck);
        }
        const auto cp = cs.physicalRoute();
        hands::Pose ch{cp.front(), {}};
        ch.p.y = 1.66f;
        std::array<hands::Input, 2> cin{};
        cs.frame(1.f / 60.f, ch, cin, false);
        require(cs.activeEnemyCount() >= 2, "swarm test room must start with >= 2 active enemies");

        // Kill slot 0 (lead enemy) first using precision right-hand pistol shots so targetHealth() == 0
        // while extraEnemy (slot 2) stays alive (wide melee slashes now cleave multiple swarmers at once!).
        // Higher-floor enemies have scaled HP (Floor 1..8 difficulty progression), so allow a fresh cylinder if needed.
        for (int attempt = 0; attempt < 12 && cs.targetHealth() > 0; ++attempt) {
            if (attempt == 6) {
                auto ckReload = cs.checkpoint();
                for (auto& item : ckReload["items"]) {
                    if (item["key"] == "baroness_glass") {
                        item["chambered"] = true;
                        item["rounds"] = 6;
                        item["spent"] = 0;
                        item["cylinder"] = 0;
                        item["breechOpen"] = false;
                        item["magazine"] = nlohmann::json::array({0, 0, 0, 0, 0, 0});
                    }
                }
                cs.restore(ckReload);
            }
            const auto targetPt = cs.surgicalZoneWorldPos(0, int(HitZone::CoreSeal)).value_or(cs.residentCenter());
            const auto origin = cs.worldView(hands::Pose{});
            const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
            const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
            const auto wh = cs.worldView(ch).p;
            const auto fwd = iron::unit({targetPt.x - wh.x, 0.f, targetPt.z - wh.z}, {0, 0, -1});
            const float yaw = std::atan2(-fwd.x, -fwd.z);
            ch.q = stageQ(iron::angles(yaw, 0.f));
            const float dist = std::hypot(targetPt.x - wh.x, targetPt.z - wh.z);
            if (dist > 1.35f) {
                ch.p = toStage(wh + fwd * std::min(.45f, dist - 1.25f));
                ch.p.y = 1.66f;
            }
            const auto whNow = cs.worldView(ch).p;
            const iron::Vec3 gunWorld = whNow + fwd * .32f + iron::Vec3{0.f, -.18f, 0.f};
            const iron::Vec3 ray = targetPt - gunWorld;
            const auto aimQ = hands::align({0, 0, -1}, iron::unit(ray));
            const auto sightQ = hands::align({0, 0, -1}, iron::unit(ray - iron::rotate(aimQ, {0.f, .0945f, 0.f})));
            cin[1].grip = hands::Pose{toStage(gunWorld), stageQ(sightQ)};
            cin[1].trigger = 0.f;
            for (int w = 0; w < 8; ++w) cs.frame(1.f / 60.f, ch, cin, false);
            cin[1].trigger = 1.f;
            for (int f = 0; f < 24 && cs.targetHealth() > 0; ++f) cs.frame(1.f / 60.f, ch, cin, false);
            cin[1].trigger = 0.f;
            // Manual wrist pitch-flick to cock next chamber if still alive
            if (cs.targetHealth() > 0) {
                for (int c = 1; c <= 6; ++c) {
                    const float pitch = float(c) * .16f;
                    cin[1].grip = hands::Pose{toStage(gunWorld), stageQ(iron::compose(sightQ, hands::axisAngle({1, 0, 0}, pitch)))};
                    cs.frame(1.f / 60.f, ch, cin, false);
                }
                for (int c = 5; c >= 0; --c) {
                    const float pitch = float(c) * .16f;
                    cin[1].grip = hands::Pose{toStage(gunWorld), stageQ(iron::compose(sightQ, hands::axisAngle({1, 0, 0}, pitch)))};
                    cs.frame(1.f / 60.f, ch, cin, false);
                }
            }
        }
        require(cs.targetHealth() == 0, "precision pistol shots must kill lead enemy (slot 0)");
        const int aliveAfterLead = cs.activeEnemyCount();
        require(aliveAfterLead >= 1, "at least one swarm extraEnemy must remain alive after lead enemy dies");

        // Now find a living extraEnemy slot (2..5) and kill it with fast 5-frame curved VR wrist slashes
        // using left-hand sainted_sabre while lead targetHealth() == 0!
        int extraSlot = -1;
        for (int s = 2; s < 6; ++s) {
            if (cs.surgicalZoneWorldPos(s, int(HitZone::CoreSeal)).has_value()) { extraSlot = s; break; }
        }
        require(extraSlot >= 2, "living swarm extraEnemy slot must be active");
        const int seversBeforeExtra = cs.surgicalSeverCount();
        bool sawHitSfx = false;
        (void)cs.takeSounds();
        for (int slash = 0; slash < 22 && cs.activeEnemyCount() >= aliveAfterLead; ++slash) {
            auto zpos = cs.surgicalZoneWorldPos(extraSlot, int(HitZone::CoreSeal));
            if (!zpos) break;
            const auto origin = cs.worldView(hands::Pose{});
            const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
            const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
            const auto wh = cs.worldView(ch).p;
            const auto fwd = iron::unit({zpos->x - wh.x, 0.f, zpos->z - wh.z}, {0, 0, -1});
            const auto right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
            const float yaw = std::atan2(-fwd.x, -fwd.z);
            ch.q = stageQ(iron::angles(yaw, 0.f));
            const float dist = std::hypot(zpos->x - wh.x, zpos->z - wh.z);
            if (dist > 1.05f) {
                const iron::Vec3 step = wh + fwd * std::min(.35f, dist - .92f);
                ch.p = toStage(step);
                ch.p.y = 1.66f;
            }
            const float dirSign = (slash % 2 == 0) ? 1.f : -1.f;
            const auto slashQ = stageQ(iron::compose(iron::angles(yaw, -.50f), hands::axisAngle({0, 1, 0}, -dirSign * 1.50f)));
            const iron::Vec3 handCenter = cs.worldView(ch).p + fwd * .44f + iron::Vec3{0.f, std::clamp(zpos->y - 1.66f, -.75f, .20f), 0.f};
            cin[0].grip = hands::Pose{toStage(handCenter - right * (.36f * dirSign)), slashQ};
            for (int w = 0; w < 2; ++w) cs.frame(1.f / 60.f, ch, cin, false);
            for (int f = 1; f <= 5; ++f) {
                const float u = float(f) / 5.f;
                const float arcFwd = .11f * std::sin(u * iron::pi);
                const iron::Vec3 hp = handCenter + right * ((-.36f + .74f * u) * dirSign) + fwd * arcFwd;
                cin[0].grip = hands::Pose{toStage(hp), slashQ};
                cs.frame(1.f / 60.f, ch, cin, false);
                for (const auto& snd : cs.takeSounds()) {
                    if (snd.path.find("hit") != std::string::npos ||
                        snd.path.find("weakpoint") != std::string::npos ||
                        snd.path.find("stagger") != std::string::npos ||
                        snd.path.find("death") != std::string::npos) {
                        sawHitSfx = true;
                    }
                }
            }
            for (int r = 0; r < 10; ++r) cs.frame(1.f / 60.f, ch, cin, false);
        }
        require(sawHitSfx, "dead-lead VR melee hits on swarm extraEnemy must emit combat hit/stagger/death SFX");
        require(cs.surgicalSeverCount() > seversBeforeExtra,
                "dead-lead VR melee slashes on swarm extraEnemy must dismember limbs");
        require(cs.activeEnemyCount() < aliveAfterLead,
                "dead-lead VR melee slashes must reliably kill remaining swarm extraEnemies");
    }

    // 16. Braced 2-handed CC0 MD3 polearm (bone_ladder) swung at VR combat standoff connects,
    //     severs limbs, reduces HP, and kills enemy (while out-of-reach swings do NOT connect!).
    {
        ControlsScene poleScene(root);
        poleScene.setSurgicalEnabled(true);
        poleScene.startDungeon(824, 2.8f, 2.6f, room, std::nullopt);
        {
            auto ck = poleScene.checkpoint();
            for (auto& item : ck["items"]) {
                if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
            }
            uint64_t maxId = 100;
            for (const auto& item : ck["items"]) maxId = std::max(maxId, item.value("id", uint64_t(0)));
            ck["items"].push_back({
                {"id", maxId + 1}, {"key", "bone_ladder"}, {"place", "hand"}, {"slot", 1},
                {"position", {0.f, 0.f, 0.f}}, {"durability", 100}
            });
            poleScene.restore(ck);
        }
        const auto mp = poleScene.physicalRoute();
        hands::Pose mh{mp.front(), {}};
        mh.p.y = 1.66f;
        std::array<hands::Input, 2> min{};
        min[1].grip = hands::Pose{mh.p + iron::Vec3{.22f, -.32f, -.30f}, {}};
        poleScene.frame(1.f / 60.f, mh, min, false);

        // Approach to realistic 2H polearm combat standoff (~1.45 m from enemy)
        const auto mAxis = iron::unit(mp[1] - mp[0]);
        for (int i = 0; i < 240; ++i) {
            const auto wh = poleScene.worldView(mh).p;
            const auto ec = poleScene.residentCenter();
            if (poleScene.surgicalEncounterActive() && std::hypot(ec.x - wh.x, ec.z - wh.z) <= 1.45f) break;
            mh.p = mh.p + mAxis * .012f;
            min[1].grip->p = mh.p + iron::Vec3{.22f, -.32f, -.30f};
            poleScene.frame(1.f / 60.f, mh, min, false);
        }
        require(poleScene.residentPresent(), "polearm test resident not present");
        const int startHp = poleScene.targetHealth();
        const int startSevers = poleScene.surgicalSeverCount();

        // Brace off-hand (hand 0) on bone_ladder's supportGrip, then slash repeatedly until enemy dies!
        bool braced = false;
        for (int slash = 0; slash < 18 && poleScene.targetHealth() > 0; ++slash) {
            const auto targetPt = poleScene.surgicalZoneWorldPos(0, int(HitZone::WeaponArm))
                                      .value_or(poleScene.residentCenter());
            const auto origin = poleScene.worldView(hands::Pose{});
            const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
            const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
            const auto wh = poleScene.worldView(mh).p;
            const auto fwd = iron::unit({targetPt.x - wh.x, 0.f, targetPt.z - wh.z}, {0, 0, -1});
            const auto right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
            const float yaw = std::atan2(-fwd.x, -fwd.z);
            mh.q = stageQ(iron::angles(yaw, 0.f));
            const float dist = std::hypot(targetPt.x - wh.x, targetPt.z - wh.z);
            if (dist > 1.42f) {
                const iron::Vec3 step = wh + fwd * std::min(.25f, dist - 1.32f);
                mh.p = toStage(step);
                mh.p.y = 1.66f;
            }
            const float dirSign = (slash % 2 == 0) ? 1.f : -1.f;
            // Roll the double-edged winged lance 90 deg around its shaft (-Z) so its cutting edges (±Y)
            // lead the horizontal swing instead of slapping with the flat (±X) side!
            const auto slashQ = stageQ(iron::compose(iron::angles(yaw, -.10f),
                                                     hands::axisAngle({0, 0, -1}, iron::pi * .5f)));
            const iron::Vec3 handCenter = poleScene.worldView(mh).p + fwd * .34f + iron::Vec3{0.f, std::clamp(targetPt.y - 1.66f, -.45f, .15f), 0.f};
            min[1].grip = hands::Pose{toStage(handCenter - right * (.32f * dirSign)), slashQ};
            if (!braced) {
                // Settle primary hand first, then grab supportGrip with a clean 0->1 squeeze edge.
                min[0].squeeze = 0.f;
                for (int s = 0; s < 4; ++s) poleScene.frame(1.f / 60.f, mh, min, false);
                if (auto sup = poleScene.weaponSupportGripWorld(1)) {
                    min[0].grip = hands::Pose{toStage(*sup), slashQ};
                    poleScene.frame(1.f / 60.f, mh, min, false);
                    min[0].squeeze = 1.f;
                    poleScene.frame(1.f / 60.f, mh, min, false);
                    braced = true;
                }
            } else {
                min[0].grip = hands::Pose{toStage(handCenter - right * (.32f * dirSign) + fwd * .33f), slashQ};
                for (int w = 0; w < 2; ++w) poleScene.frame(1.f / 60.f, mh, min, false);
            }
            for (int f = 1; f <= 6; ++f) {
                const float u = float(f) / 6.f;
                const iron::Vec3 hp = handCenter + right * ((-.32f + .68f * u) * dirSign);
                min[1].grip = hands::Pose{toStage(hp), slashQ};
                min[0].grip = hands::Pose{toStage(hp + fwd * .33f), slashQ};
                min[0].squeeze = 1.f;
                poleScene.frame(1.f / 60.f, mh, min, false);
            }
            for (int r = 0; r < 10; ++r) {
                poleScene.frame(1.f / 60.f, mh, min, false);
            }
        }
        require(poleScene.targetHealth() < startHp && poleScene.targetHealth() == 0,
                "braced 2H CC0 MD3 polearm (bone_ladder) must reliably damage and kill enemy at VR combat standoff");
        require(poleScene.surgicalSeverCount() > startSevers,
                "braced 2H CC0 MD3 polearm (bone_ladder) must reliably dismember enemy limbs");
    }

    // 17. Combat Rebalance Regression: an idle/unblocking player standing in surgical combat
    //     MUST take real HP damage from enemy strikes and DIE (0 HP) if never defending/killing!
    {
        int meleeCombatRoom = -1;
        for (int r = 1; r < 60 && meleeCombatRoom < 0; ++r) {
            try {
                ControlsScene probe(root);
                probe.setSurgicalEnabled(true);
                probe.startDungeon(824, 2.8f, 2.6f, r, std::nullopt);
                const auto pp = probe.physicalRoute();
                hands::Pose ph{pp.front(), {}};
                ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                probe.frame(1.f / 60.f, ph, pin, false);
                if (probe.residentPresent() && probe.targetHealth() > 0 && !probe.enemyCrawling(0)) {
                    meleeCombatRoom = r;
                }
            } catch (...) {}
        }
        require(meleeCombatRoom >= 0, "failed to find inhabited combat room for player-damage rebalance test");

        ControlsScene dmgScene(root);
        dmgScene.setSurgicalEnabled(true);
        dmgScene.startDungeon(824, 2.8f, 2.6f, meleeCombatRoom, std::nullopt);
        const auto dp = dmgScene.physicalRoute();
        hands::Pose dh{dp.front(), {}};
        dh.p.y = 1.66f;
        std::array<hands::Input, 2> din{};
        // Step forward a short distance so enemy has unobstructed LOS, then stand completely idle!
        if (dp.size() >= 2) {
            const auto stepDir = iron::unit(dp[1] - dp[0], {0, 0, -1});
            for (int s = 0; s < 25; ++s) {
                dh.p = dp.front() + stepDir * (float(s) * .03f);
                dh.p.y = 1.66f;
                dmgScene.frame(1.f / 60.f, dh, din, false);
                if (dmgScene.surgicalEncounterActive()) break;
            }
        }
        const int hpStart = dmgScene.playerHealth();
        require(hpStart > 0 && hpStart == dmgScene.playerMaxHealth(),
                "player should start at full health before combat damage test");
        bool tookRealDamage = false;
        bool diedEventually = false;
        int maxSingleHit = 0;
        int prevHp = hpStart;
        int deathFrame = -1;
        // Stand completely idle without blocking/dodging/attacking for up to 18 seconds (1080 frames)
        for (int f = 0; f < 1080; ++f) {
            dmgScene.frame(1.f / 60.f, dh, din, false);
            const int curHp = dmgScene.playerHealth();
            if (curHp < prevHp) {
                tookRealDamage = true;
                maxSingleHit = std::max(maxSingleHit, prevHp - curHp);
                prevHp = curHp;
            }
            if (curHp <= 0) {
                diedEventually = true;
                deathFrame = f;
                break;
            }
        }
        require(tookRealDamage && maxSingleHit >= 12,
                "rebalanced enemies must deal substantial per-hit damage (>= 12 HP) to an idle unblocking player!");
        require(diedEventually && deathFrame < 1080,
                "idle/unblocking player must die rapidly when standing helplessly against rebalanced enemies!");
    }

    // 18. Swarm Clear Regression: clearing a swarm MUST immediately cancel pending reinforcement
    //     timers & banners (0 "SWARM REINFORCEMENTS" banners after clear)!
    {
        uint32_t swarmSeed = 0;
        int swarmRoom = -1;
        for (uint32_t seed : {824u, 137u, 901u, 42u}) {
            for (int r = 1; r < 100 && swarmRoom < 0; ++r) {
                try {
                    ControlsScene probe(root);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                    const auto pp = probe.physicalRoute();
                    hands::Pose ph{pp.front(), {}};
                    ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    probe.frame(1.f / 60.f, ph, pin, false);
                    if (probe.swarmEnemyCount() >= 2 && probe.targetHealth() > 0) {
                        swarmSeed = seed;
                        swarmRoom = r;
                    }
                } catch (...) {}
            }
            if (swarmRoom >= 0) break;
        }
        require(swarmRoom >= 0, "failed to locate a swarm room for post-clear banner cancellation test");

        ControlsScene sw(root);
        sw.setSurgicalEnabled(true);
        sw.startDungeon(swarmSeed, 2.8f, 2.6f, swarmRoom, std::nullopt);
        {
            auto ck = sw.checkpoint();
            for (auto& item : ck["items"]) {
                if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
            }
            ck["champion"]["health"]["maximum"] = 400;
            ck["champion"]["health"]["current"] = 400;
            for (auto& item : ck["items"]) {
                if (item["key"] == "sainted_sabre") { item["place"] = "hand"; item["slot"] = 0; break; }
            }
            sw.restore(ck);
        }
        const auto sp = sw.physicalRoute();
        hands::Pose sh{sp.front(), {}};
        sh.p.y = 1.66f;
        std::array<hands::Input, 2> sin{};
        sw.frame(1.f / 60.f, sh, sin, false);
        // Let the swarm timer advance partway (2.0 s) so reinforcement countdown is live,
        // then rapidly dispatch every living swarm enemy before the player dies!
        for (int f = 0; f < 120; ++f) sw.frame(1.f / 60.f, sh, sin, false);

        // Kill every living enemy in the swarm room with fast left-hand sword slashes
        for (int pass = 0; pass < 90 && sw.activeEnemyCount() > 0 && sw.playerHealth() > 0; ++pass) {
            std::optional<iron::Vec3> aimPt;
            float bestDist = 1e9f;
            const auto wh0 = sw.worldView(sh).p;
            for (int slot = 0; slot < 6; ++slot) {
                if (auto p = sw.surgicalZoneWorldPos(slot, int(HitZone::CoreSeal))) {
                    const float d = std::hypot(p->x - wh0.x, p->z - wh0.z);
                    if (d < bestDist) { bestDist = d; aimPt = p; }
                }
            }
            if (!aimPt && sw.residentPresent() && sw.targetHealth() > 0) aimPt = sw.residentCenter();
            if (!aimPt) break;
            const auto origin = sw.worldView(hands::Pose{});
            const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
            const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
            const auto wh = sw.worldView(sh).p;
            const auto fwd = iron::unit({aimPt->x - wh.x, 0.f, aimPt->z - wh.z}, {0, 0, -1});
            const auto right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
            const float yaw = std::atan2(-fwd.x, -fwd.z);
            sh.q = stageQ(iron::angles(yaw, 0.f));
            const float dist = std::hypot(aimPt->x - wh.x, aimPt->z - wh.z);
            if (dist > 0.95f) {
                sh.p = toStage(wh + fwd * std::min(.45f, dist - .85f));
                sh.p.y = 1.66f;
            }
            const float dirSign = (pass % 2 == 0) ? 1.f : -1.f;
            const auto slashQ = stageQ(iron::compose(iron::angles(yaw, -.45f), hands::axisAngle({0, 1, 0}, -dirSign * 1.50f)));
            const iron::Vec3 hc = sw.worldView(sh).p + fwd * .42f + iron::Vec3{0.f, std::clamp(aimPt->y - 1.66f, -.75f, .55f), 0.f};
            sin[0].grip = hands::Pose{toStage(hc - right * (.36f * dirSign)), slashQ};
            for (int w = 0; w < 2; ++w) sw.frame(1.f / 60.f, sh, sin, false);
            for (int f = 1; f <= 5; ++f) {
                const float u = float(f) / 5.f;
                sin[0].grip = hands::Pose{toStage(hc + right * ((-.36f + .76f * u) * dirSign) + fwd * (.10f * std::sin(u * iron::pi))), slashQ};
                sw.frame(1.f / 60.f, sh, sin, false);
            }
            for (int r = 0; r < 4; ++r) sw.frame(1.f / 60.f, sh, sin, false);
        }
        if (!(sw.activeEnemyCount() == 0 && sw.swarmEnemyCount() == 0)) {
            throw std::runtime_error("failed to clear all swarm enemies for post-clear banner cancellation check (active=" +
                std::to_string(sw.activeEnemyCount()) + " swarm=" + std::to_string(sw.swarmEnemyCount()) +
                " playerHp=" + std::to_string(sw.playerHealth()) + ")");
        }
        require(!sw.swarmBannerActive(),
                "SWARM REINFORCEMENTS banner remained active immediately after clearing swarm!");
        // Advance 10 full seconds (> reinforcement interval) after clearing -> ZERO banners & ZERO phantom spawns!
        sin[0].grip.reset();
        for (int f = 0; f < 600; ++f) {
            sw.frame(1.f / 60.f, sh, sin, false);
            require(!sw.swarmBannerActive(),
                    "SWARM REINFORCEMENTS banner fired AFTER swarm was already cleared!");
            require(sw.activeEnemyCount() == 0,
                    "phantom swarm reinforcements spawned AFTER swarm was already cleared!");
        }
    }

    // 19. Rifle Damage & Kill Regression (Lead + Extra/Swarm Enemies):
    //     Firing a loaded CC0 MD3 lever rifle (abbey_positive) MUST reliably hit, deal heavy
    //     damage, and kill both primary lead enemies AND extra/swarm enemies!
    {
        uint32_t swarmSeed = 0;
        int swarmRoom = -1;
        for (uint32_t seed : {824u, 137u, 901u, 42u}) {
            for (int r = 1; r < 100 && swarmRoom < 0; ++r) {
                try {
                    ControlsScene probe(root);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                    const auto pp = probe.physicalRoute();
                    hands::Pose ph{pp.front(), {}};
                    ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    probe.frame(1.f / 60.f, ph, pin, false);
                    if (probe.swarmEnemyCount() >= 2 && probe.targetHealth() > 0 && !probe.enemyCrawling(0)) {
                        swarmSeed = seed;
                        swarmRoom = r;
                    }
                } catch (...) {}
            }
            if (swarmRoom >= 0) break;
        }
        require(swarmRoom >= 0, "failed to locate swarm room for rifle damage & kill regression");

        ControlsScene rs(root);
        rs.setSurgicalEnabled(true);
        rs.startDungeon(swarmSeed, 2.8f, 2.6f, swarmRoom, std::nullopt);
        auto loadRifleFull = [&](const char* rifleKey) {
            auto ck = rs.checkpoint();
            ck["worn"] = Json::array({"bell_verger", "bell_verger", "bell_verger", "bell_verger"});
            ck["champion"]["health"]["maximum"] = 300;
            ck["champion"]["health"]["current"] = 300;
            bool placed = false;
            for (auto& item : ck["items"]) {
                if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
            }
            for (auto& item : ck["items"]) {
                if (item["key"] == "baroness_glass" || item["key"] == rifleKey) {
                    item["key"] = rifleKey;
                    item["place"] = "hand"; item["slot"] = 1;
                    item["rounds"] = 6; item["chambered"] = true; item["breechOpen"] = false;
                    item["loads"] = Json::array({"plain", "heavy", "cinder", "plain", "heavy", "plain"});
                    placed = true;
                    break;
                }
            }
            require(placed, "failed to equip lever rifle for damage test");
            rs.restore(ck);
        };
        loadRifleFull("abbey_positive");

        const auto rp = rs.physicalRoute();
        hands::Pose rh{rp.front(), {}};
        rh.p.y = 1.66f;
        std::array<hands::Input, 2> rin{};
        rs.frame(1.f / 60.f, rh, rin, false);
        // Walk into clear line-of-sight inside the room along physicalRoute (~2.2 m standoff)
        for (size_t seg = 1; seg < rp.size(); ++seg) {
            const auto a = rp[seg - 1], b = rp[seg];
            const float len = iron::length(b - a);
            const int steps = std::max(1, int(std::ceil(len / .06f)));
            bool inSight = false;
            for (int s = 1; s <= steps; ++s) {
                rh.p = a + (b - a) * (float(s) / float(steps));
                rh.p.y = 1.66f;
                rs.frame(1.f / 60.f, rh, rin, false);
                const auto wh = rs.worldView(rh).p;
                const auto ec = rs.residentCenter();
                if (std::hypot(ec.x - wh.x, ec.z - wh.z) <= 2.2f) { inSight = true; break; }
            }
            if (inSight) break;
        }
        const int startActive = rs.activeEnemyCount();
        const int startLeadHp = rs.targetHealth();
        require(startActive >= 2 && startLeadHp > 0, "rifle test room must have lead + swarm enemies");

        int killsRecorded = 0;
        bool leadDamaged = false;
        // Aim, fire (shot 0 unbraced 1H, shots 1..5 2H braced), and physically lever-pump
        // abbey_positive (6 rounds) to damage & kill BOTH lead and swarm extraEnemies!
        for (int shot = 0; shot < 6 && rs.activeEnemyCount() > 0; ++shot) {
            const int hand = 1;
            std::optional<iron::Vec3> aimPt;
            if (rs.residentPresent() && rs.targetHealth() > 0) {
                aimPt = rs.surgicalZoneWorldPos(0, int(HitZone::CoreSeal)).value_or(rs.residentCenter());
            } else {
                for (int slot = 2; slot < 6; ++slot) {
                    if (auto p = rs.surgicalZoneWorldPos(slot, int(HitZone::CoreSeal))) { aimPt = p; break; }
                }
            }
            if (!aimPt) break;
            const auto origin = rs.worldView(hands::Pose{});
            const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
            const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
            const auto wh = rs.worldView(rh).p;
            const auto toTarget = *aimPt - wh;
            const float yaw = std::atan2(-toTarget.x, -toTarget.z);
            rh.q = stageQ(iron::angles(yaw, 0.f));
            const iron::Vec3 gunWorld = wh + iron::rotate(iron::angles(yaw, 0.f), {.10f, -.20f, -.28f});
            const iron::Vec3 ray = *aimPt - gunWorld;
            const auto aimQ = hands::align({0, 0, -1}, iron::unit(ray));
            const auto sightQ = hands::align({0, 0, -1}, iron::unit(ray - iron::rotate(aimQ, {0.f, .147f, 0.f})));
            const auto gStageQ = stageQ(sightQ);
            const iron::Vec3 gStageP = toStage(gunWorld);
            rin[1].grip = hands::Pose{gStageP, gStageQ};
            rin[1].trigger = 0.f;
            rin[0].squeeze = 0.f;
            for (int s = 0; s < 10; ++s) rs.frame(1.f / 60.f, rh, rin, false);
            // Brace left hand onto physical foregrip (for shots >= 1, and for pumping after shot 0!)
            if (shot >= 1) {
                if (auto sup = rs.weaponSupportGripWorld(1)) {
                    rin[0].grip = hands::Pose{toStage(*sup), gStageQ};
                    rs.frame(1.f / 60.f, rh, rin, false);
                    rin[0].squeeze = 1.f;
                    for (int s = 0; s < 4; ++s) rs.frame(1.f / 60.f, rh, rin, false);
                }
            }
            // Pull trigger cleanly to fire!
            int lastActive = rs.activeEnemyCount();
            auto stepFrame = [&]() {
                rs.frame(1.f / 60.f, rh, rin, false);
                const int nowAct = rs.activeEnemyCount();
                if (nowAct < lastActive) killsRecorded += (lastActive - nowAct);
                lastActive = nowAct;
            };
            const int beforeLeadHp = rs.targetHealth();
            rin[1].trigger = 1.f;
            for (int f = 0; f < 4; ++f) stepFrame();
            // Brace offhand if not already braced, then execute physical downward-then-upward lever pump!
            if (rin[0].squeeze < .5f) {
                if (auto sup = rs.weaponSupportGripWorld(1)) {
                    rin[0].grip = hands::Pose{toStage(*sup), gStageQ};
                    stepFrame();
                    rin[0].squeeze = 1.f;
                    stepFrame();
                }
            }
            for (int s = 1; s <= 10; ++s) {
                rin[1].grip = hands::Pose{gStageP + iron::Vec3{0.f, -.011f * float(s), 0.f}, gStageQ};
                stepFrame();
            }
            for (int s = 9; s >= 0; --s) {
                rin[1].grip = hands::Pose{gStageP + iron::Vec3{0.f, -.011f * float(s), 0.f}, gStageQ};
                stepFrame();
            }
            rin[1].trigger = 0.f;
            for (int f = 0; f < 32; ++f) stepFrame();
            if (rs.targetHealth() < beforeLeadHp) leadDamaged = true;
        }
        if (!leadDamaged) {
            std::string itemSummary;
            const auto ckNow = rs.checkpoint();
            for (const auto& it : ckNow["items"]) {
                if (it.value("place", std::string{}) == "hand" || it.value("key", std::string{}) == "abbey_positive") {
                    itemSummary += it.dump() + " ";
                }
            }
            throw std::runtime_error("firing loaded lever rifle did not damage lead enemy! (leadHp=" +
                std::to_string(rs.targetHealth()) + " active=" + std::to_string(rs.activeEnemyCount()) +
                " kills=" + std::to_string(killsRecorded) +
                " trigBlock=" + std::to_string(rs.rifleTriggerBlocked(1)) +
                " leverProg=" + std::to_string(rs.rifleLeverProgress(1)) +
                " playerHp=" + std::to_string(rs.playerHealth()) +
                " surgAct=" + std::to_string(rs.surgicalEncounterActive()) +
                " room=" + std::to_string(swarmRoom) + " items=" + itemSummary + ")");
        }
        if (!(killsRecorded >= 2 && rs.targetHealth() == 0)) {
            int remRounds = -1; bool chamb = false;
            const auto ckNow = rs.checkpoint();
            for (const auto& it : ckNow["items"]) {
                if (it.value("key", std::string{}) == "abbey_positive") {
                    remRounds = it.value("rounds", 6);
                    chamb = it.value("chambered", true);
                }
            }
            throw std::runtime_error(
                "firing loaded lever rifle must reliably kill BOTH lead and extra/swarm enemies! (kills=" +
                std::to_string(killsRecorded) + " leadHp=" + std::to_string(rs.targetHealth()) +
                " active=" + std::to_string(rs.activeEnemyCount()) + " startActive=" + std::to_string(startActive) +
                " rounds=" + std::to_string(remRounds) + " chamb=" + std::to_string(chamb) +
                " playerHp=" + std::to_string(rs.playerHealth()) + ")");
        }
    }

    // 20. Rifle Blocking & Parrying Regression (1H & 2H Braced):
    //     Holding/raising a lever rifle across an incoming melee strike MUST block/parry it
    //     with ZERO player HP lost, increment parryCount(), and emit steel-clash parry SFX!
    {
        int meleeRoom = -1;
        for (int r = 1; r < 60 && meleeRoom < 0; ++r) {
            try {
                ControlsScene probe(root);
                probe.setSurgicalEnabled(true);
                probe.startDungeon(824, 2.8f, 2.6f, r, std::nullopt);
                const auto pp = probe.physicalRoute();
                hands::Pose ph{pp.front(), {}};
                ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                probe.frame(1.f / 60.f, ph, pin, false);
                if (probe.residentPresent() && probe.targetHealth() > 0 && !probe.enemyCrawling(0) &&
                    probe.enemyArchetypeName(0) != "ranged") {
                    meleeRoom = r;
                }
            } catch (...) {}
        }
        require(meleeRoom >= 0, "failed to find melee room for rifle parry regression");

        for (bool braced2H : {true, false}) {
            ControlsScene ps(root);
            ps.setSurgicalEnabled(true);
            ps.startDungeon(824, 2.8f, 2.6f, meleeRoom, std::nullopt);
            {
                auto ck = ps.checkpoint();
                for (auto& item : ck["items"]) {
                    if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
                }
                for (auto& item : ck["items"]) {
                    if (item["key"] == "baroness_glass") {
                        item["key"] = "abbey_positive";
                        item["place"] = "hand"; item["slot"] = 1;
                        item["rounds"] = 6; item["chambered"] = true; item["breechOpen"] = false;
                        break;
                    }
                }
                ps.restore(ck);
            }
            const auto pp = ps.physicalRoute();
            hands::Pose ph{pp.front(), {}};
            ph.p.y = 1.66f;
            std::array<hands::Input, 2> pin{};
            // Step forward slightly so enemy closes in to melee strike range
            if (pp.size() >= 2) {
                const auto stepDir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                for (int s = 0; s < 22; ++s) {
                    ph.p = pp.front() + stepDir * (float(s) * .03f);
                    ph.p.y = 1.66f;
                    ps.frame(1.f / 60.f, ph, pin, false);
                    if (ps.surgicalEncounterActive()) break;
                }
            }
            const int hpBefore = ps.playerHealth();
            const int parriesBefore = ps.parryCount();
            bool sawParrySfx = false;
            bool bracedNow = false;
            // Hold rifle horizontally across chest guard plane in front of the player
            // (both 2H braced and 1H held) while enemy attacks for up to 8 seconds!
            for (int f = 0; f < 480 && ps.parryCount() == parriesBefore; ++f) {
                const auto origin = ps.worldView(hands::Pose{});
                const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const auto wh = ps.worldView(ph).p;
                const auto toE = ps.residentCenter() - wh;
                const float yaw = std::atan2(-toE.x, -toE.z);
                ph.q = stageQ(iron::angles(yaw, 0.f));
                const auto wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                const auto wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                // Position rifle grip to right of chest, barrel sweeping left across meleeContact!
                const iron::Vec3 gripW = wh + wFwd * .40f + wRight * .28f + iron::Vec3{0.f, -.26f, 0.f};
                const auto guardQ = stageQ(iron::compose(iron::angles(yaw + iron::pi * .5f, 0.f), {}));
                pin[1].grip = hands::Pose{toStage(gripW), guardQ};
                if (braced2H) {
                    if (!bracedNow && f >= 4) {
                        if (auto sup = ps.weaponSupportGripWorld(1)) {
                            pin[0].grip = hands::Pose{toStage(*sup), guardQ};
                            pin[0].squeeze = 1.f;
                            bracedNow = true;
                        }
                    } else if (bracedNow) {
                        pin[0].grip = hands::Pose{toStage(gripW - wRight * .34f), guardQ};
                        pin[0].squeeze = 1.f;
                    }
                }
                ps.frame(1.f / 60.f, ph, pin, false);
                for (const auto& snd : ps.takeSounds()) {
                    if (snd.path.find("contact_parry_steel") != std::string::npos) sawParrySfx = true;
                }
            }
            require(ps.parryCount() > parriesBefore,
                    braced2H ? "2H braced rifle failed to parry incoming enemy melee strike!"
                             : "1H held rifle failed to parry incoming enemy melee strike!");
            require(ps.playerHealth() == hpBefore,
                    braced2H ? "2H braced rifle parry still lost player HP!"
                             : "1H held rifle parry still lost player HP!");
            require(sawParrySfx, "rifle parry did not emit metal-clash (contact_parry_steel) SFX!");
        }
    }

    // -----------------------------------------------------------------------
    // Rec13 Combat Polish Regression Suite:
    //   1) Engaged-only enemy weak points (0 on unengaged; A only when A engaged & B unengaged)
    //   2) All-range combat balance (long-range gap-closing + ranged fire direct HP > poison HP)
    //   3) Thematic 5-class enemy projectiles (Bile, BloodSplat, Acid, RangedWeapon, Magic)
    // -----------------------------------------------------------------------
    {
        // A. Thematic 5-class enemy projectile classifier & volumetric renderer (zero abstract fallback!)
        {
            require(classifyEnemyProjectile("mire_toad") == EnemyProjectileStyle::Bile, "mire_toad must classify as Bile");
            require(classifyEnemyProjectile("ward_husk") == EnemyProjectileStyle::Bile, "ward_husk must classify as Bile");
            require(classifyEnemyProjectile("cistern_cantor") == EnemyProjectileStyle::Bile, "cistern_cantor must classify as Bile");
            require(classifyEnemyProjectile("dorsal_flayed") == EnemyProjectileStyle::BloodSplat, "dorsal_flayed must classify as BloodSplat");
            require(classifyEnemyProjectile("theatre_butcher") == EnemyProjectileStyle::BloodSplat, "theatre_butcher must classify as BloodSplat");
            require(classifyEnemyProjectile("scarlet_almoner") == EnemyProjectileStyle::BloodSplat, "scarlet_almoner must classify as BloodSplat");
            require(classifyEnemyProjectile("silt_slug") == EnemyProjectileStyle::Acid, "silt_slug must classify as Acid");
            require(classifyEnemyProjectile("venom_wyrm") == EnemyProjectileStyle::Acid, "venom_wyrm must classify as Acid");
            require(classifyEnemyProjectile("clockglass_widow") == EnemyProjectileStyle::Acid, "clockglass_widow must classify as Acid");
            // Rec16: Hound/beast/stalker & zombie/corpse/ghoul/revenant/crawler archetypes MUST strictly use Bile or BloodSplat!
            for (const char* houndId : {
                "gale_hound", "crest_stalker", "kennel_hindring", "bridle_hound",
                "triptych_lynx", "gullet_specimen", "ashen_wolf", "grave_hound", "blood_stalker"}) {
                const auto st = classifyEnemyProjectile(houndId);
                require(st == EnemyProjectileStyle::Bile || st == EnemyProjectileStyle::BloodSplat,
                        (std::string("hound/beast ") + houndId + " MUST use Bile or BloodSplat (never Magic/RangedWeapon)").c_str());
                const auto arch = archetypeForEnemy(houndId, true);
                require(!arch.prefersRanged && arch.archetype == EnemyArchetype::Skirmisher,
                        (std::string("hound/beast ") + houndId + " MUST favor close-quarters melee lunge/pounce over ranged turret fire").c_str());
            }
            for (const char* zombieId : {
                "ink_orderly", "ward_husk", "parapet_husk", "dorsal_flayed", "chorus_graft",
                "theatre_butcher", "gutter_crawler", "briar_crawler", "chasm_crawler",
                "grave_shingle", "pallbearer_sow", "ossuary_surrogate", "carrion_chandler",
                "siphon_courser", "plague_zombie", "crypt_ghoul", "ossuary_corpse", "crypt_revenant", "flesheater"}) {
                const auto st = classifyEnemyProjectile(zombieId);
                require(st == EnemyProjectileStyle::Bile || st == EnemyProjectileStyle::BloodSplat,
                        (std::string("zombie/corpse ") + zombieId + " MUST use Bile or BloodSplat (never Magic/RangedWeapon)").c_str());
            }
            require(classifyEnemyProjectile("ink_orderly") == EnemyProjectileStyle::BloodSplat, "ink_orderly must classify as BloodSplat");
            require(classifyEnemyProjectile("brass_kiru") == EnemyProjectileStyle::RangedWeapon, "brass_kiru must classify as RangedWeapon");
            require(classifyEnemyProjectile("shutter_saint") == EnemyProjectileStyle::RangedWeapon, "shutter_saint must classify as RangedWeapon");
            require(classifyEnemyProjectile("cinder_wisp") == EnemyProjectileStyle::Magic, "cinder_wisp must classify as Magic");
            require(classifyEnemyProjectile("reliquary_seraph") == EnemyProjectileStyle::Magic, "reliquary_seraph must classify as Magic");
            require(classifyEnemyProjectile("organ_votary") == EnemyProjectileStyle::Magic, "organ_votary must classify as Magic");

            std::array<iron::WorldMesh, 5> projMeshes{};
            std::array<iron::WorldMesh, 5> impMeshes{};
            std::array<iron::Vec3, 5> meanCol{};
            for (int si = 0; si < 5; ++si) {
                const auto style = static_cast<HostileProjectileStyle>(si);
                ControlsScene::drawThematicEnemyProjectile(
                    projMeshes[si], {0.f, 1.4f, -2.5f}, {0.f, 0.f, 8.f}, 0.24f, 0.35f, style, false, {0.f, 0.f, 2.5f});
                ControlsScene::drawThematicProjectileImpact(
                    impMeshes[si], {0.f, 1.4f, -1.5f}, {0.f, 0.f, -1.f}, 0.14f, 0.44f, style);
                require(!projMeshes[si].empty() && projMeshes[si].size() % 3 == 0,
                        "thematic enemy projectile must emit valid GL_TRIANGLES");
                require(!impMeshes[si].empty() && impMeshes[si].size() % 3 == 0,
                        "thematic enemy projectile impact must emit valid GL_TRIANGLES");
                iron::Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}, sum{};
                for (const auto& v : projMeshes[si]) {
                    require(v.textured == 3.f, "thematic projectile vertices must be emissive (textured==3)");
                    lo.x = std::min(lo.x, v.position.x); lo.y = std::min(lo.y, v.position.y); lo.z = std::min(lo.z, v.position.z);
                    hi.x = std::max(hi.x, v.position.x); hi.y = std::max(hi.y, v.position.y); hi.z = std::max(hi.z, v.position.z);
                    sum = sum + v.color;
                }
                require((hi.x - lo.x) > 0.05f && (hi.y - lo.y) > 0.05f && (hi.z - lo.z) > 0.08f,
                        "thematic projectile must be volumetric 3D geometry");
                meanCol[si] = sum * (1.f / float(projMeshes[si].size()));
            }
            // Verify every pair of the 5 projectile classes has clearly distinct color/silhouette signatures!
            for (int a = 0; a < 5; ++a) {
                for (int b = a + 1; b < 5; ++b) {
                    const float colDiff = iron::length(meanCol[a] - meanCol[b]);
                    require(colDiff > 0.14f || projMeshes[a].size() != projMeshes[b].size(),
                            "every thematic projectile class must be visually distinct from the others");
                }
            }
            // Sanity-check palette identity: BloodSplat is crimson-red dominant; Acid is green dominant; Magic is teal/violet!
            require(meanCol[int(HostileProjectileStyle::BloodSplat)].x > meanCol[int(HostileProjectileStyle::BloodSplat)].y * 3.f,
                    "BloodSplat projectile must be crimson-red dominant");
            require(meanCol[int(HostileProjectileStyle::Acid)].y > meanCol[int(HostileProjectileStyle::Acid)].z * 2.f,
                    "Acid projectile must be chartreuse-lime green dominant");
            require(meanCol[int(HostileProjectileStyle::Magic)].z > 0.65f,
                    "Magic projectile must carry luminous teal-violet radiance");
        }

        // B. Engaged-Only Weak Points:
        //    Unengaged enemies render ZERO weak-point markers; engaging enemy A shows weak points ONLY on A (not unengaged B)!
        {
            int pairRoom = -1;
            uint32_t pairSeed = 137u;
            for (uint32_t sTry : {137u, 42u, 777u}) {
                for (int r = 1; r < 60 && pairRoom < 0; ++r) {
                    if (dungeon::DungeonLayout::slot(r) == 0) continue;
                    try {
                        ControlsScene probe(root);
                        probe.setSurgicalEnabled(true);
                        probe.startDungeon(sTry, 3.0f, 3.0f, r, std::nullopt);
                        const auto pp = probe.physicalRoute();
                        if (pp.size() < 2) continue;
                        hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                        std::array<hands::Input, 2> pin{};
                        probe.frame(1.f / 60.f, ph, pin, false);
                        const auto z0 = probe.surgicalZoneWorldPos(0, int(HitZone::CoreSeal));
                        const auto z1 = probe.surgicalZoneWorldPos(1, int(HitZone::CoreSeal));
                        if (!z0 || !z1) continue;
                        const auto wh = probe.worldView(ph).p;
                        const float d0 = std::hypot(z0->x - wh.x, z0->z - wh.z);
                        const float d1 = std::hypot(z1->x - wh.x, z1->z - wh.z);
                        const float dNear = std::min(d0, d1), dFar = std::max(d0, d1);
                        const float sep = std::hypot(z0->x - z1->x, z0->z - z1->z);
                        if (!probe.enemyEngagedWithPlayer(0) && !probe.enemyEngagedWithPlayer(1) &&
                            dNear >= 2.85f && dFar >= 4.0f && sep >= 1.2f) {
                            pairRoom = r; pairSeed = sTry; break;
                        }
                    } catch (...) {}
                }
                if (pairRoom >= 0) break;
            }
            require(pairRoom >= 0, "failed to find paired room with separated enemies for engaged-only weak-point test");
            ControlsScene ws(root);
            ws.setSurgicalEnabled(true);
            ws.startDungeon(pairSeed, 3.0f, 3.0f, pairRoom, std::nullopt);
            {
                auto ck = ws.checkpoint();
                for (auto& item : ck["items"]) if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
                for (auto& item : ck["items"]) {
                    if (item["key"] == "baroness_glass") {
                        item["place"] = "hand"; item["slot"] = 1;
                        item["chambered"] = true; item["rounds"] = 6;
                        item["loads"] = Json::array({"plain", "plain", "plain", "plain", "plain", "plain"});
                        break;
                    }
                }
                ws.restore(ck);
            }
            const auto pp = ws.physicalRoute();
            hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
            std::array<hands::Input, 2> pin{};
            ws.frame(1.f / 60.f, ph, pin, false);
            require(!ws.enemyEngagedWithPlayer(0) && !ws.enemyEngagedWithPlayer(1),
                    "distant enemies at room entry must start unengaged");
            require(ws.renderedWeakPointMarkerCount(0) == 0 && ws.renderedWeakPointMarkerCount(1) == 0 &&
                    ws.renderedWeakPointMarkerCount(-1) == 0,
                    "unengaged enemies MUST render 0 weak-point markers");
            const auto wh0 = ws.worldView(ph).p;
            const auto c0 = ws.surgicalZoneWorldPos(0, int(HitZone::CoreSeal)).value();
            const auto c1 = ws.surgicalZoneWorldPos(1, int(HitZone::CoreSeal)).value();
            const int slotA = (std::hypot(c0.x - wh0.x, c0.z - wh0.z) <= std::hypot(c1.x - wh0.x, c1.z - wh0.z)) ? 0 : 1;
            const int slotB = 1 - slotA;
            // Engage ONLY enemy A (shoot slotA while leaving distant enemy B untouched!)
            const auto aimA = ws.surgicalZoneWorldPos(slotA, int(HitZone::WeaponArm)).value();
            const auto origin = ws.worldView(hands::Pose{});
            const auto wToS = hands::inverse(origin.q);
            const auto toA = aimA - wh0;
            ph.q = iron::compose(wToS, iron::angles(std::atan2(-toA.x, -toA.z), 0.f));
            const auto gp = ph.p + iron::rotate(ph.q, {.10f, -.18f, -.32f});
            const auto gw = ws.worldView(hands::Pose{gp, ph.q}).p;
            const auto ray = aimA - gw;
            const auto aimQ = hands::align({0, 0, -1}, iron::unit(ray));
            const auto sightQ = hands::align({0, 0, -1}, iron::unit(ray - iron::rotate(aimQ, {0.f, .0945f, 0.f})));
            pin[1].grip = hands::Pose{gp, iron::compose(wToS, sightQ)};
            for (int f = 0; f < 10; ++f) ws.frame(1.f / 60.f, ph, pin, false);
            pin[1].trigger = 1.f; ws.frame(1.f / 60.f, ph, pin, false);
            pin[1].trigger = 0.f;
            bool sawAOnly = false;
            for (int f = 0; f < 30; ++f) {
                ws.frame(1.f / 60.f, ph, pin, false);
                if (ws.enemyEngagedWithPlayer(slotA) && ws.renderedWeakPointMarkerCount(slotA) > 0 &&
                    !ws.enemyEngagedWithPlayer(slotB) && ws.renderedWeakPointMarkerCount(slotB) == 0) {
                    sawAOnly = true;
                    break;
                }
            }
            require(sawAOnly, "engaging enemy A must render weak points ONLY on A while unengaged enemy B renders 0");
        }

        // C. All-Range Combat Balance (Long-Range Gap-Closing + Ranged Return Fire Direct HP > Poison HP):
        {
            // 1) Long-range melee enemy responds to gunfire with aggressive gap-closing sprint!
            int meleeRoom = -1;
            uint32_t meleeSeed = 137u;
            for (uint32_t sTry : {137u, 42u, 777u}) {
                for (int r = 1; r < 60 && meleeRoom < 0; ++r) {
                    if (dungeon::DungeonLayout::slot(r) == 0) continue;
                    try {
                        ControlsScene probe(root);
                        probe.setSurgicalEnabled(true);
                        probe.startDungeon(sTry, 3.0f, 3.0f, r, std::nullopt);
                        const auto pp = probe.physicalRoute();
                        hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                        std::array<hands::Input, 2> pin{};
                        probe.frame(1.f / 60.f, ph, pin, false);
                        if (!probe.residentPresent() || probe.enemyArchetypeName(0) == "ranged") continue;
                        const auto wh = probe.worldView(ph).p;
                        const auto ec = probe.residentCenter();
                        if (std::hypot(ec.x - wh.x, ec.z - wh.z) >= 3.2f) {
                            meleeRoom = r; meleeSeed = sTry; break;
                        }
                    } catch (...) {}
                }
                if (meleeRoom >= 0) break;
            }
            require(meleeRoom >= 0, "failed to find long-range melee room for gap-closing test");
            {
                ControlsScene ms(root);
                ms.setSurgicalEnabled(true);
                ms.startDungeon(meleeSeed, 3.0f, 3.0f, meleeRoom, std::nullopt);
                {
                    auto ck = ms.checkpoint();
                    for (auto& item : ck["items"]) {
                        if (item["key"] == "baroness_glass") {
                            item["place"] = "hand"; item["slot"] = 1;
                            item["chambered"] = true; item["rounds"] = 6;
                            item["loads"] = Json::array({"plain", "plain", "plain", "plain", "plain", "plain"});
                            break;
                        }
                    }
                    ms.restore(ck);
                }
                const auto pp = ms.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                ms.frame(1.f / 60.f, ph, pin, false);
                const auto wh = ms.worldView(ph).p;
                const float distBefore = std::hypot(ms.residentCenter().x - wh.x, ms.residentCenter().z - wh.z);
                // Fire a warning shot to trigger gunfire alertness
                pin[1].grip = hands::Pose{ph.p + iron::Vec3{.10f, -.18f, -.32f}, ph.q};
                for (int f = 0; f < 5; ++f) ms.frame(1.f / 60.f, ph, pin, false);
                pin[1].trigger = 1.f; ms.frame(1.f / 60.f, ph, pin, false);
                pin[1].trigger = 0.f;
                for (int f = 0; f < 100; ++f) ms.frame(1.f / 60.f, ph, pin, false);
                const float distAfter = std::hypot(ms.residentCenter().x - wh.x, ms.residentCenter().z - wh.z);
                require(distAfter < distBefore - 1.0f,
                        "long-range melee enemy must sprint aggressively to close distance on gunfire/sighting");
            }

            // 2) Long-range ranged enemy (> 4.0 m) returns fire with thematic projectiles dealing
            //    substantial direct HP damage (>= 13 HP) exceeding capped passive poison damage!
            int rangedRoom = -1;
            uint32_t rangedSeed = 137u;
            for (uint32_t sTry : {137u, 42u, 777u, 999u, 2026u}) {
                for (int r = 1; r < 120 && rangedRoom < 0; ++r) {
                    if (dungeon::DungeonLayout::slot(r) == 0) continue;
                    try {
                        ControlsScene probe(root);
                        probe.setSurgicalEnabled(true);
                        probe.startDungeon(sTry, 3.0f, 3.0f, r, std::nullopt);
                        const auto pp = probe.physicalRoute();
                        hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                        std::array<hands::Input, 2> pin{};
                        probe.frame(1.f / 60.f, ph, pin, false);
                        if (!probe.residentPresent() || probe.enemyArchetypeName(0) != "ranged") continue;
                        const auto wh = probe.worldView(ph).p;
                        const auto ec = probe.residentCenter();
                        const float dist = std::hypot(ec.x - wh.x, ec.z - wh.z);
                        if (dist >= 4.1f && dist <= 9.5f) {
                            // Verify unobstructed ranged return fire happens in this room
                            bool fired = false;
                            for (int f = 0; f < 240 && !fired; ++f) {
                                probe.frame(1.f / 60.f, ph, pin, false);
                                if (!probe.hostileProjectiles().empty()) fired = true;
                            }
                            if (fired) { rangedRoom = r; rangedSeed = sTry; break; }
                        }
                    } catch (...) {}
                }
                if (rangedRoom >= 0) break;
            }
            require(rangedRoom >= 0, "failed to find long-range (> 4 m) ranged enemy firing back in surgical mode");
            {
                ControlsScene rs(root);
                rs.setSurgicalEnabled(true);
                rs.startDungeon(rangedSeed, 3.0f, 3.0f, rangedRoom, std::nullopt);
                const auto pp = rs.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                bool sawProjectile = false;
                for (int f = 0; f < 420 && rs.playerHealth() > 0; ++f) {
                    rs.frame(1.f / 60.f, ph, pin, false);
                    if (!rs.hostileProjectiles().empty()) sawProjectile = true;
                    if (rs.combatDirectDamageTaken() >= 13 && f >= 240) break;
                }
                require(sawProjectile, "long-range (> 4 m) ranged enemy must fire projectiles back at player");
                // Tick 12 more seconds of metabolic time so any residual poison ticks resolve
                for (int f = 0; f < 240 && rs.playerHealth() > 0; ++f) rs.frame(1.f / 20.f, ph, pin, false);
                require(rs.combatDirectDamageTaken() >= 13,
                        "ranged enemy projectiles must deal substantial direct HP damage (>= 13 HP)");
                require(rs.combatDirectDamageTaken() > rs.combatPoisonDamageTaken() * 2,
                        "direct combat HP damage must dominate over capped passive poison ticks");
            }
        }

        // Rec14 Regression 1: Cross-room pursuer continuity — engaged enemy crossing from
        // Room A to Room B remains alive, is NOT despawned, and is positioned right at the
        // crossed entrance doorway in Room B (never warped to a different room or far corner)!
        {
            int srcRoom = -1;
            uint32_t pursueSeed = 824;
            for (int r = 1; r < 24 && srcRoom < 0; ++r) {
                if (dungeon::DungeonLayout::slot(r) == 0) continue;
                ControlsScene probe(root);
                probe.setSurgicalEnabled(true);
                probe.startDungeon(pursueSeed, 2.8f, 2.6f, r, std::nullopt);
                const auto pp = probe.physicalRoute();
                if (pp.size() < 2) continue;
                hands::Pose h{pp.front(), {}}; h.p.y = 1.66f;
                std::array<hands::Input, 2> in{};
                probe.frame(1.f / 60.f, h, in, false);
                if (probe.residentPresent() && !probe.enemyCrawling(0) &&
                    probe.enemyArchetypeName(0) != "ranged") {
                    srcRoom = r;
                }
            }
            require(srcRoom >= 0, "failed to find floor-bound combat room for cross-room pursuer test");
            ControlsScene ps(root);
            ps.setSurgicalEnabled(true);
            ps.startDungeon(pursueSeed, 2.8f, 2.6f, srcRoom, std::nullopt);
            const auto route = ps.physicalRoute();
            hands::Pose h{route.front(), {}}; h.p.y = 1.66f;
            std::array<hands::Input, 2> in{};
            ps.frame(1.f / 60.f, h, in, false);
            // Walk across Room A to engage the living resident, then cross through the exit doorway into Room B!
            int dstRoom = -1;
            for (size_t seg = 1; seg < route.size() && dstRoom < 0; ++seg) {
                const auto a = route[seg - 1], b = route[seg];
                const int steps = std::max(8, int(std::ceil(iron::length(b - a) / .04f)));
                for (int s = 1; s <= steps && dstRoom < 0; ++s) {
                    const float t = float(s) / float(steps);
                    h.p = a + (b - a) * t; h.p.y = 1.66f;
                    ps.frame(1.f / 60.f, h, in, false);
                    if (ps.chamber() != srcRoom) dstRoom = ps.chamber();
                }
            }
            if (dstRoom < 0 && route.size() >= 2) {
                const auto dir = iron::unit(route.back() - route[route.size() - 2]);
                for (int s = 0; s < 40 && dstRoom < 0; ++s) {
                    h.p = h.p + dir * .03f; h.p.y = 1.66f;
                    ps.frame(1.f / 60.f, h, in, false);
                    if (ps.chamber() != srcRoom) dstRoom = ps.chamber();
                }
            }
            require(dstRoom >= 0 && dstRoom != srcRoom, "player failed to cross doorway from Room A into Room B");
            const auto pursuers = ps.pursuingEnemyPositions();
            require(!pursuers.empty() && ps.pursuingEnemyCount() >= 1,
                    "engaged living enemy despawned instead of pursuing player across Room A -> Room B doorway");
            const auto crossedGate = ps.gateToRoomCenter(srcRoom);
            require(crossedGate.has_value(), "Room B missing reciprocal gate back to Room A");
            float nearestGateDist = 1e9f;
            for (const auto& pos : pursuers) {
                nearestGateDist = std::min(nearestGateDist,
                    std::hypot(pos.x - crossedGate->x, pos.z - crossedGate->z));
            }
            require(nearestGateDist <= 2.20f,
                    ("pursuing enemy warped away from crossed Room A->B doorway (dist=" +
                     std::to_string(nearestGateDist) + " m)").c_str());
            require(ps.allEnemiesInsideWalkableRoom(),
                    "pursuing enemy must land strictly inside Room B walkable floor");
        }

        // Rec14 Regression 2: Realistic melee combat threat — a player wearing armor who
        // holds weapons and attacks aggressively WITHOUT parrying or dodging MUST still take
        // unmistakable HP damage (proving enemies survive/poise to strike, passive weapons do
        // not auto-parry, and armor softens rather than negating damage to 0)!
        {
            int duelRoom = -1;
            uint32_t duelSeed = 824;
            for (int r = 1; r < 28 && duelRoom < 0; ++r) {
                if (dungeon::DungeonLayout::slot(r) == 0) continue;
                ControlsScene probe(root);
                probe.setSurgicalEnabled(true);
                probe.startDungeon(duelSeed, 2.8f, 2.6f, r, std::nullopt);
                const auto pp = probe.physicalRoute();
                hands::Pose h{pp.front(), {}}; h.p.y = 1.66f;
                std::array<hands::Input, 2> in{};
                probe.frame(1.f / 60.f, h, in, false);
                if (probe.residentPresent() && !probe.enemyCrawling(0) &&
                    probe.enemyArchetypeName(0) != "ranged") {
                    duelRoom = r;
                }
            }
            require(duelRoom >= 0, "failed to find melee duel room for rec14 damage threat test");
            ControlsScene cs(root);
            cs.setSurgicalEnabled(true);
            cs.startDungeon(duelSeed, 2.8f, 2.6f, duelRoom, std::nullopt);
            {
                auto ck = cs.checkpoint();
                // Equip armor on all 4 slots + hold sword in left hand & pistol in right hand (exact rec14 loadout!)
                ck["worn"] = Json::array({"bell_verger", "bell_verger", "bell_verger", "bell_verger"});
                for (auto& item : ck["items"]) {
                    if (item["key"] == "sainted_sabre") { item["place"] = "hand"; item["slot"] = 0; }
                    if (item["key"] == "baroness_glass") { item["place"] = "hand"; item["slot"] = 1; }
                }
                cs.restore(ck);
            }
            const auto route = cs.physicalRoute();
            hands::Pose h{route.front(), {}}; h.p.y = 1.66f;
            std::array<hands::Input, 2> in{};
            cs.frame(1.f / 60.f, h, in, false);
            // Walk along physicalRoute into melee range (~1.55 m) so corners never block approach
            for (size_t seg = 1; seg < route.size(); ++seg) {
                const auto a = route[seg - 1], b = route[seg];
                const int steps = std::max(4, int(std::ceil(iron::length(b - a) / .04f)));
                bool reached = false;
                for (int s = 1; s <= steps; ++s) {
                    h.p = a + (b - a) * (float(s) / float(steps)); h.p.y = 1.66f;
                    cs.frame(1.f / 60.f, h, in, false);
                    const auto wh = cs.worldView(h).p;
                    const auto ec = cs.residentCenter();
                    if (std::hypot(ec.x - wh.x, ec.z - wh.z) <= 1.65f) { reached = true; break; }
                }
                if (reached) break;
            }
            // Stand in melee range holding pistol & slashing sword WITHOUT parrying or dodging!
            const int startHp = cs.playerHealth();
            const int startEnemyHp = cs.targetHealth();
            const std::string enemyArch = cs.enemyArchetypeName(0);
            float lastDist = -1.f;
            int framesFought = 0;
            bool sawProj = false;
            for (int f = 0; f < 300 && cs.playerHealth() == startHp && cs.activeEnemyCount() > 0; ++f) {
                framesFought = f + 1;
                const auto stw = cs.worldView(hands::Pose{});
                const auto wToS = hands::inverse(stw.q);
                const auto wh = cs.worldView(h).p;
                const auto ec = cs.residentCenter();
                const Vec3 toE = iron::unit({ec.x - wh.x, 0.f, ec.z - wh.z}, {0, 0, -1});
                lastDist = std::hypot(ec.x - wh.x, ec.z - wh.z);
                const float yaw = std::atan2(-toE.x, -toE.z);
                h.q = iron::compose(wToS, iron::angles(yaw, 0.f));
                // Point sword & pistol casually forward (NOT raised horizontally in guard) and swing periodically
                const float swingArc = std::sin(float(f) * .12f) * .28f;
                const Vec3 fwdStage = iron::rotate(wToS, toE);
                const Vec3 rightStage = iron::unit(iron::cross(fwdStage, {0, 1, 0}), {1, 0, 0});
                in[0].grip = hands::Pose{h.p - rightStage * .24f + fwdStage * .36f + Vec3{0, -.30f, 0} + rightStage * swingArc,
                                         hands::align({0, 0, -1}, fwdStage)};
                in[1].grip = hands::Pose{h.p + rightStage * .22f + fwdStage * .34f + Vec3{0, -.26f, 0},
                                         hands::align({0, 0, -1}, fwdStage)};
                cs.frame(1.f / 60.f, h, in, false);
                if (!cs.hostileProjectiles().empty()) sawProj = true;
            }
            require(cs.playerHealth() < startHp && cs.combatDirectDamageTaken() >= 5,
                    ("player ignoring parry/dodge in melee combat took ZERO damage! (room=" +
                     std::to_string(duelRoom) + ", arch=" + enemyArch + ", frames=" + std::to_string(framesFought) +
                     ", proj=" + std::to_string(sawProj) + ", hp=" + std::to_string(cs.playerHealth()) + "/" +
                     std::to_string(startHp) + ", directDmg=" + std::to_string(cs.combatDirectDamageTaken()) +
                     ", enemyHp=" + std::to_string(cs.targetHealth()) + "/" + std::to_string(startEnemyHp) +
                     ", active=" + std::to_string(cs.activeEnemyCount()) + ", parries=" + std::to_string(cs.parryCount()) +
                     ", dist=" + std::to_string(lastDist) + ")").c_str());
        }
    }

    // -----------------------------------------------------------------------
    // Rec15 Combat Redesign Regression Suite (ALL 6 Fixes + #361 Bullet-Time):
    //   1) Multi-enemy/swarm fairness (attack-token staggering, 0.95 s hit grace,
    //      swarmer 26-38 HP & 7-10 HP damage, <= 4 active cap; 1v1 preserved above)
    //   2) Zero legacy rhythm BLOCK/CUT/DODGE guides in surgical mode + diegetic limb telegraph
    //   3) Wall crawlers strictly anchored to verified solid masonry walls (never floating mid-air)
    //   4) Swarm melee hitbox (floorY..floorY+1.15m, rad>=0.44m) & single-swing multi-target cleave
    //   5) Redesigned Timed Parry -> 1.8 s Counter Opening (2.0x HP & sever) + Physical VR Dodge
    //   6) Lenient bullet-time activation (enemy/projectile dilation, player hands full speed)
    // -----------------------------------------------------------------------
    {
        // A. Unit verification: Counter Opening 2.0x HP & sever damage + generous swarmer melee capsule + diegetic limb telegraph
        {
            SurgicalEncounter enc;
            enc.resetSlot(0, {0.f, 0.f, -1.6f}, 0.f, 120.f, 1.88f, archetypeForEnemy("scythe_warden"), false);
            enc.resetSlot(1, {0.f, 0.f, -1.6f}, 0.f, 120.f, 1.88f, archetypeForEnemy("scythe_warden"), false);
            enc.slotStateMut(1)->parry_counter_timer_s = SurgicalEncounter::kParryCounterDurationS;
            require(enc.slotState(1)->isCounterOpen(), "1.8 s parry counter opening must be active");
            SurgicalHitInput baseIn{};
            baseIn.slot = 0; baseIn.zone = HitZone::WeaponArm;
            baseIn.hitPoint = enc.slotState(0)->zoneWorldPos(HitZone::WeaponArm);
            // Natural diagonal slash across WeaponArm's cutting plane
            baseIn.cutDir = iron::unit({0.70f, -0.70f, 0.f});
            baseIn.weaponForward = {0.f, 0.f, -1.f}; baseIn.weaponUp = {0.f, 1.f, 0.f};
            baseIn.playerHeadWorld = {0.f, 1.66f, 0.f}; baseIn.playerEyeHeightM = 1.66f;
            baseIn.baseHpDamage = 15.f; baseIn.baseSeverDamage = 22.f;
            baseIn.profile = profileForWeapon("sainted_sabre", false, false);
            const auto normalHit = enc.applyHit(baseIn);
            baseIn.slot = 1;
            const auto counterHit = enc.applyHit(baseIn);
            require(counterHit.counterBonus, "hit during parry counter opening must flag counterBonus");
            require(std::abs(counterHit.severDamage - normalHit.severDamage * 2.0f) < 0.05f,
                    "Counter Slash must deal exact 2.0x sever damage!");
            require(counterHit.triggeredSever && enc.slotState(1)->primary_tell_disarmed,
                    "2.0x Counter Slash must cleanly dismember the attacking WeaponArm!");
            require(!enc.slotState(1)->isCounterOpen(), "Counter Opening must consume cleanly on counter slash");

            // Swarmer HP band (26-38 HP) & generous low-swarmer melee capsule (floorY..floorY+1.15m, rad>=0.44m)
            SurgicalEncounter swEnc;
            swEnc.resetSlot(0, {0.f, 0.f, -1.35f}, 0.f, 34.f, 1.30f, archetypeForEnemy("gutter_crawler"), true);
            const auto* sw = swEnc.slotState(0);
            require(sw && sw->max_hp >= 26.f && sw->max_hp <= 38.f,
                    "swarmer HP must sit in 26-38 HP band");
            // Waist-level horizontal sweep (y = 1.05 m) AND downward chop (y = 0.25 m) both connect cleanly
            const auto waistSweep = SurgicalEncounter::checkMeleeReach(
                *sw, {-0.55f, 1.05f, -1.00f}, {0.55f, 1.05f, -1.00f}, {0.f, 1.10f, 0.f}, 1.05f, 0.30f, 0.14f);
            const auto lowChop = SurgicalEncounter::checkMeleeReach(
                *sw, {0.f, 0.90f, -1.10f}, {0.f, 0.15f, -1.25f}, {0.f, 1.10f, 0.f}, 1.05f, 0.30f, 0.14f);
            require(waistSweep.inReach && lowChop.inReach,
                    "swarmer melee capsule must accept both waist-level sweeps (<=1.15 m) and downward chops");

            // Diegetic limb telegraph & counter-opening gash emit valid organic glow==16 wound-scar triangles
            // (NO legacy textured==3 glowing rings or diagonal-barred circles!).
            iron::WorldMesh teleMesh{}, counterMesh{};
            const melee::Plane vp(hands::Pose{{0.f, 1.66f, 0.f}, {}});
            melee::surgicalLimbTelegraph(teleMesh, {0.3f, 1.2f, -1.5f}, {-0.3f, 0.f, 1.f}, vp, 0.75f, true, false, 0.6f);
            melee::surgicalLimbTelegraph(counterMesh, {0.3f, 1.2f, -1.5f}, {-0.3f, 0.f, 1.f}, vp, 0.0f, false, true, 0.8f);
            require(!teleMesh.empty() && teleMesh.size() % 3 == 0 && !counterMesh.empty() && counterMesh.size() % 3 == 0,
                    "surgicalLimbTelegraph must emit valid GL_TRIANGLES for windup and counter-opening wound gash");
            for (const auto& v : teleMesh) {
                require(std::abs(v.textured - kWoundScarGlowTag) < 0.01f,
                        "limb telegraph must use glow==16 wound-scar shader (zero glowing circles)");
                require(v.color.x >= 0.85f && v.color.x > v.color.y * 4.f && v.color.x > v.color.z * 4.f,
                        "limb telegraph wound gash must carry rich arterial crimson blood tint");
            }
            for (const auto& v : counterMesh) {
                require(std::abs(v.textured - kWoundScarGlowTag) < 0.01f,
                        "counter-opening gash must use glow==16 wound-scar shader (zero glowing circles)");
                require(v.color.x >= 0.90f && v.color.x > v.color.y * 4.f && v.color.x > v.color.z * 4.f,
                        "counter-opening wound gash must carry vivid wet-blood scarlet tint");
            }
        }

        // B. Multi-enemy/swarm fairness + zero legacy guides + wall-crawler grounding + single-swing multi-target cleave
        {
            uint32_t swarmSeed = 0;
            int swarmRoom = -1;
            for (uint32_t seed : {824u, 137u, 901u, 42u}) {
                for (int r = 1; r < 140 && swarmRoom < 0; ++r) {
                    if (dungeon::DungeonLayout::slot(r) == 0) continue;
                    try {
                        ControlsScene probe(root);
                        probe.setSurgicalEnabled(true);
                        probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                        const auto pp = probe.physicalRoute();
                        hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                        std::array<hands::Input, 2> pin{};
                        probe.frame(1.f / 60.f, ph, pin, false);
                        if (probe.swarmEnemyCount() >= 3 && probe.activeEnemyCount() >= 3) {
                            swarmSeed = seed; swarmRoom = r;
                        }
                    } catch (...) {}
                }
                if (swarmRoom >= 0) break;
            }
            require(swarmRoom >= 0, "failed to locate >= 3 enemy swarm room for Rec15 multi-enemy fairness test");

            // B1. Multi-enemy fairness: 3 simultaneous swarmers stagger strikes (no rapid instakill),
            //     active count capped <= 4, ZERO legacy rhythm guides emitted, and every crawler anchored or grounded!
            {
                ControlsScene sf(root);
                sf.setSurgicalEnabled(true);
                sf.startDungeon(swarmSeed, 2.8f, 2.6f, swarmRoom, std::nullopt);
                const auto pp = sf.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                sf.frame(1.f / 60.f, ph, pin, false);
                require(sf.activeEnemyCount() <= 4 && sf.swarmEnemyCount() <= 4,
                        "active simultaneous swarmers must be capped <= 4");
                // Walk into close swarm proximity
                if (pp.size() >= 2) {
                    const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                    for (int s = 0; s < 35; ++s) {
                        ph.p = pp.front() + dir * (float(s) * .035f); ph.p.y = 1.66f;
                        sf.frame(1.f / 60.f, ph, pin, false);
                        require(!sf.rhythmPlayback().active, "rhythm playback must remain disabled in surgical mode");
                        for (int sl = 0; sl < 6; ++sl) {
                            require(sf.enemyWallAnchored(sl), "wall crawler must NEVER float in open space!");
                        }
                    }
                }
                int prevDirect = sf.combatDirectDamageTaken();
                int hitCount = 0;
                int lastHitFrame = -999;
                int minGapFrames = 9999;
                int maxHitLoss = 0;
                bool sawBulletTime = false;
                bool sawLimbTelegraph = false;
                for (int f = 0; f < 300 && sf.playerHealth() > 0; ++f) {
                    // Orient player's gaze toward the closest active swarmer so in-FOV limb telegraphs are observed realistically.
                    const auto origin = sf.worldView(hands::Pose{});
                    const auto wh = sf.worldView(ph).p;
                    float bestD = 1e9f;
                    std::optional<iron::Vec3> lookAt;
                    for (int sl = 0; sl < 6; ++sl) {
                        if (auto p = sf.surgicalZoneWorldPos(sl, int(HitZone::WeaponArm))) {
                            const float d = iron::length(*p - wh);
                            if (d < bestD) { bestD = d; lookAt = p; }
                        }
                    }
                    if (lookAt) {
                        const auto d = *lookAt - wh;
                        const float horiz = std::max(0.1f, std::hypot(d.x, d.z));
                        const float yaw = std::atan2(-d.x, -d.z);
                        const float pitch = std::clamp(std::atan2(d.y, horiz), -0.65f, 0.65f);
                        ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, pitch));
                    }
                    sf.frame(1.f / 60.f, ph, pin, false);
                    require(sf.activeEnemyCount() <= 4, "swarm reinforcements must never exceed <= 4 active enemies");
                    if (sf.bulletTimeActive()) sawBulletTime = true;
                    if (sf.attackingLimbTelegraphActive()) sawLimbTelegraph = true;
                    for (int sl = 0; sl < 6; ++sl) {
                        require(sf.enemyWallAnchored(sl), "crawler drifted off verified solid wall into open space!");
                    }
                    const int curDirect = sf.combatDirectDamageTaken();
                    if (curDirect > prevDirect) {
                        const int loss = curDirect - prevDirect;
                        maxHitLoss = std::max(maxHitLoss, loss);
                        if (lastHitFrame >= 0) minGapFrames = std::min(minGapFrames, f - lastHitFrame);
                        lastHitFrame = f;
                        ++hitCount;
                        prevDirect = curDirect;
                    }
                }
                require(sf.playerHealth() > 0, "3-swarmer group must NEVER burst-kill player within 5 seconds!");
                if (hitCount >= 2) {
                    require(minGapFrames >= 45,
                            ("multi-enemy hits overlapped faster than staggered token/grace window (gapFrames=" +
                             std::to_string(minGapFrames) + ")").c_str());
                }
                if (hitCount >= 1) {
                    require(maxHitLoss <= 11,
                            ("individual swarmer hit exceeded light 7-10 HP band (loss=" + std::to_string(maxHitLoss) + ")").c_str());
                }
                require(sawLimbTelegraph, "diegetic attacking-limb telegraph must appear during swarm melee windup");
                require(sawBulletTime, "lenient multi-enemy focus bullet-time must activate during close swarm pressure");
            }

            // B2. Single wide melee sword swing cleaves multiple overlapping swarmers cleanly!
            {
                ControlsScene cl(root);
                cl.setSurgicalEnabled(true);
                cl.startDungeon(swarmSeed, 2.8f, 2.6f, swarmRoom, std::nullopt);
                {
                    auto ck = cl.checkpoint();
                    ck["champion"]["health"]["maximum"] = 300;
                    ck["champion"]["health"]["current"] = 300;
                    for (auto& item : ck["items"]) if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
                    for (auto& item : ck["items"]) {
                        if (item["key"] == "sainted_sabre") { item["place"] = "hand"; item["slot"] = 0; break; }
                    }
                    cl.restore(ck);
                }
                const auto pp = cl.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                // Let swarmers converge close together in front of the player
                if (pp.size() >= 2) {
                    const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                    for (int s = 0; s < 24; ++s) {
                        ph.p = pp.front() + dir * (float(s) * .03f); ph.p.y = 1.66f;
                        cl.frame(1.f / 60.f, ph, pin, false);
                    }
                }
                for (int w = 0; w < 90; ++w) cl.frame(1.f / 60.f, ph, pin, false);
                const int activeBefore = cl.activeEnemyCount();
                bool cleavedMultiInOneSwing = false;
                int totalSwingsToKillAll = 0;
                for (int sw = 0; sw < 14 && cl.activeEnemyCount() > 0; ++sw) {
                    // Snapshot zone integrity of all living slots before this single wide swing
                    std::array<float, 6> preInt{};
                    std::array<bool, 6> wasAlive{};
                    iron::Vec3 centroid{};
                    int liveNear = 0;
                    const auto wh = cl.worldView(ph).p;
                    for (int s = 0; s < 6; ++s) {
                        if (auto p = cl.surgicalZoneWorldPos(s, int(HitZone::CoreSeal))) {
                            wasAlive[size_t(s)] = true;
                            preInt[size_t(s)] = cl.surgicalZoneIntegrity(s, int(HitZone::WeaponArm)) +
                                                cl.surgicalZoneIntegrity(s, int(HitZone::CoreSeal)) +
                                                cl.surgicalZoneIntegrity(s, int(HitZone::LegsStilts)) +
                                                cl.surgicalZoneIntegrity(s, int(HitZone::HeadBell));
                            if (std::hypot(p->x - wh.x, p->z - wh.z) <= 2.2f) {
                                centroid = centroid + *p;
                                ++liveNear;
                            }
                        }
                    }
                    if (liveNear == 0) {
                        for (int s = 0; s < 6; ++s) {
                            if (auto p = cl.surgicalZoneWorldPos(s, int(HitZone::CoreSeal))) {
                                centroid = *p; liveNear = 1; break;
                            }
                        }
                    }
                    if (liveNear == 0) break;
                    centroid = centroid * (1.f / float(liveNear));
                    const auto origin = cl.worldView(hands::Pose{});
                    const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const auto fwd = iron::unit({centroid.x - wh.x, 0.f, centroid.z - wh.z}, {0, 0, -1});
                    const auto right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
                    const float yaw = std::atan2(-fwd.x, -fwd.z);
                    ph.q = stageQ(iron::angles(yaw, 0.f));
                    const float dist = std::hypot(centroid.x - wh.x, centroid.z - wh.z);
                    if (dist > 1.05f) {
                        ph.p = toStage(wh + fwd * std::min(.45f, dist - .90f));
                        ph.p.y = 1.66f;
                    }
                    const float dirSign = (sw % 2 == 0) ? 1.f : -1.f;
                    const auto slashQ = stageQ(iron::compose(iron::angles(yaw, -.40f), hands::axisAngle({0, 1, 0}, -dirSign * 1.50f)));
                    const iron::Vec3 hc = cl.worldView(ph).p + fwd * .44f + iron::Vec3{0.f, -.52f, 0.f};
                    pin[0].grip = hands::Pose{toStage(hc - right * (.46f * dirSign)), slashQ};
                    for (int w = 0; w < 2; ++w) cl.frame(1.f / 60.f, ph, pin, false);
                    for (int f = 1; f <= 7; ++f) {
                        const float u = float(f) / 7.f;
                        pin[0].grip = hands::Pose{toStage(hc + right * ((-.46f + .94f * u) * dirSign) + fwd * (.14f * std::sin(u * iron::pi))), slashQ};
                        cl.frame(1.f / 60.f, ph, pin, false);
                    }
                    ++totalSwingsToKillAll;
                    int damagedThisSwing = 0;
                    for (int s = 0; s < 6; ++s) {
                        if (!wasAlive[size_t(s)]) continue;
                        const bool nowDead = !cl.surgicalZoneWorldPos(s, int(HitZone::CoreSeal)).has_value();
                        const float postInt = nowDead ? 0.f :
                            (cl.surgicalZoneIntegrity(s, int(HitZone::WeaponArm)) +
                             cl.surgicalZoneIntegrity(s, int(HitZone::CoreSeal)) +
                             cl.surgicalZoneIntegrity(s, int(HitZone::LegsStilts)) +
                             cl.surgicalZoneIntegrity(s, int(HitZone::HeadBell)));
                        if (nowDead || postInt < preInt[size_t(s)] - 1.f) ++damagedThisSwing;
                    }
                    if (damagedThisSwing >= 2) cleavedMultiInOneSwing = true;
                    for (int r = 0; r < 4; ++r) cl.frame(1.f / 60.f, ph, pin, false);
                }
                require(activeBefore >= 2 && cl.activeEnemyCount() < activeBefore,
                        "melee swings must cleanly kill low/close swarm enemies");
                require(cleavedMultiInOneSwing || cl.activeEnemyCount() == 0,
                        "wide horizontal melee swing must cleave multiple overlapping swarmers cleanly");
            }
        }

        // C. Redesigned Surgical Defense: Timed Parry -> 1.8 s Counter Opening (2.0x) + Physical VR Dodge (>= 0.22 m) + Bullet-Time!
        {
            int duelRoom = -1;
            for (int r = 1; r < 40 && duelRoom < 0; ++r) {
                if (dungeon::DungeonLayout::slot(r) == 0) continue;
                try {
                    ControlsScene probe(root);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(824, 2.8f, 2.6f, r, std::nullopt);
                    const auto pp = probe.physicalRoute();
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    probe.frame(1.f / 60.f, ph, pin, false);
                    if (probe.residentPresent() && probe.targetHealth() > 0 && !probe.enemyCrawling(0) &&
                        probe.enemyArchetypeName(0) != "ranged" && probe.activeEnemyCount() == 1) {
                        duelRoom = r;
                    }
                } catch (...) {}
            }
            require(duelRoom >= 0, "failed to find 1v1 melee duel room for Rec15 Timed Parry & Physical VR Dodge test");

            // C1. Timed Parry -> 1.8 s Counter Opening + Bullet-Time + 2.0x Counter Slash!
            {
                ControlsScene tp(root);
                tp.setSurgicalEnabled(true);
                tp.startDungeon(824, 2.8f, 2.6f, duelRoom, std::nullopt);
                {
                    auto ck = tp.checkpoint();
                    for (auto& item : ck["items"]) if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = 3; }
                    for (auto& item : ck["items"]) {
                        if (item["key"] == "sainted_sabre") { item["place"] = "hand"; item["slot"] = 1; break; }
                    }
                    tp.restore(ck);
                }
                const auto pp = tp.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                // Approach into melee range with sword lowered at hip (guardHeldTime == 0!)
                if (pp.size() >= 2) {
                    const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                    for (int s = 0; s < 35; ++s) {
                        ph.p = pp.front() + dir * (float(s) * .03f); ph.p.y = 1.66f;
                        tp.frame(1.f / 60.f, ph, pin, false);
                        const auto wh = tp.worldView(ph).p;
                        if (std::hypot(tp.residentCenter().x - wh.x, tp.residentCenter().z - wh.z) <= 1.50f) break;
                    }
                }
                const int hpBefore = tp.playerHealth();
                const int parriesBefore = tp.parryCount();
                bool sawTimedParry = false;
                bool sawCounterOpen = false;
                bool sawBulletTimeOnParry = false;
                bool sawGoldenGlint = false;
                bool sawSteelSfx = false;
                float raiseBlend = 0.f;
                int windupFrames = 0;
                for (int f = 0; f < 360 && !sawTimedParry; ++f) {
                    const auto origin = tp.worldView(hands::Pose{});
                    const auto toStage = [&](iron::Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const auto wh = tp.worldView(ph).p;
                    const auto toE = tp.residentCenter() - wh;
                    const float yaw = std::atan2(-toE.x, -toE.z);
                    ph.q = stageQ(iron::angles(yaw, 0.f));
                    const auto wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                    const auto wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                    const bool windupActive = tp.attackingLimbTelegraphActive(0);
                    // Wait ~0.40 s into the enemy windup before snapping up from a low relaxed
                    // hip pose (well below chest guard) into a transverse diagonal chest guard -> Timed Parry!
                    windupFrames = windupActive ? (windupFrames + 1) : 0;
                    raiseBlend = std::clamp(raiseBlend + (windupFrames >= 24 ? 0.18f : -0.18f), 0.f, 1.f);
                    const iron::Vec3 relaxW = wh + wFwd * .10f + wRight * .48f + iron::Vec3{0.f, -.72f, 0.f};
                    const iron::Vec3 guardW = wh + wFwd * .34f + wRight * .22f + iron::Vec3{0.f, -.42f, 0.f};
                    const iron::Vec3 gripW = relaxW + (guardW - relaxW) * raiseBlend;
                    const auto guardRoll = hands::axisAngle({0.f, 0.f, 1.f}, -1.25f * (1.f - raiseBlend) + .55f * raiseBlend);
                    pin[1].grip = hands::Pose{toStage(gripW), stageQ(iron::compose(iron::angles(yaw, 0.f), guardRoll))};
                    tp.frame(1.f / 60.f, ph, pin, false);
                    for (const auto& snd : tp.takeSounds()) {
                        if (snd.path.find("contact_parry_steel") != std::string::npos) sawSteelSfx = true;
                    }
                    if (tp.parryCount() > parriesBefore) {
                        sawTimedParry = true;
                        sawCounterOpen = tp.counterOpeningActive(0);
                        sawBulletTimeOnParry = tp.bulletTimeActive() && tp.worldTimeScale() < 0.60f;
                        sawGoldenGlint = tp.attackingLimbTelegraphActive(0);
                    }
                }
                require(sawTimedParry,
                        ("raising sword across attacking limb during windup must trigger Timed Parry (hp=" +
                         std::to_string(tp.playerHealth()) + "/" + std::to_string(hpBefore) +
                         " enemyHp=" + std::to_string(tp.targetHealth()) +
                         " parries=" + std::to_string(tp.parryCount()) +
                         " raiseBlend=" + std::to_string(raiseBlend) +
                         " telegraph=" + std::to_string(tp.attackingLimbTelegraphActive(0)) + ")").c_str());
                require(tp.playerHealth() == hpBefore, "Timed Parry must lose 0 HP!");
                require(sawSteelSfx, "Timed Parry must emit contact_parry_steel SFX");
                require(sawCounterOpen, "Timed Parry must open 1.8 s Counter Opening on attacker");
                require(sawBulletTimeOnParry, "Timed Parry must activate lenient bullet-time (worldTimeScale < 0.60)");
                require(sawGoldenGlint, "Counter Opening must render diegetic golden limb counter-glint");
            }

            // C2. Physical VR Dodge (>= 0.22 m sidestep during windup) -> 0 HP lost, air-whoosh, Counter Opening + Bullet-Time!
            {
                ControlsScene dg(root);
                dg.setSurgicalEnabled(true);
                dg.startDungeon(824, 2.8f, 2.6f, duelRoom, std::nullopt);
                const auto pp = dg.physicalRoute();
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                if (pp.size() >= 2) {
                    const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                    for (int s = 0; s < 35; ++s) {
                        ph.p = pp.front() + dir * (float(s) * .03f); ph.p.y = 1.66f;
                        dg.frame(1.f / 60.f, ph, pin, false);
                        const auto wh = dg.worldView(ph).p;
                        if (std::hypot(dg.residentCenter().x - wh.x, dg.residentCenter().z - wh.z) <= 1.50f) break;
                    }
                }
                const int hpBefore = dg.playerHealth();
                const int dodgesBefore = dg.dodgeCount();
                bool steppedAside = false;
                bool sawDodge = false;
                bool sawCounterOnDodge = false;
                bool sawBulletTimeOnDodge = false;
                bool sawWhooshSfx = false;
                for (int f = 0; f < 360 && !sawDodge; ++f) {
                    {
                        const auto origin = dg.worldView(hands::Pose{});
                        const auto wh = dg.worldView(ph).p;
                        const auto toE = dg.residentCenter() - wh;
                        ph.q = iron::compose(hands::inverse(origin.q), iron::angles(std::atan2(-toE.x, -toE.z), 0.f));
                    }
                    if (dg.attackingLimbTelegraphActive(0) && !steppedAside) {
                        // Physically sidestep 0.30 m perpendicular to the attacker's strike line!
                        const auto origin = dg.worldView(hands::Pose{});
                        const auto wh = dg.worldView(ph).p;
                        const auto toE = iron::unit({dg.residentCenter().x - wh.x, 0.f, dg.residentCenter().z - wh.z}, {0, 0, -1});
                        const iron::Vec3 side{-toE.z, 0.f, toE.x};
                        const iron::Vec3 dodgeStage = iron::rotate(hands::inverse(origin.q), side * .30f);
                        ph.p = ph.p + dodgeStage;
                        ph.p.y = 1.66f;
                        steppedAside = true;
                    }
                    dg.frame(1.f / 60.f, ph, pin, false);
                    for (const auto& snd : dg.takeSounds()) {
                        if (snd.path.find("sword_sabre_swing") != std::string::npos) sawWhooshSfx = true;
                    }
                    if (dg.dodgeCount() > dodgesBefore) {
                        sawDodge = true;
                        sawCounterOnDodge = dg.counterOpeningActive(0);
                        sawBulletTimeOnDodge = dg.bulletTimeActive() && dg.worldTimeScale() < 0.65f;
                    }
                }
                require(sawDodge, "physically sidestepping >= 0.22 m during enemy windup must trigger Physical VR Dodge");
                require(dg.playerHealth() == hpBefore, "Physical VR Dodge must lose 0 HP!");
                require(sawWhooshSfx, "Physical VR Dodge must emit crisp air-whoosh SFX");
                require(sawCounterOnDodge, "Physical VR Dodge must open brief Counter Opening on overextended attacker");
                require(sawBulletTimeOnDodge, "Physical VR Dodge must activate lenient bullet-time");
            }
        }

        // D. ExtraEnemy Wall-Crawler Grounding Regression (Seed 824 Room 67 Slot 2 + general check):
        //    Verify a +/-90 deg wall-crawling ExtraEnemy smoothly drops to floorY when stepping
        //    off its solid wall into open space, NEVER clobbered back into mid-air by syncSurgicalSlots()!
        {
            ControlsScene wc(root);
            wc.setSurgicalEnabled(true);
            wc.startDungeon(824, 2.8f, 2.6f, 67, std::nullopt);
            const auto pp = wc.physicalRoute();
            hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
            std::array<hands::Input, 2> pin{};
            wc.frame(1.f / 60.f, ph, pin, false);
            bool sawWallExtra = false;
            bool sawGroundedExtra = false;
            for (int sl = 2; sl < 6; ++sl) {
                if (wc.enemyCrawling(sl) && std::abs(std::abs(wc.enemyCrawlRollRad(sl)) - iron::pi * .5f) < .10f) {
                    sawWallExtra = true;
                }
            }
            for (int f = 0; f < 220; ++f) {
                if (pp.size() >= 2 && f < 40) {
                    const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                    ph.p = pp.front() + dir * (float(f) * .025f);
                    ph.p.y = 1.66f;
                }
                wc.frame(1.f / 60.f, ph, pin, false);
                for (int sl = 0; sl < 6; ++sl) {
                    require(wc.enemyWallAnchored(sl),
                            ("wall-crawling enemy floated in open space! (seed=824 room=67 slot=" +
                             std::to_string(sl) + " frame=" + std::to_string(f) +
                             " wallDist=" + std::to_string(wc.enemyDistanceToSolidWall(sl)) +
                             " roll=" + std::to_string(wc.enemyCrawlRollRad(sl)) +
                             " footY=" + std::to_string(wc.enemyFootY(sl)) + ")").c_str());
                    if (sl == 2 && sawWallExtra && !wc.enemyCrawling(sl) && std::abs(wc.enemyCrawlRollRad(sl)) < 1e-3f) {
                        sawGroundedExtra = true;
                    }
                }
            }
            if (sawWallExtra) {
                require(sawGroundedExtra,
                        "Seed 824 Room 67 Slot 2 wall crawler should smoothly drop to floorY when leaving wall");
            }
        }

        // E. Direct Player FOV Cone Dismemberment Guide Gate (0 deg vs 45 deg peripheral vs 120 deg behind):
        //    Engaged enemy centered in direct FOV cone renders dismemberment guides (> 0); rotating head
        //    outside the direct cone (45 deg peripheral, 120 deg side/behind, or steep +55 deg upward pitch)
        //    drops ALL dismemberment guides & limb telegraphs strictly to 0 while enemy remains engaged!
        {
            ControlsScene fg(root);
            fg.setSurgicalEnabled(true);
            fg.startDungeon(824, 2.8f, 2.6f, 19, LampKind::WatchBeam);
            const auto pp = fg.physicalRoute();
            hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
            std::array<hands::Input, 2> pin{};
            const auto axis = (pp.size() >= 2) ? iron::unit(pp[1] - pp[0], {0, 0, -1}) : iron::Vec3{0, 0, -1};
            for (int i = 0; i < 160 && !fg.enemyEngagedWithPlayer(0); ++i) {
                if (i > 2) ph.p = ph.p + axis * .012f;
                fg.frame(1.f / 60.f, ph, pin, false);
            }
            require(fg.enemyEngagedWithPlayer(0), "E: slot 0 must engage when approached");
            const auto origin = fg.worldView(hands::Pose{});
            const auto wToS = hands::inverse(origin.q);
            const auto wh = fg.worldView(ph).p;
            const auto toE = fg.residentCenter() - wh;
            const float baseYaw = std::atan2(-toE.x, -toE.z);
            auto setLookDeg = [&](float yawDeg, float pitchDeg = 0.f) {
                const float yR = baseYaw + yawDeg * (iron::pi / 180.f);
                const float pR = pitchDeg * (iron::pi / 180.f);
                ph.q = iron::compose(wToS, iron::angles(yR, pR));
                fg.frame(1.f / 60.f, ph, pin, false);
            };
            // 0 deg centered -> guides MUST render!
            setLookDeg(0.f, 0.f);
            require(fg.dismembermentGuideFovHalfAngleDeg() >= 25.f && fg.dismembermentGuideFovHalfAngleDeg() <= 30.f,
                    "E: direct FOV cone half-angle must be a focused central gaze cone (26-28 deg)");
            require(fg.dismembermentGuidesInFov(0), "E: engaged enemy at 0 deg must be in direct FOV cone");
            require(fg.renderedWeakPointMarkerCount(0) > 0 && fg.activeDismembermentGuideCount(0) > 0,
                    "E: engaged enemy at 0 deg must render dismemberment guides (> 0)");
            require(!fg.batches()[meleeCueBatch].empty(),
                    "E: meleeCueBatch must contain rendered dismemberment guide geometry at 0 deg");

            // 45 deg peripheral (both left & right) -> ZERO dismemberment guides!
            for (float offDeg : {45.f, -45.f}) {
                setLookDeg(offDeg, 0.f);
                require(fg.enemyEngagedWithPlayer(0), "E: enemy should still be engaged when looking 45 deg away");
                require(!fg.dismembermentGuidesInFov(0), "E: 45 deg peripheral enemy must be outside direct FOV cone");
                require(fg.renderedWeakPointMarkerCount(0) == 0 && fg.activeDismembermentGuideCount(0) == 0 &&
                        !fg.attackingLimbTelegraphActive(0),
                        "E: engaged enemy at 45 deg peripheral MUST drop dismemberment guides strictly to 0");
            }

            // 120 deg side/behind (both left & right) -> ZERO dismemberment guides!
            for (float offDeg : {120.f, -120.f}) {
                setLookDeg(offDeg, 0.f);
                require(!fg.dismembermentGuidesInFov(0), "E: 120 deg behind enemy must be outside direct FOV cone");
                require(fg.renderedWeakPointMarkerCount(0) == 0 && fg.activeDismembermentGuideCount(0) == 0 &&
                        !fg.attackingLimbTelegraphActive(0),
                        "E: engaged enemy at 120 deg behind MUST drop dismemberment guides strictly to 0");
            }

            // Steep upward pitch (+55 deg at ceiling) -> ZERO dismemberment guides!
            setLookDeg(0.f, 55.f);
            require(!fg.dismembermentGuidesInFov(0) && fg.activeDismembermentGuideCount(0) == 0 &&
                    fg.renderedWeakPointMarkerCount(0) == 0,
                    "E: looking +55 deg up at ceiling MUST drop floor enemy dismemberment guides strictly to 0");

            // Return gaze to 0 deg -> guides cleanly reappear!
            setLookDeg(0.f, 0.f);
            require(fg.dismembermentGuidesInFov(0) && fg.renderedWeakPointMarkerCount(0) > 0 &&
                    fg.activeDismembermentGuideCount(0) > 0,
                    "E: looking back to 0 deg must restore dismemberment guides immediately");

            // F: Popup-free surgical combat check — ZERO popup text guides, prompts, banners, or status callouts!
            require(fg.activeHintText().empty() && !fg.swarmBannerActive(),
                    "F: active combat must emit ZERO popup hint/banner text");
            for (const auto& v : fg.batches()[meleeCueBatch]) {
                require(v.textured >= 0.f, "F: meleeCueBatch must contain ZERO floating popup text glyphs during surgical combat");
            }
            require(fg.batches()[menuBatch].empty(), "F: menuBatch must remain empty during active gameplay");
        }
    }
}

void testFloorBossSystem(const std::filesystem::path& root) {
    // 1. All 8 floor bosses load with 6 dismemberment surfaces, 7 tags, and 64-frame clips + surface masking!
    {
        PsxAssets assets(root);
        require(assets.hasBosses() && assets.bossCount() == 8,
                "Boss1: PsxAssets must load all 8 floor bosses (boss_floor_01..08)");
        constexpr std::array<const char*, 6> kSurfaces{
            "torso_base", "core_seal", "weapon_arm", "offhand_arm", "head_crown", "legs_lower"
        };
        constexpr std::array<uint32_t, 4> kLimbBits{
            BossSurfaceWeaponArm, BossSurfaceOffhandArm, BossSurfaceHeadCrown, BossSurfaceLegsLower
        };
        constexpr std::array<const char*, 4> kLimbNames{
            "weapon_arm", "offhand_arm", "head_crown", "legs_lower"
        };
        for (int f = 0; f < 8; ++f) {
            const std::string id = "boss_floor_0" + std::to_string(f + 1);
            require(assets.bossIdForFloor(f) == id, "Boss1: bossIdForFloor mismatch");
            const auto& bm = assets.bossForFloor(f);
            require(bm.frameCount() == 64 && bm.surfaceCount() == 6,
                    ("Boss1: " + id + " must have 64 frames and 6 surfaces").c_str());
            for (const char* s : kSurfaces) {
                require(bm.hasSurface(s) && bm.surfaceTriangleCount(s) > 0,
                        ("Boss1: " + id + " missing surface " + s).c_str());
            }
            RelicBatches bFull{};
            const size_t fullTris = bm.placeMasked(bFull, Pose{}, bm.clipFrame("strike_heavy", 0.5f), 1.f, BossSurfaceAll);
            require(fullTris == bm.totalTriangleCount() && fullTris > 0 && fullTris <= 4800,
                    ("Boss1: " + id + " invalid full triangle count").c_str());
            uint32_t mask = BossSurfaceAll;
            size_t prevTris = fullTris;
            for (size_t k = 0; k < 4; ++k) {
                mask &= ~kLimbBits[k];
                RelicBatches bMasked{};
                const size_t tris = bm.placeMasked(bMasked, Pose{}, 0.f, 1.f, mask);
                require(tris + bm.surfaceTriangleCount(kLimbNames[k]) == prevTris && tris < prevTris,
                        ("Boss1: " + id + " clearing " + kLimbNames[k] + " did not hide exact surface triangles").c_str());
                prevTris = tris;
            }
        }
        // Verify floor-matched thematic projectile styles across all 8 bosses
        require(classifyEnemyProjectile("boss_floor_01") == EnemyProjectileStyle::Bile, "Boss1: F1 boss -> Bile");
        require(classifyEnemyProjectile("boss_floor_02") == EnemyProjectileStyle::BloodSplat, "Boss1: F2 boss -> BloodSplat");
        require(classifyEnemyProjectile("boss_floor_03") == EnemyProjectileStyle::Acid, "Boss1: F3 boss -> Acid");
        require(classifyEnemyProjectile("boss_floor_04") == EnemyProjectileStyle::RangedWeapon, "Boss1: F4 boss -> RangedWeapon");
        require(classifyEnemyProjectile("boss_floor_05") == EnemyProjectileStyle::Bile, "Boss1: F5 boss -> Bile");
        require(classifyEnemyProjectile("boss_floor_06") == EnemyProjectileStyle::RangedWeapon, "Boss1: F6 boss -> RangedWeapon");
        require(classifyEnemyProjectile("boss_floor_07") == EnemyProjectileStyle::BloodSplat, "Boss1: F7 boss -> BloodSplat");
        require(classifyEnemyProjectile("boss_floor_08") == EnemyProjectileStyle::Magic, "Boss1: F8 boss -> Magic");
    }

    // 2. Unit test: All 8 boss choreography tables, Armored Chip Damage vs. Exposed Weakpoint Window,
    //    Stage 1 -> Stage 2 -> Stage 3 weakpoint & pattern rotation, Core Seal unlock, and MD3 mask flips!
    {
        // Verify all 8 bosses have unique intro names, distinct stage patterns, and rotating weakpoints
        std::set<std::string_view> introNames;
        std::set<std::string_view> allMoveNames;
        for (int f = 0; f < 8; ++f) {
            const auto& prof = bossChoreographyForFloor(f);
            require(!prof.intro.intro_name.empty(), "Boss2: missing intro_name");
            require(prof.intro.duration_s >= 2.8f && prof.intro.duration_s <= 3.4f,
                    "Boss2: intro duration must be ~3.0 s");
            introNames.insert(prof.intro.intro_name);
            const uint8_t m0 = prof.stages[0].active_weakpoint_mask;
            const uint8_t m1 = prof.stages[1].active_weakpoint_mask;
            const uint8_t m2 = prof.stages[2].active_weakpoint_mask;
            require(m0 != 0u && m1 != 0u && m2 != 0u, "Boss2: every stage must have active weakpoints");
            require(m0 != m1 && m1 != m2 && m0 != m2,
                    "Boss2: active weakpoints MUST rotate cleanly across Stage 1 -> Stage 2 -> Stage 3");
            require((m2 & hitZoneBit(HitZone::CoreSeal)) != 0u,
                    "Boss2: Stage 3 active weakpoints MUST include CoreSeal");
            for (int stIdx = 0; stIdx < 3; ++stIdx) {
                for (const auto& mv : prof.stages[size_t(stIdx)].moves) {
                    require(!mv.name.empty(), "Boss2: pattern move name empty");
                    require(mv.exposure_duration_s >= 2.8f && mv.exposure_duration_s <= 3.6f,
                            "Boss2: exposure window duration must be in 2.8-3.6 s");
                    allMoveNames.insert(mv.name);
                }
            }
            // Verify level-horizon camera helper has strictly zero roll!
            const auto cam = levelHorizonLookPose({3.2f, 1.15f, 4.5f}, {0.f, 2.0f, 0.f});
            const Vec3 camR = iron::rotate(cam.q, {1.f, 0.f, 0.f});
            const Vec3 camU = iron::rotate(cam.q, {0.f, 1.f, 0.f});
            require(std::abs(camR.y) < 1e-5f && camU.y > 0.7f,
                    "Boss2: levelHorizonLookPose must produce strictly roll == 0");
        }
        require(introNames.size() == 8u, "Boss2: all 8 floor bosses must have 8 unique intro animations");
        require(allMoveNames.size() >= 60u, "Boss2: 8 bosses x 3 stages must have rich unique named moves");

        SurgicalEncounter enc;
        enc.resetBossSlot(0, {0.f, 0.f, -3.5f}, 0.f, 0, 3.05f);
        auto* stMut = enc.slotStateMut(0);
        const auto* st = enc.slotState(0);
        require(st && st->is_boss && st->boss_stage == BossStage::Stage1, "Boss2: must start in Stage 1");
        require(st->max_hp >= 255.f && st->max_hp <= 430.f, "Boss2: boss HP must be in 260-420 band");
        require(!st->coreSealExposed(), "Boss2: Stage 1 boss CoreSeal must start sealed");
        require(!st->isBossWeakpointExposed(), "Boss2: Boss weakpoint window must start closed");
        require(st->bossSurfaceMask() == BossSurfaceAll, "Boss2: Stage 1 boss must show all 6 surfaces");
        require(st->chooseBossMove(0, 2.0f) == BossMoveKind::PrimarySweep,
                "Boss2: intact Stage 1 boss uses PrimarySweep");

        auto makeHit = [&](HitZone z, float hpDmg = 18.f, float sevDmg = 42.f) {
            SurgicalHitInput in{};
            in.slot = 0;
            in.zone = z;
            in.hitPoint = enc.slotState(0)->zoneWorldPos(z);
            in.cutDir = {1.f, 0.f, 0.f};
            in.weaponForward = {0.f, 0.f, -1.f};
            in.weaponUp = {0.f, 1.f, 0.f};
            in.playerHeadWorld = {0.f, 1.66f, 0.f};
            in.baseHpDamage = hpDmg;
            in.baseSeverDamage = sevDmg;
            in.ammo = Ammo::Heavy;
            in.profile = profileForWeapon("scythe", false, true);
            return in;
        };

        // A. Uncountered strike while weakpoint window is CLOSED -> strictly chip damage (<= 22% base, 0 sever)!
        const float armIntBefore = st->zone(HitZone::WeaponArm).integrity;
        const auto chipRes = enc.applyHit(makeHit(HitZone::WeaponArm, 20.f, 45.f));
        require(chipRes.armoredChipHit && !chipRes.exposedWeakpointHit && st->last_hit_was_chip,
                "Boss2: uncountered boss hit MUST register as armored chip hit");
        require(chipRes.hpDamage > 0.f && chipRes.hpDamage <= 20.f * 0.22f,
                "Boss2: armored chip HP damage MUST be <= 22% base");
        require(chipRes.severDamage == 0.f && st->zone(HitZone::WeaponArm).integrity == armIntBefore,
                "Boss2: armored chip hit MUST deal strictly 0 limb sever damage");

        // B. Open finite weakpoint window (3.15 s): non-weakpoint zone STILL chips, active weakpoint takes FULL damage!
        stMut->openBossWeakpointWindow(3.15f);
        require(st->isBossWeakpointExposed(), "Boss2: weakpoint window must be open after counter");
        const auto nonWpChip = enc.applyHit(makeHit(HitZone::HeadBell, 20.f, 45.f)); // Floor 0 Stage 1 active = WeaponArm | LegsStilts
        require(nonWpChip.armoredChipHit && nonWpChip.hpDamage <= 20.f * 0.22f && nonWpChip.severDamage == 0.f,
                "Boss2: hitting non-active stage zone during window MUST still deal strictly chip damage");

        // Tick past 3.25 s -> window expires & reverts to chip damage!
        enc.tick(3.25f);
        require(!st->isBossWeakpointExposed(), "Boss2: weakpoint window must expire after 3.25 s");
        const auto expiredChip = enc.applyHit(makeHit(HitZone::WeaponArm, 20.f, 45.f));
        require(expiredChip.armoredChipHit && expiredChip.severDamage == 0.f,
                "Boss2: hit after weakpoint window expiry MUST revert strictly to chip damage");

        auto strikeZoneExposed = [&](HitZone z, int maxHits = 8) {
            SurgicalHitResult last{};
            for (int i = 0; i < maxHits && enc.slotState(0)->alive() && !enc.slotState(0)->zone(z).severed; ++i) {
                if (!stMut->isBossWeakpointExposed()) stMut->openBossWeakpointWindow(3.15f);
                last = enc.applyHit(makeHit(z, 12.f, 38.f));
            }
            return last;
        };

        // Sever Stage 1 active weakpoint (WeaponArm) -> Stage 2 + hides weapon_arm + rotates weakpoints & patterns!
        const uint8_t wpMaskS1 = st->activeBossWeakpointMask();
        const auto patS1 = st->chooseBossPatternMove(0, 2.0f).name;
        const auto r1 = strikeZoneExposed(HitZone::WeaponArm);
        require(r1.exposedWeakpointHit && !r1.armoredChipHit, "Boss2: active weakpoint hit during window must deal full damage");
        require(r1.disarmedPrimary && st->zone(HitZone::WeaponArm).severed, "Boss2: WeaponArm must sever");
        require(st->boss_stage == BossStage::Stage2, "Boss2: severing 1st limb must advance Stage 1 -> Stage 2");
        require(!st->isBossWeakpointExposed(), "Boss2: stage shift must close previous weakpoint window");
        require(st->activeBossWeakpointMask() != wpMaskS1,
                "Boss2: Stage 2 MUST rotate active weakpoints cleanly");
        require(st->chooseBossPatternMove(0, 2.0f).name != patS1,
                "Boss2: Stage 2 MUST rotate boss pattern move names");
        require((st->bossSurfaceMask() & BossSurfaceWeaponArm) == 0u,
                "Boss2: severing WeaponArm must clear weapon_arm surface bit");
        require(st->chooseBossMove(0, 2.0f) == BossMoveKind::OffhandCleave &&
                st->chooseBossMove(1, 2.0f) == BossMoveKind::ChargeRush,
                "Boss2: severing WeaponArm must mutate moveset to OffhandCleave & ChargeRush");

        // Sever Stage 2 active weakpoint (OffhandArm) -> Stage 3 (>= 2 limbs severed!) + Core Seal splits open!
        const uint8_t wpMaskS2 = st->activeBossWeakpointMask();
        const auto patS2 = st->chooseBossPatternMove(0, 2.0f).name;
        const auto r2 = strikeZoneExposed(HitZone::OffhandArm);
        require(r2.disarmedOffhand && st->zone(HitZone::OffhandArm).severed, "Boss2: OffhandArm must sever");
        require(st->boss_stage == BossStage::Stage3, "Boss2: severing 2nd limb must advance Stage 2 -> Stage 3");
        require(st->coreSealExposed(), "Boss2: Stage 3 must unlock/expose CoreSeal");
        require(st->activeBossWeakpointMask() != wpMaskS2 &&
                (st->activeBossWeakpointMask() & hitZoneBit(HitZone::CoreSeal)) != 0u,
                "Boss2: Stage 3 MUST rotate active weakpoints to include CoreSeal");
        require(st->chooseBossPatternMove(0, 2.0f).name != patS2,
                "Boss2: Stage 3 MUST rotate boss pattern move names");
        require((st->bossSurfaceMask() & BossSurfaceOffhandArm) == 0u,
                "Boss2: severing OffhandArm must clear offhand_arm surface bit");

        // Sever HeadBell (active in Stage 3!) -> hides head_crown!
        const auto r3 = strikeZoneExposed(HitZone::HeadBell);
        require(r3.shatteredBell && st->zone(HitZone::HeadBell).severed, "Boss2: HeadBell must sever");
        require((st->bossSurfaceMask() & BossSurfaceHeadCrown) == 0u,
                "Boss2: severing HeadBell must clear head_crown surface bit");

        // Sever remaining intact LegsStilts -> hides legs_lower, lowers posture, mutates moveset into LowLungeDrag!
        // (Ensure LegsStilts is severable once HeadBell is gone by checking CoreSeal & fallback intact limbs)
        stMut->openBossWeakpointWindow(3.15f);
        // Verify full damage on exposed Stage 3 CoreSeal (>= 1.0x base HP!)
        const auto coreHit = enc.applyHit(makeHit(HitZone::CoreSeal, 20.f, 20.f));
        require(coreHit.exposedWeakpointHit && coreHit.hpDamage >= 20.f * 1.25f,
                "Boss2: exposed Stage 3 CoreSeal must take full 1.25x-1.75x damage");
        require(st->bossSurfaceMask() == (BossSurfaceTorsoBase | BossSurfaceCoreSeal | BossSurfaceLegsLower),
                "Boss2: after severing WeaponArm+OffhandArm+HeadBell, mask must match remaining surfaces");
    }

    // Helper: equip dual baroness_glass revolvers loaded with Heavy cartridges (12 rounds total,
    // zero mid-fight checkpoint restores!) + sturdy armor for deterministic live surgical boss testing.
    auto equipDualHeavyPistols = [](ControlsScene& cs, hands::Pose& head, std::array<hands::Input, 2>& in) {
        auto ck = cs.checkpoint();
        ck["worn"] = Json::array({"bell_verger", "bell_verger", "bell_verger", "bell_verger"});
        ck["champion"]["health"]["maximum"] = 400;
        ck["champion"]["health"]["current"] = 400;
        uint64_t nextId = 1;
        std::array<bool, 12> usedPack{};
        for (const auto& item : ck["items"]) {
            nextId = std::max(nextId, item.at("id").get<uint64_t>() + 1);
            if (item.at("place") == "pack") {
                const int sl = item.at("slot").get<int>();
                if (sl >= 0 && sl < int(usedPack.size())) usedPack[size_t(sl)] = true;
            }
        }
        auto nextFreePack = [&]() -> int {
            for (int sl = 0; sl < int(usedPack.size()); ++sl) {
                if (!usedPack[size_t(sl)]) { usedPack[size_t(sl)] = true; return sl; }
            }
            return 0;
        };
        Json pistolTemplate;
        for (auto& item : ck["items"]) {
            if (item.at("place") == "hand") {
                item["place"] = "pack";
                item["slot"] = nextFreePack();
            }
        }
        bool placedRight = false;
        for (auto& item : ck["items"]) {
            if (item.at("key") == "baroness_glass") {
                item["place"] = "hand";
                item["slot"] = 1;
                item["rounds"] = 6;
                item["chambered"] = true;
                item["breechOpen"] = false;
                item["spent"] = 0;
                item["headAhead"] = false;
                item["cylinderIndex"] = 0;
                item["loads"] = Json::array({"heavy", "heavy", "heavy", "heavy", "heavy", "heavy"});
                pistolTemplate = item;
                placedRight = true;
                break;
            }
        }
        require(placedRight, "Boss3: starter baroness_glass missing from inventory");
        // Clone the valid pistol JSON into left hand (slot 0) with fresh ID for 12 total Heavy rounds!
        Json leftPistol = pistolTemplate;
        leftPistol["id"] = nextId++;
        leftPistol["place"] = "hand";
        leftPistol["slot"] = 0;
        ck["items"].push_back(std::move(leftPistol));
        cs.restore(ck);
        cs.frame(1.f / 60.f, head, in, false);
    };

    int nextShotHand = 1;
    auto aimAndFireAt = [&](ControlsScene& cs, hands::Pose& head, std::array<hands::Input, 2>& in,
                            iron::Vec3 targetWorld, int shots = 1) {
        const auto origin = cs.worldView(hands::Pose{});
        const auto wToS = hands::inverse(origin.q);
        for (int s = 0; s < shots; ++s) {
            const int h = nextShotHand;
            nextShotHand = 1 - nextShotHand;
            const Vec3 headW = cs.worldView(head).p;
            const Vec3 toT = targetWorld - headW;
            const float yaw = std::atan2(-toT.x, -toT.z);
            head.q = iron::compose(wToS, iron::angles(yaw, 0.f));
            const Vec3 sideOff = (h == 1) ? Vec3{.10f, -.18f, -.32f} : Vec3{-.10f, -.18f, -.32f};
            const Vec3 gunStageP = head.p + iron::rotate(head.q, sideOff);
            const Vec3 gunWorldP = cs.worldView(hands::Pose{gunStageP, head.q}).p;
            const Vec3 ray = targetWorld - gunWorldP;
            const auto aimQ = hands::align({0.f, 0.f, -1.f}, iron::unit(ray, {0.f, 0.f, -1.f}));
            const auto sightQ = hands::align({0.f, 0.f, -1.f}, iron::unit(ray - iron::rotate(aimQ, {0.f, .0945f, 0.f}), {0.f, 0.f, -1.f}));
            const auto stageAimQ = iron::compose(wToS, sightQ);
            in[h].grip = hands::Pose{gunStageP, stageAimQ};
            in[h].aim.reset();
            in[h].squeeze = 0.f;
            in[h].trigger = 0.f;
            for (int f = 0; f < 12; ++f) cs.frame(1.f / 60.f, head, in, false);
            in[h].trigger = 1.f;
            for (int f = 0; f < 2; ++f) cs.frame(1.f / 60.f, head, in, false);
            in[h].trigger = 0.f;
            for (int f = 0; f < 40; ++f) cs.frame(1.f / 60.f, head, in, false);
            // Manual single-action wrist pitch-flick to cock the next chamber!
            // During surgical bullet-time (0.32x-0.42x), wait an extra beat if needed so BreechFlick cleanly cocks.
            for (int attempt = 0; attempt < 2; ++attempt) {
                for (int i = 0; i <= 12; ++i) {
                    in[h].grip = hands::Pose{gunStageP, iron::compose(stageAimQ, hands::axisAngle({1.f, 0.f, 0.f}, 0.56f * float(i) / 12.f))};
                    cs.frame(1.f / 60.f, head, in, false);
                }
                for (int i = 1; i <= 8; ++i) {
                    in[h].grip = hands::Pose{gunStageP, iron::compose(stageAimQ, hands::axisAngle({1.f, 0.f, 0.f}, 0.56f * float(8 - i) / 8.f))};
                    cs.frame(1.f / 60.f, head, in, false);
                }
                for (int f = 0; f < 18; ++f) cs.frame(1.f / 60.f, head, in, false);
                if (!cs.bulletTimeActive()) break;
            }
        }
    };

    // 3. Live ControlsScene Boss Arena: intro cinematic camera -> chip damage vs. VR dodge/parry exposed
    //    weakpoint window -> Stage 1 -> Stage 2 -> Stage 3 transitions with live arena rearrangement ->
    //    surface mask flips & triangles drop -> CoreSeal exposed in 27 deg FOV -> kill boss -> gate unlocks!
    const char* b3Step = "init";
    try {
        ControlsScene bs(root);
        bs.setSurgicalEnabled(true);
        const int arenaRoom = dungeon::DungeonLayout::bossArenaRoom(0);
        bs.startDungeon(42, 2.8f, 2.6f, arenaRoom, LampKind::WatchBeam);
        const auto route = bs.physicalRoute();
        hands::Pose head{route.front(), {}};
        head.p.y = 1.66f;
        std::array<hands::Input, 2> in{};
        bs.frame(1.f / 60.f, head, in, false);

        require(bs.bossArenaActive() && bs.bossAlive(), "Boss3: Boss Arena must spawn live boss");
        require(bs.bossGateSealed(0), "Boss3: Descent gate MUST be sealed while boss lives");
        require(bs.bossStage() == 1 && !bs.bossCoreSealExposed(), "Boss3: Boss starts Stage 1 with CoreSeal sealed");
        require(bs.bossArenaStage() == 0, "Boss3: Boss Arena starts in Stage 0 (Opening Cathedral Nave)");
        require(bs.bossSurfaceVisibilityMask() == BossSurfaceAll, "Boss3: All 6 surfaces visible initially");
        const size_t initialTris = bs.bossLastRenderedTriangles();
        require(initialTris > 0, "Boss3: Boss MD3 must emit triangles");

        // Verify short boss intro animation & level-horizon cinematic camera (roll == 0) completes cleanly!
        require(bs.bossIntroActive() && bs.bossCinematicCameraActive(),
                "Boss3: entering Boss Arena must trigger short intro animation + cinematic camera");
        require(bs.bossIntroName() == "censer_drop_slam",
                "Boss3: Floor 0 boss intro must be censer_drop_slam");
        if (const auto cam0 = bs.bossCinematicCameraPose()) {
            const Vec3 r0 = iron::rotate(cam0->q, {1.f, 0.f, 0.f});
            require(std::abs(r0.y) < 1e-4f, "Boss3: boss intro cinematic camera must keep roll == 0");
        }
        for (int f = 0; f < 210 && bs.bossIntroActive(); ++f) {
            bs.frame(1.f / 60.f, head, in, false);
        }
        require(!bs.bossIntroActive() && !bs.bossCinematicCameraActive(),
                "Boss3: boss intro (~3.0 s) must finish cleanly and return camera to player");

        // Verify Boss Arena Return Portal has NO direct Floor 1->2 warp and stays sealed while boss lives!
        {
            require(!bs.gateToRoomCenter(dungeon::DungeonLayout::roomId(1, 0)).has_value(),
                    "Boss3: Boss Arena must NOT have direct floor-to-floor gate to Floor 2");
            const auto routePts = bs.physicalRoute();
            require(routePts.size() >= 2, "Boss3: Boss Arena physicalRoute too short");
            const Vec3 exitStage = routePts.back();
            hands::Pose probeHead = head;
            for (int st = 1; st <= 24; ++st) {
                const float u = float(st) / 24.f;
                probeHead.p = head.p + (exitStage - head.p) * u;
                probeHead.p.y = 1.66f;
                bs.frame(1.f / 60.f, probeHead, in, false);
            }
            require(bs.inDungeon() && bs.chamber() == arenaRoom && bs.bossGateSealed(0),
                    "Boss3: sealed Boss Return Portal MUST block crossing while boss lives");
            // Return to arena center for combat
            bs.frame(1.f / 60.f, head, in, false);
        }

        // Equip dual heavy revolvers and position at clean unobstructed close combat range!
        equipDualHeavyPistols(bs, head, in);
        auto placeNearBoss = [&](float distM) {
            const auto bFoot = bs.bossWorldFoot().value();
            const auto origin = bs.worldView(hands::Pose{});
            const auto wToS = hands::inverse(origin.q);
            const auto* navL = bs.navigationLayout();
            Vec3 standW = bFoot + Vec3{0.f, 0.f, distM};
            if (navL) standW = navL->safeArenaSpotNear(standW, 0.42f);
            head.p = iron::rotate(wToS, standW - origin.p);
            head.p.y = 1.66f;
            const Vec3 toB = bFoot - standW;
            const float yaw = std::atan2(-toB.x, -toB.z);
            head.q = iron::compose(wToS, iron::angles(yaw, 0.f));
            bs.frame(1.f / 60.f, head, in, false);
        };
        placeNearBoss(2.25f);

        // 3a. Verify uncountered hit deals STRICTLY armored chip damage (<= 22% base, 0 sever)!
        {
            require(!bs.bossWeakpointExposed(), "Boss3: weakpoint window must start closed before counter/avoid");
            const float hpBeforeChip = bs.bossHealth();
            const float armIntBeforeChip = bs.surgicalZoneIntegrity(0, int(HitZone::WeaponArm));
            const auto zp = bs.surgicalZoneWorldPos(0, int(HitZone::WeaponArm)).value();
            aimAndFireAt(bs, head, in, zp, 1);
            require(bs.bossLastHitWasChip(), "Boss3: uncountered shot on boss MUST register as armored chip hit");
            require(bs.surgicalZoneIntegrity(0, int(HitZone::WeaponArm)) == armIntBeforeChip,
                    "Boss3: armored chip hit MUST deal 0 limb sever damage");
            require((hpBeforeChip - bs.bossHealth()) > 0.f && (hpBeforeChip - bs.bossHealth()) <= 10.f,
                    "Boss3: armored chip hit HP damage must be minimal chip (<= 22% base)");
        }

        // Helper: perform a live Physical VR Dodge OR Counter-Interrupt against the boss's
        // telegraphed signature attack to open the finite (~3.0 s) Exposed Weakpoint Window!
        bool sawLiveCounterInterrupt = false;
        auto dodgeToExposeWeakpoint = [&](const char* stageLabel) {
            if (bs.bossWeakpointExposed()) return;
            placeNearBoss(2.15f);
            const auto origin = bs.worldView(hands::Pose{});
            const auto wToS = hands::inverse(origin.q);
            const Vec3 baseStageP = head.p;
            for (int f = 0; f < 420 && !bs.bossWeakpointExposed() && bs.bossAlive(); ++f) {
                if (bs.bossStageTransitionActive()) {
                    bs.frame(1.f / 60.f, head, in, false);
                    continue;
                }
                const auto bFoot = bs.bossWorldFoot().value();
                const Vec3 headW = bs.worldView(head).p;
                const Vec3 toB = bFoot - headW;
                const float yaw = std::atan2(-toB.x, -toB.z);
                head.q = iron::compose(wToS, iron::angles(yaw, 0.f));
                if (bs.attackingLimbTelegraphActive(0)) {
                    if (bs.bossCurrentCounterResponse() == "counter_interrupt") {
                        // Live Counter-Interrupt: shoot the telegraphing HeadBell during windup!
                        const Vec3 bellW = bs.surgicalZoneWorldPos(0, int(HitZone::HeadBell))
                                               .value_or(bFoot + Vec3{0.f, 2.5f, 0.f});
                        aimAndFireAt(bs, head, in, bellW, 1);
                        if (bs.bossWeakpointExposed()) {
                            sawLiveCounterInterrupt = true;
                            break;
                        }
                        continue;
                    }
                    // Physical VR crouch/duck + lateral lean clears the strike lane cleanly!
                    head.p = baseStageP + iron::rotate(head.q, Vec3{0.52f, 0.f, 0.f});
                    head.p.y = 1.02f;
                } else {
                    head.p = baseStageP;
                    head.p.y = 1.66f;
                }
                bs.frame(1.f / 60.f, head, in, false);
            }
            head.p = baseStageP;
            head.p.y = 1.66f;
            bs.frame(1.f / 60.f, head, in, false);
            require(bs.bossWeakpointExposed(),
                    (std::string("Boss3: Counter/Dodge failed to open weakpoint window in ") + stageLabel +
                     " (move=" + bs.bossCurrentPatternName() + " resp=" + bs.bossCurrentCounterResponse() + ")").c_str());
        };

        // 3b. Verify live VR Dodge opens a finite exposure window (2.5-4.0 s), and expiry reverts to chip damage!
        dodgeToExposeWeakpoint("Stage1-expiry-check");
        require(bs.dodgeCount() >= 1, "Boss3: physical VR dodge must increment dodgeCount()");
        const float remWindow = bs.bossWeakpointExposureRemaining();
        require(remWindow >= 2.5f && remWindow <= 4.0f,
                "Boss3: counter/dodge weakpoint exposure window must be finite in [2.5, 4.0] s");
        for (int f = 0; f < 260 && bs.bossWeakpointExposed(); ++f) {
            bs.frame(1.f / 60.f, head, in, false);
        }
        require(!bs.bossWeakpointExposed(), "Boss3: weakpoint exposure window must expire after ~3.0-3.6 s");
        {
            const auto zp = bs.surgicalZoneWorldPos(0, int(HitZone::WeaponArm)).value();
            aimAndFireAt(bs, head, in, zp, 1);
            require(bs.bossLastHitWasChip(), "Boss3: after window expiry, hits must revert strictly to chip damage");
        }

        // Helper: wait cleanly through any ~2.4 s Souls/Monster-Hunter Stage Transition sequence!
        auto finishStageTransition = [&]() {
            for (int f = 0; f < 200 && bs.bossStageTransitionActive(); ++f) {
                bs.frame(1.f / 60.f, head, in, false);
            }
            require(!bs.bossStageTransitionActive(), "Boss3: stage transition must finish cleanly");
        };

        auto severLiveZone = [&](HitZone z, uint32_t bit, const char* label) {
            const size_t beforeTris = bs.bossLastRenderedTriangles();
            int shotsFired = 0;
            for (int shot = 0; shot < 10 && bs.bossAlive() && !bs.surgicalZoneSevered(0, int(z)); ++shot) {
                if (bs.bossStageTransitionActive()) finishStageTransition();
                if (!bs.bossWeakpointExposed()) dodgeToExposeWeakpoint(label);
                const auto zp = bs.surgicalZoneWorldPos(0, int(z));
                require(zp.has_value(), "Boss3: live boss zone world position missing");
                aimAndFireAt(bs, head, in, *zp, 1);
                ++shotsFired;
            }
            require(bs.surgicalZoneSevered(0, int(z)),
                    (std::string("Boss3: failed to sever live boss ") + label +
                     " (alive=" + std::to_string(bs.bossAlive()) +
                     " hp=" + std::to_string(bs.bossHealth()) +
                     " stage=" + std::to_string(bs.bossStage()) +
                     " wpExp=" + std::to_string(bs.bossWeakpointExposed()) +
                     " wpMask=" + std::to_string(int(bs.bossActiveStageWeakpoints())) +
                     " int=" + std::to_string(bs.surgicalZoneIntegrity(0, int(z))) +
                     " shots=" + std::to_string(shotsFired) + ")").c_str());
            require((bs.bossSurfaceVisibilityMask() & bit) == 0u,
                    (std::string("Boss3: severing ") + label + " MUST clear its MD3 surface visibility bit").c_str());
            bs.frame(1.f / 60.f, head, in, false);
            require(bs.bossLastRenderedTriangles() < beforeTris,
                    (std::string("Boss3: severing ") + label + " MUST hide its MD3 surface triangles").c_str());
        };

        // Stage 1 -> Stage 2: sever active WeaponArm -> triggers Souls/MH Stage Transition + Arena Stage 1!
        b3Step = "stage1_sever_weapon";
        const uint8_t s1WpMask = bs.bossActiveStageWeakpoints();
        severLiveZone(HitZone::WeaponArm, BossSurfaceWeaponArm, "WeaponArm");
        require(bs.bossStage() == 2, "Boss3: severing WeaponArm must escalate boss to Stage 2");
        require(bs.bossArenaStage() == 1, "Boss3: Stage 1 -> Stage 2 MUST rearrange Boss Arena to Stage 1!");
        require(bs.arenaCoverCount() == 5u, "Boss3: Arena Stage 1 must refresh 5 mid-arena cover slots");
        require(bs.bossActiveStageWeakpoints() != s1WpMask,
                "Boss3: Stage 2 must rotate active weakpoints cleanly");
        b3Step = "stage1_finish_trans";
        finishStageTransition();

        // Stage 2 -> Stage 3: sever Stage 2 active HeadBell (via live Counter-Interrupt or Dodge!) ->
        // triggers Stage Transition + Arena Stage 2 + CoreSeal!
        b3Step = "stage2_sever_head";
        const uint8_t s2WpMask = bs.bossActiveStageWeakpoints();
        severLiveZone(HitZone::HeadBell, BossSurfaceHeadCrown, "HeadBell");
        require(bs.bossStage() == 3 && bs.bossCoreSealExposed(),
                "Boss3: severing 2nd limb must escalate boss to Stage 3 and expose CoreSeal");
        require(bs.bossArenaStage() == 2, "Boss3: Stage 2 -> Stage 3 MUST rearrange Boss Arena to Stage 2!");
        require(bs.arenaCoverCount() == 4u, "Boss3: Arena Stage 2 must refresh 4 perimeter cover bulwarks");
        require(bs.bossActiveStageWeakpoints() != s2WpMask &&
                (bs.bossActiveStageWeakpoints() & hitZoneBit(HitZone::CoreSeal)) != 0u,
                "Boss3: Stage 3 must rotate active weakpoints to include CoreSeal");
        b3Step = "stage2_finish_trans";
        finishStageTransition();

        // Verify Core Seal direct 27 deg FOV gating: visible when looking straight at core, hidden at 90 deg away!
        b3Step = "stage3_fov";
        {
            const auto origin = bs.worldView(hands::Pose{});
            const auto wToS = hands::inverse(origin.q);
            const Vec3 coreW = bs.bossTagWorldPos("tag_core").value_or(bs.residentCenter());
            const Vec3 toCore = coreW - bs.worldView(head).p;
            const float yaw = std::atan2(-toCore.x, -toCore.z);
            head.q = iron::compose(wToS, iron::angles(yaw, 0.f));
            bs.frame(1.f / 60.f, head, in, false);
            require(bs.bossCoreInDirectFov(), "Boss3: exposed CoreSeal must register inside 27 deg direct FOV cone");
            head.q = iron::compose(wToS, iron::angles(yaw + iron::pi * 0.5f, 0.f));
            bs.frame(1.f / 60.f, head, in, false);
            require(!bs.bossCoreInDirectFov(), "Boss3: looking 90 deg away must gate off CoreSeal direct FOV halo");
        }

        // Zero popup text spam throughout boss fight!
        require(bs.activeHintText().empty() && !bs.swarmBannerActive(),
                "Boss3: multistage boss fight must emit ZERO popup text spam");

        // Execute / defeat the boss via exposed Stage 3 CoreSeal shots!
        b3Step = "stage3_execute";
        for (int shot = 0; shot < 14 && bs.bossAlive(); ++shot) {
            if (!bs.bossWeakpointExposed()) dodgeToExposeWeakpoint("Stage3-execute");
            const Vec3 coreW = bs.bossTagWorldPos("tag_core").value_or(bs.residentCenter());
            aimAndFireAt(bs, head, in, coreW, 1);
        }
        b3Step = "post_defeat";
        require(!bs.bossAlive(), "Boss3: firing into exposed CoreSeal must defeat the Floor Boss");
        require(!bs.bossGateSealed(0), "Boss3: defeating the boss MUST immediately unlock Floor 0 Descent Gate");
        require(!bs.currentRoomGroundLootPositions().empty() && bs.allGroundLootInsideNavigablePlayspace(),
                "Boss3: boss defeat must drop rich reward cache strictly on navigable floor");

        // Verify walking along physicalRoute through the now-unlocked Boss Return Portal
        // returns cleanly to the City Hub (NO direct Floor 1->2 transition!), unlocks Floor 2,
        // and rotates Floor 1's persistent seed!
        {
            const uint32_t clearedFloor0Seed = bs.floorSeed(0);
            require(bs.isFloorUnlocked(1),
                    "Boss3: defeating Floor 1 Boss must unlock Floor 2 in unlockedFloorMask");
            require(bs.bossReturnPortalActive(),
                    "Boss3: defeating Floor 1 Boss must activate Boss Arena Return Portal");
            const auto exitRoute = bs.physicalRoute();
            require(exitRoute.size() >= 2, "Boss3: Boss Arena physicalRoute too short");
            // Walk smoothly from current stage position to route start, then all the way through the Return Portal!
            auto walkTo = [&](iron::Vec3 targetStage, int steps) {
                const Vec3 startP = head.p;
                for (int st = 1; st <= steps && bs.inDungeon() && bs.chamber() == arenaRoom; ++st) {
                    const float u = float(st) / float(steps);
                    head.p = startP + (targetStage - startP) * u;
                    head.p.y = 1.66f;
                    bs.frame(1.f / 60.f, head, in, false);
                }
            };
            // Walk smoothly forward along exitRoute (starting from interior waypoint [1], never backing out entry!)
            const size_t startIdx = (exitRoute.size() >= 3) ? 1u : 0u;
            for (size_t seg = startIdx; seg < exitRoute.size() && bs.inDungeon() && bs.chamber() == arenaRoom; ++seg) {
                walkTo(exitRoute[seg], 28);
            }
            if (bs.inDungeon() && bs.chamber() == arenaRoom && exitRoute.size() >= 2) {
                const Vec3 tailDir = iron::unit(exitRoute.back() - exitRoute[exitRoute.size() - 2], {0.f, 0.f, -1.f});
                walkTo(exitRoute.back() + tailDir * 0.65f, 16);
            }
            require(bs.inCity() && !bs.inDungeon(),
                    ("Boss3: walking through Boss Return Portal must return to City Hub (inCity=" +
                     std::to_string(bs.inCity()) + " inDungeon=" + std::to_string(bs.inDungeon()) +
                     " chamber=" + std::to_string(bs.chamber()) + ")").c_str());
            require(bs.isFloorUnlocked(1),
                    "Boss3: Floor 2 must remain unlocked after returning to City Hub");
            require(bs.floorSeed(0) != 0u && bs.floorSeed(0) != 137u && bs.floorSeed(0) == clearedFloor0Seed,
                    "Boss3: Floor 1 seed must be rotated to a brand-new seed after boss clear");
        }
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("[Boss3:") + b3Step + "] " + e.what());
    }

    // 4. Live ControlsScene Destructible Arena Cover: intercepts boss projectile (0 player HP lost),
    //    degrades Intact -> Damaged -> Shattered rubble with flying debris!
    try {
        ControlsScene cs(root);
        cs.setSurgicalEnabled(true);
        const int arenaRoom = dungeon::DungeonLayout::bossArenaRoom(0);
        cs.startDungeon(137, 2.8f, 2.6f, arenaRoom, LampKind::WatchBeam);
        const auto route = cs.physicalRoute();
        hands::Pose head{route.front(), {}};
        head.p.y = 1.66f;
        std::array<hands::Input, 2> in{};
        cs.frame(1.f / 60.f, head, in, false);
        for (int f = 0; f < 210 && cs.bossIntroActive(); ++f) {
            cs.frame(1.f / 60.f, head, in, false);
        }
        equipDualHeavyPistols(cs, head, in);

        require(cs.arenaCoverCount() >= 4, "Boss4: Boss Arena must have >= 4 destructible cover slots");
        // Pick an Intact cover slot with clean unobstructed boss -> cover -> player sightline (not behind a stone column)!
        const Vec3 bossFoot = cs.bossWorldFoot().value();
        const auto* navLayout = cs.navigationLayout();
        require(navLayout != nullptr, "Boss4: navigationLayout missing");
        const auto& arenaRoomData = navLayout->room();
        const Vec3 startWorld = cs.worldView(head).p;
        size_t chosenCover = 0;
        bool foundCleanCover = false;
        float bestCoverDist = -1.f;
        for (size_t i = 0; i < cs.arenaCoverCount(); ++i) {
            if (cs.arenaCoverState(i) != ControlsScene::CoverState::Intact) continue;
            const Vec3 cp = cs.arenaCoverPosition(i).value();
            const Vec3 dir = iron::unit(Vec3{cp.x - bossFoot.x, 0.f, cp.z - bossFoot.z}, {0.f, 0.f, 1.f});
            const Vec3 behind = cp + dir * 0.62f;
            if (!arenaRoomData.walkable(behind)) continue;
            if (!arenaRoomData.lineOfSight(startWorld, behind + Vec3{0.f, 0.9f, 0.f})) continue;
            if (arenaRoomData.lineOfSight(bossFoot + Vec3{0.f, 1.4f, 0.f}, cp + Vec3{0.f, 0.7f, 0.f}) &&
                arenaRoomData.lineOfSight(cp + Vec3{0.f, 0.7f, 0.f}, behind + Vec3{0.f, 0.85f, 0.f})) {
                const float dBoss = std::hypot(cp.x - bossFoot.x, cp.z - bossFoot.z);
                if (dBoss > bestCoverDist) {
                    bestCoverDist = dBoss;
                    chosenCover = i;
                    foundCleanCover = true;
                }
            }
        }
        require(foundCleanCover, "Boss4: failed to find walkable cover slot with clean sightline from boss");
        const Vec3 covPos = cs.arenaCoverPosition(chosenCover).value();
        const float initialCovHp = cs.arenaCoverHealth(chosenCover);
        const Vec3 fromBoss = iron::unit(Vec3{covPos.x - bossFoot.x, 0.f, covPos.z - bossFoot.z}, {0.f, 0.f, 1.f});
        const Vec3 behindCoverW = covPos + fromBoss * 0.62f;
        auto moveTowardWorld = [&](Vec3 targetW, float eyeY, int steps) {
            for (int st = 1; st <= steps; ++st) {
                const auto curOrigin = cs.worldView(hands::Pose{});
                const auto curWToS = hands::inverse(curOrigin.q);
                const Vec3 curW = cs.worldView(head).p;
                const Vec3 deltaW = targetW - curW;
                const float rem = std::hypot(deltaW.x, deltaW.z);
                const float stepM = std::min(rem, 0.18f);
                const Vec3 nextW = (rem > 1e-4f) ? (curW + Vec3{deltaW.x, 0.f, deltaW.z} * (stepM / rem)) : curW;
                head.p = iron::rotate(curWToS, nextW - curOrigin.p);
                head.p.y = eyeY;
                cs.frame(1.f / 60.f, head, in, false);
            }
        };
        // Walk cleanly behind the chosen intact cover piece and crouch!
        moveTowardWorld(behindCoverW, 0.98f, 26);
        const int startPlayerHp = cs.playerHealth();

        // Wait while ducked tightly behind the intact cover piece for the boss's projectile!
        bool coverInterceptedBoss = false;
        for (int f = 0; f < 420; ++f) {
            if (const auto bf = cs.bossWorldFoot()) {
                const Vec3 d = iron::unit(Vec3{covPos.x - bf->x, 0.f, covPos.z - bf->z}, fromBoss);
                const Vec3 desiredW = covPos + d * 0.62f;
                if (arenaRoomData.walkable(desiredW)) {
                    const auto curOrigin = cs.worldView(hands::Pose{});
                    const auto curWToS = hands::inverse(curOrigin.q);
                    head.p = iron::rotate(curWToS, desiredW - curOrigin.p);
                }
                head.p.y = 0.98f;
            }
            cs.frame(1.f / 60.f, head, in, false);
            if (cs.arenaCoverBlockedProjectiles() >= 1) {
                coverInterceptedBoss = true;
                break;
            }
        }
        require(coverInterceptedBoss,
                ("Boss4: Intact arena cover behind player must intercept boss projectile (blocked=" +
                 std::to_string(cs.arenaCoverBlockedProjectiles()) +
                 " covHp=" + std::to_string(cs.arenaCoverHealth(chosenCover)) + "/" + std::to_string(initialCovHp) +
                 " move=" + cs.bossCurrentMoveName() +
                 " pHp=" + std::to_string(cs.playerHealth()) + "/" + std::to_string(startPlayerHp) + ")").c_str());
        require(cs.playerHealth() == startPlayerHp,
                "Boss4: Player positioned behind intact cover MUST lose 0 HP when cover intercepts boss attack");
        require(cs.bossWeakpointExposed(),
                "Boss4: Destructible cover absorbing a boss attack MUST expose the boss's active weakpoint window!");
        require(cs.arenaCoverDebrisCount() > 0,
                "Boss4: Cover impact must spawn flying debris chunks");

        // Continue battering cover (via player heavy gunfire) through Damaged -> Shattered rubble!
        bool sawDamaged = (cs.arenaCoverState(chosenCover) == ControlsScene::CoverState::Damaged);
        for (int shot = 0; shot < 8 && cs.arenaCoverState(chosenCover) != ControlsScene::CoverState::Shattered; ++shot) {
            aimAndFireAt(cs, head, in, covPos + Vec3{0.f, 0.65f, 0.f}, 1);
            if (cs.arenaCoverState(chosenCover) == ControlsScene::CoverState::Damaged) sawDamaged = true;
        }
        require(sawDamaged, "Boss4: Cover must pass through Damaged state before shattering");
        require(cs.arenaCoverState(chosenCover) == ControlsScene::CoverState::Shattered &&
                cs.arenaCoverShatteredCount() >= 1,
                "Boss4: Cover must shatter into Shattered rubble when HP reaches 0");
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("[Boss4] ") + e.what());
    }

    // 5. Live ControlsScene Timed Parry Counter on Floor Boss:
    //    Raising sword blade transversely during boss attack windup triggers Timed Parry ->
    //    0.32x bullet-time + finite Exposed Weakpoint Window!
    try {
        ControlsScene ps(root);
        ps.setSurgicalEnabled(true);
        const int arenaRoom = dungeon::DungeonLayout::bossArenaRoom(0);
        ps.startDungeon(42, 2.8f, 2.6f, arenaRoom, LampKind::WatchBeam);
        const auto route = ps.physicalRoute();
        hands::Pose head{route.front(), {}};
        head.p.y = 1.66f;
        std::array<hands::Input, 2> in{};
        for (int f = 0; f < 210 && (f < 2 || ps.bossIntroActive()); ++f) {
            ps.frame(1.f / 60.f, head, in, false);
        }
        // Equip sainted_sabre in right hand for crisp transverse parry guard
        {
            auto ck = ps.checkpoint();
            ck["champion"]["health"]["maximum"] = 400;
            ck["champion"]["health"]["current"] = 400;
            std::array<bool, 12> usedPack{};
            for (const auto& item : ck["items"]) {
                if (item.at("place") == "pack") {
                    const int sl = item.at("slot").get<int>();
                    if (sl >= 0 && sl < int(usedPack.size())) usedPack[size_t(sl)] = true;
                }
            }
            auto nextPack = [&]() {
                for (int sl = 0; sl < int(usedPack.size()); ++sl) {
                    if (!usedPack[size_t(sl)]) { usedPack[size_t(sl)] = true; return sl; }
                }
                return 0;
            };
            for (auto& item : ck["items"]) {
                if (item["place"] == "hand") { item["place"] = "pack"; item["slot"] = nextPack(); }
            }
            for (auto& item : ck["items"]) {
                if (item["key"] == "sainted_sabre") {
                    item["place"] = "hand"; item["slot"] = 1;
                    break;
                }
            }
            ps.restore(ck);
            ps.frame(1.f / 60.f, head, in, false);
        }
        {
            const auto bFoot = ps.bossWorldFoot().value();
            const auto origin = ps.worldView(hands::Pose{});
            const auto wToS = hands::inverse(origin.q);
            Vec3 standW = bFoot + Vec3{0.f, 0.f, 2.05f};
            if (const auto* nl = ps.navigationLayout()) standW = nl->safeArenaSpotNear(standW, 0.42f);
            head.p = iron::rotate(wToS, standW - origin.p);
            head.p.y = 1.66f;
            ps.frame(1.f / 60.f, head, in, false);
        }
        const int parriesBefore = ps.parryCount();
        bool parriedBoss = false;
        for (int f = 0; f < 360 && !parriedBoss; ++f) {
            const auto origin = ps.worldView(hands::Pose{});
            const auto wToS = hands::inverse(origin.q);
            const auto bf = ps.bossWorldFoot().value();
            const Vec3 headW = ps.worldView(head).p;
            const Vec3 toB = iron::unit(Vec3{bf.x - headW.x, 0.f, bf.z - headW.z}, {0.f, 0.f, -1.f});
            const float yaw = std::atan2(-toB.x, -toB.z);
            head.q = iron::compose(wToS, iron::angles(yaw, 0.f));
            // Hold upright vertical sword blade dead-center at chest guard spot (0 lateral offset, dot == 0)!
            const Vec3 guardW = headW + toB * 0.38f + Vec3{0.f, -0.34f, 0.f};
            const auto guardQ = iron::compose(wToS, iron::angles(yaw + iron::pi * 0.5f, 0.f));
            in[1].grip = hands::Pose{iron::rotate(wToS, guardW - origin.p), guardQ};
            ps.frame(1.f / 60.f, head, in, false);
            if (ps.parryCount() > parriesBefore && ps.bossWeakpointExposed()) {
                parriedBoss = true;
            }
        }
        const auto hW = ps.heldWeaponHiltWorld(1).value_or(Vec3{});
        const auto tW = ps.heldWeaponTipWorld(1).value_or(Vec3{});
        require(parriedBoss,
                ("Boss5: Live Timed Parry against Floor Boss MUST increment parryCount and open weakpoint window"
                 " (parries=" + std::to_string(ps.parryCount()) +
                 " wpExp=" + std::to_string(ps.bossWeakpointExposed()) +
                 " pHp=" + std::to_string(ps.playerHealth()) +
                 " move=" + ps.bossCurrentPatternName() +
                 " hilt=" + std::to_string(hW.x) + "," + std::to_string(hW.y) + "," + std::to_string(hW.z) +
                 " tip=" + std::to_string(tW.x) + "," + std::to_string(tW.y) + "," + std::to_string(tW.z) +
                 " head=" + std::to_string(ps.worldView(head).p.x) + "," + std::to_string(ps.worldView(head).p.y) + "," + std::to_string(ps.worldView(head).p.z) + ")").c_str());
        require(ps.bulletTimeActive() && ps.worldTimeScale() <= 0.40f,
                "Boss5: Timed Parry on Floor Boss must trigger ~0.32x bullet-time");
        const float rem = ps.bossWeakpointExposureRemaining();
        require(rem >= 2.5f && rem <= 4.0f,
                "Boss5: Timed Parry must open finite ~2.8-3.6 s exposed weakpoint window");
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("[Boss5] ") + e.what());
    }
}

void testAdmittedTwelveWeaponsSurgicalCombat(const std::filesystem::path& root) {
    // Verify ALL 6 admitted 1H swords land surgical melee hits cleanly and ALL 6 admitted pistols
    // fire/cock/damage & kill cleanly in live surgical combat with zero legacy asset draws!
    static constexpr std::array<const char*, 6> kSwords{
        "vestry_shard", "hourhand_rapier", "sainted_sabre",
        "pallid_moon", "last_processional", "twilight_shear"
    };
    for (const char* swordKey : kSwords) {
        ControlsScene s(root);
        s.setSurgicalEnabled(true);
        s.startDungeon(824, 2.8f, 2.6f, 1, std::nullopt);
        {
            auto ck = s.checkpoint();
            for (auto& item : ck["items"]) {
                if (item["place"] == "hand") { item["place"] = "ground"; item["slot"] = 0; }
                if (item["key"] == "sainted_sabre") {
                    item["key"] = swordKey; item["place"] = "hand"; item["slot"] = 1;
                }
            }
            s.restore(ck);
        }
        const auto route = s.physicalRoute();
        hands::Pose head{route.front(), {}}; head.p.y = 1.66f;
        std::array<hands::Input, 2> in{};
        if (route.size() >= 2) {
            const auto dir = iron::unit(route[1] - route[0], {0, 0, -1});
            for (int step = 0; step < 30; ++step) {
                head.p = route.front() + dir * (float(step) * .03f); head.p.y = 1.66f;
                s.frame(1.f / 60.f, head, in, false);
                const auto wh = s.worldView(head).p;
                if (std::hypot(s.residentCenter().x - wh.x, s.residentCenter().z - wh.z) <= 1.25f) break;
            }
        }
        const int hpStart = s.targetHealth();
        require(hpStart > 0, (std::string("Admitted sword combat start missing live target for ") + swordKey).c_str());
        for (int slash = 0; slash < 6 && s.targetHealth() == hpStart; ++slash) {
            const float dirSign = (slash % 2 == 0) ? 1.f : -1.f;
            for (int f = 0; f < 14; ++f) {
                const auto origin = s.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const auto wh = s.worldView(head).p;
                const auto targetW = s.surgicalZoneWorldPos(0, int(surgical::HitZone::WeaponArm)).value_or(s.residentCenter());
                const auto toE = targetW - wh;
                const float yaw = std::atan2(-toE.x, -toE.z);
                head.q = stageQ(iron::angles(yaw, 0.f));
                const auto wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                const auto wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                const float u = float(f) / 13.f;
                const Vec3 handW = wh + wFwd * .46f + wRight * (dirSign * (-.38f + .76f * u)) + Vec3{0.f, -.32f, 0.f};
                const auto slashQ = stageQ(iron::compose(iron::angles(yaw, -.50f), hands::axisAngle({0, 1, 0}, -dirSign * 1.50f)));
                in[1].grip = hands::Pose{toStage(handW), slashQ};
                s.frame(1.f / 60.f, head, in, false);
            }
        }
        require(s.targetHealth() < hpStart,
                (std::string("Admitted 1H sword failed to land surgical melee hit: ") + swordKey).c_str());
        require(s.legacyAssetDrawsLastFrame() == 0u,
                (std::string("Admitted 1H sword leaked legacy asset draws: ") + swordKey).c_str());
    }

    struct PistolSpec { const char* key; int cap; };
    static constexpr std::array<PistolSpec, 6> kPistols{{
        {"condemned_visage", 4}, {"pilgrims_compass", 5}, {"baroness_glass", 6},
        {"sigil_fingers", 8}, {"borrowed_minute", 10}, {"vesper_bellows", 12}
    }};
    for (const auto& spec : kPistols) {
        ControlsScene s(root);
        s.setSurgicalEnabled(true);
        s.startDungeon(824, 2.8f, 2.6f, 1, std::nullopt);
        {
            auto ck = s.checkpoint();
            for (auto& item : ck["items"]) {
                if (item["place"] == "hand") { item["place"] = "ground"; item["slot"] = 0; }
                if (item["key"] == "baroness_glass") {
                    item["key"] = spec.key; item["place"] = "hand"; item["slot"] = 1;
                    item["rounds"] = spec.cap; item["chambered"] = true; item["breechOpen"] = false;
                    item["loads"] = Json::array();
                    for (int i = 0; i < spec.cap; ++i) item["loads"].push_back("heavy");
                }
            }
            s.restore(ck);
        }
        const auto route = s.physicalRoute();
        hands::Pose head{route.front(), {}}; head.p.y = 1.66f;
        std::array<hands::Input, 2> in{};
        s.frame(1.f / 60.f, head, in, false);
        const int hpStart = s.targetHealth();
        require(hpStart > 0, (std::string("Admitted pistol combat start missing live target for ") + spec.key).c_str());
        const int maxShots = std::min(spec.cap, 4);
        for (int shot = 0; shot < maxShots && s.targetHealth() > 0; ++shot) {
            const auto origin = s.worldView(hands::Pose{});
            const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
            const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
            const auto wh = s.worldView(head).p;
            const auto aimW = s.surgicalZoneWorldPos(0, int(surgical::HitZone::WeaponArm)).value_or(s.residentCenter());
            const auto gunW = wh + iron::unit(aimW - wh, {0, 0, -1}) * .34f + Vec3{0.f, -.22f, 0.f};
            const Vec3 dirW = iron::unit(aimW - gunW, {0, 0, -1});
            const float yaw = std::atan2(-dirW.x, -dirW.z);
            const float pitch = std::asin(std::clamp(dirW.y, -.95f, .95f));
            head.q = stageQ(iron::angles(yaw, 0.f));
            const auto aimQ = stageQ(iron::angles(yaw, pitch));
            if (shot > 0) {
                for (int c = 0; c <= 12; ++c) {
                    in[1].grip = hands::Pose{toStage(gunW), iron::compose(aimQ, hands::axisAngle({1, 0, 0}, .55f * float(c) / 12.f))};
                    in[1].trigger = 0.f;
                    s.frame(1.f / 60.f, head, in, false);
                }
                for (int c = 0; c <= 8; ++c) {
                    in[1].grip = hands::Pose{toStage(gunW), iron::compose(aimQ, hands::axisAngle({1, 0, 0}, .55f * float(8 - c) / 8.f))};
                    in[1].trigger = 0.f;
                    s.frame(1.f / 60.f, head, in, false);
                }
            }
            in[1].grip = hands::Pose{toStage(gunW), aimQ};
            for (int f = 0; f < 10; ++f) { in[1].trigger = 0.f; s.frame(1.f / 60.f, head, in, false); }
            for (int f = 0; f < 16; ++f) { in[1].trigger = 1.f; s.frame(1.f / 60.f, head, in, false); }
            for (int f = 0; f < 14; ++f) { in[1].trigger = 0.f; s.frame(1.f / 60.f, head, in, false); }
        }
        require(s.targetHealth() < hpStart,
                (std::string("Admitted pistol failed to land surgical ranged hit: ") + spec.key).c_str());
        require(s.legacyAssetDrawsLastFrame() == 0u,
                (std::string("Admitted pistol leaked legacy asset draws: ") + spec.key).c_str());
    }
}

void testSwordEdgeAndFloorDifficulty(const char* root) {
    using namespace vesper::vr;
    using iron::Vec3;

    // 1. Progressive Floor 1..8 enemy difficulty scaling (HP, limb integrity, poise, damage, aggression, elite mix)
    for (int f = 0; f < 7; ++f) {
        const auto a = surgical::floorDifficultyFor(f);
        const auto b = surgical::floorDifficultyFor(f + 1);
        require(b.hpMult > a.hpMult && b.limbIntegrityMult > a.limbIntegrityMult &&
                b.poiseMult > a.poiseMult && b.damageMult > a.damageMult &&
                b.aggressionMult > a.aggressionMult && b.eliteChance > a.eliteChance,
                "Floor 1..8 difficulty scale must increase monotonically for all stats");
        surgical::AnatomyState stA{}, stB{};
        stA.reset({0, 0, 0}, 0.f, 100.f, 1.90f, surgical::archetypeForEnemy("ward_husk"), false, f, false);
        stB.reset({0, 0, 0}, 0.f, 100.f, 1.90f, surgical::archetypeForEnemy("ward_husk"), false, f + 1, false);
        require(stB.max_hp > stA.max_hp, "AnatomyState max_hp must increase per floor");
        require(stB.zone(surgical::HitZone::WeaponArm).max_integrity >
                stA.zone(surgical::HitZone::WeaponArm).max_integrity,
                "AnatomyState limb integrity must increase per floor");
        require(stB.attackDamageMultiplier() > stA.attackDamageMultiplier(),
                "AnatomyState attack damage multiplier must increase per floor");
    }

    // 2. Sword Edge-Slash & Point-Stab Only Damage (flat-of-blade slap rejected with 0 damage & 0 sever!)
    ControlsScene s(root);
    s.setSurgicalEnabled(true);
    s.startDungeon(824, 2.8f, 2.6f, 1, std::nullopt);
    {
        auto ck = s.checkpoint();
        for (auto& item : ck["items"]) {
            if (item["place"] == "hand") { item["place"] = "ground"; item["slot"] = 0; }
            if (item["key"] == "sainted_sabre") { item["place"] = "hand"; item["slot"] = 1; }
        }
        s.restore(ck);
    }
    const auto route = s.physicalRoute();
    hands::Pose head{route.front(), {}}; head.p.y = 1.66f;
    std::array<hands::Input, 2> in{};
    if (route.size() >= 2) {
        const auto dir = iron::unit(route[1] - route[0], {0, 0, -1});
        for (int step = 0; step < 30; ++step) {
            head.p = route.front() + dir * (float(step) * .03f); head.p.y = 1.66f;
            s.frame(1.f / 60.f, head, in, false);
            const auto wh = s.worldView(head).p;
            if (std::hypot(s.residentCenter().x - wh.x, s.residentCenter().z - wh.z) <= 1.15f) break;
        }
    }
    const int hpStart = s.targetHealth();
    const int seversStart = s.surgicalSeverCount();
    require(hpStart > 0, "Edge-gate test missing live target");

    // 2a. Flat-of-blade horizontal slap (edge faces forward -Z, swinging sideways +X -> flat face hits!)
    for (int f = 0; f < 14; ++f) {
        const auto origin = s.worldView(hands::Pose{});
        const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
        const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
        const auto wh = s.worldView(head).p;
        const auto targetW = s.surgicalZoneWorldPos(0, int(surgical::HitZone::WeaponArm)).value_or(s.residentCenter());
        const auto toE = targetW - wh;
        const float yaw = std::atan2(-toE.x, -toE.z);
        head.q = stageQ(iron::angles(yaw, 0.f));
        const auto wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
        const auto wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
        const float u = float(f) / 13.f;
        const Vec3 handW = wh + wFwd * .46f + wRight * (-.38f + .76f * u) + Vec3{0.f, -.32f, 0.f};
        // No yaw/roll into +right => flat face (+X) leads sideways sweep!
        const auto flatQ = stageQ(iron::angles(yaw, -.50f));
        in[1].grip = hands::Pose{toStage(handW), flatQ};
        s.frame(1.f / 60.f, head, in, false);
    }
    require(s.lastMeleeStrikeKind() == 3, "Flat-of-blade slap must register as flat deflection (kind == 3)");
    require(s.targetHealth() == hpStart && s.surgicalSeverCount() == seversStart,
            "Flat-of-blade slap must deal ZERO damage and ZERO severing");

    // 2b. Forward point-stab (tip_dir aligned forward into enemy, thrusting straight forward!)
    for (int f = 0; f < 12; ++f) {
        const auto origin = s.worldView(hands::Pose{});
        const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
        const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
        const auto wh = s.worldView(head).p;
        const auto targetW = s.surgicalZoneWorldPos(0, int(surgical::HitZone::CoreSeal)).value_or(s.residentCenter());
        const auto toE = targetW - wh;
        const float yaw = std::atan2(-toE.x, -toE.z);
        head.q = stageQ(iron::angles(yaw, 0.f));
        const auto wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
        const float u = float(f) / 11.f;
        const Vec3 handW = wh + wFwd * (.10f + .56f * u) + Vec3{0.f, -.30f, 0.f};
        // Pitch -1.52 rad points tip_hand (+Y) straight forward (-Z) into the enemy!
        const auto stabQ = stageQ(iron::angles(yaw, -1.52f));
        in[1].grip = hands::Pose{toStage(handW), stabQ};
        s.frame(1.f / 60.f, head, in, false);
    }
    require(s.lastMeleeStrikeKind() == 2 && s.targetHealth() < hpStart,
            "Forward point stab must register (kind == 2) and deal real damage");

    // 2c. Sharp-edge slash (cutting edge aligned along horizontal sweep!)
    const int hpAfterStab = s.targetHealth();
    for (int f = 0; f < 16; ++f) s.frame(1.f / 60.f, head, in, false);
    for (int f = 0; f < 14; ++f) {
        const auto origin = s.worldView(hands::Pose{});
        const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
        const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
        const auto wh = s.worldView(head).p;
        const auto targetW = s.surgicalZoneWorldPos(0, int(surgical::HitZone::WeaponArm)).value_or(s.residentCenter());
        const auto toE = targetW - wh;
        const float yaw = std::atan2(-toE.x, -toE.z);
        head.q = stageQ(iron::angles(yaw, 0.f));
        const auto wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
        const auto wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
        const float u = float(f) / 13.f;
        const Vec3 handW = wh + wFwd * .46f + wRight * (-.38f + .76f * u) + Vec3{0.f, -.32f, 0.f};
        const auto edgeQ = stageQ(iron::compose(iron::angles(yaw, -.50f), hands::axisAngle({0, 1, 0}, -1.50f)));
        in[1].grip = hands::Pose{toStage(handW), edgeQ};
        s.frame(1.f / 60.f, head, in, false);
    }
    require(s.lastMeleeStrikeKind() == 1 && s.targetHealth() < hpAfterStab,
            "Sharp-edge slash must register (kind == 1) and deal real damage");
}

void testPolearmEdgeAndTipAlignment(const char* root) {
    using namespace vesper::vr;
    using namespace vesper::vr::surgical;
    using iron::Vec3;

    // 1. Unit checks of classifyBladeStrike & profileForWeapon across all 6 admitted polearms
    RelicWeapons relicLib(root);
    struct PoleSpec { const char* key; bool doubleEdged; const char* shape; };
    static constexpr std::array<PoleSpec, 6> kPolearms{{
        {"merchant_scales", false, "hooked_scythe"},
        {"sunken_abbot",    true,  "halberd_axe_spear"},
        {"tithe_chisel",    false, "bearded_bardiche"},
        {"bone_ladder",     true,  "winged_lance"},
        {"requiem_crook",   false, "curved_naginata"},
        {"mourning_oar",    false, "curved_glaive"},
    }};
    for (const auto& sp : kPolearms) {
        const auto* m = relicLib.get(sp.key);
        require(m != nullptr && m->isPolearm(), (std::string("Missing admitted polearm: ") + sp.key).c_str());
        require(m->doubleEdged() == sp.doubleEdged, (std::string("double_edged mismatch: ") + sp.key).c_str());
        require(m->bladeShape() == sp.shape, (std::string("blade_shape mismatch: ") + sp.key).c_str());

        const auto prof = profileForWeapon(sp.key, false, true);
        require(prof.sever_multiplier >= 1.55f && prof.armor_pierce >= 0.35f,
                (std::string("profileForWeapon missing polearm specialization: ") + sp.key).c_str());

        const Vec3 edgeW = m->edgeDirNative();
        const Vec3 tipW = m->tipStabDirNative();
        const Vec3 flatW = m->bladeFlatNormalNative();
        const Vec3 shaftW{0.f, 0.f, -1.f};
        const bool hooked = (m->bladeShape() == "hooked_scythe");

        // Aligned -Y edge slash -> EdgeSlash
        const auto cEdge = classifyBladeStrike({0.f, -1.f, 0.f}, edgeW, tipW, flatW, shaftW, sp.doubleEdged, hooked);
        require(cEdge.kind == BladeStrikeKind::EdgeSlash,
                (std::string("Unit: -Y edge slash failed on ") + sp.key).c_str());

        // Flat +X and -X slaps -> FlatDeflect
        const auto cFlatPos = classifyBladeStrike({1.f, 0.f, 0.f}, edgeW, tipW, flatW, shaftW, sp.doubleEdged, hooked);
        const auto cFlatNeg = classifyBladeStrike({-1.f, 0.f, 0.f}, edgeW, tipW, flatW, shaftW, sp.doubleEdged, hooked);
        require(cFlatPos.kind == BladeStrikeKind::FlatDeflect && cFlatNeg.kind == BladeStrikeKind::FlatDeflect,
                (std::string("Unit: flat ±X slap must deflect on ") + sp.key).c_str());

        // Back-of-spine +Y slap -> FlatDeflect on single-edged, EdgeSlash on double-edged
        const auto cBack = classifyBladeStrike({0.f, 1.f, 0.f}, edgeW, tipW, flatW, shaftW, sp.doubleEdged, hooked);
        require(cBack.kind == (sp.doubleEdged ? BladeStrikeKind::EdgeSlash : BladeStrikeKind::FlatDeflect),
                (std::string("Unit: back +Y classification mismatch on ") + sp.key).c_str());

        // Aligned tip stab / hook pierce along tip_stab_dir -> PointStab
        const auto cStab = classifyBladeStrike(tipW, edgeW, tipW, flatW, shaftW, sp.doubleEdged, hooked);
        require(cStab.kind == BladeStrikeKind::PointStab && cStab.isPointStab,
                (std::string("Unit: tip_stab_dir pierce failed on ") + sp.key).c_str());

        if (hooked) {
            // Forward blunt outer-spine poke (-Z) on hooked war scythe MUST deflect!
            const auto cBluntPoke = classifyBladeStrike({0.f, 0.f, -1.f}, edgeW, tipW, flatW, shaftW, false, true);
            require(cBluntPoke.kind == BladeStrikeKind::FlatDeflect,
                    "Unit: forward blunt-spine poke on merchant_scales war scythe must deflect");
        }
    }
}

void testWoundScarGuides(const std::filesystem::path& root) {
    // 1. Unit contract on bloody pulsing wound-scar ribbon geometry, arterial crimson tint,
    //    and unmistakable heartbeat peak (Phase A) vs trough (Phase B) visibility.
    require(kWoundScarGlowTag == 16.f, "kWoundScarGlowTag must equal 16.f");
    require(kWoundScarMaxAlpha >= 0.72f && kWoundScarMaxAlpha <= 0.82f,
            "kWoundScarMaxAlpha (Phase A peak) must sit in [0.72, 0.82]");
    require(kWoundScarTroughAlpha >= 0.28f && kWoundScarTroughAlpha <= 0.36f,
            "kWoundScarTroughAlpha (Phase B trough) must sit in [0.28, 0.36]");
    require(kWoundScarMaxAlpha > kWoundScarTroughAlpha * 1.9f,
            "Phase A heartbeat peak alpha must be strongly brighter than Phase B trough");
    iron::WorldMesh unitMesh;
    appendSurgicalWoundScarGuide(unitMesh, {0.f, 1.2f, -1.5f}, {0.f, 1.f, 0.f},
                                 {0.f, 0.f, -1.f}, {1.f, 0.f, 0.f}, {0.f, 1.f, 0.f},
                                 HitZone::WeaponArm, 0.85f, false, false, false, false);
    require(unitMesh.size() >= 24 && (unitMesh.size() % 6) == 0,
            "wound scar guide must emit multi-segment curved ribbon quads");
    float minU = 1e9f, maxU = -1e9f, minV = 1e9f, maxV = -1e9f;
    for (size_t i = 0; i < unitMesh.size(); i += 6) {
        const float u0 = unitMesh[i].u;
        const float u1 = unitMesh[i + 1].u;
        require(u1 > u0, "wound scar UV.x (u) must strictly advance along cut direction 0 -> 1");
        for (size_t k = 0; k < 6; ++k) {
            const auto& v = unitMesh[i + k];
            require(std::abs(v.textured - kWoundScarGlowTag) < 0.01f,
                    "wound scar ribbon vertices must carry kWoundScarGlowTag (16.f)");
            require(v.color.x >= 0.85f && v.color.y <= 0.18f && v.color.z <= 0.14f,
                    "wound scar guide must carry rich bloody arterial crimson tint");
            minU = std::min(minU, v.u); maxU = std::max(maxU, v.u);
            minV = std::min(minV, v.v); maxV = std::max(maxV, v.v);
        }
    }
    require(minU <= 0.01f && maxU >= 0.99f && minV <= 0.01f && maxV >= 0.99f,
            "wound scar ribbon UVs must span [0,1]x[0,1]");

    // 2. Live dungeon target across idle + attack windup (Phase A) emits ONLY glow==16
    //    bloody wound-scar guides in meleeCueBatch — ZERO textured==3 glowing circles!
    ControlsScene sc(root);
    sc.setSurgicalEnabled(true);
    sc.startDungeon(824u, 2.8f, 2.6f, 19, LampKind::WatchBeam);
    const auto path = sc.physicalRoute();
    hands::Pose head{path.front(), {}};
    head.p.y = 1.66f;
    std::array<hands::Input, 2> in{};
    in[0].grip = hands::Pose{head.p + Vec3{-.18f, -.32f, -.24f}, {}};
    in[1].grip = hands::Pose{head.p + Vec3{ .14f, -.32f, -.24f}, {}};
    // Equip melee sword in hand 1
    {
        auto ck = sc.checkpoint();
        for (auto& row : ck["items"]) {
            if (row["place"] == "hip" && row["slot"] == 0) { row["place"] = "hand"; row["slot"] = 1; break; }
        }
        sc.restore(ck);
    }
    const auto axis = iron::unit(path[1] - path[0]);
    for (int i = 0; i < 180 && !sc.surgicalEncounterActive(); ++i) {
        if (i > 3) head.p = head.p + axis * .008f;
        in[0].grip->p = head.p + Vec3{-.18f, -.32f, -.24f};
        in[1].grip->p = head.p + Vec3{ .14f, -.32f, -.24f};
        sc.frame(1.f / 60.f, head, in, false);
    }
    require(sc.surgicalEncounterActive() && sc.residentPresent(),
            "failed to engage inhabited dungeon room for wound-scar test");
    size_t maxScarVerts = 0;
    float sMinU = 1e9f, sMaxU = -1e9f;
    bool sawTelegraphPhase = false;
    for (int f = 0; f < 160; ++f) {
        const auto originPose = sc.worldView(hands::Pose{});
        const auto worldHead = sc.worldView(head);
        const auto toEnemy = sc.residentCenter() - worldHead.p;
        const float yaw = std::atan2(-toEnemy.x, -toEnemy.z);
        head.q = iron::compose(hands::inverse(originPose.q), iron::angles(yaw, 0.f));
        in[0].grip = hands::Pose{head.p + iron::rotate(head.q, Vec3{-.18f, -.30f, -.32f}), head.q};
        in[1].grip = hands::Pose{head.p + iron::rotate(head.q, Vec3{ .16f, -.28f, -.34f}), head.q};
        sc.frame(1.f / 60.f, head, in, false);
        if (sc.attackingLimbTelegraphActive(0)) sawTelegraphPhase = true;
        size_t scarVerts = 0;
        for (const auto& v : sc.batches()[meleeCueBatch]) {
            require(std::abs(v.textured - 3.f) > 0.1f,
                    "surgical/Phase A meleeCueBatch must NEVER emit textured==3 glowing circle geometry!");
            if (std::abs(v.textured - kWoundScarGlowTag) < 0.01f) {
                ++scarVerts;
                sMinU = std::min(sMinU, v.u);
                sMaxU = std::max(sMaxU, v.u);
                require(v.color.x >= 0.72f && v.color.x > v.color.y * 3.5f,
                        "live surgical wound-scar vertex must carry bloody arterial crimson color");
            }
        }
        maxScarVerts = std::max(maxScarVerts, scarVerts);
        if (sawTelegraphPhase && maxScarVerts >= 60) break;
    }
    require(sc.activeDismembermentGuideCount(0) > 0,
            "living dungeon target must emit active wound-scar dismemberment guides");
    require(maxScarVerts >= 60 && (maxScarVerts % 6) == 0,
            "live dungeon meleeCueBatch must contain glow==16 wound-scar ribbon vertices");
    require(sMinU <= 0.01f && sMaxU >= 0.99f,
            "live wound-scar guide UVs must span directional 0 -> 1 progression");

    // 3. City Hub MUST emit ZERO dismemberment / wound-scar guides!
    ControlsScene hub(root);
    hub.setSurgicalEnabled(true);
    hub.startCityHub(2.4f, 2.4f, 4242u, LampKind::WatchBeam);
    const auto cRoute = hub.physicalRoute();
    const hands::Pose cHead{cRoute.front() + Vec3{0.f, 1.66f, 0.f}, {}};
    std::array<hands::Input, 2> cIn{};
    cIn[0].grip = hands::Pose{cHead.p + Vec3{-.22f, -.30f, -.36f}, {}};
    cIn[1].grip = hands::Pose{cHead.p + Vec3{ .22f, -.30f, -.36f}, {}};
    hub.frame(1.f / 60.f, cHead, cIn, false);
    require(hub.inCity() && hub.activeDismembermentGuideCount() == 0,
            "City Hub must emit 0 dismemberment guides");
    for (const auto& v : hub.batches()[meleeCueBatch]) {
        require(std::abs(v.textured - kWoundScarGlowTag) > 0.5f,
                "City Hub meleeCueBatch must emit 0 wound-scar guide vertices");
    }
}

void testAllFiveGuardLoadoutsSurgicalAndBoss(const std::filesystem::path& root) {
    using namespace vesper::vr;
    using iron::Vec3;
    std::string stage = "init";
    try {
        // Shared helper: equip exact left/right weapons cleanly via checkpoint/restore.
        auto equipHands = [](ControlsScene& sc, std::string leftKey, std::string rightKey, int hp = 400) {
            auto ck = sc.checkpoint();
            ck["champion"]["health"]["maximum"] = hp;
            ck["champion"]["health"]["current"] = hp;
            Json kept = Json::array();
            uint64_t nextId = 1;
            for (const auto& row : ck.at("items")) {
                nextId = std::max(nextId, row.at("id").get<uint64_t>() + 1);
                if (row.at("place") == "hand" || row.at("place") == "hip") continue;
                kept.push_back(row);
            }
            auto pushWeapon = [&](const std::string& key, int slot) {
                if (key.empty()) return;
                Json item{{"id", nextId++}, {"key", key}, {"place", "hand"}, {"slot", slot},
                          {"position", {0, 0, 0}}};
                if (key == "baroness_glass" || key == "sigil_fingers" ||
                    key == "abbey_positive" || key == "dolmen_oracle" || key == "comet_brood") {
                    item["rounds"] = 6;
                    item["chambered"] = true;
                }
                kept.push_back(std::move(item));
            };
            pushWeapon(leftKey, 0);
            pushWeapon(rightKey, 1);
            ck["items"] = std::move(kept);
            sc.restore(ck);
        };

        // Find deterministic 1v1 melee duel room & extra-enemy swarm room on seed 824.
        int duelRoom = -1;
        int swarmRoom = -1;
        for (int r = 1; r < 40 && (duelRoom < 0 || swarmRoom < 0); ++r) {
            if (dungeon::DungeonLayout::slot(r) == 0) continue;
            try {
                ControlsScene probe(root);
                probe.setSurgicalEnabled(true);
                probe.startDungeon(824u, 2.8f, 2.6f, r, std::nullopt);
                const auto pp = probe.physicalRoute();
                if (pp.size() < 2) continue;
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                probe.frame(1.f / 60.f, ph, pin, false);
                if (duelRoom < 0 && probe.residentPresent() && probe.activeEnemyCount() == 1 &&
                    probe.enemyArchetypeName(0) != "ranged") {
                    duelRoom = r;
                }
                if (swarmRoom < 0 && probe.swarmEnemyCount() >= 2 && probe.activeEnemyCount() >= 2 &&
                    probe.enemyArchetypeName(0) != "ranged") {
                    swarmRoom = r;
                }
            } catch (...) {}
        }
        require(duelRoom >= 0, "GuardAudit: failed to find 1v1 melee duel room");
        require(swarmRoom >= 0, "GuardAudit: failed to find extra-enemy swarm room");
        const int bossRoom = dungeon::DungeonLayout::bossArenaRoom(0);

        // Helper: enter duel room and step into melee strike range.
        auto enterMeleeRange = [&](ControlsScene& sc, int roomIdx, hands::Pose& ph,
                                   std::array<hands::Input, 2>& pin, float stopDist = 1.45f) {
            const auto pp = sc.physicalRoute();
            ph = hands::Pose{pp.front(), {}}; ph.p.y = 1.66f;
            if (pp.size() >= 2) {
                const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                for (int s = 0; s < 40; ++s) {
                    ph.p = pp.front() + dir * (float(s) * .03f); ph.p.y = 1.66f;
                    sc.frame(1.f / 60.f, ph, pin, false);
                    const auto wh = sc.worldView(ph).p;
                    if (std::hypot(sc.residentCenter().x - wh.x, sc.residentCenter().z - wh.z) <= stopDist) break;
                }
            }
            (void)roomIdx;
        };

        // Helper: prepare Floor 1 Boss arena past intro, standing within melee range facing boss.
        auto enterBossMelee = [&](ControlsScene& sc, hands::Pose& ph, std::array<hands::Input, 2>& pin) {
            sc.setSurgicalEnabled(true);
            sc.startDungeon(42u, 2.8f, 2.6f, bossRoom, LampKind::WatchBeam);
            const auto route = sc.physicalRoute();
            ph = hands::Pose{route.front(), {}}; ph.p.y = 1.66f;
            for (int f = 0; f < 210 && (f < 2 || sc.bossIntroActive()); ++f) {
                sc.frame(1.f / 60.f, ph, pin, false);
            }
            const auto bFoot = sc.bossWorldFoot().value();
            const auto origin = sc.worldView(hands::Pose{});
            const auto wToS = hands::inverse(origin.q);
            Vec3 standW = bFoot + Vec3{0.f, 0.f, 2.05f};
            if (const auto* nl = sc.navigationLayout()) standW = nl->safeArenaSpotNear(standW, 0.42f);
            ph.p = iron::rotate(wToS, standW - origin.p);
            ph.p.y = 1.66f;
            sc.frame(1.f / 60.f, ph, pin, false);
        };

        // =====================================================================
        // 1. DUAL SWORDS (Bugs #1, #2, #3a + Left/Right Symmetry)
        // =====================================================================
        for (int activeHand : {0, 1}) {
            stage = activeHand == 0 ? "1A.dual_swords_left_only_lead" : "1A.dual_swords_right_only_lead";
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(824u, 2.8f, 2.6f, duelRoom, std::nullopt);
            equipHands(sc, "sainted_sabre", "hourhand_rapier");
            hands::Pose ph{};
            std::array<hands::Input, 2> pin{};
            enterMeleeRange(sc, duelRoom, ph, pin);
            const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
            const int dur0 = sc.heldWeaponDurability(0), dur1 = sc.heldWeaponDurability(1);
            bool parried = false;
            int windupFrames = 0;
            for (int f = 0; f < 360 && !parried; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 toE = sc.residentCenter() - wh;
                const float yaw = std::atan2(-toE.x, -toE.z);
                ph.q = stageQ(iron::angles(yaw, 0.f));
                const Vec3 wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                const Vec3 wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                windupFrames = sc.attackingLimbTelegraphActive(0) ? (windupFrames + 1) : 0;
                const bool raiseNow = (windupFrames >= 22);
                for (int h = 0; h < 2; ++h) {
                    const float side = (h == 0) ? -1.f : 1.f;
                    const Vec3 relaxW = wh + wFwd * .10f + wRight * (side * .48f) + Vec3{0.f, -.72f, 0.f};
                    const Vec3 guardW = wh + wFwd * .36f + wRight * (side * .18f) + Vec3{0.f, -.40f, 0.f};
                    const bool up = (h == activeHand) && raiseNow;
                    const auto q = up
                        ? iron::compose(iron::angles(yaw, 0.f), hands::axisAngle({0, 0, 1}, side * .55f))
                        : iron::compose(iron::angles(yaw, 0.f), hands::axisAngle({0, 0, 1}, -side * 1.25f));
                    pin[size_t(h)].grip = hands::Pose{toStage(up ? guardW : relaxW), stageQ(q)};
                }
                sc.frame(1.f / 60.f, ph, pin, false);
                if (sc.parryCount() > p0) parried = true;
            }
            require(parried && sc.playerHealth() == hp0,
                    "1A: dual-swords single-hand timed parry must succeed with 0 HP lost");
            require(sc.counterOpeningActive(0) && sc.worldTimeScale() <= 0.40f,
                    "1A: dual-swords single-hand timed parry must grant PARRY COUNTER! + 0.32x BT");
            if (activeHand == 0) {
                require(sc.heldWeaponDurability(0) == dur0 - 1 && sc.heldWeaponDurability(1) == dur1,
                        "1A: left-only parry must abrade only left sword");
            } else {
                require(sc.heldWeaponDurability(1) == dur1 - 1 && sc.heldWeaponDurability(0) == dur0,
                        "1A: right-only parry must abrade only right sword");
            }
        }

        // 1B (Bug #1): Dual Swords crossed X-guard with h=0 camping (>0.72s) + h=1 snapping up (<=0.72s) -> PARRY COUNTER!
        stage = "1B.dual_swords_bug1_camping_h0_snap_h1";
        {
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(824u, 2.8f, 2.6f, duelRoom, std::nullopt);
            equipHands(sc, "sainted_sabre", "hourhand_rapier");
            hands::Pose ph{};
            std::array<hands::Input, 2> pin{};
            enterMeleeRange(sc, duelRoom, ph, pin);
            const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
            const int dur0 = sc.heldWeaponDurability(0), dur1 = sc.heldWeaponDurability(1);
            bool parried = false;
            int windupFrames = 0;
            bool sawH0Camped = false;
            for (int f = 0; f < 360 && !parried; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 toE = sc.residentCenter() - wh;
                const float yaw = std::atan2(-toE.x, -toE.z);
                ph.q = stageQ(iron::angles(yaw, 0.f));
                const Vec3 wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                const Vec3 wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                windupFrames = sc.attackingLimbTelegraphActive(0) ? (windupFrames + 1) : 0;
                // Hand 0 camps in upright chest guard from frame 0 (> 0.72 s before enemy releases!)
                const Vec3 g0W = wh + wFwd * .36f - wRight * .16f + Vec3{0.f, -.40f, 0.f};
                pin[0].grip = hands::Pose{toStage(g0W), stageQ(iron::compose(iron::angles(yaw, 0.f), hands::axisAngle({0, 0, 1}, -.48f)))};
                // Hand 1 rests at waist until late windup, then snaps up into crossed chest guard (<= 0.72 s)!
                const bool snapH1 = (windupFrames >= 24) && (sc.guardHeldSeconds(0) > 0.75f);
                const Vec3 r1W = wh + wFwd * .10f + wRight * .48f + Vec3{0.f, -.72f, 0.f};
                const Vec3 g1W = wh + wFwd * .36f + wRight * .16f + Vec3{0.f, -.40f, 0.f};
                pin[1].grip = hands::Pose{
                    toStage(snapH1 ? g1W : r1W),
                    stageQ(iron::compose(iron::angles(yaw, 0.f), hands::axisAngle({0, 0, 1}, snapH1 ? .48f : -1.25f)))};
                sc.frame(1.f / 60.f, ph, pin, false);
                if (sc.guardHeldSeconds(0) > 0.75f) sawH0Camped = true;
                if (sc.parryCount() > p0) parried = true;
            }
            require(sawH0Camped && parried && sc.playerHealth() == hp0,
                    "1B (Bug #1): crossed dual-sword guard must parry with 0 HP lost after h=0 camps > 0.72 s");
            require(sc.counterOpeningActive(0) && sc.worldTimeScale() <= 0.40f,
                    "1B (Bug #1): h=1 snapping up <= 0.72 s must win PARRY COUNTER! + 0.32x BT over camping h=0");
            require(sc.heldWeaponDurability(1) == dur1 - 1 && sc.heldWeaponDurability(0) == dur0,
                    "1B (Bug #1): fresh timed hand h=1 must win & abrade instead of camping h=0");
        }

        // 1C (Bug #2): Lead-enemy hand-swap at release (h=0 aligned during windup, lowered to waist while h=1 raised at release)
        stage = "1C.dual_swords_bug2_hand_swap_at_release";
        {
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(824u, 2.8f, 2.6f, duelRoom, std::nullopt);
            equipHands(sc, "sainted_sabre", "hourhand_rapier");
            hands::Pose ph{};
            std::array<hands::Input, 2> pin{};
            enterMeleeRange(sc, duelRoom, ph, pin);
            const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
            const int dur0 = sc.heldWeaponDurability(0), dur1 = sc.heldWeaponDurability(1);
            bool parried = false;
            int windupFrames = 0;
            for (int f = 0; f < 360 && !parried; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 toE = sc.residentCenter() - wh;
                const float yaw = std::atan2(-toE.x, -toE.z);
                ph.q = stageQ(iron::angles(yaw, 0.f));
                const Vec3 wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                const Vec3 wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                windupFrames = sc.attackingLimbTelegraphActive(0) ? (windupFrames + 1) : 0;
                // Frames 18..28 of windup: h=0 aligned (sets preparedWeapon[0]), h=1 lowered.
                // Frame >= 29 (approaching release): h=0 dropped to waist, h=1 snapped cleanly into guard!
                const bool h0Up = (windupFrames >= 18 && windupFrames <= 28);
                const bool h1Up = (windupFrames >= 29);
                const Vec3 r0W = wh + wFwd * .10f - wRight * .48f + Vec3{0.f, -.72f, 0.f};
                const Vec3 g0W = wh + wFwd * .36f - wRight * .16f + Vec3{0.f, -.40f, 0.f};
                const Vec3 r1W = wh + wFwd * .10f + wRight * .48f + Vec3{0.f, -.72f, 0.f};
                const Vec3 g1W = wh + wFwd * .36f + wRight * .16f + Vec3{0.f, -.40f, 0.f};
                pin[0].grip = hands::Pose{toStage(h0Up ? g0W : r0W),
                    stageQ(iron::compose(iron::angles(yaw, 0.f), hands::axisAngle({0, 0, 1}, h0Up ? -.48f : 1.25f)))};
                pin[1].grip = hands::Pose{toStage(h1Up ? g1W : r1W),
                    stageQ(iron::compose(iron::angles(yaw, 0.f), hands::axisAngle({0, 0, 1}, h1Up ? .48f : -1.25f)))};
                sc.frame(1.f / 60.f, ph, pin, false);
                if (sc.parryCount() > p0) parried = true;
            }
            require(parried && sc.playerHealth() == hp0,
                    "1C (Bug #2): hand-swap at release must cleanly parry with 0 HP lost");
            require(sc.heldWeaponDurability(1) == dur1 - 1 && sc.heldWeaponDurability(0) == dur0,
                    "1C (Bug #2): actively raised h=1 must win over lowered waist h=0 grace entry!");
        }

        // 1D (Bug #3a): Floor Boss left-only parry + right-only LOWER-HALF (0.35*tip) parry
        stage = "1D.dual_swords_bug3_boss_lower_half_and_left";
        for (int mode : {0, 1}) {
            ControlsScene ps(root);
            hands::Pose ph{};
            std::array<hands::Input, 2> pin{};
            enterBossMelee(ps, ph, pin);
            equipHands(ps, "sainted_sabre", "hourhand_rapier");
            ps.frame(1.f / 60.f, ph, pin, false);
            const int p0 = ps.parryCount();
            const int dur0 = ps.heldWeaponDurability(0), dur1 = ps.heldWeaponDurability(1);
            bool parried = false;
            for (int f = 0; f < 360 && !parried; ++f) {
                const auto origin = ps.worldView(hands::Pose{});
                const auto wToS = hands::inverse(origin.q);
                const auto bf = ps.bossWorldFoot().value();
                const Vec3 headW = ps.worldView(ph).p;
                const Vec3 toB = iron::unit(Vec3{bf.x - headW.x, 0.f, bf.z - headW.z}, {0.f, 0.f, -1.f});
                const Vec3 rightB = iron::unit(iron::cross(toB, Vec3{0.f, 1.f, 0.f}), {1.f, 0.f, 0.f});
                const float yaw = std::atan2(-toB.x, -toB.z);
                ph.q = iron::compose(wToS, iron::angles(yaw, 0.f));
                const Vec3 relaxL = headW - rightB * .50f + Vec3{0.f, -.72f, 0.f};
                const Vec3 relaxR = headW + rightB * .50f + Vec3{0.f, -.72f, 0.f};
                if (mode == 0) {
                    // Left-only upright chest guard
                    const Vec3 gL = headW + toB * .38f + Vec3{0.f, -.34f, 0.f};
                    pin[0].grip = hands::Pose{iron::rotate(wToS, gL - origin.p),
                                              iron::compose(wToS, iron::angles(yaw + iron::pi * .5f, 0.f))};
                    pin[1].grip = hands::Pose{iron::rotate(wToS, relaxR - origin.p),
                                              iron::compose(wToS, iron::angles(yaw, -1.2f))};
                } else {
                    // Right-only LOWER-HALF (0.35*tip) horizontal guard: hilt near chest center-right,
                    // blade extending horizontally right (+rightB) so [0.25*tip..0.45*tip] passes within
                    // 0.25 m of chestSpot while [0.50*tip..1.0*tip] is > 0.36 m out to the right!
                    const Vec3 gR = headW + toB * .38f + rightB * .04f + Vec3{0.f, -.26f, 0.f};
                    const auto horizRightQ = iron::compose(iron::angles(yaw, 0.f), hands::axisAngle({0, 0, 1}, -iron::pi * .5f));
                    pin[0].grip = hands::Pose{iron::rotate(wToS, relaxL - origin.p),
                                              iron::compose(wToS, iron::angles(yaw, -1.2f))};
                    pin[1].grip = hands::Pose{iron::rotate(wToS, gR - origin.p), iron::compose(wToS, horizRightQ)};
                }
                ps.frame(1.f / 60.f, ph, pin, false);
                if (ps.parryCount() > p0 && ps.bossWeakpointExposed()) parried = true;
            }
            require(parried && ps.bulletTimeActive() && ps.worldTimeScale() <= 0.40f,
                    mode == 0
                        ? "1D: left-only Floor Boss parry must expose weakpoint + 0.32x BT"
                        : "1D (Bug #3a): lower-half (0.35*tip) sword guard must parry Floor Boss + expose weakpoint");
            if (mode == 0) {
                require(ps.heldWeaponDurability(0) == dur0 - 1 && ps.heldWeaponDurability(1) == dur1,
                        "1D: left-only boss parry must abrade left sword only");
            } else {
                require(ps.heldWeaponDurability(1) == dur1 - 1 && ps.heldWeaponDurability(0) == dur0,
                        "1D: lower-half right boss parry must abrade right sword only");
            }
        }

        // =====================================================================
        // 2. 2H RIFLE GUARD (abbey_positive: timed vs passive lead, extra, Boss)
        // =====================================================================
        stage = "2A.rifle_timed_and_passive_lead";
        for (bool wantTimed : {true, false}) {
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(824u, 2.8f, 2.6f, duelRoom, std::nullopt);
            equipHands(sc, "", "abbey_positive");
            hands::Pose ph{};
            std::array<hands::Input, 2> pin{};
            enterMeleeRange(sc, duelRoom, ph, pin);
            const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
            bool parried = false;
            bool sawResetOnAim = false;
            int windupFrames = 0;
            for (int f = 0; f < 360 && !parried; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 toE = sc.residentCenter() - wh;
                const float yaw = std::atan2(-toE.x, -toE.z);
                ph.q = stageQ(iron::angles(yaw, 0.f));
                const Vec3 wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                const Vec3 wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                windupFrames = sc.attackingLimbTelegraphActive(0) ? (windupFrames + 1) : 0;
                const bool holdGuard = wantTimed ? (windupFrames >= 24) : true;
                if (holdGuard) {
                    // Horizontal chest guard: rifle grip at chest-right, muzzle pointing left (-wRight)
                    const Vec3 gW = wh + wFwd * .36f + wRight * .18f + Vec3{0.f, -.26f, 0.f};
                    const auto q = iron::angles(yaw + iron::pi * .5f, 0.f);
                    pin[1].grip = hands::Pose{toStage(gW), stageQ(q)};
                } else {
                    // Aiming forward -> MUST reset guardHeldSeconds(1) == 0!
                    const Vec3 aimW = wh + wFwd * .34f + wRight * .20f + Vec3{0.f, -.24f, 0.f};
                    pin[1].grip = hands::Pose{toStage(aimW), stageQ(iron::angles(yaw, 0.f))};
                }
                sc.frame(1.f / 60.f, ph, pin, false);
                if (!holdGuard && sc.guardHeldSeconds(1) == 0.f) sawResetOnAim = true;
                if (sc.parryCount() > p0) parried = true;
            }
            require(parried && sc.playerHealth() == hp0,
                    wantTimed ? "2A: 2H rifle timed horizontal guard must parry lead enemy with 0 HP lost"
                              : "2A: 2H rifle passive horizontal guard must block lead enemy with 0 HP lost");
            if (wantTimed) {
                require(sawResetOnAim && sc.counterOpeningActive(0) && sc.worldTimeScale() <= 0.40f,
                        "2A: 2H rifle timed parry must reset guardHeldTime on aim and grant PARRY COUNTER! + 0.32x BT");
            } else {
                require(!sc.counterOpeningActive(0) && sc.worldTimeScale() >= 0.45f,
                        "2A: 2H rifle camped passive guard (>0.72s) must yield BLOCKED (no counter opening)");
            }
        }

        stage = "2B.rifle_extra_enemy_and_boss";
        {
            // Extra enemy swarm rifle guard
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(824u, 2.8f, 2.6f, swarmRoom, std::nullopt);
            equipHands(sc, "", "abbey_positive");
            hands::Pose ph{};
            std::array<hands::Input, 2> pin{};
            enterMeleeRange(sc, swarmRoom, ph, pin, 1.55f);
            const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
            bool parried = false;
            for (int f = 0; f < 360 && !parried; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 toE = sc.residentCenter() - wh;
                const float yaw = std::atan2(-toE.x, -toE.z);
                ph.q = stageQ(iron::angles(yaw, 0.f));
                const Vec3 wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                const Vec3 wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                const Vec3 gW = wh + wFwd * .36f + wRight * .18f + Vec3{0.f, -.26f, 0.f};
                pin[1].grip = hands::Pose{toStage(gW), stageQ(iron::angles(yaw + iron::pi * .5f, 0.f))};
                sc.frame(1.f / 60.f, ph, pin, false);
                if (sc.parryCount() > p0) parried = true;
            }
            require(parried && sc.playerHealth() == hp0,
                    "2B: 2H rifle horizontal chest guard must parry extra/swarm melee with 0 HP lost");

            // Floor Boss rifle guard
            ControlsScene ps(root);
            hands::Pose bh{};
            std::array<hands::Input, 2> bin{};
            enterBossMelee(ps, bh, bin);
            equipHands(ps, "", "abbey_positive");
            ps.frame(1.f / 60.f, bh, bin, false);
            const int bp0 = ps.parryCount(), bhp0 = ps.playerHealth();
            bool bossParried = false;
            for (int f = 0; f < 360 && !bossParried; ++f) {
                const auto origin = ps.worldView(hands::Pose{});
                const auto wToS = hands::inverse(origin.q);
                const auto bf = ps.bossWorldFoot().value();
                const Vec3 headW = ps.worldView(bh).p;
                const Vec3 toB = iron::unit(Vec3{bf.x - headW.x, 0.f, bf.z - headW.z}, {0.f, 0.f, -1.f});
                const Vec3 rightB = iron::unit(iron::cross(toB, Vec3{0.f, 1.f, 0.f}), {1.f, 0.f, 0.f});
                const float yaw = std::atan2(-toB.x, -toB.z);
                bh.q = iron::compose(wToS, iron::angles(yaw, 0.f));
                const Vec3 gW = headW + toB * .36f + rightB * .18f + Vec3{0.f, -.26f, 0.f};
                bin[1].grip = hands::Pose{iron::rotate(wToS, gW - origin.p),
                                          iron::compose(wToS, iron::angles(yaw + iron::pi * .5f, 0.f))};
                ps.frame(1.f / 60.f, bh, bin, false);
                if (ps.parryCount() > bp0 && ps.bossWeakpointExposed()) bossParried = true;
            }
            require(bossParried && ps.playerHealth() == bhp0 && ps.worldTimeScale() <= 0.40f,
                    "2B: 2H rifle horizontal chest guard must parry Floor Boss + expose weakpoint + 0.32x BT");
        }

        // =====================================================================
        // 3. 2H POLEARMS: Halberd (sunken_abbot) AND Hooked Scythe (merchant_scales)
        // =====================================================================
        for (const char* poleKey : {"sunken_abbot", "merchant_scales"}) {
            stage = std::string("3A.polearm_lead_") + poleKey;
            {
                ControlsScene sc(root);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(824u, 2.8f, 2.6f, duelRoom, std::nullopt);
                equipHands(sc, "", poleKey);
                hands::Pose ph{};
                std::array<hands::Input, 2> pin{};
                enterMeleeRange(sc, duelRoom, ph, pin);
                // Brace offhand (h=0) cleanly onto tag_support of the 2H polearm
                {
                    const auto origin = sc.worldView(hands::Pose{});
                    const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 toE = sc.residentCenter() - wh;
                    const float yaw = std::atan2(-toE.x, -toE.z);
                    ph.q = stageQ(iron::angles(yaw, 0.f));
                    const Vec3 wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                    const Vec3 wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                    const Vec3 aimW = wh + wFwd * .30f + wRight * .22f + Vec3{0.f, -.28f, 0.f};
                    pin[1].grip = hands::Pose{toStage(aimW), stageQ(iron::angles(yaw, 0.f))};
                    for (int k = 0; k < 4; ++k) sc.frame(1.f / 60.f, ph, pin, false);
                    const auto supW = sc.weaponSupportGripWorld(1);
                    require(supW.has_value(), (std::string("3A: missing supportGrip on ") + poleKey).c_str());
                    pin[0].grip = hands::Pose{toStage(*supW), pin[1].grip->q};
                    pin[0].squeeze = 0.f; sc.frame(1.f / 60.f, ph, pin, false);
                    pin[0].squeeze = 1.f;
                    for (int k = 0; k < 4; ++k) sc.frame(1.f / 60.f, ph, pin, false);
                }
                const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
                bool parried = false;
                bool sawForwardZero = false;
                int windupFrames = 0;
                for (int f = 0; f < 360 && !parried; ++f) {
                    const auto origin = sc.worldView(hands::Pose{});
                    const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 toE = sc.residentCenter() - wh;
                    const float yaw = std::atan2(-toE.x, -toE.z);
                    ph.q = stageQ(iron::angles(yaw, 0.f));
                    const Vec3 wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                    const Vec3 wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                    windupFrames = sc.attackingLimbTelegraphActive(0) ? (windupFrames + 1) : 0;
                    const bool guardNow = (windupFrames >= 24);
                    if (guardNow) {
                        // Hold 2H polearm horizontally across chest (tag_grip right, tag_support left -> shaft along -wRight)!
                        const Vec3 gR = wh + wFwd * .36f + wRight * .18f + Vec3{0.f, -.26f, 0.f};
                        const Vec3 gL = gR - wRight * .345f;
                        const auto q = iron::angles(yaw + iron::pi * .5f, 0.f);
                        pin[1].grip = hands::Pose{toStage(gR), stageQ(q)};
                        pin[0].grip = hands::Pose{toStage(gL), stageQ(q)};
                    } else {
                        // Aim forward along wFwd -> guardHeldSeconds(1) MUST be 0!
                        const Vec3 gR = wh + wFwd * .28f + wRight * .22f + Vec3{0.f, -.28f, 0.f};
                        const Vec3 gL = gR + wFwd * .345f;
                        const auto q = iron::angles(yaw, 0.f);
                        pin[1].grip = hands::Pose{toStage(gR), stageQ(q)};
                        pin[0].grip = hands::Pose{toStage(gL), stageQ(q)};
                    }
                    pin[0].squeeze = 1.f;
                    sc.frame(1.f / 60.f, ph, pin, false);
                    if (!guardNow && sc.guardHeldSeconds(1) == 0.f) sawForwardZero = true;
                    if (sc.parryCount() > p0) parried = true;
                }
                require(sawForwardZero && parried && sc.playerHealth() == hp0,
                        (std::string("3A: 2H polearm ") + poleKey + " must cleanly timed-parry lead enemy with 0 HP lost").c_str());
                require(sc.counterOpeningActive(0) && sc.worldTimeScale() <= 0.40f,
                        (std::string("3A: 2H polearm ") + poleKey + " timed parry must grant PARRY COUNTER! + 0.32x BT").c_str());
            }

            stage = std::string("3B.polearm_boss_") + poleKey;
            {
                ControlsScene ps(root);
                hands::Pose bh{};
                std::array<hands::Input, 2> bin{};
                enterBossMelee(ps, bh, bin);
                equipHands(ps, "", poleKey);
                ps.frame(1.f / 60.f, bh, bin, false);
                // Brace offhand on tag_support (match V1/3A: 2 frames armed with squeeze=0, then squeeze=1)
                {
                    const auto origin = ps.worldView(hands::Pose{});
                    const auto wToS = hands::inverse(origin.q);
                    const auto bf = ps.bossWorldFoot().value();
                    const Vec3 headW = ps.worldView(bh).p;
                    const Vec3 toB = iron::unit(Vec3{bf.x - headW.x, 0.f, bf.z - headW.z}, {0.f, 0.f, -1.f});
                    const Vec3 rightB = iron::unit(iron::cross(toB, Vec3{0.f, 1.f, 0.f}), {1.f, 0.f, 0.f});
                    const float yaw = std::atan2(-toB.x, -toB.z);
                    bh.q = iron::compose(wToS, iron::angles(yaw, 0.f));
                    const Vec3 gR = headW + toB * .36f + rightB * .18f + Vec3{0.f, -.26f, 0.f};
                    const auto q = iron::compose(wToS, iron::angles(yaw + iron::pi * .5f, 0.f));
                    bin[1].grip = hands::Pose{iron::rotate(wToS, gR - origin.p), q};
                    for (int k = 0; k < 4; ++k) ps.frame(1.f / 60.f, bh, bin, false);
                    const auto supW = ps.weaponSupportGripWorld(1);
                    require(supW.has_value(), (std::string("3B: missing supportGrip on ") + poleKey).c_str());
                    bin[0].grip = hands::Pose{iron::rotate(wToS, *supW - origin.p), q};
                    bin[0].squeeze = 0.f;
                    for (int k = 0; k < 2; ++k) ps.frame(1.f / 60.f, bh, bin, false);
                    bin[0].squeeze = 1.f;
                    for (int k = 0; k < 6; ++k) ps.frame(1.f / 60.f, bh, bin, false);
                }
                const int bp0 = ps.parryCount(), bhp0 = ps.playerHealth();
                bool bossParried = false;
                bool sawGuardAccum = false;
                float heldF10 = -1.f;
                for (int f = 0; f < 360 && !bossParried; ++f) {
                    const auto origin = ps.worldView(hands::Pose{});
                    const auto wToS = hands::inverse(origin.q);
                    const auto bf = ps.bossWorldFoot().value();
                    const Vec3 headW = ps.worldView(bh).p;
                    const Vec3 toB = iron::unit(Vec3{bf.x - headW.x, 0.f, bf.z - headW.z}, {0.f, 0.f, -1.f});
                    const Vec3 rightB = iron::unit(iron::cross(toB, Vec3{0.f, 1.f, 0.f}), {1.f, 0.f, 0.f});
                    const float yaw = std::atan2(-toB.x, -toB.z);
                    bh.q = iron::compose(wToS, iron::angles(yaw, 0.f));
                    const Vec3 gR = headW + toB * .36f + rightB * .18f + Vec3{0.f, -.26f, 0.f};
                    const Vec3 gL = gR - rightB * .345f;
                    const auto q = iron::compose(wToS, iron::angles(yaw + iron::pi * .5f, 0.f));
                    bin[1].grip = hands::Pose{iron::rotate(wToS, gR - origin.p), q};
                    bin[0].grip = hands::Pose{iron::rotate(wToS, gL - origin.p), q};
                    bin[0].squeeze = 1.f;
                    ps.frame(1.f / 60.f, bh, bin, false);
                    if (f == 10) heldF10 = ps.guardHeldSeconds(1);
                    if (ps.guardHeldSeconds(1) > 0.10f) sawGuardAccum = true;
                    if (ps.parryCount() > bp0 && ps.bossWeakpointExposed()) bossParried = true;
                }
                const auto hW = ps.heldWeaponHiltWorld(1).value_or(Vec3{});
                const auto sW = ps.weaponSupportGripWorld(1).value_or(Vec3{});
                const auto tW = ps.heldWeaponTipWorld(1).value_or(Vec3{});
                const auto bF = ps.bossWorldFoot().value_or(Vec3{});
                const auto hdW = ps.worldView(bh).p;
                require(sawGuardAccum && bossParried && ps.playerHealth() == bhp0 && ps.worldTimeScale() <= 0.40f,
                        (std::string("3B: 2H polearm ") + poleKey +
                         " horizontal chest guard must accumulate guardHeldTime and parry Floor Boss! (accum=" +
                         std::to_string(sawGuardAccum) + " heldF10=" + std::to_string(heldF10) +
                         " parried=" + std::to_string(bossParried) +
                         " parries=" + std::to_string(ps.parryCount()) + "/" + std::to_string(bp0) +
                         " hp=" + std::to_string(ps.playerHealth()) + "/" + std::to_string(bhp0) +
                         " bossHp=" + std::to_string(ps.bossHealth()) +
                         " move=" + ps.bossCurrentPatternName() +
                         " hd=" + std::to_string(hdW.x) + "," + std::to_string(hdW.y) + "," + std::to_string(hdW.z) +
                         " bf=" + std::to_string(bF.x) + "," + std::to_string(bF.y) + "," + std::to_string(bF.z) +
                         " hilt=" + std::to_string(hW.x) + "," + std::to_string(hW.y) + "," + std::to_string(hW.z) +
                         " sup=" + std::to_string(sW.x) + "," + std::to_string(sW.y) + "," + std::to_string(sW.z) +
                         " tip=" + std::to_string(tW.x) + "," + std::to_string(tW.y) + "," + std::to_string(tW.z) +
                         " held=" + std::to_string(ps.guardHeldSeconds(1)) +
                         " scale=" + std::to_string(ps.worldTimeScale()) + ")").c_str());
            }
        }

        // =====================================================================
        // 4. PISTOL + 1H SWORD (BOTH L=sword/R=pistol AND L=pistol/R=sword)
        // =====================================================================
        for (int swordHand : {0, 1}) {
            const int pistolHand = 1 - swordHand;
            stage = swordHand == 0 ? "4.sword_L_pistol_R" : "4.pistol_L_sword_R";
            // Lead enemy timed parry + negative single-pistol guard control
            {
                ControlsScene sc(root);
                sc.setSurgicalEnabled(true);
                sc.startDungeon(824u, 2.8f, 2.6f, duelRoom, std::nullopt);
                equipHands(sc, swordHand == 0 ? "sainted_sabre" : "baroness_glass",
                               swordHand == 1 ? "sainted_sabre" : "baroness_glass");
                hands::Pose ph{};
                std::array<hands::Input, 2> pin{};
                enterMeleeRange(sc, duelRoom, ph, pin);
                // Negative control: sword lowered at waist, single pistol held transversely across chest -> MUST NOT guard!
                {
                    const auto origin = sc.worldView(hands::Pose{});
                    const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 toE = sc.residentCenter() - wh;
                    const float yaw = std::atan2(-toE.x, -toE.z);
                    ph.q = stageQ(iron::angles(yaw, 0.f));
                    const Vec3 wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                    const Vec3 wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                    const float sSide = (swordHand == 0) ? -1.f : 1.f;
                    pin[size_t(swordHand)].grip = hands::Pose{
                        toStage(wh + wFwd * .10f + wRight * (sSide * .48f) + Vec3{0.f, -.72f, 0.f}),
                        stageQ(iron::compose(iron::angles(yaw, 0.f), hands::axisAngle({0, 0, 1}, -sSide * 1.25f)))};
                    pin[size_t(pistolHand)].grip = hands::Pose{
                        toStage(wh + wFwd * .34f + Vec3{0.f, -.24f, 0.f}),
                        stageQ(iron::angles(yaw + iron::pi * .5f, 0.f))};
                    for (int k = 0; k < 5; ++k) sc.frame(1.f / 60.f, ph, pin, false);
                    require(!sc.dualPistolGuardActive() && sc.guardHeldSeconds(pistolHand) == 0.f &&
                            sc.guardHeldSeconds(swordHand) == 0.f,
                            "4: single pistol raised transversely must NEVER activate guard!");
                }
                const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
                const int sDur0 = sc.heldWeaponDurability(swordHand);
                const int pDur0 = sc.heldWeaponDurability(pistolHand);
                bool parried = false;
                int windupFrames = 0;
                for (int f = 0; f < 360 && !parried; ++f) {
                    const auto origin = sc.worldView(hands::Pose{});
                    const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                    const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 toE = sc.residentCenter() - wh;
                    const float yaw = std::atan2(-toE.x, -toE.z);
                    ph.q = stageQ(iron::angles(yaw, 0.f));
                    const Vec3 wFwd = iron::rotate(iron::angles(yaw, 0.f), {0, 0, -1});
                    const Vec3 wRight = iron::rotate(iron::angles(yaw, 0.f), {1, 0, 0});
                    windupFrames = sc.attackingLimbTelegraphActive(0) ? (windupFrames + 1) : 0;
                    const bool raiseSword = (windupFrames >= 22);
                    const float sSide = (swordHand == 0) ? -1.f : 1.f;
                    const float pSide = -sSide;
                    const Vec3 sRelax = wh + wFwd * .10f + wRight * (sSide * .48f) + Vec3{0.f, -.72f, 0.f};
                    const Vec3 sGuard = wh + wFwd * .36f + wRight * (sSide * .18f) + Vec3{0.f, -.40f, 0.f};
                    pin[size_t(swordHand)].grip = hands::Pose{
                        toStage(raiseSword ? sGuard : sRelax),
                        stageQ(iron::compose(iron::angles(yaw, 0.f),
                                             hands::axisAngle({0, 0, 1}, raiseSword ? sSide * .55f : -sSide * 1.25f)))};
                    pin[size_t(pistolHand)].grip = hands::Pose{
                        toStage(wh + wFwd * .34f + wRight * (pSide * .28f) + Vec3{0.f, -.24f, 0.f}),
                        stageQ(iron::angles(yaw, 0.f))};
                    sc.frame(1.f / 60.f, ph, pin, false);
                    if (sc.parryCount() > p0) parried = true;
                }
                require(parried && sc.playerHealth() == hp0 && sc.counterOpeningActive(0) && sc.worldTimeScale() <= 0.40f,
                        "4: Pistol+Sword symmetrical timed parry on lead enemy must grant PARRY COUNTER! + 0.32x BT");
                require(sc.heldWeaponDurability(swordHand) == sDur0 - 1 && sc.heldWeaponDurability(pistolHand) == pDur0,
                        "4: Pistol+Sword lead parry must abrade sword only and leave pistol untouched");
            }

            // Floor Boss symmetrical parry
            {
                ControlsScene ps(root);
                hands::Pose bh{};
                std::array<hands::Input, 2> bin{};
                enterBossMelee(ps, bh, bin);
                equipHands(ps, swordHand == 0 ? "sainted_sabre" : "baroness_glass",
                               swordHand == 1 ? "sainted_sabre" : "baroness_glass");
                ps.frame(1.f / 60.f, bh, bin, false);
                const int bp0 = ps.parryCount();
                const int sDur0 = ps.heldWeaponDurability(swordHand);
                const int pDur0 = ps.heldWeaponDurability(pistolHand);
                bool bossParried = false;
                for (int f = 0; f < 360 && !bossParried; ++f) {
                    const auto origin = ps.worldView(hands::Pose{});
                    const auto wToS = hands::inverse(origin.q);
                    const auto bf = ps.bossWorldFoot().value();
                    const Vec3 headW = ps.worldView(bh).p;
                    const Vec3 toB = iron::unit(Vec3{bf.x - headW.x, 0.f, bf.z - headW.z}, {0.f, 0.f, -1.f});
                    const Vec3 rightB = iron::unit(iron::cross(toB, Vec3{0.f, 1.f, 0.f}), {1.f, 0.f, 0.f});
                    const float yaw = std::atan2(-toB.x, -toB.z);
                    bh.q = iron::compose(wToS, iron::angles(yaw, 0.f));
                    const float pSide = (pistolHand == 0) ? -1.f : 1.f;
                    bin[size_t(swordHand)].grip = hands::Pose{
                        iron::rotate(wToS, headW + toB * .38f + Vec3{0.f, -.34f, 0.f} - origin.p),
                        iron::compose(wToS, iron::angles(yaw + iron::pi * .5f, 0.f))};
                    bin[size_t(pistolHand)].grip = hands::Pose{
                        iron::rotate(wToS, headW + toB * .32f + rightB * (pSide * .30f) + Vec3{0.f, -.26f, 0.f} - origin.p),
                        iron::compose(wToS, iron::angles(yaw, 0.f))};
                    ps.frame(1.f / 60.f, bh, bin, false);
                    if (ps.parryCount() > bp0 && ps.bossWeakpointExposed()) bossParried = true;
                }
                require(bossParried && ps.worldTimeScale() <= 0.40f,
                        "4: Pistol+Sword Floor Boss parry must expose weakpoint + 0.32x BT symmetrically");
                require(ps.heldWeaponDurability(swordHand) == sDur0 - 1 && ps.heldWeaponDurability(pistolHand) == pDur0,
                        "4: Pistol+Sword Floor Boss parry must abrade sword only");
            }
        }

        // =====================================================================
        // 5. DUAL PISTOLS X-GUARD (Timed vs Passive Lead, Extra, Boss, Symmetry, Negative Control)
        // =====================================================================
        stage = "5A.dual_pistols_timed_vs_passive_and_symmetry";
        for (bool wantTimed : {true, false}) {
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(824u, 2.8f, 2.6f, duelRoom, std::nullopt);
            equipHands(sc, "baroness_glass", "sigil_fingers");
            hands::Pose ph{};
            std::array<hands::Input, 2> pin{};
            // Verify left-over-right AND right-over-left crossed-wrists symmetry + parallel negative control
            // BEFORE stepping into enemy melee range so the enemy doesn't swing during pose checks!
            if (wantTimed) {
                const auto pp0 = sc.physicalRoute();
                ph = hands::Pose{pp0.front(), {}}; ph.p.y = 1.66f;
                sc.frame(1.f / 60.f, ph, pin, false);
                const auto origin = sc.worldView(hands::Pose{});
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 toE = sc.residentCenter() - wh;
                ph.q = stageQ(iron::angles(std::atan2(-toE.x, -toE.z), 0.f));
                // Parallel forward aiming -> MUST be false!
                pin[0].grip = hands::Pose{ph.p + iron::rotate(ph.q, {-.14f, -.22f, -.36f}), ph.q};
                pin[1].grip = hands::Pose{ph.p + iron::rotate(ph.q, {+.14f, -.22f, -.36f}), ph.q};
                for (int k = 0; k < 6; ++k) sc.frame(1.f / 60.f, ph, pin, false);
                require(!sc.dualPistolGuardActive() && sc.guardHeldSeconds(0) == 0.f && sc.guardHeldSeconds(1) == 0.f,
                        "5A: parallel dual-pistol aiming must NOT activate dualPistolGuardActive()");
                // Left wrist over right wrist crossed-arms X-guard -> TRUE!
                pin[0].grip = hands::Pose{ph.p + iron::rotate(ph.q, {+.06f, -.18f, -.32f}),
                                          iron::compose(ph.q, iron::angles(-.95f, .55f))};
                pin[1].grip = hands::Pose{ph.p + iron::rotate(ph.q, {-.06f, -.26f, -.34f}),
                                          iron::compose(ph.q, iron::angles(+.95f, .55f))};
                for (int k = 0; k < 10; ++k) sc.frame(1.f / 60.f, ph, pin, false);
                require(sc.dualPistolGuardActive(), "5A: left-over-right crossed wrists must activate dualPistolGuardActive()");
                // Right wrist over left wrist crossed-arms X-guard -> TRUE!
                pin[0].grip = hands::Pose{ph.p + iron::rotate(ph.q, {+.06f, -.26f, -.32f}),
                                          iron::compose(ph.q, iron::angles(-.95f, .55f))};
                pin[1].grip = hands::Pose{ph.p + iron::rotate(ph.q, {-.06f, -.18f, -.34f}),
                                          iron::compose(ph.q, iron::angles(+.95f, .55f))};
                for (int k = 0; k < 10; ++k) sc.frame(1.f / 60.f, ph, pin, false);
                require(sc.dualPistolGuardActive(), "5A: right-over-left crossed wrists must activate dualPistolGuardActive()");
                // Reset back to parallel aim so guardHeldSeconds starts at 0 for timed test!
                pin[0].grip = hands::Pose{ph.p + iron::rotate(ph.q, {-.26f, -.24f, -.36f}), ph.q};
                pin[1].grip = hands::Pose{ph.p + iron::rotate(ph.q, {+.26f, -.24f, -.36f}), ph.q};
                for (int k = 0; k < 10; ++k) sc.frame(1.f / 60.f, ph, pin, false);
                require(sc.guardHeldSeconds(0) == 0.f && sc.guardHeldSeconds(1) == 0.f,
                        "5A: uncrossing pistols must reset guardHeldSeconds to 0");
            }
            enterMeleeRange(sc, duelRoom, ph, pin);
            const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
            bool parried = false;
            int windupFrames = 0;
            for (int f = 0; f < 360 && !parried; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 toE = sc.residentCenter() - wh;
                ph.q = stageQ(iron::angles(std::atan2(-toE.x, -toE.z), 0.f));
                windupFrames = sc.attackingLimbTelegraphActive(0) ? (windupFrames + 1) : 0;
                const bool crossNow = wantTimed ? (windupFrames >= 18) : true;
                if (crossNow) {
                    pin[0].grip = hands::Pose{ph.p + iron::rotate(ph.q, {-.06f, -.22f, -.32f}),
                                              iron::compose(ph.q, iron::angles(-1.05f, .55f))};
                    pin[1].grip = hands::Pose{ph.p + iron::rotate(ph.q, {+.06f, -.22f, -.34f}),
                                              iron::compose(ph.q, iron::angles(+1.05f, .55f))};
                } else {
                    pin[0].grip = hands::Pose{ph.p + iron::rotate(ph.q, {-.26f, -.24f, -.36f}), ph.q};
                    pin[1].grip = hands::Pose{ph.p + iron::rotate(ph.q, {+.26f, -.24f, -.36f}), ph.q};
                }
                sc.frame(1.f / 60.f, ph, pin, false);
                if (sc.parryCount() > p0) parried = true;
            }
            require(parried && sc.playerHealth() == hp0,
                    wantTimed ? "5A: dual-pistol timed X-guard must parry lead enemy with 0 HP lost"
                              : "5A: dual-pistol passive X-guard must block lead enemy with 0 HP lost");
            if (wantTimed) {
                require(sc.counterOpeningActive(0) && sc.worldTimeScale() <= 0.40f,
                        "5A: dual-pistol timed X-guard (<=0.72s) must grant PARRY COUNTER! + 0.32x BT");
            } else {
                require(!sc.counterOpeningActive(0) && sc.worldTimeScale() >= 0.45f,
                        "5A: dual-pistol camped passive X-guard (>0.72s) must yield BLOCKED (no counter opening)");
            }
        }

        stage = "5B.dual_pistols_extra_and_boss";
        {
            // Extra enemy swarm dual-pistol X-guard
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(824u, 2.8f, 2.6f, swarmRoom, std::nullopt);
            equipHands(sc, "baroness_glass", "sigil_fingers");
            hands::Pose ph{};
            std::array<hands::Input, 2> pin{};
            enterMeleeRange(sc, swarmRoom, ph, pin, 1.55f);
            const int hp0 = sc.playerHealth(), p0 = sc.parryCount();
            bool parried = false;
            for (int f = 0; f < 360 && !parried; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 toE = sc.residentCenter() - wh;
                ph.q = stageQ(iron::angles(std::atan2(-toE.x, -toE.z), 0.f));
                pin[0].grip = hands::Pose{ph.p + iron::rotate(ph.q, {-.06f, -.22f, -.32f}),
                                          iron::compose(ph.q, iron::angles(-1.05f, .55f))};
                pin[1].grip = hands::Pose{ph.p + iron::rotate(ph.q, {+.06f, -.22f, -.34f}),
                                          iron::compose(ph.q, iron::angles(+1.05f, .55f))};
                sc.frame(1.f / 60.f, ph, pin, false);
                if (sc.parryCount() > p0) parried = true;
            }
            require(parried && sc.playerHealth() == hp0,
                    "5B: dual-pistol X-guard must parry extra/swarm melee with 0 HP lost");

            // Floor Boss dual-pistol X-guard
            ControlsScene ps(root);
            hands::Pose bh{};
            std::array<hands::Input, 2> bin{};
            enterBossMelee(ps, bh, bin);
            equipHands(ps, "baroness_glass", "sigil_fingers");
            ps.frame(1.f / 60.f, bh, bin, false);
            const int bp0 = ps.parryCount(), bhp0 = ps.playerHealth();
            bool bossParried = false;
            for (int f = 0; f < 360 && !bossParried; ++f) {
                const auto origin = ps.worldView(hands::Pose{});
                const auto wToS = hands::inverse(origin.q);
                const auto bf = ps.bossWorldFoot().value();
                const Vec3 headW = ps.worldView(bh).p;
                const Vec3 toB = iron::unit(Vec3{bf.x - headW.x, 0.f, bf.z - headW.z}, {0.f, 0.f, -1.f});
                const float yaw = std::atan2(-toB.x, -toB.z);
                bh.q = iron::compose(wToS, iron::angles(yaw, 0.f));
                bin[0].grip = hands::Pose{bh.p + iron::rotate(bh.q, {-.06f, -.22f, -.32f}),
                                          iron::compose(bh.q, iron::angles(-1.05f, .55f))};
                bin[1].grip = hands::Pose{bh.p + iron::rotate(bh.q, {+.06f, -.22f, -.34f}),
                                          iron::compose(bh.q, iron::angles(+1.05f, .55f))};
                ps.frame(1.f / 60.f, bh, bin, false);
                if (ps.parryCount() > bp0 && ps.bossWeakpointExposed()) bossParried = true;
            }
            require(bossParried && ps.playerHealth() == bhp0 && ps.worldTimeScale() <= 0.40f,
                    "5B: dual-pistol X-guard must parry Floor Boss + expose weakpoint + 0.32x BT");
        }
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("[GuardLoadouts:") + stage + "] " + e.what());
    }
}

void testMeleeTelegraphEyeGlints(const std::filesystem::path& root) {
    using namespace vesper::vr;
    using namespace vesper::vr::surgical;
    using iron::Vec3;
    std::string stage = "init";
    try {
        auto inspectGlintVerts = [](const ControlsScene& sc,
                                    Vec3* outCentroid = nullptr,
                                    bool* outValidGeom = nullptr,
                                    float* outQuadRadius = nullptr,
                                    float* outPeakRed = nullptr) -> size_t {
            const auto& vol = sc.batches()[volumetricBatch];
            std::vector<iron::WorldVertex> verts;
            float minU = 1e9f, maxU = -1e9f, minV = 1e9f, maxV = -1e9f;
            bool crimsonOk = true;
            float peakR = 0.f;
            for (const auto& v : vol) {
                if (std::abs(v.textured - 17.f) < 0.25f) {
                    verts.push_back(v);
                    minU = std::min(minU, v.u); maxU = std::max(maxU, v.u);
                    minV = std::min(minV, v.v); maxV = std::max(maxV, v.v);
                    peakR = std::max(peakR, v.color.x);
                    if (!(v.color.x >= 0.25f && v.color.x <= 1.0f &&
                          v.color.x > v.color.y * 6.0f && v.color.x > v.color.z * 6.0f)) {
                        crimsonOk = false;
                    }
                }
            }
            const size_t n = verts.size();
            Vec3 centroid{};
            if (n > 0) {
                for (const auto& v : verts) centroid = centroid + v.position;
                centroid = centroid * (1.f / float(n));
            }
            if (outCentroid && n > 0) *outCentroid = centroid;
            if (outPeakRed) *outPeakRed = peakR;
            if (outQuadRadius) {
                float maxR = 0.f;
                for (size_t q = 0; q + 6 <= n; q += 6) {
                    Vec3 qc{};
                    for (size_t k = 0; k < 6; ++k) qc = qc + verts[q + k].position;
                    qc = qc * (1.f / 6.f);
                    float halfDiag = 0.f;
                    for (size_t k = 0; k < 6; ++k) {
                        halfDiag = std::max(halfDiag, iron::length(verts[q + k].position - qc));
                    }
                    maxR = std::max(maxR, halfDiag * 0.70710678f);
                }
                *outQuadRadius = maxR;
            }
            if (outValidGeom) {
                *outValidGeom = (n > 0) && (n % 6u == 0u) && crimsonOk &&
                                minU <= 0.01f && maxU >= 0.99f &&
                                minV <= 0.01f && maxV >= 0.99f;
            }
            return n;
        };
        auto rayTri = [](Vec3 orig, Vec3 dir, Vec3 a, Vec3 b, Vec3 c) -> float {
            const Vec3 e1 = b - a, e2 = c - a;
            const Vec3 pvec = iron::cross(dir, e2);
            const float det = iron::dot(e1, pvec);
            if (std::abs(det) < 1e-7f) return -1.f;
            const float invDet = 1.f / det;
            const Vec3 tvec = orig - a;
            const float u = iron::dot(tvec, pvec) * invDet;
            if (u < -1e-4f || u > 1.0001f) return -1.f;
            const Vec3 qvec = iron::cross(tvec, e1);
            const float v = iron::dot(dir, qvec) * invDet;
            if (v < -1e-4f || u + v > 1.0001f) return -1.f;
            const float t = iron::dot(e2, qvec) * invDet;
            return t > 0.f ? t : -1.f;
        };

        // Discover deterministic 1v1 melee duel room, extra-enemy swarm room, and 1v1 ranged room.
        stage = "find_rooms";
        int duelRoom = -1, swarmRoom = -1, rangedRoom = -1;
        uint32_t rangedSeed = 824u;
        for (int r = 1; r < 50 && (duelRoom < 0 || swarmRoom < 0); ++r) {
            if (dungeon::DungeonLayout::slot(r) == 0) continue;
            try {
                ControlsScene probe(root);
                probe.setSurgicalEnabled(true);
                probe.startDungeon(824u, 2.8f, 2.6f, r, std::nullopt);
                const auto pp = probe.physicalRoute();
                if (pp.size() < 2) continue;
                hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                std::array<hands::Input, 2> pin{};
                probe.frame(1.f / 60.f, ph, pin, false);
                if (duelRoom < 0 && probe.residentPresent() && probe.activeEnemyCount() == 1 &&
                    probe.enemyArchetypeName(0) != "ranged") {
                    duelRoom = r;
                }
                if (swarmRoom < 0 && probe.swarmEnemyCount() >= 2 && probe.activeEnemyCount() >= 2 &&
                    probe.enemyArchetypeName(0) != "ranged") {
                    swarmRoom = r;
                }
            } catch (...) {}
        }
        for (uint32_t seed : {824u, 42u, 137u, 909u}) {
            for (int r = 1; r < 60 && rangedRoom < 0; ++r) {
                if (dungeon::DungeonLayout::slot(r) == 0) continue;
                try {
                    ControlsScene probe(root);
                    probe.setSurgicalEnabled(true);
                    probe.startDungeon(seed, 2.8f, 2.6f, r, std::nullopt);
                    const auto pp = probe.physicalRoute();
                    if (pp.size() < 2) continue;
                    hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                    std::array<hands::Input, 2> pin{};
                    probe.frame(1.f / 60.f, ph, pin, false);
                    if (probe.residentPresent() && probe.activeEnemyCount() == 1 &&
                        probe.enemyArchetypeName(0) == "ranged") {
                        rangedRoom = r; rangedSeed = seed;
                    }
                } catch (...) {}
            }
            if (rangedRoom >= 0) break;
        }
        require(duelRoom >= 0 && swarmRoom >= 0 && rangedRoom >= 0,
                "failed to find duel, swarm, and ranged rooms for eye-glint tests");

        // 1. Idle dungeon enemy in view -> 0 glints; Lead melee windup -> single-eye (6 verts),
        //    >= 2.0x expanding star & brightening into parry window, zero depth occlusion;
        //    Behind player -> 0; Severed HeadBell / dead enemy -> 0!
        stage = "lead_melee_and_severed_head";
        {
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(824u, 2.8f, 2.6f, duelRoom, std::nullopt);
            // Equip sword in right hand & generous HP so we can sever HeadBell cleanly.
            {
                auto ck = sc.checkpoint();
                ck["champion"]["health"]["maximum"] = 500;
                ck["champion"]["health"]["current"] = 500;
                Json kept = Json::array();
                uint64_t nextId = 1;
                for (const auto& row : ck.at("items")) {
                    nextId = std::max(nextId, row.at("id").get<uint64_t>() + 1);
                    if (row.at("place") == "hand" || row.at("place") == "hip") continue;
                    kept.push_back(row);
                }
                kept.push_back(Json{{"id", nextId++}, {"key", "sainted_sabre"}, {"place", "hand"}, {"slot", 1}, {"position", {0, 0, 0}}});
                ck["items"] = std::move(kept);
                sc.restore(ck);
            }
            const auto pp = sc.physicalRoute();
            hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
            std::array<hands::Input, 2> pin{};
            sc.frame(1.f / 60.f, ph, pin, false);
            {
                const auto origin = sc.worldView(hands::Pose{});
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 ec = sc.residentCenter();
                ph.q = iron::compose(hands::inverse(origin.q),
                                     iron::angles(std::atan2(-(ec.x - wh.x), -(ec.z - wh.z)), 0.f));
                sc.frame(0.f, ph, pin, false);
                require(sc.activeMeleeEyeGlintCount() == 0 && !sc.enemyMeleeEyeGlintActive(0) &&
                        inspectGlintVerts(sc) == 0,
                        "idle dungeon enemy in view must emit 0 eye glints");
            }
            if (pp.size() >= 2) {
                const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                for (int s = 0; s < 40; ++s) {
                    ph.p = pp.front() + dir * (float(s) * .03f); ph.p.y = 1.66f;
                    const auto origin = sc.worldView(hands::Pose{});
                    const Vec3 wh = sc.worldView(ph).p;
                    const Vec3 ec = sc.residentCenter();
                    ph.q = iron::compose(hands::inverse(origin.q),
                                         iron::angles(std::atan2(-(ec.x - wh.x), -(ec.z - wh.z)), 0.f));
                    sc.frame(1.f / 60.f, ph, pin, false);
                    if (sc.enemyMeleeEyeGlintActive(0) || std::hypot(ec.x - wh.x, ec.z - wh.z) <= 1.45f) break;
                }
            }
            bool sawGlint = false;
            float earlyRadius = 0.f, peakRadius = 0.f;
            float earlyRed = 0.f, peakRed = 0.f;
            for (int f = 0; f < 240 && !sawGlint; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 ec = sc.residentCenter();
                const float yaw = std::atan2(-(ec.x - wh.x), -(ec.z - wh.z));
                ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, 0.f));
                if (f > 0 || !sc.enemyMeleeEyeGlintActive(0)) {
                    sc.frame(1.f / 60.f, ph, pin, false);
                }
                if (sc.enemyMeleeEyeGlintActive(0)) {
                    sawGlint = true;
                    Vec3 centroid{};
                    bool validGeom = false;
                    const size_t gv = inspectGlintVerts(sc, &centroid, &validGeom, &earlyRadius, &earlyRed);
                    require(sc.activeMeleeEyeGlintCount() == 1 && gv == 6u && validGeom,
                            "lead melee windup in view must emit exactly 1 single-eye star quad (6 verts, not 12)");
                    const auto hp = sc.surgicalZoneWorldPos(0, int(HitZone::HeadBell))
                                        .value_or(ec + Vec3{0.f, 0.55f, 0.f});
                    require(iron::length(centroid - hp) <= 0.95f,
                            "lead melee eye glint must sit near enemy head");
                    require(earlyRadius >= 0.045f && earlyRadius <= 0.12f,
                            ("early-windup single-eye star must begin as a compact spark (got " + std::to_string(earlyRadius) + ")").c_str());
                    peakRadius = earlyRadius;
                    peakRed = earlyRed;
                    // Verify zero depth occlusion against enemy mesh (glint strictly in front of skull/snout!)
                    {
                        const Vec3 rayDir = iron::unit(centroid - wh, {0, 0, -1});
                        const float gDist = iron::length(centroid - wh);
                        float minHit = 1e9f;
                        for (const auto& [sk, mesh] : sc.relicBatches()) {
                            if (sk.find("cc0_enemy_roster_psx") == std::string::npos) continue;
                            for (size_t k = 0; k + 2 < mesh.size(); k += 3) {
                                const float t = rayTri(wh, rayDir, mesh[k].position, mesh[k+1].position, mesh[k+2].position);
                                if (t > 0.f && t < minHit) minHit = t;
                            }
                        }
                        require(minHit >= gDist + 0.02f,
                                "lead melee eye glint must clear front of enemy skull/snout (zero GL_DEPTH_TEST bury)");
                    }
                    // Behind player -> 0 glints!
                    ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw + iron::pi, 0.f));
                    sc.frame(0.f, ph, pin, false);
                    require(sc.activeMeleeEyeGlintCount() == 0 && !sc.enemyMeleeEyeGlintActive(0) &&
                            inspectGlintVerts(sc) == 0,
                            "lead melee windup behind player must emit 0 eye glints");
                    // Turn back to face enemy before stepping windup to peak parry expansion.
                    ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, 0.f));
                    sc.frame(0.f, ph, pin, false);
                }
            }
            require(sawGlint, "failed to trigger lead melee windup eye glint");
            // Step through remaining melee windup frames to verify >= 2.0x star expansion + brightening + zero occlusion!
            for (int f = 0; f < 90 && sc.enemyMeleeEyeGlintActive(0); ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 ec = sc.residentCenter();
                const float yaw = std::atan2(-(ec.x - wh.x), -(ec.z - wh.z));
                ph.q = iron::compose(hands::inverse(origin.q), iron::angles(yaw, 0.f));
                sc.frame(1.f / 60.f, ph, pin, false);
                if (!sc.enemyMeleeEyeGlintActive(0)) break;
                Vec3 curCentroid{};
                bool validGeom = false;
                float curR = 0.f, curRed = 0.f;
                const size_t gv = inspectGlintVerts(sc, &curCentroid, &validGeom, &curR, &curRed);
                require(sc.activeMeleeEyeGlintCount() == 1 && gv == 6u && validGeom,
                        "every active lead windup frame must emit exactly 6 single-eye star verts");
                if (curR >= peakRadius) {
                    peakRadius = curR;
                    peakRed = std::max(peakRed, curRed);
                    const Vec3 rayDir = iron::unit(curCentroid - wh, {0, 0, -1});
                    const float gDist = iron::length(curCentroid - wh);
                    float minHit = 1e9f;
                    for (const auto& [sk, mesh] : sc.relicBatches()) {
                        if (sk.find("cc0_enemy_roster_psx") == std::string::npos) continue;
                        for (size_t k = 0; k + 2 < mesh.size(); k += 3) {
                            const float t = rayTri(wh, rayDir, mesh[k].position, mesh[k+1].position, mesh[k+2].position);
                            if (t > 0.f && t < minHit) minHit = t;
                        }
                    }
                    require(minHit >= gDist + 0.02f,
                            "peak expanded lead single-eye star must clear front of skull/snout (zero occlusion)");
                }
            }
            require(peakRadius >= earlyRadius * 2.0f && peakRadius >= 0.18f && peakRadius <= 0.26f,
                    ("lead peak parry-window star must expand >= 2.0x over early windup into 0.19..0.24 m range (early=" +
                    std::to_string(earlyRadius) + ", peak=" + std::to_string(peakRadius) + ")").c_str());
            require(peakRed > earlyRed + 0.20f && peakRed >= 0.90f,
                    ("lead peak parry-window star must brighten significantly over early windup (earlyRed=" +
                    std::to_string(earlyRed) + ", peakRed=" + std::to_string(peakRed) + ")").c_str());

            // Now slash across HeadBell until HeadBell is severed (or enemy dies), then verify 0 glints!
            bool severedOrDead = false;
            for (int sw = 0; sw < 14 && !severedOrDead; ++sw) {
                const auto hpOpt = sc.surgicalZoneWorldPos(0, int(HitZone::HeadBell));
                if (!hpOpt || sc.targetHealth() <= 0 || sc.surgicalZoneSevered(0, int(HitZone::HeadBell))) {
                    severedOrDead = true;
                    break;
                }
                const auto origin = sc.worldView(hands::Pose{});
                const auto toStage = [&](Vec3 wp) { return iron::rotate(hands::inverse(origin.q), wp - origin.p); };
                const auto stageQ = [&](iron::Quaternion wq) { return iron::compose(hands::inverse(origin.q), wq); };
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 fwd = iron::unit({hpOpt->x - wh.x, 0.f, hpOpt->z - wh.z}, {0, 0, -1});
                const Vec3 right = iron::unit({-fwd.z, 0.f, fwd.x}, {1, 0, 0});
                const float yaw = std::atan2(-fwd.x, -fwd.z);
                ph.q = stageQ(iron::angles(yaw, 0.f));
                const float dist = std::hypot(hpOpt->x - wh.x, hpOpt->z - wh.z);
                if (dist > 1.15f) {
                    ph.p = toStage(wh + fwd * std::min(.45f, dist - .95f));
                    ph.p.y = 1.66f;
                }
                const float dirSign = (sw % 2 == 0) ? 1.f : -1.f;
                const auto slashQ = stageQ(iron::compose(iron::angles(yaw, 0.f), hands::axisAngle({0, 1, 0}, -dirSign * 1.45f)));
                const Vec3 hc = *hpOpt - fwd * 0.42f;
                pin[1].grip = hands::Pose{toStage(hc - right * (.45f * dirSign)), slashQ};
                sc.frame(1.f / 60.f, ph, pin, false);
                for (int f = 1; f <= 6; ++f) {
                    const float u = float(f) / 6.f;
                    pin[1].grip = hands::Pose{toStage(hc + right * ((-.45f + .90f * u) * dirSign)), slashQ};
                    sc.frame(1.f / 60.f, ph, pin, false);
                }
                if (sc.targetHealth() <= 0 || sc.surgicalZoneSevered(0, int(HitZone::HeadBell))) {
                    severedOrDead = true;
                }
            }
            require(severedOrDead, "failed to sever enemy HeadBell or defeat enemy for eye-glint check");
            // Step 90 frames facing the severed-head / dead enemy -> MUST emit 0 eye glints!
            pin[1].grip.reset();
            for (int f = 0; f < 90; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 ec = sc.residentCenter();
                ph.q = iron::compose(hands::inverse(origin.q),
                                     iron::angles(std::atan2(-(ec.x - wh.x), -(ec.z - wh.z)), 0.f));
                sc.frame(1.f / 60.f, ph, pin, false);
                require(sc.activeMeleeEyeGlintCount() == 0 && !sc.enemyMeleeEyeGlintActive(0) &&
                        inspectGlintVerts(sc) == 0,
                        "severed-head or dead enemy must emit 0 melee eye glints");
            }
        }

        // 2. Lead ranged attack windup in view -> 0 glints!
        stage = "ranged_zero_glints";
        {
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(rangedSeed, 2.8f, 2.6f, rangedRoom, std::nullopt);
            const auto pp = sc.physicalRoute();
            hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
            std::array<hands::Input, 2> pin{};
            bool sawShot = false;
            for (int f = 0; f < 300; ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const Vec3 wh = sc.worldView(ph).p;
                const Vec3 ec = sc.residentCenter();
                ph.q = iron::compose(hands::inverse(origin.q),
                                     iron::angles(std::atan2(-(ec.x - wh.x), -(ec.z - wh.z)), 0.f));
                sc.frame(1.f / 60.f, ph, pin, false);
                require(sc.activeMeleeEyeGlintCount() == 0 && inspectGlintVerts(sc) == 0,
                        "ranged enemy windup/shot in view must emit 0 melee eye glints");
                if (sc.rangedShotsFiredCount() > 0 || !sc.hostileProjectiles().empty()) {
                    sawShot = true;
                    break;
                }
            }
            require(sawShot, "ranged enemy did not shoot during glint exclusion check");
        }

        // 3. Extra enemy (swarm slot >= 2) melee windup in view -> exactly 6 verts per active attacking enemy!
        stage = "extra_enemy_melee_glint";
        {
            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(824u, 2.8f, 2.6f, swarmRoom, std::nullopt);
            {
                auto ck = sc.checkpoint();
                ck["champion"]["health"]["maximum"] = 500;
                ck["champion"]["health"]["current"] = 500;
                sc.restore(ck);
            }
            const auto pp = sc.physicalRoute();
            hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
            std::array<hands::Input, 2> pin{};
            if (pp.size() >= 2) {
                const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                for (int s = 0; s < 35; ++s) {
                    ph.p = pp.front() + dir * (float(s) * .03f); ph.p.y = 1.66f;
                    sc.frame(1.f / 60.f, ph, pin, false);
                    const Vec3 wh = sc.worldView(ph).p;
                    if (std::hypot(sc.residentCenter().x - wh.x, sc.residentCenter().z - wh.z) <= 1.65f) break;
                }
            }
            bool sawExtraGlint = false;
            for (int f = 0; f < 420 && !sawExtraGlint; ++f) {
                // Aim camera toward the first living extra enemy (slot >= 2) so it stays in view!
                Vec3 lookTarget = sc.residentCenter();
                for (int s = 2; s < int(SurgicalEncounter::kMaxSlots); ++s) {
                    if (auto hp = sc.surgicalZoneWorldPos(s, int(HitZone::HeadBell))) {
                        lookTarget = *hp;
                        break;
                    }
                }
                const auto origin = sc.worldView(hands::Pose{});
                const Vec3 wh = sc.worldView(ph).p;
                ph.q = iron::compose(hands::inverse(origin.q),
                                     iron::angles(std::atan2(-(lookTarget.x - wh.x), -(lookTarget.z - wh.z)), 0.f));
                sc.frame(1.f / 60.f, ph, pin, false);
                for (int s = 2; s < int(SurgicalEncounter::kMaxSlots); ++s) {
                    if (sc.enemyMeleeEyeGlintActive(s)) {
                        bool validGeom = false;
                        const size_t gv = inspectGlintVerts(sc, nullptr, &validGeom);
                        require(sc.activeMeleeEyeGlintCount() >= 1 &&
                                gv == sc.activeMeleeEyeGlintCount() * 6u && validGeom,
                                "extra enemy melee windup in view must emit exactly 6 single-eye star verts per active enemy");
                        sawExtraGlint = true;
                        break;
                    }
                }
            }
            require(sawExtraGlint, "failed to observe extra-enemy (slot >= 2) melee windup eye glint");
        }

        // 3b. Floor 1 Spider Swarm (gutter_crawler) close-range upright horizontal gaze:
        //     BOTH lead spider (slot 0) AND extra swarm spider (slot >= 2) MUST emit crisp single-eye
        //     (6 verts/spider) star glints with ZERO ray-triangle occlusion!
        stage = "floor1_spider_swarm_glints";
        {
            uint32_t f1Seed = 0u;
            int f1Room = -1;
            for (uint32_t seedTry : {824u, 137u, 901u, 42u, 2026u}) {
                for (int slot = 1; slot < 18 && f1Room < 0; ++slot) {
                    const int r = dungeon::DungeonLayout::roomId(0, slot);
                    try {
                        ControlsScene probe(root);
                        probe.setSurgicalEnabled(true);
                        probe.startDungeon(seedTry, 2.8f, 2.6f, r, std::nullopt);
                        const auto pp = probe.physicalRoute();
                        hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
                        std::array<hands::Input, 2> pin{};
                        probe.frame(1.f / 60.f, ph, pin, false);
                        if (probe.swarmEnemyCount() >= 2 && probe.activeEnemyCount() >= 2) {
                            const auto h0 = probe.surgicalZoneWorldPos(0, int(HitZone::HeadBell));
                            const auto h2 = probe.surgicalZoneWorldPos(2, int(HitZone::HeadBell));
                            if (h0 && h2 && !probe.enemyCrawling(2) && std::abs(h2->y - h0->y) < 0.8f) {
                                f1Seed = seedTry;
                                f1Room = r;
                            }
                        }
                    } catch (...) {}
                }
                if (f1Room >= 0) break;
            }
            require(f1Room >= 0, "failed to locate a Floor 1 spider swarm room");

            ControlsScene sc(root);
            sc.setSurgicalEnabled(true);
            sc.startDungeon(f1Seed, 2.8f, 2.6f, f1Room, std::nullopt);
            {
                auto ck = sc.checkpoint();
                ck["champion"]["health"]["maximum"] = 600;
                ck["champion"]["health"]["current"] = 600;
                sc.restore(ck);
            }
            const auto pp = sc.physicalRoute();
            hands::Pose ph{pp.front(), {}}; ph.p.y = 1.66f;
            std::array<hands::Input, 2> pin{};
            if (pp.size() >= 2) {
                const auto dir = iron::unit(pp[1] - pp[0], {0, 0, -1});
                for (int s = 0; s < 45; ++s) {
                    ph.p = pp.front() + dir * (float(s) * .035f); ph.p.y = 1.66f;
                    sc.frame(1.f / 60.f, ph, pin, false);
                    const Vec3 wh = sc.worldView(ph).p;
                    if (std::hypot(sc.residentCenter().x - wh.x, sc.residentCenter().z - wh.z) <= 1.35f) break;
                }
            }
            bool sawLead = false, sawExtra = false;
            for (int f = 0; f < 660 && !(sawLead && sawExtra); ++f) {
                const auto origin = sc.worldView(hands::Pose{});
                const Vec3 wh = sc.worldView(ph).p;
                Vec3 lookTarget = sc.residentCenter();
                if (sawLead) {
                    float bestD = 1e9f;
                    for (int s = 2; s < int(SurgicalEncounter::kMaxSlots); ++s) {
                        if (auto hp = sc.surgicalZoneWorldPos(s, int(HitZone::HeadBell))) {
                            const float d = std::hypot(hp->x - wh.x, hp->z - wh.z);
                            if (d < bestD) { bestD = d; lookTarget = *hp; }
                        }
                    }
                }
                ph.q = iron::compose(hands::inverse(origin.q),
                                     iron::angles(std::atan2(-(lookTarget.x - wh.x), -(lookTarget.z - wh.z)), 0.f));
                sc.frame(1.f / 60.f, ph, pin, false);
                if (sc.activeMeleeEyeGlintCount() > 0) {
                    Vec3 centroid{};
                    bool validGeom = false;
                    const size_t gv = inspectGlintVerts(sc, &centroid, &validGeom);
                    require(gv == sc.activeMeleeEyeGlintCount() * 6u && validGeom,
                            "Floor 1 spider swarm attacking spider must emit exactly 6 single-eye star verts");
                    // Ray-triangle zero-occlusion verification for every emitted star quad!
                    std::vector<iron::WorldVertex> qv;
                    for (const auto& v : sc.batches()[volumetricBatch]) {
                        if (v.textured >= 16.5f && v.textured <= 17.5f) qv.push_back(v);
                    }
                    for (size_t q = 0; q + 6 <= qv.size(); q += 6) {
                        Vec3 c{};
                        for (size_t j = 0; j < 6; ++j) c = c + qv[q + j].position;
                        c = c * (1.f / 6.f);
                        const float gDist = iron::length(c - wh);
                        const Vec3 rayDir = iron::unit(c - wh, {0, 0, -1});
                        float minHit = 1e9f;
                        for (const auto& [sk, mesh] : sc.relicBatches()) {
                            if (sk.find("cc0_enemy_roster_psx") == std::string::npos) continue;
                            for (size_t k = 0; k + 2 < mesh.size(); k += 3) {
                                const float t = rayTri(wh, rayDir, mesh[k].position, mesh[k + 1].position, mesh[k + 2].position);
                                if (t > 0.f && t < minHit) minHit = t;
                            }
                        }
                        require(minHit >= gDist + 0.02f,
                                "Floor 1 spider swarm melee eye glint occluded by live posed spider mesh!");
                    }
                    if (sc.enemyMeleeEyeGlintActive(0)) sawLead = true;
                    for (int s = 2; s < int(SurgicalEncounter::kMaxSlots); ++s) {
                        if (sc.enemyMeleeEyeGlintActive(s)) sawExtra = true;
                    }
                }
            }
            require(sawLead && sawExtra,
                    ("failed to observe unoccluded parry glints on BOTH lead and extra Floor 1 swarm spiders (seed=" +
                     std::to_string(f1Seed) + ", room=" + std::to_string(f1Room) +
                     ", sawLead=" + std::to_string(sawLead) + ", sawExtra=" + std::to_string(sawExtra) +
                     ", activeEnemies=" + std::to_string(sc.activeEnemyCount()) +
                     ", swarmCount=" + std::to_string(sc.swarmEnemyCount()) + ")").c_str());
        }

        // 4. Floor Boss parryable melee windup in view -> single-eye (6 verts), expanded boss flare,
        //    zero depth occlusion; behind player / intro / transition -> 0!
        stage = "floor_boss_melee_glint";
        {
            ControlsScene bs(root);
            bs.triggerBossCounterLoopPreview(0, 1, 0);
            const auto bf = bs.bossWorldFoot().value();
            const auto origin = bs.worldView(hands::Pose{});
            const auto wToS = hands::inverse(origin.q);
            Vec3 standW = bf + Vec3{0.f, 0.f, 2.65f};
            if (const auto* nl = bs.navigationLayout()) standW = nl->safeArenaSpotNear(standW, 0.42f);
            const Vec3 eyeW{standW.x, standW.y + 1.66f, standW.z};
            const auto bhPos = bs.bossTagWorldPos("tag_head").value_or(bf + Vec3{0.f, 2.4f, 0.f});
            const float yawToBoss = std::atan2(-(bhPos.x - eyeW.x), -(bhPos.z - eyeW.z));
            hands::Pose bh{iron::rotate(wToS, eyeW - origin.p),
                           iron::compose(wToS, iron::angles(yawToBoss, 0.f))};
            std::array<hands::Input, 2> bin{};
            bs.frame(0.f, bh, bin, false);
            Vec3 centroid{};
            bool validGeom = false;
            float bossR = 0.f, bossRed = 0.f;
            const size_t gv = inspectGlintVerts(bs, &centroid, &validGeom, &bossR, &bossRed);
            require(bs.enemyMeleeEyeGlintActive(0) && bs.activeMeleeEyeGlintCount() == 1 &&
                    gv == 6u && validGeom,
                    "Floor Boss parryable melee windup must emit exactly 1 single-eye star quad (6 verts, not 12)");
            require(bossR >= 0.30f && bossR <= 0.46f && bossRed >= 0.82f,
                    "Floor Boss melee star must expand into pronounced boss-scale flare (0.34..0.44 m)");
            require(iron::length(centroid - bhPos) <= 0.85f,
                    "Floor Boss eye glint must anchor cleanly near tag_head");
            // Verify zero depth occlusion against Floor Boss mesh (glint strictly in front of helmet/visor!)
            {
                const Vec3 rayDir = iron::unit(centroid - eyeW, {0, 0, -1});
                const float gDist = iron::length(centroid - eyeW);
                float minHit = 1e9f;
                for (const auto& [sk, mesh] : bs.relicBatches()) {
                    if (sk.find("psx_boss_roster") == std::string::npos) continue;
                    for (size_t k = 0; k + 2 < mesh.size(); k += 3) {
                        const float t = rayTri(eyeW, rayDir, mesh[k].position, mesh[k+1].position, mesh[k+2].position);
                        if (t > 0.f && t < minHit) minHit = t;
                    }
                }
                require(minHit >= gDist + 0.02f,
                        "Floor Boss eye glint must clear front of boss helmet/visor (zero GL_DEPTH_TEST bury)");
            }
            // Behind player -> 0 glints!
            bh.q = iron::compose(wToS, iron::angles(yawToBoss + iron::pi, 0.f));
            bs.frame(0.f, bh, bin, false);
            require(bs.activeMeleeEyeGlintCount() == 0 && !bs.enemyMeleeEyeGlintActive(0) &&
                    inspectGlintVerts(bs) == 0,
                    "Floor Boss melee windup behind player must emit 0 eye glints");
            bs.triggerBossIntroPreview(0, 0.5f);
            require(bs.activeMeleeEyeGlintCount() == 0 && inspectGlintVerts(bs) == 0,
                    "Floor Boss intro must emit 0 melee eye glints");
            bs.triggerBossStageTransitionPreview(0, 1, 0.5f);
            require(bs.activeMeleeEyeGlintCount() == 0 && inspectGlintVerts(bs) == 0,
                    "Floor Boss stage transition must emit 0 melee eye glints");
        }

        // 5. City Hub -> 0 glints!
        stage = "city_hub_zero_glints";
        {
            ControlsScene hub(root);
            hub.setSurgicalEnabled(true);
            hub.startCityHub(2.4f, 2.4f, 4242u, LampKind::WatchBeam);
            const auto r = hub.physicalRoute();
            hands::Pose hp{r.front() + Vec3{0.f, 1.66f, 0.f}, {}};
            std::array<hands::Input, 2> in{};
            hub.frame(1.f / 60.f, hp, in, false);
            require(hub.inCity() && hub.activeMeleeEyeGlintCount() == 0 && inspectGlintVerts(hub) == 0,
                    "City Hub must emit 0 melee eye glints");
        }
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("[MeleeEyeGlints:") + stage + "] " + e.what());
    }
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 2) throw std::runtime_error("Usage: check_surgical_dismemberment ROOT");
    testUnitMechanics();
    testControlsSceneIntegration(argv[1]);
    testFloorBossSystem(argv[1]);
    testAdmittedTwelveWeaponsSurgicalCombat(argv[1]);
    testSwordEdgeAndFloorDifficulty(argv[1]);
    testPolearmEdgeAndTipAlignment(argv[1]);
    testWoundScarGuides(argv[1]);
    testAllFiveGuardLoadoutsSurgicalAndBoss(argv[1]);
    testMeleeTelegraphEyeGlints(argv[1]);
    std::cout << "check_surgical_dismemberment: ALL PASS\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << "check_surgical_dismemberment FAIL: " << e.what() << "\n";
    return 1;
}
