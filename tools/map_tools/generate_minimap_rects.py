"""Extracts 2D tactical minimap obstacle rectangles from each arena GLB into JSON."""

from __future__ import annotations

import argparse
import json
from collections import deque
from pathlib import Path

from glb_utils import extract_obstacle_grid


def generate_rects_for_map(map_json: dict, assets_dir: Path, cell_size: float = 0.75) -> list[dict]:
    bmin = map_json.get("boundsMin", [-24.0, 0.0, -24.0])
    bmax = map_json.get("boundsMax", [24.0, 6.0, 24.0])
    glb_path = assets_dir / map_json["visualModel"]
    cols, rows, grid = extract_obstacle_grid(glb_path, bmin, bmax, cell_size=cell_size)

    visited = [[False] * cols for _ in range(rows)]
    rects: list[dict] = []
    min_x, min_z = float(bmin[0]), float(bmin[2])

    for r in range(rows):
        for c in range(cols):
            if visited[r][c] or grid[r][c] <= 0.45:
                continue
            q = deque([(r, c)])
            visited[r][c] = True
            r_min, r_max, c_min, c_max = r, r, c, c
            max_h = grid[r][c]
            cells_count = 0
            while q:
                cr, cc = q.popleft()
                cells_count += 1
                r_min, r_max = min(r_min, cr), max(r_max, cr)
                c_min, c_max = min(c_min, cc), max(c_max, cc)
                max_h = max(max_h, grid[cr][cc])
                for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                    nr, nc = cr + dr, cc + dc
                    if 0 <= nr < rows and 0 <= nc < cols and not visited[nr][nc] and grid[nr][nc] > 0.45:
                        visited[nr][nc] = True
                        q.append((nr, nc))
            if cells_count < 2:
                continue
            rects.append({
                "name": f"obstacle_{len(rects)}",
                "minX": round(min_x + c_min * cell_size, 2),
                "minZ": round(min_z + r_min * cell_size, 2),
                "maxX": round(min_x + (c_max + 1) * cell_size, 2),
                "maxZ": round(min_z + (r_max + 1) * cell_size, 2),
                "height": round(max_h, 2),
            })
    return rects


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate minimap obstacle rects from map GLBs.")
    parser.add_argument("--assets-dir", type=Path, default=Path(__file__).resolve().parents[2] / "assets")
    parser.add_argument("--out", type=Path, default=None)
    args = parser.parse_args()

    assets_dir: Path = args.assets_dir.resolve()
    out_path: Path = args.out or (assets_dir / "config" / "minimap_rects.json")

    manifest: dict[str, dict] = {}
    for map_path in sorted((assets_dir / "maps").glob("*.json")):
        m = json.loads(map_path.read_text(encoding="utf-8"))
        rects = generate_rects_for_map(m, assets_dir)
        manifest[m["id"]] = {
            "mapPath": f"maps/{map_path.name}",
            "boundsMin": m["boundsMin"],
            "boundsMax": m["boundsMax"],
            "rectCount": len(rects),
            "rects": rects,
        }

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    summary = ", ".join(f"{k}={v['rectCount']}" for k, v in manifest.items())
    print(f"[generate_minimap_rects] Wrote {out_path} ({summary})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
