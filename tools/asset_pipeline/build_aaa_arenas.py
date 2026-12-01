"""Rebuilds all 5 multiplayer arenas with real Poly Haven scanned PBR textures, multi-tier stairs/ramps, trusses, arches, ribbed containers, sandbags, and clear navigation lanes."""
import math
import os
import json
import numpy as np
from PIL import Image
from gltf_pbr_builder import MeshBuilder

PBR_ROOT = os.path.join("assets", "textures", "pbr")


def load_ph_mat(tex_id, name, base_tint=(1.0, 1.0, 1.0), metallic=1.0, roughness=1.0, emissive=None):
    tdir = os.path.join(PBR_ROOT, tex_id)
    bc = Image.open(os.path.join(tdir, "diff_512.jpg")).convert("RGB")
    arm = Image.open(os.path.join(tdir, "arm_512.jpg")).convert("RGB")
    nrm = Image.open(os.path.join(tdir, "nor_gl_512.png")).convert("RGB")
    m = {
        "name": name,
        "baseColorFactor": [base_tint[0], base_tint[1], base_tint[2], 1.0],
        "metallicFactor": metallic,
        "roughnessFactor": roughness,
        "baseColorTex": bc,
        "armTex": arm,
        "normalTex": nrm,
    }
    if emissive is not None:
        m["emissiveFactor"] = emissive
    return m


def add_exterior_world_backdrop(mb, hx, hz, biome, wall_mat, trim_mat, accent_mat, glass_mat=None):
    """Builds biome-specific surrounding world terrain & architectural landmarks beyond perimeter walls."""
    g_mat = glass_mat if glass_mat is not None else trim_mat
    ring_dist = max(hx, hz)

    # Extended surrounding terrain skirt (except rooftop skyscraper where abyss lies below!)
    if biome != "skyline":
        skirt_y = -0.36
        skirt_sz = ring_dist * 2.0 + 76.0
        mb.add_box((0.0, skirt_y - 0.15, 0.0), (skirt_sz, 0.30, skirt_sz), mat=wall_mat, uv_scale=0.14)

    def add_windowed_building(cx, cy_base, cz, w, h, d, body_m, roof_m, win_m, floors=3, rot_y=0.0):
        ca, sa = math.cos(rot_y), math.sin(rot_y)
        def wp(lx, ly, lz):
            return (cx + lx * ca + lz * sa, cy_base + ly, cz - lx * sa + lz * ca)
        mb.add_box(wp(0.0, h * 0.5, 0.0), (w, h, d), mat=body_m, uv_scale=0.18, rot_xyz=(0.0, rot_y, 0.0))
        mb.add_chamfer_box(wp(0.0, h + 0.22, 0.0), (w + 0.45, 0.44, d + 0.45), bevel=0.06, mat=roof_m, uv_scale=0.25, rot_xyz=(0.0, rot_y, 0.0))
        # Stepped mechanical penthouse + HVAC box
        mb.add_box(wp(w * 0.14, h + 0.95, 0.0), (w * 0.42, 1.15, d * 0.42), mat=roof_m, uv_scale=0.28, rot_xyz=(0.0, rot_y, 0.0))
        # Recessed horizontal glazed ribbon windows on all 4 facades
        for fl in range(floors):
            wy = 2.0 + fl * ((h - 2.4) / max(1, floors))
            mb.add_box(wp(0.0, wy, d * 0.5 + 0.04), (w * 0.80, 0.72, 0.08), mat=win_m, uv_scale=0.4, rot_xyz=(0.0, rot_y, 0.0))
            mb.add_box(wp(0.0, wy, -d * 0.5 - 0.04), (w * 0.80, 0.72, 0.08), mat=win_m, uv_scale=0.4, rot_xyz=(0.0, rot_y, 0.0))
            mb.add_box(wp(w * 0.5 + 0.04, wy, 0.0), (0.08, 0.72, d * 0.80), mat=win_m, uv_scale=0.4, rot_xyz=(0.0, rot_y, 0.0))
            mb.add_box(wp(-w * 0.5 - 0.04, wy, 0.0), (0.08, 0.72, d * 0.80), mat=win_m, uv_scale=0.4, rot_xyz=(0.0, rot_y, 0.0))

    def add_hangar(cx, cz, w, h, d, body_m, roof_m, rot_y=0.0):
        ca, sa = math.cos(rot_y), math.sin(rot_y)
        def wp(lx, ly, lz):
            return (cx + lx * ca + lz * sa, ly, cz - lx * sa + lz * ca)
        mb.add_box(wp(0.0, h * 0.5, 0.0), (w, h, d), mat=body_m, uv_scale=0.18, rot_xyz=(0.0, rot_y, 0.0))
        mb.add_chamfer_box(wp(0.0, h + 0.45, 0.0), (w + 0.6, 0.9, d + 0.6), bevel=0.22, mat=roof_m, uv_scale=0.22, rot_xyz=(0.0, rot_y, 0.0))
        # Large steel roll-up hangar bay door + lintel beam
        mb.add_box(wp(0.0, h * 0.38, d * 0.5 + 0.05), (w * 0.54, h * 0.72, 0.10), mat=roof_m, uv_scale=0.35, rot_xyz=(0.0, rot_y, 0.0))
        mb.add_box(wp(0.0, h * 0.76, d * 0.5 + 0.12), (w * 0.60, 0.35, 0.24), mat=accent_mat, uv_scale=0.4, rot_xyz=(0.0, rot_y, 0.0))

    def add_radio_mast(cx, cz, height=18.0):
        for dx, dz in ((-0.75, -0.75), (0.75, -0.75), (-0.75, 0.75), (0.75, 0.75)):
            mb.add_cylinder((cx + dx, 0.0, cz + dz), (cx + dx * 0.25, height, cz + dz * 0.25), 0.10, 0.06, segs=6, mat=trim_mat)
        for y in (height * 0.33, height * 0.66, height):
            mb.add_chamfer_box((cx, y, cz), (1.35 if y < height else 0.7, 0.22, 1.35 if y < height else 0.7), bevel=0.03, mat=accent_mat)
        mb.add_cylinder((cx, height, cz), (cx, height + 3.2, cz), 0.06, 0.03, segs=6, mat=accent_mat)

    if biome == "compound":
        # Military base exterior: hangars, barracks, comms array tower & water tower
        add_hangar(-ring_dist - 12.0, -8.0, 14.0, 6.2, 18.0, wall_mat, trim_mat, rot_y=0.08)
        add_hangar(ring_dist + 13.0, 10.0, 13.0, 5.8, 16.0, wall_mat, trim_mat, rot_y=-0.06)
        add_windowed_building(0.0, 0.0, -ring_dist - 15.0, 18.0, 7.2, 9.0, wall_mat, trim_mat, g_mat, floors=2)
        add_windowed_building(-14.0, 0.0, ring_dist + 15.0, 12.0, 6.6, 8.5, wall_mat, trim_mat, g_mat, floors=2)
        add_windowed_building(14.0, 0.0, ring_dist + 15.0, 11.0, 5.8, 8.0, trim_mat, wall_mat, g_mat, floors=2)
        add_radio_mast(ring_dist + 10.0, -ring_dist - 9.0, height=16.5)
        # Water tower on legs at NW exterior
        wx, wz = -ring_dist - 9.5, ring_dist + 9.5
        for lx, lz in ((-1.1, -1.1), (1.1, -1.1), (-1.1, 1.1), (1.1, 1.1)):
            mb.add_cylinder((wx + lx, 0.0, wz + lz), (wx + lx * 0.75, 7.5, wz + lz * 0.75), 0.14, 0.12, segs=8, mat=trim_mat)
        mb.add_cylinder((wx, 7.4, wz), (wx, 10.4, wz), 2.1, 2.1, segs=14, mat=accent_mat, uv_scale=0.3)
        mb.add_cylinder((wx, 10.4, wz), (wx, 11.5, wz), 2.25, 0.2, segs=14, mat=trim_mat)
    elif biome == "urban":
        placements = [
            (-ring_dist - 13.0, -14.0, 14.0, 12.5, 11.0, 3, 0.05),
            (-ring_dist - 13.5, 13.0, 13.0, 10.5, 12.0, 3, -0.04),
            (ring_dist + 13.0, -12.0, 13.0, 14.0, 11.5, 4, -0.06),
            (ring_dist + 13.5, 14.0, 14.0, 11.0, 12.0, 3, 0.03),
            (-11.0, -ring_dist - 14.0, 14.0, 10.0, 10.0, 3, 0.0),
            (11.0, -ring_dist - 14.0, 12.0, 13.0, 10.0, 4, 0.02),
            (-11.0, ring_dist + 14.0, 12.0, 11.5, 10.0, 3, -0.02),
            (11.0, ring_dist + 14.0, 14.0, 9.5, 10.0, 2, 0.0),
        ]
        for bx, bz, w, h, d, fl, ry in placements:
            add_windowed_building(bx, 0.0, bz, w, h, d, wall_mat, trim_mat, g_mat, floors=fl, rot_y=ry)
    elif biome == "port":
        # Distant stacked port cargo containers + 2 dock cranes + harbor warehouse
        for bx, bz, w, d, h in (
            (-ring_dist - 13.0, -10.0, 7.0, 14.0, 5.2),
            (-ring_dist - 13.0, 10.0, 7.0, 14.0, 7.8),
            (ring_dist + 13.0, -8.0, 7.0, 14.0, 7.8),
            (ring_dist + 13.0, 11.0, 7.0, 14.0, 5.2),
        ):
            mb.add_box((bx, h * 0.5, bz), (w, h, d), mat=accent_mat, uv_scale=0.22)
        add_hangar(0.0, -ring_dist - 16.0, 22.0, 7.0, 12.0, wall_mat, trim_mat)
        for cx in (-18.0, 18.0):
            cz = ring_dist + 15.0
            for dx in (-2.5, 2.5):
                mb.add_box((cx + dx, 7.5, cz), (0.85, 15.0, 0.95), mat=accent_mat, uv_scale=0.3)
            mb.add_chamfer_box((cx, 15.2, cz), (14.0, 1.1, 2.6), bevel=0.06, mat=accent_mat, rot_xyz=(0.0, 0.35, 0.0))
    elif biome == "industrial":
        add_hangar(-ring_dist - 14.0, 0.0, 14.0, 8.0, 26.0, wall_mat, trim_mat)
        add_hangar(ring_dist + 14.0, 0.0, 14.0, 8.0, 26.0, wall_mat, trim_mat)
        for sx, sz in ((-ring_dist - 11.0, -14.0), (-ring_dist - 11.0, 14.0), (ring_dist + 11.0, -14.0), (ring_dist + 11.0, 14.0)):
            mb.add_cylinder((sx, 0.0, sz), (sx, 20.0, sz), 1.9, 1.3, segs=16, mat=trim_mat, uv_scale=0.25)
            mb.add_cylinder((sx, 19.6, sz), (sx, 20.3, sz), 1.45, 1.45, segs=16, mat=accent_mat)
    elif biome == "desert":
        # Stepped desert canyon mesas & radar ridgeline
        mesas = [
            (-ring_dist - 16.0, -14.0, 18.0, 10.5, 16.0),
            (-ring_dist - 15.0, 15.0, 16.0, 8.2, 18.0),
            (ring_dist + 16.0, -12.0, 19.0, 11.0, 17.0),
            (ring_dist + 15.0, 14.0, 15.0, 7.5, 16.0),
            (0.0, -ring_dist - 17.0, 26.0, 9.5, 13.0),
            (0.0, ring_dist + 17.0, 24.0, 8.0, 13.0),
        ]
        for mx, mz, mw, mh, md in mesas:
            mb.add_chamfer_box((mx, mh * 0.25, mz), (mw, mh * 0.5, md), bevel=0.9, mat=wall_mat, uv_scale=0.15)
            mb.add_chamfer_box((mx, mh * 0.72, mz), (mw * 0.70, mh * 0.45, md * 0.68), bevel=0.75, mat=wall_mat, uv_scale=0.16)
        add_radio_mast(ring_dist + 12.0, -ring_dist - 10.0, height=15.0)
    elif biome == "arctic":
        # Polar snow ridges + 2 geodesic radar domes
        for px, pz, rw, rh in (
            (-ring_dist - 16.0, -12.0, 18.0, 9.5),
            (ring_dist + 16.0, 12.0, 18.0, 10.2),
            (-12.0, -ring_dist - 16.0, 20.0, 8.8),
            (12.0, ring_dist + 16.0, 20.0, 8.5),
        ):
            mb.add_chamfer_box((px, rh * 0.4, pz), (rw, rh * 0.8, 14.0), bevel=1.4, mat=wall_mat, uv_scale=0.14)
        for rx, rz in ((-ring_dist - 10.0, ring_dist + 9.0), (ring_dist + 10.0, -ring_dist - 9.0)):
            mb.add_cylinder((rx, 0.0, rz), (rx, 3.2, rz), 3.6, 3.3, segs=14, mat=trim_mat)
            mb.add_cylinder((rx, 3.2, rz), (rx, 6.4, rz), 3.1, 0.8, segs=14, mat=accent_mat)
    elif biome == "skyline":
        # Lower skyscraper concrete core underneath rooftop + surrounding towering downtown skyscrapers!
        mb.add_box((0.0, -14.0, 0.0), (hx * 2.15, 28.0, hz * 2.15), mat=wall_mat, uv_scale=0.12)
        towers = [
            (-ring_dist - 14.0, -18.0, 14.0, 48.0, 14.0, 0.04),
            (-ring_dist - 15.0, 4.0, 12.0, 56.0, 13.0, -0.03),
            (-ring_dist - 13.0, 22.0, 13.0, 42.0, 12.0, 0.05),
            (ring_dist + 14.0, -20.0, 13.0, 52.0, 13.0, -0.05),
            (ring_dist + 15.0, 2.0, 14.0, 62.0, 14.0, 0.02),
            (ring_dist + 14.0, 20.0, 12.0, 46.0, 12.0, -0.04),
            (-16.0, -ring_dist - 15.0, 15.0, 50.0, 12.0, 0.0),
            (6.0, -ring_dist - 16.0, 13.0, 58.0, 13.0, 0.03),
            (-8.0, ring_dist + 15.0, 14.0, 44.0, 12.0, -0.02),
            (15.0, ring_dist + 15.0, 13.0, 54.0, 13.0, 0.04),
        ]
        for tx, tz, tw, th, td, ry in towers:
            add_windowed_building(tx, -28.0, tz, tw, th, td, wall_mat, trim_mat, g_mat, floors=9, rot_y=ry)
    elif biome == "greenhouse":
        # Lush garden retaining walls & glasshouse conservatory annexes outside
        for sx in (-ring_dist - 11.5, ring_dist + 11.5):
            mb.add_chamfer_box((sx, 2.5, 0.0), (10.0, 5.0, 26.0), bevel=0.35, mat=trim_mat, uv_scale=0.22)
        for sz in (-ring_dist - 12.0, ring_dist + 12.0):
            mb.add_chamfer_box((0.0, 2.2, sz), (28.0, 4.4, 9.0), bevel=0.35, mat=wall_mat, uv_scale=0.22)


