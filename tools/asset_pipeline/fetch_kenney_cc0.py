#!/usr/bin/env python3
"""
Downloads curated CC0 1.0 Public Domain 3D models & textures from Kenney
(mirrored via https://github.com/shorepine/kenney) into assets/models/kenney/.
"""

import concurrent.futures
import json
import struct
import urllib.request
from pathlib import Path

BASE_RAW = "https://raw.githubusercontent.com/shorepine/kenney/main"
AUDIO_RAW = "https://raw.githubusercontent.com/Calinou/kenney-ui-audio/master/addons/kenney_ui_audio"

ASSETS = {
    "LICENSE.txt": f"{BASE_RAW}/LICENSE.txt",
    # Weapons & Throwables (19)
    "weapons/machinegunLauncher.glb": f"{BASE_RAW}/3d/weapon/machinegunLauncher.glb",
    "weapons/machinegun.glb": f"{BASE_RAW}/3d/weapon/machinegun.glb",
    "weapons/uziLong.glb": f"{BASE_RAW}/3d/weapon/uziLong.glb",
    "weapons/uzi.glb": f"{BASE_RAW}/3d/weapon/uzi.glb",
    "weapons/uziLongSilencer.glb": f"{BASE_RAW}/3d/weapon/uziLongSilencer.glb",
    "weapons/sniper.glb": f"{BASE_RAW}/3d/weapon/sniper.glb",
    "weapons/sniperSand.glb": f"{BASE_RAW}/3d/weapon/sniperSand.glb",
    "weapons/shotgun.glb": f"{BASE_RAW}/3d/weapon/shotgun.glb",
    "weapons/shotgunShort.glb": f"{BASE_RAW}/3d/weapon/shotgunShort.glb",
    "weapons/pistol.glb": f"{BASE_RAW}/3d/weapon/pistol.glb",
    "weapons/pistolSilencer.glb": f"{BASE_RAW}/3d/weapon/pistolSilencer.glb",
    "weapons/knife_sharp.glb": f"{BASE_RAW}/3d/weapon/knife_sharp.glb",
    "weapons/knifeRound_sharp.glb": f"{BASE_RAW}/3d/weapon/knifeRound_sharp.glb",
    "weapons/rocketlauncherModern.glb": f"{BASE_RAW}/3d/weapon/rocketlauncherModern.glb",
    "weapons/flamethrower_long.glb": f"{BASE_RAW}/3d/weapon/flamethrower_long.glb",
    "weapons/grenade.glb": f"{BASE_RAW}/3d/weapon/grenade.glb",
    "weapons/grenadeSmoke.glb": f"{BASE_RAW}/3d/weapon/grenadeSmoke.glb",
    "weapons/grenadeFlash.glb": f"{BASE_RAW}/3d/weapon/grenadeFlash.glb",
    "weapons/grenadeVintage.glb": f"{BASE_RAW}/3d/weapon/grenadeVintage.glb",
    # Ammo & Pickable models (weapon pack)
    "weapons/ammo_machinegun.glb": f"{BASE_RAW}/3d/weapon/ammo_machinegun.glb",
    "weapons/ammo_shotgun.glb": f"{BASE_RAW}/3d/weapon/ammo_shotgun.glb",
    "weapons/ammo_sniper.glb": f"{BASE_RAW}/3d/weapon/ammo_sniper.glb",
    "weapons/ammo_uzi.glb": f"{BASE_RAW}/3d/weapon/ammo_uzi.glb",
    "weapons/ammo_rocketModern.glb": f"{BASE_RAW}/3d/weapon/ammo_rocketModern.glb",
    # 3D Attachments (5) + atlas
    "attachments/Textures/colormap.png": f"{BASE_RAW}/3d/blaster/Textures/colormap.png",
    "attachments/scope-large-a.glb": f"{BASE_RAW}/3d/blaster/scope-large-a.glb",
    "attachments/scope-large-b.glb": f"{BASE_RAW}/3d/blaster/scope-large-b.glb",
    "attachments/scope-small.glb": f"{BASE_RAW}/3d/blaster/scope-small.glb",
    "attachments/silencer-small.glb": f"{BASE_RAW}/3d/blaster/silencer-small.glb",
    "attachments/silencer-larger.glb": f"{BASE_RAW}/3d/blaster/silencer-larger.glb",
    # 10 Operator Characters + skins
    "characters/character-a.glb": f"{BASE_RAW}/3d/blocky-characters/character-a.glb",
    "characters/Textures/texture-a.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-a.png",
    "characters/character-c.glb": f"{BASE_RAW}/3d/blocky-characters/character-c.glb",
    "characters/Textures/texture-c.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-c.png",
    "characters/character-d.glb": f"{BASE_RAW}/3d/blocky-characters/character-d.glb",
    "characters/Textures/texture-d.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-d.png",
    "characters/character-f.glb": f"{BASE_RAW}/3d/blocky-characters/character-f.glb",
    "characters/Textures/texture-f.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-f.png",
    "characters/character-h.glb": f"{BASE_RAW}/3d/blocky-characters/character-h.glb",
    "characters/Textures/texture-h.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-h.png",
    "characters/character-j.glb": f"{BASE_RAW}/3d/blocky-characters/character-j.glb",
    "characters/Textures/texture-j.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-j.png",
    "characters/character-l.glb": f"{BASE_RAW}/3d/blocky-characters/character-l.glb",
    "characters/Textures/texture-l.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-l.png",
    "characters/character-m.glb": f"{BASE_RAW}/3d/blocky-characters/character-m.glb",
    "characters/Textures/texture-m.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-m.png",
    "characters/character-o.glb": f"{BASE_RAW}/3d/blocky-characters/character-o.glb",
    "characters/Textures/texture-o.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-o.png",
    "characters/character-q.glb": f"{BASE_RAW}/3d/blocky-characters/character-q.glb",
    "characters/Textures/texture-q.png": f"{BASE_RAW}/3d/blocky-characters/Textures/texture-q.png",
    # Props + texture atlas
    "props/Textures/colormap.png": f"{BASE_RAW}/3d/blaster/Textures/colormap.png",
    "props/crate-small.glb": f"{BASE_RAW}/3d/blaster/crate-small.glb",
    "props/crate-medium.glb": f"{BASE_RAW}/3d/blaster/crate-medium.glb",
    "props/crate-wide.glb": f"{BASE_RAW}/3d/blaster/crate-wide.glb",
    "props/clip-large.glb": f"{BASE_RAW}/3d/blaster/clip-large.glb",
    "props/clip-small.glb": f"{BASE_RAW}/3d/blaster/clip-small.glb",
    "props/target-large.glb": f"{BASE_RAW}/3d/blaster/target-large.glb",
    "props/smoke.glb": f"{BASE_RAW}/3d/blaster/smoke.glb",
    # Industrial Map Kit
    "env_industrial/Textures/colormap.png": f"{BASE_RAW}/3d/city-industrial/Textures/colormap.png",
    "env_industrial/building-a.glb": f"{BASE_RAW}/3d/city-industrial/building-a.glb",
    "env_industrial/building-b.glb": f"{BASE_RAW}/3d/city-industrial/building-b.glb",
    "env_industrial/building-d.glb": f"{BASE_RAW}/3d/city-industrial/building-d.glb",
    "env_industrial/building-h.glb": f"{BASE_RAW}/3d/city-industrial/building-h.glb",
    "env_industrial/chimney-medium.glb": f"{BASE_RAW}/3d/city-industrial/chimney-medium.glb",
    "env_industrial/detail-tank.glb": f"{BASE_RAW}/3d/city-industrial/detail-tank.glb",
    # Survival / Depot / Outpost Map Kit
    "env_survival/Textures/colormap.png": f"{BASE_RAW}/3d/survival/Textures/colormap.png",
    "env_survival/barrel.glb": f"{BASE_RAW}/3d/survival/barrel.glb",
    "env_survival/barrel-open.glb": f"{BASE_RAW}/3d/survival/barrel-open.glb",
    "env_survival/box.glb": f"{BASE_RAW}/3d/survival/box.glb",
    "env_survival/box-large.glb": f"{BASE_RAW}/3d/survival/box-large.glb",
    "env_survival/fence-fortified.glb": f"{BASE_RAW}/3d/survival/fence-fortified.glb",
    "env_survival/metal-panel.glb": f"{BASE_RAW}/3d/survival/metal-panel.glb",
    "env_survival/rock-a.glb": f"{BASE_RAW}/3d/survival/rock-a.glb",
    "env_survival/rock-sand-a.glb": f"{BASE_RAW}/3d/survival/rock-sand-a.glb",
}

