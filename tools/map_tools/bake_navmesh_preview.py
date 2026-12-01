"""Analyzes map GLB geometry against navmesh agent clearance and builds navmesh_preview.json."""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from glb_utils import extract_obstacle_grid


def analyze_map_navmesh(map_json: dict, assets_dir: Path) -> dict:
    bmin = map_json["boundsMin"]
    bmax = map_json["boundsMax"]
    nav = map_json.get("navmesh", {})
    cell = float(nav.get("cellSize", 0.25))
    probe_cell = max(cell * 3.0, 0.75)
    agent_height = float(nav.get("agentHeight", 1.8))
    agent_radius = float(nav.get("agentRadius", 0.42))
    max_slope_deg = float(nav.get("agentMaxSlopeDeg", 48.0))
    climb = float(nav.get("agentMaxClimb", 0.45))

    glb_path = assets_dir / map_json["visualModel"]
    cols, rows, grid = extract_obstacle_grid(
        glb_path,
        bmin,
        bmax,
        cell_size=probe_cell,
        max_slope_deg=max_slope_deg,
        min_obs_y=climb,
        max_obs_y=agent_height + 0.5,
    )

    total_cells = cols * rows
    blocked_cells = sum(1 for row in grid for h in row if h > climb)
    walkable_cells = total_cells - blocked_cells
    walk_ratio = (walkable_cells / total_cells) if total_cells else 0.0
    return {
        "mapId": map_json["id"],
        "cellSize": cell,
        "probeStepMeters": probe_cell,
        "agentRadius": agent_radius,
        "agentMaxSlopeDeg": max_slope_deg,
        "blockedCells": blocked_cells,
        "totalGridCells": total_cells,
        "walkableCells": walkable_cells,
        "walkablePercent": round(walk_ratio * 100.0, 1),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Analyze arena navmesh walkability and clearances.")
    parser.add_argument("--assets-dir", type=Path, default=Path(__file__).resolve().parents[2] / "assets")
    parser.add_argument("--out", type=Path, default=None)
    args = parser.parse_args()

    assets_dir: Path = args.assets_dir.resolve()
    out_path: Path = args.out or (assets_dir / "config" / "navmesh_preview.json")

    reports = []
    for map_path in sorted((assets_dir / "maps").glob("*.json")):
        m = json.loads(map_path.read_text(encoding="utf-8"))
        reports.append(analyze_map_navmesh(m, assets_dir))

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps({"maps": reports}, indent=2) + "\n", encoding="utf-8")
    for r in reports:
        print(
            f"[bake_navmesh_preview] {r['mapId']:20s} "
            f"walkable={r['walkableCells']}/{r['totalGridCells']} ({r['walkablePercent']}%) "
            f"blocked={r['blockedCells']}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
