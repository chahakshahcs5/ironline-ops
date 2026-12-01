#!/usr/bin/env python3
"""
Phase 10 Real CC0 Asset Fetcher & Installer.
Downloads genuine CC0-1.0 / Public Domain 3D models, PBR textures, HDRI skies,
optical reticle sprites, VFX sprites, pattern overlays, firearm audio, and
Kenney Voiceover announcer/callout packs. Zero procedural asset generation.
"""

from __future__ import annotations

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
CACHE = Path(os.environ.get("IRONLINE_ASSET_CACHE") or (Path(tempfile.gettempdir()) / "ironline_asset_cache" / "phase10"))
HEADERS = {"User-Agent": "IronlineOpsPhase10Fetcher/1.0"}

KENNEY_RAW = "https://raw.githubusercontent.com/shorepine/kenney/main"
SNOW_RAW = "https://raw.githubusercontent.com/Snowdrama/KenneyAssetPack/main"
SAL_RAW = "https://raw.githubusercontent.com/Touhid-HZ/shooter-asset-library/main"
KAY_ADV_RAW = "https://raw.githubusercontent.com/KayKit-Game-Assets/KayKit-Character-Pack-Adventures-1.0/main/addons/kaykit_character_pack_adventures/Assets/gltf"
KAY_SPACE_RAW = "https://raw.githubusercontent.com/KayKit-Game-Assets/KayKit-Space-Base-Bits-1.0/main/addons/kaykit_space_base_bits/Assets/gltf"
GUNLIB_RAW = "https://raw.githubusercontent.com/Deases/GunLib/main"
SFX_RAW = "https://raw.githubusercontent.com/Mcamento8/open-game-sfx-index/main"

# 1. Poly Haven CC0 1K HDRIs -> assets/textures/env/
PH_HDRIS = {
    "concrete_tunnel_02": "concrete_tunnel_02_1k.hdr",
    "homecoming_center_rooftop": "homecoming_center_rooftop_1k.hdr",
    "forest_grove": "forest_grove_1k.hdr",
}

# 2. Poly Haven CC0 512px PBR surfaces -> assets/textures/pbr/
PH_TEXTURES = [
    "concrete_moss",
    "dashed_anti_skid_tiles",
    "box_profile_metal_sheet",
    "concrete_panels",
    "damaged_concrete_floor",
    "fabric_pattern_05",
    "fabric_pattern_07",
]

# 3. Poly Haven CC0 3D photogrammetry scans -> assets/models/props/
PH_MODELS = [
    ("modular_chainlink_fence", "assets/models/props/industrial/chainlink_fence.glb", 2600, None),
    ("mounted_fluorescent_lights", "assets/models/props/industrial/fluorescent_light.glb", 1800, None),
    ("modular_airduct_rectangular_01", "assets/models/props/industrial/airduct_rect.glb", 2000, None),
    ("worn_metal_rack", "assets/models/props/industrial/metal_rack.glb", 2600, None),
    ("hand_truck", "assets/models/props/industrial/hand_truck.glb", 2200, None),
    ("fern_02", "assets/models/props/environment/fern.glb", 2200, None),
    ("rock_moss_set_01", "assets/models/props/environment/rock_moss.glb", 2400, None),
    ("shrub_02", "assets/models/props/environment/shrub_hedge.glb", 2400, None),
    ("planter_box_01", "assets/models/props/environment/planter_box.glb", 2000, None),
    ("potted_plant_04", "assets/models/props/environment/potted_plant.glb", 2000, None),
]

