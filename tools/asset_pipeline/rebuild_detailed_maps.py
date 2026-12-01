#!/usr/bin/env python3
"""
Upgrades all 5 tactical arenas (training_compound, urban_courtyard, cargo_depot,
industrial_foundry, desert_outpost) into rich, multi-layered, ground-anchored
architectural combat arenas with:
  - Multi-zone flooring (perimeter roadways, plaza aprons, team base pads, curbs)
  - Architectural walls (buttress pilasters, recessed bays, coping caps, corner bastions)
  - Tactical cover structures (framed containers, stepped bunkers, guard arches, overhead gantries)
  - World-scale tiled Poly Haven 1K PBR textures (albedo + normal + ARM)
Preserves existing MapConfig JSON bounds, spawns, waypoints, and objectives.
"""

import json
import struct
from pathlib import Path


def make_metric_box(sx: float, sy: float, sz: float, tile_meters: float = 3.0):
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    inv = 1.0 / max(0.5, tile_meters)
    faces = [
        ((0, 0, 1),  [(-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)], sx * inv, sy * inv),
        ((0, 0, -1), [(hx, -hy, -hz), (-hx, -hy, -hz), (-hx, hy, -hz), (hx, hy, -hz)], sx * inv, sy * inv),
        ((1, 0, 0),  [(hx, -hy, hz), (hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz)], sz * inv, sy * inv),
        ((-1, 0, 0), [(-hx, -hy, -hz), (-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz)], sz * inv, sy * inv),
        ((0, 1, 0),  [(-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz), (-hx, hy, -hz)], sx * inv, sz * inv),
        ((0, -1, 0), [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz), (-hx, -hy, hz)], sx * inv, sz * inv),
    ]
    pos, nrm, uv, idx = [], [], [], []
    for f_i, (n, corners, ux, uy) in enumerate(faces):
        base = f_i * 4
        face_uvs = [(0.0, uy), (ux, uy), (ux, 0.0), (0.0, 0.0)]
        for c_i, c in enumerate(corners):
            pos.append(c)
            nrm.append(n)
            uv.append(face_uvs[c_i])
        idx.extend([base, base + 1, base + 2, base, base + 2, base + 3])
    return pos, nrm, uv, idx