def add_perimeter_fortifications(mb, hx, hz, wall_h, wall_mat, trim_mat, rail_mat, corner_mat, biome="compound"):
    """Builds chamfered buttressed perimeter compound walls + gatehouses + biome-coherent exterior world."""
    t = 0.85
    # 4 outer walls with top chamfered concrete coping
    for sx, sz, lx, lz in (
        (0.0, hz + t * 0.5, hx * 2.0 + t * 2.0, t),
        (0.0, -(hz + t * 0.5), hx * 2.0 + t * 2.0, t),
        (hx + t * 0.5, 0.0, t, hz * 2.0),
        (-(hx + t * 0.5), 0.0, t, hz * 2.0),
    ):
        mb.add_box((sx, wall_h * 0.5, sz), (lx, wall_h, lz), mat=wall_mat, uv_scale=0.35)
        mb.add_chamfer_box((sx, wall_h + 0.14, sz), (lx + 0.25, 0.28, lz + 0.25), bevel=0.04, mat=trim_mat, uv_scale=0.4)

    # Regularly spaced structural pilasters / buttresses + upper security cornice along walls
    for x in np.linspace(-hx + 4.0, hx - 4.0, 5):
        for sz in (hz - 0.12, -hz + 0.12):
            mb.add_chamfer_box((float(x), wall_h * 0.52, sz), (0.95, wall_h * 1.04, 0.55), bevel=0.05, mat=trim_mat, uv_scale=0.45)
    for z in np.linspace(-hz + 4.0, hz - 4.0, 5):
        for sx in (hx - 0.12, -hx + 0.12):
            mb.add_chamfer_box((sx, wall_h * 0.52, float(z)), (0.55, wall_h * 1.04, 0.95), bevel=0.05, mat=trim_mat, uv_scale=0.45)

    # Architectural corner watchtower bastions rising cleanly above wall intersections (outside playable bounds)
    if biome not in ("metro", "skyline"):
        for cx_s in (-1.0, 1.0):
            for cz_s in (-1.0, 1.0):
                tx = cx_s * (hx + 1.2)
                tz = cz_s * (hz + 1.2)
                mb.add_chamfer_box((tx, (wall_h + 2.2) * 0.5, tz), (3.4, wall_h + 2.2, 3.4), bevel=0.08, mat=wall_mat, uv_scale=0.32)
                mb.add_chamfer_box((tx, wall_h + 2.35, tz), (4.0, 0.34, 4.0), bevel=0.05, mat=trim_mat, uv_scale=0.4)
                mb.add_chamfer_box((tx, wall_h + 3.15, tz), (2.8, 1.25, 2.8), bevel=0.06, mat=rail_mat, uv_scale=0.45)

    add_exterior_world_backdrop(mb, hx, hz, biome, wall_mat, trim_mat, rail_mat, glass_mat=corner_mat)


