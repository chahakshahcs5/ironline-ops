#!/usr/bin/env python3
"""
Generates a valid, textured multi-node glTF 2.0 binary (.glb) test asset
at assets/models/tactical_crate.glb using only the Python standard library.
"""

import json
import math
import os
import struct
import zlib
from pathlib import Path


def make_png_rgba(width: int, height: int, pixels: bytes) -> bytes:
    """Encode raw RGBA8 bytes into a valid PNG image."""
    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    raw_rows = bytearray()
    stride = width * 4
    for y in range(height):
        raw_rows.append(0)  # Filter type 0 (None)
        raw_rows.extend(pixels[y * stride:(y + 1) * stride])

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), level=6)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", idat)
        + chunk(b"IEND", b"")
    )


def build_crate_texture(size: int = 256) -> bytes:
    """Procedural tactical crate panel texture (olive metal + hazard trim + rivets)."""
    buf = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            u = x / size
            v = y / size
            idx = (y * size + x) * 4

            # Base olive-slate armor tone
            r, g, b = 74, 86, 68

            # Subtle metallic brushed grain
            grain = int(6 * math.sin(y * 0.65) + 4 * math.cos(x * 0.35))
            r += grain
            g += grain
            b += grain

            # Outer recessed frame border
            border = 0.08
            inner = 0.14
            if u < border or u > 1.0 - border or v < border or v > 1.0 - border:
                r, g, b = 46, 52, 56
            elif u < inner or u > 1.0 - inner or v < inner or v > 1.0 - inner:
                # Diagonal hazard stripe accent on inner bezel
                stripe = ((x + y) // 16) % 2
                if stripe == 0:
                    r, g, b = 205, 152, 36
                else:
                    r, g, b = 38, 40, 44
            else:
                # Cross-brace ribs
                if abs(u - v) < 0.045 or abs((1.0 - u) - v) < 0.045:
                    r, g, b = 58, 68, 54
                # Center stencil badge
                if 0.36 < u < 0.64 and 0.42 < v < 0.58:
                    r, g, b = 96, 108, 86

            # Corner bolts
            for bx in (0.11, 0.89):
                for by in (0.11, 0.89):
                    if (u - bx) ** 2 + (v - by) ** 2 < 0.018 ** 2:
                        r, g, b = 160, 168, 174

            buf[idx + 0] = max(0, min(255, r))
            buf[idx + 1] = max(0, min(255, g))
            buf[idx + 2] = max(0, min(255, b))
            buf[idx + 3] = 255

    return make_png_rgba(size, size, bytes(buf))


def build_floor_texture(size: int = 256) -> bytes:
    """Procedural tactical range floor grid texture."""
    buf = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            idx = (y * size + x) * 4
            tile = ((x // 32) + (y // 32)) % 2
            base = 62 if tile == 0 else 72
            if x % 32 < 2 or y % 32 < 2:
                base = 42
            if x % 128 < 3 or y % 128 < 3:
                base = 110
            buf[idx + 0] = base
            buf[idx + 1] = base + 3
            buf[idx + 2] = base + 8
            buf[idx + 3] = 255
    return make_png_rgba(size, size, bytes(buf))


def make_box_geometry(sx: float, sy: float, sz: float, uv_scale: float = 1.0):
    """Create a 24-vertex (per-face normal & UV) box centered at origin."""
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    faces = [
        # normal, 4 corners (CCW looking from outside)
        ((0, 0, 1),  [(-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)]),
        ((0, 0, -1), [(hx, -hy, -hz), (-hx, -hy, -hz), (-hx, hy, -hz), (hx, hy, -hz)]),
        ((1, 0, 0),  [(hx, -hy, hz), (hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz)]),
        ((-1, 0, 0), [(-hx, -hy, -hz), (-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz)]),
        ((0, 1, 0),  [(-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz), (-hx, hy, -hz)]),
        ((0, -1, 0), [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz), (-hx, -hy, hz)]),
    ]
    uvs = [(0.0, uv_scale), (uv_scale, uv_scale), (uv_scale, 0.0), (0.0, 0.0)]

    positions = []
    normals = []
    texcoords = []
    indices = []

    for f_idx, (n, corners) in enumerate(faces):
        base = f_idx * 4
        for c_idx, pos in enumerate(corners):
            positions.append(pos)
            normals.append(n)
            texcoords.append(uvs[c_idx])
        indices.extend([base + 0, base + 1, base + 2, base + 0, base + 2, base + 3])

    return positions, normals, texcoords, indices


def pack_mesh_data(positions, normals, texcoords, indices):
    pos_bytes = b"".join(struct.pack("<fff", *p) for p in positions)
    norm_bytes = b"".join(struct.pack("<fff", *n) for n in normals)
    uv_bytes = b"".join(struct.pack("<ff", *t) for t in texcoords)
    idx_bytes = b"".join(struct.pack("<H", i) for i in indices)

    xs = [p[0] for p in positions]
    ys = [p[1] for p in positions]
    zs = [p[2] for p in positions]
    pos_min = [min(xs), min(ys), min(zs)]
    pos_max = [max(xs), max(ys), max(zs)]

    return pos_bytes, norm_bytes, uv_bytes, idx_bytes, pos_min, pos_max


def main():
    repo_root = Path(__file__).resolve().parents[2]
    out_path = repo_root / "assets" / "models" / "tactical_crate.glb"
    out_path.parent.mkdir(parents=True, exist_ok=True)

    crate_png = build_crate_texture(256)
    floor_png = build_floor_texture(256)

    # Geometry 0: Main tactical crate (1.4 x 1.4 x 1.4)
    c_pos, c_norm, c_uv, c_idx = make_box_geometry(1.4, 1.4, 1.4, 1.0)
    c_pb, c_nb, c_ub, c_ib, c_min, c_max = pack_mesh_data(c_pos, c_norm, c_uv, c_idx)

    # Geometry 1: Top reinforced crate cap (1.52 x 0.18 x 1.52)
    t_pos, t_norm, t_uv, t_idx = make_box_geometry(1.52, 0.18, 1.52, 1.0)
    t_pb, t_nb, t_ub, t_ib, t_min, t_max = pack_mesh_data(t_pos, t_norm, t_uv, t_idx)

    # Geometry 2: Range floor platform (12.0 x 0.2 x 12.0)
    f_pos, f_norm, f_uv, f_idx = make_box_geometry(12.0, 0.2, 12.0, 4.0)
    f_pb, f_nb, f_ub, f_ib, f_min, f_max = pack_mesh_data(f_pos, f_norm, f_uv, f_idx)

    bin_chunks = []
    buffer_views = []

    def append_view(raw: bytes, target=None) -> int:
        # Align to 4 bytes
        offset = sum(len(c) for c in bin_chunks)
        pad = (4 - (len(raw) % 4)) % 4
        bin_chunks.append(raw + (b"\x00" * pad))
        bv = {"buffer": 0, "byteOffset": offset, "byteLength": len(raw)}
        if target is not None:
            bv["target"] = target
        idx = len(buffer_views)
        buffer_views.append(bv)
        return idx

    # Crate views
    bv_c_pos = append_view(c_pb, 34962)
    bv_c_nrm = append_view(c_nb, 34962)
    bv_c_uv  = append_view(c_ub, 34962)
    bv_c_idx = append_view(c_ib, 34963)

    # Cap views
    bv_t_pos = append_view(t_pb, 34962)
    bv_t_nrm = append_view(t_nb, 34962)
    bv_t_uv  = append_view(t_ub, 34962)
    bv_t_idx = append_view(t_ib, 34963)

    # Floor views
    bv_f_pos = append_view(f_pb, 34962)
    bv_f_nrm = append_view(f_nb, 34962)
    bv_f_uv  = append_view(f_ub, 34962)
    bv_f_idx = append_view(f_ib, 34963)

    # Image views
    bv_img_crate = append_view(crate_png)
    bv_img_floor = append_view(floor_png)

    bin_blob = b"".join(bin_chunks)

    accessors = [
        # 0..3 Crate
        {"bufferView": bv_c_pos, "componentType": 5126, "count": len(c_pos), "type": "VEC3", "min": c_min, "max": c_max},
        {"bufferView": bv_c_nrm, "componentType": 5126, "count": len(c_norm), "type": "VEC3"},
        {"bufferView": bv_c_uv,  "componentType": 5126, "count": len(c_uv), "type": "VEC2"},
        {"bufferView": bv_c_idx, "componentType": 5123, "count": len(c_idx), "type": "SCALAR"},
        # 4..7 Cap
        {"bufferView": bv_t_pos, "componentType": 5126, "count": len(t_pos), "type": "VEC3", "min": t_min, "max": t_max},
        {"bufferView": bv_t_nrm, "componentType": 5126, "count": len(t_norm), "type": "VEC3"},
        {"bufferView": bv_t_uv,  "componentType": 5126, "count": len(t_uv), "type": "VEC2"},
        {"bufferView": bv_t_idx, "componentType": 5123, "count": len(t_idx), "type": "SCALAR"},
        # 8..11 Floor
        {"bufferView": bv_f_pos, "componentType": 5126, "count": len(f_pos), "type": "VEC3", "min": f_min, "max": f_max},
        {"bufferView": bv_f_nrm, "componentType": 5126, "count": len(f_norm), "type": "VEC3"},
        {"bufferView": bv_f_uv,  "componentType": 5126, "count": len(f_uv), "type": "VEC2"},
        {"bufferView": bv_f_idx, "componentType": 5123, "count": len(f_idx), "type": "SCALAR"},
    ]

    gltf = {
        "asset": {"version": "2.0", "generator": "cross-platform-fps-asset-pipeline"},
        "scene": 0,
        "scenes": [{"name": "TestRangeProp", "nodes": [0, 1, 2, 3]}],
        "nodes": [
            {"name": "CrateBody", "mesh": 0, "translation": [0.0, 0.7, 0.0]},
            {"name": "CrateLid",  "mesh": 1, "translation": [0.0, 1.45, 0.0]},
            {"name": "SecondaryCrate", "mesh": 0, "translation": [2.4, 0.7, -1.5], "rotation": [0.0, 0.3826834, 0.0, 0.9238795]},
            {"name": "ArenaFloor", "mesh": 2, "translation": [0.0, -0.1, 0.0]},
        ],
        "meshes": [
            {
                "name": "CrateMesh",
                "primitives": [{
                    "attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
                    "indices": 3,
                    "material": 0,
                }],
            },
            {
                "name": "CapMesh",
                "primitives": [{
                    "attributes": {"POSITION": 4, "NORMAL": 5, "TEXCOORD_0": 6},
                    "indices": 7,
                    "material": 1,
                }],
            },
            {
                "name": "FloorMesh",
                "primitives": [{
                    "attributes": {"POSITION": 8, "NORMAL": 9, "TEXCOORD_0": 10},
                    "indices": 11,
                    "material": 2,
                }],
            },
        ],
        "materials": [
            {
                "name": "TacticalCrateMat",
                "pbrMetallicRoughness": {
                    "baseColorTexture": {"index": 0},
                    "baseColorFactor": [1.0, 1.0, 1.0, 1.0],
                    "metallicFactor": 0.25,
                    "roughnessFactor": 0.65,
                },
            },
            {
                "name": "DarkSteelCapMat",
                "pbrMetallicRoughness": {
                    "baseColorFactor": [0.22, 0.25, 0.28, 1.0],
                    "metallicFactor": 0.6,
                    "roughnessFactor": 0.4,
                },
            },
            {
                "name": "RangeFloorMat",
                "pbrMetallicRoughness": {
                    "baseColorTexture": {"index": 1},
                    "baseColorFactor": [1.0, 1.0, 1.0, 1.0],
                    "metallicFactor": 0.05,
                    "roughnessFactor": 0.85,
                },
            },
        ],
        "textures": [
            {"sampler": 0, "source": 0},
            {"sampler": 0, "source": 1},
        ],
        "samplers": [
            {"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}
        ],
        "images": [
            {"bufferView": bv_img_crate, "mimeType": "image/png", "name": "crate_albedo"},
            {"bufferView": bv_img_floor, "mimeType": "image/png", "name": "floor_albedo"},
        ],
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_blob)}],
    }

    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    json_pad = (4 - (len(json_bytes) % 4)) % 4
    json_chunk = json_bytes + (b" " * json_pad)

    total_length = 12 + 8 + len(json_chunk) + 8 + len(bin_blob)
    header = struct.pack("<III", 0x46546C67, 2, total_length)
    chunk0_hdr = struct.pack("<II", len(json_chunk), 0x4E4F534A)
    chunk1_hdr = struct.pack("<II", len(bin_blob), 0x004E4942)

    with open(out_path, "wb") as f:
        f.write(header)
        f.write(chunk0_hdr)
        f.write(json_chunk)
        f.write(chunk1_hdr)
        f.write(bin_blob)

    print(f"Generated {out_path} ({total_length} bytes)")


if __name__ == "__main__":
    main()
