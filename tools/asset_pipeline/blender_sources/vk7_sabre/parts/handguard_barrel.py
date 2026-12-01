"""VK-7 Part 03: Free-float M-LOK handguard, profiled barrel, gas block and suppressor."""

import math
import os
import sys

import bmesh

_ASSET_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _ASSET_DIR not in sys.path:
    sys.path.insert(0, _ASSET_DIR)
from parts import vk7_kit as K


def build(collection, params: dict, ctx):
    objects = []

    # =====================================================================
    # Handguard
    # =====================================================================
    mats_h, mh = K.materials_for("accent", "steel", "polymer", "rubber")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    # Slim, tapered 8-sided free-float handguard.
    K.loft_x_chamfer(bm, uv, [
        {"x": -0.018, "cy": 0.0, "cz": 0.245, "hy": 0.0350, "hz": 0.0330, "chamfer": 0.0105},
        {"x": -0.042, "cy": 0.0, "cz": 0.245, "hy": 0.0332, "hz": 0.0316, "chamfer": 0.0100},
        {"x": -0.130, "cy": 0.0, "cz": 0.245, "hy": 0.0314, "hz": 0.0302, "chamfer": 0.0095},
        {"x": -0.270, "cy": 0.0, "cz": 0.245, "hy": 0.0300, "hz": 0.0290, "chamfer": 0.0090},
        {"x": -0.386, "cy": 0.0, "cz": 0.245, "hy": 0.0294, "hz": 0.0285, "chamfer": 0.0090},
        {"x": -0.424, "cy": 0.0, "cz": 0.245, "hy": 0.0304, "hz": 0.0295, "chamfer": 0.0095},
        {"x": -0.432, "cy": 0.0, "cz": 0.245, "hy": 0.0288, "hz": 0.0280, "chamfer": 0.0085},
    ], mat=mh["accent"], cap_start=True, cap_end=True)

    # Rear mounting flange and front cap collar.
    K.loft_x_chamfer(bm, uv, [
        {"x": -0.022, "cy": 0.0, "cz": 0.245, "hy": 0.0366, "hz": 0.0346, "chamfer": 0.0110},
        {"x": -0.004, "cy": 0.0, "cz": 0.245, "hy": 0.0366, "hz": 0.0346, "chamfer": 0.0110},
    ], mat=mh["accent"], cap_start=True, cap_end=True)
    K.loft_x_chamfer(bm, uv, [
        {"x": -0.438, "cy": 0.0, "cz": 0.245, "hy": 0.0310, "hz": 0.0300, "chamfer": 0.0092},
        {"x": -0.428, "cy": 0.0, "cz": 0.245, "hy": 0.0310, "hz": 0.0300, "chamfer": 0.0092},
    ], mat=mh["steel"], cap_start=True, cap_end=False)
    K.box(bm, uv, (-0.014, 0.0, 0.245), (0.020, 0.0625, 0.0595),
          mat=mh["steel"], bevel=0.0022, seg=2)
    # Anti-rotation tabs at the receiver junction.
    for sy in (-0.021, 0.021):
        K.box(bm, uv, (-0.028, sy, 0.2715), (0.022, 0.008, 0.005),
              mat=mh["steel"], bevel=0.0008, seg=1)

    # Top rail (aligned with the receiver rail, with a small machining step).
    K.picatinny(bm, uv, -0.436, -0.026, base_z=0.2726,
                mat_base=mh["steel"], mat_tooth=mh["steel"],
                width=0.030, base_h=0.0055, tooth_h=0.0068,
                pitch=0.0125, tooth_fraction=0.58)

    # M-LOK slots, both sides.  The (x, y) pairs follow the taper so the slots
    # sit flush instead of floating off the chamfered flats.
    side_slots = [
        (-0.390, 0.0295), (-0.338, 0.0296), (-0.286, 0.0298), (-0.234, 0.0301),
        (-0.182, 0.0305), (-0.130, 0.0309), (-0.078, 0.0313),
    ]
    for side, sign in (("Y+", 1.0), ("Y-", -1.0)):
        for x, sy in side_slots:
            K.mlok_slot(bm, uv, (x, sign * sy, 0.2450), 0.034, 0.0105,
                        mat_dark=mh["polymer"], mat_rim=mh["steel"], side=side)
    # Bottom M-LOK slots.
    bottom_slots = [
        (-0.390, 0.2162), (-0.334, 0.2158), (-0.278, 0.2155),
        (-0.222, 0.2155), (-0.166, 0.2155), (-0.110, 0.2155),
    ]
    for x, z in bottom_slots:
        K.mlok_slot(bm, uv, (x, 0.0, z), 0.032, 0.0100,
                    mat_dark=mh["polymer"], mat_rim=mh["steel"], side="Z-")

    # Machined accent rails and diagonal relief cuts break up the large flats.
    for sign in (-1.0, 1.0):
        for sx in (-0.352, -0.272, -0.192, -0.112):
            K.box(bm, uv, (sx, sign * 0.0303, 0.2615), (0.015, 0.0012, 0.0018),
                  mat=mh["steel"], bevel=0.0002, seg=1)
        for sx in (-0.365, -0.325):
            K.box(bm, uv, (sx, sign * 0.0299, 0.2270), (0.020, 0.0014, 0.0032),
                  mat=mh["polymer"], bevel=0.0003, seg=1,
                  rot=(0.0, 0.0, math.radians(38.0 * sign)))

    # Polymer rail covers on a pair of side slots.
    for sx in (-0.312, -0.156):
        for sign in (-1.0, 1.0):
            K.box(bm, uv, (sx, sign * 0.0319, 0.2450), (0.050, 0.0028, 0.0165),
                  mat=mh["polymer"], bevel=0.0012, seg=2)
            for i in range(5):
                K.box(bm, uv, (sx - 0.019 + i * 0.0095, sign * 0.0334, 0.2450),
                      (0.0024, 0.0010, 0.0140), mat=mh["rubber"], bevel=0.0002, seg=1)

    # QD sling sockets / loops on both sides at the rear.
    for sign in (-1.0, 1.0):
        K.cyl(bm, uv, (-0.056, sign * 0.0348, 0.2520), 0.0082, 0.0050,
              mat=mh["steel"], axis="Y", segments=20)
        K.cyl(bm, uv, (-0.056, sign * 0.0372, 0.2520), 0.0045, 0.0020,
              mat=mh["polymer"], axis="Y", segments=16)
    K.torus(bm, uv, (-0.056, -0.0394, 0.2520), 0.0070, 0.0018,
            mat=mh["steel"], axis="Y", major_seg=16, minor_seg=6)

    # Low-profile barricade stop / hand stop at the front bottom.
    K.box(bm, uv, (-0.406, 0.0, 0.2080), (0.024, 0.031, 0.022),
          mat=mh["polymer"], bevel=0.0030, seg=2)
    K.box(bm, uv, (-0.416, 0.0, 0.2000), (0.012, 0.026, 0.012),
          mat=mh["rubber"], bevel=0.0018, seg=1,
          rot=(0.0, math.radians(-18.0), 0.0))

    # Front folded backup sight.
    K.box(bm, uv, (-0.380, 0.0, 0.2888), (0.020, 0.026, 0.0050),
          mat=mh["steel"], bevel=0.0010, seg=2)
    K.cyl(bm, uv, (-0.386, 0.0, 0.2918), 0.0038, 0.028,
          mat=mh["steel"], axis="Y", segments=16)
    K.box(bm, uv, (-0.379, 0.0, 0.2943), (0.016, 0.023, 0.0032),
          mat=mh["polymer"], bevel=0.0008, seg=1)
    K.box(bm, uv, (-0.374, 0.0, 0.2963), (0.0032, 0.0040, 0.0060),
          mat=mh["steel"], bevel=0.0004, seg=1)

    # Fasteners.
    for x, y, z in ((-0.402, -0.026, 0.226), (-0.402, 0.026, 0.226),
                    (-0.034, -0.030, 0.226), (-0.034, 0.030, 0.226),
                    (-0.402, 0.0, 0.266), (-0.034, 0.0, 0.266)):
        K.screw(bm, uv, (x, y, z), mat=mh["steel"], axis="X" if abs(y) > 0.02 else "Z",
                radius=0.0022, depth=0.0014)

    objects.append(K.finalize("VK7_Handguard", bm, collection, mats_h, sharp_deg=34.0))

    # =====================================================================
    # Barrel group
    # =====================================================================
    mats_b, mb = K.materials_for("steel", "aluminum", "polymer", "accent")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    # Barrel nut inside the handguard
    K.cyl(bm, uv, (0.001, 0.0, 0.246), 0.0255, 0.018,
          mat=mb["steel"], axis="X", segments=16)
    for i in range(10):
        a = 2.0 * math.pi * i / 10.0
        K.box(bm, uv, (0.001 + 0.0250 * math.cos(a), 0.0, 0.246 + 0.0250 * math.sin(a)),
              (0.0060, 0.0032, 0.0032), mat=mb["polymer"], bevel=0.0003, seg=1,
              rot=(a, 0.0, 0.0))

    # Profiled barrel
    K.cyl(bm, uv, (-0.050, 0.0, 0.246), 0.0135, 0.100,
          mat=mb["steel"], axis="X", segments=24)
    K.cyl(bm, uv, (-0.260, 0.0, 0.246), 0.0098, 0.325,
          mat=mb["steel"], axis="X", segments=24)
    K.cyl(bm, uv, (-0.455, 0.0, 0.246), 0.0088, 0.075,
          mat=mb["steel"], axis="X", segments=24)
    K.cyl(bm, uv, (-0.421, 0.0, 0.246), 0.0115, 0.007,
          mat=mb["steel"], axis="X", segments=24)
    K.cyl(bm, uv, (-0.510, 0.0, 0.246), 0.0105, 0.010,
          mat=mb["steel"], axis="X", segments=24)

    # Low-profile gas block, gas tube and set screws
    K.box(bm, uv, (-0.414, 0.0, 0.2490), (0.028, 0.030, 0.034),
          mat=mb["steel"], bevel=0.0022, seg=2)
    K.cyl(bm, uv, (-0.250, 0.0, 0.2600), 0.0030, 0.300,
          mat=mb["steel"], axis="X", segments=12)
    K.screw(bm, uv, (-0.422, 0.0, 0.2665), mat=mb["steel"], axis="Z",
            radius=0.0022, depth=0.0018)
    K.screw(bm, uv, (-0.402, 0.0, 0.2665), mat=mb["steel"], axis="Z",
            radius=0.0022, depth=0.0018)

    # Muzzle brake with vent ports (mostly covered by the suppressor)
    K.cyl(bm, uv, (-0.535, 0.0, 0.246), 0.0118, 0.040,
          mat=mb["steel"], axis="X", segments=24)
    K.cyl(bm, uv, (-0.556, 0.0, 0.246), 0.0110, 0.006,
          mat=mb["steel"], axis="X", segments=24)
    for side, off in (("Z+", (0.0, 0.0, 0.0105)), ("Z-", (0.0, 0.0, -0.0105)),
                      ("Y+", (0.0, 0.0105, 0.0)), ("Y-", (0.0, -0.0105, 0.0))):
        K.vent_slot(bm, uv, (-0.526 + off[0], off[1], 0.246 + off[2]),
                   (0.008, 0.012 if side.startswith("Z") else 0.0032,
                    0.0032 if side.startswith("Z") else 0.012),
                   mat=mb["polymer"])

    objects.append(K.finalize("VK7_Barrel", bm, collection, mats_b, sharp_deg=34.0))

    # =====================================================================
    # Suppressor
    # =====================================================================
    mats_s, ms = K.materials_for("suppressor", "steel", "accent", "polymer", "rubber")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    # Rear mount collar with wrench flats
    K.cyl(bm, uv, (-0.532, 0.0, 0.246), 0.0235, 0.021,
          mat=ms["steel"], axis="X", segments=12)
    K.cyl(bm, uv, (-0.548, 0.0, 0.246), 0.0218, 0.010,
          mat=ms["suppressor"], axis="X", segments=28)
    # Main body
    K.cyl(bm, uv, (-0.605, 0.0, 0.246), 0.0210, 0.120,
          mat=ms["suppressor"], axis="X", segments=32)
    K.cyl(bm, uv, (-0.668, 0.0, 0.246), 0.0216, 0.010,
          mat=ms["suppressor"], axis="X", segments=32)
    K.cyl(bm, uv, (-0.674, 0.0, 0.246), 0.0175, 0.004,
          mat=ms["steel"], axis="X", segments=28)
    K.cyl(bm, uv, (-0.676, 0.0, 0.246), 0.0060, 0.003,
          mat=ms["polymer"], axis="X", segments=16)

    # Longitudinal flutes
    for i in range(8):
        a = 2.0 * math.pi * i / 8.0
        K.box(bm, uv, (-0.600, 0.0200 * math.cos(a), 0.246 + 0.0200 * math.sin(a)),
              (0.112, 0.0016, 0.0045), mat=ms["steel"], bevel=0.0003, seg=1,
              rot=(a, 0.0, 0.0))
    # Heat-shield bands
    for x in (-0.565, -0.600, -0.635):
        K.cyl(bm, uv, (x, 0.0, 0.246), 0.0218, 0.0050,
              mat=ms["steel"], axis="X", segments=32)

    # Fabric suppressor cover with adjustable straps.  Keeps the hot can
    # readable as a separate object and adds a soft-material counterpoint.
    K.cyl(bm, uv, (-0.601, 0.0, 0.246), 0.0230, 0.074,
          mat=ms["polymer"], axis="X", segments=32)
    K.cyl(bm, uv, (-0.564, 0.0, 0.246), 0.0226, 0.006,
          mat=ms["polymer"], axis="X", segments=32, radius2=0.0229)
    K.cyl(bm, uv, (-0.638, 0.0, 0.246), 0.0229, 0.006,
          mat=ms["polymer"], axis="X", segments=32, radius2=0.0225)
    for x in (-0.574, -0.601, -0.628):
        K.cyl(bm, uv, (x, 0.0, 0.246), 0.0238, 0.0042,
              mat=ms["accent"], axis="X", segments=32)
        K.box(bm, uv, (x, 0.0, 0.2698), (0.0075, 0.013, 0.0040),
              mat=ms["steel"], bevel=0.0008, seg=1)
        K.box(bm, uv, (x + 0.0050, 0.0, 0.2702), (0.0024, 0.0080, 0.0022),
              mat=ms["polymer"], bevel=0.0003, seg=1)
    # Woven seam and label plate on the cover.
    K.box(bm, uv, (-0.601, 0.0, 0.2690), (0.052, 0.0012, 0.0016),
          mat=ms["rubber"], bevel=0.0002, seg=1)
    K.box(bm, uv, (-0.575, 0.0, 0.2700), (0.016, 0.009, 0.0018),
          mat=ms["steel"], bevel=0.0003, seg=1)

    # Rear locking latch
    K.box(bm, uv, (-0.532, 0.0, 0.2670), (0.020, 0.014, 0.0055),
          mat=ms["steel"], bevel=0.0008, seg=1)
    K.cyl(bm, uv, (-0.532, 0.0, 0.2640), 0.0025, 0.018,
          mat=ms["accent"], axis="Y", segments=12)
    # Accent ring near mount
    K.cyl(bm, uv, (-0.542, 0.0, 0.246), 0.0219, 0.0035,
          mat=ms["accent"], axis="X", segments=28)

    objects.append(K.finalize("VK7_Suppressor", bm, collection, mats_s, sharp_deg=34.0))
    return objects
