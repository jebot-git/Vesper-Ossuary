#!/usr/bin/env bash
# Vesper Ossuary · Nocte Tacita rhythm combat prototypes
# Compiles and runs all four check_sim.cpp harnesses with
#   c++ -std=c++20 -O2 -Wall -Wextra
# against native/ + Iron/Mecha headers, fails on any compiler warning or
# non-passing simulation, verifies the three real Nocte Tacita beatmaps are
# present, and aggregates the JSON metrics into showcase/metrics.json.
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
  "01_corridor_whip"
  "02_hellsinger_fury"
  "03_sairento_wallrun"
  "04_chain_duet"
)

TRACKS=(
  "ee9c358d-c5e9-44ad-9661-6c518ee03b57"  # Nocte Tacita Intro     136.0 BPM
  "694b8e5c-3515-49f2-a540-ea9ee5344647"  # Nocte Tacita Advancing 137.7 BPM
  "a92ed4c9-2d86-4679-a5c9-7db4556a3a1e"  # Nocte Tacita Combat    136.5 BPM
)

N="${#PROTOS[@]}"
mkdir -p "$SHOWCASE_DIR"
TMP_DIR="$(mktemp -d /tmp/vesper_nocte_checks.XXXXXX)"
trap 'rm -rf "$TMP_DIR"' EXIT

cd "$ROOT"

echo "=== Vesper Ossuary · Nocte Tacita Rhythm Combat Prototype Checks ==="
echo "Repo root:    $ROOT"
echo "Iron include: $IRON_INC"
echo

for h in "${TRACKS[@]}"; do
  for f in "audio/rhythm/beatmaps/$h.json" "audio/rhythm/$h.wav"; do
    if [[ ! -f "$f" ]]; then
      echo "MISSING Nocte Tacita input: $f" >&2
      exit 1
    fi
  done
done
echo "Nocte Tacita beatmaps + WAVs present (3/3)"
echo

for i in "${!PROTOS[@]}"; do
  slug="${PROTOS[$i]}"
  num="$(printf '%02d' $((i + 1)))"
  src="$SCRIPT_DIR/$slug/check_sim.cpp"
  bin="$TMP_DIR/check_sim_${num}"
  out="$TMP_DIR/${slug}.json"
  log="$TMP_DIR/${slug}.compile.log"

  echo "[$num/0$N] Compiling $slug/check_sim.cpp"
  if ! c++ -std=c++20 -O2 -Wall -Wextra \
      -I "$ROOT/native" \
      -I "$IRON_INC" \
      "$src" -o "$bin" 2> "$log"; then
    cat "$log" >&2
    echo "[$num/0$N] FAIL ($slug): compile error" >&2
    exit 1
  fi
  if [[ -s "$log" ]]; then
    cat "$log" >&2
    echo "[$num/0$N] FAIL ($slug): compiler emitted warnings" >&2
    exit 1
  fi

  echo "[$num/0$N] Running $slug (0 warnings)"
  if ! "$bin" > "$out"; then
    cat "$out" >&2 || true
    echo "[$num/0$N] FAIL ($slug): simulation returned non-zero" >&2
    exit 1
  fi
  echo "[$num/0$N] PASS ($slug)"
done

python3 - "$TMP_DIR" "$METRICS_OUT" "${PROTOS[@]}" <<'PY'
import datetime as dt
import json
import pathlib
import sys

tmp_dir = pathlib.Path(sys.argv[1])
out_path = pathlib.Path(sys.argv[2])
slugs = sys.argv[3:]

def last_json_line(text):
    for line in reversed(text.strip().splitlines()):
        line = line.strip()
        if line.startswith("{"):
            return json.loads(line)
    raise ValueError("no JSON object line in output")

entries = []
for idx, slug in enumerate(slugs, start=1):
    data = last_json_line((tmp_dir / f"{slug}.json").read_text(encoding="utf-8"))
    passed = True
    if "passed" in data:
        passed = bool(data["passed"])
    elif "pass" in data:
        passed = bool(data["pass"])
    elif "status" in data:
        passed = str(data["status"]).lower() == "pass"
    if not passed:
        raise SystemExit(f"Prototype {slug} reported non-passing status")
    entries.append({
        "index": f"{idx:02d}",
        "slug": slug,
        "passed": passed,
        "warnings": 0,
        "metrics": data,
    })

payload = {
    "generated_at": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
    "compiler": "c++ -std=c++20 -O2 -Wall -Wextra",
    "tracks": [
        {"phase": "Intro", "bpm": 136.0, "id": "ee9c358d-c5e9-44ad-9661-6c518ee03b57"},
        {"phase": "Advancing", "bpm": 137.7, "id": "694b8e5c-3515-49f2-a540-ea9ee5344647"},
        {"phase": "Combat", "bpm": 136.5, "id": "a92ed4c9-2d86-4679-a5c9-7db4556a3a1e"},
    ],
    "all_passed": all(e["passed"] for e in entries),
    "count": len(entries),
    "prototypes": entries,
}

out_path.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
print(f"\nWrote aggregated metrics ({len(entries)}/{len(slugs)} passed, 0 warnings) to {out_path}")
PY
