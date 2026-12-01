"""Upgrades all 6 operator character GLBs with real PBR textures, metallic/roughness/AO ARM maps, emissive visors, and full 43-joint animations for CyberUnit (Ronin)."""
import io
import json
import math
import os
import struct
import numpy as np
from PIL import Image
from gltf_pbr_builder import tileable_fbm, height_to_normal_pil, MeshBuilder


def read_glb(path):
    with open(path, "rb") as f:
        f.read(12)
        clen, _ = struct.unpack("<2I", f.read(8))
        gltf = json.loads(f.read(clen).decode("utf-8"))
        blen, _ = struct.unpack("<2I", f.read(8))
        bin_buf = bytearray(f.read(blen))
    return gltf, bin_buf


def write_glb(path, gltf, bin_buf):
    while len(bin_buf) % 4 != 0:
        bin_buf.append(0)
    gltf["buffers"] = [{"byteLength": len(bin_buf)}]
    jbytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(jbytes) % 4 != 0:
        jbytes += b" "
    total = 12 + 8 + len(jbytes) + 8 + len(bin_buf)
    with open(path, "wb") as f:
        f.write(struct.pack("<3I", 0x46546C67, 2, total))
        f.write(struct.pack("<2I", len(jbytes), 0x4E4F534A))
        f.write(jbytes)
        f.write(struct.pack("<2I", len(bin_buf), 0x004E4942))
        f.write(bin_buf)


def append_img(gltf, bin_buf, pil_img, fmt="JPEG"):
    def align4():
        while len(bin_buf) % 4 != 0:
            bin_buf.append(0)
    buf = io.BytesIO()
    if fmt == "PNG":
        pil_img.save(buf, format="PNG", optimize=True)
        mime = "image/png"
    else:
        pil_img.convert("RGB").save(buf, format="JPEG", quality=88, optimize=True)
        mime = "image/jpeg"
    align4()
    off = len(bin_buf)
    raw = buf.getvalue()
    bin_buf.extend(raw)
    bvs = gltf.setdefault("bufferViews", [])
    bv_idx = len(bvs)
    bvs.append({"buffer": 0, "byteOffset": off, "byteLength": len(raw)})
    imgs = gltf.setdefault("images", [])
    im_idx = len(imgs)
    imgs.append({"bufferView": bv_idx, "mimeType": mime})
    texs = gltf.setdefault("textures", [])
    tx_idx = len(texs)
    texs.append({"source": im_idx})
    return tx_idx


def make_char_tex_set(kind="armor", rgb=(80, 90, 82), size=256, seed=7):
    fbm = tileable_fbm(size, seed=seed, octaves=4, base_freq=6)
    micro = tileable_fbm(size, seed=seed + 41, octaves=3, base_freq=24)
    y, x = np.mgrid[0:size, 0:size]
    if kind == "kevlar":
        weave = ((x // 5 + y // 5) % 2).astype(np.float32) * 0.25 + 0.40
        col = np.array(rgb, dtype=np.float32) * (0.78 + 0.36 * weave[..., None]) + (fbm[..., None] - 0.5) * 18
        rough = np.clip(0.58 + 0.16 * (1.0 - weave), 0.42, 0.86)
        metal = np.full((size, size), 0.14, dtype=np.float32)
        hgt = 0.5 * weave + 0.3 * micro
        nstr = 3.2
    elif kind == "armor":
        # Scratched painted tactical plate armor
        camo = np.where(fbm > 0.56, 0.78, 1.0)[..., None]
        col = np.array(rgb, dtype=np.float32) * camo + (micro[..., None] - 0.5) * 20
        rough = np.clip(0.36 + 0.20 * fbm, 0.24, 0.64)
        metal = np.full((size, size), 0.68, dtype=np.float32)
        hgt = 0.4 * micro + 0.35 * fbm
        nstr = 2.4
    elif kind == "cloth":
        rip = (((x % 6) == 0) | ((y % 6) == 0)).astype(np.float32)
        camo = np.where(fbm > 0.54, 0.72, 1.0)[..., None]
        col = np.array(rgb, dtype=np.float32) * camo * (0.90 + 0.12 * rip[..., None])
        rough = np.clip(0.76 + 0.14 * micro, 0.62, 0.94)
        metal = np.full((size, size), 0.02, dtype=np.float32)
        hgt = 0.45 * rip + 0.3 * micro
        nstr = 2.6
    elif kind == "visor":
        col = np.array(rgb, dtype=np.float32) + (micro[..., None] - 0.5) * 12
        rough = np.full((size, size), 0.12, dtype=np.float32)
        metal = np.full((size, size), 0.85, dtype=np.float32)
        hgt = 0.15 * micro
        nstr = 1.0
    else:  # leather / skin
        col = np.array(rgb, dtype=np.float32) + (fbm[..., None] - 0.5) * 18
        rough = np.full((size, size), 0.64, dtype=np.float32)
        metal = np.full((size, size), 0.02, dtype=np.float32)
        hgt = 0.3 * micro
        nstr = 1.6
    ao = np.clip(0.80 + 0.20 * hgt, 0.60, 1.0)
    bc = Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), "RGB")
    arm = Image.fromarray(np.clip(np.stack([ao * 255, rough * 255, metal * 255], axis=-1), 0, 255).astype(np.uint8), "RGB")
    nrm = height_to_normal_pil(hgt, strength=nstr)
    return bc, arm, nrm


