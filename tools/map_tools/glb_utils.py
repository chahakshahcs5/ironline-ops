"""Shared stdlib-only glTF 2.0 (.glb) binary parser and transform helpers."""

from __future__ import annotations

import json
import math
import struct
from pathlib import Path
from typing import Any


def parse_glb(glb_path: Path) -> tuple[dict[str, Any], bytes]:
    """Reads and validates a GLB v2 or .gltf file, returning (gltf_json, bin_chunk)."""
    if glb_path.suffix.lower() == ".gltf":
        gltf_json = json.loads(glb_path.read_text(encoding="utf-8"))
        if not isinstance(gltf_json, dict) or "asset" not in gltf_json:
            raise ValueError(f"{glb_path}: invalid glTF JSON (missing asset header)")
        bin_chunk = b""
        buffers = gltf_json.get("buffers", [])
        if buffers and isinstance(buffers[0], dict) and "uri" in buffers[0]:
            uri = str(buffers[0]["uri"])
            if not uri.startswith("data:"):
                bin_path = glb_path.parent / uri
                if not bin_path.is_file():
                    raise ValueError(f"{glb_path}: referenced buffer not found: {uri}")
                bin_chunk = bin_path.read_bytes()
        return gltf_json, bin_chunk

    data = glb_path.read_bytes()
    if len(data) < 20:
        raise ValueError(f"{glb_path}: file too small ({len(data)} bytes)")
    magic, version, total_len = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2:
        raise ValueError(f"{glb_path}: invalid GLB header ({magic!r} v{version})")
    if total_len > len(data):
        raise ValueError(f"{glb_path}: truncated GLB ({len(data)} < {total_len})")

    offset = 12
    gltf_json: dict[str, Any] = {}
    bin_chunk = b""
    while offset + 8 <= total_len:
        chunk_len, chunk_type = struct.unpack_from("<II", data, offset)
        offset += 8
        chunk_bytes = data[offset : offset + chunk_len]
        offset += chunk_len
        if chunk_type == 0x4E4F534A:  # JSON
            gltf_json = json.loads(chunk_bytes.decode("utf-8"))
        elif chunk_type == 0x004E4942:  # BIN
            bin_chunk = chunk_bytes
    if not gltf_json:
        raise ValueError(f"{glb_path}: missing JSON chunk")
    return gltf_json, bin_chunk


def _mat4_identity() -> list[float]:
    return [
        1.0, 0.0, 0.0, 0.0,
        0.0, 1.0, 0.0, 0.0,
        0.0, 0.0, 1.0, 0.0,
        0.0, 0.0, 0.0, 1.0,
    ]


def _mat4_mul(a: list[float], b: list[float]) -> list[float]:
    """Column-major 4x4 matrix multiplication a * b."""
    out = [0.0] * 16
    for col in range(4):
        for row in range(4):
            out[col * 4 + row] = (
                a[0 * 4 + row] * b[col * 4 + 0]
                + a[1 * 4 + row] * b[col * 4 + 1]
                + a[2 * 4 + row] * b[col * 4 + 2]
                + a[3 * 4 + row] * b[col * 4 + 3]
            )
    return out


def _trs_to_mat4(t: list[float], q: list[float], s: list[float]) -> list[float]:
    tx, ty, tz = t
    qx, qy, qz, qw = q
    sx, sy, sz = s
    xx, yy, zz = qx * qx, qy * qy, qz * qz
    xy, xz, yz = qx * qy, qx * qz, qy * qz
    wx, wy, wz = qw * qx, qw * qy, qw * qz
    return [
        (1.0 - 2.0 * (yy + zz)) * sx, (2.0 * (xy + wz)) * sx, (2.0 * (xz - wy)) * sx, 0.0,
        (2.0 * (xy - wz)) * sy, (1.0 - 2.0 * (xx + zz)) * sy, (2.0 * (yz + wx)) * sy, 0.0,
        (2.0 * (xz + wy)) * sz, (2.0 * (yz - wx)) * sz, (1.0 - 2.0 * (xx + yy)) * sz, 0.0,
        tx, ty, tz, 1.0,
    ]


def _transform_point(m: list[float], p: tuple[float, float, float]) -> tuple[float, float, float]:
    x, y, z = p
    return (
        m[0] * x + m[4] * y + m[8] * z + m[12],
        m[1] * x + m[5] * y + m[9] * z + m[13],
        m[2] * x + m[6] * y + m[10] * z + m[14],
    )


