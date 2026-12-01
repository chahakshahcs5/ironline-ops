#!/usr/bin/env python3
"""
Upgrades untextured Kenney/Kitbash weapon and attachment GLBs in assets/models/weapons/
with generated triplanar TEXCOORD_0 coordinates, embedded 256x256 procedural PBR textures
(diffuse, tangent-space normal, ORM), and physically calibrated PBR material factors.
Preserves original geometry, primitive layout, bounds, and coordinate frames.
"""

from __future__ import annotations

import io
import json
import struct
from pathlib import Path

import numpy as np
from PIL import Image


def make_pbr_textures() -> dict[str, bytes]:
    size = 256
    rng = np.random.default_rng(42)

    def encode_png(arr: np.ndarray) -> bytes:
        buf = io.BytesIO()
        Image.fromarray(arr.astype(np.uint8)).save(buf, format="PNG", optimize=True)
        return buf.getvalue()

    def height_to_normal(h: np.ndarray, strength: float = 2.6) -> np.ndarray:
        gx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5 * strength
        gy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5 * strength
        nz = np.ones_like(h)
        norm = np.sqrt(gx * gx + gy * gy + nz * nz) + 1e-6
        nx = (-gx / norm) * 0.5 + 0.5
        ny = (-gy / norm) * 0.5 + 0.5
        nz_out = (nz / norm) * 0.5 + 0.5
        rgb = np.stack([nx, ny, nz_out], axis=-1) * 255.0
        return np.clip(rgb, 0, 255)

    y, x = np.mgrid[0:size, 0:size].astype(np.float32)

    # 1. Brushed Anodized Gunmetal (anisotropic fine horizontal tool marks + subtle panel seams)
    grain = rng.normal(0.0, 0.08, (size, size)).astype(np.float32)
    streaks = np.sin(y * 1.45 + np.roll(grain, 3, axis=1) * 2.0) * 0.16
    fine_brush = np.mean([np.roll(grain, s, axis=1) for s in range(-4, 5)], axis=0) * 1.35
    seams = ((np.abs((x % 64) - 32) < 1.3) | (np.abs((y % 64) - 32) < 1.3)).astype(np.float32) * -0.25
    metal_h = 0.55 + streaks * 0.18 + fine_brush * 0.35 + seams * 0.4
    metal_alb = np.clip(np.stack([
        (0.76 + 0.18 * (metal_h - 0.5)) * 255.0,
        (0.79 + 0.18 * (metal_h - 0.5)) * 255.0,
        (0.84 + 0.18 * (metal_h - 0.5)) * 255.0,
    ], axis=-1), 0, 255)
    metal_nrm = height_to_normal(metal_h, 2.4)
    # ORM: R=AO, G=Roughness, B=Metallic mask
    metal_orm = np.clip(np.stack([
        (0.92 + 0.08 * seams) * 255.0,
        np.clip(0.38 - 0.12 * fine_brush - 0.15 * seams, 0.18, 0.72) * 255.0,
        np.clip(0.92 + 0.06 * fine_brush, 0.75, 1.0) * 255.0,
    ], axis=-1), 0, 255)

    # 2. Stippled Tactical Polymer (knurled micro-diamond grip texture)
    diag_a = np.abs(np.sin((x + y) * 0.55))
    diag_b = np.abs(np.sin((x - y) * 0.55))
    knurl = (diag_a * diag_b) ** 0.8
    poly_noise = rng.normal(0.0, 0.04, (size, size)).astype(np.float32)
    poly_h = 0.45 + knurl * 0.42 + poly_noise
    poly_alb = np.clip(np.stack([
        (0.74 + 0.18 * (poly_h - 0.5)) * 255.0,
        (0.75 + 0.18 * (poly_h - 0.5)) * 255.0,
        (0.78 + 0.18 * (poly_h - 0.5)) * 255.0,
    ], axis=-1), 0, 255)
    poly_nrm = height_to_normal(poly_h, 3.8)
    poly_orm = np.clip(np.stack([
        (0.78 + 0.22 * knurl) * 255.0,
        np.clip(0.80 - 0.14 * knurl, 0.52, 0.96) * 255.0,
        np.full((size, size), 18.0, dtype=np.float32),
    ], axis=-1), 0, 255)

    # 3. Satin Wood Furniture (organic directional wood fibers)
    warp = np.sin(y * 0.08) * 6.0 + fine_brush * 12.0
    rings = np.sin((x * 0.18 + warp) * 0.65) * 0.5 + 0.5
    wood_h = 0.5 + (rings - 0.5) * 0.35 + poly_noise * 0.5
    wood_alb = np.clip(np.stack([
        (0.78 + 0.22 * rings) * 255.0,
        (0.68 + 0.20 * rings) * 255.0,
        (0.56 + 0.16 * rings) * 255.0,
    ], axis=-1), 0, 255)
    wood_nrm = height_to_normal(wood_h, 1.8)
    wood_orm = np.clip(np.stack([
        (0.86 + 0.14 * rings) * 255.0,
        np.clip(0.56 + 0.16 * (1.0 - rings), 0.38, 0.85) * 255.0,
        np.full((size, size), 8.0, dtype=np.float32),
    ], axis=-1), 0, 255)

    # 4. Optic Anti-Reflective Coated Glass (sapphire radial gradient + center tritium pip)
    nx = (x - size * 0.5) / (size * 0.5)
    ny = (y - size * 0.5) / (size * 0.5)
    rad = np.sqrt(nx * nx + ny * ny)
    coating = np.clip(1.0 - rad * 0.55, 0.2, 1.0)
    reticle = np.exp(-(rad * rad) / 0.0025)
    lens_alb = np.clip(np.stack([
        (0.16 + 0.18 * (1.0 - coating) + 0.80 * reticle) * 255.0,
        (0.52 + 0.30 * coating + 0.48 * reticle) * 255.0,
        (0.76 + 0.22 * coating) * 255.0,
    ], axis=-1), 0, 255)
    lens_orm = np.clip(np.stack([
        np.full((size, size), 255.0, dtype=np.float32),
        np.full((size, size), 32.0, dtype=np.float32),
        np.full((size, size), 96.0, dtype=np.float32),
    ], axis=-1), 0, 255)

    return {
        "metal_alb": encode_png(metal_alb),
        "metal_nrm": encode_png(metal_nrm),
        "metal_orm": encode_png(metal_orm),
        "poly_alb": encode_png(poly_alb),
        "poly_nrm": encode_png(poly_nrm),
        "poly_orm": encode_png(poly_orm),
        "wood_alb": encode_png(wood_alb),
        "wood_nrm": encode_png(wood_nrm),
        "wood_orm": encode_png(wood_orm),
        "lens_alb": encode_png(lens_alb),
        "lens_orm": encode_png(lens_orm),
    }


