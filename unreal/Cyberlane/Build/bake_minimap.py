#!/usr/bin/env python3
"""Bakes the minimap ground texture of a map from its geometry and an optional top-down Unreal level capture.

    bake_minimap.py <content/maps/<id>.json> <out.webp> [--render <topdown.png>] [--width 1024]

The walkable area is the map's exact union of capsules and discs (identical to content/maps/<id>.json and
bake_ground_map.py), rendered with sub-pixel anti-aliasing so every lane, alley, pocket and pit matches the
nav grid and blips to 0.0 px. When `--render` gives an orthographic top-down render of the Unreal level over
exact bounds [0, width] x [0, height] (captured with `-CyberlaneTopDown`), its rooftops, street texture and
neon light spill are graded into the minimap's accepted dark-navy / slate tactical palette:
  - non-walkable blocks anchored around rgb(12, 20, 32) with rooftop structure from the level
  - walkable ground anchored around rgb(54, 70, 91) with subtle street surface detail, curb shading and rim

Lanes, cover patches, team base discs, fog of war and icons are drawn live on top by Minimap.cpp.
"""
import argparse
import json
import os

import numpy as np
from PIL import Image, ImageFilter


def parse_args():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("map_json", help="Path to content/maps/<id>.json")
    p.add_argument("out_path", help="Output image path (.webp or .png)")
    p.add_argument("--render", default=None, help="Optional orthographic top-down level capture covering [0,W]x[0,H]")
    p.add_argument("--width", type=int, default=1024, help="Output texture width in pixels (default: 1024)")
    return p.parse_args()


