"""Procedural painterly texture authoring for CC0 MD3 weapon studies.

Pure NumPy implementation (works inside Blender's embedded Python without PIL,
as well as standalone Python). Generates 256x256 or 512x512 32-bit TGA skins
for six distinct Vesper Ossuary material themes:
  - infirmary_relic
  - sanctum_gilded
  - serrated_ossuary
  - clockwork_alchemist
  - ashen_siege
  - n64_phantasm

Provides:
  - Multi-zone 512x512 atlases (metal, wood/bone, stitched wrap, hammered brass/filigree)
    for untextured / box-projected meshes with baked height & curvature shading.
  - Per-zone tileable textures for named untextured materials.
  - Painterly brushwork/patina blending onto existing hand-painted source textures.
  - Theme-authored 256x256 mechanism metal skins (revolver cylinders, cranes, levers, bolts).
"""
import hashlib
import math
import struct

import numpy as np

BAYER_4X4 = (
    np.array(
        [
            [0, 8, 2, 10],
            [12, 4, 14, 6],
            [3, 11, 1, 9],
            [15, 7, 13, 5],
        ],
        dtype=np.float32,
    )
    / 16.0
    - 0.5
)

# Quadrant bounds in top-down MD3 UV space (u in [0,1], v in [0,1]) with safe bleed margin.
ATLAS_ZONES = {
    "metal": (0.015, 0.485, 0.015, 0.485),
    "dark_metal": (0.015, 0.485, 0.015, 0.485),
    "wood": (0.515, 0.985, 0.015, 0.485),
    "bone": (0.515, 0.985, 0.015, 0.485),
    "wrap": (0.015, 0.485, 0.515, 0.985),
    "brass": (0.515, 0.985, 0.515, 0.985),
}

