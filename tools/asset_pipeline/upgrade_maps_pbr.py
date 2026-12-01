#!/usr/bin/env python3
"""
Upgrades all 5 arena GLBs (training_compound, urban_courtyard, cargo_depot,
industrial_foundry, desert_outpost) by replacing synthetic checker tiles with
real CC0 photorealistic PBR diffuse textures downloaded from Poly Haven.
Preserves all structural geometry, bounds, spawns, navmesh, and colliders 1:1.
"""

import json
import struct
from pathlib import Path


def patch_glb_textures(glb_path: Path, replacements: list[tuple[int, Path]], uv_mult: float = 1.0) -> None:
    raw = glb_path.read_bytes()
    if raw[:4] != b"glTF":
        raise RuntimeError(f"Invalid GLB: {glb_path}")
    version, _ = struct.unpack_from("<II", raw, 4)
    json_len, json_type = struct.unpack_from("<II", raw, 12)
    assert json_type == 0x4E4F534A
    gltf = json.loads(raw[20 : 20 + json_len].decode("utf-8").rstrip("\x00 "))
    bin_header_off = 20 + json_len
    bin_len, bin_type = struct.unpack_from("<II", raw, bin_header_off)
    assert bin_type == 0x004E4942
    old_bin = raw[bin_header_off + 8 : bin_header_off + 8 + bin_len]

    # Rebuild binary buffer: copy geometry views cleanly, then append JPEG textures
    new_chunks = []
    # Keep only non-image bufferViews intact cleanly by copying old_bin prefix up to first image bufferView
    img_views = {img["bufferView"] for img in gltf.get("images", []) if "bufferView" in img}
    # Remap all bufferViews sequentially so any layout is handled cleanly
    new_bin_parts = []
    cur_off = 0
    for bv_idx, bv in enumerate(gltf.get("bufferViews", [])):
        old_off = bv.get("byteOffset", 0)
        old_len = bv["byteLength"]
        data = old_bin[old_off : old_off + old_len]

        # Check if this view belongs to an image we're replacing
        for img_idx, tex_path in replacements:
            if gltf["images"][img_idx].get("bufferView") == bv_idx:
                data = tex_path.read_bytes()
                gltf["images"][img_idx]["mimeType"] = "image/jpeg" if tex_path.suffix.lower() in (".jpg", ".jpeg") else "image/png"
                break

        bv["byteOffset"] = cur_off
        bv["byteLength"] = len(data)
        pad = (4 - (len(data) % 4)) % 4
        new_bin_parts.append(data + (b"\x00" * pad))
        cur_off += len(data) + pad

    new_bin = b"".join(new_bin_parts)
    gltf["buffers"][0]["byteLength"] = len(new_bin)

    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    json_pad = (4 - (len(json_bytes) % 4)) % 4
    json_chunk = json_bytes + (b" " * json_pad)
    total_len = 12 + 8 + len(json_chunk) + 8 + len(new_bin)

    out = bytearray()
    out.extend(struct.pack("<III", 0x46546C67, version, total_len))
    out.extend(struct.pack("<II", len(json_chunk), 0x4E4F534A))
    out.extend(json_chunk)
    out.extend(struct.pack("<II", len(new_bin), 0x004E4942))
    out.extend(new_bin)
    glb_path.write_bytes(bytes(out))
    print(f"Upgraded {glb_path.name} with {len(replacements)} photorealistic CC0 textures ({len(out)} bytes)")


def main() -> None:
    root = Path(__file__).resolve().parents[2]
    models = root / "assets" / "models"
    tex = root / "assets" / "textures" / "pbr"

    patch_glb_textures(
        models / "training_compound.glb",
        [
            (0, tex / "asphalt_02_diff_1k.jpg"),
            (1, tex / "concrete_wall_006_diff_1k.jpg"),
            (2, tex / "blue_metal_plate_diff_1k.jpg"),
        ],
    )
    patch_glb_textures(
        models / "urban_courtyard.glb",
        [
            (0, tex / "brick_pavement_02_diff_1k.jpg"),
            (1, tex / "cracked_concrete_wall_diff_1k.jpg"),
            (2, tex / "corrugated_iron_02_diff_1k.jpg"),
        ],
    )
    patch_glb_textures(
        models / "cargo_depot.glb",
        [
            (0, tex / "asphalt_02_diff_1k.jpg"),
            (1, tex / "corrugated_iron_02_diff_1k.jpg"),
            (2, tex / "blue_metal_plate_diff_1k.jpg"),
        ],
    )
    patch_glb_textures(
        models / "industrial_foundry.glb",
        [
            (0, tex / "blue_metal_plate_diff_1k.jpg"),
            (1, tex / "corrugated_iron_02_diff_1k.jpg"),
            (2, tex / "concrete_wall_006_diff_1k.jpg"),
        ],
    )
    patch_glb_textures(
        models / "desert_outpost.glb",
        [
            (0, tex / "aerial_sand_diff_1k.jpg"),
            (1, tex / "large_sandstone_blocks_01_diff_1k.jpg"),
            (2, tex / "cracked_concrete_wall_diff_1k.jpg"),
        ],
    )


if __name__ == "__main__":
    main()
