"""Validates all maps, arena catalogs, configs, audio WAVs, and GLB assets in assets/."""

from __future__ import annotations

import argparse
import json
import sys
import wave
from pathlib import Path

from glb_utils import parse_glb


def point_in_bounds(pt: list[float], bmin: list[float], bmax: list[float], margin: float = 0.0) -> bool:
    return (
        len(pt) == 3
        and bmin[0] - margin <= pt[0] <= bmax[0] + margin
        and bmin[1] - 1.0 <= pt[1] <= bmax[1] + margin
        and bmin[2] - margin <= pt[2] <= bmax[2] + margin
    )


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate FPS maps, configs, audio, and GLB assets.")
    parser.add_argument("--assets-dir", type=Path, default=Path(__file__).resolve().parents[2] / "assets")
    args = parser.parse_args()
    assets_dir: Path = args.assets_dir.resolve()

    errors: list[str] = []
    warnings: list[str] = []

    if not assets_dir.is_dir():
        print(f"ERROR: assets directory not found: {assets_dir}", file=sys.stderr)
        return 1

    # 1. Validate all config JSONs & asset references
    config_dir = assets_dir / "config"
    for cfg in sorted(config_dir.glob("*.json")):
        try:
            json.loads(cfg.read_text(encoding="utf-8"))
        except Exception as exc:
            errors.append(f"Invalid JSON in {cfg.name}: {exc}")

    # 2. Validate localization coverage across supported languages
    loc_path = config_dir / "localization.json"
    if not loc_path.exists():
        errors.append("Missing config/localization.json")
    else:
        loc_data = json.loads(loc_path.read_text(encoding="utf-8"))
        strings_map = loc_data.get("strings", {})
        en_keys = set(strings_map.get("en", {}).keys())
        if not en_keys:
            errors.append("localization.json missing 'en' base table")
        for lang in loc_data.get("languages", []):
            code = lang.get("code", "")
            table = strings_map.get(code, {})
            missing = sorted(en_keys - set(table.keys()))
            if missing:
                errors.append(f"localization.json[{code}] missing keys: {', '.join(missing)}")

    # 3. Validate weapon, attachment, throwable, operator, and pickup GLBs
    referenced_glbs: set[Path] = set()
    for cfg_name, key in [
        ("weapons.json", "weapons"),
        ("attachments.json", "attachments"),
        ("throwables.json", "throwables"),
        ("operators.json", "operators"),
        ("pickups.json", "pickups"),
    ]:
        p = config_dir / cfg_name
        if not p.exists():
            continue
        payload = json.loads(p.read_text(encoding="utf-8"))
        for entry in payload.get(key, []):
            mp = entry.get("modelPath", "")
            if not mp:
                continue
            full_glb = assets_dir / mp
            if not full_glb.is_file():
                errors.append(f"{cfg_name}[{entry.get('id', '?')}]: missing modelPath '{mp}'")
            else:
                referenced_glbs.add(full_glb)

    # 4. Validate arenas catalog & every map JSON
    arenas_cfg = json.loads((config_dir / "arenas.json").read_text(encoding="utf-8"))
    catalog_paths = {assets_dir / a["mapPath"] for a in arenas_cfg.get("arenas", []) if "mapPath" in a}
    map_files = sorted(set((assets_dir / "maps").glob("*.json")) | catalog_paths)

    for map_path in map_files:
        if not map_path.is_file():
            errors.append(f"Missing map file referenced by arenas.json: {map_path}")
            continue
        m = json.loads(map_path.read_text(encoding="utf-8"))
        tag = map_path.name
        bmin = m.get("boundsMin", [0, 0, 0])
        bmax = m.get("boundsMax", [0, 0, 0])
        if len(bmin) != 3 or len(bmax) != 3 or any(bmin[i] >= bmax[i] for i in range(3)):
            errors.append(f"{tag}: invalid boundsMin/boundsMax")

        vis = m.get("visualModel", "")
        vis_path = assets_dir / vis
        if not vis or not vis_path.is_file():
            errors.append(f"{tag}: missing visualModel '{vis}'")
        else:
            referenced_glbs.add(vis_path)

        hdri = m.get("lighting", {}).get("envHdri", "")
        if not hdri or not (assets_dir / hdri).is_file():
            errors.append(f"{tag}: missing lighting.envHdri '{hdri}'")

        spawns = m.get("spawnPoints", [])
        t0 = sum(1 for s in spawns if s.get("team") == 0)
        t1 = sum(1 for s in spawns if s.get("team") == 1)
        if t0 < 2 or t1 < 2:
            errors.append(f"{tag}: requires >=2 spawns per team (found t0={t0}, t1={t1})")
        for idx, sp in enumerate(spawns):
            if not point_in_bounds(sp.get("position", []), bmin, bmax, margin=0.5):
                errors.append(f"{tag}: spawnPoints[{idx}] outside map bounds")

        wps = m.get("patrolWaypoints", [])
        if len(wps) < 4:
            errors.append(f"{tag}: requires >=4 patrolWaypoints (found {len(wps)})")
        for idx, wp in enumerate(wps):
            if not point_in_bounds(wp, bmin, bmax, margin=0.5):
                warnings.append(f"{tag}: patrolWaypoints[{idx}] near/outside bounds")

        objs = m.get("objectives", [])
        if len(objs) < 3:
            errors.append(f"{tag}: requires >=3 objectives (found {len(objs)})")
        for obj in objs:
            if float(obj.get("radius", 0.0)) <= 0.5:
                errors.append(f"{tag}: objective '{obj.get('id')}' invalid radius")
            if not point_in_bounds(obj.get("position", []), bmin, bmax, margin=0.5):
                errors.append(f"{tag}: objective '{obj.get('id')}' outside bounds")

    # 5. Parse all GLBs and audio WAVs for binary integrity
    all_glbs = sorted(set((assets_dir / "models").rglob("*.glb")) | referenced_glbs)
    for glb in all_glbs:
        try:
            gltf, _ = parse_glb(glb)
            if not gltf.get("meshes"):
                errors.append(f"{glb.relative_to(assets_dir)}: zero meshes")
        except Exception as exc:
            errors.append(str(exc))

    all_wavs = sorted((assets_dir / "audio").rglob("*.wav"))
    for wav_file in all_wavs:
        try:
            with wave.open(str(wav_file), "rb") as w:
                if w.getnframes() <= 0 or w.getframerate() <= 0:
                    errors.append(f"{wav_file.relative_to(assets_dir)}: empty audio stream")
        except Exception as exc:
            errors.append(f"{wav_file.relative_to(assets_dir)}: invalid WAV ({exc})")

    print(
        f"[validate_maps] Checked {len(map_files)} maps, {len(all_glbs)} GLBs, "
        f"{len(all_wavs)} WAVs | Warnings: {len(warnings)} | Errors: {len(errors)}"
    )
    for w in warnings:
        print(f"  WARN: {w}")
    for e in errors:
        print(f"  ERR : {e}", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
