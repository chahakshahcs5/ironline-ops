#!/usr/bin/env python3
"""
Generates a tactical multi-lane 3D compound arena (.glb) and data-driven
map descriptor (assets/maps/training_compound.json) for Milestone 3 offline matches.
"""

import json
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
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def build_grid_png(size: int, c0, c1, line_c, step: int = 32) -> bytes:
    buf = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            idx = (y * size + x) * 4
            tile = ((x // step) + (y // step)) % 2
            r, g, b = c0 if tile == 0 else c1
            if x % step < 2 or y % step < 2:
                r, g, b = line_c
            buf[idx + 0] = r
            buf[idx + 1] = g
            buf[idx + 2] = b
            buf[idx + 3] = 255
    return make_png_rgba(size, size, bytes(buf))


def make_box(sx: float, sy: float, sz: float, uv_x: float = 1.0, uv_y: float = 1.0):
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    faces = [
        ((0, 0, 1),  [(-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)]),
        ((0, 0, -1), [(hx, -hy, -hz), (-hx, -hy, -hz), (-hx, hy, -hz), (hx, hy, -hz)]),
        ((1, 0, 0),  [(hx, -hy, hz), (hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz)]),
        ((-1, 0, 0), [(-hx, -hy, -hz), (-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz)]),
        ((0, 1, 0),  [(-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz), (-hx, hy, -hz)]),
        ((0, -1, 0), [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz), (-hx, -hy, hz)]),
    ]
    uvs = [(0.0, uv_y), (uv_x, uv_y), (uv_x, 0.0), (0.0, 0.0)]
    pos, nrm, uv, idx = [], [], [], []
    for f_i, (n, corners) in enumerate(faces):
        base = f_i * 4
        for c_i, c in enumerate(corners):
            pos.append(c)
            nrm.append(n)
            uv.append(uvs[c_i])
        idx.extend([base, base + 1, base + 2, base, base + 2, base + 3])
    return pos, nrm, uv, idx


def main():
    repo_root = Path(__file__).resolve().parents[2]
    glb_path = repo_root / "assets" / "models" / "training_compound.glb"
    map_json_path = repo_root / "assets" / "maps" / "training_compound.json"
    glb_path.parent.mkdir(parents=True, exist_ok=True)
    map_json_path.parent.mkdir(parents=True, exist_ok=True)

    floor_png = build_grid_png(256, (66, 72, 80), (74, 80, 88), (44, 48, 54), 32)
    wall_png = build_grid_png(256, (96, 100, 106), (88, 92, 98), (58, 60, 66), 64)
    cover_png = build_grid_png(256, (78, 92, 72), (68, 82, 64), (176, 134, 42), 64)

    # Material definitions: 0 = floor, 1 = perimeter wall, 2 = tactical cover, 3 = blue spawn pad, 4 = red spawn pad
    materials = [
        {"name": "FloorMat", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.05, "roughnessFactor": 0.88}},
        {"name": "WallMat", "pbrMetallicRoughness": {"baseColorTexture": {"index": 1}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.1, "roughnessFactor": 0.78}},
        {"name": "CoverMat", "pbrMetallicRoughness": {"baseColorTexture": {"index": 2}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.25, "roughnessFactor": 0.6}},
        {"name": "TeamBlueMat", "pbrMetallicRoughness": {"baseColorFactor": [0.22, 0.48, 0.88, 1.0], "metallicFactor": 0.2, "roughnessFactor": 0.5}},
        {"name": "TeamRedMat", "pbrMetallicRoughness": {"baseColorFactor": [0.86, 0.24, 0.22, 1.0], "metallicFactor": 0.2, "roughnessFactor": 0.5}},
    ]

    # Arena blocks: (name, size_xyz, center_xyz, mat_idx, uv_scale)
    blocks = [
        # Main 40x40 floor (top surface at y=0)
        ("ArenaFloor", (40.0, 0.5, 40.0), (0.0, -0.25, 0.0), 0, 10.0),

        # Perimeter walls (height 4m)
        ("WallNorth", (40.0, 4.0, 1.0), (0.0, 2.0, -20.5), 1, 6.0),
        ("WallSouth", (40.0, 4.0, 1.0), (0.0, 2.0, 20.5), 1, 6.0),
        ("WallWest",  (1.0, 4.0, 42.0), (-20.5, 2.0, 0.0), 1, 6.0),
        ("WallEast",  (1.0, 4.0, 42.0), (20.5, 2.0, 0.0), 1, 6.0),

        # Central tactical bunker & cross cover
        ("CenterPillar", (3.2, 2.6, 3.2), (0.0, 1.3, 0.0), 1, 1.5),
        ("CenterCoverNW", (3.5, 1.25, 1.2), (-5.5, 0.625, -4.5), 2, 1.0),
        ("CenterCoverNE", (3.5, 1.25, 1.2), (5.5, 0.625, -4.5), 2, 1.0),
        ("CenterCoverSW", (3.5, 1.25, 1.2), (-5.5, 0.625, 4.5), 2, 1.0),
        ("CenterCoverSE", (3.5, 1.25, 1.2), (5.5, 0.625, 4.5), 2, 1.0),

        # Mid lane crates & flank walls
        ("FlankWallWest", (1.2, 2.8, 9.0), (-11.5, 1.4, 0.0), 1, 2.0),
        ("FlankWallEast", (1.2, 2.8, 9.0), (11.5, 1.4, 0.0), 1, 2.0),
        ("CrateMidW", (2.0, 1.5, 2.0), (-15.5, 0.75, 0.0), 2, 1.0),
        ("CrateMidE", (2.0, 1.5, 2.0), (15.5, 0.75, 0.0), 2, 1.0),

        # Elevated platforms & step blocks (climbable via CharacterVirtual step-up or jumps)
        ("PlatformWest", (4.5, 0.9, 5.5), (-11.5, 0.45, -10.5), 1, 2.0),
        ("StepWest",     (2.2, 0.35, 2.5), (-8.5, 0.175, -10.5), 2, 1.0),
        ("PlatformEast", (4.5, 0.9, 5.5), (11.5, 0.45, 10.5), 1, 2.0),
        ("StepEast",     (2.2, 0.35, 2.5), (8.5, 0.175, 10.5), 2, 1.0),

        # Spawn base markers & headglitch cover
        ("BlueSpawnPad", (6.0, 0.08, 4.0), (0.0, 0.04, 15.5), 3, 1.0),
        ("BlueWall",     (5.0, 1.4, 1.0),  (0.0, 0.7, 11.5), 2, 1.0),
        ("RedSpawnPad",  (6.0, 0.08, 4.0), (0.0, 0.04, -15.5), 4, 1.0),
        ("RedWall",      (5.0, 1.4, 1.0),  (0.0, 0.7, -11.5), 2, 1.0),
    ]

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

    bv_img_floor = append_view(floor_png)
    bv_img_wall = append_view(wall_png)
    bv_img_cover = append_view(cover_png)

    bin_blob = b"".join(bin_chunks)
    gltf = {
        "asset": {"version": "2.0", "generator": "cross-platform-fps-map-generator"},
        "scene": 0,
        "scenes": [{"name": "TrainingCompound", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": materials,
        "textures": [
            {"sampler": 0, "source": 0},
            {"sampler": 0, "source": 1},
            {"sampler": 0, "source": 2},
        ],
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
        "images": [
            {"bufferView": bv_img_floor, "mimeType": "image/png", "name": "floor"},
            {"bufferView": bv_img_wall, "mimeType": "image/png", "name": "wall"},
            {"bufferView": bv_img_cover, "mimeType": "image/png", "name": "cover"},
        ],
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

    map_config = {
        "id": "training_compound",
        "displayName": "Training Compound",
        "visualModel": "models/training_compound.glb",
        "boundsMin": [-20.0, 0.0, -20.0],
        "boundsMax": [20.0, 4.0, 20.0],
        "lighting": {
            "sunDirection": [0.52, 0.78, 0.35],
            "sunColor": [1.0, 0.95, 0.86],
            "sunIntensity": 1.65,
            "ambientColor": [0.30, 0.36, 0.46]
        },
        "navmesh": {
            "cellSize": 0.25,
            "cellHeight": 0.15,
            "agentHeight": 1.8,
            "agentRadius": 0.42,
            "agentMaxClimb": 0.45,
            "agentMaxSlopeDeg": 48.0
        },
        "spawnPoints": [
            {"team": 0, "position": [0.0, 0.2, 16.0], "yawDeg": -90.0},
            {"team": 0, "position": [-4.5, 0.2, 16.0], "yawDeg": -90.0},
            {"team": 0, "position": [4.5, 0.2, 16.0], "yawDeg": -90.0},
            {"team": 0, "position": [-14.5, 0.2, 12.0], "yawDeg": -70.0},
            {"team": 1, "position": [0.0, 0.2, -16.0], "yawDeg": 90.0},
            {"team": 1, "position": [-4.5, 0.2, -16.0], "yawDeg": 90.0},
            {"team": 1, "position": [4.5, 0.2, -16.0], "yawDeg": 90.0},
            {"team": 1, "position": [14.5, 0.2, -12.0], "yawDeg": 110.0}
        ],
        "patrolWaypoints": [
            [-6.5, 0.1, 0.0],
            [6.5, 0.1, 0.0],
            [-15.5, 0.1, -6.0],
            [15.5, 0.1, 6.0],
            [0.0, 0.1, 7.5],
            [0.0, 0.1, -7.5],
            [-11.5, 1.0, -10.5],
            [11.5, 1.0, 10.5]
        ],
        "objectives": [
            {"id": "zone_mid", "name": "Central Plaza", "position": [0.0, 0.0, 0.0], "radius": 4.5}
        ]
    }
    with open(map_json_path, "w", encoding="utf-8") as f:
        json.dump(map_config, f, indent=2)

    print(f"Generated {glb_path} ({total_len} bytes) and {map_json_path}")


if __name__ == "__main__":
    main()
