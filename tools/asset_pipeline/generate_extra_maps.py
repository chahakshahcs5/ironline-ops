#!/usr/bin/env python3
"""
Generates 3 additional tactical arenas (Cargo Depot, Industrial Foundry, Desert Outpost)
as GLB geometry + MapConfig JSON files in assets/models/ and assets/maps/.
"""

import json
import struct
from pathlib import Path

from generate_courtyard_map import build_tile_png, make_box


def export_map(
    repo_root: Path,
    map_id: str,
    display_name: str,
    tex_specs: list[tuple[tuple[int, int, int], tuple[int, int, int], tuple[int, int, int], int]],
    materials: list[dict],
    blocks: list[tuple[str, tuple[float, float, float], tuple[float, float, float], int, float]],
    bounds_min: list[float],
    bounds_max: list[float],
    lighting: dict,
    spawns: list[dict],
    waypoints: list[list[float]],
    objectives: list[dict],
) -> None:
    glb_path = repo_root / "assets" / "models" / f"{map_id}.glb"
    json_path = repo_root / "assets" / "maps" / f"{map_id}.json"

    pngs = [build_tile_png(256, c0, c1, lc, step) for (c0, c1, lc, step) in tex_specs]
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

    for idx_b, (name, size, center, mat_idx, uv_scale) in enumerate(blocks):
        pos, nrm, uv, indices = make_box(*size, uv_scale, uv_scale)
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

    images = []
    textures = []
    for idx_t, png in enumerate(pngs):
        bv_img = append_view(png)
        images.append({"bufferView": bv_img, "mimeType": "image/png", "name": f"tex_{idx_t}"})
        textures.append({"sampler": 0, "source": idx_t})

    bin_blob = b"".join(bin_chunks)
    gltf = {
        "asset": {"version": "2.0", "generator": "ironline-ops-map-generator"},
        "scene": 0,
        "scenes": [{"name": map_id, "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": materials,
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

    with open(glb_path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total_len))
        f.write(struct.pack("<II", len(json_chunk), 0x4E4F534A))
        f.write(json_chunk)
        f.write(struct.pack("<II", len(bin_blob), 0x004E4942))
        f.write(bin_blob)

    map_cfg = {
        "id": map_id,
        "displayName": display_name,
        "visualModel": f"models/{map_id}.glb",
        "boundsMin": bounds_min,
        "boundsMax": bounds_max,
        "lighting": lighting,
        "navmesh": {
            "cellSize": 0.25,
            "cellHeight": 0.15,
            "agentHeight": 1.8,
            "agentRadius": 0.42,
            "agentMaxClimb": 0.45,
            "agentMaxSlopeDeg": 48.0,
        },
        "spawnPoints": spawns,
        "patrolWaypoints": waypoints,
        "objectives": objectives,
    }
    json_path.write_text(json.dumps(map_cfg, indent=2), encoding="utf-8")
    print(f"Generated {glb_path.name} ({total_len} bytes) and {json_path.name}")


def main() -> None:
    repo_root = Path(__file__).resolve().parents[2]

    # 1. Cargo Depot (container lanes & shipping yard)
    export_map(
        repo_root,
        "cargo_depot",
        "Cargo Depot",
        [
            ((62, 68, 76), (54, 60, 68), (42, 48, 56), 32),
            ((165, 68, 42), (142, 56, 36), (112, 42, 28), 64),
            ((36, 98, 146), (30, 84, 128), (22, 64, 98), 64),
        ],
        [
            {"name": "Asphalt", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.1, "roughnessFactor": 0.88}},
            {"name": "RustCrate", "pbrMetallicRoughness": {"baseColorTexture": {"index": 1}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.35, "roughnessFactor": 0.55}},
            {"name": "NavyCrate", "pbrMetallicRoughness": {"baseColorTexture": {"index": 2}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.35, "roughnessFactor": 0.55}},
        ],
        [
            ("YardFloor", (48.0, 0.5, 48.0), (0.0, -0.25, 0.0), 0, 14.0),
            ("WallN", (48.0, 5.5, 1.0), (0.0, 2.75, -24.5), 2, 8.0),
            ("WallS", (48.0, 5.5, 1.0), (0.0, 2.75, 24.5), 2, 8.0),
            ("WallW", (1.0, 5.5, 50.0), (-24.5, 2.75, 0.0), 1, 8.0),
            ("WallE", (1.0, 5.5, 50.0), (24.5, 2.75, 0.0), 1, 8.0),
            ("ContainerC1", (2.8, 2.7, 7.6), (-5.5, 1.35, -3.5), 1, 2.0),
            ("ContainerC2", (2.8, 2.7, 7.6), (5.5, 1.35, 3.5), 2, 2.0),
            ("ContainerW1", (6.8, 2.6, 2.8), (-15.0, 1.3, 6.0), 2, 2.0),
            ("ContainerE1", (6.8, 2.6, 2.8), (15.0, 1.3, -6.0), 1, 2.0),
            ("BunkerN", (8.0, 1.5, 1.8), (0.0, 0.75, -13.0), 1, 2.0),
            ("BunkerS", (8.0, 1.5, 1.8), (0.0, 0.75, 13.0), 2, 2.0),
        ],
        [-24.0, 0.0, -24.0],
        [24.0, 5.5, 24.0],
        {"sunDirection": [0.42, 0.84, -0.34], "sunColor": [0.95, 0.96, 1.0], "sunIntensity": 1.7, "ambientColor": [0.30, 0.34, 0.42]},
        [
            {"team": 0, "position": [0.0, 0.2, 19.5], "yawDeg": -90.0},
            {"team": 0, "position": [-7.5, 0.2, 19.5], "yawDeg": -90.0},
            {"team": 0, "position": [7.5, 0.2, 19.5], "yawDeg": -90.0},
            {"team": 1, "position": [0.0, 0.2, -19.5], "yawDeg": 90.0},
            {"team": 1, "position": [-7.5, 0.2, -19.5], "yawDeg": 90.0},
            {"team": 1, "position": [7.5, 0.2, -19.5], "yawDeg": 90.0},
        ],
        [[-11.0, 0.1, 0.0], [11.0, 0.1, 0.0], [0.0, 0.1, 0.0], [-16.5, 0.1, -9.0], [16.5, 0.1, 9.0], [0.0, 0.1, -9.0], [0.0, 0.1, 9.0]],
        [
            {"id": "zone_a", "name": "Point A (South Dock)", "position": [0.0, 0.0, 9.0], "radius": 3.8},
            {"id": "zone_b", "name": "Point B (Center Freight)", "position": [0.0, 0.0, 0.0], "radius": 4.0},
            {"id": "zone_c", "name": "Point C (North Crane)", "position": [0.0, 0.0, -9.0], "radius": 3.8},
        ],
    )

    # 2. Industrial Foundry (smelting core & steel catwalk pillars)
    export_map(
        repo_root,
        "industrial_foundry",
        "Industrial Foundry",
        [
            ((52, 54, 60), (44, 46, 52), (32, 34, 38), 32),
            ((96, 86, 72), (82, 74, 62), (208, 126, 36), 64),
            ((74, 78, 86), (64, 68, 76), (48, 52, 58), 64),
        ],
        [
            {"name": "SteelGrate", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.45, "roughnessFactor": 0.65}},
            {"name": "HazardSteel", "pbrMetallicRoughness": {"baseColorTexture": {"index": 1}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.35, "roughnessFactor": 0.50}},
            {"name": "ConcreteWall", "pbrMetallicRoughness": {"baseColorTexture": {"index": 2}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.08, "roughnessFactor": 0.85}},
        ],
        [
            ("FoundryFloor", (46.0, 0.5, 46.0), (0.0, -0.25, 0.0), 0, 12.0),
            ("WallN", (46.0, 5.5, 1.0), (0.0, 2.75, -23.5), 2, 8.0),
            ("WallS", (46.0, 5.5, 1.0), (0.0, 2.75, 23.5), 2, 8.0),
            ("WallW", (1.0, 5.5, 48.0), (-23.5, 2.75, 0.0), 2, 8.0),
            ("WallE", (1.0, 5.5, 48.0), (23.5, 2.75, 0.0), 2, 8.0),
            ("FurnaceCore", (4.8, 3.6, 4.8), (0.0, 1.8, 0.0), 1, 2.0),
            ("VatNW", (3.2, 2.6, 3.2), (-11.0, 1.3, -10.0), 1, 1.5),
            ("VatNE", (3.2, 2.6, 3.2), (11.0, 1.3, -10.0), 1, 1.5),
            ("VatSW", (3.2, 2.6, 3.2), (-11.0, 1.3, 10.0), 1, 1.5),
            ("VatSE", (3.2, 2.6, 3.2), (11.0, 1.3, 10.0), 1, 1.5),
            ("ShieldW", (1.8, 1.6, 6.5), (-13.5, 0.8, 0.0), 2, 2.0),
            ("ShieldE", (1.8, 1.6, 6.5), (13.5, 0.8, 0.0), 2, 2.0),
        ],
        [-23.0, 0.0, -23.0],
        [23.0, 5.5, 23.0],
        {"sunDirection": [-0.35, 0.80, -0.45], "sunColor": [1.0, 0.86, 0.72], "sunIntensity": 1.65, "ambientColor": [0.28, 0.30, 0.36]},
        [
            {"team": 0, "position": [0.0, 0.2, 18.5], "yawDeg": -90.0},
            {"team": 0, "position": [-6.5, 0.2, 18.5], "yawDeg": -90.0},
            {"team": 0, "position": [6.5, 0.2, 18.5], "yawDeg": -90.0},
            {"team": 1, "position": [0.0, 0.2, -18.5], "yawDeg": 90.0},
            {"team": 1, "position": [-6.5, 0.2, -18.5], "yawDeg": 90.0},
            {"team": 1, "position": [6.5, 0.2, -18.5], "yawDeg": 90.0},
        ],
        [[-7.5, 0.1, 0.0], [7.5, 0.1, 0.0], [0.0, 0.1, 8.5], [0.0, 0.1, -8.5], [-17.0, 0.1, 0.0], [17.0, 0.1, 0.0]],
        [
            {"id": "zone_a", "name": "Point A (Smelter South)", "position": [0.0, 0.0, 10.5], "radius": 3.8},
            {"id": "zone_b", "name": "Point B (Catwalk West)", "position": [-7.5, 0.0, 0.0], "radius": 3.8},
            {"id": "zone_c", "name": "Point C (Smelter North)", "position": [0.0, 0.0, -10.5], "radius": 3.8},
        ],
    )

    # 3. Desert Outpost (sunlit sand court, sandstone bastions, sniper sightlines)
    export_map(
        repo_root,
        "desert_outpost",
        "Desert Outpost",
        [
            ((196, 172, 130), (182, 158, 118), (150, 128, 92), 32),
            ((168, 144, 108), (154, 130, 96), (124, 104, 76), 64),
            ((118, 94, 68), (104, 82, 58), (82, 64, 44), 64),
        ],
        [
            {"name": "DesertSand", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.02, "roughnessFactor": 0.92}},
            {"name": "Sandstone", "pbrMetallicRoughness": {"baseColorTexture": {"index": 1}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.04, "roughnessFactor": 0.88}},
            {"name": "TimberCover", "pbrMetallicRoughness": {"baseColorTexture": {"index": 2}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.05, "roughnessFactor": 0.80}},
        ],
        [
            ("SandFloor", (50.0, 0.5, 50.0), (0.0, -0.25, 0.0), 0, 14.0),
            ("WallN", (50.0, 5.2, 1.0), (0.0, 2.6, -25.5), 1, 8.0),
            ("WallS", (50.0, 5.2, 1.0), (0.0, 2.6, 25.5), 1, 8.0),
            ("WallW", (1.0, 5.2, 52.0), (-25.5, 2.6, 0.0), 1, 8.0),
            ("WallE", (1.0, 5.2, 52.0), (25.5, 2.6, 0.0), 1, 8.0),
            ("BastionC", (4.0, 2.2, 4.0), (0.0, 1.1, 0.0), 1, 2.0),
            ("BunkerW", (2.4, 1.6, 8.5), (-9.0, 0.8, 0.0), 2, 2.0),
            ("BunkerE", (2.4, 1.6, 8.5), (9.0, 0.8, 0.0), 2, 2.0),
            ("SandDuneN", (10.0, 1.5, 2.0), (0.0, 0.75, -13.0), 1, 3.0),
            ("SandDuneS", (10.0, 1.5, 2.0), (0.0, 0.75, 13.0), 1, 3.0),
            ("WatchPostW", (3.2, 2.8, 3.2), (-16.5, 1.4, -12.0), 2, 1.5),
            ("WatchPostE", (3.2, 2.8, 3.2), (16.5, 1.4, 12.0), 2, 1.5),
        ],
        [-25.0, 0.0, -25.0],
        [25.0, 5.2, 25.0],
        {"sunDirection": [0.52, 0.88, 0.24], "sunColor": [1.0, 0.94, 0.78], "sunIntensity": 1.95, "ambientColor": [0.38, 0.36, 0.32]},
        [
            {"team": 0, "position": [0.0, 0.2, 20.5], "yawDeg": -90.0},
            {"team": 0, "position": [-8.0, 0.2, 20.5], "yawDeg": -90.0},
            {"team": 0, "position": [8.0, 0.2, 20.5], "yawDeg": -90.0},
            {"team": 1, "position": [0.0, 0.2, -20.5], "yawDeg": 90.0},
            {"team": 1, "position": [-8.0, 0.2, -20.5], "yawDeg": 90.0},
            {"team": 1, "position": [8.0, 0.2, -20.5], "yawDeg": 90.0},
        ],
        [[-5.0, 0.1, 0.0], [5.0, 0.1, 0.0], [-15.5, 0.1, 0.0], [15.5, 0.1, 0.0], [0.0, 0.1, 9.0], [0.0, 0.1, -9.0]],
        [
            {"id": "zone_a", "name": "Point A (South Gate)", "position": [0.0, 0.0, 9.5], "radius": 3.8},
            {"id": "zone_b", "name": "Point B (West Trench)", "position": [-14.0, 0.0, 0.0], "radius": 4.0},
            {"id": "zone_c", "name": "Point C (North Gate)", "position": [0.0, 0.0, -9.5], "radius": 3.8},
        ],
    )


if __name__ == "__main__":
    main()
