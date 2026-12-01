#!/usr/bin/env python3
"""
Generates a second tactical map (assets/models/urban_courtyard.glb +
assets/maps/urban_courtyard.json) and updates training_compound.json objectives
for Domination / Capture the Flag modes.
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


def build_tile_png(size: int, c0, c1, line_c, step: int = 32) -> bytes:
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

    # Update training_compound.json with A/B/C Domination zones
    tc_path = repo_root / "assets" / "maps" / "training_compound.json"
    if tc_path.exists():
        tc = json.loads(tc_path.read_text(encoding="utf-8"))
        tc["objectives"] = [
            {"id": "zone_a", "name": "Point A (Blue Courtyard)", "position": [0.0, 0.0, 10.0], "radius": 3.8},
            {"id": "zone_b", "name": "Point B (Central Plaza)",  "position": [0.0, 0.0, 0.0],  "radius": 4.2},
            {"id": "zone_c", "name": "Point C (Red Courtyard)",  "position": [0.0, 0.0, -10.0], "radius": 3.8},
        ]
        tc_path.write_text(json.dumps(tc, indent=2), encoding="utf-8")

    glb_path = repo_root / "assets" / "models" / "urban_courtyard.glb"
    map_json_path = repo_root / "assets" / "maps" / "urban_courtyard.json"

    paving_png = build_tile_png(256, (108, 102, 92), (96, 90, 82), (62, 58, 52), 32)
    stucco_png = build_tile_png(256, (152, 138, 118), (140, 126, 108), (110, 96, 80), 64)
    trim_png = build_tile_png(256, (64, 80, 96), (54, 70, 86), (186, 142, 48), 64)

    materials = [
        {"name": "PavingMat", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.05, "roughnessFactor": 0.9}},
        {"name": "StuccoMat", "pbrMetallicRoughness": {"baseColorTexture": {"index": 1}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.05, "roughnessFactor": 0.85}},
        {"name": "ContainerMat", "pbrMetallicRoughness": {"baseColorTexture": {"index": 2}, "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.35, "roughnessFactor": 0.55}},
    ]

    blocks = [
        ("CourtyardFloor", (44.0, 0.5, 44.0), (0.0, -0.25, 0.0), 0, 12.0),
        ("WallN", (44.0, 5.0, 1.0), (0.0, 2.5, -22.5), 1, 6.0),
        ("WallS", (44.0, 5.0, 1.0), (0.0, 2.5, 22.5), 1, 6.0),
        ("WallW", (1.0, 5.0, 46.0), (-22.5, 2.5, 0.0), 1, 6.0),
        ("WallE", (1.0, 5.0, 46.0), (22.5, 2.5, 0.0), 1, 6.0),

        # Fountain / statue centerpiece
        ("FountainBase", (4.5, 0.9, 4.5), (0.0, 0.45, 0.0), 1, 2.0),
        ("FountainColumn", (1.6, 2.8, 1.6), (0.0, 1.4, 0.0), 1, 1.0),

        # Shipping containers & market stalls
        ("ContainerW", (2.6, 2.5, 7.0), (-11.0, 1.25, -4.0), 2, 2.0),
        ("ContainerE", (2.6, 2.5, 7.0), (11.0, 1.25, 4.0), 2, 2.0),
        ("ArchWallN", (9.0, 3.2, 1.4), (-6.0, 1.6, -12.5), 1, 2.0),
        ("ArchWallS", (9.0, 3.2, 1.4), (6.0, 1.6, 12.5), 1, 2.0),
        ("KioskNW", (3.2, 1.4, 2.0), (-14.0, 0.7, -14.0), 2, 1.0),
        ("KioskSE", (3.2, 1.4, 2.0), (14.0, 0.7, 14.0), 2, 1.0),
    ]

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

    bv_img0 = append_view(paving_png)
    bv_img1 = append_view(stucco_png)
    bv_img2 = append_view(trim_png)

    bin_blob = b"".join(bin_chunks)
    gltf = {
        "asset": {"version": "2.0", "generator": "cross-platform-fps-map-generator"},
        "scene": 0,
        "scenes": [{"name": "UrbanCourtyard", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": materials,
        "textures": [{"sampler": 0, "source": 0}, {"sampler": 0, "source": 1}, {"sampler": 0, "source": 2}],
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
        "images": [
            {"bufferView": bv_img0, "mimeType": "image/png", "name": "paving"},
            {"bufferView": bv_img1, "mimeType": "image/png", "name": "stucco"},
            {"bufferView": bv_img2, "mimeType": "image/png", "name": "trim"},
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

    map_cfg = {
        "id": "urban_courtyard",
        "displayName": "Urban Courtyard",
        "visualModel": "models/urban_courtyard.glb",
        "boundsMin": [-22.0, 0.0, -22.0],
        "boundsMax": [22.0, 5.0, 22.0],
        "lighting": {
            "sunDirection": [-0.48, 0.82, 0.30],
            "sunColor": [1.0, 0.92, 0.80],
            "sunIntensity": 1.80,
            "ambientColor": [0.34, 0.36, 0.42]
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
            {"team": 0, "position": [0.0, 0.2, 18.0], "yawDeg": -90.0},
            {"team": 0, "position": [-6.0, 0.2, 18.0], "yawDeg": -90.0},
            {"team": 0, "position": [6.0, 0.2, 18.0], "yawDeg": -90.0},
            {"team": 1, "position": [0.0, 0.2, -18.0], "yawDeg": 90.0},
            {"team": 1, "position": [-6.0, 0.2, -18.0], "yawDeg": 90.0},
            {"team": 1, "position": [6.0, 0.2, -18.0], "yawDeg": 90.0}
        ],
        "patrolWaypoints": [
            [-6.5, 0.1, 0.0],
            [6.5, 0.1, 0.0],
            [-16.0, 0.1, 0.0],
            [16.0, 0.1, 0.0],
            [0.0, 0.1, 9.0],
            [0.0, 0.1, -9.0]
        ],
        "objectives": [
            {"id": "zone_a", "name": "Point A (South Plaza)", "position": [0.0, 0.0, 11.0], "radius": 3.8},
            {"id": "zone_b", "name": "Point B (Fountain)",    "position": [-6.5, 0.0, 0.0], "radius": 4.0},
            {"id": "zone_c", "name": "Point C (North Plaza)", "position": [0.0, 0.0, -11.0], "radius": 3.8}
        ]
    }
    map_json_path.write_text(json.dumps(map_cfg, indent=2), encoding="utf-8")
    print(f"Generated {glb_path} ({total_len} bytes) and {map_json_path}")


if __name__ == "__main__":
    main()
