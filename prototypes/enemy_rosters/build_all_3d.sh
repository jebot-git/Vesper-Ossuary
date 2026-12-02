#!/usr/bin/env bash
# Rebuild and verify all 30 PSX/Saturn enemy 3D models (6 rosters x 5 enemies: T-pose GLB + 60f animated MD3).
# Usage:
#   ./prototypes/enemy_rosters/build_all_3d.sh            # build + verify all 30 models
#   ./prototypes/enemy_rosters/build_all_3d.sh --verify   # verify existing 30 models only
#   ./prototypes/enemy_rosters/build_all_3d.sh --blender  # also re-render all 6 Blender 5.2.1 contact sheets

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BLENDER="${BLENDER_BIN:-/home/blux/blender-5.2.1-linux-x64/blender}"

ROSTERS=(
  "01_sanatorium_choir"
  "02_reliquary_penitents"
  "03_waxwork_anatomists"
  "04_belltower_huntsmen"
  "05_cistern_drowned"
  "06_vesper_bridegrooms"
)

RUN_BUILD=1
RUN_BLENDER=0
for arg in "$@"; do
  case "$arg" in
    --verify)  RUN_BUILD=0 ;;
    --blender) RUN_BLENDER=1 ;;
    -h|--help)
      echo "Usage: $0 [--verify] [--blender]"
      exit 0
      ;;
    *)
      echo "Unknown option: $arg" >&2
      exit 2
      ;;
  esac
done

for r in "${ROSTERS[@]}"; do
  dir="$ROOT/$r"
  if [[ "$RUN_BUILD" -eq 1 ]]; then
    echo "=== Building $r ==="
    node "$dir/build_models.mjs"
  fi

  echo "=== Verifying $r ==="
  python3 "$ROOT/shared/verify_3d.py" "$dir/models" >/dev/null
  echo "PASS: $r (5/5 GLB+MD3 pairs)"

  if [[ "$RUN_BLENDER" -eq 1 ]]; then
    echo "=== Rendering Blender 5.2.1 PSX contact sheet for $r ==="
    "$BLENDER" --background --python "$ROOT/shared/blender_psx_pass.py" -- \
      "$dir/models" "$dir/models_contact.png"
  fi
done

echo "=== All 6 rosters (30 rigged T-pose GLBs + 30 animated 60f MD3s) verified OK ==="