def _node_local_matrix(node: dict[str, Any]) -> list[float]:
    if "matrix" in node and len(node["matrix"]) == 16:
        return [float(v) for v in node["matrix"]]
    t = [float(v) for v in node.get("translation", [0.0, 0.0, 0.0])]
    q = [float(v) for v in node.get("rotation", [0.0, 0.0, 0.0, 1.0])]
    s = [float(v) for v in node.get("scale", [1.0, 1.0, 1.0])]
    return _trs_to_mat4(t, q, s)


def extract_world_mesh_boxes(glb_path: Path) -> list[dict[str, Any]]:
    """Returns transformed world-space AABBs for each mesh node instance in a GLB."""
    gltf, _ = parse_glb(glb_path)
    nodes = gltf.get("nodes", [])
    meshes = gltf.get("meshes", [])
    accessors = gltf.get("accessors", [])

    mesh_local_boxes: dict[int, tuple[tuple[float, float, float], tuple[float, float, float]]] = {}
    for m_idx, mesh in enumerate(meshes):
        bmin = [math.inf, math.inf, math.inf]
        bmax = [-math.inf, -math.inf, -math.inf]
        for prim in mesh.get("primitives", []):
            pos_idx = prim.get("attributes", {}).get("POSITION")
            if pos_idx is None or pos_idx >= len(accessors):
                continue
            acc = accessors[pos_idx]
            amin = acc.get("min")
            amax = acc.get("max")
            if amin and amax and len(amin) == 3 and len(amax) == 3:
                for k in range(3):
                    bmin[k] = min(bmin[k], float(amin[k]))
                    bmax[k] = max(bmax[k], float(amax[k]))
        if all(math.isfinite(v) for v in bmin + bmax):
            mesh_local_boxes[m_idx] = (
                (bmin[0], bmin[1], bmin[2]),
                (bmax[0], bmax[1], bmax[2]),
            )

    results: list[dict[str, Any]] = []
    if not nodes and meshes:
        for m_idx, (lmin, lmax) in mesh_local_boxes.items():
            results.append({
                "name": meshes[m_idx].get("name", f"mesh_{m_idx}"),
                "min": list(lmin),
                "max": list(lmax),
            })
        return results

    def walk(node_idx: int, parent_mtx: list[float]) -> None:
        node = nodes[node_idx]
        world_mtx = _mat4_mul(parent_mtx, _node_local_matrix(node))
        if "mesh" in node and node["mesh"] in mesh_local_boxes:
            lmin, lmax = mesh_local_boxes[node["mesh"]]
            corners = [
                (x, y, z)
                for x in (lmin[0], lmax[0])
                for y in (lmin[1], lmax[1])
                for z in (lmin[2], lmax[2])
            ]
            wc = [_transform_point(world_mtx, c) for c in corners]
            wmin = [min(p[k] for p in wc) for k in range(3)]
            wmax = [max(p[k] for p in wc) for k in range(3)]
            results.append({
                "name": node.get("name", f"node_{node_idx}"),
                "min": [round(v, 3) for v in wmin],
                "max": [round(v, 3) for v in wmax],
            })
        for child_idx in node.get("children", []):
            walk(child_idx, world_mtx)

    scenes = gltf.get("scenes", [])
    if scenes:
        scene_idx = int(gltf.get("scene", 0))
        roots = scenes[scene_idx].get("nodes", [])
    else:
        children_set = {c for n in nodes for c in n.get("children", [])}
        roots = [i for i in range(len(nodes)) if i not in children_set]

    ident = _mat4_identity()
    for root_idx in roots:
        walk(root_idx, ident)
    return results


def _read_accessor_floats(gltf: dict[str, Any], bin_chunk: bytes, acc_idx: int) -> list[tuple[float, ...]]:
    acc = gltf["accessors"][acc_idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    offset = int(bv.get("byteOffset", 0)) + int(acc.get("byteOffset", 0))
    stride = int(bv.get("byteStride", 0))
    count = int(acc["count"])
    comp_count = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acc["type"]]
    fmt = f"<{comp_count}f"
    elem_size = comp_count * 4
    step = stride if stride > 0 else elem_size
    out: list[tuple[float, ...]] = []
    for i in range(count):
        out.append(struct.unpack_from(fmt, bin_chunk, offset + i * step))
    return out


