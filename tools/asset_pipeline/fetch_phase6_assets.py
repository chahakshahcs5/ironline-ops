#!/usr/bin/env python3
"""Downloads and packs genuine CC0 3D models, PBR textures, HDRI skies, and studio audio for Phase 6."""
import concurrent.futures
import io
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from download_polyhaven_pbr import optimize_gltf_to_glb  # noqa: E402
from PIL import Image  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
CACHE = Path(os.environ.get("IRONLINE_ASSET_CACHE") or (Path(tempfile.gettempdir()) / "ironline_asset_cache" / "phase6"))
HEADERS = {"User-Agent": "IronlineOpsPhase6Fetcher/1.0"}

FFSFX_RAW = "https://raw.githubusercontent.com/buddingmonkey/FreeFirearmsSFXLibrary/main"
FPSKIT_RAW = "https://raw.githubusercontent.com/petroulacl/fps-asset-kit/main"
GUNLIB_RAW = "https://raw.githubusercontent.com/Deases/GunLib/main"
SAL_RAW = "https://raw.githubusercontent.com/Touhid-HZ/shooter-asset-library/main"

# 1. Poly Haven CC0 1K HDRIs -> assets/textures/env/
PH_HDRIS = {
    "snow_field": "snow_field_1k.hdr",
    "docklands_02": "docklands_02_1k.hdr",
    "industrial_sunset_02": "industrial_sunset_02_1k.hdr",
    "rooftop_night": "rooftop_night_1k.hdr",
    "derelict_highway_noon": "derelict_highway_noon_1k.hdr",
}

# 2. Poly Haven CC0 512px PBR surfaces -> assets/textures/pbr/
PH_TEXTURES = [
    "snow_03",
    "asphalt_snow",
    "anti_slip_concrete",
    "rusty_metal_grid",
    "worn_corrugated_iron",
]

# 3. Poly Haven CC0 3D photogrammetry scans -> organized GLBs
PH_MODELS = [
    ("antique_katana_01", "assets/models/weapons/melee/katana.glb", 2600, None),
    ("hatchet", "assets/models/weapons/melee/hatchet.glb", 2200, None),
    ("propane_tank", "assets/models/props/industrial/propane_tank.glb", 2200, None),
    ("portable_generator", "assets/models/props/industrial/generator.glb", 3200, None),
    ("vintage_radio_transceiver", "assets/models/props/tactical/field_radio.glb", 2600, None),
    ("korean_fire_extinguisher_01", "assets/models/props/industrial/fire_extinguisher.glb", 2200, None),
    ("security_camera_01", "assets/models/props/industrial/security_camera.glb", 1800, None),
    ("flood_lights", "assets/models/props/industrial/flood_lights.glb", 2600, None),
    ("exterior_aircon_unit", "assets/models/props/industrial/aircon_unit.glb", 2400, None),
    ("fir_tree_01", "assets/models/props/environment/fir_tree.glb", 3200, None),
    ("wooden_military_crate", "assets/models/props/tactical/military_crate_wood.glb", 2600, None),
]

# 4. Flat Guns West / Kenney / Quaternius CC0 GLBs
REMOTE_GLBS = {
    "Rifle_Battle_West.glb": f"{FPSKIT_RAW}/weapons/flat_guns_west/Flat%20Guns%20West/GLB/Rifle_Battle_West.glb",
    "Shotgun_Auto_West.glb": f"{FPSKIT_RAW}/weapons/flat_guns_west/Flat%20Guns%20West/GLB/Shotgun_Auto_West.glb",
    "Sniper_Material_West.glb": f"{FPSKIT_RAW}/weapons/flat_guns_west/Flat%20Guns%20West/GLB/Sniper_Material_West.glb",
    "k-weapon-rocketlaunchermodern.glb": f"{SAL_RAW}/assets/weapons/k-weapon-rocketlaunchermodern.glb",
    "q-guns50-flashlight.glb": f"{SAL_RAW}/assets/weapons/q-guns50-flashlight.glb",
    "q-guns50-bipod.glb": f"{SAL_RAW}/assets/weapons/q-guns50-bipod.glb",
    "q-toonshooter-character-soldier.glb": f"{SAL_RAW}/assets/characters/q-toonshooter-character-soldier.glb",
}