# 4. Direct CC0 3D files (cached before optimize_gltf_to_glb / rig-clean)
GLTF_BUNDLES = {
    "kay_crossbow": (
        f"{KAY_ADV_RAW}/crossbow_2handed.gltf",
        [f"{KAY_ADV_RAW}/crossbow_2handed.bin", f"{KAY_ADV_RAW}/rogue_texture.png"],
    ),
    "kay_bolt": (
        f"{KAY_ADV_RAW}/arrow.gltf",
        [f"{KAY_ADV_RAW}/arrow.bin", f"{KAY_ADV_RAW}/rogue_texture.png"],
    ),
    "kay_lander": (
        f"{KAY_SPACE_RAW}/lander_A.gltf",
        [f"{KAY_SPACE_RAW}/lander_A.bin", f"{KAY_SPACE_RAW}/spacebits_texture.png"],
    ),
    "kenney_comp": (
        f"{KENNEY_RAW}/3d/blaster/silencer-small.glb",
        [f"{KENNEY_RAW}/3d/blaster/Textures/colormap.png"],
    ),
    "kenney_scope_var": (
        f"{KENNEY_RAW}/3d/blaster/scope-large-b.glb",
        [f"{KENNEY_RAW}/3d/blaster/Textures/colormap.png"],
    ),
    "k_subway_car": (
        f"{KENNEY_RAW}/3d/train/train-carriage-box.glb",
        [f"{KENNEY_RAW}/3d/train/Textures/colormap.png"],
    ),
}

REMOTE_GLBS = {
    "kenney_m320.glb": f"{KENNEY_RAW}/3d/weapon/machinegunLauncher.glb",
    "q_bayonet2.glb": f"{SAL_RAW}/assets/weapons/q-guns50-bayonet-2.glb",
    "q_ir_peq.glb": f"{SAL_RAW}/assets/weapons/q-guns50-silencer-short.glb",
    "q_mine.glb": f"{SAL_RAW}/assets/sci-fi/q-scifi-ess-prop-mine.glb",
    "q_emp.glb": f"{SAL_RAW}/assets/sci-fi/q-scifi-ess-prop-grenade.glb",
    "k_jammer.glb": f"{SAL_RAW}/assets/sci-fi/k-space-turret-single.glb",
    "q_trauma.glb": f"{SAL_RAW}/assets/sci-fi/q-scifi-ess-prop-crate-tarp.glb",
    "q_eyedrone.glb": f"{SAL_RAW}/assets/sci-fi/q-scifi-ess-enemy-eyedrone.glb",
    "q_infected.glb": f"{SAL_RAW}/assets/characters/q-toonshooter-character-enemy.glb",
    "q_juggernaut.glb": f"{SAL_RAW}/assets/enemies/q-toonshooter-b-orc.glb",
}

# 5. Direct CC0 2D textures (Camo pattern overlays, Scope reticles, VFX sprites)
REMOTE_2D = {
    # Kenney PatternPack CC0 camo textures -> assets/textures/camos/
    "assets/textures/camos/camo_chevron.png": f"{SNOW_RAW}/Effects/PatternPack/PNG/Default/pattern_07.png",
    "assets/textures/camos/camo_digital.png": f"{SNOW_RAW}/Effects/PatternPack/PNG/Default/pattern_49.png",
    "assets/textures/camos/camo_hex.png": f"{SNOW_RAW}/Effects/PatternPack/PNG/Default/pattern_72.png",
    "assets/textures/camos/camo_obsidian.png": f"{SNOW_RAW}/Effects/PatternPack/PNG/Default/pattern_79.png",
    "assets/textures/camos/camo_tiger.png": f"{SNOW_RAW}/Effects/PatternPack/PNG/Default/pattern_83.png",
    # Kenney CrosshairPack CC0 reticle sprites -> assets/textures/ui/
    "assets/textures/ui/reticle_mildot.png": f"{SNOW_RAW}/UI/CrosshairPack/PNG/Outline%20(2%C3%97)/crosshair-047.png",
    "assets/textures/ui/reticle_holo.png": f"{SNOW_RAW}/UI/CrosshairPack/PNG/Outline%20(2%C3%97)/crosshair-051.png",
    "assets/textures/ui/reticle_acog.png": f"{SNOW_RAW}/UI/CrosshairPack/PNG/Outline%20(2%C3%97)/crosshair-067.png",
    "assets/textures/ui/reticle_thermal.png": f"{SNOW_RAW}/UI/CrosshairPack/PNG/Outline%20(2%C3%97)/crosshair-082.png",
    "assets/textures/ui/reticle_crossbow.png": f"{SNOW_RAW}/UI/CrosshairPack/PNG/Outline%20(2%C3%97)/crosshair-153.png",
    # Kenney Particle Pack CC0 VFX sprites -> assets/textures/vfx/
    "assets/textures/vfx/emp_arc.png": f"{KENNEY_RAW}/2d/Particle%20Pack/PNG%20(Transparent)/spark_05.png",
    "assets/textures/vfx/corrosive_bubble.png": f"{KENNEY_RAW}/2d/Particle%20Pack/PNG%20(Transparent)/circle_02.png",
    "assets/textures/vfx/snowflake.png": f"{KENNEY_RAW}/2d/Particle%20Pack/PNG%20(Transparent)/star_08.png",
    "assets/textures/vfx/slash_arc.png": f"{KENNEY_RAW}/2d/Particle%20Pack/PNG%20(Transparent)/slash_01.png",
}

