#!/usr/bin/env python3
"""Render a crisp Saturn/PSX software-rasterized audit sheet (`renders/holsters_audit.png`).

Reads the ACTUAL exported MD3 binaries + uncompressed 32-bit TGA skins (using the exact
vesper::md3::Model coordinate/winding decode) and renders a 4x3 inspection grid:
  Row 1: 4 Empty Holsters — Outer 3/4 View (silhouette, buckles, rivets, leather tooling)
  Row 2: 4 Empty Holsters — Front/Top-Down 3/4 View (hollow cavity, belt loops, J-hook)
  Row 3: 4 Holsters Mounted With Live Weapons/Lantern in exact controls_scene.cpp holstered poses!
         (baroness_glass in holster_pistol, sainted_sabre in holster_sword,
          dolmen_oracle + sunken_abbot in holster_longarm, pilgrim_lantern on holster_lantern)

Usage:
    python3 prototypes/psx_holsters/render_audit.py
"""
from __future__ import annotations

import math
import struct
from pathlib import Path

import numpy as np
from PIL import Image

# Compact 5x7 bitmap pixel font (zero FreeType dependency, crisp PSX labels!)
_FONT5X7: dict[str, tuple[str, ...]] = {
    "A": ("01110", "10001", "10001", "11111", "10001", "10001", "10001"),
    "B": ("11110", "10001", "10001", "11110", "10001", "10001", "11110"),
    "C": ("01110", "10001", "10000", "10000", "10000", "10001", "01110"),
    "D": ("11100", "10010", "10001", "10001", "10001", "10010", "11100"),
    "E": ("11111", "10000", "10000", "11110", "10000", "10000", "11111"),
    "F": ("11111", "10000", "10000", "11110", "10000", "10000", "10000"),
    "G": ("01110", "10001", "10000", "10111", "10001", "10001", "01110"),
    "H": ("10001", "10001", "10001", "11111", "10001", "10001", "10001"),
    "I": ("01110", "00100", "00100", "00100", "00100", "00100", "01110"),
    "J": ("00111", "00010", "00010", "00010", "10010", "10010", "01100"),
    "K": ("10001", "10010", "10100", "11000", "10100", "10010", "10001"),
    "L": ("10000", "10000", "10000", "10000", "10000", "10000", "11111"),
    "M": ("10001", "11011", "10101", "10101", "10001", "10001", "10001"),
    "N": ("10001", "11001", "10101", "10011", "10001", "10001", "10001"),
    "O": ("01110", "10001", "10001", "10001", "10001", "10001", "01110"),
    "P": ("11110", "10001", "10001", "11110", "10000", "10000", "10000"),
    "Q": ("01110", "10001", "10001", "10001", "10101", "10010", "01101"),
    "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
    "S": ("01111", "10000", "10000", "01110", "00001", "00001", "11110"),
    "T": ("11111", "00100", "00100", "00100", "00100", "00100", "00100"),
    "U": ("10001", "10001", "10001", "10001", "10001", "10001", "01110"),
    "V": ("10001", "10001", "10001", "10001", "10001", "01010", "00100"),
    "W": ("10001", "10001", "10001", "10101", "10101", "11011", "10001"),
    "X": ("10001", "10001", "01010", "00100", "01010", "10001", "10001"),
    "Y": ("10001", "10001", "01010", "00100", "00100", "00100", "00100"),
    "Z": ("11111", "00001", "00010", "00100", "01000", "10000", "11111"),
    "0": ("01110", "10011", "10101", "10101", "11001", "10001", "01110"),
    "1": ("00100", "01100", "00100", "00100", "00100", "00100", "01110"),
    "2": ("01110", "10001", "00001", "00110", "01000", "10000", "11111"),
    "3": ("11110", "00001", "00001", "01110", "00001", "00001", "11110"),
    "4": ("00010", "00110", "01010", "10010", "11111", "00010", "00010"),
    "5": ("11111", "10000", "11110", "00001", "00001", "10001", "01110"),
    "6": ("01110", "10000", "11110", "10001", "10001", "10001", "01110"),
    "7": ("11111", "00001", "00010", "00100", "01000", "01000", "01000"),
    "8": ("01110", "10001", "10001", "01110", "10001", "10001", "01110"),
    "9": ("01110", "10001", "10001", "01111", "00001", "00010", "01100"),
    " ": ("00000", "00000", "00000", "00000", "00000", "00000", "00000"),
    ":": ("00000", "00100", "00100", "00000", "00100", "00100", "00000"),
    "/": ("00001", "00010", "00010", "00100", "01000", "01000", "10000"),
    "|": ("00100", "00100", "00100", "00100", "00100", "00100", "00100"),
    "+": ("00000", "00100", "00100", "11111", "00100", "00100", "00000"),
    "-": ("00000", "00000", "00000", "11111", "00000", "00000", "00000"),
    "_": ("00000", "00000", "00000", "00000", "00000", "00000", "11111"),
    "(": ("00010", "00100", "01000", "01000", "01000", "00100", "00010"),
    ")": ("01000", "00100", "00010", "00010", "00010", "00100", "01000"),
    "[": ("01110", "01000", "01000", "01000", "01000", "01000", "01110"),
    "]": ("01110", "00010", "00010", "00010", "00010", "00010", "01110"),
    "&": ("01100", "10010", "10100", "01000", "10101", "10010", "01101"),
    ".": ("00000", "00000", "00000", "00000", "00000", "00100", "00100"),
}