# 5. Direct CC0 Audio Sources (strictly CC0-1.0 verified; zero NC files)
AUDIO_DOWNLOADS = {
    # FreeFirearmsSFXLibrary (CC0-1.0)
    "ar15_near.wav": f"{FFSFX_RAW}/Prepared%20SFX/AR-15/D_32P.wav",
    "ak47_near.wav": f"{FFSFX_RAW}/Prepared%20SFX/AK-47/C_28P.wav",
    "m45_smg_near.wav": f"{FFSFX_RAW}/Prepared%20SFX/Carl%20Gustav%20M45/G_31P.wav",
    "mossberg_near.wav": f"{FFSFX_RAW}/Prepared%20SFX/Mossberg/N_30P.wav",
    "tikka_near.wav": f"{FFSFX_RAW}/Prepared%20SFX/Tikka/W_29P.wav",
    "ppq_pistol_near.wav": f"{FFSFX_RAW}/Prepared%20SFX/Walther%20PPQ/X_39P.wav",
    "1911_near.wav": f"{FFSFX_RAW}/Prepared%20SFX/1911/A_42P.wav",
    "suppressed_22_master.wav": f"{FFSFX_RAW}/Master%20Tracks/Marvel%20Suppressed%20.22%20Handgun/J_4.wav",
    "ak_reload_master.wav": f"{FFSFX_RAW}/Master%20Tracks/AK-47/C_13.wav",
    "bolt_rack_master.wav": f"{FFSFX_RAW}/Master%20Tracks/Savage%2010%20.300%20Blackout/T_13.wav",
    # Deases/GunLib strictly CC0-1.0 tracks (checked line-by-line in GunLib README)
    "gunlib_explosion.ogg": f"{GUNLIB_RAW}/sounds/explosion.ogg",
    "gunlib_rpg_shot.ogg": f"{GUNLIB_RAW}/sounds/rpg_shot.ogg",
    "gunlib_rpg_reload.ogg": f"{GUNLIB_RAW}/sounds/rpg_reload.ogg",
    "gunlib_awp_reload.ogg": f"{GUNLIB_RAW}/sounds/awp_reload.ogg",
    "gunlib_ak47_reload.ogg": f"{GUNLIB_RAW}/sounds/ak47_reload.ogg",
    "gunlib_ak47_click.ogg": f"{GUNLIB_RAW}/sounds/ak47_click.ogg",
    "gunlib_flashbang.ogg": f"{GUNLIB_RAW}/sounds/flashbang_boom.ogg",
    "gunlib_smoke_hiss.ogg": f"{GUNLIB_RAW}/sounds/smoke_hiss.ogg",
    "gunlib_grenade_throw.ogg": f"{GUNLIB_RAW}/sounds/grenade_throw.ogg",
    "gunlib_ak47_silenced.ogg": f"{GUNLIB_RAW}/sounds/ak47_silenced.ogg",
    # Fantozzi Footsteps (CC0)
    "Fantozzi-SandL1.ogg": f"{FPSKIT_RAW}/sfx/footsteps/Fantozzi-footsteps/ogg/Fantozzi-SandL1.ogg",
    "Fantozzi-SandL2.ogg": f"{FPSKIT_RAW}/sfx/footsteps/Fantozzi-footsteps/ogg/Fantozzi-SandL2.ogg",
    "Fantozzi-SandR1.ogg": f"{FPSKIT_RAW}/sfx/footsteps/Fantozzi-footsteps/ogg/Fantozzi-SandR1.ogg",
    "Fantozzi-SandR2.ogg": f"{FPSKIT_RAW}/sfx/footsteps/Fantozzi-footsteps/ogg/Fantozzi-SandR2.ogg",
    "Fantozzi-StoneL1.ogg": f"{FPSKIT_RAW}/sfx/footsteps/Fantozzi-footsteps/ogg/Fantozzi-StoneL1.ogg",
    "Fantozzi-StoneR1.ogg": f"{FPSKIT_RAW}/sfx/footsteps/Fantozzi-footsteps/ogg/Fantozzi-StoneR1.ogg",
    # OpenGameArt CC0 Audio Packs (rubberduck 80 CC0 RPG SFX, 50 CC0 Sci-Fi SFX, RPG Sound Pack)
    "80_cc0_rpg_sfx.zip": "https://opengameart.org/sites/default/files/80-CC0-RPG-SFX_0.zip",
    "50_cc0_scifi_sfx.zip": "https://opengameart.org/sites/default/files/sci-fi-sfx.zip",
    "rpg_sound_pack.zip": "https://opengameart.org/sites/default/files/rpg_sound_pack.zip",
}


def download_cached(url: str, dst: Path) -> Path:
    if dst.exists() and dst.stat().st_size > 128:
        return dst
    dst.parent.mkdir(parents=True, exist_ok=True)
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=60) as r:
        data = r.read()
    dst.write_bytes(data)
    return dst


def fetch_json(url: str) -> dict:
    return json.loads(urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS), timeout=30).read().decode("utf-8"))


