#!/usr/bin/env python3
"""
Generates procedural glTF 2.0 (.glb) First-Person weapon + gloved arm viewmodels
in assets/models/ (oriented facing -Z away from camera, origin near grip/camera mount).
"""

import json
import struct
from pathlib import Path


def make_box(sx: float, sy: float, sz: float):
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


def write_parts_glb(out_path: Path, parts):
    bin_chunks, buffer_views, accessors, meshes, nodes, materials = [], [], [], [], [], []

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

    for idx_p, (name, size, trans, color, metal, rough) in enumerate(parts):
        pos, nrm, uv, indices = make_box(*size)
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
                "material": idx_p,
            }],
        })
        nodes.append({"name": name, "mesh": idx_p, "translation": trans})

    bin_blob = b"".join(bin_chunks)
    gltf = {
        "asset": {"version": "2.0", "generator": "cross-platform-fps-weapon-gen"},
        "scene": 0,
        "scenes": [{"name": "WeaponViewmodel", "nodes": list(range(len(nodes)))}],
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
    models = Path(__file__).resolve().parents[2] / "assets" / "models"

    gunmetal = [0.16, 0.18, 0.21, 1.0]
    dark_steel = [0.09, 0.10, 0.12, 1.0]
    olive_polymer = [0.24, 0.28, 0.22, 1.0]
    tan_accent = [0.55, 0.46, 0.34, 1.0]
    sleeve = [0.20, 0.24, 0.21, 1.0]
    glove = [0.12, 0.12, 0.13, 1.0]
    sight_glow = [0.15, 0.85, 1.0, 1.0]

    # 1. Tactical Assault Rifle (M4)
    rifle_parts = [
        ("Receiver",     (0.055, 0.085, 0.28), [0.0, 0.0, -0.05],   gunmetal, 0.75, 0.35),
        ("Handguard",    (0.052, 0.068, 0.24), [0.0, 0.008, -0.31], olive_polymer, 0.2, 0.65),
        ("Barrel",       (0.022, 0.022, 0.22), [0.0, 0.012, -0.52], dark_steel, 0.9, 0.25),
        ("MuzzleBrake",  (0.032, 0.032, 0.05), [0.0, 0.012, -0.64], dark_steel, 0.9, 0.3),
        ("Magazine",     (0.038, 0.15,  0.07), [0.0, -0.10, -0.10], dark_steel, 0.6, 0.45),
        ("Grip",         (0.038, 0.11,  0.045),[0.0, -0.08, 0.05],  olive_polymer, 0.1, 0.75),
        ("Stock",        (0.046, 0.10,  0.20), [0.0, -0.01, 0.18],  olive_polymer, 0.1, 0.7),
        ("OpticHousing", (0.042, 0.046, 0.09), [0.0, 0.066, -0.04], dark_steel, 0.7, 0.35),
        ("OpticLens",    (0.024, 0.024, 0.01), [0.0, 0.066, -0.04], sight_glow, 0.1, 0.1),
        ("RightArm",     (0.075, 0.075, 0.34), [0.055, -0.095, 0.21], sleeve, 0.05, 0.85),
        ("RightGlove",   (0.056, 0.068, 0.09), [0.012, -0.065, 0.04], glove, 0.1, 0.75),
        ("LeftArm",      (0.072, 0.072, 0.34), [-0.085, -0.085, -0.06], sleeve, 0.05, 0.85),
        ("LeftGlove",    (0.062, 0.058, 0.09), [-0.018, -0.032, -0.26], glove, 0.1, 0.75),
    ]
    write_parts_glb(models / "fp_rifle.glb", rifle_parts)

    # 2. SMG (MP5)
    smg_parts = [
        ("Receiver",    (0.048, 0.078, 0.24), [0.0, 0.0, -0.06],   dark_steel, 0.8, 0.35),
        ("Shroud",      (0.044, 0.058, 0.16), [0.0, 0.005, -0.25], olive_polymer, 0.2, 0.65),
        ("Barrel",      (0.024, 0.024, 0.12), [0.0, 0.010, -0.37], dark_steel, 0.9, 0.25),
        ("Magazine",    (0.030, 0.16,  0.045),[0.0, -0.10, -0.12], dark_steel, 0.7, 0.4),
        ("Grip",        (0.036, 0.10,  0.042),[0.0, -0.075, 0.03], olive_polymer, 0.1, 0.75),
        ("Optic",       (0.036, 0.038, 0.07), [0.0, 0.056, -0.05], dark_steel, 0.7, 0.3),
        ("OpticDot",    (0.018, 0.018, 0.01), [0.0, 0.056, -0.05], sight_glow, 0.1, 0.1),
        ("RightArm",    (0.075, 0.075, 0.32), [0.055, -0.095, 0.19], sleeve, 0.05, 0.85),
        ("LeftArm",     (0.070, 0.070, 0.30), [-0.075, -0.085, -0.06], sleeve, 0.05, 0.85),
    ]
    write_parts_glb(models / "fp_smg.glb", smg_parts)

    # 3. Combat Shotgun
    shotgun_parts = [
        ("Receiver",    (0.058, 0.080, 0.26), [0.0, 0.0, -0.05],   gunmetal, 0.7, 0.4),
        ("Barrel",      (0.028, 0.028, 0.38), [0.0, 0.022, -0.36], dark_steel, 0.9, 0.28),
        ("UnderTube",   (0.024, 0.024, 0.34), [0.0, -0.008, -0.34], dark_steel, 0.8, 0.35),
        ("Pump",        (0.052, 0.052, 0.16), [0.0, -0.012, -0.28], tan_accent, 0.15, 0.7),
        ("Stock",       (0.048, 0.095, 0.22), [0.0, -0.02, 0.17],  tan_accent, 0.1, 0.7),
        ("FrontSight",  (0.010, 0.018, 0.012),[0.0, 0.045, -0.53], sight_glow, 0.1, 0.2),
        ("RightArm",    (0.075, 0.075, 0.32), [0.055, -0.095, 0.19], sleeve, 0.05, 0.85),
        ("LeftArm",     (0.072, 0.072, 0.34), [-0.075, -0.085, -0.08], sleeve, 0.05, 0.85),
    ]
    write_parts_glb(models / "fp_shotgun.glb", shotgun_parts)

    # 4. Sniper Rifle (AWM)
    sniper_parts = [
        ("Chassis",     (0.056, 0.082, 0.34), [0.0, 0.0, -0.08],   olive_polymer, 0.2, 0.65),
        ("HeavyBarrel", (0.026, 0.026, 0.48), [0.0, 0.020, -0.48], dark_steel, 0.9, 0.25),
        ("ScopeTube",   (0.042, 0.042, 0.24), [0.0, 0.075, -0.10], dark_steel, 0.8, 0.3),
        ("ScopeEye",    (0.052, 0.052, 0.04), [0.0, 0.075, 0.02],  dark_steel, 0.8, 0.3),
        ("ScopeLens",   (0.036, 0.036, 0.01), [0.0, 0.075, 0.04],  sight_glow, 0.1, 0.1),
        ("Magazine",    (0.036, 0.09,  0.07), [0.0, -0.07, -0.10], dark_steel, 0.7, 0.4),
        ("RightArm",    (0.075, 0.075, 0.34), [0.055, -0.095, 0.20], sleeve, 0.05, 0.85),
        ("LeftArm",     (0.072, 0.072, 0.34), [-0.085, -0.085, -0.08], sleeve, 0.05, 0.85),
    ]
    write_parts_glb(models / "fp_sniper.glb", sniper_parts)

    # 5. Pistol (P226)
    pistol_parts = [
        ("Slide",       (0.034, 0.042, 0.20), [0.0, 0.025, -0.12], gunmetal, 0.85, 0.3),
        ("Frame",       (0.032, 0.030, 0.18), [0.0, -0.005, -0.11], dark_steel, 0.6, 0.45),
        ("Grip",        (0.032, 0.095, 0.044),[0.0, -0.055, -0.04], glove, 0.1, 0.8),
        ("FrontSight",  (0.008, 0.012, 0.010),[0.0, 0.050, -0.21], sight_glow, 0.1, 0.1),
        ("RightArm",    (0.068, 0.068, 0.32), [0.045, -0.085, 0.14], sleeve, 0.05, 0.85),
        ("LeftArm",     (0.065, 0.065, 0.30), [-0.055, -0.095, 0.12], sleeve, 0.05, 0.85),
    ]
    write_parts_glb(models / "fp_pistol.glb", pistol_parts)

    # 6. LMG (M249)
    lmg_parts = [
        ("Receiver",    (0.078, 0.095, 0.32), [0.0, 0.0, -0.06],   gunmetal, 0.75, 0.4),
        ("BoxMag",      (0.110, 0.120, 0.11), [-0.02, -0.09, -0.08], olive_polymer, 0.2, 0.7),
        ("Barrel",      (0.028, 0.028, 0.36), [0.0, 0.015, -0.40], dark_steel, 0.9, 0.25),
        ("Shroud",      (0.068, 0.068, 0.22), [0.0, 0.012, -0.32], dark_steel, 0.7, 0.4),
        ("Optic",       (0.042, 0.044, 0.08), [0.0, 0.070, -0.04], dark_steel, 0.8, 0.3),
        ("RightArm",    (0.075, 0.075, 0.34), [0.060, -0.095, 0.21], sleeve, 0.05, 0.85),
        ("LeftArm",     (0.072, 0.072, 0.34), [-0.095, -0.095, -0.06], sleeve, 0.05, 0.85),
    ]
    write_parts_glb(models / "fp_lmg.glb", lmg_parts)

    # 7. Combat Knife
    knife_parts = [
        ("Handle",      (0.026, 0.032, 0.12), [0.0, 0.0, -0.05],   olive_polymer, 0.2, 0.7),
        ("Guard",       (0.052, 0.016, 0.015),[0.0, 0.0, -0.11],   dark_steel, 0.8, 0.35),
        ("Blade",       (0.008, 0.028, 0.17), [0.0, 0.002, -0.20], [0.76, 0.79, 0.84, 1.0], 0.95, 0.18),
        ("RightArm",    (0.072, 0.072, 0.34), [0.035, -0.065, 0.15], sleeve, 0.05, 0.85),
    ]
    write_parts_glb(models / "fp_knife.glb", knife_parts)

    # 8. Frag Grenade
    grenade_parts = [
        ("Body",        (0.068, 0.085, 0.068),[0.0, 0.0, -0.10],   olive_polymer, 0.25, 0.65),
        ("Spoon",       (0.018, 0.055, 0.024),[0.0, 0.050, -0.10], tan_accent, 0.8, 0.35),
        ("RightGlove",  (0.062, 0.068, 0.085),[0.020, -0.035, -0.06], glove, 0.1, 0.75),
        ("RightArm",    (0.072, 0.072, 0.30), [0.045, -0.075, 0.12], sleeve, 0.05, 0.85),
    ]
    write_parts_glb(models / "fp_grenade.glb", grenade_parts)


if __name__ == "__main__":
    main()