def read_accessor(gltf: dict, bin_bytes: bytes, acc_idx: int) -> np.ndarray:
    acc = gltf["accessors"][acc_idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    offset = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    count = acc["count"]
    ctype = acc["componentType"]
    atype = acc["type"]
    comps = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[atype]
    dtype = {5126: np.float32, 5123: np.uint16, 5125: np.uint32}[ctype]
    stride = bv.get("byteStride", comps * np.dtype(dtype).itemsize)
    if stride == comps * np.dtype(dtype).itemsize:
        arr = np.frombuffer(bin_bytes, dtype=dtype, count=count * comps, offset=offset)
        return arr.reshape((count, comps)).copy()
    out = np.zeros((count, comps), dtype=dtype)
    item_bytes = comps * np.dtype(dtype).itemsize
    for i in range(count):
        s = offset + i * stride
        out[i] = np.frombuffer(bin_bytes[s : s + item_bytes], dtype=dtype)
    return out


def compute_triplanar_uv(pos: np.ndarray, nrm: np.ndarray, uv_scale: float) -> np.ndarray:
    an = np.abs(nrm)
    uv = np.zeros((len(pos), 2), dtype=np.float32)
    mask_x = (an[:, 0] >= an[:, 1]) & (an[:, 0] >= an[:, 2])
    mask_y = (~mask_x) & (an[:, 1] >= an[:, 2])
    mask_z = ~(mask_x | mask_y)

    uv[mask_x, 0] = pos[mask_x, 2]
    uv[mask_x, 1] = pos[mask_x, 1]
    uv[mask_y, 0] = pos[mask_y, 0]
    uv[mask_y, 1] = pos[mask_y, 2]
    uv[mask_z, 0] = pos[mask_z, 0]
    uv[mask_z, 1] = pos[mask_z, 1]
    return (uv * uv_scale).astype(np.float32)


def classify_material(orig_mat: dict, filename: str, mat_idx: int) -> str:
    pbr = orig_mat.get("pbrMetallicRoughness", {})
    c = pbr.get("baseColorFactor", [0.1, 0.1, 0.1, 1.0])
    r, g, b = float(c[0]), float(c[1]), float(c[2])
    # Warm brown hues in Kenney models indicate walnut/wood grip or stock
    if r > 0.06 and r > b * 1.45:
        return "wood"
    # Scope glass lens (bright cyan/blue or explicit 2nd/3rd material in scope-*)
    if "scope" in filename and ((b > r * 1.15 and mat_idx > 0) or (r > 0.08 and g > 0.08 and b > 0.08)):
        return "lens"
    if "bayonet" in filename and r > 0.14:
        return "steel_bright"
    # Very dark/low-tint parts look best with stippled tactical polymer vs brushed dark steel
    if max(r, g, b) <= 0.032:
        return "poly"
    return "metal"


def upgrade_glb(glb_path: Path, tex_blobs: dict[str, bytes]) -> None:
    raw = glb_path.read_bytes()
    magic, version, _ = struct.unpack("<III", raw[:12])
    if magic != 0x46546C67 or version != 2:
        return

    json_len, json_type = struct.unpack("<II", raw[12:20])
    assert json_type == 0x4E4F534A
    gltf = json.loads(raw[20 : 20 + json_len].decode("utf-8"))

    # Already upgraded to v2? Skip redundant rewrite.
    # If upgraded by v1 earlier, invert v1's over-bright lift before applying v2 calibration!
    gen = gltf.get("asset", {}).get("generator", "")
    if gen == "ironline-pbr-weapon-upgrade-v2":
        return
    was_v1 = (gen == "ironline-pbr-weapon-upgrade-v1")

    bin_off = 20 + json_len
    bin_len, bin_type = struct.unpack("<II", raw[bin_off : bin_off + 8])
    assert bin_type == 0x004E4942
    old_bin = raw[bin_off + 8 : bin_off + 8 + bin_len]

    # Compute overall bounds for uniform triplanar UV scaling
    all_min = np.array([1e9, 1e9, 1e9], dtype=np.float32)
    all_max = np.array([-1e9, -1e9, -1e9], dtype=np.float32)
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            if "POSITION" in prim.get("attributes", {}):
                pos = read_accessor(gltf, old_bin, prim["attributes"]["POSITION"])
                all_min = np.minimum(all_min, pos.min(axis=0))
                all_max = np.maximum(all_max, pos.max(axis=0))
    span = float(np.max(all_max - all_min)) if np.all(all_max > all_min) else 0.5
    uv_scale = 2.6 / max(span, 0.05)

    bin_chunks = [old_bin + b"\x00" * ((4 - (len(old_bin) % 4)) % 4)]
    buffer_views = gltf.setdefault("bufferViews", [])
    accessors = gltf.setdefault("accessors", [])

    def append_bin(payload: bytes, target=None) -> int:
        offset = sum(len(c) for c in bin_chunks)
        pad = (4 - (len(payload) % 4)) % 4
        bin_chunks.append(payload + (b"\x00" * pad))
        bv = {"buffer": 0, "byteOffset": offset, "byteLength": len(payload)}
        if target is not None:
            bv["target"] = target
        idx = len(buffer_views)
        buffer_views.append(bv)
        return idx

    # Inject missing TEXCOORD_0 on every primitive cleanly
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            attrs = prim.setdefault("attributes", {})
            if "TEXCOORD_0" in attrs or "POSITION" not in attrs:
                continue
            pos = read_accessor(gltf, old_bin, attrs["POSITION"])
            if "NORMAL" in attrs:
                nrm = read_accessor(gltf, old_bin, attrs["NORMAL"])
            else:
                nrm = np.tile(np.array([[0.0, 1.0, 0.0]], dtype=np.float32), (len(pos), 1))
            uv = compute_triplanar_uv(pos, nrm, uv_scale)
            bv_uv = append_bin(uv.tobytes(), 34962)
            acc_idx = len(accessors)
            accessors.append({
                "bufferView": bv_uv,
                "componentType": 5126,
                "count": len(uv),
                "type": "VEC2",
            })
            attrs["TEXCOORD_0"] = acc_idx

    # Embed needed PBR textures once per GLB
    images = gltf.setdefault("images", [])
    textures = gltf.setdefault("textures", [])
    samplers = gltf.setdefault("samplers", [])
    if not samplers:
        samplers.append({"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497})
    tex_cache: dict[str, int] = {}

    def get_tex(key: str) -> int:
        if key in tex_cache:
            return tex_cache[key]
        for existing_img_idx, existing_img in enumerate(images):
            if existing_img.get("name") == key:
                for existing_tex_idx, existing_tex in enumerate(textures):
                    if existing_tex.get("source") == existing_img_idx:
                        tex_cache[key] = existing_tex_idx
                        return existing_tex_idx
        bv_img = append_bin(tex_blobs[key])
        img_idx = len(images)
        images.append({"bufferView": bv_img, "mimeType": "image/png", "name": key})
        tex_idx = len(textures)
        textures.append({"sampler": 0, "source": img_idx})
        tex_cache[key] = tex_idx
        return tex_idx

    mats = gltf.get("materials", [])
    for idx_m, m in enumerate(mats):
        pbr = m.setdefault("pbrMetallicRoughness", {})
        c = list(pbr.get("baseColorFactor", [0.16, 0.17, 0.19, 1.0]))
        if was_v1:
            # Recover approximate original Kenney linear factor before v1's +3.1x lift
            if abs(c[0] - 0.54) < 0.02 and abs(c[1] - 0.34) < 0.02:
                c = [0.16, 0.09, 0.04, 1.0]
            elif abs(c[0] - 0.76) < 0.02 and abs(c[2] - 0.84) < 0.02:
                c = [0.30, 0.32, 0.34, 1.0]
            elif abs(c[0] - 0.22) < 0.02 and abs(c[2] - 0.85) < 0.02:
                c = [0.05, 0.12, 0.22, 1.0]
            elif abs(c[0] - 0.11) < 0.02 and abs(c[1] - 0.12) < 0.02:
                c = [0.02, 0.02, 0.02, 1.0]
            else:
                c = [max(0.025, (float(c[i]) - 0.06) / 3.1) for i in range(3)] + [1.0]
            pbr["baseColorFactor"] = c

        kind = classify_material(m, glb_path.name.lower(), idx_m)
        if kind == "lens":
            pbr["baseColorFactor"] = [0.16, 0.44, 0.78, 1.0]
            pbr["metallicFactor"] = 0.28
            pbr["roughnessFactor"] = 0.12
            pbr["baseColorTexture"] = {"index": get_tex("lens_alb")}
            pbr["metallicRoughnessTexture"] = {"index": get_tex("lens_orm")}
        elif kind == "wood":
            pbr["baseColorFactor"] = [0.36, 0.21, 0.11, 1.0]
            pbr["metallicFactor"] = 0.04
            pbr["roughnessFactor"] = 0.58
            pbr["baseColorTexture"] = {"index": get_tex("wood_alb")}
            pbr["metallicRoughnessTexture"] = {"index": get_tex("wood_orm")}
            m["normalTexture"] = {"index": get_tex("wood_nrm")}
            m["occlusionTexture"] = {"index": get_tex("wood_orm")}
        elif kind == "steel_bright":
            pbr["baseColorFactor"] = [0.64, 0.68, 0.72, 1.0]
            pbr["metallicFactor"] = 0.90
            pbr["roughnessFactor"] = 0.24
            pbr["baseColorTexture"] = {"index": get_tex("metal_alb")}
            pbr["metallicRoughnessTexture"] = {"index": get_tex("metal_orm")}
            m["normalTexture"] = {"index": get_tex("metal_nrm")}
            m["occlusionTexture"] = {"index": get_tex("metal_orm")}
        elif kind == "poly":
            # Deep charcoal stippled tactical polymer with crisp normal/spec modulation
            pbr["baseColorFactor"] = [0.042, 0.044, 0.048, 1.0]
            pbr["metallicFactor"] = 0.06
            pbr["roughnessFactor"] = 0.74
            pbr["baseColorTexture"] = {"index": get_tex("poly_alb")}
            pbr["metallicRoughnessTexture"] = {"index": get_tex("poly_orm")}
            m["normalTexture"] = {"index": get_tex("poly_nrm")}
            m["occlusionTexture"] = {"index": get_tex("poly_orm")}
        else:
            # Dark anodized / parkerized gunmetal (readable metallic shading without chalky grey)
            lift = [min(0.42, max(0.068, float(c[0]) * 1.75 + 0.025)),
                    min(0.42, max(0.072, float(c[1]) * 1.75 + 0.026)),
                    min(0.44, max(0.078, float(c[2]) * 1.75 + 0.028)), 1.0]
            pbr["baseColorFactor"] = lift
            pbr["metallicFactor"] = 0.76
            pbr["roughnessFactor"] = 0.36
            pbr["baseColorTexture"] = {"index": get_tex("metal_alb")}
            pbr["metallicRoughnessTexture"] = {"index": get_tex("metal_orm")}
            m["normalTexture"] = {"index": get_tex("metal_nrm")}
            m["occlusionTexture"] = {"index": get_tex("metal_orm")}

    gltf["asset"]["generator"] = "ironline-pbr-weapon-upgrade-v2"
    new_bin = b"".join(bin_chunks)
    gltf["buffers"][0]["byteLength"] = len(new_bin)

    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    json_pad = (4 - (len(json_bytes) % 4)) % 4
    json_chunk = json_bytes + (b" " * json_pad)
    total_len = 12 + 8 + len(json_chunk) + 8 + len(new_bin)

    out = bytearray()
    out.extend(struct.pack("<III", 0x46546C67, 2, total_len))
    out.extend(struct.pack("<II", len(json_chunk), 0x4E4F534A))
    out.extend(json_chunk)
    out.extend(struct.pack("<II", len(new_bin), 0x004E4942))
    out.extend(new_bin)
    glb_path.write_bytes(bytes(out))
    print(f"Upgraded {glb_path.name}: {len(new_bin) // 1024} KB ({len(mats)} PBR mats)")


def main() -> None:
    weapons_dir = Path(__file__).resolve().parents[2] / "assets" / "models" / "weapons"
    tex_blobs = make_pbr_textures()
    targets = sorted(weapons_dir.glob("*.glb"))
    for p in targets:
        if p.name.startswith("grenade_"):
            continue
        upgrade_glb(p, tex_blobs)


if __name__ == "__main__":
    main()