def draw_label(img: Image.Image, x: int, y: int, text: str, color: tuple[int, int, int], scale: int = 2, bg: tuple[int, int, int] | None = None) -> None:
    arr = np.asarray(img).copy()
    if bg is not None:
        arr[max(0, y - 4):min(arr.shape[0], y + 7 * scale + 5), :, :] = bg
    cx = x
    for ch in text.upper():
        g = _FONT5X7.get(ch, _FONT5X7[" "])
        for ry, row in enumerate(g):
            for rx, bit in enumerate(row):
                if bit == "1":
                    y0, y1 = y + ry * scale, y + (ry + 1) * scale
                    x0, x1 = cx + rx * scale, cx + (rx + 1) * scale
                    if 0 <= y0 and y1 <= arr.shape[0] and 0 <= x0 and x1 <= arr.shape[1]:
                        arr[y0:y1, x0:x1, :] = color
        cx += 6 * scale
    img.paste(Image.fromarray(arr, mode="RGB"))

THIS_DIR = Path(__file__).resolve().parent
ROOT_DIR = THIS_DIR.parents[1]
RELIC_DIR = ROOT_DIR / "prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic"
PICKUP_DIR = ROOT_DIR / "prototypes/psx_backpack_pickups"


def decode_tga_rgba(path: Path) -> np.ndarray:
    raw = path.read_bytes()
    id_len = raw[0]
    img_type = raw[2]
    w, h = struct.unpack_from("<HH", raw, 12)
    bpp = raw[16]
    desc = raw[17]
    if img_type != 2 or bpp not in (24, 32):
        raise ValueError(f"Unsupported TGA {path}")
    ch = bpp // 8
    arr = np.frombuffer(raw, dtype=np.uint8, offset=18 + id_len, count=w * h * ch).reshape(h, w, ch)
    if (desc & 0x20) == 0:
        arr = arr[::-1]
    if (desc & 0x10) != 0:
        arr = arr[:, ::-1]
    rgb = arr[..., [2, 1, 0]].astype(np.float32) / 255.0
    return rgb


