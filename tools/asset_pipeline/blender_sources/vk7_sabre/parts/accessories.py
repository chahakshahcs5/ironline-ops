"""VK-7 Part 10: M-LOK weapon light and stubby vertical foregrip."""

import math
import os
import sys

import bmesh

_ASSET_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _ASSET_DIR not in sys.path:
    sys.path.insert(0, _ASSET_DIR)
from parts import vk7_kit as K


def _radial_uv_disc(bm, uv, center, radius, depth, mat, segments=32):
    verts = K.cyl(bm, uv, center, radius, depth, mat=mat, axis="X", segments=segments)
    vset = set(verts)
    cx, cy, cz = center
    for f in bm.faces:
        if abs(f.normal.x) > 0.9 and all(v in vset for v in f.verts):
            for loop in f.loops:
                loop[uv].uv = (
                    (loop.vert.co.y - cy) / (2.0 * radius) + 0.5,
                    (loop.vert.co.z - cz) / (2.0 * radius) + 0.5,
                )


def build(collection, params: dict, ctx):
    objects = []

    # =====================================================================
    # Weapon light
    # =====================================================================
    mats_l, ml = K.materials_for("optic", "steel", "accent", "polymer", "rubber", "light")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    light_y = -0.0455
    light_z = 0.2480
    K.cyl(bm, uv, (-0.300, light_y, light_z), 0.0115, 0.078,
          mat=ml["optic"], axis="X", segments=28)
    for x in (-0.323, -0.300, -0.277):
        K.cyl(bm, uv, (x, light_y, light_z), 0.0122, 0.0030,
              mat=ml["steel"], axis="X", segments=28)
    K.cyl(bm, uv, (-0.259, light_y, light_z), 0.0120, 0.014,
          mat=ml["steel"], axis="X", segments=28)
    K.cyl(bm, uv, (-0.251, light_y, light_z), 0.0065, 0.004,
          mat=ml["rubber"], axis="X", segments=20)
    K.cyl(bm, uv, (-0.343, light_y, light_z), 0.0140, 0.014,
          mat=ml["steel"], axis="X", segments=28)
    for i in range(6):
        a = 2.0 * math.pi * i / 6.0
        K.box(bm, uv, (-0.348, light_y + 0.0122 * math.cos(a), light_z + 0.0122 * math.sin(a)),
              (0.014, 0.0042, 0.0042), mat=ml["steel"], bevel=0.0004, seg=1,
              rot=(a, 0.0, 0.0))
    _radial_uv_disc(bm, uv, (-0.3495, light_y, light_z), 0.0118, 0.0018,
                    mat=ml["light"], segments=32)

    # M-LOK clamp mount
    K.box(bm, uv, (-0.300, -0.0345, light_z), (0.032, 0.014, 0.014),
          mat=ml["steel"], bevel=0.0020, seg=2)
    for x in (-0.312, -0.288):
        K.screw(bm, uv, (x, -0.0345, light_z + 0.0060), mat=ml["steel"], axis="Z",
                radius=0.0022, depth=0.0014)
    K.box(bm, uv, (-0.300, -0.0360, light_z - 0.0070), (0.026, 0.010, 0.006),
          mat=ml["accent"], bevel=0.0010, seg=1)

    # Remote pressure pad on the left flat and a short coiled cable.
    K.box(bm, uv, (-0.160, -0.0318, 0.2670), (0.052, 0.0080, 0.0140),
          mat=ml["polymer"], bevel=0.0022, seg=2)
    for x in (-0.174, -0.146):
        K.box(bm, uv, (x, -0.0360, 0.2670), (0.014, 0.0012, 0.0080),
              mat=ml["rubber"], bevel=0.0008, seg=1)
    for p0, p1 in (((-0.190, -0.036, 0.2660), (-0.238, -0.041, 0.2590)),
                   ((-0.238, -0.041, 0.2590), (-0.255, -0.0455, 0.2510))):
        K.rod(bm, uv, p0, p1, 0.0020, mat=ml["rubber"], segments=8)

    objects.append(K.finalize("VK7_Light", bm, collection, mats_l, sharp_deg=34.0))

    # =====================================================================
    # Compact IR laser / illuminator box on the forward top rail
    # =====================================================================
    mats_p, mp = K.materials_for("optic", "steel", "accent", "polymer", "rubber", "light")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    # Clamp base and body.
    K.box(bm, uv, (-0.300, 0.0, 0.2900), (0.080, 0.042, 0.0070),
          mat=mp["accent"], bevel=0.0018, seg=2)
    K.box(bm, uv, (-0.300, 0.0, 0.3020), (0.075, 0.040, 0.0220),
          mat=mp["optic"], bevel=0.0030, seg=2)
    K.box(bm, uv, (-0.300, 0.0, 0.3130), (0.062, 0.034, 0.0050),
          mat=mp["optic"], bevel=0.0016, seg=2)
    # Angled front bezel and emitters.
    K.box(bm, uv, (-0.339, 0.0, 0.3020), (0.006, 0.042, 0.024),
          mat=mp["steel"], bevel=0.0012, seg=1,
          rot=(0.0, math.radians(-8.0), 0.0))
    K.cyl(bm, uv, (-0.3430, -0.0100, 0.3030), 0.0085, 0.0040,
          mat=mp["steel"], axis="X", segments=24)
    K.cyl(bm, uv, (-0.3450, -0.0100, 0.3030), 0.0070, 0.0012,
          mat=mp["light"], axis="X", segments=24)
    K.cyl(bm, uv, (-0.3430, 0.0105, 0.3030), 0.0062, 0.0040,
          mat=mp["steel"], axis="X", segments=20)
    K.cyl(bm, uv, (-0.3450, 0.0105, 0.3030), 0.0048, 0.0012,
          mat=mp["light"], axis="X", segments=20)
    # Mode selector, rubber buttons and data port.
    K.cyl(bm, uv, (-0.268, 0.0, 0.3130), 0.0075, 0.0050,
          mat=mp["steel"], axis="Z", segments=16)
    K.box(bm, uv, (-0.268, 0.0, 0.3160), (0.0080, 0.0040, 0.0020),
          mat=mp["accent"], bevel=0.0004, seg=1,
          rot=(0.0, math.radians(35.0), 0.0))
    for x in (-0.276, -0.260):
        K.cyl(bm, uv, (x, -0.0215, 0.3030), 0.0030, 0.0032,
              mat=mp["rubber"], axis="Y", segments=12)
    K.box(bm, uv, (-0.292, 0.0215, 0.3030), (0.0120, 0.0012, 0.0050),
          mat=mp["steel"], bevel=0.0004, seg=1)
    # Mount screws.
    for x in (-0.328, -0.272):
        K.screw(bm, uv, (x, 0.0, 0.2880), mat=mp["steel"], axis="Z",
                radius=0.0020, depth=0.0014)

    objects.append(K.finalize("VK7_Laser", bm, collection, mats_p, sharp_deg=34.0))

    # =====================================================================
    # Stubby vertical foregrip
    # =====================================================================
    mats_g, mg = K.materials_for("polymer", "rubber", "steel", "accent")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    gx = -0.235
    K.loft_z(bm, uv, [
        {"z": 0.2140, "cx": gx, "cy": 0.0, "hx": 0.0160, "hy": 0.0140, "r": 0.0045},
        {"z": 0.1950, "cx": gx, "cy": 0.0, "hx": 0.0165, "hy": 0.0145, "r": 0.0045},
        {"z": 0.1650, "cx": gx - 0.0020, "cy": 0.0, "hx": 0.0155, "hy": 0.0140, "r": 0.0045},
        {"z": 0.1450, "cx": gx - 0.0040, "cy": 0.0, "hx": 0.0150, "hy": 0.0145, "r": 0.0045},
        {"z": 0.1330, "cx": gx - 0.0060, "cy": 0.0, "hx": 0.0160, "hy": 0.0155, "r": 0.0045},
        {"z": 0.1270, "cx": gx - 0.0060, "cy": 0.0, "hx": 0.0160, "hy": 0.0155, "r": 0.0045},
    ], mat=mg["polymer"], corner_seg=3)

    # Clamp
    K.box(bm, uv, (gx, 0.0, 0.2130), (0.044, 0.038, 0.0120),
          mat=mg["steel"], bevel=0.0022, seg=2)
    for x in (-0.220, -0.190):
        K.screw(bm, uv, (x, 0.0, 0.2200), mat=mg["steel"], axis="Z",
                radius=0.0022, depth=0.0018)
    # Rubber side panels and horizontal grooves
    for sy in (-0.0152, 0.0152):
        K.box(bm, uv, (gx - 0.0020, sy, 0.1710), (0.0230, 0.0020, 0.0560),
              mat=mg["rubber"], bevel=0.0020, seg=2)
        for i in range(4):
            K.box(bm, uv, (gx - 0.0020, sy + (0.0014 if sy > 0 else -0.0014), 0.1520 + i * 0.0130),
                  (0.0210, 0.0008, 0.0022), mat=mg["polymer"], bevel=0.0002, seg=1)
    # Base cap
    K.box(bm, uv, (gx - 0.0060, 0.0, 0.1235), (0.0370, 0.0340, 0.0100),
          mat=mg["accent"], bevel=0.0030, seg=2)
    K.box(bm, uv, (gx - 0.0060, 0.0, 0.1175), (0.0300, 0.0270, 0.0030),
          mat=mg["rubber"], bevel=0.0012, seg=1)
    K.screw(bm, uv, (gx - 0.0060, 0.0, 0.1170), mat=mg["steel"], axis="Z",
            radius=0.0024, depth=0.0014)

    objects.append(K.finalize("VK7_Foregrip", bm, collection, mats_g, sharp_deg=36.0))
    return objects
