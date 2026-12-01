"""
VK-7 SABRE bespoke PBR texture synthesis.

Generates high-frequency, physically-plausible surface detail for anodised
aluminium, Cerakote, brushed steel, glass-filled polymer, stippled rubber,
suppressor finish and brass.  The shader wiring mixes the baked ao_curvature
attribute into base colour and edge wear for a worn, used look while keeping
the main texture nodes standard enough for glTF export.
"""

from __future__ import annotations

import math
import os

import bpy
import numpy as np

from kits.tex_synthesizer import fbm, height_to_normal, save_gray, save_pbr_set, save_rgb


# ---------------------------------------------------------------------------
# Palette defaults
# ---------------------------------------------------------------------------

DEFAULTS = {
    "aluminum":   {"rgb": [0.070, 0.074, 0.082], "roughness": 0.38, "metallic": 0.78},
    "accent":     {"rgb": [0.260, 0.185, 0.095], "roughness": 0.52, "metallic": 0.42},
    "steel":      {"rgb": [0.190, 0.200, 0.220], "roughness": 0.31, "metallic": 0.94},
    "polymer":    {"rgb": [0.042, 0.044, 0.050], "roughness": 0.62, "metallic": 0.02},
    "rubber":     {"rgb": [0.020, 0.020, 0.023], "roughness": 0.83, "metallic": 0.00},
    "optic":      {"rgb": [0.032, 0.035, 0.041], "roughness": 0.43, "metallic": 0.70},
    "suppressor": {"rgb": [0.046, 0.048, 0.053], "roughness": 0.54, "metallic": 0.55},
    "brass":      {"rgb": [0.540, 0.330, 0.095], "roughness": 0.34, "metallic": 0.90},
    "glass":      {"rgb": [0.026, 0.060, 0.080], "roughness": 0.045, "metallic": 0.18},
    "reticle":    {"rgb": [0.010, 0.010, 0.012], "glow_rgb": [1.0, 0.08, 0.03]},
    "light":      {"rgb": [0.050, 0.060, 0.080], "glow_rgb": [0.72, 0.86, 1.0]},
}

SPECS = [
    # material name, palette key, recipe, uv scale, normal strength, emission, edge wear
    ("Mat_VK7_Aluminum", "aluminum", "anodized", 2.2, 1.0, 0.0, True),
    ("Mat_VK7_Accent", "accent", "cerakote", 2.0, 0.9, 0.0, True),
    ("Mat_VK7_Steel", "steel", "steel", 2.5, 1.0, 0.0, True),
    ("Mat_VK7_Polymer", "polymer", "polymer", 3.8, 1.1, 0.0, True),
    ("Mat_VK7_Rubber", "rubber", "rubber", 4.8, 1.0, 0.0, False),
    ("Mat_VK7_Optic", "optic", "anodized", 2.8, 0.9, 0.0, True),
    ("Mat_VK7_Suppressor", "suppressor", "suppressor", 2.4, 1.0, 0.0, True),
    ("Mat_VK7_Brass", "brass", "brass", 3.2, 0.7, 0.0, False),
]


# ---------------------------------------------------------------------------
# Procedural masks
# ---------------------------------------------------------------------------