def add_sandbag_bunker(mb, cx, cz, yaw=0.0, length=3.0, rows=3, sand_mat=4):
    """Builds realistic staggered sandbag courses with soft curved sacks."""
    R_c, R_s = math.cos(yaw), math.sin(yaw)
    n_bags = max(3, int(length / 0.58))
    for r in range(rows):
        y = 0.12 + r * 0.20
        off_x = 0.25 if (r % 2 == 1) else 0.0
        count = n_bags - (r % 2)
        for i in range(count):
            lx = -length * 0.5 + 0.30 + i * 0.58 + off_x
            lz = (i % 2) * 0.02
            wx = cx + lx * R_c - lz * R_s
            wz = cz + lx * R_s + lz * R_c
            mb.add_chamfer_box((wx, y, wz), (0.54, 0.21, 0.34), bevel=0.06, mat=sand_mat, uv_scale=1.2, rot_xyz=(0.0, -yaw, 0.0))


def add_shipping_container(mb, cx, cy, cz, yaw=0.0, mat=0, trim_mat=1, open_ends=False, length=6.0, width=2.45, height=2.60):
    """Realistic ISO shipping container with corrugated ribs, corner castings, and optional walk-through interior!"""
    wt = 0.14
    half_h = height * 0.5
    half_w = width * 0.5
    half_l = length * 0.5
    # Corner structural steel frame
    for sy in (cy + 0.12, cy + height - 0.12):
        for sx in (-half_l, half_l):
            mb.add_chamfer_box((cx + sx * math.cos(yaw), sy, cz - sx * math.sin(yaw)), (0.20, 0.22, width), bevel=0.02, mat=trim_mat, rot_xyz=(0, yaw, 0))
    # Main shell rotated cleanly around Y
    ca, sa = math.cos(yaw), math.sin(yaw)
    def wp(lx, ly, lz):
        return (cx + lx * ca + lz * sa, cy + ly, cz - lx * sa + lz * ca)

    # Roof & floor slabs
    mb.add_box(wp(0, 0.07, 0), (length, 0.14, width), mat=trim_mat, uv_scale=0.5, rot_xyz=(0, yaw, 0))
    mb.add_box(wp(0, height - 0.08, 0), (length, 0.16, width), mat=mat, uv_scale=0.45, rot_xyz=(0, yaw, 0))
    # Corrugated side walls
    for zsign in (-1.0, 1.0):
        mb.add_box(wp(0, half_h, zsign * (half_w - wt * 0.5)), (length, height - 0.2, wt), mat=mat, uv_scale=0.48, rot_xyz=(0, yaw, 0))
        # Physical 3D vertical corrugation ribs every 0.45m!
        for rx in np.linspace(-half_l + 0.35, half_l - 0.35, 11):
            mb.add_box(wp(float(rx), half_h, zsign * (half_w + 0.02)), (0.14, height - 0.30, 0.06), mat=mat, uv_scale=0.8, rot_xyz=(0, yaw, 0))
    if not open_ends:
        for xsign in (-1.0, 1.0):
            mb.add_box(wp(xsign * (half_l - wt * 0.5), half_h, 0), (wt, height - 0.2, width), mat=mat, uv_scale=0.48, rot_xyz=(0, yaw, 0))
            # Dual cargo door locking bars!
            for bz in (-0.28, 0.28):
                mb.add_cylinder(wp(xsign * (half_l + 0.03), 0.25, bz), wp(xsign * (half_l + 0.03), height - 0.25, bz), 0.024, segs=8, mat=trim_mat)
    else:
        # Door frames swung open for interior walk-through
        for xsign in (-1.0, 1.0):
            for zsign in (-1.0, 1.0):
                mb.add_box(wp(xsign * (half_l - 0.08), half_h, zsign * (half_w - 0.12)), (0.18, height - 0.2, 0.22), mat=trim_mat, uv_scale=0.6, rot_xyz=(0, yaw, 0))


def add_walkable_catwalk(mb, cx, y, cz, length, width, deck_mat, rail_mat, along_z=True):
    """Adds a solid industrial platform + safety toe-kick & dual steel guardrails."""
    sx, sz = (width, length) if along_z else (length, width)
    mb.add_chamfer_box((cx, y - 0.12, cz), (sx, 0.24, sz), bevel=0.03, mat=deck_mat, uv_scale=0.5)
    # Guardrails along long outer sides
    rh = 1.02
    if along_z:
        for s in (-1.0, 1.0):
            rx = cx + s * (width * 0.5 - 0.06)
            mb.add_cylinder((rx, y + rh, cz - length * 0.5), (rx, y + rh, cz + length * 0.5), 0.032, segs=8, mat=rail_mat)
            mb.add_cylinder((rx, y + rh * 0.5, cz - length * 0.5), (rx, y + rh * 0.5, cz + length * 0.5), 0.022, segs=8, mat=rail_mat)
            for pz in np.linspace(cz - length * 0.48, cz + length * 0.48, 5):
                mb.add_cylinder((rx, y, float(pz)), (rx, y + rh + 0.04, float(pz)), 0.030, segs=8, mat=rail_mat)
    else:
        for s in (-1.0, 1.0):
            rz = cz + s * (width * 0.5 - 0.06)
            mb.add_cylinder((cx - length * 0.5, y + rh, rz), (cx + length * 0.5, y + rh, rz), 0.032, segs=8, mat=rail_mat)
            mb.add_cylinder((cx - length * 0.5, y + rh * 0.5, rz), (cx + length * 0.5, y + rh * 0.5, rz), 0.022, segs=8, mat=rail_mat)
            for px in np.linspace(cx - length * 0.48, cx + length * 0.48, 5):
                mb.add_cylinder((float(px), y, rz), (float(px), y + rh + 0.04, rz), 0.030, segs=8, mat=rail_mat)