# 6. Direct CC0 Audio (Weapon SFX, Sci-Fi gadgets, Zombie groans, Kenney Voiceover Pack)
AUDIO_JOBS = [
    # Weapon & Combat SFX
    ("shot_50bmg.ogg", f"{GUNLIB_RAW}/sounds/awp_shot.ogg", "assets/audio/shot_50bmg.wav", 1.55, True),
    ("shot_deagle.ogg", f"{GUNLIB_RAW}/sounds/deagle_shot.ogg", "assets/audio/shot_deagle.wav", 1.05, True),
    ("shot_autoshotgun.ogg", f"{GUNLIB_RAW}/sounds/remington_shot.ogg", "assets/audio/shot_autoshotgun.wav", 1.15, True),
    ("shot_crossbow.wav", f"{SFX_RAW}/audio/oga-battle/battle_sound_effects/Bow.wav", "assets/audio/shot_crossbow.wav", 0.90, True),
    ("melee_katana.wav", f"{SFX_RAW}/audio/oga-battle/battle_sound_effects/swish_2.wav", "assets/audio/melee_katana.wav", 0.55, True),
    ("reload_sniper.ogg", f"{GUNLIB_RAW}/sounds/awp_reload.ogg", "assets/audio/reload_sniper.wav", 2.10, True),
    ("reload_pistol.ogg", f"{GUNLIB_RAW}/sounds/deagle_reload.ogg", "assets/audio/reload_pistol.wav", 1.45, True),
    ("door_open.ogg", f"{SFX_RAW}/audio/sci-fi-sounds/doorOpen_000.ogg", "assets/audio/door_open.wav", 0.95, True),
    ("door_close.ogg", f"{SFX_RAW}/audio/sci-fi-sounds/doorClose_000.ogg", "assets/audio/door_close.wav", 0.95, True),
    ("emp_pulse.ogg", f"{SFX_RAW}/audio/sci-fi-sounds/forceField_002.ogg", "assets/audio/emp_pulse.wav", 1.35, True),
    ("jammer_hum.ogg", f"{SFX_RAW}/audio/sci-fi-sounds/computerNoise_001.ogg", "assets/audio/jammer_hum.wav", 1.40, True),
    ("zombie_groan.wav", f"{SFX_RAW}/audio/oga-zombies/zombies/zombie-3.wav", "assets/audio/zombie_groan.wav", 1.35, True),
    # Kenney Voiceover Pack (CC0) -> assets/audio/vo/
    ("vo_ready.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/ready.ogg", "assets/audio/vo/vo_ready.wav", 1.25, True),
    ("vo_go.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/go.ogg", "assets/audio/vo/vo_go.wav", 1.00, True),
    ("vo_final_round.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/final_round.ogg", "assets/audio/vo/vo_final_round.wav", 1.65, True),
    ("vo_mission_completed.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/mission_completed.ogg", "assets/audio/vo/vo_mission_completed.wav", 1.85, True),
    ("vo_mission_failed.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/mission_failed.ogg", "assets/audio/vo/vo_mission_failed.wav", 1.85, True),
    ("vo_objective_achieved.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/objective_achieved.ogg", "assets/audio/vo/vo_objective_achieved.wav", 1.85, True),
    ("vo_you_win.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/you_win.ogg", "assets/audio/vo/vo_you_win.wav", 1.50, True),
    ("vo_you_lose.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/you_lose.ogg", "assets/audio/vo/vo_you_lose.wav", 1.50, True),
    ("vo_sudden_death.ogg", f"{SFX_RAW}/audio/voiceover-pack-fighter/sudden_death.ogg", "assets/audio/vo/vo_sudden_death.wav", 1.75, True),
    ("vo_reloading.ogg", f"{SFX_RAW}/audio/voiceover-pack/Male/war_reloading.ogg", "assets/audio/vo/vo_reloading.wav", 1.50, True),
    ("vo_frag_out.ogg", f"{SFX_RAW}/audio/voiceover-pack/Male/war_fire_in_the_hole.ogg", "assets/audio/vo/vo_frag_out.wav", 1.65, True),
    ("vo_medic.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/war_medic.ogg", "assets/audio/vo/vo_medic.wav", 1.40, True),
    ("vo_target_down.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/war_target_destroyed.ogg", "assets/audio/vo/vo_target_down.wav", 1.65, True),
    ("vo_cover_me.ogg", f"{SFX_RAW}/audio/voiceover-pack/Male/war_cover_me.ogg", "assets/audio/vo/vo_cover_me.wav", 1.50, True),
    ("vo_sniper.ogg", f"{SFX_RAW}/audio/voiceover-pack/Female/war_sniper.ogg", "assets/audio/vo/vo_sniper.wav", 1.35, True),
]