def smoothstep(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def build_sdf(m, px, py):
    w, h = float(m["width"]), float(m["height"])
    xs = (np.arange(px, dtype=np.float32) + 0.5) * (w / px)
    ys = (np.arange(py, dtype=np.float32) + 0.5) * (h / py)
    X, Y = np.meshgrid(xs, ys)

    def window(x0, y0, x1, y1, pad):
        a0 = max(0, int((min(x0, x1) - pad) * px / w))
        a1 = min(px, int((max(x0, x1) + pad) * px / w) + 1)
        b0 = max(0, int((min(y0, y1) - pad) * py / h))
        b1 = min(py, int((max(y0, y1) + pad) * py / h) + 1)
        return slice(b0, b1), slice(a0, a1)

    def seg_dist(sl, ax, ay, bx, by):
        rx, ry = X[sl] - ax, Y[sl] - ay
        dx, dy = bx - ax, by - ay
        len2 = max(1e-6, dx * dx + dy * dy)
        t = np.clip((rx * dx + ry * dy) / len2, 0.0, 1.0)
        return np.hypot(rx - t * dx, ry - t * dy)

    reach = 8.0
    inside = np.full((py, px), -reach, np.float32)
    tag_sdf = {}
    for s in m["walkable"]:
        tag = s.get("tag", "lane")
        if tag not in tag_sdf:
            tag_sdf[tag] = np.full((py, px), -reach, np.float32)
        if s["shape"] == "capsule":
            sl = window(s["ax"], s["ay"], s["bx"], s["by"], s["r"] + reach)
            d = seg_dist(sl, s["ax"], s["ay"], s["bx"], s["by"])
        else:
            sl = window(s["x"], s["y"], s["x"], s["y"], s["r"] + reach)
            d = np.hypot(X[sl] - s["x"], Y[sl] - s["y"])
        sd = s["r"] - d
        inside[sl] = np.maximum(inside[sl], sd)
        tag_sdf[tag][sl] = np.maximum(tag_sdf[tag][sl], sd)

    return X, Y, np.clip(inside, -reach, reach), tag_sdf


def load_render_features(render_path, px, py):
    """Extracts normalized brightness, local structural relief and a soft colour hint from a top-down capture."""
    img = Image.open(render_path).convert("RGB").resize((px, py), Image.LANCZOS)
    rgb = np.asarray(img, np.float32) / 255.0
    lum = rgb[..., 0] * 0.2126 + rgb[..., 1] * 0.7152 + rgb[..., 2] * 0.0722

    # Two-scale local relief: fine relief captures street marks and rooftop machinery; medium relief isolates
    # discrete building footprints from large flat background slabs (e.g. outer aprons) regardless of exposure.
    lum_u8 = Image.fromarray(np.clip(lum * 255.0, 0, 255).astype(np.uint8))
    blur_fine = np.asarray(lum_u8.filter(ImageFilter.GaussianBlur(radius=max(2.0, px / 140.0))), np.float32) / 255.0
    blur_wide = np.asarray(lum_u8.filter(ImageFilter.GaussianBlur(radius=max(10.0, px / 34.0))), np.float32) / 255.0
    detail = lum - blur_fine
    structure = np.abs(lum - blur_wide)

    # Robust percentile normalization so dark night renders fill the full structural dynamic range.
    lo, hi = np.percentile(lum, 5), np.percentile(lum, 97)
    norm = np.clip((lum - lo) / max(1e-3, hi - lo), 0.0, 1.0)
    # Gamma lift brings out dark city roofs without clipping neon signs.
    norm = np.power(norm, 0.72)

    # Extract subtle cool/warm chroma while keeping saturation very restrained so team icons always dominate.
    mean_c = np.maximum(lum[..., None], 1e-3)
    chroma = np.clip(rgb / mean_c, 0.5, 1.8) - 1.0
    return norm, detail, structure, chroma


def bake(map_path, out_path, render_path=None, px=1024):
    with open(map_path, "r", encoding="utf-8") as f:
        m = json.load(f)
    w, h = float(m["width"]), float(m["height"])
    py = int(round(px * h / w))
    mpp = w / px  # metres per pixel

    X, Y, inside, tag_sdf = build_sdf(m, px, py)

    # Accepted browser minimap colours (minimapCanvas.ts:43-45):
    #   open:   rgb(54, 70, 91)
    #   closed: rgb(12, 20, 32)
    open_base = np.array([54.0, 70.0, 91.0], dtype=np.float32)
    closed_base = np.array([12.0, 20.0, 32.0], dtype=np.float32)

    # Anti-aliased walkable mask (exact contour, 1.4 px transition for razor-sharp smooth curves).
    aa = max(0.22, mpp * 0.75)
    walk = smoothstep(-aa, aa, inside)

    # Subtle architectural shading from the map's own layout (works with or without a top-down capture).
    # 1. Curb inner bevel: darkens the walkable edge slightly towards walls, lifting lane centers.
    curb_bevel = smoothstep(0.0, 1.8, inside)
    # 2. Outer wall drop shadow: slight darkening right outside the walkable rim so streets sit recessed like a trench.
    rim_shadow = 1.0 - 0.30 * (1.0 - smoothstep(-2.4, -0.1, inside)) * (1.0 - walk)
    # 3. Crisp 1px blueprint contour highlight right along the kerb line.
    rim_line = np.exp(-((inside / max(0.24, mpp * 0.95)) ** 2))

    # Subtle differentiation between main lanes/bases/pits and narrow jungle alleys (all unmistakably walkable).
    is_alley = np.zeros((py, px), np.float32)
    for k in ("alley", "link"):
        if k in tag_sdf:
            is_alley = np.maximum(is_alley, smoothstep(-0.3, 0.5, tag_sdf[k]))
    is_main = np.zeros((py, px), np.float32)
    for k in ("lane", "base", "trench", "pit"):
        if k in tag_sdf:
            is_main = np.maximum(is_main, smoothstep(-0.3, 0.5, tag_sdf[k]))
    alley_only = is_alley * (1.0 - is_main)

    # Base walkable and non-walkable layers before real-level compositing.
    walk_col = open_base[None, None, :] * (0.87 + 0.16 * curb_bevel[..., None] - 0.06 * alley_only[..., None])
    wall_col = closed_base[None, None, :] * rim_shadow[..., None]

    if render_path:
        norm, detail, structure, chroma = load_render_features(render_path, px, py)

        # Non-walkable city blocks: show real building rooftops, alleys and rooftop machinery in dark blueprint navy.
        # Measure discrete rooftop structure relative to the wide local ground so flat outer aprons stay deep navy
        # and dark or light roofs read cleanly as architectural silhouettes.
        roof_relief = np.clip(structure * 2.4 + np.maximum(detail, 0.0) * 1.4, 0.0, 0.95)
        roof_gain = np.clip(0.84 + 0.95 * roof_relief + 0.55 * np.clip(detail, -0.22, 0.22), 0.58, 1.82)
        wall_col = closed_base[None, None, :] * roof_gain[..., None] * rim_shadow[..., None]
        # Subtle real-level colour nuance (cool cyan/slate & muted amber rooftop bounce, very low saturation).
        wall_tint = np.stack([chroma[..., 0] * 2.5, chroma[..., 1] * 3.5, chroma[..., 2] * 5.5], axis=-1)
        wall_col = np.clip(wall_col + wall_tint * (0.25 + 0.75 * roof_relief[..., None]), 5.0, 40.0)

        # Walkable ground: infuse real wet street texture, markings and light pools while preserving uniform readability.
        # Narrow alleys can sit in tall building shadow in 3D, so clamp street modulation tightly around open_base.
        street_mod = 1.0 + 0.15 * (norm - 0.42) + 0.55 * np.clip(detail, -0.20, 0.25)
        street_mod = np.clip(street_mod, 0.84, 1.18)
        walk_col = walk_col * street_mod[..., None]
        street_tint = np.stack([chroma[..., 0] * 4.0, chroma[..., 1] * 5.0, chroma[..., 2] * 7.5], axis=-1)
        walk_col = np.clip(walk_col + street_tint * 0.55, 36.0, 118.0)

    # Composite walkable over non-walkable using exact smooth SDF mask.
    col = wall_col * (1.0 - walk[..., None]) + walk_col * walk[..., None]

    # Subtle architectural floor rings (base plazas, objective pits, camp pads) matching the level's floor markings.
    ring_ink = np.array([128.0, 170.0, 206.0], dtype=np.float32)
    ring_alpha = np.zeros((py, px), np.float32)

    def add_ring(cx, cy, r, half_w, strength):
        dist = np.abs(np.hypot(X - cx, Y - cy) - r)
        a = smoothstep(half_w + mpp * 0.8, max(0.0, half_w - mpp * 0.4), dist) * strength
        nonlocal ring_alpha
        ring_alpha = np.maximum(ring_alpha, a * walk)

    for b in m.get("bases", []):
        add_ring(b["x"], b["y"], b["r"] - 1.0, 0.35, 0.22)
        if "home" in b:
            add_ring(b["home"]["x"], b["home"]["y"], b["home"]["r"], 0.30, 0.20)
    # The ring at the Core's foot, where the Core stands.
    for s in m.get("structures", []):
        if s["kind"] == "core":
            add_ring(s["x"], s["y"], 5.6, 0.30, 0.24)
    for o in m.get("objectives", []):
        add_ring(o["x"], o["y"], 6.2, 0.28, 0.20)
    for c in m.get("camps", []):
        add_ring(c["x"], c["y"], 3.4, 0.22, 0.14)

    col = col * (1.0 - ring_alpha[..., None]) + ring_ink[None, None, :] * ring_alpha[..., None]

    # Crisp architectural curb contour highlight along every wall boundary.
    rim_col = np.array([118.0, 162.0, 202.0], dtype=np.float32)
    rim_mix = (0.28 * rim_line)[..., None]
    col = col * (1.0 - rim_mix) + rim_col[None, None, :] * rim_mix

    out = np.clip(np.round(col), 0, 255).astype(np.uint8)
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    img = Image.fromarray(out, "RGB")
    if out_path.lower().endswith(".webp"):
        img.save(out_path, "WEBP", quality=94, method=6)
    else:
        img.save(out_path)
    print(
        f"baked minimap {m['id']} {px}x{py} -> {out_path} "
        f"(render={'yes' if render_path else 'no'}, walkable={100.0 * (inside > 0).mean():.1f}%)"
    )


if __name__ == "__main__":
    args = parse_args()
    bake(args.map_json, args.out_path, args.render, args.width)
