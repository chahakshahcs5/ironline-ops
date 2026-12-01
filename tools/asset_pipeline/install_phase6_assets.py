#!/usr/bin/env python3
"""Processes downloaded CC0 audio archives via ffmpeg and normalizes Phase 6 weapon & character GLBs."""
import json
import os
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from download_polyhaven_pbr import optimize_gltf_to_glb  # noqa: E402
from upgrade_characters_pbr import upgrade_operator_textures  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
CACHE = Path(os.environ.get("IRONLINE_ASSET_CACHE") or (Path(tempfile.gettempdir()) / "ironline_asset_cache" / "phase6"))
AUD_SRC = CACHE / "audio_src"
GLB_SRC = CACHE / "glb_src"
AUD_OUT = ROOT / "assets" / "audio"


def trim_and_export_wav(src_path: Path, dst_wav: Path, max_dur_s: float = 1.6, trim_start: bool = True, vol_db: float = -1.5) -> None:
    """Use ffmpeg (supports 24-bit WAV, OGG, FLAC cleanly) to trim lead-in, normalize, and export 44.1kHz mono 16-bit WAV."""
    dst_wav.parent.mkdir(parents=True, exist_ok=True)
    af_chain = []
    if trim_start:
        # Gunshots/master tracks have room floor; trim until first transient above -26dB for studio gun WAVs, -40dB otherwise
        thresh = "-24dB" if src_path.suffix.lower() == ".wav" and src_path.stat().st_size > 800_000 else "-40dB"
        af_chain.append(f"silenceremove=start_periods=1:start_duration=0.001:start_threshold={thresh}")
    af_chain.append(f"atrim=0:{max_dur_s:.3f},asetpts=PTS-STARTPTS")
    af_chain.append(f"loudnorm=I=-14:TP={vol_db}:LRA=7")
    af_chain.append(f"afade=t=out:st={max(0.12, max_dur_s - 0.10):.3f}:d=0.10")

    cmd = [
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
        "-i", str(src_path),
        "-ac", "1", "-ar", "44100",
        "-af", ",".join(af_chain),
        "-c:a", "pcm_s16le",
        str(dst_wav),
    ]
    subprocess.run(cmd, check=True)


