#!/usr/bin/env python3
"""
Downloads genuine photorealistic CC0 3D models & PBR textures from Poly Haven,
CC0 tactical military weapon/attachment GLBs, and Khronos / Three.js sample PBR
human soldier & helmet GLBs into assets/models/realistic/ and assets/textures/pbr/.
Also cleans multi-variant Poly Haven GLTFs so only primary crisp meshes & diffuse
textures are loaded without warnings.
"""

import concurrent.futures
import json
import math
import shutil
import urllib.request
from pathlib import Path

HEADERS = {"User-Agent": "IronlineOpsAssetFetcher/1.0"}
SAL_RAW = "https://raw.githubusercontent.com/Touhid-HZ/shooter-asset-library/main"

POLYHAVEN_MODELS = [
    "bolt_action_rifle_7_62",
    "service_pistol",
    "stick_grenade",
    "fish_knife",
    "ammo_box",
    "old_military_crate",
    "barrel_03",
    "concrete_road_barrier",
    "concrete_road_barrier_02",
    "medical_box",
    "metal_jerrycan_green",
    "metal_toolbox",
    "industrial_storage_cart",
    "covered_car",
]

POLYHAVEN_TEXTURES = [
    "asphalt_02",
    "concrete_wall_006",
    "cracked_concrete_wall",
    "brick_pavement_02",
    "corrugated_iron_02",
    "aerial_sand",
    "large_sandstone_blocks_01",
    "blue_metal_plate",
]

TACTICAL_GLBS = {
    "tactical/assaultrifle-1.glb": f"{SAL_RAW}/assets/weapons/q-guns50-assaultrifle-1.glb",
    "tactical/assaultrifle-2.glb": f"{SAL_RAW}/assets/weapons/q-guns50-assaultrifle-2.glb",
    "tactical/assaultrifle-3.glb": f"{SAL_RAW}/assets/weapons/q-guns50-assaultrifle-3.glb",
    "tactical/bullpup-1.glb": f"{SAL_RAW}/assets/weapons/q-guns50-bullpup-1.glb",
    "tactical/submachinegun-1.glb": f"{SAL_RAW}/assets/weapons/q-guns50-submachinegun-1.glb",
    "tactical/submachinegun-2.glb": f"{SAL_RAW}/assets/weapons/q-guns50-submachinegun-2.glb",
    "tactical/shotgun-1.glb": f"{SAL_RAW}/assets/weapons/q-guns50-shotgun-1.glb",
    "tactical/shotgun-2.glb": f"{SAL_RAW}/assets/weapons/q-guns50-shotgun-2.glb",
    "tactical/shotgun-sawedoff.glb": f"{SAL_RAW}/assets/weapons/q-guns50-shotgun-sawedoff.glb",
    "tactical/sniperrifle-2.glb": f"{SAL_RAW}/assets/weapons/q-guns50-sniperrifle-2.glb",
    "tactical/pistol-2.glb": f"{SAL_RAW}/assets/weapons/q-guns50-pistol-2.glb",
    "tactical/revolver-1.glb": f"{SAL_RAW}/assets/weapons/q-guns50-revolver-1.glb",
    "tactical/bayonet.glb": f"{SAL_RAW}/assets/weapons/q-guns50-bayonet.glb",
    "tactical/scope-1.glb": f"{SAL_RAW}/assets/weapons/q-guns50-scope-1.glb",
    "tactical/scope-2.glb": f"{SAL_RAW}/assets/weapons/q-guns50-scope-2.glb",
    "tactical/scope-3.glb": f"{SAL_RAW}/assets/weapons/q-guns50-scope-3.glb",
    "tactical/silencer-1.glb": f"{SAL_RAW}/assets/weapons/q-guns50-silencer-1.glb",
    "tactical/silencer-long.glb": f"{SAL_RAW}/assets/weapons/q-guns50-silencer-long.glb",
    "tactical/grip.glb": f"{SAL_RAW}/assets/weapons/q-guns50-grip.glb",
    "tactical/suv.glb": f"{SAL_RAW}/assets/vehicles/q-cars-suv.glb",
    "tactical/cop_car.glb": f"{SAL_RAW}/assets/vehicles/q-cars-cop.glb",
}

