#!/usr/bin/env python3
"""
Generates procedural glTF 2.0 (.glb) models for Milestone 2:
- assets/models/player_proxy.glb (stylized TPS operator proxy, feet at y=0)
- assets/models/target_dummy.glb (shooting range target centered at origin)
"""

import json
import struct
from pathlib import Path


def make_box_geometry(sx: float, sy: float, sz: float):
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    faces = [
        ((0, 0, 1),  [(-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)]),
        ((0, 0, -1), [(hx, -hy, -hz), (-hx, -hy, -hz), (-hx, hy, -hz), (hx, hy, -hz)]),
        ((1, 0, 0),  [(hx, -hy, hz), (hx, -hy, -hz), (hx, hy, -hz), (hx, hy, hz)]),
        ((-1, 0, 0), [(-hx, -hy, -hz), (-hx, -hy, hz), (-hx, hy, hz), (-hx, hy, -hz)]),
        ((0, 1, 0),  [(-hx, hy, hz), (hx, hy, hz), (hx, hy, -hz), (-hx, hy, -hz)]),
        ((0, -1, 0), [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, -hy, hz), (-hx, -hy, hz)]),
    ]
    uvs = [(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)]
    pos, nrm, uv, idx = [], [], [], []
    for f_i, (n, corners) in enumerate(faces):
        base = f_i * 4
        for c_i, c in enumerate(corners):
            pos.append(c)
            nrm.append(n)
            uv.append(uvs[c_i])
        idx.extend([base, base + 1, base + 2, base, base + 2, base + 3])
    return pos, nrm, uv, idx


def write_multi_box_glb(out_path: Path, parts):
    """parts: list of (name, size_xyz, translation_xyz, rgba_color, metallic, roughness)"""
    bin_chunks = []
    buffer_views = []
    accessors = []
    meshes = []
    nodes = []
    materials = []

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

    for idx_part, (name, size, trans, color, metal, rough) in enumerate(parts):
        pos, nrm, uv, indices = make_box_geometry(*size)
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

        materials.append({
            "name": f"{name}Mat",
            "pbrMetallicRoughness": {
                "baseColorFactor": color,
                "metallicFactor": metal,
                "roughnessFactor": rough,
            },
        })
        meshes.append({
            "name": f"{name}Mesh",
            "primitives": [{
                "attributes": {"POSITION": acc_base, "NORMAL": acc_base + 1, "TEXCOORD_0": acc_base + 2},
                "indices": acc_base + 3,
                "material": idx_part,
            }],
        })
        nodes.append({"name": name, "mesh": idx_part, "translation": trans})

    bin_blob = b"".join(bin_chunks)
    gltf = {
        "asset": {"version": "2.0", "generator": "cross-platform-fps-asset-pipeline"},
        "scene": 0,
        "scenes": [{"name": "Root", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": materials,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_blob)}],
    }

    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    json_pad = (4 - (len(json_bytes) % 4)) % 4
    json_chunk = json_bytes + (b" " * json_pad)
    total_len = 12 + 8 + len(json_chunk) + 8 + len(bin_blob)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total_len))
        f.write(struct.pack("<II", len(json_chunk), 0x4E4F534A))
        f.write(json_chunk)
        f.write(struct.pack("<II", len(bin_blob), 0x004E4942))
        f.write(bin_blob)

    print(f"Generated {out_path} ({total_len} bytes)")


def main():
    repo_root = Path(__file__).resolve().parents[2]

    # Operator proxy (feet at y=0, total height ~1.78m, facing -Z)
    operator_parts = [
        ("Legs",   (0.42, 0.85, 0.28), [0.0, 0.425, 0.0],   [0.18, 0.22, 0.26, 1.0], 0.1, 0.8),
        ("Torso",  (0.50, 0.62, 0.30), [0.0, 1.16, 0.0],    [0.24, 0.32, 0.25, 1.0], 0.2, 0.65),
        ("Head",   (0.26, 0.28, 0.26), [0.0, 1.63, 0.0],    [0.20, 0.22, 0.24, 1.0], 0.3, 0.5),
        ("Visor",  (0.24, 0.09, 0.06), [0.0, 1.65, -0.13],  [0.15, 0.72, 0.92, 1.0], 0.8, 0.2),
        ("Weapon", (0.08, 0.12, 0.68), [0.28, 1.24, -0.25], [0.12, 0.13, 0.15, 1.0], 0.7, 0.35),
    ]
    write_multi_box_glb(repo_root / "assets" / "models" / "player_proxy.glb", operator_parts)

    # Target dummy (centered vertically around y=0 for box collider alignment)
    target_parts = [
        ("Stand",      (0.55, 0.12, 0.45), [0.0, -0.84, 0.0], [0.22, 0.24, 0.26, 1.0], 0.5, 0.6),
        ("BodyPlate",  (0.68, 1.20, 0.12), [0.0, -0.10, 0.0], [0.85, 0.85, 0.82, 1.0], 0.1, 0.7),
        ("Bullseye",   (0.30, 0.30, 0.14), [0.0, 0.08, 0.0],  [0.88, 0.18, 0.16, 1.0], 0.1, 0.6),
        ("HeadPlate",  (0.28, 0.32, 0.12), [0.0, 0.70, 0.0],  [0.88, 0.22, 0.18, 1.0], 0.1, 0.6),
    ]
    write_multi_box_glb(repo_root / "assets" / "models" / "target_dummy.glb", target_parts)


if __name__ == "__main__":
    main()