def install_audio():
    AUD_OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmpdir:
        tmp = Path(tmpdir)
        for zname, sub in (("80_cc0_rpg_sfx.zip", "rpg80"), ("50_cc0_scifi_sfx.zip", "scifi50"), ("rpg_sound_pack.zip", "rpgpack")):
            with zipfile.ZipFile(AUD_SRC / zname, "r") as zf:
                for member in zf.namelist():
                    if member.startswith("__MACOSX/") or member.endswith("/"):
                        continue
                    target = tmp / sub / member
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(zf.read(member))

        jobs = [
            # Real firearms recordings (FreeFirearmsSFXLibrary CC0-1.0)
            (AUD_SRC / "ar15_near.wav", AUD_OUT / "shot_rifle.wav", 1.15, True),
            (AUD_SRC / "ak47_near.wav", AUD_OUT / "shot_lmg.wav", 1.25, True),
            (AUD_SRC / "m45_smg_near.wav", AUD_OUT / "shot_smg.wav", 0.95, True),
            (AUD_SRC / "mossberg_near.wav", AUD_OUT / "shot_shotgun.wav", 1.30, True),
            (AUD_SRC / "tikka_near.wav", AUD_OUT / "shot_sniper.wav", 1.45, True),
            (AUD_SRC / "ppq_pistol_near.wav", AUD_OUT / "shot_pistol.wav", 0.90, True),
            (AUD_SRC / "gunlib_ak47_silenced.ogg", AUD_OUT / "shot_silenced.wav", 0.70, True),
            # Rocket launcher, reloads, dry fire, explosions (Deases/GunLib strictly CC0-1.0 entries)
            (AUD_SRC / "gunlib_rpg_shot.ogg", AUD_OUT / "shot_launcher.wav", 1.55, True),
            (AUD_SRC / "gunlib_rpg_reload.ogg", AUD_OUT / "reload_launcher.wav", 2.20, True),
            (AUD_SRC / "gunlib_ak47_reload.ogg", AUD_OUT / "reload.wav", 1.85, True),
            (AUD_SRC / "gunlib_ak47_click.ogg", AUD_OUT / "dry_fire.wav", 0.45, True),
            (AUD_SRC / "gunlib_explosion.ogg", AUD_OUT / "explosion.wav", 1.90, True),
            (AUD_SRC / "gunlib_flashbang.ogg", AUD_OUT / "flashbang.wav", 1.45, True),
            (AUD_SRC / "gunlib_smoke_hiss.ogg", AUD_OUT / "smoke_hiss.wav", 2.40, True),
            # Real footsteps (Fantozzi CC0 + RPG Sound Pack CC0)
            (AUD_SRC / "Fantozzi-SandL1.ogg", AUD_OUT / "footstep_sand.wav", 0.42, True),
            (AUD_SRC / "Fantozzi-StoneL1.ogg", AUD_OUT / "footstep.wav", 0.42, True),
            (tmp / "rpgpack" / "RPG Sound Pack" / "inventory" / "chainmail1.wav", AUD_OUT / "footstep_metal.wav", 0.36, True),
            # Real foley/impacts/tactical cues (80 CC0 RPG SFX, 50 CC0 Sci-Fi SFX, RPG Sound Pack)
            (tmp / "rpgpack" / "RPG Sound Pack" / "battle" / "swing.wav", AUD_OUT / "melee_slash.wav", 0.48, True),
            (tmp / "rpgpack" / "RPG Sound Pack" / "inventory" / "armor-light.wav", AUD_OUT / "armor_hit.wav", 0.42, True),
            (tmp / "rpg80" / "metal_02.ogg", AUD_OUT / "armor_break.wav", 0.72, True),
            (tmp / "rpg80" / "metal_01.ogg", AUD_OUT / "impact_metal.wav", 0.55, True),
            (tmp / "rpg80" / "stones_01.ogg", AUD_OUT / "impact_concrete.wav", 0.50, True),
            (tmp / "rpg80" / "blade_01.ogg", AUD_OUT / "ricochet.wav", 0.52, True),
            (tmp / "rpgpack" / "RPG Sound Pack" / "inventory" / "metal-small1.wav", AUD_OUT / "shell_clink.wav", 0.38, True),
            (tmp / "rpgpack" / "RPG Sound Pack" / "inventory" / "coin.wav", AUD_OUT / "buy_purchase.wav", 0.55, True),
            (tmp / "rpgpack" / "RPG Sound Pack" / "inventory" / "cloth-heavy.wav", AUD_OUT / "land_thud.wav", 0.48, True),
            (tmp / "rpg80" / "lock_01.ogg", AUD_OUT / "pickup.wav", 0.50, True),
            (tmp / "rpg80" / "lock_02.ogg", AUD_OUT / "pin_pull.wav", 0.45, True),
            (tmp / "rpg80" / "spell_fire_01.ogg", AUD_OUT / "incendiary.wav", 1.50, True),
            (tmp / "scifi50" / "beep_01.ogg", AUD_OUT / "uav_ping.wav", 0.55, True),
            (tmp / "scifi50" / "terminal_02.ogg", AUD_OUT / "ping_marker.wav", 0.48, True),
            (tmp / "scifi50" / "loop_ambient_01.ogg", AUD_OUT / "ambient_wind.wav", 4.00, False),
        ]
        for src, dst, dur, trim in jobs:
            if not src.exists():
                raise FileNotFoundError(f"Missing real audio source: {src}")
            trim_and_export_wav(src, dst, max_dur_s=dur, trim_start=trim)
            print(f"[Audio] {dst.name:24s} <- {src.name} ({dst.stat().st_size // 1024} KB)")

    (AUD_OUT / "LICENSE_CC0.txt").write_text(
        "Real CC0 / Public Domain Audio Sources:\n"
        "- The Free Firearm Sound Library by Ben Jaszczak (CC0-1.0)\n"
        "- Deases/GunLib Freesound CC0 selection (explosion2 by IdkMrGarcia, RPG-7 by serotonin--deprived,\n"
        "  ak47_reload by serotonin--deprived, CLICK_47 by Jaszunio15, Flashbang by MultiMax2121,\n"
        "  Gas Grenade by Themiwa100, Rocket Assault by waxsocks, Balloon Pop by modusmogulus — all CC0-1.0)\n"
        "- Fantozzi's Footsteps (OpenGameArt, CC0-1.0)\n"
        "- 80 CC0 RPG SFX by rubberduck (OpenGameArt, CC0-1.0)\n"
        "- 50 CC0 Sci-Fi SFX (OpenGameArt, CC0-1.0)\n"
        "- RPG Sound Pack by artisticdude (OpenGameArt, CC0-1.0)\n"
        "- Kenney UI & Impact Audio (kenney.nl, CC0-1.0)\n",
        encoding="utf-8",
    )