def add_perimeter(blocks: list, hx: float, hz: float, h: float, wall_mat: int, trim_mat: int) -> None:
    blocks.append(("WallN", (hx * 2.0, h, 1.0), (0.0, h * 0.5, -hz - 0.5), wall_mat))
    blocks.append(("WallS", (hx * 2.0, h, 1.0), (0.0, h * 0.5, hz + 0.5), wall_mat))
    blocks.append(("WallW", (1.0, h, hz * 2.0 + 2.0), (-hx - 0.5, h * 0.5, 0.0), wall_mat))
    blocks.append(("WallE", (1.0, h, hz * 2.0 + 2.0), (hx + 0.5, h * 0.5, 0.0), wall_mat))

    # Coping roof caps & base plinths
    blocks.append(("CapN", (hx * 2.0 + 0.6, 0.34, 1.32), (0.0, h + 0.17, -hz - 0.5), trim_mat))
    blocks.append(("CapS", (hx * 2.0 + 0.6, 0.34, 1.32), (0.0, h + 0.17, hz + 0.5), trim_mat))
    blocks.append(("CapW", (1.32, 0.34, hz * 2.0 + 2.4), (-hx - 0.5, h + 0.17, 0.0), trim_mat))
    blocks.append(("CapE", (1.32, 0.34, hz * 2.0 + 2.4), (hx + 0.5, h + 0.17, 0.0), trim_mat))

    # Continuous base curb along walls so wall-floor contact feels grounded
    blocks.append(("CurbN", (hx * 2.0, 0.24, 0.38), (0.0, 0.12, -hz + 0.16), trim_mat))
    blocks.append(("CurbS", (hx * 2.0, 0.24, 0.38), (0.0, 0.12, hz - 0.16), trim_mat))
    blocks.append(("CurbW", (0.38, 0.24, hz * 2.0), (-hx + 0.16, 0.12, 0.0), trim_mat))
    blocks.append(("CurbE", (0.38, 0.24, hz * 2.0), (hx - 0.16, 0.12, 0.0), trim_mat))

    # Recessed horizontal wall fascia & warning trim band around perimeter
    blocks.append(("BandN", (hx * 2.0, 0.22, 0.24), (0.0, h * 0.62, -hz + 0.06), trim_mat))
    blocks.append(("BandS", (hx * 2.0, 0.22, 0.24), (0.0, h * 0.62, hz - 0.06), trim_mat))
    blocks.append(("BandW", (0.24, 0.22, hz * 2.0), (-hx + 0.06, h * 0.62, 0.0), trim_mat))
    blocks.append(("BandE", (0.24, 0.22, hz * 2.0), (hx - 0.06, h * 0.62, 0.0), trim_mat))
    # Upper parapet merlons & structural crossbeam mullions for architectural silhouette
    for i in range(-3, 4):
        if i == 0:
            continue
        x = (hx * 0.24) * i
        z = (hz * 0.24) * i
        blocks.append((f"MerlonN{i+3}", (1.35, 0.55, 0.90), (x, h + 0.48, -hz - 0.45), trim_mat))
        blocks.append((f"MerlonS{i+3}", (1.35, 0.55, 0.90), (x, h + 0.48, hz + 0.45), trim_mat))
        blocks.append((f"MerlonW{i+3}", (0.90, 0.55, 1.35), (-hx - 0.45, h + 0.48, z), trim_mat))
        blocks.append((f"MerlonE{i+3}", (0.90, 0.55, 1.35), (hx + 0.45, h + 0.48, z), trim_mat))

    # Structural buttress pilasters + upper horizontal fascia rib
    for i, x in enumerate((-hx * 0.68, -hx * 0.34, 0.0, hx * 0.34, hx * 0.68)):
        blocks.append((f"PilasterN{i}", (0.85, h + 0.42, 0.48), (x, (h + 0.42) * 0.5, -hz + 0.14), trim_mat))
        blocks.append((f"PilasterS{i}", (0.85, h + 0.42, 0.48), (x, (h + 0.42) * 0.5, hz - 0.14), trim_mat))
    for i, z in enumerate((-hz * 0.68, -hz * 0.34, 0.0, hz * 0.34, hz * 0.68)):
        blocks.append((f"PilasterW{i}", (0.48, h + 0.42, 0.85), (-hx + 0.14, (h + 0.42) * 0.5, z), trim_mat))
        blocks.append((f"PilasterE{i}", (0.48, h + 0.42, 0.85), (hx - 0.14, (h + 0.42) * 0.5, z), trim_mat))

    # Corner watch-bastion towers rising slightly above perimeter wall
    for idx, (cx, cz) in enumerate(((-hx + 0.6, -hz + 0.6), (hx - 0.6, -hz + 0.6), (-hx + 0.6, hz - 0.6), (hx - 0.6, hz - 0.6))):
        blocks.append((f"CornerTower{idx}", (1.8, h + 1.15, 1.8), (cx, (h + 1.15) * 0.5, cz), trim_mat))
        blocks.append((f"CornerCap{idx}", (2.15, 0.28, 2.15), (cx, h + 1.29, cz), wall_mat))


def add_zoned_floor(blocks: list, hx: float, hz: float, base_mat: int, lane_mat: int, center_mat: int, blue_mat: int, red_mat: int) -> None:
    blocks.append(("Floor", (hx * 2.0, 0.5, hz * 2.0), (0.0, -0.25, 0.0), base_mat))
    # Flush inlaid tactical runway strip & center courtyard pad (y = 0.008 so zero step bump, crisp visual zoning)
    blocks.append(("FloorCenterPad", (hx * 0.72, 0.03, hz * 0.64), (0.0, 0.005, 0.0), center_mat))
    blocks.append(("FloorLaneW", (2.6, 0.024, hz * 1.45), (-hx * 0.64, 0.004, 0.0), lane_mat))
    blocks.append(("FloorLaneE", (2.6, 0.024, hz * 1.45), (hx * 0.64, 0.004, 0.0), lane_mat))
    # Subtle team spawn zone aprons
    blocks.append(("FloorBlueBase", (hx * 0.95, 0.026, 4.4), (0.0, 0.005, hz - 3.6), blue_mat))
    blocks.append(("FloorRedBase", (hx * 0.95, 0.026, 4.4), (0.0, 0.005, -hz + 3.6), red_mat))