def load_md3_native(path: Path, base_dir: Path, anchor_at_grip: bool = False) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, dict[str, np.ndarray]]:
    """Decode MD3 v15 using the EXACT vesper::md3::Model coordinate transform & CCW winding."""
    raw = path.read_bytes()
    _, ver, _, _, nf, nt, ns, _, of, ot, os, end = struct.unpack_from("<4si64s9i", raw, 0)
    if ver != 15:
        raise ValueError(f"Unsupported MD3 version {ver}: {path}")
    tags: dict[str, np.ndarray] = {}
    for t in range(nt):
        p = ot + t * 112
        name = raw[p:p + 64].split(b"\0", 1)[0].decode("utf-8")
        ox, oy, oz = struct.unpack_from("<3f", raw, p + 64)
        tags[name] = np.array([-oy / 32.0, oz / 32.0, -ox / 32.0], dtype=np.float32)

    origin = tags.get("tag_grip", np.zeros(3, dtype=np.float32)) if anchor_at_grip else np.zeros(3, dtype=np.float32)

    all_pos = []
    all_nrm = []
    all_uv = []
    all_tris = []
    skin_rgb = None
    v_offset = 0
    pos = os
    for _ in range(ns):
        _, _, _, sf, sh, nv, ni, it, is_, iu, ix, sz = struct.unpack_from("<4s64s10i", raw, pos)
        shader = raw[pos + is_:pos + is_ + 64].split(b"\0", 1)[0].decode("utf-8")
        if skin_rgb is None:
            skin_rgb = decode_tga_rgba(base_dir / shader)
        uv = np.frombuffer(raw, dtype="<f4", offset=pos + iu, count=nv * 2).reshape(nv, 2).copy()
        xyzn = np.frombuffer(raw, dtype="<i2", offset=pos + ix, count=nv * 4).reshape(nv, 4)
        mx = xyzn[:, 0].astype(np.float32) / 2048.0
        my = xyzn[:, 1].astype(np.float32) / 2048.0
        mz = xyzn[:, 2].astype(np.float32) / 2048.0
        p_eng = np.stack([-my, mz, -mx], axis=1) - origin

        ncode = xyzn[:, 3].view(np.uint16)
        lat = ((ncode >> 8) & 0xFF).astype(np.float32) * (2.0 * math.pi / 256.0)
        lng = (ncode & 0xFF).astype(np.float32) * (2.0 * math.pi / 256.0)
        nmx = np.cos(lat) * np.sin(lng)
        nmy = np.sin(lat) * np.sin(lng)
        nmz = np.cos(lng)
        n_eng = np.stack([-nmy, nmz, -nmx], axis=1)

        tri_raw = np.frombuffer(raw, dtype="<u4", offset=pos + it, count=ni * 3).reshape(ni, 3)
        # vesper::md3::Model reverses {a, c, d} -> {d, c, a}
        tris = tri_raw[:, ::-1].astype(np.int32) + v_offset

        all_pos.append(p_eng)
        all_nrm.append(n_eng)
        all_uv.append(uv)
        all_tris.append(tris)
        v_offset += nv
        pos += sz

    return (
        np.concatenate(all_pos, axis=0),
        np.concatenate(all_nrm, axis=0),
        np.concatenate(all_uv, axis=0),
        np.concatenate(all_tris, axis=0),
        skin_rgb,
        tags,
    )


def rotate_pitch_x(pts: np.ndarray, angle: float) -> np.ndarray:
    c, s = math.cos(angle), math.sin(angle)
    out = pts.copy()
    out[:, 1] = pts[:, 1] * c - pts[:, 2] * s
    out[:, 2] = pts[:, 1] * s + pts[:, 2] * c
    return out