def build_urban_courtyard():
    # Materials carefully named to match PhysicsWorld surface tags!
    mats = [
        load_ph_mat("concrete_floor_worn_001", "concrete_courtyard"),       # 0 concrete
        load_ph_mat("asphalt_02", "asphalt_avenue"),                        # 1 asphalt
        load_ph_mat("red_brick", "brick_masonry"),                          # 2 brick
        load_ph_mat("concrete_floor_02", "concrete_trim", (0.86, 0.84, 0.80)), # 3 light concrete trim
        load_ph_mat("metal_plate", "metal_ironwork", (0.55, 0.58, 0.62)),   # 4 metal railings & awnings
        load_ph_mat("painted_metal_shutter", "metal_blue_door", (0.55, 0.72, 0.88)), # 5 metal shutters
        load_ph_mat("coast_sand_rocks_02", "sand_bags", (0.82, 0.76, 0.64)),# 6 sandbags & plaza planters
    ]
    mb = MeshBuilder()
    # Ground: outer asphalt road ring + inner recessed stone courtyard plaza!
    mb.add_box((0.0, -0.25, 0.0), (46.0, 0.50, 48.0), mat=1, uv_scale=0.22)
    mb.add_chamfer_box((0.0, 0.03, 0.0), (26.0, 0.08, 30.0), bevel=0.03, mat=0, uv_scale=0.35)
    # Stone inlaid trim borders around plaza
    for sz in (-15.0, 15.0):
        mb.add_chamfer_box((0.0, 0.06, sz), (26.2, 0.12, 0.65), bevel=0.03, mat=3, uv_scale=0.5)

    add_perimeter_fortifications(mb, 22.0, 22.0, 5.4, wall_mat=2, trim_mat=3, rail_mat=4, corner_mat=5, biome="urban")

    # Central stepped octagonal monument / tactical cover plinth (keep zone_b (-6.5,0,0) crystal clear!)
    mb.add_chamfer_box((0.0, 0.14, 0.0), (4.6, 0.28, 4.6), bevel=0.06, mat=3, uv_scale=0.45)
    mb.add_chamfer_box((0.0, 0.42, 0.0), (3.2, 0.30, 3.2), bevel=0.06, mat=2, uv_scale=0.5)
    mb.add_chamfer_box((0.0, 1.35, 0.0), (1.35, 1.65, 1.35), bevel=0.08, mat=3, uv_scale=0.55)
    mb.add_chamfer_box((0.0, 2.24, 0.0), (1.65, 0.18, 1.65), bevel=0.04, mat=4, uv_scale=0.6)

    # Twin Flanking 2-Story Masonry Colonnade Buildings at X = +/- 14.5!
    # Notice patrols at (-16, 0.1, 0) & (16, 0.1, 0) and (-6.5/6.5, 0.1, 0) stay completely open!
    for xsign in (-1.0, 1.0):
        bx = xsign * 18.8
        # Outer building massing with pitched parapet wall & shuttered bays
        mb.add_box((bx, 2.4, 0.0), (2.2, 4.8, 16.0), mat=2, uv_scale=0.32)
        mb.add_chamfer_box((bx, 4.95, 0.0), (2.6, 0.32, 16.4), bevel=0.05, mat=3, uv_scale=0.4)
        for wz in (-5.0, 0.0, 5.0):
            mb.add_box((bx - xsign * 1.12, 3.0, wz), (0.14, 1.6, 2.1), mat=5, uv_scale=0.6)

        # Second-floor accessible balcony overlooking plaza (along x = +/- 13.8, clear of x = +/-16 lane!)
        # Wait: patrol at (-16, 0.1, 0) is between 13.8 and 18.8 -> perfect covered arcade corridor!
        bal_x = xsign * 13.5
        mb.add_chamfer_box((bal_x, 2.35, 0.0), (2.4, 0.24, 13.5), bevel=0.04, mat=3, uv_scale=0.45)
        # Colonnade arched pillars supporting balcony (leaving wide openings at z = -4..4!)
        for pz in (-6.2, -2.2, 2.2, 6.2):
            px = bal_x - xsign * 0.85
            mb.add_chamfer_box((px, 0.22, pz), (0.68, 0.44, 0.68), bevel=0.04, mat=3, uv_scale=0.5)
            mb.add_cylinder((px, 0.44, pz), (px, 2.15, pz), 0.24, 0.21, segs=14, mat=0, uv_scale=0.5)
            mb.add_chamfer_box((px, 2.22, pz), (0.64, 0.22, 0.64), bevel=0.04, mat=3, uv_scale=0.5)
        # Balcony stone parapet & iron guardrails
        mb.add_chamfer_box((bal_x - xsign * 1.05, 2.75, 0.0), (0.24, 0.56, 13.5), bevel=0.03, mat=2, uv_scale=0.5)
        # Walkable solid staircases up both North & South ends of each balcony!
        mb.add_stair_flight(bal_x, 0.0, bal_x, 2.35, z_center=8.6, width=2.2, step_count=10, mat=3)
        # Wait - add_stair_flight steps along X! Let's step cleanly along X from plaza inward or along Z!
        # Since bal_x is constant, let's build a clean ramp/stair flight stepping from z=10.5 -> 6.75 by placing boxes!
        for st in range(10):
            sz = 10.6 - (st + 0.5) * 0.38
            sh = (st + 1) * 0.235
            mb.add_box((bal_x, sh * 0.5, sz), (2.2, sh, 0.42), mat=3, uv_scale=0.5)
        for st in range(10):
            sz = -10.6 + (st + 0.5) * 0.38
            sh = (st + 1) * 0.235
            mb.add_box((bal_x, sh * 0.5, sz), (2.2, sh, 0.42), mat=3, uv_scale=0.5)

    # Tactical Sandbag & Masonry Choke Cover Walls flanking mid plaza (respecting zone_a z=11, zone_c z=-11, pats +/-9)
    for sx, sz, yaw in ((-5.2, 6.2, 0.25), (5.2, -6.2, 0.25), (-8.5, -5.8, -0.35), (8.5, 5.8, -0.35)):
        add_sandbag_bunker(mb, sx, sz, yaw=yaw, length=3.2, rows=4, sand_mat=6)
    # Concrete archway gates framing North/South spawn approaches (z = +/- 14.5)
    for sz in (-14.5, 14.5):
        for lx in (-4.4, 4.4):
            mb.add_chamfer_box((lx, 1.85, sz), (0.85, 3.7, 0.85), bevel=0.06, mat=3, uv_scale=0.45)
        mb.add_chamfer_box((0.0, 3.85, sz), (10.0, 0.65, 0.95), bevel=0.06, mat=3, uv_scale=0.4)

    tris = mb.export_glb("assets/models/maps/urban_courtyard.glb", mats, "Urban_Courtyard")
    print(f"[Arena] urban_courtyard.glb -> {tris} tris")


def build_training_compound():
    mats = [
        load_ph_mat("concrete_floor_02", "concrete_floor"),
        load_ph_mat("concrete_floor_worn_001", "concrete_bunker"),
        load_ph_mat("painted_metal_shutter", "metal_killhouse", (0.68, 0.76, 0.84)),
        load_ph_mat("plywood", "wood_breach_wall"),
        load_ph_mat("metal_plate", "steel_gantry"),
        load_ph_mat("rust_coarse_01", "metal_truss"),
        load_ph_mat("coast_sand_rocks_02", "sand_berm", (0.78, 0.72, 0.60)),
    ]
    mb = MeshBuilder()
    # Ground: outer proving tarmac apron + central tactical range lane inlay
    mb.add_box((0.0, -0.25, 0.0), (42.0, 0.50, 44.0), mat=0, uv_scale=0.25)
    mb.add_chamfer_box((0.0, 0.025, 0.0), (10.5, 0.05, 34.0), bevel=0.03, mat=1, uv_scale=0.35)
    add_perimeter_fortifications(mb, 20.0, 20.0, 4.8, wall_mat=1, trim_mat=0, rail_mat=4, corner_mat=2, biome="compound")

    # Walkable Covered Killhouse Bunker Platforms at (-11.5, 0.9, -10.5) & (11.5, 0.9, 10.5) (waypoints match!)
    for px, pz, ramp_dir in ((-11.5, -10.5, 1.0), (11.5, 10.5, -1.0)):
        mb.add_chamfer_box((px, 0.45, pz), (5.4, 0.90, 5.4), bevel=0.05, mat=1, uv_scale=0.45)
        mb.add_chamfer_box((px, 1.35, pz + ramp_dir * 2.25), (5.0, 0.88, 0.38), bevel=0.04, mat=4, uv_scale=0.5)
        # Corner steel I-beams + overhead corrugated bunker canopy + front embrasure sill
        for cx in (px - 2.35, px + 2.35):
            for cz in (pz - 2.35, pz + 2.35):
                mb.add_box((cx, 2.25, cz), (0.20, 2.7, 0.20), mat=5, uv_scale=0.5)
        mb.add_chamfer_box((px, 3.65, pz), (5.6, 0.22, 5.6), bevel=0.04, mat=2, uv_scale=0.42)
        mb.add_chamfer_box((px, 3.82, pz), (5.8, 0.14, 5.8), bevel=0.03, mat=4, uv_scale=0.48)
        # Walkable concrete ramp along Z into platform
        for st in range(6):
            sz = pz - ramp_dir * (3.0 + st * 0.42)
            sh = (6 - st) * 0.15
            mb.add_box((px, sh * 0.5, sz), (2.6, sh, 0.46), mat=0, uv_scale=0.5)

    # Real Enclosing Killhouse Breezeway Rooms on East & West flanks (x = +/-11.2, z = +/-4.0)!
    # Keeps x = +/-6.5 (mid waypoints) and x = +/-15.5 (flank waypoints) completely open walk lanes!
    for kx, kz, open_dir in ((-11.2, 4.0, 1.0), (11.2, -4.0, -1.0)):
        # Concrete pad curb (flush floor height 0.04m)
        mb.add_chamfer_box((kx, 0.02, kz), (4.6, 0.04, 4.8), bevel=0.02, mat=1, uv_scale=0.5)
        # East & West shoothouse walls with window slits facing center/flank (sill + lintel)
        for wx_off in (-2.05, 2.05):
            wx = kx + wx_off
            mb.add_chamfer_box((wx, 0.52, kz), (0.30, 1.04, 4.4), bevel=0.03, mat=3, uv_scale=0.55)
            mb.add_chamfer_box((wx, 2.48, kz), (0.32, 0.64, 4.4), bevel=0.03, mat=1, uv_scale=0.5)
            for wz_post in (kz - 2.05, kz + 2.05):
                mb.add_box((wx, 1.4, wz_post), (0.28, 2.8, 0.28), mat=4, uv_scale=0.5)
        # North & South breached doorway frames + lintel headers (wide 2.2m center pass-through!)
        for dz_s in (-1.0, 1.0):
            wz = kz + dz_s * 2.05
            for dx_s in (-1.0, 1.0):
                mb.add_chamfer_box((kx + dx_s * 1.45, 1.38, wz), (1.15, 2.76, 0.28), bevel=0.03, mat=3, uv_scale=0.55)
            mb.add_chamfer_box((kx, 2.48, wz), (2.2, 0.64, 0.30), bevel=0.03, mat=4, uv_scale=0.5)
        # Slanted steel shoothouse roof awning
        mb.add_chamfer_box((kx, 2.90, kz), (4.9, 0.18, 4.9), bevel=0.03, mat=2, uv_scale=0.45, rot_xyz=(0.0, 0.0, 0.05 * open_dir))

    # Central Range Cover & Steel Overpass Gantry Bridge framing Zone B (0,0,0)
    for sx in (-16.0, 16.0):
        mb.add_cylinder((sx, 0.0, -0.5), (sx, 4.4, -0.5), 0.24, segs=12, mat=4)
        mb.add_cylinder((sx, 0.0, 0.5), (sx, 4.4, 0.5), 0.24, segs=12, mat=4)
    mb.add_chamfer_box((0.0, 4.15, 0.0), (33.5, 0.52, 1.9), bevel=0.04, mat=5, uv_scale=0.45)
    # Symmetrical Jersey Concrete Cover Blocks flanking Zone B (clear of +/-6.5m & 0,+/-7.5m)
    for bx, bz in ((-3.8, 3.6), (3.8, -3.6), (-3.8, -3.6), (3.8, 3.6)):
        mb.add_chamfer_box((bx, 0.58, bz), (1.95, 1.16, 0.68), bevel=0.06, mat=1, uv_scale=0.5)
        mb.add_chamfer_box((bx, 1.20, bz), (2.05, 0.12, 0.76), bevel=0.03, mat=4, uv_scale=0.6)

    # Corrugated Range Pavilion Firing Bays at North & South spawns
    for sz in (-16.0, 16.0):
        mb.add_chamfer_box((0.0, 3.55, sz), (15.5, 0.20, 4.0), bevel=0.04, mat=2, uv_scale=0.4, rot_xyz=(0.08 * (1 if sz > 0 else -1), 0.0, 0.0))
        for lx in (-7.0, 0.0, 7.0):
            pz = sz + (1.6 if sz > 0 else -1.6)
            mb.add_cylinder((lx, 0.0, pz), (lx, 3.55, pz), 0.14, segs=10, mat=4)
            mb.add_chamfer_box((lx, 0.25, pz), (0.48, 0.50, 0.48), bevel=0.04, mat=1, uv_scale=0.5)
    add_sandbag_bunker(mb, 0.0, 4.8, yaw=0.0, length=2.8, rows=3, sand_mat=6)
    add_sandbag_bunker(mb, 0.0, -4.8, yaw=0.0, length=2.8, rows=3, sand_mat=6)

    tris = mb.export_glb("assets/models/maps/training_compound.glb", mats, "Training_Compound")
    print(f"[Arena] training_compound.glb -> {tris} tris")


