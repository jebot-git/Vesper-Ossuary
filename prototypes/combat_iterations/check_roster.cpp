#include "roster_24.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace vesper::vr::combat_iter;
using vesper::hands::Pose;
using vesper::hands::Side;

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

void testRosterAgainstManifest() {
    require(kRoster24.size() == 24, "kRoster24 must have 24 weapons");
    require(countByClass(WeaponClass::Sword) == 6, "6 swords");
    require(countByClass(WeaponClass::Polearm) == 6, "6 polearms");
    require(countByClass(WeaponClass::Pistol) == 6, "6 pistols");
    require(countByClass(WeaponClass::Rifle) == 6, "6 rifles");

    std::ifstream in("prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic/manifest.json");
    require(in.good(), "manifest.json must be readable from repo root");
    const auto manifest = nlohmann::json::parse(in);
    const auto& weapons = manifest.at("weapons");
    require(weapons.size() == 24, "manifest.json must contain 24 weapons");

    std::set<std::string> seen_slots;
    std::set<uint8_t> seen_traits;
    std::vector<uint8_t> pistol_caps;

    for (size_t i = 0; i < weapons.size(); ++i) {
        const auto& mw = weapons.at(i);
        const std::string slot_id = mw.at("slot_id").get<std::string>();
        const std::string label = mw.at("label").get<std::string>();
        const std::string cls = mw.at("class").get<std::string>();
        const std::string model = mw.at("model").get<std::string>();
        const float length_m = mw.at("length_m").get<float>();

        const WeaponSpec* spec = findWeapon(slot_id);
        require(spec != nullptr, "every manifest weapon must exist in kRoster24");
        require(spec->index == i, "kRoster24 index order matches manifest");
        require(spec->label == label, "weapon label matches manifest");
        require(weaponClassName(spec->weapon_class) == cls, "weapon class matches manifest");
        require(spec->model_path == model, "model path matches manifest");
        require(std::abs(spec->length_m - length_m) < 0.002f, "length_m matches manifest");
        require(spec->length_m > 0.25f && spec->length_m < 2.0f, "length_m in sane physical range");
        require(spec->base_damage > 0.f && spec->guard_pressure > 0.f && spec->posture_damage > 0.f,
                "combat stats positive");
        require(spec->mass_kg > 0.3f && spec->mass_kg < 5.0f, "mass_kg in sane physical range");

        require(seen_slots.insert(slot_id).second, "unique slot_id");
        require(seen_traits.insert(static_cast<uint8_t>(spec->per_weapon_trait)).second,
                "unique per_weapon_trait across all 24 weapons");

        if (spec->weapon_class == WeaponClass::Pistol) {
            const uint8_t mcap = mw.at("capacity").get<uint8_t>();
            require(spec->capacity == mcap, "pistol capacity matches manifest");
            pistol_caps.push_back(spec->capacity);
        } else if (spec->weapon_class == WeaponClass::Rifle) {
            const uint8_t mcap = mw.at("capacity").get<uint8_t>();
            require(spec->capacity == mcap, "rifle capacity matches manifest");
            require(spec->capacity >= 4 && spec->capacity <= 8, "rifle capacity in 4..8");
        } else {
            require(spec->capacity == 0, "melee capacity is 0");
            require(spec->min_cut_travel_m >= 0.12f, "melee min_cut_travel_m >= 0.12m");
        }

        const auto idx_opt = findWeaponIndex(slot_id);
        require(idx_opt.has_value() && &weaponByIndex(*idx_opt) == spec, "lookup helpers agree");
    }

    std::sort(pistol_caps.begin(), pistol_caps.end());
    const std::vector<uint8_t> expected_pistol_caps{4, 5, 6, 8, 10, 12};
    require(pistol_caps == expected_pistol_caps,
            "Night Study pistol capacities must be exactly {4,5,6,8,10,12}");

    const auto swords = weaponIndicesByClass(WeaponClass::Sword);
    const auto polearms = weaponIndicesByClass(WeaponClass::Polearm);
    const auto pistols = weaponIndicesByClass(WeaponClass::Pistol);
    const auto rifles = weaponIndicesByClass(WeaponClass::Rifle);
    for (size_t idx : swords)   require(weaponByIndex(idx).weapon_class == WeaponClass::Sword, "sword class");
    for (size_t idx : polearms) require(weaponByIndex(idx).weapon_class == WeaponClass::Polearm, "polearm class");
    for (size_t idx : pistols)  require(weaponByIndex(idx).weapon_class == WeaponClass::Pistol, "pistol class");
    for (size_t idx : rifles)   require(weaponByIndex(idx).weapon_class == WeaponClass::Rifle, "rifle class");
}

