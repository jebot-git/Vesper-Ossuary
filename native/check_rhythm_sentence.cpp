#include "controls_scene.hpp"
#include "rhythm_sentence.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace vesper;
using namespace vesper::vr;

namespace {
void require(bool ok, const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}

void checkControllerRules() {
    sentence::Controller s;
    const std::array<bool, 3> allAlive{true, true, true};
    s.beginEncounter(0, sentence::Bounds{-4.f, 4.f, -4.f, 4.f, true});
    require(s.wallsLocked, "phantom walls should lock on encounter start");

    // 1. Single-cue arbitration + CueBulletTime
    require(s.canPresentCue(0), "lead should be able to present first cue");
    s.onCuePrepared(0);
    require(!s.canPresentCue(1), "second enemy must not present a simultaneous cue");
    s.updateBulletTime(1.f / 60.f, true, false, false, 0);
    require(std::abs(s.timeScale - sentence::kCueBulletTimeScale) < 1e-4f, "cue bullet time scale mismatch");
    require(s.worldDesaturate == 0.f, "cue bullet time must stay full color");
    require(s.wallAlpha > 0.f, "phantom wall alpha should ramp up when locked");

    // 2. On-beat cue clear -> Same-Enemy Combo (4 chained hits on same enemy -> advance to enemy 1)
    s.onCueResolved(0, true, false, allAlive);
    require(s.phase == sentence::Phase::SameEnemyCombo, "on-beat clear must enter SameEnemyCombo");
    require(s.comboTarget == 0, "comboTarget must match the cleared attacker");
    s.updateBulletTime(1.f / 60.f, true, false, false, 0);
    require(std::abs(s.timeScale - 1.0f) < 1e-4f, "combo should resume 1.0x time");
    require(!s.onComboHit(1, allAlive), "combo hit on wrong enemy must be rejected");
    for (int hit = 1; hit < sentence::kMaxComboHits; ++hit) {
        require(s.onComboHit(0, allAlive), "chained hit on same enemy should register");
        require(s.phase == sentence::Phase::SameEnemyCombo && s.comboTarget == 0, "combo ended prematurely");
    }
    require(s.onComboHit(0, allAlive), "final combo hit should register");
    require(s.phase == sentence::Phase::Approach && s.comboTarget == -1, "combo should finish after max hits");
    require(s.activeAttacker == 1, "active attacker should advance to next living enemy after combo");

    // 3. Off-beat cue clear -> skip combo, advance cleanly to enemy 2
    s.onCuePrepared(1);
    s.onCueResolved(1, false, false, allAlive);
    require(s.phase == sentence::Phase::Approach && s.comboTarget == -1, "off-beat clear must skip combo");
    require(s.activeAttacker == 2, "off-beat clear must advance to next enemy");

    // 4. Pure dodge -> skip combo, wrap cleanly back to enemy 0
    s.onCuePrepared(2);
    s.onCueResolved(2, true, true, allAlive);
    require(s.phase == sentence::Phase::Approach && s.comboTarget == -1, "dodge must skip combo");
    require(s.activeAttacker == 0, "dodge must advance to next enemy");

    // 5. Reload bullet-time (0.25x, greyscale world, player full color, damage-interruptible)
    s.updateBulletTime(1.f / 60.f, true, true, false, 0);
    require(std::abs(s.timeScale - sentence::kReloadBulletTime) < 1e-4f, "reload must trigger 0.25x bullet time");
    require(s.worldDesaturate > 0.99f && s.playerFullColor, "reload must set greyscale world + full-color player");
    s.onPlayerDamaged(true, false);
    require(std::abs(s.timeScale - 1.0f) < 1e-4f && s.worldDesaturate == 0.f, "damage must immediately end reload bullet-time");
    // Must stay interrupted while same reload continues, then work on fresh reload.
    s.updateBulletTime(1.f / 60.f, true, true, false, 0);
    require(std::abs(s.timeScale - 1.0f) < 1e-4f, "interrupted reload must not immediately re-enter bullet-time");
    s.updateBulletTime(1.f / 60.f, true, false, false, 0);
    s.updateBulletTime(1.f / 60.f, true, true, false, 0);
    require(std::abs(s.timeScale - sentence::kReloadBulletTime) < 1e-4f, "fresh reload should re-enter bullet-time");
    s.updateBulletTime(1.f / 60.f, true, false, false, 0);

    // 6. Spellcasting progressive slowdown (0.45 -> 0.35 -> 0.18 -> 0.06 -> 0.00 complete time stop)
    s.updateBulletTime(1.f / 60.f, true, false, true, 0);
    require(std::abs(s.timeScale - sentence::kSpellEntryTimeScale) < 1e-4f && s.worldDesaturate > 0.99f, "spell entry scale mismatch");
    const std::array<float, 4> expected{0.35f, 0.18f, 0.06f, 0.00f};
    for (int r = 1; r <= 4; ++r) {
        s.updateBulletTime(1.f / 60.f, true, false, true, r);
        require(std::abs(s.timeScale - expected[size_t(r - 1)]) < 1e-4f, "spell progressive rune scale mismatch");
        require(s.worldDesaturate > 0.99f && s.playerFullColor, "spell must preserve greyscale world + full-color player");
    }
    require(s.timeStopped(), "final rune (4/4) must trigger 0.00x complete time stop");
    // Release spell -> clean 1.0x full color resume
    s.updateBulletTime(1.f / 60.f, true, false, false, 0);
    require(std::abs(s.timeScale - 1.0f) < 1e-4f && s.worldDesaturate == 0.f && !s.timeStopped(),
            "releasing spell must resume 1.0x full color");

    // Damage interruption during early spell runes
    s.updateBulletTime(1.f / 60.f, true, false, true, 2);
    require(std::abs(s.timeScale - 0.18f) < 1e-4f, "rune 2 scale mismatch");
    s.onPlayerDamaged(false, true);
    require(std::abs(s.timeScale - 1.0f) < 1e-4f && s.worldDesaturate == 0.f, "damage must immediately end spell bullet-time");

    // 7. Phantom wall clamping & clean dissolve on encounter clear
    const auto clamped = s.arena.clamp({10.f, 0.f, -10.f}, 0.25f);
    require(clamped.x <= 3.76f && clamped.z >= -3.76f, "phantom wall clamp failed");
    s.endEncounter(true);
    require(!s.wallsLocked, "phantom walls must unlock when encounter clears");
    for (int i = 0; i < 60; ++i) s.updateBulletTime(1.f / 30.f, false, false, false, 0);
    require(s.wallAlpha == 0.f, "phantom walls must dissolve cleanly to 0 alpha");
}

void checkSceneIntegration(const char* root) {
    ControlsScene scene(root);
    scene.setRhythmEnabled(true);
    constexpr int room = 19;
    scene.startDungeon(824, 2.8f, 2.6f, room, std::nullopt);
    const auto path = scene.physicalRoute();
    hands::Pose head{path.front(), {}};
    head.p.y = 1.66f;
    std::array<hands::Input, 2> inputs{};
    inputs[1].grip = hands::Pose{};
    const auto offset = iron::Vec3{.12f, -.42f, -.12f};

    auto kit = scene.checkpoint();
    for (auto& item : kit["items"]) {
        if (item["key"] == "baroness_glass") {
            item["place"] = "hand";
            item["slot"] = 1;
        }
    }
    scene.restore(kit);

    auto tick = [&] {
        inputs[1].grip->p = head.p + offset;
        scene.frame(1.f / 60.f, head, inputs, false);
    };

    const auto axis = iron::unit(path[1] - path[0]);
    for (int i = 0; i < 150 && !scene.rhythmCombatActive(); ++i) {
        if (i > 3) head.p = head.p + axis * .006f;
        tick();
    }
    require(scene.rhythmCombatActive(), "failed to enter rhythm combat");
    require(scene.phantomWallsLocked(), "phantom walls must lock on rhythm encounter start");

    // Verify living, moving enemies + phantom wall rendering
    iron::Vec3 prevLead = scene.residentCenter();
    auto prevFlanks = scene.rhythmFlankCenters();
    float leadTravel = 0.f;
    float flankTravel = 0.f;
    for (int f = 0; f < 90; ++f) {
        tick();
        const auto curLead = scene.residentCenter();
        leadTravel += std::hypot(curLead.x - prevLead.x, curLead.z - prevLead.z);
        prevLead = curLead;
        const auto curFlanks = scene.rhythmFlankCenters();
        if (curFlanks.size() == prevFlanks.size()) {
            for (size_t i = 0; i < curFlanks.size(); ++i) {
                flankTravel += std::hypot(curFlanks[i].x - prevFlanks[i].x, curFlanks[i].z - prevFlanks[i].z);
            }
        }
        prevFlanks = curFlanks;
    }
    require(scene.phantomWallAlpha() > 0.5f, "phantom wall alpha did not ramp up");
    require(!scene.batches()[phantomWallBatch].empty(), "phantom wall spectral barrier geometry missing");
    require(leadTravel > 0.05f || flankTravel > 0.05f, "enemies stood static instead of moving during rhythm combat");

    // Verify reload bullet-time (pistol cylinder open -> 0.25x + greyscale world)
    auto openCyl = scene.checkpoint();
    for (auto& item : openCyl["items"]) {
        if (item["key"] == "baroness_glass") {
            item["chambered"] = false;
            item["breechOpen"] = true;
        }
    }
    scene.restore(openCyl);
    for (int i = 0; i < 150 && !scene.rhythmCombatActive(); ++i) {
        if (i > 3) head.p = head.p + axis * .006f;
        tick();
    }
    tick();
    require(std::abs(scene.worldTimeScale() - sentence::kReloadBulletTime) < 0.01f,
            "open pistol cylinder did not trigger 0.25x reload bullet-time");
    require(scene.worldDesaturate() > 0.99f,
            "open pistol cylinder did not trigger greyscale world");
    // Close cylinder -> full color restored
    for (auto& item : openCyl["items"]) {
        if (item["key"] == "baroness_glass") item["breechOpen"] = false;
    }
    scene.restore(openCyl);
    tick();
    require(scene.worldDesaturate() < 0.01f, "closing cylinder did not restore full color");
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 2) throw std::runtime_error("Usage: check_rhythm_sentence ROOT");
    checkControllerRules();
    checkSceneIntegration(argv[1]);
    std::cout << "Clear Rhythmic Sentence controller, phantom walls, living enemies, reload & spell bullet-time passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
