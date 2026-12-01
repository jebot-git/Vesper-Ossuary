"""Pack the final pistol materials for the native Gouraud renderer."""
from functools import lru_cache
from hashlib import sha256
from io import BytesIO
from pathlib import Path
import math
import sys

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from library.final_pistols import FINAL_PISTOLS, PISTOL_DIR
from prepare_hd_equipment import read_glb

# The renderer uses the original, repeating UVs inside padded material tiles.
SIZE, PAD, COLUMNS = 256, 16, 8
FIRST_MARKER = 64


def pixels(doc, blob, texture):
    if texture is None:
        return np.ones((SIZE, SIZE, 3), dtype=np.float32)
    image = doc["images"][doc["textures"][texture["index"]]["source"]]
    view = doc["bufferViews"][image["bufferView"]]
    start = view.get("byteOffset", 0)
    with Image.open(BytesIO(blob[start:start + view["byteLength"]])) as source:
        tile = source.convert("RGB").resize((SIZE, SIZE), Image.Resampling.NEAREST)
    return np.asarray(tile, dtype=np.float32) / 255


def material_tiles(doc, blob, material):
    pbr = material["pbrMetallicRoughness"]
    albedo = pixels(doc, blob, pbr.get("baseColorTexture"))
    factor = pbr.get("baseColorFactor", [1, 1, 1, 1])[:3]
    if any(v != 1 for v in factor):
        linear = np.where(albedo <= .04045, albedo / 12.92, ((albedo + .055) / 1.055) ** 2.4) * factor
        albedo = np.where(linear <= .0031308, 12.92 * linear, 1.055 * linear ** (1 / 2.4) - .055)
    finish = pixels(doc, blob, pbr.get("metallicRoughnessTexture"))
    finish[:, :, 1] *= pbr.get("roughnessFactor", 1)
    finish[:, :, 2] *= pbr.get("metallicFactor", 1)
    return tuple(np.rint(tile.clip(0, 1) * 255).astype("u1") for tile in (albedo, finish))


@lru_cache(maxsize=1)
def catalogue():
    tiles, markers, slots = [], {}, {}
    for slug in FINAL_PISTOLS.values():
        doc, blob = read_glb(PISTOL_DIR / (slug + ".glb"))
        markers[slug] = {}
        for material in doc["materials"]:
            albedo, finish = material_tiles(doc, blob, material)
            digest = sha256(albedo.tobytes() + finish.tobytes()).digest()
            if digest not in slots:
                slots[digest] = len(tiles)
                tiles.append((albedo, finish))
            marker = FIRST_MARKER + slots[digest]
            if marker > 255:
                raise ValueError(f"{slug} exceeds available native material selectors")
            markers[slug][material["name"]] = marker
    return tiles, markers


def material_markers(slug):
    return catalogue()[1][slug]


def write_atlases():
    tiles, _ = catalogue()
    stride = SIZE + 2 * PAD
    shape = (COLUMNS * stride, math.ceil(len(tiles) / COLUMNS) * stride)
    for channel, filename in enumerate(("pistol_detail.png", "pistol_orm.png")):
        atlas = Image.new("RGB", shape)
        for index, pair in enumerate(tiles):
            padded = np.pad(pair[channel], ((PAD, PAD), (PAD, PAD), (0, 0)), mode="wrap")
            atlas.paste(Image.fromarray(padded), (index % COLUMNS * stride, index // COLUMNS * stride))
        if channel == 1:
            atlas = atlas.resize((shape[0] // 2, shape[1] // 2), Image.Resampling.BOX)
        atlas.save(ROOT / "textures" / filename)
    return len(tiles)


if __name__ == "__main__":
    print(f"Packed {write_atlases()} pistol materials")
