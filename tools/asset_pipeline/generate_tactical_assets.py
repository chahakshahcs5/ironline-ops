#!/usr/bin/env python3
"""
Generates detailed multi-part procedural GLB 2.0 tactical assets in assets/models/:
  - tactical_c4.glb
  - tactical_riot_shield.glb
  - tactical_flag.glb
  - tactical_bomb_case.glb
  - tactical_supply_drop.glb
  - tactical_drone.glb
"""

import json
import math
import struct
import zlib
from pathlib import Path


def make_png_rgba(width: int, height: int, pixels: bytes) -> bytes:
    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    raw_rows = bytearray()
    stride = width * 4
    for y in range(height):
        raw_rows.append(0)
        raw_rows.extend(pixels[y * stride:(y + 1) * stride])

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), level=6)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", idat)
        + chunk(b"IEND", b"")
    )


def build_panel_texture(base_rgb, accent_rgb, hazard=False, size=128) -> bytes:
    buf = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            u = x / size
            v = y / size
            idx = (y * size + x) * 4
            grain = int(7 * math.sin(y * 0.7) + 4 * math.cos(x * 0.45))
            r, g, b = base_rgb[0] + grain, base_rgb[1] + grain, base_rgb[2] + grain
            if u < 0.08 or u > 0.92 or v < 0.08 or v > 0.92:
                r, g, b = accent_rgb
            elif hazard and (0.08 <= u < 0.14 or 0.86 < u <= 0.92):
                stripe = ((x + y) // 10) % 2
                r, g, b = (220, 165, 32) if stripe == 0 else (30, 34, 40)
            buf[idx + 0] = max(0, min(255, r))
            buf[idx + 1] = max(0, min(255, g))
            buf[idx + 2] = max(0, min(255, b))
            buf[idx + 3] = 255
    return make_png_rgba(size, size, bytes(buf))


def make_box(sx, sy, sz, offset=(0.0, 0.0, 0.0), uv_scale=1.0):
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    ox, oy, oz = offset
    faces = [
        ((0, 0, 1),  [(-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)]),
        ((0, 0, -1), [(hx, -hy, -hz), (-hx, -hy, -hz), (-hx, hy, -hz), (hx, hy, -hz)]),
        ((1, 0, 0),  [(hx, -hy, hz), (hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz)]),
        ((-1, 0, 0), [(-hx, -hy, -hz), (-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz)]),
        ((0, 1, 0),  [(-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz), (-hx, hy, -hz)]),
        ((0, -1, 0), [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz), (-hx, -hy, hz)]),
    ]
    uvs = [(0.0, uv_scale), (uv_scale, uv_scale), (uv_scale, 0.0), (0.0, 0.0)]
    pos, nrm, uv, idx = [], [], [], []
    for f_idx, (n, corners) in enumerate(faces):
        base = f_idx * 4
        for c_idx, c in enumerate(corners):
            pos.append((c[0] + ox, c[1] + oy, c[2] + oz))
            nrm.append(n)
            uv.append(uvs[c_idx])
        idx.extend([base + 0, base + 1, base + 2, base + 0, base + 2, base + 3])
    return pos, nrm, uv, idx


def make_cylinder(radius, height, segs=12, offset=(0.0, 0.0, 0.0)):
    ox, oy, oz = offset
    hy = height * 0.5
    pos, nrm, uv, idx = [], [], [], []
    for i in range(segs + 1):
        u = i / segs
        ang = u * 2.0 * math.pi
        cx, cz = math.cos(ang), math.sin(ang)
        pos.append((ox + cx * radius, oy - hy, oz + cz * radius))
        nrm.append((cx, 0.0, cz))
        uv.append((u, 0.0))
        pos.append((ox + cx * radius, oy + hy, oz + cz * radius))
        nrm.append((cx, 0.0, cz))
        uv.append((u, 1.0))
    for i in range(segs):
        b = i * 2
        idx.extend([b, b + 2, b + 1, b + 1, b + 2, b + 3])
    top_c = len(pos)
    pos.append((ox, oy + hy, oz))
    nrm.append((0.0, 1.0, 0.0))
    uv.append((0.5, 0.5))
    bot_c = len(pos)
    pos.append((ox, oy - hy, oz))
    nrm.append((0.0, -1.0, 0.0))
    uv.append((0.5, 0.5))
    for i in range(segs):
        b = i * 2
        idx.extend([top_c, b + 3, b + 1])
        idx.extend([bot_c, b + 0, b + 2])
    return pos, nrm, uv, idx


def merge_parts(parts):
    pos, nrm, uv, idx = [], [], [], []
    for p_pos, p_nrm, p_uv, p_idx in parts:
        base = len(pos)
        pos.extend(p_pos)
        nrm.extend(p_nrm)
        uv.extend(p_uv)
        idx.extend([i + base for i in p_idx])
    return pos, nrm, uv, idx