DIRECT_GLBS = {
    "characters/Soldier.glb": "https://raw.githubusercontent.com/mrdoob/three.js/dev/examples/models/gltf/Soldier.glb",
    "characters/CesiumMan.glb": "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/main/Models/CesiumMan/glTF-Binary/CesiumMan.glb",
    "gear/DamagedHelmet.glb": "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/main/Models/DamagedHelmet/glTF-Binary/DamagedHelmet.glb",
}

FONT_DOWNLOADS = {
    "Rajdhani-Bold.ttf": "https://raw.githubusercontent.com/google/fonts/main/ofl/rajdhani/Rajdhani-Bold.ttf",
    "Rajdhani-SemiBold.ttf": "https://raw.githubusercontent.com/google/fonts/main/ofl/rajdhani/Rajdhani-SemiBold.ttf",
    "Rajdhani-Medium.ttf": "https://raw.githubusercontent.com/google/fonts/main/ofl/rajdhani/Rajdhani-Medium.ttf",
}


def fetch_json(url: str) -> dict:
    req = urllib.request.Request(url, headers=HEADERS)
    return json.loads(urllib.request.urlopen(req, timeout=25).read().decode("utf-8"))


def download_file(url: str, dst: Path) -> int:
    dst.parent.mkdir(parents=True, exist_ok=True)
    req = urllib.request.Request(url, headers=HEADERS)
    data = urllib.request.urlopen(req, timeout=45).read()
    dst.write_bytes(data)
    return len(data)


def clean_polyhaven_gltf(model_id: str, gltf_path: Path) -> None:
    """Keep diffuse, normal, and ARM textures that exist on disk and prune duplicate weapon variants."""
    gltf = json.loads(gltf_path.read_text(encoding="utf-8"))

    # Filter images to only those whose files exist on disk, remapping texture->image indices
    old_images = gltf.get("images", [])
    kept_img_map: dict[int, int] = {}
    new_images = []
    for idx, img in enumerate(old_images):
        uri = img.get("uri", "")
        if uri and (gltf_path.parent / uri).exists():
            kept_img_map[idx] = len(new_images)
            new_images.append(img)

    old_textures = gltf.get("textures", [])
    kept_tex_map: dict[int, int] = {}
    new_textures = []
    for idx, tex in enumerate(old_textures):
        src = tex.get("source")
        if src in kept_img_map:
            tex_copy = dict(tex)
            tex_copy["source"] = kept_img_map[src]
            kept_tex_map[idx] = len(new_textures)
            new_textures.append(tex_copy)

    for mat in gltf.get("materials", []):
        pbr = mat.get("pbrMetallicRoughness", {})
        for key in ("baseColorTexture", "metallicRoughnessTexture"):
            tex_ref = pbr.get(key)
            if tex_ref and tex_ref.get("index") in kept_tex_map:
                tex_ref["index"] = kept_tex_map[tex_ref["index"]]
            else:
                pbr.pop(key, None)
        for key in ("normalTexture", "occlusionTexture"):
            tex_ref = mat.get(key)
            if tex_ref and tex_ref.get("index") in kept_tex_map:
                tex_ref["index"] = kept_tex_map[tex_ref["index"]]
            else:
                mat.pop(key, None)

    if new_images:
        gltf["images"] = new_images
    if new_textures:
        gltf["textures"] = new_textures

    # Clean multi-variant Poly Haven weapons (drop _b variant, loose magazines, loose cartridges)
    drop_prefixes: tuple[str, ...] = ()
    if model_id == "service_pistol":
        drop_prefixes = (
            "service_pistol_pistol_b",
            "service_pistol_slide_b",
            "service_pistol_hammer_b",
            "service_pistol_trigger_b",
            "service_pistol_magazine_loaded",
            "service_pistol_magazine_empty",
            "service_pistol_bullet",
        )
    elif model_id == "bolt_action_rifle_7_62":
        drop_prefixes = (
            "bolt_action_rifle_7_62_bullet_54mm",
            "bolt_action_rifle_7_62_bolt_b",
        )

    if drop_prefixes:
        drop_set = set()
        for idx, node in enumerate(gltf.get("nodes", [])):
            if any(node.get("name", "").startswith(pf) for pf in drop_prefixes):
                drop_set.add(idx)
        for node in gltf.get("nodes", []):
            if "children" in node:
                node["children"] = [c for c in node["children"] if c not in drop_set]
        for idx in drop_set:
            gltf["nodes"][idx].pop("mesh", None)
        for sc in gltf.get("scenes", []):
            if "nodes" in sc:
                sc["nodes"] = [n for n in sc["nodes"] if n not in drop_set]

    gltf_path.write_text(json.dumps(gltf, separators=(",", ":")), encoding="utf-8")


