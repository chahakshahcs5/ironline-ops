"""
VK-7 SABRE — shared procedural hard-surface helpers for the modular parts.

Coordinate convention (matches the demo assets):
    -X : muzzle / forward
    +X : stock / rear
    +Y : right side of the weapon
    +Z : up

All dimensions are metres. The helpers add geometry directly into a BMesh, so
parts can stay cheap and deterministic while still carrying a lot of
small hard-surface detail (rails, M-LOK slots, screws, control paddles).
"""

from __future__ import annotations

import math

import bmesh
import bpy
from mathutils import Vector

from pipeline_core.blender_utils import make_material
from pipeline_core.bmesh_kit import add_box, add_cylinder, add_strut, finalize_bmesh, set_face_mat_and_uv


# ---------------------------------------------------------------------------
# Material library
# ---------------------------------------------------------------------------

MATERIAL_DEFS = {
    "aluminum":   ("Mat_VK7_Aluminum",   (0.070, 0.074, 0.082, 1.0), 0.78, 0.38),
    "accent":     ("Mat_VK7_Accent",     (0.260, 0.185, 0.095, 1.0), 0.42, 0.52),
    "steel":      ("Mat_VK7_Steel",      (0.190, 0.200, 0.220, 1.0), 0.94, 0.31),
    "polymer":    ("Mat_VK7_Polymer",    (0.042, 0.044, 0.050, 1.0), 0.02, 0.62),
    "rubber":     ("Mat_VK7_Rubber",     (0.020, 0.020, 0.023, 1.0), 0.00, 0.83),
    "optic":      ("Mat_VK7_Optic",      (0.032, 0.035, 0.041, 1.0), 0.70, 0.43),
    "suppressor": ("Mat_VK7_Suppressor", (0.046, 0.048, 0.053, 1.0), 0.55, 0.54),
    "brass":      ("Mat_VK7_Brass",      (0.540, 0.330, 0.095, 1.0), 0.90, 0.34),
    "glass":      ("Mat_VK7_Glass",      (0.026, 0.060, 0.080, 1.0), 0.18, 0.045),
    "reticle":    ("Mat_VK7_Reticle",    (0.012, 0.012, 0.014, 1.0), 0.10, 0.22),
    "light":      ("Mat_VK7_Light",      (0.720, 0.820, 1.000, 1.0), 0.00, 0.08),
}


def materials_for(*names: str):
    """Returns a material list and a name->slot index map for one object."""
    mats = []
    index = {}
    for name in names:
        mat_name, rgba, metallic, roughness = MATERIAL_DEFS[name]
        mats.append(make_material(mat_name, rgba, metallic=metallic, roughness=roughness))
        index[name] = len(mats) - 1
    return mats, index


# ---------------------------------------------------------------------------
# Finalisation
# ---------------------------------------------------------------------------

def finalize(name: str, bm: bmesh.types.BMesh, collection, mats, sharp_deg: float = 34.0):
    """Finalises a BMesh with crisp hard-surface edge shading.

    Faces stay smooth so bevels catch highlights, while edges that fold harder
    than ``sharp_deg`` are marked sharp. Blender 4.1+ honours those marks
    natively, which keeps the silhouette crisp without an auto-smooth modifier.
    """
    # Beveling very thin detail plates can leave microscopic slivers; collapse
    # them so the QA edge-case checks stay clean.
    try:
        bmesh.ops.dissolve_degenerate(bm, dist=2e-6, edges=list(bm.edges))
    except Exception:
        pass
    bm.normal_update()
    limit = math.radians(sharp_deg)
    for edge in bm.edges:
        if len(edge.link_faces) == 2:
            try:
                angle = edge.calc_face_angle(0.0)
            except ValueError:
                angle = 0.0
            if angle > limit:
                edge.smooth = False
    return finalize_bmesh(name, bm, collection, mats, smooth=True)


# ---------------------------------------------------------------------------
# Basic solids
# ---------------------------------------------------------------------------

_AXIS_ROT = {
    "X": (0.0, math.pi * 0.5, 0.0),
    "Y": (math.pi * 0.5, 0.0, 0.0),
    "Z": (0.0, 0.0, 0.0),
}