def write_glb(out_path: Path, parts_with_mats, materials, textures_png):
    """
    parts_with_mats: list of (name, (pos, nrm, uv, idx), mat_index, translation)
    materials: list of dicts {name, baseColorFactor, metallicFactor, roughnessFactor, texIndex (optional)}
    """
    bin_chunks = []
    buffer_views = []
    accessors = []
    meshes = []
    nodes = []

    def append_view(raw: bytes, target=None) -> int:
        offset = sum(len(c) for c in bin_chunks)
        pad = (4 - (len(raw) % 4)) % 4
        bin_chunks.append(raw + (b"\x00" * pad))
        bv = {"buffer": 0, "byteOffset": offset, "byteLength": len(raw)}
        if target is not None:
            bv["target"] = target
        i = len(buffer_views)
        buffer_views.append(bv)
        return i

    for part_idx, (name, (pos, nrm, uv, idx), mat_idx, trans) in enumerate(parts_with_mats):
        pb = b"".join(struct.pack("<fff", *p) for p in pos)
        nb = b"".join(struct.pack("<fff", *n) for n in nrm)
        ub = b"".join(struct.pack("<ff", *t) for t in uv)
        ib = b"".join(struct.pack("<H", i) for i in idx)

        xs = [p[0] for p in pos]
        ys = [p[1] for p in pos]
        zs = [p[2] for p in pos]
        p_min = [min(xs), min(ys), min(zs)]
        p_max = [max(xs), max(ys), max(zs)]

        bv_p = append_view(pb, 34962)
        bv_n = append_view(nb, 34962)
        bv_u = append_view(ub, 34962)
        bv_i = append_view(ib, 34963)

        acc_base = len(accessors)
        accessors.extend([
            {"bufferView": bv_p, "componentType": 5126, "count": len(pos), "type": "VEC3", "min": p_min, "max": p_max},
            {"bufferView": bv_n, "componentType": 5126, "count": len(nrm), "type": "VEC3"},
            {"bufferView": bv_u, "componentType": 5126, "count": len(uv), "type": "VEC2"},
            {"bufferView": bv_i, "componentType": 5123, "count": len(idx), "type": "SCALAR"},
        ])

        meshes.append({
            "name": name,
            "primitives": [{
                "attributes": {"POSITION": acc_base, "NORMAL": acc_base + 1, "TEXCOORD_0": acc_base + 2},
                "indices": acc_base + 3,
                "material": mat_idx,
            }],
        })
        node = {"name": name, "mesh": part_idx}
        if trans != (0.0, 0.0, 0.0):
            node["translation"] = list(trans)
        nodes.append(node)

    images = []
    textures = []
    for t_idx, png_bytes in enumerate(textures_png):
        bv_img = append_view(png_bytes)
        images.append({"bufferView": bv_img, "mimeType": "image/png"})
        textures.append({"sampler": 0, "source": t_idx})

    gltf_mats = []
    for m in materials:
        pbr = {
            "baseColorFactor": m.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0]),
            "metallicFactor": m.get("metallicFactor", 0.2),
            "roughnessFactor": m.get("roughnessFactor", 0.6),
        }
        if "texIndex" in m and m["texIndex"] is not None:
            pbr["baseColorTexture"] = {"index": m["texIndex"]}
        gltf_mats.append({"name": m["name"], "pbrMetallicRoughness": pbr})

    bin_blob = b"".join(bin_chunks)
    gltf = {
        "asset": {"version": "2.0", "generator": "cross-platform-fps-tactical-assets"},
        "scene": 0,
        "scenes": [{"name": "Asset", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": gltf_mats,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_blob)}],
    }
    if textures:
        gltf["samplers"] = [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}]
        gltf["images"] = images
        gltf["textures"] = textures

    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    json_pad = (4 - (len(json_bytes) % 4)) % 4
    json_bytes += b" " * json_pad
    bin_pad = (4 - (len(bin_blob) % 4)) % 4
    bin_blob += b"\x00" * bin_pad

    total_len = 12 + 8 + len(json_bytes) + 8 + len(bin_blob)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total_len))
        f.write(struct.pack("<II", len(json_bytes), 0x4E4F534A))
        f.write(json_bytes)
        f.write(struct.pack("<II", len(bin_blob), 0x004E4942))
        f.write(bin_blob)


