#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
SHOWCASE_DIR="$SCRIPT_DIR/showcase"
METRICS_OUT="$SHOWCASE_DIR/metrics.json"

IRON_INC="${IRON_INCLUDE_DIR:-/home/blux/de-xr/Iron-Soldier-XR/include}"
if [[ ! -d "$IRON_INC" && -d "$ROOT/../Mecha-Hack-XR/include" ]]; then
  IRON_INC="$ROOT/../Mecha-Hack-XR/include"
fi

PROTOS=(
  "01_pendulum_rail"
  "02_stanza_stance"
  "03_poly_tempo"
  "04_gravity_cadence"
  "05_tactical_metronome"
  "06_blood_waltz"
)

mkdir -p "$SHOWCASE_DIR"
TMP_DIR="$(mktemp -d /tmp/vesper_rhythm_checks.XXXXXX)"
trap 'rm -rf "$TMP_DIR"' EXIT

cd "$ROOT"

echo "=== Vesper Ossuary · Rhythm Choreography Prototype Checks ==="
echo "Repo root:    $ROOT"
echo "Iron include: $IRON_INC"
echo

for i in "${!PROTOS[@]}"; do
  slug="${PROTOS[$i]}"
  num="$(printf '%02d' $((i + 1)))"
  src="$SCRIPT_DIR/$slug/check_sim.cpp"
  bin="/tmp/check_sim_${num}"
  out="$TMP_DIR/${slug}.json"

  echo "[$num/06] Compiling $slug/check_sim.cpp -> $bin"
  c++ -std=c++20 -O2 -Wall -Wextra \
    -I "$ROOT/native" \
    -I "$IRON_INC" \
    "$src" -o "$bin"

  echo "[$num/06] Running $bin"
  "$bin" > "$out"
  echo "[$num/06] PASS ($slug)"
done

python3 - "$TMP_DIR" "$METRICS_OUT" "${PROTOS[@]}" <<'PY'
import datetime as dt
import json
import pathlib
import sys

tmp_dir = pathlib.Path(sys.argv[1])
out_path = pathlib.Path(sys.argv[2])
slugs = sys.argv[3:]

entries = []
for idx, slug in enumerate(slugs, start=1):
    raw = (tmp_dir / f"{slug}.json").read_text(encoding="utf-8").strip()
    data = json.loads(raw)
    passed = True
    if "passed" in data:
        passed = bool(data["passed"])
    elif "status" in data:
        passed = str(data["status"]).lower() == "pass"
    if not passed:
        raise SystemExit(f"Prototype {slug} reported non-passing status")
    entries.append({
        "index": f"{idx:02d}",
        "slug": slug,
        "passed": passed,
        "metrics": data,
    })

payload = {
    "generated_at": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
    "all_passed": all(e["passed"] for e in entries),
    "count": len(entries),
    "prototypes": entries,
}

out_path.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
print(f"\nWrote aggregated metrics ({len(entries)}/6 passed) to {out_path}")
PY