def find_ffmpeg() -> str:
    exe = shutil.which("ffmpeg")
    if exe:
        return exe
    winget_root = Path.home() / "AppData/Local/Microsoft/WinGet/Packages"
    for p in winget_root.glob("Gyan.FFmpeg*/**/ffmpeg.exe"):
        return str(p)
    raise FileNotFoundError("ffmpeg.exe not found on PATH or WinGet packages")


def download_cached(url: str, dst: Path) -> Path:
    if dst.exists() and dst.stat().st_size > 128:
        return dst
    dst.parent.mkdir(parents=True, exist_ok=True)
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=45) as r:
        data = r.read()
    dst.write_bytes(data)
    return dst


def fetch_json(url: str) -> dict:
    return json.loads(urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS), timeout=25).read().decode("utf-8"))


def strip_glued_nodes_keep_rig(src_glb: Path, dst_glb: Path, drop_names: set[str]) -> None:
    raw = src_glb.read_bytes()
    clen, _ = struct.unpack("<2I", raw[12:20])
    gltf = json.loads(raw[20:20 + clen].decode("utf-8"))
    blen, _ = struct.unpack("<2I", raw[20 + clen:28 + clen])
    bin_buf = bytearray(raw[28 + clen:28 + clen + blen])

    drop_idx = {i for i, n in enumerate(gltf.get("nodes", [])) if n.get("name") in drop_names}
    for n in gltf.get("nodes", []):
        if "children" in n:
            n["children"] = [c for c in n["children"] if c not in drop_idx]
    for i in drop_idx:
        gltf["nodes"][i].pop("mesh", None)
    for sc in gltf.get("scenes", []):
        if "nodes" in sc:
            sc["nodes"] = [n for n in sc["nodes"] if n not in drop_idx]

    while len(bin_buf) % 4 != 0:
        bin_buf.append(0)
    gltf["buffers"] = [{"byteLength": len(bin_buf)}]
    jb = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(jb) % 4 != 0:
        jb += b" "
    tot = 12 + 8 + len(jb) + 8 + len(bin_buf)
    dst_glb.parent.mkdir(parents=True, exist_ok=True)
    with open(dst_glb, "wb") as f:
        f.write(struct.pack("<3I", 0x46546C67, 2, tot))
        f.write(struct.pack("<2I", len(jb), 0x4E4F534A))
        f.write(jb)
        f.write(struct.pack("<2I", len(bin_buf), 0x004E4942))
        f.write(bin_buf)


def export_wav(ffmpeg_exe: str, src: Path, dst: Path, max_dur_s: float, trim_start: bool) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    af = []
    if trim_start:
        af.append("silenceremove=start_periods=1:start_duration=0.001:start_threshold=-40dB")
    af.append(f"atrim=0:{max_dur_s:.3f},asetpts=PTS-STARTPTS")
    af.append("loudnorm=I=-14:TP=-1.5:LRA=7")
    af.append(f"afade=t=out:st={max(0.10, max_dur_s - 0.08):.3f}:d=0.08")
    subprocess.run(
        [ffmpeg_exe, "-y", "-hide_banner", "-loglevel", "error", "-i", str(src), "-ac", "1", "-ar", "44100", "-af", ",".join(af), "-c:a", "pcm_s16le", str(dst)],
        check=True,
    )