def _read_accessor_indices(gltf: dict[str, Any], bin_chunk: bytes, acc_idx: int) -> list[int]:
    acc = gltf["accessors"][acc_idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    offset = int(bv.get("byteOffset", 0)) + int(acc.get("byteOffset", 0))
    count = int(acc["count"])
    ctype = int(acc["componentType"])
    if ctype == 5123:  # UNSIGNED_SHORT
        return [v[0] for v in struct.iter_unpack("<H", bin_chunk[offset : offset + count * 2])]
    if ctype == 5125:  # UNSIGNED_INT
        return [v[0] for v in struct.iter_unpack("<I", bin_chunk[offset : offset + count * 4])]
    if ctype == 5121:  # UNSIGNED_BYTE
        return list(bin_chunk[offset : offset + count])
    return []


def extract_obstacle_grid(
    glb_path: Path,
    bmin: list[float],
    bmax: list[float],
    cell_size: float = 0.75,
    max_slope_deg: float = 48.0,
    min_obs_y: float = 0.35,
    max_obs_y: float = 2.6,
) -> tuple[int, int, list[list[float]]]:
    """Rasterizes GLB geometry into an XZ grid storing max obstacle height (0.0 if clear walkable)."""
    gltf, bin_chunk = parse_glb(glb_path)
    nodes = gltf.get("nodes", [])
    meshes = gltf.get("meshes", [])

    min_x, min_z = float(bmin[0]), float(bmin[2])
    max_x, max_z = float(bmax[0]), float(bmax[2])
    cols = max(1, int(math.ceil((max_x - min_x) / cell_size)))
    rows = max(1, int(math.ceil((max_z - min_z) / cell_size)))
    height_grid = [[0.0] * cols for _ in range(rows)]
    cos_slope = math.cos(math.radians(max_slope_deg))

    # Build node -> world matrix map (single pass)
    mesh_transforms: list[tuple[int, list[float]]] = []

    def walk(node_idx: int, parent_mtx: list[float]) -> None:
        node = nodes[node_idx]
        wm = _mat4_mul(parent_mtx, _node_local_matrix(node))
        if "mesh" in node:
            mesh_transforms.append((int(node["mesh"]), wm))
        for ch in node.get("children", []):
            walk(ch, wm)

    scenes = gltf.get("scenes", [])
    if nodes:
        roots = scenes[int(gltf.get("scene", 0))].get("nodes", []) if scenes else [0]
        ident = _mat4_identity()
        for r in roots:
            walk(r, ident)
    else:
        mesh_transforms = [(i, _mat4_identity()) for i in range(len(meshes))]

    for m_idx, wm in mesh_transforms:
        for prim in meshes[m_idx].get("primitives", []):
            if prim.get("mode", 4) != 4:
                continue
            pos_idx = prim.get("attributes", {}).get("POSITION")
            if pos_idx is None:
                continue
            raw_pos = _read_accessor_floats(gltf, bin_chunk, pos_idx)
            world_pos = [_transform_point(wm, (p[0], p[1], p[2])) for p in raw_pos]
            if "indices" in prim:
                indices = _read_accessor_indices(gltf, bin_chunk, prim["indices"])
            else:
                indices = list(range(len(world_pos)))

            for t in range(0, len(indices) - 2, 3):
                p0 = world_pos[indices[t]]
                p1 = world_pos[indices[t + 1]]
                p2 = world_pos[indices[t + 2]]
                tri_min_y = min(p0[1], p1[1], p2[1])
                tri_max_y = max(p0[1], p1[1], p2[1])
                if tri_max_y <= min_obs_y or tri_min_y >= max_obs_y:
                    continue

                # Compute face normal Y to distinguish walls / obstacles from ramps
                ux, uy, uz = p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]
                vx, vy, vz = p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]
                nx = uy * vz - uz * vy
                ny = uz * vx - ux * vz
                nz = ux * vy - uy * vx
                nlen = math.sqrt(nx * nx + ny * ny + nz * nz)
                if nlen < 1e-6:
                    continue
                abs_ny = abs(ny) / nlen
                # Skip flat ground/upper deck surfaces; mark vertical walls & steep cover
                if abs_ny >= cos_slope and tri_max_y < 1.1:
                    continue

                t_min_x = min(p0[0], p1[0], p2[0])
                t_max_x = max(p0[0], p1[0], p2[0])
                t_min_z = min(p0[2], p1[2], p2[2])
                t_max_z = max(p0[2], p1[2], p2[2])
                if t_max_x - t_min_x > (max_x - min_x) * 0.7 and t_max_z - t_min_z > (max_z - min_z) * 0.7:
                    continue

                c0 = max(0, int(math.floor((t_min_x - min_x) / cell_size)))
                c1 = min(cols - 1, int(math.floor((t_max_x - min_x) / cell_size)))
                r0 = max(0, int(math.floor((t_min_z - min_z) / cell_size)))
                r1 = min(rows - 1, int(math.floor((t_max_z - min_z) / cell_size)))
                h_val = tri_max_y
                for rr in range(r0, r1 + 1):
                    row_arr = height_grid[rr]
                    for cc in range(c0, c1 + 1):
                        if h_val > row_arr[cc]:
                            row_arr[cc] = h_val
    return cols, rows, height_grid

