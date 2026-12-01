"""Pair persistent inventory IDs with the six selected Night Study sidearms."""
from functools import lru_cache
import json
from pathlib import Path

PISTOL_DIR = (Path(__file__).resolve().parents[1] / "prototypes" /
              "night_study_prototypes" / "final_lineup" / "pistols")
FINAL_PISTOLS = {
    "condemned_visage": "breathmark_pistol",
    "pilgrims_compass": "azimuth_palm",
    "baroness_glass": "grafting_knuckle",
    "sigil_fingers": "soot_cup",
    "borrowed_minute": "napbreaker",
    "vesper_bellows": "offset_palm",
}


@lru_cache(maxsize=1)
def pistol_manifest():
    rows = json.loads((PISTOL_DIR / "manifest.json").read_text())["pistols"]
    return {row["slug"]: row for row in rows}

# Distances to the muzzle faces of the six authored bodies in grip space.
_MUZZLE_DEPTH = {
    "breathmark_pistol": .256, "azimuth_palm": .326, "grafting_knuckle": .266,
    "soot_cup": .246, "napbreaker": .311, "offset_palm": .291,
}


def fitted_contacts(slug):
    info = pistol_manifest()[slug]
    # The lineup builder shares one 44 mm cylinder. glTF uses +Y up, -Z forward.
    bore = info["bore_z_m"]
    return {
        "cylinderFace": [0., .058, -.0625],
        "cylinderPivot": [0., .058, -.088],
        "cylinderOpenSide": 1,
        "returnSocket": {"center": [0., bore, -_MUZZLE_DEPTH[slug]], "direction": [0., 0., -1.]},
        "interceptDisk": {"center": [0., bore, -.116], "normal": [0., 0., -1.], "radius": .055},
        "openTravel": [info["r_outer_m"] * 1.85 + .016, 0., 0.],
    }