AUDIO_ASSETS = {
    "ui_click.wav": f"{AUDIO_RAW}/click1.wav",
    "ui_confirm.wav": f"{AUDIO_RAW}/switch22.wav",
    "ui_hover.wav": f"{AUDIO_RAW}/rollover2.wav",
    "ui_switch.wav": f"{AUDIO_RAW}/switch33.wav",
    "ui_buy.wav": f"{AUDIO_RAW}/switch10.wav",
}


def sanitize_glb(data: bytes) -> bytes:
    """Fix UniGLTF-1.27 exporter bug where scenes reference a child of tmpParent as a root node."""
    if len(data) < 20 or data[:4] != b"glTF":
        return data
    version, total_len = struct.unpack_from("<II", data, 4)
    json_len, json_type = struct.unpack_from("<II", data, 12)
    if json_type != 0x4E4F534A:
        return data
    gltf = json.loads(data[20 : 20 + json_len].decode("utf-8").rstrip("\x00 "))
    nodes = gltf.get("nodes", [])
    parents: dict[int, int] = {}
    for idx, node in enumerate(nodes):
        for child in node.get("children", []):
            parents[child] = idx
    changed = False
    for scene in gltf.get("scenes", []):
        fixed_roots: list[int] = []
        for n in scene.get("nodes", []):
            root = n
            while root in parents:
                root = parents[root]
                changed = True
            if root not in fixed_roots:
                fixed_roots.append(root)
        scene["nodes"] = fixed_roots
    if not changed:
        return data
    rest = data[20 + json_len :]
    json_bytes = json.dumps(gltf, separators=(",", ":"), ensure_ascii=False).encode("utf-8")
    pad = (4 - (len(json_bytes) % 4)) % 4
    json_bytes += b" " * pad
    new_total = 12 + 8 + len(json_bytes) + len(rest)
    return struct.pack("<IIII", 0x46546C67, version, new_total, len(json_bytes)) + struct.pack("<I", 0x4E4F534A) + json_bytes + rest


def fetch_one(rel: str, url: str, base_dir: Path, is_glb: bool) -> tuple[str, int]:
    dst = base_dir / rel
    dst.parent.mkdir(parents=True, exist_ok=True)
    data = urllib.request.urlopen(url, timeout=30).read()
    if is_glb:
        data = sanitize_glb(data)
    dst.write_bytes(data)
    return rel, len(data)


def main() -> None:
    proj_root = Path(__file__).resolve().parents[2]
    kenney_root = proj_root / "assets" / "models" / "kenney"
    audio_root = proj_root / "assets" / "audio" / "cc0"

    tasks = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
        for rel, url in ASSETS.items():
            tasks.append(pool.submit(fetch_one, rel, url, kenney_root, rel.endswith(".glb")))
        for rel, url in AUDIO_ASSETS.items():
            tasks.append(pool.submit(fetch_one, rel, url, audio_root, False))
        for fut in concurrent.futures.as_completed(tasks):
            rel, size = fut.result()
            print(f"Downloaded {rel} ({size} bytes)")
    print(f"Done! Downloaded {len(ASSETS)} 3D/texture assets and {len(AUDIO_ASSETS)} CC0 audio assets.")


if __name__ == "__main__":
    main()