def build_cargo_depot():
    mats = [
        load_ph_mat("asphalt_02", "asphalt_tarmac"),
        load_ph_mat("corrugated_iron", "metal_container_red", (0.76, 0.26, 0.22)),
        load_ph_mat("corrugated_iron", "metal_container_blue", (0.22, 0.42, 0.68)),
        load_ph_mat("corrugated_iron", "metal_container_olive", (0.34, 0.44, 0.30)),
        load_ph_mat("metal_plate", "steel_gantry_deck"),
        load_ph_mat("rust_coarse_01", "rust_crane_yellow", (0.88, 0.66, 0.22)),
        load_ph_mat("plywood", "wood_pallet_stack"),
    ]
    mb = MeshBuilder()
    mb.add_box((0.0, -0.25, 0.0), (50.0, 0.50, 52.0), mat=0, uv_scale=0.22)
    add_perimeter_fortifications(mb, 24.0, 24.0, 5.5, wall_mat=4, trim_mat=5, rail_mat=4, corner_mat=1, biome="port")

    # Ribbed Shipping Containers (carefully placed clear of zones (0,0,+/-9/0) & patrols (+/-11,0) & (+/-16.5,-/+9))
    add_shipping_container(mb, -7.2, 0.0, 5.5, yaw=0.0, mat=1, trim_mat=4, open_ends=True)
    add_shipping_container(mb, -7.2, 2.60, 5.5, yaw=0.0, mat=2, trim_mat=4, open_ends=False)
    add_shipping_container(mb, 7.2, 0.0, -5.5, yaw=0.0, mat=2, trim_mat=4, open_ends=True)
    add_shipping_container(mb, 7.2, 2.60, -5.5, yaw=0.0, mat=3, trim_mat=4, open_ends=False)
    add_shipping_container(mb, -7.2, 0.0, -8.5, yaw=0.18, mat=3, trim_mat=4, open_ends=False)
    add_shipping_container(mb, 7.2, 0.0, 8.5, yaw=-0.18, mat=1, trim_mat=4, open_ends=False)
    # Outer stacked flanking containers
    add_shipping_container(mb, -17.5, 0.0, 3.0, yaw=1.57, mat=2, trim_mat=4, open_ends=False)
    add_shipping_container(mb, 17.5, 0.0, -3.0, yaw=1.57, mat=3, trim_mat=4, open_ends=False)

    # Walkable East & West Steel Loading Catwalk Bridges + Ramps
    add_walkable_catwalk(mb, -14.2, 2.4, -1.5, length=9.0, width=2.4, deck_mat=4, rail_mat=5, along_z=True)
    for st in range(10):
        mb.add_box((-14.2, (st + 1) * 0.12, -6.2 - st * 0.40), (2.2, (st + 1) * 0.24, 0.44), mat=4, uv_scale=0.5)
    add_walkable_catwalk(mb, 14.2, 2.4, 1.5, length=9.0, width=2.4, deck_mat=4, rail_mat=5, along_z=True)
    for st in range(10):
        mb.add_box((14.2, (st + 1) * 0.12, 6.2 + st * 0.40), (2.2, (st + 1) * 0.24, 0.44), mat=4, uv_scale=0.5)

    # Massive Yellow Overhead Port Gantry Crane spanning yard at y = 6.2m!
    for gx in (-19.5, 19.5):
        for gz in (-12.0, -9.0):
            mb.add_chamfer_box((gx, 3.2, gz), (0.65, 6.4, 0.65), bevel=0.05, mat=5, uv_scale=0.4)
    mb.add_chamfer_box((0.0, 6.25, -10.5), (41.0, 0.95, 3.6), bevel=0.06, mat=5, uv_scale=0.3)
    mb.add_chamfer_box((-4.0, 5.4, -10.5), (3.4, 0.85, 2.6), bevel=0.05, mat=4, uv_scale=0.4)  # trolley cab

    # Stacked Timber Pallets around tarmac
    for px, pz in ((-4.2, 13.5), (4.2, -13.5), (12.0, 14.0), (-12.0, -14.0)):
        mb.add_chamfer_box((px, 0.45, pz), (1.6, 0.90, 1.4), bevel=0.04, mat=6, uv_scale=0.7)

    tris = mb.export_glb("assets/models/maps/cargo_depot.glb", mats, "Cargo_Depot")
    print(f"[Arena] cargo_depot.glb -> {tris} tris")