def add_framed_container(blocks: list, name: str, cx: float, cz: float, sx: float, sy: float, sz: float, body_mat: int, frame_mat: int) -> None:
    blocks.append((name, (sx, sy, sz), (cx, sy * 0.5, cz), body_mat))
    px = sx * 0.5 - 0.12
    pz = sz * 0.5 - 0.12
    for idx, (ox, oz) in enumerate(((-px, -pz), (px, -pz), (-px, pz), (px, pz))):
        blocks.append((f"{name}_Post{idx}", (0.28, sy + 0.10, 0.28), (cx + ox, (sy + 0.10) * 0.5, cz + oz), frame_mat))
    blocks.append((f"{name}_Roof", (sx + 0.18, 0.18, sz + 0.18), (cx, sy + 0.09, cz), frame_mat))
    blocks.append((f"{name}_Skid", (sx + 0.14, 0.14, sz + 0.14), (cx, 0.07, cz), frame_mat))


def add_stepped_bunker(blocks: list, name: str, cx: float, cz: float, sx: float, sy: float, sz: float, wall_mat: int, trim_mat: int) -> None:
    blocks.append((f"{name}_Base", (sx + 0.48, 0.34, sz + 0.48), (cx, 0.17, cz), trim_mat))
    blocks.append((f"{name}_Core", (sx, sy, sz), (cx, sy * 0.5, cz), wall_mat))
    blocks.append((f"{name}_Cap", (sx + 0.26, 0.22, sz + 0.26), (cx, sy + 0.11, cz), trim_mat))


def add_guard_arch(blocks: list, name: str, cx: float, cz: float, sx: float, sy: float, sz: float, wall_mat: int, trim_mat: int) -> None:
    # Tall tactical wall with side wing piers, recessed mid rib, and heavy overhang cap
    blocks.append((f"{name}_Wall", (sx, sy, sz), (cx, sy * 0.5, cz), wall_mat))
    blocks.append((f"{name}_Rib", (sx + 0.18, 0.24, sz + 0.18), (cx, sy * 0.52, cz), trim_mat))
    blocks.append((f"{name}_Cap", (sx + 0.44, 0.26, sz + 0.44), (cx, sy + 0.13, cz), trim_mat))
    if sx >= sz:
        blocks.append((f"{name}_PierL", (0.78, sy + 0.32, sz + 0.52), (cx - sx * 0.5, (sy + 0.32) * 0.5, cz), trim_mat))
        blocks.append((f"{name}_PierR", (0.78, sy + 0.32, sz + 0.52), (cx + sx * 0.5, (sy + 0.32) * 0.5, cz), trim_mat))
    else:
        blocks.append((f"{name}_PierF", (sx + 0.52, sy + 0.32, 0.78), (cx, (sy + 0.32) * 0.5, cz - sz * 0.5), trim_mat))
        blocks.append((f"{name}_PierB", (sx + 0.52, sy + 0.32, 0.78), (cx, (sy + 0.32) * 0.5, cz + sz * 0.5), trim_mat))


def add_overhead_gantry(blocks: list, name: str, x: float, z: float, span_x: float, height: float, frame_mat: int) -> None:
    blocks.append((f"{name}_Beam", (span_x, 0.42, 0.65), (x, height, z), frame_mat))
    blocks.append((f"{name}_ColL", (0.45, height, 0.55), (x - span_x * 0.5 + 0.22, height * 0.5, z), frame_mat))
    blocks.append((f"{name}_ColR", (0.45, height, 0.55), (x + span_x * 0.5 - 0.22, height * 0.5, z), frame_mat))