def box(bm, uv, center, size, mat=0, bevel=0.0016, seg=2, rot=(0.0, 0.0, 0.0)):
    return add_box(bm, uv, center, size, rot_euler=rot, bevel=bevel,
                   bevel_segments=seg, mat_index=mat)


def cyl(bm, uv, center, radius, depth, mat=0, axis="X", segments=24,
        radius2=None, cap_ends=True):
    return add_cylinder(
        bm, uv, center,
        radius1=radius,
        radius2=radius if radius2 is None else radius2,
        depth=depth,
        segments=segments,
        rot_euler=_AXIS_ROT[axis],
        cap_ends=cap_ends,
        mat_index=mat,
    )


def rod(bm, uv, p0, p1, radius, mat=0, segments=16):
    a, b = Vector(p0), Vector(p1)
    delta = b - a
    if delta.length < 1e-6:
        return []
    rot = delta.to_track_quat("Z", "Y").to_euler("XYZ")
    return add_cylinder(
        bm, uv, (a + b) * 0.5,
        radius1=radius, radius2=radius, depth=delta.length,
        segments=segments, rot_euler=rot, mat_index=mat,
    )


def strut(bm, uv, p0, p1, width, depth, mat=0, bevel=0.0012):
    return add_strut(bm, uv, p0, p1, width=width, depth=depth,
                     bevel=bevel, mat_index=mat)


def screw(bm, uv, center, mat=0, axis="Y", radius=0.0024, depth=0.0018, slot=True):
    """Small hex-head fastener with an optional dark driver slot."""
    cyl(bm, uv, center, radius, depth, mat=mat, axis=axis, segments=6)
    if slot:
        dark = max(0, mat - 1) if mat > 0 else 0
        c = list(center)
        # Slot is intentionally shallow and slightly proud so it reads in look-dev.
        if axis == "Y":
            c[1] += depth * 0.55
            box(bm, uv, c, (radius * 0.95, depth * 0.15, radius * 0.24),
                mat=dark, bevel=0.0002, seg=1)
        elif axis == "Z":
            c[2] += depth * 0.55
            box(bm, uv, c, (radius * 0.95, radius * 0.24, depth * 0.15),
                mat=dark, bevel=0.0002, seg=1)
        else:
            c[0] += depth * 0.55
            box(bm, uv, c, (depth * 0.15, radius * 0.95, radius * 0.24),
                mat=dark, bevel=0.0002, seg=1)


def torus(bm, uv, center, major_r, minor_r, mat=0, axis="Y",
          major_seg=16, minor_seg=6):
    """Procedural sling loop / QD ring."""
    c = Vector(center)
    if axis == "Y":
        u, v, a = Vector((1, 0, 0)), Vector((0, 0, 1)), Vector((0, 1, 0))
    elif axis == "X":
        u, v, a = Vector((0, 1, 0)), Vector((0, 0, 1)), Vector((1, 0, 0))
    else:
        u, v, a = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))

    rings = []
    for i in range(major_seg):
        theta = 2.0 * math.pi * i / major_seg
        radial = u * math.cos(theta) + v * math.sin(theta)
        ring = []
        for j in range(minor_seg):
            phi = 2.0 * math.pi * j / minor_seg
            p = c + radial * (major_r + minor_r * math.cos(phi)) + a * (minor_r * math.sin(phi))
            ring.append(bm.verts.new(p))
        rings.append(ring)

    for i in range(major_seg):
        r0, r1 = rings[i], rings[(i + 1) % major_seg]
        for j in range(minor_seg):
            jn = (j + 1) % minor_seg
            f = bm.faces.new([r0[j], r1[j], r1[jn], r0[jn]])
            f.material_index = mat
            u0, u1 = i / major_seg, (i + 1) / major_seg
            v0, v1 = j / minor_seg, (j + 1) / minor_seg
            for loop, coord in zip(f.loops, [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]):
                loop[uv].uv = coord
    return rings


# ---------------------------------------------------------------------------
# Rounded-rectangle lofts (grips, magazine, handguard, stock)
# ---------------------------------------------------------------------------

