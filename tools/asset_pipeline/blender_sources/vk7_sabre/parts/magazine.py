"""VK-7 Part 06: Curved 30-round polymer magazine with witness windows and baseplate."""

import math
import os
import sys

import bmesh

_ASSET_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _ASSET_DIR not in sys.path:
    sys.path.insert(0, _ASSET_DIR)
from parts import vk7_kit as K


def build(collection, params: dict, ctx):
    mats, m = K.materials_for("polymer", "rubber", "steel", "accent", "brass")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    rings = [
        {"z": 0.2040, "cx": -0.0020, "cy": 0.0, "hx": 0.0320, "hy": 0.0130, "r": 0.0050},
        {"z": 0.1800, "cx": -0.0070, "cy": 0.0, "hx": 0.0310, "hy": 0.0130, "r": 0.0050},
        {"z": 0.1520, "cx": -0.0130, "cy": 0.0, "hx": 0.0300, "hy": 0.0135, "r": 0.0050},
        {"z": 0.1200, "cx": -0.0200, "cy": 0.0, "hx": 0.0290, "hy": 0.0135, "r": 0.0050},
        {"z": 0.0900, "cx": -0.0270, "cy": 0.0, "hx": 0.0280, "hy": 0.0140, "r": 0.0050},
        {"z": 0.0660, "cx": -0.0340, "cy": 0.0, "hx": 0.0280, "hy": 0.0140, "r": 0.0050},
        {"z": 0.0550, "cx": -0.0370, "cy": 0.0, "hx": 0.0290, "hy": 0.0145, "r": 0.0055},
    ]
    K.loft_z(bm, uv, rings, mat=m["polymer"], corner_seg=3)

    # Raised horizontal ribs
    for i, (z0, z1) in enumerate(((0.1710, 0.1755), (0.1430, 0.1475),
                                  (0.1130, 0.1175), (0.0830, 0.0875))):
        t = (z0 - 0.2040) / (0.0550 - 0.2040)
        cx = -0.0020 + (-0.0370 + 0.0020) * t
        hx = 0.0310 + (0.0290 - 0.0310) * t
        K.loft_z(bm, uv, [
            {"z": z0, "cx": cx, "cy": 0.0, "hx": hx * 1.045, "hy": 0.0140 * 1.05, "r": 0.0055},
            {"z": z1, "cx": cx - 0.0005, "cy": 0.0, "hx": hx * 1.045, "hy": 0.0140 * 1.05, "r": 0.0055},
        ], mat=m["polymer"], cap_start=True, cap_end=True, corner_seg=3)

    # Witness windows (both sides) with stacked brass cartridges
    for sy, side in ((0.0142, 1.0), (-0.0142, -1.0)):
        K.box(bm, uv, (-0.0260, sy, 0.1300), (0.0440, 0.0016, 0.0190),
              mat=m["rubber"], bevel=0.0010, seg=1)
        for i in range(4):
            K.box(bm, uv, (-0.0260, sy + side * 0.0010, 0.1225 + i * 0.0050),
                  (0.0350, 0.0014, 0.0028), mat=m["brass"], bevel=0.0004, seg=1)
        for x in (-0.046, -0.006):
            K.box(bm, uv, (x, sy + side * 0.0012, 0.1300), (0.0028, 0.0010, 0.0190),
                  mat=m["polymer"], bevel=0.0002, seg=1)

    # Front spine ribs following the magazine curve.
    for x, z in ((-0.0450, 0.1690), (-0.0520, 0.1370), (-0.0590, 0.1050),
                 (-0.0660, 0.0730)):
        K.box(bm, uv, (x, 0.0, z), (0.0070, 0.0240, 0.0060),
              mat=m["polymer"], bevel=0.0012, seg=1)
        K.box(bm, uv, (x + 0.0008, 0.0, z), (0.0020, 0.0200, 0.0022),
              mat=m["rubber"], bevel=0.0002, seg=1)

    # Baseplate and front lip
    K.box(bm, uv, (-0.0380, 0.0, 0.0480), (0.0710, 0.0340, 0.0140),
          mat=m["accent"], bevel=0.0030, seg=2)
    K.box(bm, uv, (-0.0740, 0.0, 0.0510), (0.0110, 0.0330, 0.0090),
          mat=m["polymer"], bevel=0.0020, seg=1)
    K.box(bm, uv, (-0.0380, 0.0, 0.0385), (0.0580, 0.0270, 0.0050),
          mat=m["rubber"], bevel=0.0015, seg=1)
    K.box(bm, uv, (-0.0380, 0.0, 0.0575), (0.0500, 0.0280, 0.0030),
          mat=m["polymer"], bevel=0.0008, seg=1)
    # Round-count / maker plate on both sides above the baseplate.
    for sy in (-0.0148, 0.0148):
        K.box(bm, uv, (-0.0330, sy, 0.0645), (0.0210, 0.0008, 0.0060),
              mat=m["steel"], bevel=0.0004, seg=1)
        K.box(bm, uv, (-0.0330, sy * 1.04, 0.0645), (0.0120, 0.0006, 0.0022),
              mat=m["accent"], bevel=0.0002, seg=1)

    # Feed lips / catch notch / floorplate tab
    for sy in (-0.0095, 0.0095):
        K.box(bm, uv, (-0.0030, sy, 0.2070), (0.0580, 0.0040, 0.0060),
              mat=m["steel"], bevel=0.0008, seg=1)
    K.box(bm, uv, (-0.0300, 0.0, 0.2030), (0.0110, 0.0170, 0.0040),
          mat=m["polymer"], bevel=0.0004, seg=1)
    K.box(bm, uv, (-0.0680, 0.0, 0.0450), (0.0120, 0.0200, 0.0050),
          mat=m["polymer"], bevel=0.0008, seg=1)

    # Round-count witness dots near the window
    for i in range(4):
        K.cyl(bm, uv, (-0.0520, 0.0148, 0.1120 + i * 0.0090), 0.0015, 0.0010,
              mat=m["polymer"], axis="Y", segments=10)

    return [K.finalize("VK7_Mag", bm, collection, mats, sharp_deg=38.0)]