def main() -> int:
    CACHE.mkdir(parents=True, exist_ok=True)
    ffmpeg_exe = find_ffmpeg()
    print(f"[Phase10] Using ffmpeg: {ffmpeg_exe}", flush=True)

    # 1. Poly Haven HDRIs
    env_dir = ROOT / "assets" / "textures" / "env"
    env_dir.mkdir(parents=True, exist_ok=True)
    for hid, out_name in PH_HDRIS.items():
        dst = env_dir / out_name
        if not dst.exists():
            info = fetch_json(f"https://api.polyhaven.com/files/{hid}")
            url = info["hdri"]["1k"]["hdr"]["url"]
            download_cached(url, dst)
            print(f"[HDRI] {out_name} ({dst.stat().st_size // 1024} KB)", flush=True)
        else:
            print(f"[HDRI] {out_name} cached", flush=True)

    # 2. Poly Haven 512px PBR textures
    pbr_dir = ROOT / "assets" / "textures" / "pbr"
    for tid in PH_TEXTURES:
        tdir = pbr_dir / tid
        tdir.mkdir(parents=True, exist_ok=True)
        bc_p, nrm_p, arm_p = tdir / "diff_512.jpg", tdir / "nor_gl_512.png", tdir / "arm_512.jpg"
        if bc_p.exists() and nrm_p.exists() and arm_p.exists():
            print(f"[Tex] {tid} cached", flush=True)
            continue
        files = fetch_json(f"https://api.polyhaven.com/files/{tid}")
        diff_key = next((k for k in ("Diffuse", "col_01", "col_1", "Color", "diff") if k in files), None)
        if diff_key is None:
            raise KeyError(f"No diffuse channel found for {tid}: {list(files.keys())}")
        for key, out_p, is_png in ((diff_key, bc_p, False), ("nor_gl", nrm_p, True), ("arm", arm_p, False)):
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
        print(f"[Tex] {tid} ok", flush=True)

    # Also copy scanned PBR diffuse textures as realistic weapon camo overlays (non-procedural)
    camos_dir = ROOT / "assets" / "textures" / "camos"
    camos_dir.mkdir(parents=True, exist_ok=True)
    for src_tid, dst_name in (
        ("concrete_moss", "camo_woodland_moss.png"),
        ("fabric_pattern_05", "camo_slate_weave.png"),
        ("fabric_pattern_07", "camo_crimson_weave.png"),
    ):
        src_jpg = pbr_dir / src_tid / "diff_512.jpg"
        if src_jpg.exists():
            Image.open(src_jpg).convert("RGBA").resize((256, 256), Image.Resampling.LANCZOS).save(camos_dir / dst_name, format="PNG", optimize=True)

    # 3. Parallel downloads for GLTF bundles, remote GLBs, 2D sprites, and Audio sources
    tasks = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=10) as ex:
        for bname, (main_u, extra_us) in GLTF_BUNDLES.items():
            bdir = CACHE / "bundles" / bname
            for u in [main_u] + extra_us:
                rel_name = u.split("/")[-1]
                sub = "Textures" if "/Textures/" in u else ""
                dst = (bdir / sub / rel_name) if sub else (bdir / rel_name)
                tasks.append(("bundle", f"{bname}/{rel_name}", ex.submit(download_cached, u, dst)))
        for fn, u in REMOTE_GLBS.items():
            tasks.append(("glb", fn, ex.submit(download_cached, u, CACHE / "glb_src" / fn)))
        for rel_out, u in REMOTE_2D.items():
            tasks.append(("2d", rel_out, ex.submit(download_cached, u, ROOT / rel_out)))
        for cache_fn, u, _, _, _ in AUDIO_JOBS:
            tasks.append(("aud", cache_fn, ex.submit(download_cached, u, CACHE / "audio_src" / cache_fn)))
        for kind, name, fut in tasks:
            p = fut.result()
            print(f"[{kind}] {name} ({p.stat().st_size // 1024} KB)", flush=True)

    # 4. Poly Haven 3D models -> optimized GLBs
    for pid, out_rel, tris, rot_deg in PH_MODELS:
        out_glb = ROOT / out_rel
        if out_glb.exists():
            print(f"[PHModel] {out_rel} cached", flush=True)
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
        print(f"[PHModel] {out_rel} ok", flush=True)

    # 5. Pack & orient weapon / attachment / prop GLBs (+X forward for weapons/attachments)
    pack_specs = [
        (CACHE / "bundles/kay_crossbow/crossbow_2handed.gltf", ROOT / "assets/models/weapons/firearms/crossbow_tactical.glb", 3200, (0.0, 90.0, 0.0)),
        (CACHE / "bundles/kay_bolt/arrow.gltf", ROOT / "assets/models/weapons/firearms/crossbow_bolt.glb", 1000, (90.0, 0.0, 0.0)),
        (CACHE / "glb_src/kenney_m320.glb", ROOT / "assets/models/weapons/firearms/launcher_m320.glb", 2800, (0.0, 90.0, 0.0)),
        (CACHE / "bundles/kenney_comp/silencer-small.glb", ROOT / "assets/models/weapons/attachments/muzzle_compensator.glb", 1000, (0.0, -90.0, 0.0)),
        (CACHE / "bundles/kenney_scope_var/scope-large-b.glb", ROOT / "assets/models/weapons/attachments/optic_variable.glb", 1200, (0.0, 90.0, 0.0)),
        (CACHE / "glb_src/q_bayonet2.glb", ROOT / "assets/models/weapons/attachments/underbarrel_breacher.glb", 1400, None),
        (CACHE / "glb_src/q_ir_peq.glb", ROOT / "assets/models/weapons/attachments/laser_ir_peq.glb", 1000, None),
        (CACHE / "bundles/kay_lander/lander_A.gltf", ROOT / "assets/models/props/dropship_lander.glb", 3200, None),
        (CACHE / "glb_src/q_mine.glb", ROOT / "assets/models/props/claymore_mine.glb", 1600, None),
        (CACHE / "glb_src/q_emp.glb", ROOT / "assets/models/props/emp_canister.glb", 1400, None),
        (CACHE / "glb_src/k_jammer.glb", ROOT / "assets/models/props/jammer_pod.glb", 1800, None),
        (CACHE / "glb_src/q_trauma.glb", ROOT / "assets/models/props/trauma_station.glb", 1800, None),
        (CACHE / "glb_src/q_eyedrone.glb", ROOT / "assets/models/props/recon_drone.glb", 1800, None),
        (CACHE / "bundles/k_subway_car/train-carriage-box.glb", ROOT / "assets/models/props/subway_car.glb", 2600, None),
    ]
    for src_p, dst_p, tris, rot in pack_specs:
        dst_p.parent.mkdir(parents=True, exist_ok=True)
        optimize_gltf_to_glb(str(src_p), str(dst_p), target_tris=tris, max_tex=512, rot_deg=rot)
        print(f"[PackGLB] {dst_p.relative_to(ROOT)} ok", flush=True)

    # 6. Install rigged character variants (stripping glued weapon meshes only, preserving real downloaded textures & animations)
    strip_glued_nodes_keep_rig(
        CACHE / "glb_src/q_infected.glb",
        ROOT / "assets/models/characters/Infected.glb",
        {"AK", "GrenadeLauncher", "Knife_1", "Knife_2", "RocketLauncher"},
    )
    strip_glued_nodes_keep_rig(
        CACHE / "glb_src/q_juggernaut.glb",
        ROOT / "assets/models/characters/Juggernaut.glb",
        {"Orc_Weapon"},
    )
    print("[RigGLB] Infected.glb & Juggernaut.glb installed cleanly", flush=True)

    # 7. Export all real CC0 audio + VO to 44.1kHz mono 16-bit WAV
    for cache_fn, _, dst_rel, dur, trim in AUDIO_JOBS:
        export_wav(ffmpeg_exe, CACHE / "audio_src" / cache_fn, ROOT / dst_rel, dur, trim)
        print(f"[Audio] {dst_rel}", flush=True)

    print("[Phase10] All real CC0 assets downloaded and installed cleanly.", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