def upgrade_operator_textures(path, palette, add_visor_emissive=None, seed_base=11):
    """Enriches all material slots of rigged Quaternius-style operator GLB with PBR textures while keeping rig & anims 100% intact."""
    gltf, bin_buf = read_glb(path)
    cache = {}
    for mi, mat in enumerate(gltf.get("materials", [])):
        mname = mat.get("name", f"mat_{mi}")
        pbr = mat.setdefault("pbrMetallicRoughness", {})
        bcf = pbr.get("baseColorFactor", [0.5, 0.5, 0.5, 1.0])
        spec = palette.get(mname)
        if spec is None:
            rgb = (max(28, int(bcf[0] * 255)), max(28, int(bcf[1] * 255)), max(28, int(bcf[2] * 255)))
            kind = "armor" if ("Grey" in mname or "Main" in mname or "Red" in mname) else ("skin" if "Skin" in mname else "cloth")
        else:
            kind, rgb = spec
        key = (kind, rgb)
        if key not in cache:
            bc, arm, nrm = make_char_tex_set(kind, rgb, size=256, seed=seed_base + mi * 19)
            tx_bc = append_img(gltf, bin_buf, bc, "JPEG")
            tx_arm = append_img(gltf, bin_buf, arm, "JPEG")
            tx_nrm = append_img(gltf, bin_buf, nrm, "PNG")
            cache[key] = (tx_bc, tx_arm, tx_nrm)
        tx_bc, tx_arm, tx_nrm = cache[key]
        pbr["baseColorFactor"] = [1.0, 1.0, 1.0, 1.0]
        pbr["metallicFactor"] = 1.0
        pbr["roughnessFactor"] = 1.0
        pbr["baseColorTexture"] = {"index": tx_bc}
        pbr["metallicRoughnessTexture"] = {"index": tx_arm}
        mat["occlusionTexture"] = {"index": tx_arm}
        mat["normalTexture"] = {"index": tx_nrm}
        if add_visor_emissive and mname in add_visor_emissive:
            mat["emissiveFactor"] = add_visor_emissive[mname]
    write_glb(path, gltf, bin_buf)
    print(f"[CharPBR] Upgraded {path} with {len(cache)} PBR texture sets")


def upgrade_soldier():
    """Fixes Soldier.glb missing ORM & adds clean olive/titanium PBR + emerald tactical visor."""
    gltf, bin_buf = read_glb("assets/models/characters/Soldier.glb")
    # Build tailored ARM texture for Vanguard armor (semi-metallic chest/helm vs matte undersuit)
    bc_arm, arm_tex, nrm_tex = make_char_tex_set("armor", (96, 102, 82), size=256, seed=901)
    # Give Soldier an ARM texture with rich balanced roughness (~0.48) and subtle metallic sheen (~0.45) + high AO (~0.88)
    arm_arr = np.asarray(arm_tex, dtype=np.float32).copy()
    arm_arr[..., 0] = np.clip(225 + (arm_arr[..., 0] - 210) * 0.4, 180, 255)  # AO
    arm_arr[..., 1] = np.clip(122 + (arm_arr[..., 1] - 120) * 0.4, 90, 165)   # Roughness ~0.48
    arm_arr[..., 2] = 110.0                                                    # Metallic ~0.43
    tx_arm = append_img(gltf, bin_buf, Image.fromarray(arm_arr.astype(np.uint8), "RGB"), "JPEG")
    for mat in gltf.get("materials", []):
        pbr = mat.setdefault("pbrMetallicRoughness", {})
        pbr["baseColorFactor"] = [1.0, 1.0, 1.0, 1.0]
        pbr["metallicFactor"] = 1.0
        pbr["roughnessFactor"] = 1.0
        pbr["metallicRoughnessTexture"] = {"index": tx_arm}
        mat["occlusionTexture"] = {"index": tx_arm}
        if "Visor" in mat.get("name", ""):
            pbr["metallicFactor"] = 0.92
            pbr["roughnessFactor"] = 0.14
            mat["emissiveFactor"] = [0.08, 0.38, 0.30]
    write_glb("assets/models/characters/Soldier.glb", gltf, bin_buf)
    print("[CharPBR] Upgraded Soldier.glb with ARM + emissive visor")