def render_scene(
    meshes: list[tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]],
    eye: tuple[float, float, float],
    target: tuple[float, float, float],
    w: int = 380,
    h: int = 340,
    fov_deg: float = 34.0,
) -> Image.Image:
    """Fast NumPy Z-buffered nearest-neighbor PSX textured + 3-point Gouraud rasterizer."""
    eye_v = np.array(eye, dtype=np.float32)
    tgt_v = np.array(target, dtype=np.float32)
    fwd = tgt_v - eye_v
    fwd /= max(float(np.linalg.norm(fwd)), 1e-8)
    up_w = np.array([0.0, 1.0, 0.0], dtype=np.float32)
    right = np.cross(fwd, up_w)
    right /= max(float(np.linalg.norm(right)), 1e-8)
    up = np.cross(right, fwd)

    # Dark gothic-infirmary slate gradient backdrop
    yy = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None, None]
    bg_top = np.array([0.10, 0.11, 0.13], dtype=np.float32)
    bg_bot = np.array([0.05, 0.055, 0.065], dtype=np.float32)
    fb = (bg_top * (1.0 - yy) + bg_bot * yy) * np.ones((1, w, 1), dtype=np.float32)
    zb = np.full((h, w), 1e9, dtype=np.float32)

    f_scale = 0.5 * h / math.tan(math.radians(fov_deg) * 0.5)
    cx, cy = w * 0.5, h * 0.5

    # Warm candle key + cool infirmary rim light
    l1 = np.array([0.62, 0.68, -0.39], dtype=np.float32)
    l1 /= np.linalg.norm(l1)
    l2 = np.array([-0.55, 0.35, 0.75], dtype=np.float32)
    l2 /= np.linalg.norm(l2)
    c1 = np.array([1.05, 0.94, 0.78], dtype=np.float32)
    c2 = np.array([0.38, 0.48, 0.56], dtype=np.float32)
    amb = np.array([0.24, 0.22, 0.21], dtype=np.float32)

    for pos, nrm, uv, tris, tex in meshes:
        th, tw, _ = tex.shape
        rel = pos - eye_v
        vx = rel @ right
        vy = rel @ up
        vz = rel @ fwd  # positive in front of camera

        # Per-vertex Gouraud lighting
        nd1 = np.maximum(0.0, nrm @ l1)[:, None]
        nd2 = np.maximum(0.0, nrm @ l2)[:, None]
        lit = amb + nd1 * c1 + nd2 * c2

        inv_z = 1.0 / np.maximum(vz, 0.01)
        sx = cx + vx * inv_z * f_scale
        sy = cy - vy * inv_z * f_scale

        # Backface cull & rasterize triangles
        t0, t1, t2 = tris[:, 0], tris[:, 1], tris[:, 2]
        valid = (vz[t0] > 0.02) & (vz[t1] > 0.02) & (vz[t2] > 0.02)
        for ti in np.nonzero(valid)[0]:
            i0, i1, i2 = int(t0[ti]), int(t1[ti]), int(t2[ti])
            x0, y0, z0 = float(sx[i0]), float(sy[i0]), float(vz[i0])
            x1, y1, z1 = float(sx[i1]), float(sy[i1]), float(vz[i1])
            x2, y2, z2 = float(sx[i2]), float(sy[i2]), float(vz[i2])

            # Screen-space signed area (sy is down, so CCW world front-face has area < 0)
            area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0)
            if area >= -1e-4:
                continue

            min_x = max(0, int(math.floor(min(x0, x1, x2))))
            max_x = min(w - 1, int(math.ceil(max(x0, x1, x2))))
            min_y = max(0, int(math.floor(min(y0, y1, y2))))
            max_y = min(h - 1, int(math.ceil(max(y0, y1, y2))))
            if min_x > max_x or min_y > max_y:
                continue

            xs = np.arange(min_x, max_x + 1, dtype=np.float32) + 0.5
            ys = np.arange(min_y, max_y + 1, dtype=np.float32) + 0.5
            px, py = np.meshgrid(xs, ys)

            inv_a = 1.0 / area
            w0 = ((x1 - px) * (y2 - py) - (y1 - py) * (x2 - px)) * inv_a
            w1 = ((x2 - px) * (y0 - py) - (y2 - py) * (x0 - px)) * inv_a
            w2 = 1.0 - w0 - w1
            inside = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
            if not np.any(inside):
                continue

            iz = w0 * (1.0 / z0) + w1 * (1.0 / z1) + w2 * (1.0 / z2)
            z = 1.0 / np.maximum(iz, 1e-6)
            sub_z = zb[min_y:max_y + 1, min_x:max_x + 1]
            mask = inside & (z < sub_z)
            if not np.any(mask):
                continue

            # Perspective-correct UVs + nearest-neighbor PSX sampling
            u = np.nan_to_num((w0 * (uv[i0, 0] / z0) + w1 * (uv[i1, 0] / z1) + w2 * (uv[i2, 0] / z2)) * z, nan=0.0)
            v = np.nan_to_num((w0 * (uv[i0, 1] / z0) + w1 * (uv[i1, 1] / z1) + w2 * (uv[i2, 1] / z2)) * z, nan=0.0)
            tx = np.clip((u * tw).astype(np.int32), 0, tw - 1)
            ty = np.clip((v * th).astype(np.int32), 0, th - 1)
            tex_c = tex[ty, tx]

            # Interpolated Gouraud light
            lc = w0[..., None] * lit[i0] + w1[..., None] * lit[i1] + w2[..., None] * lit[i2]
            shaded = np.clip(tex_c * lc, 0.0, 1.0)

            sub_z[mask] = z[mask]
            sub_fb = fb[min_y:max_y + 1, min_x:max_x + 1]
            sub_fb[mask] = shaded[mask]

    img_u8 = np.clip(np.rint(fb * 255.0), 0, 255).astype(np.uint8)
    return Image.fromarray(img_u8, mode="RGB")


