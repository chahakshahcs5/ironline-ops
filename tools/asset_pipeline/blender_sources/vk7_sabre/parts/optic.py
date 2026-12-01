"""VK-7 Part 07: Armored holographic sight and flip-to-side 3x magnifier."""

import math
import os
import sys

import bmesh
from mathutils import Vector

_ASSET_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _ASSET_DIR not in sys.path:
    sys.path.insert(0, _ASSET_DIR)
from parts import vk7_kit as K


def _radial_uv_disc(bm, uv, center, radius, depth, mat, segments=40):
    """Thin cylinder with its caps UV-mapped radially so a reticle texture fits."""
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
    # Holographic sight
    # =====================================================================
    mats_o, mo = K.materials_for("optic", "steel", "accent", "polymer", "rubber",
                                 "glass", "reticle", "aluminum")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    # Rail clamp / mount
    K.box(bm, uv, (0.068, 0.0, 0.2855), (0.090, 0.038, 0.0100),
          mat=mo["accent"], bevel=0.0022, seg=2)
    for sy in (-0.0210, 0.0210):
        K.box(bm, uv, (0.068, sy, 0.2825), (0.064, 0.0060, 0.0100),
              mat=mo["steel"], bevel=0.0012, seg=1)
    for x in (0.040, 0.096):
        K.cyl(bm, uv, (x, 0.0, 0.2825), 0.0032, 0.049,
              mat=mo["steel"], axis="Y", segments=16)
        K.cyl(bm, uv, (x, -0.0250, 0.2825), 0.0042, 0.0020,
              mat=mo["steel"], axis="Y", segments=6)
    # Throw lever (right side)
    K.box(bm, uv, (0.040, 0.0295, 0.2835), (0.026, 0.0080, 0.0060),
          mat=mo["accent"], bevel=0.0015, seg=1)
    K.cyl(bm, uv, (0.040, 0.0275, 0.2835), 0.0038, 0.0070,
          mat=mo["steel"], axis="Y", segments=14)

    # Armoured hood frame
    K.box(bm, uv, (0.068, 0.0, 0.2995), (0.094, 0.049, 0.0130),
          mat=mo["optic"], bevel=0.0030, seg=2)
    K.box(bm, uv, (0.068, 0.0, 0.3415), (0.094, 0.049, 0.0110),
          mat=mo["optic"], bevel=0.0030, seg=2)
    for sy in (-0.0225, 0.0225):
        K.box(bm, uv, (0.068, sy, 0.3205), (0.094, 0.0070, 0.0330),
              mat=mo["optic"], bevel=0.0024, seg=2)
    # Front and rear bezel lips
    for x in (0.0195, 0.1145):
        K.box(bm, uv, (x, 0.0, 0.3060), (0.0060, 0.049, 0.0070),
              mat=mo["steel"], bevel=0.0012, seg=1)
        K.box(bm, uv, (x, 0.0, 0.3355), (0.0060, 0.049, 0.0070),
              mat=mo["steel"], bevel=0.0012, seg=1)
        for sy in (-0.0225, 0.0225):
            K.box(bm, uv, (x, sy, 0.3205), (0.0060, 0.0070, 0.0340),
                  mat=mo["steel"], bevel=0.0012, seg=1)
    # Sunshade / brow
    K.box(bm, uv, (0.010, 0.0, 0.3470), (0.018, 0.052, 0.0060),
          mat=mo["optic"], bevel=0.0015, seg=1)
    for x in (0.036, 0.068, 0.100):
        K.box(bm, uv, (x, 0.0, 0.3480), (0.011, 0.036, 0.0022),
              mat=mo["polymer"], bevel=0.0004, seg=1)

    # Glass and illuminated reticle disc
    K.box(bm, uv, (0.0280, 0.0, 0.3205), (0.0016, 0.040, 0.0310),
          mat=mo["glass"], bevel=0.0004, seg=1)
    K.box(bm, uv, (0.1080, 0.0, 0.3205), (0.0016, 0.040, 0.0310),
          mat=mo["glass"], bevel=0.0004, seg=1)
    _radial_uv_disc(bm, uv, (0.0235, 0.0, 0.3205), 0.0148, 0.0012,
                    mat=mo["reticle"], segments=40)

    # Side buttons / battery cap / hardware
    for x in (0.044, 0.060):
        K.cyl(bm, uv, (x, -0.0260, 0.3135), 0.0038, 0.0032,
              mat=mo["rubber"], axis="Y", segments=16)
        K.cyl(bm, uv, (x, -0.0245, 0.3135), 0.0050, 0.0015,
              mat=mo["steel"], axis="Y", segments=16)
    K.cyl(bm, uv, (0.074, 0.0, 0.3475), 0.0100, 0.0040,
          mat=mo["steel"], axis="Z", segments=20)
    K.cyl(bm, uv, (0.074, 0.0, 0.3500), 0.0090, 0.0030,
          mat=mo["accent"], axis="Z", segments=20)
    for i in range(10):
        a = 2.0 * math.pi * i / 10.0
        K.box(bm, uv, (0.074 + 0.0095 * math.cos(a), 0.0095 * math.sin(a), 0.3490),
              (0.0014, 0.0014, 0.0030), mat=mo["polymer"], bevel=0.0002, seg=1)
    K.screw(bm, uv, (0.091, 0.0230, 0.3060), mat=mo["steel"], axis="Y",
            radius=0.0018, depth=0.0012)
    K.screw(bm, uv, (0.091, -0.0230, 0.3060), mat=mo["steel"], axis="Y",
            radius=0.0018, depth=0.0012)

    objects.append(K.finalize("VK7_Optic", bm, collection, mats_o, sharp_deg=34.0))

    # =====================================================================
    # 3x magnifier on flip mount
    # =====================================================================
    # The rail clamp is a separate, static object so the flip animation only
    # swings the arm and optic body instead of tearing the mount off the rail.
    mats_f, mf = K.materials_for("accent", "steel", "polymer", "rubber")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    K.box(bm, uv, (0.172, 0.0, 0.2850), (0.066, 0.038, 0.0100),
          mat=mf["accent"], bevel=0.0022, seg=2)
    for sy in (-0.0210, 0.0210):
        K.box(bm, uv, (0.172, sy, 0.2818), (0.050, 0.0060, 0.0100),
              mat=mf["steel"], bevel=0.0012, seg=1)
    K.cyl(bm, uv, (0.172, 0.0, 0.2818), 0.0030, 0.048,
          mat=mf["steel"], axis="Y", segments=16)
    K.box(bm, uv, (0.172, 0.0310, 0.2990), (0.020, 0.014, 0.030),
          mat=mf["accent"], bevel=0.0020, seg=2)
    K.cyl(bm, uv, (0.172, 0.0310, 0.3020), 0.0058, 0.044,
          mat=mf["steel"], axis="Z", segments=20)
    K.screw(bm, uv, (0.152, 0.0, 0.2788), mat=mf["steel"], axis="Z",
            radius=0.0018, depth=0.0012)
    K.screw(bm, uv, (0.192, 0.0, 0.2788), mat=mf["steel"], axis="Z",
            radius=0.0018, depth=0.0012)
    objects.append(K.finalize("VK7_MagnifierMount", bm, collection, mats_f, sharp_deg=34.0))

    mats_m, mm = K.materials_for("optic", "steel", "accent", "polymer", "rubber",
                                 "glass", "aluminum")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    # Swing arm and pivot hub (rotates around the fixed vertical pivot above).
    K.box(bm, uv, (0.172, 0.0145, 0.3130), (0.024, 0.040, 0.0085),
          mat=mm["aluminum"], bevel=0.0018, seg=2)
    K.cyl(bm, uv, (0.172, 0.0310, 0.3130), 0.0065, 0.012,
          mat=mm["steel"], axis="Z", segments=20)
    # Flip lever
    K.box(bm, uv, (0.164, 0.0310, 0.2870), (0.012, 0.010, 0.016),
          mat=mm["polymer"], bevel=0.0015, seg=1)
    K.box(bm, uv, (0.164, 0.0360, 0.2840), (0.010, 0.006, 0.004),
          mat=mm["rubber"], bevel=0.0005, seg=1)

    # Magnifier body, rings, lenses
    K.cyl(bm, uv, (0.178, 0.0, 0.3160), 0.0235, 0.070,
          mat=mm["optic"], axis="X", segments=32)
    K.cyl(bm, uv, (0.1425, 0.0, 0.3160), 0.0262, 0.011,
          mat=mm["optic"], axis="X", segments=32)
    K.cyl(bm, uv, (0.2145, 0.0, 0.3160), 0.0262, 0.013,
          mat=mm["rubber"], axis="X", segments=32)
    K.cyl(bm, uv, (0.1378, 0.0, 0.3160), 0.0190, 0.0016,
          mat=mm["glass"], axis="X", segments=32)
    K.cyl(bm, uv, (0.2212, 0.0, 0.3160), 0.0190, 0.0016,
          mat=mm["glass"], axis="X", segments=32)
    # Objective and eyepiece bevel rings
    K.cyl(bm, uv, (0.1480, 0.0, 0.3160), 0.0250, 0.0050,
          mat=mm["steel"], axis="X", segments=32)
    K.cyl(bm, uv, (0.2085, 0.0, 0.3160), 0.0250, 0.0050,
          mat=mm["steel"], axis="X", segments=32)

    # Adjustment turrets with caps
    K.cyl(bm, uv, (0.178, 0.0, 0.3430), 0.0082, 0.010,
          mat=mm["steel"], axis="Z", segments=20)
    K.cyl(bm, uv, (0.178, 0.0, 0.3490), 0.0090, 0.0035,
          mat=mm["accent"], axis="Z", segments=20)
    for i in range(8):
        a = 2.0 * math.pi * i / 8.0
        K.box(bm, uv, (0.178 + 0.0095 * math.cos(a), 0.0095 * math.sin(a), 0.3485),
              (0.0014, 0.0014, 0.0030), mat=mm["polymer"], bevel=0.0002, seg=1)
    K.cyl(bm, uv, (0.178, 0.0280, 0.3160), 0.0082, 0.010,
          mat=mm["steel"], axis="Y", segments=20)
    K.cyl(bm, uv, (0.178, 0.0340, 0.3160), 0.0090, 0.0035,
          mat=mm["accent"], axis="Y", segments=20)
    for i in range(8):
        a = 2.0 * math.pi * i / 8.0
        K.box(bm, uv, (0.178 + 0.0095 * math.cos(a), 0.0335, 0.3160 + 0.0095 * math.sin(a)),
              (0.0014, 0.0030, 0.0014), mat=mm["polymer"], bevel=0.0002, seg=1)

    objects.append(K.finalize("VK7_Magnifier", bm, collection, mats_m, sharp_deg=34.0))
    return objects