THEMES = {
    "infirmary_relic": {
        "steel_base": (0.43, 0.44, 0.45),
        "steel_dark": (0.19, 0.19, 0.21),
        "steel_hi": (0.76, 0.75, 0.72),
        "patina_rgb": (0.24, 0.34, 0.31),  # desaturated infirmary teal / verdigris
        "patina_amt": 0.24,
        "damascus_amt": 0.18,
        "wood_base": (0.31, 0.20, 0.15),
        "wood_dark": (0.14, 0.08, 0.06),
        "wood_hi": (0.46, 0.31, 0.23),
        "wood_is_bone": False,
        "wrap_base": (0.44, 0.15, 0.14),  # oxblood cloth / stitched leather
        "wrap_dark": (0.21, 0.07, 0.07),
        "wrap_stitch": (0.76, 0.70, 0.59),
        "brass_base": (0.68, 0.55, 0.31),
        "brass_dark": (0.34, 0.26, 0.13),
        "brass_hi": (0.90, 0.80, 0.54),
        "filigree_amt": 0.25,
        "spec_power": 3.0,
        "spec_lift": 0.22,
        "dither": 0.032,
        "posterize_bits": 5,
        "blend_default": 0.36,
    },
    "sanctum_gilded": {
        "steel_base": (0.52, 0.53, 0.56),
        "steel_dark": (0.22, 0.23, 0.27),
        "steel_hi": (0.88, 0.87, 0.84),
        "patina_rgb": (0.62, 0.50, 0.24),  # gilt inlay warmth
        "patina_amt": 0.20,
        "damascus_amt": 0.32,
        "wood_base": (0.26, 0.13, 0.11),  # deep mahogany
        "wood_dark": (0.11, 0.05, 0.05),
        "wood_hi": (0.42, 0.22, 0.18),
        "wood_is_bone": False,
        "wrap_base": (0.48, 0.13, 0.16),  # crimson velvet wrap
        "wrap_dark": (0.22, 0.05, 0.07),
        "wrap_stitch": (0.88, 0.74, 0.36),  # gold thread
        "brass_base": (0.82, 0.66, 0.26),  # burnished gold
        "brass_dark": (0.45, 0.32, 0.10),
        "brass_hi": (0.98, 0.90, 0.58),
        "filigree_amt": 0.42,
        "spec_power": 4.0,
        "spec_lift": 0.30,
        "dither": 0.028,
        "posterize_bits": 5,
        "blend_default": 0.38,
    },
    "serrated_ossuary": {
        "steel_base": (0.34, 0.33, 0.33),  # dark forged iron
        "steel_dark": (0.14, 0.13, 0.13),
        "steel_hi": (0.64, 0.62, 0.59),
        "patina_rgb": (0.38, 0.19, 0.11),  # dried rust / iron oxide
        "patina_amt": 0.30,
        "damascus_amt": 0.22,
        "wood_base": (0.76, 0.71, 0.61),  # chalky bone
        "wood_dark": (0.44, 0.38, 0.30),
        "wood_hi": (0.90, 0.87, 0.79),
        "wood_is_bone": True,
        "wrap_base": (0.33, 0.24, 0.19),  # sinew-bound hide
        "wrap_dark": (0.15, 0.10, 0.08),
        "wrap_stitch": (0.80, 0.74, 0.62),
        "brass_base": (0.58, 0.43, 0.28),  # oxidized bronze
        "brass_dark": (0.26, 0.18, 0.12),
        "brass_hi": (0.78, 0.64, 0.44),
        "filigree_amt": 0.22,
        "spec_power": 2.6,
        "spec_lift": 0.18,
        "dither": 0.036,
        "posterize_bits": 5,
        "blend_default": 0.40,
    },
    "clockwork_alchemist": {
        "steel_base": (0.35, 0.41, 0.49),  # blued gunmetal steel
        "steel_dark": (0.14, 0.18, 0.25),
        "steel_hi": (0.68, 0.76, 0.85),
        "patina_rgb": (0.22, 0.52, 0.45),  # copper verdigris
        "patina_amt": 0.28,
        "damascus_amt": 0.16,
        "wood_base": (0.36, 0.21, 0.14),  # oiled rosewood
        "wood_dark": (0.17, 0.09, 0.06),
        "wood_hi": (0.54, 0.34, 0.23),
        "wood_is_bone": False,
        "wrap_base": (0.26, 0.19, 0.15),  # oiled dark leather
        "wrap_dark": (0.11, 0.08, 0.06),
        "wrap_stitch": (0.82, 0.58, 0.34),  # copper rivets/thread
        "brass_base": (0.79, 0.52, 0.29),  # hammered copper-brass
        "brass_dark": (0.38, 0.22, 0.11),
        "brass_hi": (0.96, 0.76, 0.48),
        "filigree_amt": 0.38,
        "spec_power": 3.8,
        "spec_lift": 0.28,
        "dither": 0.030,
        "posterize_bits": 5,
        "blend_default": 0.38,
    },
    "ashen_siege": {
        "steel_base": (0.31, 0.31, 0.32),  # blackened siege iron
        "steel_dark": (0.11, 0.11, 0.12),
        "steel_hi": (0.58, 0.57, 0.55),
        "patina_rgb": (0.42, 0.21, 0.10),  # forge rust & soot
        "patina_amt": 0.34,
        "damascus_amt": 0.14,
        "wood_base": (0.27, 0.23, 0.19),  # charred ash-oak
        "wood_dark": (0.10, 0.09, 0.08),
        "wood_hi": (0.41, 0.35, 0.29),
        "wood_is_bone": False,
        "wrap_base": (0.29, 0.25, 0.20),  # tarred hemp cord
        "wrap_dark": (0.12, 0.10, 0.08),
        "wrap_stitch": (0.54, 0.47, 0.37),
        "brass_base": (0.55, 0.47, 0.34),  # scorched pewter-bronze
        "brass_dark": (0.24, 0.20, 0.14),
        "brass_hi": (0.76, 0.68, 0.52),
        "filigree_amt": 0.18,
        "spec_power": 2.4,
        "spec_lift": 0.16,
        "dither": 0.038,
        "posterize_bits": 5,
        "blend_default": 0.42,
    },
    "n64_phantasm": {
        "steel_base": (0.44, 0.48, 0.62),  # cool astral N64 steel
        "steel_dark": (0.17, 0.19, 0.30),
        "steel_hi": (0.84, 0.89, 0.98),
        "patina_rgb": (0.34, 0.56, 0.64),  # spectral cyan glint
        "patina_amt": 0.26,
        "damascus_amt": 0.24,
        "wood_base": (0.26, 0.21, 0.34),  # duskwood
        "wood_dark": (0.11, 0.08, 0.16),
        "wood_hi": (0.42, 0.35, 0.52),
        "wood_is_bone": False,
        "wrap_base": (0.39, 0.17, 0.33),  # plum/violet grip wrap
        "wrap_dark": (0.18, 0.07, 0.16),
        "wrap_stitch": (0.88, 0.80, 0.54),
        "brass_base": (0.80, 0.69, 0.38),  # pale electrum
        "brass_dark": (0.40, 0.33, 0.17),
        "brass_hi": (0.98, 0.93, 0.68),
        "filigree_amt": 0.30,
        "spec_power": 4.2,
        "spec_lift": 0.32,
        "dither": 0.048,
        "posterize_bits": 5,
        "blend_default": 0.36,
    },
}

