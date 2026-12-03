#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ITER_DIR="${ROOT_DIR}/prototypes/combat_iterations"
IRON_INCLUDE="${IRON_INCLUDE:-/home/blux/de-xr/Iron-Soldier-XR/include}"
CXX="${CXX:-c++}"
CXXFLAGS=(-std=c++20 -O2 -Wall -Wextra -Werror -I "${ROOT_DIR}/native" -I "${IRON_INCLUDE}")

TMP_DIR="$(mktemp -d /tmp/vesper_combat_iterations.XXXXXX)"
trap 'rm -rf "${TMP_DIR}"' EXIT

TESTS=(
  "roster_24:${ITER_DIR}/check_roster.cpp"
  "quest3_controls:${ITER_DIR}/check_quest3.cpp"
  "iter01_blood_and_brass_v2:${ITER_DIR}/01_blood_and_brass_v2/check_sim.cpp"
  "iter02_sekiro_posture_duel:${ITER_DIR}/02_sekiro_posture_duel/check_sim.cpp"
  "iter03_superhot_tactical:${ITER_DIR}/03_superhot_tactical/check_sim.cpp"
  "iter04_anatomical_dismemberment:${ITER_DIR}/04_anatomical_dismemberment/check_sim.cpp"
  "iter05_dual_grimoire_gunfu:${ITER_DIR}/05_dual_grimoire_gunfu/check_sim.cpp"
  "iter06_iron_vanguard_phalanx:${ITER_DIR}/06_iron_vanguard_phalanx/check_sim.cpp"
  "iter07_arkham_fall_crawler:${ITER_DIR}/07_arkham_fall_crawler/check_sim.cpp"
  "iter08_tactical_fps_ossuary:${ITER_DIR}/08_tactical_fps_ossuary/check_sim.cpp"
  "iter09_character_action_spectacle:${ITER_DIR}/09_character_action_spectacle/check_sim.cpp"
  "iter10_physics_momentum_duel:${ITER_DIR}/10_physics_momentum_duel/check_sim.cpp"
  "iter11_monster_hunt_weakpoint:${ITER_DIR}/11_monster_hunt_weakpoint/check_sim.cpp"
  "iter12_vesper_grand_synthesis:${ITER_DIR}/12_vesper_grand_synthesis/check_sim.cpp"
  "iter13_sairento_hellsweeper_acrobatics:${ITER_DIR}/13_sairento_hellsweeper_acrobatics/check_sim.cpp"
)

echo "=== Vesper Ossuary Combat Iterations Verification Suite ==="
echo "Compiler: ${CXX} ${CXXFLAGS[*]}"
echo

passed=0
total="${#TESTS[@]}"

for entry in "${TESTS[@]}"; do
  name="${entry%%:*}"
  src="${entry#*:}"
  bin="${TMP_DIR}/${name}"
  echo "[BUILD] ${name} (${src#${ROOT_DIR}/})"
  "${CXX}" "${CXXFLAGS[@]}" "${src}" -o "${bin}"
  echo "[RUN]   ${name}"
  (cd "${ROOT_DIR}" && "${bin}")
  passed=$((passed + 1))
  echo
done

echo "=== RESULT: ${passed}/${total} PASS (0 warnings) ==="