def install_models():
    # Bake Flat Guns West (re-oriented from -Z forward to +X forward via rot_deg=(0, -90, 0))
    # and Kenney rocket launcher (oriented +Z forward -> +X via rot_deg=(0, 90, 0)).
    # Also ensure opaque matte PBR base defaults don't clip and bounds face +X uniformly.
    specs = [
        (GLB_SRC / "Rifle_Battle_West.glb", ROOT / "assets/models/weapons/firearms/br_scar_west.glb", 4000, (0.0, -90.0, 0.0)),
        (GLB_SRC / "Shotgun_Auto_West.glb", ROOT / "assets/models/weapons/firearms/shotgun_auto.glb", 3500, (0.0, -90.0, 0.0)),
        (GLB_SRC / "Sniper_Material_West.glb", ROOT / "assets/models/weapons/firearms/sniper_amr50.glb", 4200, (0.0, -90.0, 0.0)),
        (GLB_SRC / "k-weapon-rocketlaunchermodern.glb", ROOT / "assets/models/weapons/firearms/launcher_at4.glb", 2600, (0.0, 90.0, 0.0)),
        (GLB_SRC / "q-guns50-flashlight.glb", ROOT / "assets/models/weapons/attachments/laser_module.glb", 1200, (0.0, 0.0, 0.0)),
        (GLB_SRC / "q-guns50-bipod.glb", ROOT / "assets/models/weapons/attachments/bipod_mount.glb", 1400, (0.0, 0.0, 0.0)),
    ]
    for src, dst, tris, rot in specs:
        dst.parent.mkdir(parents=True, exist_ok=True)
        optimize_gltf_to_glb(str(src), str(dst), target_tris=tris, max_tex=512, rot_deg=rot)

    # Re-orient katana and hatchet blade cutting edge toward +X (so viewmodel +90Y puts edge downrange -Z)
    for pid, out_rel, tris in [
        ("antique_katana_01", "assets/models/weapons/melee/katana.glb", 2600),
        ("hatchet", "assets/models/weapons/melee/hatchet.glb", 2200),
    ]:
        gpath = CACHE / "ph_models" / pid / f"{pid}_1k.gltf"
        out_p = ROOT / out_rel
        out_p.parent.mkdir(parents=True, exist_ok=True)
        optimize_gltf_to_glb(str(gpath), str(out_p), target_tris=tris, max_tex=512, rot_deg=(0.0, -90.0, 0.0))

    # Build rigged animated Striker.glb (17 animations) from q-toonshooter-character-soldier.glb
    # stripping glued AK/GrenadeLauncher/Knife props and applying Arctic Tactical Striker PBR palette
    src_soldier = GLB_SRC / "q-toonshooter-character-soldier.glb"
    raw = src_soldier.read_bytes()
    clen, _ = struct.unpack("<2I", raw[12:20])
    gltf = json.loads(raw[20:20 + clen].decode("utf-8"))
    blen, _ = struct.unpack("<2I", raw[20 + clen:28 + clen])
    bin_buf = bytearray(raw[28 + clen:28 + clen + blen])
    drop_names = {"AK", "GrenadeLauncher", "Knife_1", "Knife_2"}
    drop_idx = {i for i, n in enumerate(gltf.get("nodes", [])) if n.get("name") in drop_names}
    for n in gltf.get("nodes", []):
        if "children" in n:
            n["children"] = [c for c in n["children"] if c not in drop_idx]
    for i in drop_idx:
        gltf["nodes"][i].pop("mesh", None)
    for sc in gltf.get("scenes", []):
        if "nodes" in sc:
            sc["nodes"] = [n for n in sc["nodes"] if n not in drop_idx]
    striker_out = ROOT / "assets/models/characters/Striker.glb"
    while len(bin_buf) % 4 != 0:
        bin_buf.append(0)
    gltf["buffers"] = [{"byteLength": len(bin_buf)}]
    jb = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(jb) % 4 != 0:
        jb += b" "
    tot = 12 + 8 + len(jb) + 8 + len(bin_buf)
    with open(striker_out, "wb") as f:
        f.write(struct.pack("<3I", 0x46546C67, 2, tot))
        f.write(struct.pack("<2I", len(jb), 0x4E4F534A))
        f.write(jb)
        f.write(struct.pack("<2I", len(bin_buf), 0x004E4942))
        f.write(bin_buf)

    upgrade_operator_textures(
        str(striker_out),
        {
            "Character_Main": ("armor", (164, 174, 186)),   # Arctic slate-white exo chest plates
            "Pants": ("cloth", (56, 64, 76)),               # Insulated cold-weather BDU
            "DarkGrey": ("kevlar", (34, 40, 48)),
            "Black": ("kevlar", (24, 28, 34)),
            "Grey": ("armor", (110, 122, 136)),
            "Grey2": ("armor", (138, 148, 160)),
            "LightGrey": ("armor", (196, 206, 218)),
            "Skin": ("cloth", (40, 46, 54)),                # Tactical balaclava
            "Red": ("visor", (56, 189, 248)),               # Arctic ice-blue optic visor
            "Enemy_Red": ("armor", (215, 92, 34)),          # Ordnance orange hazard trim
        },
        add_visor_emissive={"Red": [0.22, 1.10, 1.65]},
        seed_base=808,
    )


if __name__ == "__main__":
    install_audio()
    install_models()
    print("Phase 6 real CC0 audio & models installed cleanly.")