def export_detailed_glb(glb_path: Path, blocks: list, tex_paths: list[Path], mats: list[dict]) -> None:
    bin_chunks, buffer_views, accessors, meshes, nodes = [], [], [], [], []

    def append_view(raw: bytes, target=None) -> int:
        offset = sum(len(c) for c in bin_chunks)
        pad = (4 - (len(raw) % 4)) % 4
        bin_chunks.append(raw + (b"\x00" * pad))
        bv = {"buffer": 0, "byteOffset": offset, "byteLength": len(raw)}
        if target is not None:
            bv["target"] = target
        idx = len(buffer_views)
        buffer_views.append(bv)
        return idx

    for idx_b, (name, size, center, mat_idx) in enumerate(blocks):
        pos, nrm, uv, indices = make_metric_box(*size, tile_meters=3.2)
        pb = b"".join(struct.pack("<fff", *p) for p in pos)
        nb = b"".join(struct.pack("<fff", *n) for n in nrm)
        ub = b"".join(struct.pack("<ff", *t) for t in uv)
        ib = b"".join(struct.pack("<H", i) for i in indices)

        bv_p = append_view(pb, 34962)
        bv_n = append_view(nb, 34962)
        bv_u = append_view(ub, 34962)
        bv_i = append_view(ib, 34963)

        xs = [p[0] for p in pos]
        ys = [p[1] for p in pos]
        zs = [p[2] for p in pos]
        acc_base = len(accessors)
        accessors.extend([
            {"bufferView": bv_p, "componentType": 5126, "count": len(pos), "type": "VEC3",
             "min": [min(xs), min(ys), min(zs)], "max": [max(xs), max(ys), max(zs)]},
            {"bufferView": bv_n, "componentType": 5126, "count": len(nrm), "type": "VEC3"},
            {"bufferView": bv_u, "componentType": 5126, "count": len(uv), "type": "VEC2"},
            {"bufferView": bv_i, "componentType": 5123, "count": len(indices), "type": "SCALAR"},
        ])
        meshes.append({
            "name": f"{name}Mesh",
            "primitives": [{
                "attributes": {"POSITION": acc_base, "NORMAL": acc_base + 1, "TEXCOORD_0": acc_base + 2},
                "indices": acc_base + 3,
                "material": mat_idx,
            }],
        })
        nodes.append({"name": name, "mesh": idx_b, "translation": list(center)})

    images, textures = [], []
    tex_index_cache: dict[Path, int] = {}

    def register_texture(tpath: Path) -> int:
        if tpath in tex_index_cache:
            return tex_index_cache[tpath]
        img_bytes = tpath.read_bytes()
        bv_img = append_view(img_bytes)
        mime = "image/jpeg" if tpath.suffix.lower() in (".jpg", ".jpeg") else "image/png"
        img_idx = len(images)
        images.append({"bufferView": bv_img, "mimeType": mime, "name": tpath.stem})
        tex_idx = len(textures)
        textures.append({"sampler": 0, "source": img_idx})
        tex_index_cache[tpath] = tex_idx
        return tex_idx

    for tpath in tex_paths:
        register_texture(tpath)

    enriched_mats = []
    for m in mats:
        mc = json.loads(json.dumps(m))
        pbr = mc.get("pbrMetallicRoughness", {})
        bct = pbr.get("baseColorTexture")
        if bct and bct.get("index") is not None and bct["index"] < len(tex_paths):
            diff_path = tex_paths[bct["index"]]
            nor_path = diff_path.with_name(diff_path.name.replace("_diff_", "_nor_gl_"))
            arm_path = diff_path.with_name(diff_path.name.replace("_diff_", "_arm_"))
            if nor_path.exists():
                mc["normalTexture"] = {"index": register_texture(nor_path)}
            if arm_path.exists():
                arm_idx = register_texture(arm_path)
                pbr["metallicRoughnessTexture"] = {"index": arm_idx}
                mc["occlusionTexture"] = {"index": arm_idx}
        enriched_mats.append(mc)
    mats = enriched_mats

    bin_blob = b"".join(bin_chunks)
    gltf = {
        "asset": {"version": "2.0", "generator": "ironline-ops-detailed-arenas-v2"},
        "scene": 0,
        "scenes": [{"name": glb_path.stem, "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": mats,
        "textures": textures,
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
        "images": images,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_blob)}],
    }

    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    json_pad = (4 - (len(json_bytes) % 4)) % 4
    json_chunk = json_bytes + (b" " * json_pad)
    total_len = 12 + 8 + len(json_chunk) + 8 + len(bin_blob)
    out = bytearray()
    out.extend(struct.pack("<III", 0x46546C67, 2, total_len))
    out.extend(struct.pack("<II", len(json_chunk), 0x4E4F534A))
    out.extend(json_chunk)
    out.extend(struct.pack("<II", len(bin_blob), 0x004E4942))
    out.extend(bin_blob)
    glb_path.write_bytes(bytes(out))
    print(f"Built architectural arena {glb_path.name}: {len(blocks)} components ({len(out) // 1024} KB)")