def build_industrial_foundry():
    mats = [
        load_ph_mat("concrete_floor_worn_001", "concrete_foundry_floor"),
        load_ph_mat("metal_plate", "steel_plate_grate"),
        load_ph_mat("rust_coarse_01", "rust_furnace_steel"),
        load_ph_mat("corrugated_iron", "metal_cladding", (0.56, 0.52, 0.48)),
        load_ph_mat("green_metal_rust", "metal_pipes_industrial"),
        load_ph_mat("rust_coarse_01", "molten_slag_emissive", (1.0, 0.45, 0.12), emissive=[2.4, 0.72, 0.14]),
    ]
    mb = MeshBuilder()
    mb.add_box((0.0, -0.25, 0.0), (48.0, 0.50, 50.0), mat=0, uv_scale=0.25)
    add_perimeter_fortifications(mb, 23.0, 23.0, 5.8, wall_mat=3, trim_mat=1, rail_mat=2, corner_mat=5, biome="industrial")

    # Central Blast Furnace Core with ribbed pillars + glowing molten observation slits (at (0,0,0), keeping (-7.5,0,0) clear!)
    mb.add_chamfer_box((0.0, 0.25, 0.0), (5.2, 0.50, 5.2), bevel=0.06, mat=1, uv_scale=0.45)
    mb.add_cylinder((0.0, 0.50, 0.0), (0.0, 5.6, 0.0), 1.85, 1.45, segs=18, mat=2, uv_scale=0.4)
    mb.add_cylinder((0.0, 1.30, 0.0), (0.0, 1.75, 0.0), 1.90, segs=18, mat=5, uv_scale=0.6)  # glowing molten slag core!
    for k in range(6):
        ang = k * math.pi / 3.0
        px, pz = math.cos(ang) * 1.95, math.sin(ang) * 1.95
        mb.add_chamfer_box((px, 2.8, pz), (0.36, 4.8, 0.36), bevel=0.03, mat=1, rot_xyz=(0, ang, 0))

    # Elevated Steel Catwalk Galleries on East & West flanks + Solid Stairways!
    for xsign in (-1.0, 1.0):
        cx = xsign * 13.5
        add_walkable_catwalk(mb, cx, 2.35, 0.0, length=16.0, width=2.8, deck_mat=1, rail_mat=2, along_z=True)
        for end_z, dsign in ((-9.2, -1.0), (9.2, 1.0)):
            for st in range(10):
                sz = end_z + dsign * (st * 0.42)
                sh = (10 - st) * 0.235
                mb.add_box((cx, sh * 0.5, sz), (2.4, sh, 0.45), mat=1, uv_scale=0.5)
        # Overhead cylindrical refinery pipe manifolds running alongside foundry roof!
        mb.add_cylinder((cx, 4.4, -21.0), (cx, 4.4, 21.0), 0.42, segs=14, mat=4)
        mb.add_cylinder((cx - xsign * 1.2, 4.7, -21.0), (cx - xsign * 1.2, 4.7, 21.0), 0.28, segs=12, mat=2)

    # Vaulted Pitched Industrial Roof Trusses + Ribbed Roof Deck Panels overhead!
    for tz in np.linspace(-16.0, 16.0, 5):
        mb.add_chamfer_box((-8.0, 5.8, float(tz)), (18.0, 0.42, 0.48), bevel=0.03, mat=1, rot_xyz=(0.0, 0.0, 0.16))
        mb.add_chamfer_box((8.0, 5.8, float(tz)), (18.0, 0.42, 0.48), bevel=0.03, mat=1, rot_xyz=(0.0, 0.0, -0.16))
    for rx_s, ang in ((-12.0, 0.16), (12.0, -0.16)):
        mb.add_box((rx_s, 5.95, 0.0), (14.5, 0.18, 44.0), mat=3, uv_scale=0.22, rot_xyz=(0.0, 0.0, ang))

    # Molten Floor Grate Channels flanking Zone B & Central aisles (flush walkable grates over glowing trenches!)
    for sx in (-4.4, 4.4):
        mb.add_box((sx, 0.015, 0.0), (1.3, 0.03, 18.0), mat=5, uv_scale=0.8)
        for gz in np.linspace(-8.5, 8.5, 18):
            mb.add_box((sx, 0.04, float(gz)), (1.32, 0.04, 0.14), mat=1, uv_scale=1.0)

    tris = mb.export_glb("assets/models/maps/industrial_foundry.glb", mats, "Industrial_Foundry")
    print(f"[Arena] industrial_foundry.glb -> {tris} tris")


def build_desert_outpost():
    mats = [
        load_ph_mat("coast_sand_rocks_02", "sand_desert_ground"),
        load_ph_mat("sandstone_blocks_05", "concrete_sandstone_bastion"),
        load_ph_mat("dark_wood", "wood_beams_fort"),
        load_ph_mat("corrugated_iron", "metal_desert_canopy", (0.76, 0.68, 0.56)),
        load_ph_mat("rust_coarse_01", "metal_radar_steel"),
    ]
    mb = MeshBuilder()
    mb.add_box((0.0, -0.25, 0.0), (52.0, 0.50, 54.0), mat=0, uv_scale=0.22)
    add_perimeter_fortifications(mb, 25.0, 25.0, 5.0, wall_mat=1, trim_mat=1, rail_mat=3, corner_mat=4, biome="desert")

    # Raised Sandstone Sniper Bastions on East/West corners with accessible stone ramps + timber roof beams!
    for xsign, zsign in ((-1.0, -1.0), (1.0, 1.0)):
        bx, bz = xsign * 15.5, zsign * 13.5
        mb.add_chamfer_box((bx, 1.15, bz), (7.0, 2.30, 6.2), bevel=0.10, mat=1, uv_scale=0.35)
        # Crenellated sandstone battlements along front rim
        for cx_off in np.linspace(-2.6, 2.6, 4):
            mb.add_chamfer_box((bx + float(cx_off), 2.75, bz - zsign * 2.7), (1.05, 0.90, 0.58), bevel=0.06, mat=1, uv_scale=0.45)
        # Corrugated sunshade canopy on wooden posts!
        mb.add_chamfer_box((bx, 4.35, bz), (6.4, 0.14, 5.4), bevel=0.03, mat=3, uv_scale=0.45, rot_xyz=(0.06 * zsign, 0.0, 0.0))
        for px in (bx - 2.6, bx + 2.6):
            for pz in (bz - 2.1, bz + 2.1):
                mb.add_cylinder((px, 2.3, pz), (px, 4.35, pz), 0.11, segs=8, mat=2)
        # Walkable sandstone ramp along X
        for st in range(9):
            rx = bx - xsign * (3.8 + st * 0.48)
            sh = (9 - st) * 0.255
            mb.add_box((rx, sh * 0.5, bz), (0.54, sh, 2.8), mat=1, uv_scale=0.45)

    # Central Arched Sandstone Compound Bunker + Radar Comms Spire!
    mb.add_chamfer_box((0.0, 1.45, 0.0), (4.4, 2.9, 1.4), bevel=0.08, mat=1, uv_scale=0.38)
    for k in range(5):
        mb.add_cylinder((-1.6 + k * 0.8, 2.5, -0.9), (-1.6 + k * 0.8, 2.5, 0.9), 0.085, segs=8, mat=2)  # projecting timber beams!
    # Tactical Sandbag defensive arcs around zones A, B (-14,0,0), C
    add_sandbag_bunker(mb, -5.8, 6.5, yaw=0.42, length=3.4, rows=4, sand_mat=0)
    add_sandbag_bunker(mb, 5.8, -6.5, yaw=0.42, length=3.4, rows=4, sand_mat=0)
    add_sandbag_bunker(mb, -11.0, 0.0, yaw=1.57, length=3.2, rows=3, sand_mat=0)
    add_sandbag_bunker(mb, 11.0, 0.0, yaw=1.57, length=3.2, rows=3, sand_mat=0)

    tris = mb.export_glb("assets/models/maps/desert_outpost.glb", mats, "Desert_Outpost")
    print(f"[Arena] desert_outpost.glb -> {tris} tris")