def download_polyhaven_model(model_id: str, out_root: Path) -> list[str]:
    info = fetch_json(f"https://api.polyhaven.com/files/{model_id}")
    gltf_entry = info.get("gltf", {}).get("1k", {}).get("gltf", {})
    url = gltf_entry.get("url")
    if not url:
        return [f"SKIP {model_id}: no 1k gltf"]
    model_dir = out_root / model_id
    gltf_path = model_dir / f"{model_id}.gltf"
    sz = download_file(url, gltf_path)
    logs = [f"{model_id}/{model_id}.gltf ({sz} B)"]
    for inc_rel, inc_info in gltf_entry.get("include", {}).items():
        if inc_rel.endswith(".bin") or "_diff_" in inc_rel or "_nor_gl_" in inc_rel or "_arm_" in inc_rel:
            isz = download_file(inc_info["url"], model_dir / inc_rel)
            logs.append(f"  {model_id}/{inc_rel} ({isz} B)")
    clean_polyhaven_gltf(model_id, gltf_path)
    return logs


def download_polyhaven_texture(tex_id: str, tex_root: Path) -> str:
    info = fetch_json(f"https://api.polyhaven.com/files/{tex_id}")
    results = []
    for ch_key, suffix in (("Diffuse", "diff"), ("nor_gl", "nor_gl"), ("arm", "arm")):
        entry = info.get(ch_key, {}).get("1k", {}).get("jpg") or info.get(ch_key, {}).get("1k", {}).get("png")
        if not entry:
            continue
        ext = Path(entry["url"]).suffix
        sz = download_file(entry["url"], tex_root / f"{tex_id}_{suffix}_1k{ext}")
        results.append(f"{suffix}({sz // 1024}KB)")
    if not results:
        return f"SKIP tex {tex_id}"
    return f"tex/{tex_id}: " + ", ".join(results)


def main() -> None:
    proj = Path(__file__).resolve().parents[2]
    model_root = proj / "assets" / "models" / "realistic"
    tex_root = proj / "assets" / "textures" / "pbr"
    font_root = proj / "assets" / "fonts"

    # Remove oversized 19MB rock scan if left from earlier run
    heavy_rock = model_root / "coast_rocks_01"
    if heavy_rock.exists():
        shutil.rmtree(heavy_rock, ignore_errors=True)

    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
        m_futs = [pool.submit(download_polyhaven_model, mid, model_root) for mid in POLYHAVEN_MODELS]
        t_futs = [pool.submit(download_polyhaven_texture, tid, tex_root) for tid in POLYHAVEN_TEXTURES]
        g_futs = [
            pool.submit(lambda r=rel, u=url: f"{r} ({download_file(u, model_root / r)} B)")
            for rel, url in {**TACTICAL_GLBS, **DIRECT_GLBS}.items()
        ]
        f_futs = [
            pool.submit(lambda r=rel, u=url: f"fonts/{r} ({download_file(u, font_root / r)} B)")
            for rel, url in FONT_DOWNLOADS.items()
        ]
        for f in concurrent.futures.as_completed(m_futs):
            for line in f.result():
                print(line)
        for f in concurrent.futures.as_completed(t_futs):
            print(f.result())
        for f in concurrent.futures.as_completed(g_futs):
            print(f.result())
        for f in concurrent.futures.as_completed(f_futs):
            print(f.result())
    print("Done! All realistic CC0/open PBR assets & textures downloaded cleanly.")


if __name__ == "__main__":
    main()