def build_c4(out_dir: Path):
    tex = build_panel_texture((72, 82, 58), (34, 38, 42), hazard=False)
    parts = [
        ("C4Block", make_box(0.28, 0.10, 0.18), 0, (0.0, 0.0, 0.0)),
        ("Straps", merge_parts([make_box(0.03, 0.11, 0.19, (-0.08, 0.0, 0.0)),
                                make_box(0.03, 0.11, 0.19, (0.08, 0.0, 0.0))]), 1, (0.0, 0.0, 0.0)),
        ("DetonatorPad", make_box(0.11, 0.03, 0.09), 1, (0.0, 0.06, 0.0)),
        ("Antenna", make_cylinder(0.008, 0.11, 8), 1, (0.09, 0.09, -0.05)),
        ("LedBeacon", make_box(0.028, 0.022, 0.028), 2, (0.0, 0.078, 0.02)),
    ]
    mats = [
        {"name": "PackOlive", "baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.05, "roughnessFactor": 0.85, "texIndex": 0},
        {"name": "HardwareDark", "baseColorFactor": [0.16, 0.18, 0.22, 1.0], "metallicFactor": 0.72, "roughnessFactor": 0.35},
        {"name": "LedRed", "baseColorFactor": [1.0, 0.15, 0.12, 1.0], "metallicFactor": 0.1, "roughnessFactor": 0.2},
    ]
    write_glb(out_dir / "tactical_c4.glb", parts, mats, [tex])


def build_riot_shield(out_dir: Path):
    tex = build_panel_texture((44, 52, 64), (24, 28, 34), hazard=True)
    parts = [
        ("ShieldPlate", merge_parts([
            make_box(0.56, 0.46, 0.045, (0.0, -0.32, 0.0)),
            make_box(0.56, 0.28, 0.045, (0.0, 0.36, 0.0)),
            make_box(0.11, 0.32, 0.045, (-0.225, 0.06, 0.0)),
            make_box(0.11, 0.32, 0.045, (0.225, 0.06, 0.0)),
        ]), 0, (0.0, 0.0, 0.0)),
        ("ArmorViewport", make_box(0.34, 0.20, 0.026), 1, (0.0, 0.12, 0.0)),
        ("ViewportFrame", merge_parts([
            make_box(0.38, 0.03, 0.06, (0.0, 0.23, 0.0)),
            make_box(0.38, 0.03, 0.06, (0.0, 0.01, 0.0)),
        ]), 2, (0.0, 0.0, 0.0)),
        ("HandleBar", make_box(0.24, 0.035, 0.09), 2, (0.0, -0.05, 0.06)),
    ]
    mats = [
        {"name": "BallisticComposite", "baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.35, "roughnessFactor": 0.55, "texIndex": 0},
        {"name": "ArmoredGlass", "baseColorFactor": [0.35, 0.62, 0.78, 0.85], "metallicFactor": 0.1, "roughnessFactor": 0.12},
        {"name": "SteelTrim", "baseColorFactor": [0.22, 0.25, 0.30, 1.0], "metallicFactor": 0.85, "roughnessFactor": 0.32},
    ]
    write_glb(out_dir / "tactical_riot_shield.glb", parts, mats, [tex])


def build_flag(out_dir: Path):
    parts = [
        ("BasePedestal", make_cylinder(0.26, 0.09, 14), 0, (0.0, 0.045, 0.0)),
        ("FlagPole", make_cylinder(0.032, 2.15, 10), 0, (0.0, 1.075, 0.0)),
        ("FinialOrb", make_box(0.11, 0.11, 0.11), 1, (0.0, 2.20, 0.0)),
        ("FlagBanner", merge_parts([
            make_box(0.45, 0.54, 0.025, (0.24, 1.82, 0.0)),
            make_box(0.42, 0.50, 0.025, (0.64, 1.80, 0.04)),
        ]), 2, (0.0, 0.0, 0.0)),
    ]
    mats = [
        {"name": "PoleMetal", "baseColorFactor": [0.72, 0.76, 0.82, 1.0], "metallicFactor": 0.88, "roughnessFactor": 0.26},
        {"name": "GoldFinial", "baseColorFactor": [0.96, 0.75, 0.22, 1.0], "metallicFactor": 0.90, "roughnessFactor": 0.22},
        {"name": "BannerCloth", "baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.05, "roughnessFactor": 0.82},
    ]
    write_glb(out_dir / "tactical_flag.glb", parts, mats, [])


def build_bomb_case(out_dir: Path):
    tex = build_panel_texture((48, 54, 62), (26, 30, 36), hazard=True)
    parts = [
        ("LowerCase", make_box(0.46, 0.12, 0.34), 0, (0.0, 0.06, 0.0)),
        ("UpperLid", make_box(0.46, 0.06, 0.34), 0, (0.0, 0.15, 0.0)),
        ("LatchTrim", merge_parts([
            make_box(0.06, 0.05, 0.03, (-0.14, 0.12, 0.175)),
            make_box(0.06, 0.05, 0.03, (0.14, 0.12, 0.175)),
            make_box(0.18, 0.03, 0.05, (0.0, 0.10, 0.19)),
        ]), 1, (0.0, 0.0, 0.0)),
        ("ArmBeacon", make_box(0.10, 0.03, 0.08), 2, (0.0, 0.19, 0.0)),
    ]
    mats = [
        {"name": "PelicanBody", "baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.25, "roughnessFactor": 0.55, "texIndex": 0},
        {"name": "CaseSteel", "baseColorFactor": [0.60, 0.64, 0.70, 1.0], "metallicFactor": 0.85, "roughnessFactor": 0.30},
        {"name": "ArmedBeacon", "baseColorFactor": [1.0, 0.22, 0.14, 1.0], "metallicFactor": 0.1, "roughnessFactor": 0.2},
    ]
    write_glb(out_dir / "tactical_bomb_case.glb", parts, mats, [tex])


def build_supply_drop(out_dir: Path):
    tex = build_panel_texture((62, 78, 56), (40, 48, 36), hazard=True)
    parts = [
        ("DropBody", make_box(1.05, 0.74, 0.85), 0, (0.0, 0.37, 0.0)),
        ("ReinforcedFrame", merge_parts([
            make_box(1.12, 0.10, 0.92, (0.0, 0.72, 0.0)),
            make_box(1.12, 0.10, 0.92, (0.0, 0.05, 0.0)),
            make_box(0.14, 0.76, 0.90, (-0.32, 0.38, 0.0)),
            make_box(0.14, 0.76, 0.90, (0.32, 0.38, 0.0)),
        ]), 1, (0.0, 0.0, 0.0)),
        ("SignalStrobe", make_cylinder(0.06, 0.08, 10), 2, (0.0, 0.80, 0.0)),
    ]
    mats = [
        {"name": "CrateOlive", "baseColorFactor": [1.0, 1.0, 1.0, 1.0], "metallicFactor": 0.20, "roughnessFactor": 0.65, "texIndex": 0},
        {"name": "Bumpers", "baseColorFactor": [0.18, 0.20, 0.24, 1.0], "metallicFactor": 0.68, "roughnessFactor": 0.42},
        {"name": "StrobeCyan", "baseColorFactor": [0.24, 0.85, 1.0, 1.0], "metallicFactor": 0.1, "roughnessFactor": 0.2},
    ]
    write_glb(out_dir / "tactical_supply_drop.glb", parts, mats, [tex])


def build_uav_drone(out_dir: Path):
    parts = [
        ("Fuselage", make_box(0.42, 0.12, 0.64), 0, (0.0, 0.0, 0.0)),
        ("OpticGimbal", make_cylinder(0.08, 0.10, 12), 1, (0.0, -0.09, -0.18)),
        ("RotorArms", merge_parts([
            make_box(0.95, 0.04, 0.06, (0.0, 0.02, 0.28)),
            make_box(0.95, 0.04, 0.06, (0.0, 0.02, -0.28)),
        ]), 0, (0.0, 0.0, 0.0)),
        ("RotorDiscs", merge_parts([
            make_cylinder(0.22, 0.015, 14, (-0.46, 0.06, 0.28)),
            make_cylinder(0.22, 0.015, 14, (0.46, 0.06, 0.28)),
            make_cylinder(0.22, 0.015, 14, (-0.46, 0.06, -0.28)),
            make_cylinder(0.22, 0.015, 14, (0.46, 0.06, -0.28)),
        ]), 2, (0.0, 0.0, 0.0)),
        ("NavStrobe", make_box(0.06, 0.04, 0.06), 3, (0.0, 0.08, 0.22)),
    ]
    mats = [
        {"name": "CarbonHull", "baseColorFactor": [0.16, 0.18, 0.22, 1.0], "metallicFactor": 0.65, "roughnessFactor": 0.35},
        {"name": "SensorLens", "baseColorFactor": [0.10, 0.35, 0.55, 1.0], "metallicFactor": 0.90, "roughnessFactor": 0.15},
        {"name": "RotorBlur", "baseColorFactor": [0.65, 0.72, 0.80, 0.75], "metallicFactor": 0.40, "roughnessFactor": 0.45},
        {"name": "NavCyan", "baseColorFactor": [0.22, 0.90, 1.0, 1.0], "metallicFactor": 0.1, "roughnessFactor": 0.2},
    ]
    write_glb(out_dir / "tactical_drone.glb", parts, mats, [])


def main():
    out_dir = Path(__file__).resolve().parents[2] / "assets" / "models"
    build_c4(out_dir)
    build_riot_shield(out_dir)
    build_flag(out_dir)
    build_bomb_case(out_dir)
    build_supply_drop(out_dir)
    build_uav_drone(out_dir)
    print(f"Generated 6 tactical GLB models in {out_dir}")


if __name__ == "__main__":
    main()