def build_arctic_outpost():
    mats = [
        load_ph_mat("snow_03", "snow_ground"),                                   # 0 fresh snowfield
        load_ph_mat("asphalt_snow", "asphalt_frosted"),                          # 1 salted station tarmac
        load_ph_mat("anti_slip_concrete", "concrete_bunker", (0.84, 0.89, 0.94)),# 2 insulated concrete bunkers
        load_ph_mat("worn_corrugated_iron", "metal_arctic_panel", (0.62, 0.72, 0.82)), # 3 modular outpost pods
        load_ph_mat("rusty_metal_grid", "metal_catwalk", (0.60, 0.66, 0.74)),   # 4 walkway deck & truss
        load_ph_mat("painted_metal_shutter", "metal_trim_orange", (0.94, 0.52, 0.20)), # 5 high-vis hazard trim
        load_ph_mat("dark_wood", "wood_deck"),                                   # 6 treated timber duckboards
    ]
    mb = MeshBuilder()
    # Ground: deep polar snow basin + anti-slip concrete central tarmac + frosted perimeter lane
    mb.add_box((0.0, -0.25, 0.0), (52.0, 0.50, 52.0), mat=0, uv_scale=0.18)
    mb.add_chamfer_box((0.0, 0.03, 0.0), (32.0, 0.08, 36.0), bevel=0.04, mat=1, uv_scale=0.30)
    mb.add_chamfer_box((0.0, 0.06, 0.0), (14.0, 0.08, 22.0), bevel=0.04, mat=2, uv_scale=0.38)

    add_perimeter_fortifications(mb, 24.0, 24.0, 5.4, wall_mat=2, trim_mat=3, rail_mat=5, corner_mat=4, biome="arctic")

    # Central Raised Comms Research Platform (walkable from North & South ramps!)
    mb.add_chamfer_box((0.0, 1.05, 0.0), (7.6, 2.1, 6.2), bevel=0.08, mat=2, uv_scale=0.42)
    mb.add_chamfer_box((0.0, 2.15, 0.0), (8.0, 0.14, 6.6), bevel=0.03, mat=4, uv_scale=0.5)
    for sx in (-3.9, 3.9):
        mb.add_cylinder((sx, 2.2, -3.0), (sx, 3.15, -3.0), 0.04, segs=8, mat=5)
        mb.add_cylinder((sx, 2.2, 3.0), (sx, 3.15, 3.0), 0.04, segs=8, mat=5)
        mb.add_cylinder((sx, 3.12, -3.0), (sx, 3.12, 3.0), 0.035, segs=8, mat=5)
    for st in range(8):
        sz_n = -6.0 + (st + 0.5) * 0.36
        sz_s = 6.0 - (st + 0.5) * 0.36
        sh = (st + 1) * 0.265
        mb.add_box((0.0, sh * 0.5, sz_n), (3.0, sh, 0.40), mat=6, uv_scale=0.5)
        mb.add_box((0.0, sh * 0.5, sz_s), (3.0, sh, 0.40), mat=6, uv_scale=0.5)

    # Modular Insulated Research Pods flanking West & East lanes (x = +/- 14.5) with glazed windows & satcom dishes
    for xs in (-1.0, 1.0):
        px = xs * 14.5
        mb.add_chamfer_box((px, 1.45, 0.0), (4.4, 2.9, 10.5), bevel=0.10, mat=3, uv_scale=0.38)
        mb.add_chamfer_box((px, 3.05, 0.0), (4.8, 0.32, 10.9), bevel=0.06, mat=5, uv_scale=0.45)
        # Recessed frosted observation windows along inner & outer facades
        for wz in (-3.2, 0.0, 3.2):
            mb.add_box((px - xs * 2.22, 1.75, wz), (0.08, 0.85, 2.1), mat=4, uv_scale=0.6)
        # Rooftop comms dish mast on each pod
        mb.add_cylinder((px, 3.2, 0.0), (px, 4.3, 0.0), 0.14, 0.10, segs=8, mat=4)
        mb.add_cylinder((px, 4.25, 0.0), (px - xs * 0.45, 4.65, 0.0), 0.08, 0.72, segs=14, mat=5)
        # Walkable timber duckboard porch inside flanking lane
        mb.add_chamfer_box((px - xs * 2.9, 0.12, 0.0), (1.4, 0.20, 10.2), bevel=0.03, mat=6, uv_scale=0.5)
        # Elevated catwalk observation bridge facing mid
        add_walkable_catwalk(mb, px - xs * 2.5, 2.2, 0.0, 7.6, 1.9, deck_mat=4, rail_mat=5, along_z=True)

    # Tactical Insulated Concrete Bunkers guarding Hardpoint rotation lanes
    for bx, bz, sx, sz in (
        (-7.2, 7.8, 3.2, 1.1),
        (7.2, -7.8, 3.2, 1.1),
        (-8.8, -6.2, 1.2, 3.0),
        (8.8, 6.2, 1.2, 3.0),
    ):
        mb.add_chamfer_box((bx, 0.68, bz), (sx, 1.36, sz), bevel=0.06, mat=2, uv_scale=0.5)
        mb.add_chamfer_box((bx, 1.40, bz), (sx + 0.16, 0.14, sz + 0.16), bevel=0.03, mat=5, uv_scale=0.6)

    # Shipping Containers near North & South station gates for crisp flanking silhouettes
    add_shipping_container(mb, -11.5, 0.0, 14.5, yaw=0.22, mat=3, trim_mat=5)
    add_shipping_container(mb, 11.5, 0.0, -14.5, yaw=0.22, mat=3, trim_mat=5)

    tris = mb.export_glb("assets/models/maps/arctic_outpost.glb", mats, "Arctic_Outpost")
    print(f"[Arena] arctic_outpost.glb -> {tris} tris")


def build_metro_bunker():
    mats = [
        load_ph_mat("concrete_panels", "concrete_concourse"),
        load_ph_mat("dashed_anti_skid_tiles", "tile_platform_edge", (0.90, 0.90, 0.86)),
        load_ph_mat("damaged_concrete_floor", "concrete_trackbed", (0.64, 0.66, 0.70)),
        load_ph_mat("box_profile_metal_sheet", "metal_tunnel_wall", (0.52, 0.58, 0.65)),
        load_ph_mat("rust_coarse_01", "metal_rails"),
        load_ph_mat("metal_plate", "steel_overpass_deck"),
    ]
    mb = MeshBuilder()
    # Depressed central subway railbed (y = -0.35) + raised East/West concrete concourse platforms (y = 0.0)
    mb.add_box((0.0, -0.55, 0.0), (48.0, 0.40, 52.0), mat=2, uv_scale=0.22)
    for px in (-12.5, 12.5):
        mb.add_chamfer_box((px, -0.05, 0.0), (19.0, 0.62, 46.0), bevel=0.04, mat=0, uv_scale=0.28)
        # Anti-skid boarding tactile strip along platform edge
        mb.add_chamfer_box((px + (-8.8 if px > 0 else 8.8), 0.28, 0.0), (1.3, 0.06, 44.0), bevel=0.02, mat=1, uv_scale=0.55)
    # Ramps linking trackbed to platforms at N/S ends + center crossing slab
    mb.add_chamfer_box((0.0, -0.08, 0.0), (8.0, 0.54, 7.0), bevel=0.05, mat=1, uv_scale=0.35)
    for tz in (-15.0, 15.0):
        mb.add_chamfer_box((0.0, -0.08, tz), (7.5, 0.54, 6.2), bevel=0.05, mat=0, uv_scale=0.35)
    # Subway steel rails down X = -1.4 and +1.4
    for rx in (-1.4, 1.4):
        mb.add_box((rx, -0.30, 0.0), (0.14, 0.14, 46.0), mat=4, uv_scale=0.5)

    add_perimeter_fortifications(mb, 22.0, 23.0, 5.6, wall_mat=3, trim_mat=0, rail_mat=5, corner_mat=3, biome="metro")

    # Vaulted subterranean concrete columns along platform colonnades + full coffered ceiling girders!
    for px in (-9.5, 9.5):
        for pz in (-14.0, -6.0, 6.0, 14.0):
            mb.add_chamfer_box((px, 2.55, pz), (0.90, 5.1, 0.90), bevel=0.06, mat=0, uv_scale=0.4)
            mb.add_chamfer_box((px, 5.15, pz), (1.25, 0.35, 1.25), bevel=0.04, mat=5, uv_scale=0.45)
    # Transverse structural ceiling ribs supporting station roof & overhead ducts/lights!
    for gz in (-18.0, -10.0, 0.0, 10.0, 18.0):
        mb.add_chamfer_box((0.0, 5.38, gz), (44.0, 0.45, 0.85), bevel=0.04, mat=0, uv_scale=0.35)
    for lx in (-15.5, 15.5):
        mb.add_box((lx, 5.45, 0.0), (12.0, 0.32, 46.0), mat=0, uv_scale=0.22)
    # North & South Tunnel Bore Portals framing the railbed
    for tz in (-21.8, 21.8):
        mb.add_chamfer_box((-4.4, 2.5, tz), (1.6, 5.0, 2.4), bevel=0.06, mat=0, uv_scale=0.35)
        mb.add_chamfer_box((4.4, 2.5, tz), (1.6, 5.0, 2.4), bevel=0.06, mat=0, uv_scale=0.35)
        mb.add_chamfer_box((0.0, 4.75, tz), (10.4, 1.2, 2.5), bevel=0.06, mat=5, uv_scale=0.4)

    # Central elevated concourse mezzanine bridge at y = 2.4m with N/S staircases
    add_walkable_catwalk(mb, 0.0, 2.40, 0.0, length=6.0, width=14.0, deck_mat=5, rail_mat=4, along_z=False)
    for xs in (-1.0, 1.0):
        for st in range(10):
            sx = xs * (7.2 + st * 0.42)
            sh = (10 - st) * 0.24
            mb.add_box((sx, sh * 0.5, 0.0), (0.45, sh, 2.4), mat=5, uv_scale=0.5)

    # Ticket kiosks & blast cover walls on boarding concourses
    for bx, bz in ((-13.5, 8.5), (13.5, -8.5), (-14.0, -9.5), (14.0, 9.5)):
        mb.add_chamfer_box((bx, 0.85, bz), (3.6, 1.2, 0.65), bevel=0.04, mat=3, uv_scale=0.5)

    tris = mb.export_glb("assets/models/maps/metro_bunker.glb", mats, "Metro_Bunker")
    print(f"[Arena] metro_bunker.glb -> {tris} tris")