def download_all():
    CACHE.mkdir(parents=True, exist_ok=True)

    # 1. HDRIs
    env_dir = ROOT / "assets" / "textures" / "env"
    env_dir.mkdir(parents=True, exist_ok=True)
    for hid, out_name in PH_HDRIS.items():
        dst = env_dir / out_name
        if not dst.exists():
            info = fetch_json(f"https://api.polyhaven.com/files/{hid}")
            url = info["hdri"]["1k"]["hdr"]["url"]
            download_cached(url, dst)
            print(f"[HDRI] {out_name} ({dst.stat().st_size // 1024} KB)")
        else:
            print(f"[HDRI] {out_name} cached")

    # 2. Poly Haven PBR Texture sets (512px diff/arm/nor_gl)
    pbr_dir = ROOT / "assets" / "textures" / "pbr"
    for tid in PH_TEXTURES:
        tdir = pbr_dir / tid
        tdir.mkdir(parents=True, exist_ok=True)
        bc_p = tdir / "diff_512.jpg"
        nrm_p = tdir / "nor_gl_512.png"
        arm_p = tdir / "arm_512.jpg"
        if bc_p.exists() and nrm_p.exists() and arm_p.exists():
            print(f"[Tex] {tid} cached")
            continue
        files = fetch_json(f"https://api.polyhaven.com/files/{tid}")
        for key, out_p, is_png in (("Diffuse", bc_p, False), ("nor_gl", nrm_p, True), ("arm", arm_p, False)):
            sec = files[key]["1k"]
            url = sec["jpg"]["url"] if "jpg" in sec else sec["png"]["url"]
            raw = urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS), timeout=30).read()
            im = Image.open(io.BytesIO(raw)).convert("RGB")
            if im.size[0] > 512:
                im = im.resize((512, 512), Image.Resampling.LANCZOS)
            if is_png:
                im.save(out_p, format="PNG", optimize=True)
            else:
                im.save(out_p, format="JPEG", quality=88, optimize=True)
        print(f"[Tex] {tid} ok")

    # 3. Parallel downloads of audio & remote GLBs
    tasks = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        for fn, url in AUDIO_DOWNLOADS.items():
            tasks.append(("aud", fn, ex.submit(download_cached, url, CACHE / "audio_src" / fn)))
        for fn, url in REMOTE_GLBS.items():
            tasks.append(("glb", fn, ex.submit(download_cached, url, CACHE / "glb_src" / fn)))
        for kind, fn, fut in tasks:
            try:
                p = fut.result()
                print(f"[{kind}] {fn} ({p.stat().st_size // 1024} KB)")
            except Exception as e:
                print(f"[{kind}] ERR {fn}: {e}")

    # 4. Poly Haven 3D models -> optimized GLBs
    for pid, out_rel, tris, rot_deg in PH_MODELS:
        out_glb = ROOT / out_rel
        if out_glb.exists():
            print(f"[Model] {out_rel} cached")
            continue
        pdir = CACHE / "ph_models" / pid
        pdir.mkdir(parents=True, exist_ok=True)
        files = fetch_json(f"https://api.polyhaven.com/files/{pid}")
        ginfo = files["gltf"]["1k"]["gltf"]
        gpath = pdir / f"{pid}_1k.gltf"
        download_cached(ginfo["url"], gpath)
        for rel, finfo in ginfo.get("include", {}).items():
            download_cached(finfo["url"], pdir / rel)
        optimize_gltf_to_glb(str(gpath), str(out_glb), target_tris=tris, max_tex=512, rot_deg=rot_deg)

    # 5. Inspect archive entries & remote GLB orientations
    for zname in ("80_cc0_rpg_sfx.zip", "50_cc0_scifi_sfx.zip", "rpg_sound_pack.zip"):
        zp = CACHE / "audio_src" / zname
        if zp.exists():
            with zipfile.ZipFile(zp, "r") as zf:
                names = [n for n in zf.namelist() if n.lower().endswith((".wav", ".ogg", ".flac"))]
                print(f"ZIP {zname}: {len(names)} audio files -> sample: {names[:35]}")

    for fn in REMOTE_GLBS:
        gp = CACHE / "glb_src" / fn
        if not gp.exists():
            continue
        with open(gp, "rb") as f:
            f.read(12)
            clen, _ = struct.unpack("<2I", f.read(8))
            g = json.loads(f.read(clen).decode("utf-8"))
        mesh_nodes = [(i, n.get("name"), n.get("translation"), n.get("rotation")) for i, n in enumerate(g.get("nodes", [])) if "mesh" in n]
        print(f"GLB {fn}: mesh_nodes={mesh_nodes[:6]}")


if __name__ == "__main__":
    download_all()
