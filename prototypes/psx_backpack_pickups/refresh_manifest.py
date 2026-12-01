#!/usr/bin/env python3
"""Refresh active manifest entries from rebuilt per-item metadata."""
import json
from pathlib import Path

root = Path(__file__).resolve().parent
path = root / "manifest.json"
doc = json.loads(path.read_text())
rows = []
for previous in doc["entries"]:
    meta = root / "meta" / (previous["id"] + ".json")
    row = json.loads(meta.read_text())
    if "category" in previous:
        row.setdefault("category", previous["category"])
    row.setdefault("name", row.get("title", row["id"]))
    rows.append(row)
doc["entries"] = rows
skins = {s for row in rows for s in row.get("skins", [row["skin"]] if "skin" in row else [])}
counts = doc["counts"]
counts["total"] = len(rows)
for name in ("backpack", "pickup", "casket", "round", "armour", "chests", "mimics", "doppelgangers"):
    if name in counts:
        category = {"chests": "chest", "mimics": "mimic", "doppelgangers": "doppelganger"}.get(name, name)
        counts[name] = sum(row.get("category") == category for row in rows)
counts["unique_skins"] = len(skins)
if "unique_md3_sha256" in counts:
    counts["unique_md3_sha256"] = len({row["md3_sha256"] for row in rows})
path.write_text(json.dumps(doc, indent=2) + "\n")