THEME_ALIASES = {
    "set_01_infirmary_relic": "infirmary_relic",
    "set_02_sanctum_gilded": "sanctum_gilded",
    "set_03_serrated_ossuary": "serrated_ossuary",
    "set_04_clockwork_alchemist": "clockwork_alchemist",
    "set_05_ashen_siege": "ashen_siege",
    "set_06_n64_phantasm": "n64_phantasm",
}


def resolve_theme_name(name):
    if not name:
        return "infirmary_relic"
    key = str(name).strip().lower()
    if key in THEMES:
        return key
    if key in THEME_ALIASES:
        return THEME_ALIASES[key]
    for tname in THEMES:
        if tname in key:
            return tname
    return "infirmary_relic"


def _seed_int(text):
    return int(hashlib.sha256(str(text).encode("utf-8")).hexdigest()[:8], 16)


def _tileable_value_noise(h, w, fy, fx, seed):
    """Fast tileable smoothstep value noise in [0, 1] of shape (h, w)."""
    fy = max(1, int(fy))
    fx = max(1, int(fx))
    rng = np.random.default_rng(seed)
    grid = rng.random((fy, fx), dtype=np.float32)

    gy = np.linspace(0.0, float(fy), h, endpoint=False, dtype=np.float32)
    gx = np.linspace(0.0, float(fx), w, endpoint=False, dtype=np.float32)
    y0 = np.floor(gy).astype(np.int32) % fy
    x0 = np.floor(gx).astype(np.int32) % fx
    y1 = (y0 + 1) % fy
    x1 = (x0 + 1) % fx
    ty = gy - np.floor(gy)
    tx = gx - np.floor(gx)
    sy = ty * ty * (3.0 - 2.0 * ty)
    sx = tx * tx * (3.0 - 2.0 * tx)

    v00 = grid[y0[:, None], x0[None, :]]
    v10 = grid[y0[:, None], x1[None, :]]
    v01 = grid[y1[:, None], x0[None, :]]
    v11 = grid[y1[:, None], x1[None, :]]
    top = v00 * (1.0 - sx[None, :]) + v10 * sx[None, :]
    bot = v01 * (1.0 - sx[None, :]) + v11 * sx[None, :]
    return top * (1.0 - sy[:, None]) + bot * sy[:, None]


def _fbm(h, w, base_fy, base_fx, octaves=4, seed=1):
    total = np.zeros((h, w), dtype=np.float32)
    amp = 0.5
    norm = 0.0
    for i in range(octaves):
        total += amp * _tileable_value_noise(h, w, base_fy * (1 << i), base_fx * (1 << i), seed + i * 97)
        norm += amp
        amp *= 0.5
    return total / max(norm, 1e-6)


def _lerp_rgb(c0, c1, t):
    t = np.clip(t, 0.0, 1.0)
    if t.ndim == 2:
        t = t[..., None]
    a = np.asarray(c0, dtype=np.float32)
    b = np.asarray(c1, dtype=np.float32)
    if a.ndim == 1:
        a = a[None, None, :]
    if b.ndim == 1:
        b = b[None, None, :]
    return a * (1.0 - t) + b * t


def _curvature_shade(h, w, spec_power=3.0, spec_lift=0.22):
    """Baked top-to-bottom height & curvature shading + crisp N64/PSX specular ridge."""
    v = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
    # Top (v near 0.22) catches warm light; underside (v near 0.90) drops into AO shadow.
    ao = 0.72 + 0.34 * np.cos((v - 0.22) * math.pi * 0.92)
    ao = np.clip(ao, 0.52, 1.08)
    spec = np.exp(-(((v - 0.22) / 0.13) ** 2)) ** (spec_power * 0.35)
    return ao, spec * spec_lift