def _scratch_mask(size: int, seed: int, count: int = 90, max_len: int | None = None) -> np.ndarray:
    rng = np.random.default_rng(seed)
    mask = np.zeros((size, size), dtype=np.float32)
    if max_len is None:
        max_len = max(12, size // 5)
    for _ in range(count):
        x0 = int(rng.integers(0, size))
        y0 = int(rng.integers(0, size))
        if rng.random() < 0.72:
            angle = float(rng.normal(0.0, 0.20))
        else:
            angle = float(rng.normal(math.pi * 0.5, 0.25))
        length = int(rng.integers(max(4, size // 64), max_len))
        ca, sa = math.cos(angle), math.sin(angle)
        for t in range(length):
            x = int(x0 + ca * t)
            y = int(y0 + sa * t)
            if 0 <= x < size and 0 <= y < size:
                v = (1.0 - t / length) ** 0.7
                mask[y, x] = max(mask[y, x], v)
                if x + 1 < size:
                    mask[y, x + 1] = max(mask[y, x + 1], v * 0.55)
    return mask


def _stipple_mask(size: int, seed: int, points: int = 950, sigma: float = 1.35) -> np.ndarray:
    rng = np.random.default_rng(seed)
    mask = np.zeros((size, size), dtype=np.float32)
    radius = 4
    yy, xx = np.mgrid[-radius:radius + 1, -radius:radius + 1]
    g = np.exp(-(xx * xx + yy * yy) / (2.0 * sigma * sigma)).astype(np.float32)
    for _ in range(points):
        x = int(rng.integers(0, size))
        y = int(rng.integers(0, size))
        x0, x1 = x - radius, x + radius + 1
        y0, y1 = y - radius, y + radius + 1
        if x0 < 0 or y0 < 0 or x1 > size or y1 > size:
            continue
        mask[y0:y1, x0:x1] = np.maximum(mask[y0:y1, x0:x1], g)
    if mask.max() > 0:
        mask /= mask.max()
    return mask


def _fine_grain(size: int, seed: int) -> np.ndarray:
    return np.clip(0.55 * fbm(size, seed, 3, 96) + 0.45 * fbm(size, seed + 1, 2, 160), 0.0, 1.0)


# ---------------------------------------------------------------------------
# Surface recipes
# ---------------------------------------------------------------------------

def _anodized(size: int, seed: int, rgb, rough: float, metallic: float, worn: bool = False):
    low = fbm(size, seed + 1, 4, 9)
    high = _fine_grain(size, seed + 2)
    scratch = _scratch_mask(size, seed + 3, count=110 if worn else 55)
    brush = 0.5 + 0.5 * np.sin((np.arange(size, dtype=np.float32)[:, None] * 0.92) + fbm(size, seed + 4, 2, 24) * 4.0)

    base = np.array(rgb, dtype=np.float32)[None, None, :] * (
        0.88 + 0.17 * low[..., None] + 0.055 * (high[..., None] - 0.5)
    )
    base += scratch[..., None] * (0.060 if not worn else 0.085)
    base *= (0.985 + 0.030 * brush)[..., None]
    base = np.clip(base, 0.0, 1.0)

    roughness = np.clip(rough + (high - 0.5) * 0.11 + scratch * 0.20 + (0.5 - brush) * 0.025, 0.10, 0.92)
    metal = np.clip(metallic * (0.92 + 0.13 * low), 0.0, 1.0)
    height = 0.30 * high + 0.12 * brush + 0.48 * scratch
    normal = height_to_normal(height, 1.25)
    return {"basecolor": base, "roughness": roughness, "normal": normal, "metallic": metal}


def _cerakote(size: int, seed: int, rgb, rough: float, metallic: float):
    low = fbm(size, seed + 10, 4, 7)
    high = _fine_grain(size, seed + 11)
    scratch = _scratch_mask(size, seed + 12, count=65, max_len=size // 8)
    speck = _stipple_mask(size, seed + 13, points=600, sigma=1.1)
    base = np.array(rgb, dtype=np.float32)[None, None, :] * (
        0.90 + 0.13 * low[..., None] + 0.05 * (high[..., None] - 0.5)
    )
    base += scratch[..., None] * 0.055 + speck[..., None] * 0.018
    base = np.clip(base, 0.0, 1.0)
    roughness = np.clip(rough + (high - 0.5) * 0.15 + scratch * 0.14 + speck * 0.05, 0.16, 0.94)
    metal = np.clip(metallic * (0.90 + 0.15 * low) * (1.0 - 0.24 * speck), 0.0, 1.0)
    height = 0.42 * high + 0.15 * low + 0.35 * speck + 0.30 * scratch
    return {"basecolor": base, "roughness": roughness, "normal": height_to_normal(height, 1.15), "metallic": metal}


def _polymer(size: int, seed: int, rgb, rough: float):
    low = fbm(size, seed + 20, 3, 8)
    high = _fine_grain(size, seed + 21)
    stipple = _stipple_mask(size, seed + 22, points=1050, sigma=1.25)
    base = np.array(rgb, dtype=np.float32)[None, None, :] * (
        0.91 + 0.11 * low[..., None] + 0.04 * (high[..., None] - 0.5)
    )
    base += stipple[..., None] * 0.014
    base = np.clip(base, 0.0, 1.0)
    roughness = np.clip(rough + (high - 0.5) * 0.07 + stipple * 0.055, 0.30, 0.92)
    metal = np.zeros((size, size), dtype=np.float32)
    height = 0.58 * stipple + 0.28 * high + 0.14 * low
    return {"basecolor": base, "roughness": roughness, "normal": height_to_normal(height, 1.8), "metallic": metal}


def _rubber(size: int, seed: int, rgb, rough: float):
    high = _fine_grain(size, seed + 30)
    pores = _stipple_mask(size, seed + 31, points=700, sigma=0.9)
    low = fbm(size, seed + 32, 3, 12)
    base = np.array(rgb, dtype=np.float32)[None, None, :] * (0.92 + 0.12 * low[..., None])
    base += pores[..., None] * 0.010
    base = np.clip(base, 0.0, 1.0)
    roughness = np.clip(rough + (high - 0.5) * 0.06 + pores * 0.03, 0.55, 0.97)
    height = 0.65 * pores + 0.35 * high
    return {"basecolor": base, "roughness": roughness,
            "normal": height_to_normal(height, 1.5), "metallic": np.zeros((size, size), dtype=np.float32)}


def _steel(size: int, seed: int, rgb, rough: float, metallic: float):
    y = np.arange(size, dtype=np.float32)[:, None]
    grain = fbm(size, seed + 40, 3, 80)
    streaks = 0.5 + 0.5 * np.sin(y * 2.8 + fbm(size, seed + 41, 2, 20) * 7.0)
    scratch = _scratch_mask(size, seed + 42, count=130, max_len=size // 3)
    base = np.array(rgb, dtype=np.float32)[None, None, :] * (
        0.90 + 0.15 * grain[..., None] + 0.06 * (streaks[..., None] - 0.5)
    )
    base += scratch[..., None] * 0.075
    base = np.clip(base, 0.0, 1.0)
    roughness = np.clip(rough + (grain - 0.5) * 0.10 + scratch * 0.18 + (0.5 - streaks) * 0.03, 0.10, 0.80)
    metal = np.clip(metallic * (0.95 + 0.07 * grain), 0.0, 1.0)
    height = 0.40 * streaks + 0.30 * grain + 0.45 * scratch
    return {"basecolor": base, "roughness": roughness, "normal": height_to_normal(height, 1.3), "metallic": metal}


def _suppressor(size: int, seed: int, rgb, rough: float, metallic: float):
    low = fbm(size, seed + 50, 4, 8)
    high = _fine_grain(size, seed + 51)
    soot = np.clip((fbm(size, seed + 52, 3, 14) - 0.35) * 2.4, 0.0, 1.0)
    heat = np.clip((fbm(size, seed + 53, 2, 5) - 0.52) * 3.0, 0.0, 1.0)
    scratch = _scratch_mask(size, seed + 54, count=70, max_len=size // 7)

    base = np.array(rgb, dtype=np.float32)[None, None, :] * (
        0.90 + 0.12 * low[..., None] + 0.04 * (high[..., None] - 0.5)
    )
    base *= (1.0 - 0.22 * soot[..., None])
    base += np.array([0.06, 0.025, 0.008], dtype=np.float32) * heat[..., None] * 0.30
    base += scratch[..., None] * 0.05
    base = np.clip(base, 0.0, 1.0)
    roughness = np.clip(rough + (high - 0.5) * 0.12 + soot * 0.13 + scratch * 0.16, 0.20, 0.92)
    metal = np.clip(metallic * (0.92 + 0.08 * low), 0.0, 1.0)
    height = 0.40 * high + 0.22 * low + 0.35 * scratch
    return {"basecolor": base, "roughness": roughness, "normal": height_to_normal(height, 1.2), "metallic": metal}


def _brass(size: int, seed: int, rgb, rough: float, metallic: float):
    grain = fbm(size, seed + 60, 3, 60)
    base = np.array(rgb, dtype=np.float32)[None, None, :] * (0.92 + 0.12 * grain[..., None])
    roughness = np.clip(rough + (grain - 0.5) * 0.08, 0.18, 0.62)
    metal = np.full((size, size), metallic, dtype=np.float32)
    return {"basecolor": np.clip(base, 0.0, 1.0), "roughness": roughness,
            "normal": height_to_normal(0.55 * grain, 0.8), "metallic": metal}


def _reticle(size: int, seed: int, base_rgb, glow_rgb):
    y, x = np.mgrid[0:size, 0:size]
    u = x / float(size) - 0.5
    v = y / float(size) - 0.5
    r = np.sqrt(u * u + v * v)
    ring = np.exp(-((r - 0.315) / 0.012) ** 2)
    center = np.exp(-(r / 0.020) ** 2)
    ticks = np.zeros_like(r)
    for sign_x, sign_y in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        along = np.abs(u * sign_x + v * sign_y)
        across = np.abs(u * sign_y - v * sign_x)
        ticks = np.maximum(ticks, np.exp(-(across / 0.008) ** 2) *
                           np.exp(-((along - 0.16) / 0.075) ** 2))
    glow = np.clip(ring * 0.9 + center * 1.25 + ticks * 0.7, 0.0, 1.0)
    base = np.array(base_rgb, dtype=np.float32)[None, None, :] * (0.75 + 0.5 * (1.0 - glow)[..., None])
    base = np.clip(base + np.array(glow_rgb, dtype=np.float32) * glow[..., None] * 0.75, 0.0, 1.0)
    emissive = np.clip(np.array(glow_rgb, dtype=np.float32)[None, None, :] * glow[..., None], 0.0, 1.0)
    rough = np.clip(0.05 + 0.35 * r, 0.04, 0.42)
    return {"basecolor": base, "roughness": rough,
            "normal": height_to_normal(1.0 - glow, 0.6),
            "metallic": np.full((size, size), 0.10, dtype=np.float32),
            "emissive": emissive}


def _light_lens(size: int, seed: int, base_rgb, glow_rgb):
    y, x = np.mgrid[0:size, 0:size]
    u = x / float(size) - 0.5
    v = y / float(size) - 0.5
    r = np.sqrt(u * u + v * v)
    core = np.exp(-(r / 0.14) ** 2)
    ring = np.exp(-((r - 0.33) / 0.025) ** 2)
    ribs = 0.5 + 0.5 * np.cos(np.arctan2(v, u) * 12.0)
    glow = np.clip(core * 1.2 + ring * 0.65 + ribs * 0.06, 0.0, 1.0)
    base = np.array(base_rgb, dtype=np.float32)[None, None, :] * (0.65 + 0.8 * glow[..., None])
    base = np.clip(base + np.array(glow_rgb, dtype=np.float32) * glow[..., None] * 0.75, 0.0, 1.0)
    emissive = np.clip(np.array(glow_rgb, dtype=np.float32)[None, None, :] * glow[..., None], 0.0, 1.0)
    return {"basecolor": base, "roughness": np.clip(0.05 + 0.25 * r, 0.04, 0.32),
            "normal": height_to_normal(1.0 - glow, 0.5),
            "metallic": np.full((size, size), 0.0, dtype=np.float32),
            "emissive": emissive}


# ---------------------------------------------------------------------------
# Shader wiring
# ---------------------------------------------------------------------------

def _pack_image(path: str, colorspace: str):
    im = bpy.data.images.load(os.path.abspath(path), check_existing=False)
    im.colorspace_settings.name = colorspace
    im.pack()
    return im


def _wire_pbr(mat, folder: str, prefix: str, uv_scale: float, normal_strength: float,
              emission_strength: float, edge_wear: bool, edge_rgb) -> None:
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (620, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (300, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    tc.location = (-920, 0)
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.location = (-730, 0)
    mp.inputs["Scale"].default_value = (uv_scale, uv_scale, uv_scale)
    nt.links.new(tc.outputs["UV"], mp.inputs["Vector"])

    base_path = os.path.join(folder, f"{prefix}_basecolor.png")
    roughness_path = os.path.join(folder, f"{prefix}_roughness.png")
    metallic_path = os.path.join(folder, f"{prefix}_metallic.png")
    normal_path = os.path.join(folder, f"{prefix}_normal.png")
    emissive_path = os.path.join(folder, f"{prefix}_emissive.png")

    base_tex = None
    if os.path.isfile(base_path):
        base_tex = nt.nodes.new("ShaderNodeTexImage")
        base_tex.location = (-500, 300)
        base_tex.image = _pack_image(base_path, "sRGB")
        nt.links.new(mp.outputs["Vector"], base_tex.inputs["Vector"])

    if base_tex is not None:
        attr = nt.nodes.new("ShaderNodeAttribute")
        attr.attribute_name = "ao_curvature"
        attr.location = (-500, 520)
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        sep.location = (-300, 520)
        nt.links.new(attr.outputs["Color"], sep.inputs["Color"])

        mix_ao = nt.nodes.new("ShaderNodeMix")
        mix_ao.data_type = 'RGBA'
        mix_ao.blend_type = 'MULTIPLY'
        mix_ao.inputs["Factor"].default_value = 0.52
        mix_ao.location = (-220, 300)
        ao_ins = [s for s in mix_ao.inputs if s.type == 'RGBA']
        ao_outs = [s for s in mix_ao.outputs if s.type == 'RGBA']
        nt.links.new(base_tex.outputs["Color"], ao_ins[0])
        nt.links.new(sep.outputs["Red"], ao_ins[1])

        final_color = ao_outs[0]
        if edge_wear:
            # Geometry curvature (green) + broken noise = edge wear mask.
            mr = nt.nodes.new("ShaderNodeMapRange")
            mr.location = (-300, 720)
            mr.inputs["From Min"].default_value = 0.28
            mr.inputs["From Max"].default_value = 0.72
            mr.inputs["To Min"].default_value = 0.0
            mr.inputs["To Max"].default_value = 1.0
            mr.clamp = True
            nt.links.new(sep.outputs["Green"], mr.inputs["Value"])

            noise = nt.nodes.new("ShaderNodeTexNoise")
            noise.location = (-500, 760)
            noise.inputs["Scale"].default_value = 26.0
            noise.inputs["Detail"].default_value = 3.0
            noise.inputs["Roughness"].default_value = 0.65
            nt.links.new(tc.outputs["UV"], noise.inputs["Vector"])

            mul = nt.nodes.new("ShaderNodeMath")
            mul.operation = 'MULTIPLY'
            mul.location = (-120, 720)
            nt.links.new(mr.outputs["Result"], mul.inputs[0])
            nt.links.new(noise.outputs["Fac"], mul.inputs[1])

            gain = nt.nodes.new("ShaderNodeMath")
            gain.operation = 'MULTIPLY'
            gain.inputs[1].default_value = 1.6
            gain.use_clamp = True
            gain.location = (30, 720)
            nt.links.new(mul.outputs[0], gain.inputs[0])

            rgb = nt.nodes.new("ShaderNodeRGB")
            rgb.location = (30, 420)
            rgb.outputs[0].default_value = (edge_rgb[0], edge_rgb[1], edge_rgb[2], 1.0)

            wear = nt.nodes.new("ShaderNodeMix")
            wear.data_type = 'RGBA'
            wear.blend_type = 'MIX'
            wear.inputs["Factor"].default_value = 0.0
            wear.location = (120, 300)
            wear_ins = [s for s in wear.inputs if s.type == 'RGBA']
            wear_outs = [s for s in wear.outputs if s.type == 'RGBA']
            nt.links.new(ao_outs[0], wear_ins[0])
            nt.links.new(rgb.outputs[0], wear_ins[1])
            nt.links.new(gain.outputs[0], wear.inputs["Factor"])
            final_color = wear_outs[0]

        nt.links.new(final_color, bsdf.inputs["Base Color"])

    if os.path.isfile(roughness_path):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.location = (-500, 20)
        n.image = _pack_image(roughness_path, "Non-Color")
        nt.links.new(mp.outputs["Vector"], n.inputs["Vector"])
        nt.links.new(n.outputs["Color"], bsdf.inputs["Roughness"])

    if os.path.isfile(metallic_path):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.location = (-500, -210)
        n.image = _pack_image(metallic_path, "Non-Color")
        nt.links.new(mp.outputs["Vector"], n.inputs["Vector"])
        nt.links.new(n.outputs["Color"], bsdf.inputs["Metallic"])

    if os.path.isfile(normal_path):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.location = (-680, -460)
        n.image = _pack_image(normal_path, "Non-Color")
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.location = (-320, -460)
        nm.inputs["Strength"].default_value = normal_strength
        nt.links.new(mp.outputs["Vector"], n.inputs["Vector"])
        nt.links.new(n.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])

    if os.path.isfile(emissive_path) and emission_strength > 0.0:
        n = nt.nodes.new("ShaderNodeTexImage")
        n.location = (-500, -700)
        n.image = _pack_image(emissive_path, "sRGB")
        nt.links.new(mp.outputs["Vector"], n.inputs["Vector"])
        em_in = "Emission Color" if "Emission Color" in bsdf.inputs else "Emission"
        if em_in in bsdf.inputs:
            nt.links.new(n.outputs["Color"], bsdf.inputs[em_in])
        if "Emission Strength" in bsdf.inputs:
            bsdf.inputs["Emission Strength"].default_value = emission_strength


def _wire_glass(mat, palette: dict) -> None:
    p = palette.get("glass", DEFAULTS["glass"])
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (400, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (100, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    rgb = p.get("rgb", [0.026, 0.060, 0.080])
    bsdf.inputs["Base Color"].default_value = (rgb[0], rgb[1], rgb[2], 1.0)
    bsdf.inputs["Metallic"].default_value = float(p.get("metallic", 0.18))
    bsdf.inputs["Roughness"].default_value = float(p.get("roughness", 0.045))
    if "IOR" in bsdf.inputs:
        bsdf.inputs["IOR"].default_value = 1.46
    for coat_name in ("Coat Weight", "Clearcoat"):
        if coat_name in bsdf.inputs:
            bsdf.inputs[coat_name].default_value = 0.45
            break
    for coat_rough in ("Coat Roughness", "Clearcoat Roughness"):
        if coat_rough in bsdf.inputs:
            bsdf.inputs[coat_rough].default_value = 0.03
            break


# ---------------------------------------------------------------------------
# Entry point
# ---------------------------------------------------------------------------

def _recipe(name: str, size: int, seed: int, rgb, rough: float, metallic: float):
    if name == "anodized":
        return _anodized(size, seed, rgb, rough, metallic)
    if name == "cerakote":
        return _cerakote(size, seed, rgb, rough, metallic)
    if name == "steel":
        return _steel(size, seed, rgb, rough, metallic)
    if name == "polymer":
        return _polymer(size, seed, rgb, rough)
    if name == "rubber":
        return _rubber(size, seed, rgb, rough)
    if name == "suppressor":
        return _suppressor(size, seed, rgb, rough, metallic)
    if name == "brass":
        return _brass(size, seed, rgb, rough, metallic)
    raise ValueError(f"Unknown texture recipe '{name}'")


def generate_variant_maps(maps_dir: str, variant_name: str, palette: dict, res: int, ctx) -> None:
    ctx.log("texture", f"VK-7 synthesising PBR maps for variant '{variant_name}' at {res}px")

    for idx, (mat_name, key, recipe, uv_scale, normal_strength, emission, edge_wear) in enumerate(SPECS):
        mat = bpy.data.materials.get(mat_name)
        if mat is None:
            continue
        p = dict(DEFAULTS.get(key, {}))
        p.update(palette.get(key, {}))
        rgb = p.get("rgb", DEFAULTS[key]["rgb"])
        rough = float(p.get("roughness", DEFAULTS[key].get("roughness", 0.5)))
        metallic = float(p.get("metallic", DEFAULTS[key].get("metallic", 0.0)))
        seed = 700 + idx * 37 + (0 if variant_name == "blackout" else 500)

        part_dir = os.path.join(maps_dir, key)
        os.makedirs(part_dir, exist_ok=True)

        if recipe in ("steel", "brass"):
            size = max(512, res // 2)
        else:
            size = res
        maps = _recipe(recipe, size, seed, rgb, rough, metallic)
        save_pbr_set(part_dir, key, **maps)

        edge_rgb = np.clip(np.array(rgb, dtype=np.float32) * 1.65 + 0.035, 0.0, 1.0)
        _wire_pbr(
            mat, part_dir, key, uv_scale=uv_scale,
            normal_strength=normal_strength,
            emission_strength=emission,
            edge_wear=edge_wear,
            edge_rgb=tuple(float(v) for v in edge_rgb),
        )

    # Emissive reticle -----------------------------------------------------
    reticle_mat = bpy.data.materials.get("Mat_VK7_Reticle")
    if reticle_mat is not None:
        p = dict(DEFAULTS["reticle"])
        p.update(palette.get("reticle", {}))
        key = "reticle"
        part_dir = os.path.join(maps_dir, key)
        os.makedirs(part_dir, exist_ok=True)
        maps = _reticle(max(512, res // 2), 1301, p["rgb"], p.get("glow_rgb", [1.0, 0.08, 0.03]))
        save_pbr_set(part_dir, key, **maps)
        _wire_pbr(reticle_mat, part_dir, key, uv_scale=1.0, normal_strength=0.5,
                  emission_strength=7.5, edge_wear=False, edge_rgb=(0.0, 0.0, 0.0))

    # Weapon light lens ----------------------------------------------------
    light_mat = bpy.data.materials.get("Mat_VK7_Light")
    if light_mat is not None:
        p = dict(DEFAULTS["light"])
        p.update(palette.get("light", {}))
        key = "light"
        part_dir = os.path.join(maps_dir, key)
        os.makedirs(part_dir, exist_ok=True)
        maps = _light_lens(max(512, res // 2), 1401, p["rgb"], p.get("glow_rgb", [0.72, 0.86, 1.0]))
        save_pbr_set(part_dir, key, **maps)
        _wire_pbr(light_mat, part_dir, key, uv_scale=1.0, normal_strength=0.4,
                  emission_strength=11.0, edge_wear=False, edge_rgb=(0.0, 0.0, 0.0))

    # Glass ----------------------------------------------------------------
    glass_mat = bpy.data.materials.get("Mat_VK7_Glass")
    if glass_mat is not None:
        _wire_glass(glass_mat, palette)

    ctx.log("texture", f"VK-7 variant '{variant_name}' materials wired")