def rounded_rect_profile(hx: float, hy: float, radius: float, corner_seg: int = 3):
    """CCW rounded rectangle in a local 2D plane."""
    r = min(radius, hx * 0.92, hy * 0.92)
    cx, cy = hx - r, hy - r
    corners = [
        (cx, cy, 0.0),
        (-cx, cy, math.pi * 0.5),
        (-cx, -cy, math.pi),
        (cx, -cy, math.pi * 1.5),
    ]
    points = []
    for px, py, a0 in corners:
        for k in range(corner_seg + 1):
            a = a0 + (math.pi * 0.5) * (k / max(1, corner_seg))
            points.append((px + r * math.cos(a), py + r * math.sin(a)))
    return points


def loft_z(bm, uv, rings, mat=0, cap_start=True, cap_end=True, corner_seg=3):
    """Lofts rounded-rectangle rings stacked along Z.

    Ring dict keys: z, cx, cy, hx (X half-size), hy (Y half-size), r.
    """
    made = []
    for ring in rings:
        profile = rounded_rect_profile(ring["hx"], ring["hy"], ring.get("r", 0.004), corner_seg)
        cx, cy, z = ring["cx"], ring["cy"], ring["z"]
        made.append([bm.verts.new((cx + px, cy + py, z)) for px, py in profile])

    n = len(made[0])
    for i in range(len(made) - 1):
        r0, r1 = made[i], made[i + 1]
        v0, v1 = i / (len(made) - 1), (i + 1) / (len(made) - 1)
        for j in range(n):
            jn = (j + 1) % n
            f = bm.faces.new([r0[j], r0[jn], r1[jn], r1[j]])
            f.material_index = mat
            u0, u1 = j / n, (j + 1) / n
            for loop, coord in zip(f.loops, [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]):
                loop[uv].uv = coord

    if cap_start:
        f = bm.faces.new(list(reversed(made[0])))
        set_face_mat_and_uv(f, uv, mat_index=mat)
    if cap_end:
        f = bm.faces.new(made[-1])
        set_face_mat_and_uv(f, uv, mat_index=mat)
    return made


def _chamfer_profile(hy: float, hz: float, chamfer: float):
    """Eight-point chamfered rectangle: the signature slim M-LOK silhouette."""
    c = min(chamfer, hy * 0.78, hz * 0.78)
    return [
        (hy - c, hz), (hy, hz - c), (hy, -hz + c), (hy - c, -hz),
        (-hy + c, -hz), (-hy, -hz + c), (-hy, hz - c), (-hy + c, hz),
    ]


def loft_x_chamfer(bm, uv, rings, mat=0, cap_start=True, cap_end=True):
    """Lofts chamfered-rectangle rings along X.

    Ring dict keys: x, cy, cz, hy, hz, chamfer.
    """
    made = []
    for ring in rings:
        profile = _chamfer_profile(ring["hy"], ring["hz"], ring.get("chamfer", 0.008))
        cy, cz, x = ring["cy"], ring["cz"], ring["x"]
        made.append([bm.verts.new((x, cy + py, cz + pz)) for py, pz in profile])

    n = len(made[0])
    for i in range(len(made) - 1):
        r0, r1 = made[i], made[i + 1]
        v0, v1 = i / (len(made) - 1), (i + 1) / (len(made) - 1)
        for j in range(n):
            jn = (j + 1) % n
            f = bm.faces.new([r0[j], r0[jn], r1[jn], r1[j]])
            f.material_index = mat
            u0, u1 = j / n, (j + 1) / n
            for loop, coord in zip(f.loops, [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]):
                loop[uv].uv = coord

    if cap_start:
        f = bm.faces.new(list(reversed(made[0])))
        set_face_mat_and_uv(f, uv, mat_index=mat)
    if cap_end:
        f = bm.faces.new(made[-1])
        set_face_mat_and_uv(f, uv, mat_index=mat)
    return made