def build_skyline_helipad():
    mats = [
        load_ph_mat("concrete_panels", "concrete_roof_deck"),
        load_ph_mat("dashed_anti_skid_tiles", "helipad_surface", (0.88, 0.92, 0.98)),
        load_ph_mat("box_profile_metal_sheet", "penthouse_cladding", (0.58, 0.66, 0.74)),
        load_ph_mat("metal_plate", "steel_helipad_trim"),
        load_ph_mat("corrugated_iron", "skyline_accent", (0.86, 0.52, 0.18)),
    ]
    mb = MeshBuilder()
    mb.add_box((0.0, -0.25, 0.0), (50.0, 0.50, 50.0), mat=0, uv_scale=0.20)
    add_perimeter_fortifications(mb, 23.0, 23.0, 2.2, wall_mat=0, trim_mat=3, rail_mat=3, corner_mat=2, biome="skyline")

    # Raised Central Circular Helipad Platform (y = 0.45m) with painted 'H' circle accent + 4 approach ramps
    mb.add_cylinder((0.0, 0.0, 0.0), (0.0, 0.44, 0.0), 6.2, 5.8, segs=24, mat=1, uv_scale=0.35)
    mb.add_box((-1.1, 0.455, 0.0), (0.42, 0.03, 3.2), mat=4, uv_scale=0.6)
    mb.add_box((1.1, 0.455, 0.0), (0.42, 0.03, 3.2), mat=4, uv_scale=0.6)
    mb.add_box((0.0, 0.455, 0.0), (2.2, 0.03, 0.42), mat=4, uv_scale=0.6)
    for ang_deg in (0, 90, 180, 270):
        rad = math.radians(ang_deg)
        for st in range(4):
            d = 6.0 + st * 0.42
            sh = (4 - st) * 0.11
            mb.add_box((math.cos(rad) * d, sh * 0.5, math.sin(rad) * d), (0.48, sh, 2.6), mat=3, uv_scale=0.5, rot_xyz=(0.0, -rad, 0.0))

    # Flanking Corporate Penthouse Core Structures + Walkable Upper Roofs at x = +/- 14.5
    for xs in (-1.0, 1.0):
        px = xs * 14.5
        mb.add_chamfer_box((px, 1.35, 0.0), (4.6, 2.7, 11.5), bevel=0.08, mat=2, uv_scale=0.35)
        mb.add_chamfer_box((px, 2.75, 0.0), (5.0, 0.18, 12.0), bevel=0.04, mat=3, uv_scale=0.45)
        add_walkable_catwalk(mb, px - xs * 3.0, 2.25, 0.0, length=8.5, width=2.0, deck_mat=3, rail_mat=4, along_z=True)
        for zs in (-1.0, 1.0):
            for st in range(9):
                sz = zs * (6.2 + st * 0.42)
                sh = (9 - st) * 0.30
                mb.add_box((px, sh * 0.5, sz), (2.4, sh, 0.45), mat=3, uv_scale=0.5)

    # Skybridge Trusses & Perimeter Cover Parapets
    for bx, bz, sx, sz in (
        (-7.5, 11.0, 3.4, 0.9), (7.5, -11.0, 3.4, 0.9),
        (-9.0, -9.0, 1.1, 3.4), (9.0, 9.0, 1.1, 3.4),
    ):
        mb.add_chamfer_box((bx, 0.62, bz), (sx, 1.24, sz), bevel=0.05, mat=0, uv_scale=0.45)
        mb.add_chamfer_box((bx, 1.28, bz), (sx + 0.14, 0.12, sz + 0.14), bevel=0.02, mat=4, uv_scale=0.6)

    tris = mb.export_glb("assets/models/maps/skyline_helipad.glb", mats, "Skyline_Helipad")
    print(f"[Arena] skyline_helipad.glb -> {tris} tris")


def build_bio_greenhouse():
    mats = [
        load_ph_mat("damaged_concrete_floor", "conservatory_floor"),
        load_ph_mat("concrete_moss", "moss_retaining_wall"),
        load_ph_mat("dark_wood", "timber_walkways"),
        load_ph_mat("metal_plate", "greenhouse_steel_ribs", (0.58, 0.72, 0.66)),
        load_ph_mat("coast_sand_rocks_02", "garden_soil_bed", (0.48, 0.40, 0.32)),
    ]
    mb = MeshBuilder()
    mb.add_box((0.0, -0.25, 0.0), (48.0, 0.50, 48.0), mat=0, uv_scale=0.22)
    add_perimeter_fortifications(mb, 23.0, 23.0, 5.4, wall_mat=1, trim_mat=3, rail_mat=3, corner_mat=1, biome="greenhouse")

    # Conservatory Steel Rib Arches overhead spanning the dome + skylight purlins
    for az in (-14.0, -7.0, 0.0, 7.0, 14.0):
        mb.add_cylinder((-20.0, 0.0, az), (-16.0, 6.25, az), 0.22, segs=10, mat=3)
        mb.add_cylinder((20.0, 0.0, az), (16.0, 6.25, az), 0.22, segs=10, mat=3)
        mb.add_chamfer_box((0.0, 6.20, az), (33.0, 0.36, 0.42), bevel=0.03, mat=3, uv_scale=0.4)
    for px in (-13.8, -6.5, 0.0, 6.5, 13.8):
        mb.add_box((px, 6.22, 0.0), (0.28, 0.24, 34.0), mat=3, uv_scale=0.4)

    # Central Terraced Bio-Dome Soil & Moss Planter Core (walkable central terrace y = 0.85m!)
    mb.add_chamfer_box((0.0, 0.42, 0.0), (7.2, 0.84, 7.2), bevel=0.06, mat=1, uv_scale=0.35)
    mb.add_chamfer_box((0.0, 0.90, 0.0), (5.2, 0.16, 5.2), bevel=0.04, mat=4, uv_scale=0.5)
    for st in range(4):
        sh = (st + 1) * 0.21
        mb.add_box((0.0, sh * 0.5, -5.0 + st * 0.42), (3.0, sh, 0.46), mat=2, uv_scale=0.5)
        mb.add_box((0.0, sh * 0.5, 5.0 - st * 0.42), (3.0, sh, 0.46), mat=2, uv_scale=0.5)

    # Elevated Botanical Canopy Galleries at East & West wings
    for xs in (-1.0, 1.0):
        wx = xs * 13.8
        add_walkable_catwalk(mb, wx, 2.20, 0.0, length=12.5, width=2.8, deck_mat=2, rail_mat=3, along_z=True)
        for zs in (-1.0, 1.0):
            for st in range(9):
                sz = zs * (6.6 + st * 0.44)
                sh = (9 - st) * 0.24
                mb.add_box((wx, sh * 0.5, sz), (2.4, sh, 0.46), mat=2, uv_scale=0.5)

    # Mossy Concrete Planter Dividers framing flank lanes
    for px, pz in ((-6.8, -8.5), (6.8, 8.5), (-9.5, 6.2), (9.5, -6.2)):
        mb.add_chamfer_box((px, 0.52, pz), (3.2, 1.04, 1.2), bevel=0.05, mat=1, uv_scale=0.45)
        mb.add_box((px, 1.06, pz), (2.8, 0.10, 0.9), mat=4, uv_scale=0.6)

    tris = mb.export_glb("assets/models/maps/bio_greenhouse.glb", mats, "Bio_Greenhouse")
    print(f"[Arena] bio_greenhouse.glb -> {tris} tris")


if __name__ == "__main__":
    import sys
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    if only == "--only" and len(sys.argv) > 2:
        target = sys.argv[2]
        globals()[f"build_{target}"]()
    else:
        build_urban_courtyard()
        build_training_compound()
        build_cargo_depot()
        build_industrial_foundry()
        build_desert_outpost()
        build_arctic_outpost()
        build_metro_bunker()
        build_skyline_helipad()
        build_bio_greenhouse()