def upgrade_cyberunit_ronin():
    """Creates CyberUnit.glb (Ronin) as a full 43-joint animated stealth-cybernetically textured variant of Infiltrator.glb + neon cyan visor!"""
    # Start directly from the rigged 43-joint 17-anim base of Infiltrator.glb so Ronin gets full combat locomotion!
    import shutil
    shutil.copyfile("assets/models/characters/Infiltrator.glb", "assets/models/characters/CyberUnit.glb")
    ronin_palette = {
        "Black": ("kevlar", (22, 25, 32)),
        "Skin": ("cloth", (38, 42, 52)),          # armored cybernetic face-mask instead of bare skin!
        "Grey": ("armor", (44, 50, 62)),           # titanium exo chest & thigh plates
        "Enemy_Red": ("visor", (30, 210, 245)),    # neon cyan cyber-visor & core!
        "DarkGrey": ("kevlar", (30, 34, 42)),
        "Grey2": ("armor", (74, 82, 98)),          # silver-slate blade/trim accents
        "Red": ("visor", (30, 210, 245)),
        "Wood": ("armor", (35, 38, 44)),
        "DarkWood": ("armor", (28, 30, 36)),
        "LightGrey": ("armor", (112, 120, 134)),
    }
    upgrade_operator_textures(
        "assets/models/characters/CyberUnit.glb",
        ronin_palette,
        add_visor_emissive={"Enemy_Red": [0.15, 1.45, 1.85], "Red": [0.15, 1.45, 1.85]},
        seed_base=707,
    )


if __name__ == "__main__":
    #Wait — first strip textures? No, original Trooper/Enforcer/Hazmat/Infiltrator have tx=0, so re-running cleanly:
    # Actually only run if tx == 0 or regenerate cleanly; since we haven't modified them yet, run all 6!
    upgrade_soldier()

    # Note: Enforcer/Hazmat/Infiltrator share skeleton; run on copies safely (first upgrade CyberUnit from raw Infiltrator!)
    upgrade_cyberunit_ronin()

    upgrade_operator_textures("assets/models/characters/Trooper.glb", {
        "Character_Main": ("armor", (64, 78, 92)),     # SWAT Slate-Blue chest armor
        "Pants": ("cloth", (48, 56, 66)),
        "DarkGrey": ("kevlar", (34, 38, 44)),
        "Black": ("kevlar", (24, 26, 30)),
        "Grey": ("armor", (96, 102, 110)),
        "Grey2": ("armor", (128, 134, 140)),
        "LightGrey": ("armor", (148, 152, 158)),
        "Skin": ("skin", (166, 128, 104)),
        "Red": ("visor", (32, 175, 220)),
    }, add_visor_emissive={"Red": [0.12, 0.72, 1.05]}, seed_base=111)

    upgrade_operator_textures("assets/models/characters/Enforcer.glb", {
        "Enemy_Red": ("armor", (152, 124, 82)),        # Coyote Tan EOD Heavy Ballistic Rig
        "Grey": ("armor", (92, 86, 74)),
        "DarkGrey": ("kevlar", (48, 44, 38)),
        "Black": ("kevlar", (28, 28, 30)),
        "Skin": ("skin", (158, 122, 98)),
        "Red": ("visor", (220, 120, 30)),
    }, add_visor_emissive={"Red": [0.95, 0.42, 0.08]}, seed_base=222)

    upgrade_operator_textures("assets/models/characters/Hazmat.glb", {
        "Hazmat_Main": ("cloth", (184, 146, 36)),      # CBRN Protective Mustards-Yellow Suit
        "DarkGrey": ("kevlar", (38, 42, 46)),
        "Black": ("kevlar", (22, 24, 26)),
        "Grey": ("armor", (82, 88, 92)),
        "Red": ("visor", (240, 145, 24)),              # Amber CBRN respirator visor
    }, add_visor_emissive={"Red": [0.85, 0.48, 0.06]}, seed_base=333)

    upgrade_operator_textures("assets/models/characters/Infiltrator.glb", {
        "Black": ("kevlar", (24, 26, 30)),
        "DarkGrey": ("kevlar", (36, 40, 46)),
        "Grey": ("armor", (58, 64, 72)),
        "Enemy_Red": ("armor", (135, 38, 40)),         # SpecOps Crimson Shoulder/Chest Trim
        "Red": ("visor", (235, 45, 50)),               # NVG / Crimson Eye Optics
        "Skin": ("cloth", (34, 36, 42)),               # Balaclava mask
    }, add_visor_emissive={"Red": [1.35, 0.16, 0.16]}, seed_base=444)