void testSixDoFRigAndGestures() {
    SixDoFRig rig{};
    rig.equipWeapon(Side::Right, 0); // Hourhand Rapier
    rig.equipWeapon(Side::Left, 12); // Grafting Knuckle

    const Pose head{{0.f, 1.66f, 0.f}, {0.f, 0.f, 0.f, 1.f}};
    Pose lpose{{-0.25f, 1.25f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};
    Pose rpose{{ 0.25f, 1.25f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};

    // Initialize tracking
    rig.update(0.016f, head, lpose, 0.f, 1.f, rpose, 0.f, 1.f);

    // 1. Deliberate cut: 8 frames * 16 ms = 128 ms (>= 95 ms), 24 cm sweep
    bool saw_cut = false;
    for (int i = 0; i < 8; ++i) {
        rpose.p.x -= 0.03f;
        rig.update(0.016f, head, lpose, 0.f, 1.f, rpose, 0.f, 1.f);
        if (rig.right().cut_qualified) saw_cut = true;
    }
    require(saw_cut, "deliberate 128ms / 24cm swing must qualify as cut");

    // 2. Rapid oscillation must NOT qualify as cut
    rig.right().resetGestures();
    bool osc_cut = false;
    for (int i = 0; i < 10; ++i) {
        rpose.p.x += (i % 2 == 0) ? 0.025f : -0.025f;
        rig.update(0.016f, head, lpose, 0.f, 1.f, rpose, 0.f, 1.f);
        if (rig.right().cut_qualified) osc_cut = true;
    }
    require(!osc_cut, "rapid wrist oscillation must not qualify as cut");

    // 3. Deliberate axial thrust (>= 9.5 cm along -Z, >= 55 ms, >= 3 samples)
    rig.right().resetGestures();
    rpose = {{0.25f, 1.25f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};
    rig.update(0.016f, head, lpose, 0.f, 1.f, rpose, 0.f, 1.f);
    bool saw_thrust = false;
    for (int i = 0; i < 5; ++i) {
        rpose.p.z -= 0.025f; // 12.5 cm forward along -Z over 80 ms
        rig.update(0.016f, head, lpose, 0.f, 1.f, rpose, 0.f, 1.f);
        if (rig.right().thrust_qualified) saw_thrust = true;
    }
    require(saw_thrust, "12.5cm axial thrust over 80ms must qualify");
    require(!rig.right().thrust_ready, "thrust requires pullback before next jab");

    // Pull back 7.5 cm (>= 6 cm) to re-arm thrust
    for (int i = 0; i < 3; ++i) {
        rpose.p.z += 0.025f;
        rig.update(0.016f, head, lpose, 0.f, 1.f, rpose, 0.f, 1.f);
    }
    require(rig.right().thrust_ready, "pullback >= 6cm must re-arm thrust");

    // 4. Two-handed brace for Polearm & Rifle
    rig.equipWeapon(Side::Right, 6); // Bone Ladder (polearm)
    rig.equipWeapon(Side::Left, -1);
    rpose = {{0.18f, 1.20f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};
    lpose = {{0.18f, 1.20f, -0.75f}, {0.f, 0.f, 0.f, 1.f}}; // 0.40 m ahead on shaft
    rig.update(0.016f, head, lpose, 0.f, 1.f, rpose, 0.f, 1.f);
    require(rig.two_handed_braced, "polearm with both hands gripping at 0.40m must be braced");
    require(std::abs(rig.brace_distance_m - 0.40f) < 1e-3f, "brace_distance_m == 0.40m");
    require(rig.bracePair().has_value(), "bracePair populated when braced");

    // 5. Holster draw/stow/swap
    const iron::Vec3 back_right = rig.holsterWorldPos(HolsterSlot::BackRight);
    rpose.p = back_right;
    rig.update(0.016f, head, lpose, 0.f, 0.f, rpose, 0.f, 1.f);
    const int before_hand = rig.right().equipped_weapon;
    const int before_holster = rig.holsterWeapon(HolsterSlot::BackRight);
    require(rig.tryHolsterSwap(Side::Right), "holster swap at BackRight must succeed");
    require(rig.right().equipped_weapon == before_holster &&
            rig.holsterWeapon(HolsterSlot::BackRight) == before_hand,
            "holster swap exchanges hand and holster weapon");

    // 6. frameChange() invariance: large stage translation + rotation with physically still hands
    PlayspaceLocomotion loco{};
    vesper::vr::PhysicalRoom room{};
    room.floor = {{-2.f, 0.f, -2.f}, {2.f, 0.f, -2.f}, {2.f, 0.f, 2.f}, {-2.f, 0.f, 2.f}};
    require(loco.configure(room, {3.0f, 3.0f}, iron::Vec3{0.f, 1.66f, 0.f}), "configure room");

    const Pose local_head{{0.f, 1.66f, 0.f}, {0.f, 0.f, 0.f, 1.f}};
    const Pose local_l{{-0.25f, 1.25f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};
    const Pose local_r{{ 0.25f, 1.25f, -0.35f}, {0.f, 0.f, 0.f, 1.f}};
    rig.update(0.016f, loco.mapToWorld(local_head),
               loco.mapToWorld(local_l), 0.f, 1.f,
               loco.mapToWorld(local_r), 0.f, 1.f);

    for (int step = 1; step <= 8; ++step) {
        const Pose next_stage{{step * 0.45f, 0.f, -step * 0.30f}, iron::angles(step * 0.12f)};
        const Pose delta = loco.setStagePose(next_stage);
        rig.update(0.016f, loco.mapToWorld(local_head),
                   loco.mapToWorld(local_l), 0.f, 1.f,
                   loco.mapToWorld(local_r), 0.f, 1.f, delta);
        require(rig.right().speed_mps < 1e-3f, "stage move must produce 0 hand speed");
        require(rig.left().speed_mps < 1e-3f, "stage move must produce 0 left hand speed");
        require(rig.combinedMotionSpeed() < 1e-3f, "stage move must produce 0 combined motion");
        require(!rig.right().cut_qualified && !rig.right().thrust_qualified,
                "stage move must never trigger false cut or thrust");
    }
}

void testPlayspaceLocomotion() {
    vesper::vr::PhysicalRoom room{};
    room.floor = {{-1.8f, 0.f, -1.8f}, {1.8f, 0.f, -1.8f}, {1.8f, 0.f, 1.8f}, {-1.8f, 0.f, 1.8f}};
    // Add a pillar obstacle in the back-right corner
    vesper::vr::RoomFeature pillar{};
    pillar.label = "pillar";
    pillar.bottom = 0.f;
    pillar.top = 2.4f;
    pillar.footprint = {{1.1f, 0.f, 1.1f}, {1.7f, 0.f, 1.1f}, {1.7f, 0.f, 1.7f}, {1.1f, 0.f, 1.7f}};
    room.features.push_back(pillar);

    PlayspaceLocomotion loco{};
    require(loco.configure(room, {3.0f, 3.0f}, iron::Vec3{0.f, 1.66f, 0.f}, 0.12f),
            "clearWalkingRoom must find valid walkable rectangle");
    require(loco.clear_room.area.width >= 1.5f && loco.clear_room.area.depth >= 1.5f,
            "walkable rectangle has expected room-scale dimensions");

    // Out-of-bounds raw position must clamp strictly inside clear_room
    loco.update(0.016f, {5.0f, 1.66f, -5.0f});
    require(loco.isInsideClearRoom(loco.head_stage_pos), "clamped head remains inside clear_room");

    // Neutral anchor + lateral dodge lean (>= 16 cm)
    loco.update(0.016f, {0.f, 1.66f, 0.f});
    loco.setNeutralAnchor(loco.head_stage_pos, 0.f);
    loco.update(0.016f, {0.10f, 1.66f, 0.f});
    require(!loco.dodge_lean_active, "10cm lean below 16cm threshold");
    loco.update(0.016f, {0.18f, 1.66f, 0.f});
    require(loco.dodge_lean_active && loco.dodge_lean_sign == 1, "18cm right lean triggers dodge");
    loco.update(0.016f, {-0.17f, 1.66f, 0.f});
    require(loco.dodge_lean_active && loco.dodge_lean_sign == -1, "17cm left lean triggers dodge");

    // Forward lunge / Mikiri step (>= 22 cm along -Z)
    loco.update(0.016f, {0.f, 1.66f, -0.15f});
    require(!loco.forward_lunge_active, "15cm step below 22cm lunge threshold");
    loco.update(0.016f, {0.f, 1.66f, -0.25f});
    require(loco.forward_lunge_active, "25cm forward step triggers Mikiri lunge");

    // Physical crouch (head y <= 1.15 m)
    loco.update(0.016f, {0.f, 1.30f, 0.f});
    require(!loco.crouched, "1.30m head height is not crouched");
    loco.update(0.016f, {0.f, 1.10f, 0.f});
    require(loco.crouched, "1.10m head height triggers crouch");

    // Stage move + exact 0.0 m anchor return
    (void)loco.setStagePose({{4.25f, 0.f, -3.75f}, iron::angles(0.75f)});
    require(loco.anchorDriftMeters() > 5.0f, "stage moved away from anchor");
    (void)loco.returnToStageAnchor();
    require(loco.anchorDriftMeters() == 0.0f, "returnToStageAnchor restores exact 0.0 m anchor");
}

} // namespace

int main() {
    testRosterAgainstManifest();
    testSixDoFRigAndGestures();
    testPlayspaceLocomotion();
    std::cout << "PASS check_roster24: 24 weapons (6/6/6/6, pistol caps 4/5/6/8/10/12), "
                 "6DoF gestures/holsters/frameChange, PlayspaceLocomotion verified.\n";
    return 0;
}