def _steel_patch(h, w, theme, seed):
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / float(w)
    v = yy / float(h)

    # Anisotropic brushed steel grain along weapon forward axis (u)
    brush = _fbm(h, w, base_fy=max(8, h // 8), base_fx=max(2, w // 32), octaves=3, seed=seed + 11)
    fine = _tileable_value_noise(h, w, max(16, h // 3), max(4, w // 16), seed + 23)
    forge = _fbm(h, w, base_fy=6, base_fx=6, octaves=4, seed=seed + 37)

    # Damascus / fuller wave bands
    warp = (forge - 0.5) * 0.35
    damascus = 0.5 + 0.5 * np.sin((v * 14.0 + u * 2.0 + warp * 8.0) * math.pi)
    fuller_band = np.exp(-(((v - 0.50) / 0.085) ** 2))

    # Base tonal mix
    tone = 0.42 * brush + 0.24 * fine + 0.34 * forge
    tone = tone + theme["damascus_amt"] * (damascus - 0.5) * 0.65 - 0.20 * fuller_band
    rgb = _lerp_rgb(theme["steel_dark"], theme["steel_base"], np.clip(tone * 1.15, 0.0, 1.0))

    # Edge/ridge metallic highlight + fuller bevel glint
    bevel = np.exp(-(((v - 0.41) / 0.03) ** 2)) + 0.75 * np.exp(-(((v - 0.59) / 0.03) ** 2))
    hi_mask = np.clip((tone - 0.55) * 1.8 + 0.55 * bevel, 0.0, 1.0)
    rgb = _lerp_rgb(rgb, theme["steel_hi"], hi_mask * 0.48)

    # Verdigris / rust / soot patina in low crevices and edges
    pat_n = _fbm(h, w, base_fy=5, base_fx=5, octaves=4, seed=seed + 53)
    edge_bias = np.clip(np.abs(v - 0.5) * 1.6, 0.0, 1.0)
    pat_mask = np.clip((pat_n - 0.54 + 0.20 * edge_bias) * 2.4, 0.0, 1.0) * theme["patina_amt"]
    rgb = _lerp_rgb(rgb, theme["patina_rgb"], pat_mask)

    # Baked height & curvature shading + retro specular band
    ao, spec = _curvature_shade(h, w, theme["spec_power"], theme["spec_lift"])
    rgb = rgb * ao[..., None] + spec[..., None] * np.asarray(theme["steel_hi"], dtype=np.float32)[None, None, :]
    return np.clip(rgb, 0.0, 1.0)


def _wood_or_bone_patch(h, w, theme, seed):
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / float(w)
    v = yy / float(h)

    if theme.get("wood_is_bone"):
        # Chalky bone with longitudinal striations and porous ochre crevices
        striation = _fbm(h, w, base_fy=max(12, h // 6), base_fx=3, octaves=3, seed=seed + 71)
        pores = _fbm(h, w, base_fy=16, base_fx=16, octaves=3, seed=seed + 83)
        stain = _fbm(h, w, base_fy=4, base_fx=4, octaves=3, seed=seed + 97)
        tone = 0.55 * striation + 0.25 * pores + 0.20 * stain
        rgb = _lerp_rgb(theme["wood_dark"], theme["wood_base"], np.clip(tone * 1.2, 0.0, 1.0))
        hi = np.clip((striation - 0.55) * 2.0, 0.0, 1.0) * 0.45
        rgb = _lerp_rgb(rgb, theme["wood_hi"], hi)
    else:
        # Realistic wood-grain fibers & warped growth rings stretched along u
        warp = _fbm(h, w, base_fy=4, base_fx=2, octaves=4, seed=seed + 71)
        rings = np.sin((v * 18.0 + warp * 5.2 + np.sin(u * math.pi * 2.0) * 0.45) * math.pi)
        rings = 0.5 + 0.5 * rings
        fibers = _fbm(h, w, base_fy=max(16, h // 5), base_fx=3, octaves=3, seed=seed + 83)
        tone = 0.62 * rings + 0.38 * fibers
        rgb = _lerp_rgb(theme["wood_dark"], theme["wood_base"], np.clip(tone * 1.15, 0.0, 1.0))
        rgb = _lerp_rgb(rgb, theme["wood_hi"], np.clip((tone - 0.65) * 2.2, 0.0, 1.0) * 0.5)

    ao, spec = _curvature_shade(h, w, spec_power=2.2, spec_lift=0.10)
    rgb = rgb * ao[..., None] + spec[..., None] * np.asarray(theme["wood_hi"], dtype=np.float32)[None, None, :]
    return np.clip(rgb, 0.0, 1.0)


def _wrap_patch(h, w, theme, seed):
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / float(w)
    v = yy / float(h)

    # Diagonal overlapping leather/linen strips
    diag = (u * 7.0 + v * 3.0) % 1.0
    seam = np.exp(-((diag / 0.075) ** 2)) + np.exp(-(((1.0 - diag) / 0.075) ** 2))
    pillow = np.sin(diag * math.pi) ** 0.55

    grain = _fbm(h, w, base_fy=12, base_fx=12, octaves=3, seed=seed + 113)
    tone = 0.55 * pillow + 0.45 * grain - 0.38 * seam
    rgb = _lerp_rgb(theme["wrap_dark"], theme["wrap_base"], np.clip(tone * 1.2, 0.0, 1.0))

    # Crisp cross-stitching / lacing dots along the strip edges
    stitch_band = np.exp(-(((diag - 0.14) / 0.028) ** 2)) + np.exp(-(((diag - 0.86) / 0.028) ** 2))
    dash = (np.sin((u * 3.0 - v * 7.0) * math.pi * 10.0) > 0.35).astype(np.float32)
    stitch_mask = np.clip(stitch_band * dash, 0.0, 1.0)
    rgb = _lerp_rgb(rgb, theme["wrap_stitch"], stitch_mask * 0.82)

    ao, spec = _curvature_shade(h, w, spec_power=2.0, spec_lift=0.08)
    rgb = rgb * ao[..., None] + spec[..., None] * np.asarray(theme["wrap_base"], dtype=np.float32)[None, None, :]
    return np.clip(rgb, 0.0, 1.0)


def _brass_patch(h, w, theme, seed):
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / float(w)
    v = yy / float(h)

    # Hammered metal dimples
    dimple = _fbm(h, w, base_fy=14, base_fx=14, octaves=3, seed=seed + 131)
    dimple_hi = np.clip((dimple - 0.45) * 2.2, 0.0, 1.0)

    # Ornamental filigree border bands & diamond knurling
    diamond = 0.5 + 0.5 * np.sin((u * 16.0 + v * 16.0) * math.pi) * np.sin((u * 16.0 - v * 16.0) * math.pi)
    border = (
        np.exp(-(((v - 0.16) / 0.045) ** 2))
        + np.exp(-(((v - 0.84) / 0.045) ** 2))
    )
    filigree = border * diamond * theme["filigree_amt"]

    tone = 0.65 * dimple + 0.35 * (0.5 + 0.5 * np.cos(u * math.pi * 4.0)) + filigree
    rgb = _lerp_rgb(theme["brass_dark"], theme["brass_base"], np.clip(tone * 1.15, 0.0, 1.0))
    rgb = _lerp_rgb(rgb, theme["brass_hi"], np.clip(dimple_hi * 0.55 + filigree * 0.7, 0.0, 1.0))

    # Subtle verdigris / tarnish patina in recesses
    pat_n = _fbm(h, w, base_fy=6, base_fx=6, octaves=3, seed=seed + 149)
    pat_mask = np.clip((pat_n - 0.62) * 2.6, 0.0, 1.0) * (theme["patina_amt"] * 0.85)
    rgb = _lerp_rgb(rgb, theme["patina_rgb"], pat_mask)

    ao, spec = _curvature_shade(h, w, theme["spec_power"], theme["spec_lift"] * 1.15)
    rgb = rgb * ao[..., None] + spec[..., None] * np.asarray(theme["brass_hi"], dtype=np.float32)[None, None, :]
    return np.clip(rgb, 0.0, 1.0)


def _apply_retro_finish(rgb, theme, grade=None):
    """Apply subtle set grade, Bayer 4x4 dither, and bit-depth quantization."""
    out = rgb.copy()
    dither_amt = float(theme.get("dither", 0.03))
    bits = int(theme.get("posterize_bits", 5))
    if grade:
        if grade.get("dither") is not None and float(grade["dither"]) > 0.0:
            dither_amt = float(grade["dither"])
        if grade.get("posterize_bits") is not None:
            bits = int(grade["posterize_bits"])
        tint = grade.get("tint_rgb")
        if tint is not None:
            # Blend grade tint gently (35%) so authored theme colors remain distinct
            t = np.asarray(tint, dtype=np.float32)[None, None, :]
            out = out * (0.65 + 0.35 * t)

    if dither_amt > 0.0:
        h, w = out.shape[:2]
        bayer = BAYER_4X4[np.arange(h)[:, None] % 4, np.arange(w)[None, :] % 4]
        out = out + (bayer * dither_amt)[..., None]

    bits = max(2, min(8, bits))
    levels = float((1 << bits) - 1)
    out = np.round(np.clip(out, 0.0, 1.0) * levels) / levels
    return out


def pack_tga_topdown(rgb_topdown):
    """Encode (H, W, 3) or (H, W, 4) float32 top-down image into 32-bit bottom-left TGA bytes."""
    h, w = rgb_topdown.shape[:2]
    if rgb_topdown.shape[2] == 3:
        rgba = np.ones((h, w, 4), dtype=np.float32)
        rgba[:, :, :3] = np.clip(rgb_topdown, 0.0, 1.0)
    else:
        rgba = np.clip(rgb_topdown, 0.0, 1.0)
    rgba_bottomup = rgba[::-1].copy()
    pixels = np.rint(rgba_bottomup * 255.0).astype("u1")
    return struct.pack("<BBB5xHHHHBB", 0, 0, 2, 0, 0, w, h, 32, 8) + pixels[:, :, [2, 1, 0, 3]].tobytes()


def build_authored_atlas(theme_name, size=512, grade=None, seed_key="default"):
    """Author a 2x2 multi-zone painterly TGA atlas (metal, wood/bone, wrap, brass).

    Quadrants in top-down MD3 UV space (u in [0,1], v in [0,1]):
      TL (u<0.5, v<0.5): metal (brushed/forged steel + Damascus/fuller + patina)
      TR (u>=0.5, v<0.5): wood (wood grain fibers) or bone (striated bone for serrated_ossuary)
      BL (u<0.5, v>=0.5): wrap (stitched leather/linen grip wrap)
      BR (u>=0.5, v>=0.5): brass (hammered brass/gold/copper filigree + verdigris)
    """
    tname = resolve_theme_name(theme_name)
    theme = THEMES[tname]
    size = max(128, int(size))
    half = size // 2
    seed = _seed_int(f"{tname}:{seed_key}:{size}")

    metal = _steel_patch(half, half, theme, seed + 1)
    wood = _wood_or_bone_patch(half, half, theme, seed + 2)
    wrap = _wrap_patch(half, half, theme, seed + 3)
    brass = _brass_patch(half, half, theme, seed + 4)

    atlas = np.zeros((half * 2, half * 2, 3), dtype=np.float32)
    atlas[:half, :half] = metal
    atlas[:half, half:] = wood
    atlas[half:, :half] = wrap
    atlas[half:, half:] = brass

    atlas = _apply_retro_finish(atlas, theme, grade=grade)
    return pack_tga_topdown(atlas)


def build_zone_texture(theme_name, zone="metal", size=256, grade=None, seed_key="default"):
    """Author a single tileable material zone texture (256x256 or 512x512 TGA)."""
    tname = resolve_theme_name(theme_name)
    theme = THEMES[tname]
    size = max(64, int(size))
    seed = _seed_int(f"{tname}:{zone}:{seed_key}:{size}")

    z = str(zone).lower()
    if z in ("wood", "stock", "shaft", "bone"):
        rgb = _wood_or_bone_patch(size, size, theme, seed)
    elif z in ("wrap", "grip", "leather", "cloth"):
        rgb = _wrap_patch(size, size, theme, seed)
    elif z in ("brass", "gold", "copper", "trim", "accent"):
        rgb = _brass_patch(size, size, theme, seed)
    elif z == "dark_metal":
        rgb = _steel_patch(size, size, theme, seed) * 0.72
    else:
        rgb = _steel_patch(size, size, theme, seed)

    rgb = _apply_retro_finish(rgb, theme, grade=grade)
    return pack_tga_topdown(rgb)


def build_mechanism_skin(theme_name, grade=None, size=256):
    """Author a themed 256x256 metallic TGA skin for revolver cylinders, cranes, levers, bolts.

    Preserves the exact MD3 UV v-bands:
      v in [0.00, 0.70]: brushed theme steel
      v in [0.70, 0.86]: hammered theme brass/gold/copper accent
      v in [0.86, 1.00]: deep soot-darkened chamber bore recess
    """
    tname = resolve_theme_name(theme_name)
    theme = THEMES[tname]
    h = max(128, int(size))
    w = h
    seed = _seed_int(f"mech:{tname}:{size}")

    steel = _steel_patch(h, w, theme, seed + 17)
    brass = _brass_patch(h, w, theme, seed + 29)
    bore = np.full((h, w, 3), (0.045, 0.042, 0.048), dtype=np.float32)

    v = (np.arange(h, dtype=np.float32) / float(h))[:, None, None]
    rgb = np.where(v < 0.70, steel, np.where(v < 0.86, brass, bore))
    rgb = _apply_retro_finish(rgb, theme, grade=grade)
    return pack_tga_topdown(rgb)


def build_rifle_receiver_skin(theme_name, grade=None, size=256):
    """Author a dedicated high-contrast 256x256 TGA skin for rifle loading slots & engraved glyph channels.

    Exact MD3 top-down UV v-bands:
      v in [0.00, 0.34]: dark forged gunmetal receiver cheek plate with brushed grain & bevel rim
      v in [0.34, 0.56]: bright hammered brass loading-gate bezel & channel trim (high contrast!)
      v in [0.56, 0.74]: deep soot-black recessed cartridge throat interior with subtle inner feed ramp glint
      v in [0.74, 0.88]: brushed polished spring-steel loading gate spoon with dark-etched feed chevrons (>>>)
      v in [0.88, 1.00]: dark etched rune-channel recess floor with fine brass micro-border trim
    """
    tname = resolve_theme_name(theme_name)
    theme = THEMES[tname]
    h = max(128, int(size))
    w = h
    seed = _seed_int(f"rifle_recv_v1:{tname}:{size}")

    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u = xx / float(w)
    v = yy / float(h)

    # Band 1 [0.00, 0.34]: forged gunmetal receiver cheek plate
    steel = _steel_patch(h, w, theme, seed + 101) * 0.80
    # Crisp light bevel near top/bottom of band 1 for machined plate look
    v1 = np.clip(v / 0.34, 0.0, 1.0)
    plate_bevel = np.exp(-(((v1 - 0.12) / 0.06) ** 2)) * 0.22 - np.exp(-(((v1 - 0.90) / 0.07) ** 2)) * 0.18
    band1 = np.clip(steel + plate_bevel[..., None], 0.0, 1.0)

    # Band 2 [0.34, 0.56]: high-contrast bright hammered brass bezel
    brass = _brass_patch(h, w, theme, seed + 211)
    v2 = np.clip((v - 0.34) / 0.22, 0.0, 1.0)
    brass_sheen = np.exp(-(((v2 - 0.30) / 0.18) ** 2)) * 0.24
    band2 = np.clip(brass * 1.14 + brass_sheen[..., None] * np.asarray(theme["brass_hi"], dtype=np.float32)[None, None, :], 0.0, 1.0)

    # Band 3 [0.56, 0.74]: deep soot-black recessed cartridge throat interior
    v3 = np.clip((v - 0.56) / 0.18, 0.0, 1.0)
    throat_noise = _fbm(h, w, base_fy=8, base_fx=8, octaves=3, seed=seed + 307)
    # Very dark cavity with subtle warm brass feed-ramp reflection along forward/bottom inner edge
    ramp_glint = np.clip((u - 0.72) / 0.28, 0.0, 1.0) * np.exp(-(((v3 - 0.75) / 0.22) ** 2)) * 0.16
    band3 = np.full((h, w, 3), (0.024, 0.022, 0.028), dtype=np.float32) + (throat_noise * 0.018)[..., None]
    band3 += ramp_glint[..., None] * np.asarray(theme["brass_base"], dtype=np.float32)[None, None, :]
    band3 = np.clip(band3, 0.0, 1.0)

    # Band 4 [0.74, 0.88]: brushed spring-steel loading gate spoon with dark-etched feed chevrons (>>>)
    v4 = np.clip((v - 0.74) / 0.14, 0.0, 1.0)
    spoon = _steel_patch(h, w, theme, seed + 409) * 1.12 + 0.06
    # Subtle metallic highlight down center of spoon
    spoon_hi = np.exp(-(((v4 - 0.45) / 0.22) ** 2)) * 0.18
    band4 = np.clip(spoon + spoon_hi[..., None], 0.0, 1.0)
    # Etched forward feed chevrons pointing toward +u (muzzle / cartridge insertion direction)
    # Two crisp chevron grooves at u ~ 0.32 and u ~ 0.56
    dv4 = np.abs(v4 - 0.50)
    chev_mask = np.zeros((h, w), dtype=np.float32)
    for uc in (0.34, 0.58):
        u_line = uc - dv4 * 0.42
        dist = np.abs(u - u_line)
        stroke = np.exp(-((dist / 0.026) ** 2)) * (dv4 < 0.34).astype(np.float32)
        chev_mask = np.maximum(chev_mask, stroke)
    # Darken chevron grooves & add bright brass inlay micro-edge
    band4 = _lerp_rgb(band4, (0.06, 0.05, 0.06), np.clip(chev_mask * 0.85, 0.0, 1.0))
    # Subtle brass rim highlight along top/bottom edges of gate leaf
    edge4 = np.exp(-(((v4 - 0.08) / 0.06) ** 2)) + np.exp(-(((v4 - 0.92) / 0.06) ** 2))
    band4 = _lerp_rgb(band4, theme["brass_hi"], np.clip(edge4 * 0.45, 0.0, 1.0))

    # Band 5 [0.88, 1.00]: deep dark etched rune-channel floor with fine brass inset trim
    v5 = np.clip((v - 0.88) / 0.12, 0.0, 1.0)
    etch_noise = _fbm(h, w, base_fy=10, base_fx=10, octaves=3, seed=seed + 503)
    band5 = np.full((h, w, 3), (0.042, 0.045, 0.056), dtype=np.float32) + (etch_noise * 0.025)[..., None]
    # Thin tarnished-brass etched groove along top/bottom rim of glyph channel
    trim5 = np.exp(-(((v5 - 0.10) / 0.055) ** 2)) + np.exp(-(((v5 - 0.90) / 0.055) ** 2))
    band5 = _lerp_rgb(band5, theme["brass_base"], np.clip(trim5 * 0.55, 0.0, 1.0))

    v_col = v[..., None]
    rgb = np.where(
        v_col < 0.34,
        band1,
        np.where(
            v_col < 0.56,
            band2,
            np.where(v_col < 0.74, band3, np.where(v_col < 0.88, band4, band5)),
        ),
    )
    rgb = _apply_retro_finish(rgb, theme, grade=grade)
    return pack_tga_topdown(rgb)


def blend_authored_detail(rgba_bottomup, theme_name, zone="metal", strength=None, seed_key="blend"):
    """Blend authored theme brushwork/material grain onto a painted sRGB float32 RGBA image (bottom-up).

    Returns modified float32 RGBA (bottom-up) in [0, 1] ready for grading/TGA encoding.
    """
    tname = resolve_theme_name(theme_name)
    theme = THEMES[tname]
    alpha_blend = float(theme["blend_default"] if strength is None else strength)
    if alpha_blend <= 1e-4:
        return rgba_bottomup

    out = rgba_bottomup.copy()
    h, w = out.shape[:2]
    seed = _seed_int(f"blend:{tname}:{zone}:{seed_key}:{h}x{w}")

    z = str(zone).lower()
    if z in ("wood", "bone", "shaft", "stock"):
        patch = _wood_or_bone_patch(h, w, theme, seed)
    elif z in ("wrap", "grip"):
        patch = _wrap_patch(h, w, theme, seed)
    elif z in ("brass", "gold", "copper"):
        patch = _brass_patch(h, w, theme, seed)
    else:
        patch = _steel_patch(h, w, theme, seed)

    # Flip patch to bottom-up to match Blender/TGA image buffer
    patch_bu = patch[::-1]
    src = np.clip(out[:, :, :3], 0.0, 1.0)

    # Soft-light / overlay-inspired detail modulation + subtle theme tint pull
    # Preserves source painting's luminance structure while imparting brushwork & patina.
    patch_luma = patch_bu @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
    detail_mod = 0.65 + 0.75 * patch_luma[..., None]
    modulated = np.clip(src * detail_mod, 0.0, 1.0)
    blended = (1.0 - alpha_blend) * src + alpha_blend * (0.58 * modulated + 0.42 * patch_bu)
    out[:, :, :3] = np.clip(blended, 0.0, 1.0)
    return out


def classify_material_zone(mat_name, centroid_xyz, x_min, x_max, z_min, z_max, weapon_class):
    """Classify a triangle or material into an authored zone: metal, wood, wrap, or brass."""
    ml = (mat_name or "").lower()
    if any(k in ml for k in ("wood", "stock", "shaft", "handle", "oak", "walnut")):
        return "wood"
    if any(k in ml for k in ("wrap", "leather", "cloth", "grip", "cord", "linen")):
        return "wrap"
    if any(k in ml for k in ("brass", "gold", "copper", "orange", "yellow", "trim", "bronze")):
        return "brass"
    if any(k in ml for k in ("bone", "ivory", "skull")):
        return "bone"
    if any(k in ml for k in ("barrel", "blade", "steel", "iron", "metal", "darkmetal", "black")):
        return "metal"

    # Position-aware fallback in canonical MD3 space (+X forward, +Z up, grip at x=0)
    span_x = max(x_max - x_min, 1e-6)
    span_z = max(z_max - z_min, 1e-6)
    tx = (float(centroid_xyz[0]) - x_min) / span_x
    tz = (float(centroid_xyz[2]) - z_min) / span_z

    if weapon_class == "pistol":
        if tx < 0.30 or tz < 0.34:
            return "wood" if tz < 0.28 else "wrap"
        if 0.30 <= tx <= 0.46 and tz > 0.45:
            return "brass"
        return "metal"
    if weapon_class == "rifle":
        if tx < 0.36:
            return "wood"
        if 0.36 <= tx < 0.48 and tz < 0.45:
            return "brass"
        return "metal"
    if weapon_class == "polearm":
        if tx < 0.66:
            return "wrap" if abs(float(centroid_xyz[0])) < 0.14 else "wood"
        return "metal"
    # sword
    if tx < 0.19:
        return "wrap"
    if tx < 0.27:
        return "brass"
    return "metal"