def mat(tex_idx: int, metallic: float, roughness: float, tint=None) -> dict:
    return {
        "pbrMetallicRoughness": {
            "baseColorTexture": {"index": tex_idx},
            "baseColorFactor": tint or [1.0, 1.0, 1.0, 1.0],
            "metallicFactor": metallic,
            "roughnessFactor": roughness,
        }
    }


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    models = root / "assets" / "models" / "maps"
    tex = root / "assets" / "textures" / "pbr"

    # 1. Urban Courtyard (44x44)
    courtyard_blocks = []
    add_zoned_floor(courtyard_blocks, 22.0, 22.0, 3, 0, 0, 4, 5)
    add_perimeter(courtyard_blocks, 22.0, 22.0, 5.2, 1, 3)
    add_stepped_bunker(courtyard_blocks, "PlazaMonument", 0.0, 0.0, 3.4, 1.2, 3.4, 1, 3)
    courtyard_blocks.append(("MonumentSpire", (1.2, 2.8, 1.2), (0.0, 1.4, 0.0), 1))
    add_framed_container(courtyard_blocks, "ContainerW", -12.5, -4.2, 2.6, 2.6, 7.0, 2, 3)
    add_framed_container(courtyard_blocks, "ContainerE", 12.5, 4.2, 2.6, 2.6, 7.0, 2, 3)
    add_guard_arch(courtyard_blocks, "GuardN", -5.8, -12.8, 7.8, 3.0, 1.3, 1, 3)
    add_guard_arch(courtyard_blocks, "GuardS", 5.8, 12.8, 7.8, 3.0, 1.3, 1, 3)
    add_stepped_bunker(courtyard_blocks, "BunkerNW", -14.8, -14.0, 3.0, 1.4, 1.9, 2, 3)
    add_stepped_bunker(courtyard_blocks, "BunkerSE", 14.8, 14.0, 3.0, 1.4, 1.9, 2, 3)
    add_overhead_gantry(courtyard_blocks, "GantryN", 0.0, -7.2, 10.0, 4.6, 3)
    add_overhead_gantry(courtyard_blocks, "GantryS", 0.0, 7.2, 10.0, 4.6, 3)
    export_detailed_glb(
        models / "urban_courtyard.glb",
        courtyard_blocks,
        [tex / "brick_pavement_02_diff_1k.jpg", tex / "concrete_wall_006_diff_1k.jpg", tex / "corrugated_iron_02_diff_1k.jpg", tex / "asphalt_02_diff_1k.jpg"],
        [
            mat(0, 0.04, 0.88),
            mat(1, 0.04, 0.84),
            mat(2, 0.34, 0.54),
            mat(3, 0.12, 0.78, [0.76, 0.79, 0.84, 1.0]),
            mat(3, 0.12, 0.76, [0.58, 0.72, 0.92, 1.0]),
            mat(3, 0.12, 0.76, [0.92, 0.58, 0.54, 1.0]),
        ],
    )

    # 2. Training Compound (40x40)
    tc_blocks = []
    add_zoned_floor(tc_blocks, 20.0, 20.0, 0, 1, 1, 3, 4)
    add_perimeter(tc_blocks, 20.0, 20.0, 4.4, 1, 2)
    add_stepped_bunker(tc_blocks, "CenterStronghold", 0.0, 0.0, 3.0, 2.5, 3.0, 1, 2)
    for tag, x, z in (("NW", -5.8, -4.8), ("NE", 5.8, -4.8), ("SW", -5.8, 4.8), ("SE", 5.8, 4.8)):
        add_stepped_bunker(tc_blocks, f"Cover{tag}", x, z, 3.2, 1.25, 1.15, 2, 1)
    add_guard_arch(tc_blocks, "FlankW", -11.5, 0.0, 1.3, 2.8, 7.2, 1, 2)
    add_guard_arch(tc_blocks, "FlankE", 11.5, 0.0, 1.3, 2.8, 7.2, 1, 2)
    add_framed_container(tc_blocks, "ContainerW", -15.5, 0.0, 2.4, 1.9, 4.2, 2, 0)
    add_framed_container(tc_blocks, "ContainerE", 15.5, 0.0, 2.4, 1.9, 4.2, 2, 0)
    add_stepped_bunker(tc_blocks, "BlueDefense", 0.0, 11.8, 6.0, 1.3, 1.1, 1, 3)
    add_stepped_bunker(tc_blocks, "RedDefense", 0.0, -11.8, 6.0, 1.3, 1.1, 1, 4)
    add_overhead_gantry(tc_blocks, "GantryC", 0.0, 0.0, 14.0, 4.4, 2)
    export_detailed_glb(
        models / "training_compound.glb",
        tc_blocks,
        [tex / "asphalt_02_diff_1k.jpg", tex / "concrete_wall_006_diff_1k.jpg", tex / "blue_metal_plate_diff_1k.jpg"],
        [
            mat(0, 0.06, 0.86),
            mat(1, 0.06, 0.80),
            mat(2, 0.34, 0.54),
            mat(2, 0.22, 0.52, [0.48, 0.70, 0.96, 1.0]),
            mat(2, 0.22, 0.52, [0.94, 0.48, 0.42, 1.0]),
        ],
    )

    # 3. Cargo Depot (48x48)
    cd_blocks = []
    add_zoned_floor(cd_blocks, 24.0, 24.0, 0, 2, 0, 3, 4)
    add_perimeter(cd_blocks, 24.0, 24.0, 5.5, 1, 2)
    add_framed_container(cd_blocks, "ContainerC1", -6.0, -3.5, 2.8, 2.7, 7.2, 1, 0)
    add_framed_container(cd_blocks, "ContainerC2", 6.0, 3.5, 2.8, 2.7, 7.2, 2, 0)
    add_framed_container(cd_blocks, "ContainerW1", -15.5, 6.0, 3.0, 2.6, 8.0, 2, 0)
    add_framed_container(cd_blocks, "ContainerE1", 15.5, -6.0, 3.0, 2.6, 8.0, 1, 0)
    add_stepped_bunker(cd_blocks, "BunkerN", 0.0, -13.5, 6.4, 1.45, 1.5, 1, 2)
    add_stepped_bunker(cd_blocks, "BunkerS", 0.0, 13.5, 6.4, 1.45, 1.5, 1, 2)
    add_overhead_gantry(cd_blocks, "CraneN", 0.0, -6.0, 16.0, 5.0, 2)
    add_overhead_gantry(cd_blocks, "CraneS", 0.0, 6.0, 16.0, 5.0, 2)
    export_detailed_glb(
        models / "cargo_depot.glb",
        cd_blocks,
        [tex / "asphalt_02_diff_1k.jpg", tex / "corrugated_iron_02_diff_1k.jpg", tex / "blue_metal_plate_diff_1k.jpg"],
        [
            mat(0, 0.06, 0.88),
            mat(1, 0.36, 0.50),
            mat(2, 0.34, 0.52),
            mat(2, 0.24, 0.52, [0.48, 0.70, 0.96, 1.0]),
            mat(2, 0.24, 0.52, [0.94, 0.48, 0.42, 1.0]),
        ],
    )

    # 4. Industrial Foundry (46x46)
    if_blocks = []
    add_zoned_floor(if_blocks, 23.0, 23.0, 0, 1, 2, 3, 4)
    add_perimeter(if_blocks, 23.0, 23.0, 5.5, 1, 2)
    add_stepped_bunker(if_blocks, "FurnaceCore", 0.0, 0.0, 5.2, 3.6, 5.2, 2, 1)
    for tag, x, z in (("NW", -11.5, -10.5), ("NE", 11.5, -10.5), ("SW", -11.5, 10.5), ("SE", 11.5, 10.5)):
        add_framed_container(if_blocks, f"Vat{tag}", x, z, 3.0, 2.6, 3.0, 2, 1)
    add_guard_arch(if_blocks, "ShieldW", -13.8, 0.0, 1.5, 1.8, 6.2, 1, 2)
    add_guard_arch(if_blocks, "ShieldE", 13.8, 0.0, 1.5, 1.8, 6.2, 1, 2)
    add_overhead_gantry(if_blocks, "PipeBridgeN", 0.0, -7.5, 15.0, 4.9, 2)
    add_overhead_gantry(if_blocks, "PipeBridgeS", 0.0, 7.5, 15.0, 4.9, 2)
    export_detailed_glb(
        models / "industrial_foundry.glb",
        if_blocks,
        [tex / "asphalt_02_diff_1k.jpg", tex / "concrete_wall_006_diff_1k.jpg", tex / "corrugated_iron_02_diff_1k.jpg"],
        [
            mat(0, 0.10, 0.84),
            mat(1, 0.10, 0.78),
            mat(2, 0.40, 0.48),
            mat(0, 0.10, 0.80, [0.52, 0.68, 0.88, 1.0]),
            mat(0, 0.10, 0.80, [0.88, 0.52, 0.48, 1.0]),
        ],
    )

    # 5. Desert Outpost (50x50)
    do_blocks = []
    add_zoned_floor(do_blocks, 25.0, 25.0, 0, 1, 2, 3, 4)
    add_perimeter(do_blocks, 25.0, 25.0, 5.2, 1, 2)
    add_stepped_bunker(do_blocks, "BastionC", 0.0, 0.0, 4.2, 2.3, 4.2, 1, 2)
    add_stepped_bunker(do_blocks, "BunkerW", -9.5, 0.0, 2.5, 1.65, 5.4, 2, 1)
    add_stepped_bunker(do_blocks, "BunkerE", 9.5, 0.0, 2.5, 1.65, 5.4, 2, 1)
    add_guard_arch(do_blocks, "WallN", 0.0, -13.5, 7.6, 1.6, 2.2, 1, 2)
    add_guard_arch(do_blocks, "WallS", 0.0, 13.5, 7.6, 1.6, 2.2, 1, 2)
    add_framed_container(do_blocks, "WatchPostW", -16.8, -12.0, 3.6, 2.8, 3.6, 1, 2)
    add_framed_container(do_blocks, "WatchPostE", 16.8, 12.0, 3.6, 2.8, 3.6, 1, 2)
    export_detailed_glb(
        models / "desert_outpost.glb",
        do_blocks,
        [tex / "aerial_sand_diff_1k.jpg", tex / "large_sandstone_blocks_01_diff_1k.jpg", tex / "concrete_wall_006_diff_1k.jpg"],
        [
            mat(0, 0.02, 0.94),
            mat(1, 0.04, 0.88),
            mat(2, 0.08, 0.84),
            mat(2, 0.08, 0.84, [0.58, 0.72, 0.90, 1.0]),
            mat(2, 0.08, 0.84, [0.90, 0.58, 0.52, 1.0]),
        ],
    )


if __name__ == "__main__":
    main()
