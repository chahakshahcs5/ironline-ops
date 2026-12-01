"""Inspects operator GLBs, optionally invokes gltf2ozz if present, and emits characters_anim_manifest.json."""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "map_tools"))
from glb_utils import parse_glb  # noqa: E402


LOCOMOTION_STATES = [
    "Idle",
    "Walk",
    "Run",
    "Sprint",
    "Crouch",
    "Prone",
    "Jump",
    "Reload",
    "Death",
]


def find_gltf2ozz(repo_root: Path) -> Path | None:
    which_tool = shutil.which("gltf2ozz")
    if which_tool:
        return Path(which_tool)
    for pattern in ("tools/bin/**/gltf2ozz*", "build/**/gltf2ozz.exe"):
        matches = list(repo_root.glob(pattern))
        if matches:
            return matches[0]
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description="Bake .ozz animations and generate character animation manifest.")
    parser.add_argument("--assets-dir", type=Path, default=Path(__file__).resolve().parents[2] / "assets")
    args = parser.parse_args()

    assets_dir: Path = args.assets_dir.resolve()
    repo_root = assets_dir.parent
    ozz_tool = find_gltf2ozz(repo_root)

    operators_cfg = json.loads((assets_dir / "config" / "operators.json").read_text(encoding="utf-8"))
    out_dir = assets_dir / "animations"
    out_dir.mkdir(parents=True, exist_ok=True)

    characters: list[dict] = []
    for op in operators_cfg.get("operators", []):
        model_rel = op.get("modelPath", "")
        glb_path = assets_dir / model_rel
        if not glb_path.is_file():
            continue
        gltf, _ = parse_glb(glb_path)
        skins = gltf.get("skins", [])
        anims = gltf.get("animations", [])
        accessors = gltf.get("accessors", [])

        joint_count = sum(len(s.get("joints", [])) for s in skins)
        clip_list = []
        for idx, anim in enumerate(anims):
            max_dur = 0.0
            for samp in anim.get("samplers", []):
                in_idx = samp.get("input")
                if in_idx is not None and in_idx < len(accessors):
                    amax = accessors[in_idx].get("max")
                    if amax:
                        max_dur = max(max_dur, float(amax[0]))
            clip_list.append({
                "name": anim.get("name", f"clip_{idx}"),
                "channels": len(anim.get("channels", [])),
                "durationSec": round(max_dur, 4),
            })

        op_id = op["id"]
        ozz_sub = out_dir / "ozz" / op_id
        baked_ozz = False
        if ozz_tool is not None and skins:
            ozz_sub.mkdir(parents=True, exist_ok=True)
            res = subprocess.run(
                [str(ozz_tool), f"--file={glb_path}"],
                cwd=str(ozz_sub),
                capture_output=True,
                text=True,
            )
            baked_ozz = (res.returncode == 0)

        characters.append({
            "operatorId": op_id,
            "name": op.get("name", op_id),
            "modelPath": model_rel,
            "skinCount": len(skins),
            "jointCount": joint_count,
            "clipCount": len(clip_list),
            "clips": clip_list,
            "ozzTargetDir": f"animations/ozz/{op_id}",
            "ozzBakedOnDisk": baked_ozz,
            "stateMachineMappings": LOCOMOTION_STATES,
        })

    manifest = {
        "schemaVersion": 1,
        "gltf2ozzToolDetected": ozz_tool is not None,
        "gltf2ozzPath": str(ozz_tool) if ozz_tool else "",
        "runtimeEngine": "ozz-animation + gltf-procedural-ik-blend",
        "operators": characters,
    }
    manifest_path = out_dir / "characters_anim_manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(
        f"[bake_ozz_animations] Processed {len(characters)} operators -> {manifest_path} "
        f"(gltf2ozz={'found' if ozz_tool else 'fallback-gltf-manifest'})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