def loft_x(bm, uv, rings, mat=0, cap_start=True, cap_end=True, corner_seg=4):
    """Lofts rounded-rectangle rings stacked along X.

    Ring dict keys: x, cy, cz, hy (Y half-size), hz (Z half-size), r.
    """
    made = []
    for ring in rings:
        profile = rounded_rect_profile(ring["hy"], ring["hz"], ring.get("r", 0.006), corner_seg)
        cy, cz, x = ring["cy"], ring["cz"], ring["x"]
        made.append([bm.verts.new((x, cy + py, cz + pz)) for py, pz in profile])

    n = len(made[0])
    for i in range(len(made) - 1):
        r0, r1 = made[i], made[i + 1]
        v0, v1 = i / (len(made) - 1), (i + 1) / (len(made) - 1)
        for j in range(n):
            jn = (j + 1) % n
            f = bm.faces.new([r0[j], r0[jn], r1[jn], r1[j]])
            f.material_index = mat
            u0, u1 = j / n, (j + 1) / n
            for loop, coord in zip(f.loops, [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]):
                loop[uv].uv = coord

    if cap_start:
        f = bm.faces.new(list(reversed(made[0])))
        set_face_mat_and_uv(f, uv, mat_index=mat)
    if cap_end:
        f = bm.faces.new(made[-1])
        set_face_mat_and_uv(f, uv, mat_index=mat)
    return made


# ---------------------------------------------------------------------------
# Repeating weapon details
# ---------------------------------------------------------------------------

def picatinny(bm, uv, x0, x1, base_z, mat_base, mat_tooth,
              width=0.028, base_h=0.006, tooth_h=0.007,
              pitch=0.0125, tooth_fraction=0.58):
    """Full-length Picatinny rail: continuous base + individually cut teeth."""
    mid = (x0 + x1) * 0.5
    box(bm, uv, (mid, 0.0, base_z + base_h * 0.5),
        (x1 - x0, width, base_h), mat=mat_base, bevel=0.0012, seg=2)
    count = max(1, int((x1 - x0) / pitch))
    for i in range(count):
        cx = x0 + pitch * (i + 0.5)
        box(bm, uv, (cx, 0.0, base_z + base_h + tooth_h * 0.5),
            (pitch * tooth_fraction, width * 0.96, tooth_h),
            mat=mat_tooth, bevel=0.0007, seg=1)


def mlok_slot(bm, uv, center, length, height, mat_dark, mat_rim=None, side="Y+"):
    """Layered dark inset plate that reads as a real M-LOK cut-out."""
    cx, cy, cz = center
    if side in ("Y+", "Y-"):
        sign = 1.0 if side == "Y+" else -1.0
        if mat_rim is not None:
            box(bm, uv, (cx, cy + sign * 0.00025, cz), (length, 0.0006, height),
                mat=mat_rim, bevel=0.0004, seg=1)
        box(bm, uv, (cx, cy + sign * 0.00075, cz), (length * 0.84, 0.0008, height * 0.66),
            mat=mat_dark, bevel=0.0005, seg=1)
    elif side in ("Z+", "Z-"):
        sign = 1.0 if side == "Z+" else -1.0
        if mat_rim is not None:
            box(bm, uv, (cx, cy, cz + sign * 0.00025), (length, height, 0.0006),
                mat=mat_rim, bevel=0.0004, seg=1)
        box(bm, uv, (cx, cy, cz + sign * 0.00075), (length * 0.84, height * 0.66, 0.0008),
            mat=mat_dark, bevel=0.0005, seg=1)


def grooved_panel(bm, uv, center, size, mat, ribs=4, rib_mat=None, axis="Y"):
    """Raised polymer/rubber panel with shallow horizontal grip grooves."""
    box(bm, uv, center, size, mat=mat, bevel=0.0018, seg=2)
    if rib_mat is None:
        rib_mat = mat
    cx, cy, cz = center
    sx, sy, sz = size
    for i in range(ribs):
        t = (i + 0.5) / ribs - 0.5
        if axis == "Y":
            box(bm, uv, (cx, cy + (1 if sy < 0.01 else -1) * (sy * 0.52), cz + t * sz * 0.78),
                (sx * 0.88, sy * 0.10, sz * 0.055), mat=rib_mat, bevel=0.0003, seg=1)
        else:
            box(bm, uv, (cx + t * sx * 0.78, cy, cz + sz * 0.52),
                (sx * 0.055, sy * 0.88, sz * 0.10), mat=rib_mat, bevel=0.0003, seg=1)


def vent_slot(bm, uv, center, size, mat, axis="X"):
    """Thin dark recessed detail used for muzzle-brake ports and heat vents."""
    box(bm, uv, center, size, mat=mat, bevel=0.0004, seg=1)