def main() -> None:
    pw, ph = 380, 340
    pad = 10
    header_h = 44
    cols, rows = 4, 3
    sheet_w = cols * pw + (cols + 1) * pad
    sheet_h = header_h + rows * ph + (rows + 1) * pad
    sheet = Image.new("RGB", (sheet_w, sheet_h), (18, 19, 23))
    draw_label(
        sheet,
        pad + 8,
        14,
        "SATURN/PSX MD3 HOLSTERS  |  R1: OUTER 3/4  R2: THROAT/BACK  R3: LIVE MOUNTED",
        (232, 212, 170),
        scale=2,
    )

    import json
    manifest = json.loads((THIS_DIR / "manifest.json").read_text())
    tris_by_id = {e["id"]: int(e["tris"]) for e in manifest["entries"]}
    holster_specs = [
        ("holster_pistol", f"PISTOL HOLSTER ({tris_by_id['holster_pistol']}T)", RELIC_DIR / "models/pistol/baroness_glass.md3", RELIC_DIR, -math.pi * 0.5, True, "BARONESS_GLASS"),
        ("holster_sword", f"SWORD FROG ({tris_by_id['holster_sword']}T)", RELIC_DIR / "models/sword/sainted_sabre.md3", RELIC_DIR, -math.pi * 0.5, True, "SAINTED_SABRE"),
        ("holster_longarm", f"LONGARM CRADLE ({tris_by_id['holster_longarm']}T)", RELIC_DIR / "models/rifle/dolmen_oracle.md3", RELIC_DIR, -math.pi * 0.5, True, "DOLMEN_ORACLE"),
        ("holster_lantern", f"LANTERN HOOK ({tris_by_id['holster_lantern']}T)", PICKUP_DIR / "models/pickups/pilgrim_lantern.md3", PICKUP_DIR, 0.0, True, "PILGRIM_LANTERN"),
    ]

    for col, (hid, title, wpath, wbase, wpitch, wgrip, wname) in enumerate(holster_specs):
        hp, hn, huv, htri, htex, _ = load_md3_native(THIS_DIR / f"models/{hid}.md3", THIS_DIR, False)
        center = 0.5 * (hp.min(axis=0) + hp.max(axis=0))
        extent = float(np.max(hp.max(axis=0) - hp.min(axis=0)))
        dist = max(extent * 2.05, 0.24)

        # Row 1: Outer 3/4 view (+X, +Y, -Z)
        eye1 = (float(center[0] + dist * 0.78), float(center[1] + dist * 0.26), float(center[2] - dist * 0.58))
        im1 = render_scene([(hp, hn, huv, htri, htex)], eye1, tuple(center), pw, ph)
        draw_label(im1, 8, 6, f"{title}", (238, 216, 175), scale=2, bg=(22, 18, 20))

        # Row 2: Inner / Mouth 3/4 view (shows belt loop, hollow cavity, J-hook opening)
        if hid == "holster_lantern":
            eye2 = (float(center[0] + dist * 0.55), float(center[1] + dist * 0.45), float(center[2] + dist * 0.65))
        else:
            eye2 = (float(center[0] - dist * 0.65), float(center[1] + dist * 0.62), float(center[2] - dist * 0.48))
        im2 = render_scene([(hp, hn, huv, htri, htex)], eye2, tuple(center), pw, ph)
        draw_label(im2, 8, 6, f"{hid} [THROAT]", (210, 218, 228), scale=2, bg=(22, 18, 20))

        # Row 3: Mounted with actual live weapon / lantern!
        wp, wn, wuv, wtri, wtex, _ = load_md3_native(wpath, wbase, anchor_at_grip=wgrip)
        if abs(wpitch) > 1e-4:
            wp = rotate_pitch_x(wp, wpitch)
            wn = rotate_pitch_x(wn, wpitch)

        # Focus camera tightly around the holster + mounted weapon throat
        focus = center.copy()
        if hid == "holster_lantern":
            focus = np.array([0.0, -0.09, 0.0], dtype=np.float32)
            dist3 = 0.56
            eye3 = (float(focus[0] + dist3 * 0.75), float(focus[1] + dist3 * 0.20), float(focus[2] - dist3 * 0.62))
        elif hid == "holster_pistol":
            focus = np.array([0.0, -0.10, -0.06], dtype=np.float32)
            dist3 = 0.72
            eye3 = (float(focus[0] + dist3 * 0.80), float(focus[1] + dist3 * 0.24), float(focus[2] - dist3 * 0.54))
        elif hid == "holster_sword":
            focus = np.array([0.0, -0.18, 0.01], dtype=np.float32)
            dist3 = 1.05
            eye3 = (float(focus[0] + dist3 * 0.82), float(focus[1] + dist3 * 0.20), float(focus[2] - dist3 * 0.52))
        else:
            focus = np.array([0.0, -0.14, -0.04], dtype=np.float32)
            dist3 = 1.25
            eye3 = (float(focus[0] + dist3 * 0.82), float(focus[1] + dist3 * 0.20), float(focus[2] - dist3 * 0.52))

        im3 = render_scene([(hp, hn, huv, htri, htex), (wp, wn, wuv, wtri, wtex)], eye3, tuple(focus), pw, ph)
        draw_label(im3, 8, 6, f"+ {wname}", (182, 232, 188), scale=2, bg=(22, 18, 20))

        for row_idx, im in enumerate((im1, im2, im3)):
            x = pad + col * (pw + pad)
            y = header_h + pad + row_idx * (ph + pad)
            sheet.paste(im, (x, y))

    out_path = THIS_DIR / "renders/holsters_audit.png"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path)
    print(f"[OK] Rendered {out_path} ({sheet.size[0]}x{sheet.size[1]})")


if __name__ == "__main__":
    main()
