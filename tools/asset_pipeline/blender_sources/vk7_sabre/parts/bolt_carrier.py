"""VK-7 Part 08: Reciprocating bolt carrier and latched ambidextrous charging handle."""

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

    # --- Bolt carrier -----------------------------------------------------
    mats_b, mb = K.materials_for("steel", "polymer", "accent")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    K.cyl(bm, uv, (0.076, 0.0035, 0.2470), 0.0118, 0.120,
          mat=mb["steel"], axis="X", segments=28)
    K.cyl(bm, uv, (0.018, 0.0035, 0.2470), 0.0128, 0.014,
          mat=mb["steel"], axis="X", segments=28)
    # Bolt lugs
    for i in range(4):
        a = 2.0 * math.pi * i / 4.0
        K.box(bm, uv, (0.010, 0.0035 + 0.0090 * math.cos(a), 0.2470 + 0.0090 * math.sin(a)),
              (0.0070, 0.0040, 0.0040), mat=mb["steel"], bevel=0.0004, seg=1,
              rot=(a, 0.0, 0.0))
    # Gas key and cam pin
    K.box(bm, uv, (0.074, 0.0035, 0.2605), (0.032, 0.012, 0.008),
          mat=mb["steel"], bevel=0.0010, seg=1)
    K.cyl(bm, uv, (0.040, 0.0035, 0.2500), 0.0030, 0.019,
          mat=mb["steel"], axis="Z", segments=12)
    # Carrier serrations visible through the ejection port
    for i in range(6):
        K.box(bm, uv, (0.048 + i * 0.0095, 0.0152, 0.2470), (0.0020, 0.0014, 0.0160),
              mat=mb["polymer"], bevel=0.0002, seg=1)
    # Bolt catch notch and finish details
    K.box(bm, uv, (0.132, 0.0035, 0.2470), (0.0060, 0.0160, 0.0060),
          mat=mb["polymer"], bevel=0.0004, seg=1)
    K.box(bm, uv, (0.023, 0.0035, 0.2385), (0.026, 0.018, 0.0030),
          mat=mb["accent"], bevel=0.0004, seg=1)

    objects.append(K.finalize("VK7_Bolt", bm, collection, mats_b, sharp_deg=34.0))

    # --- Charging handle --------------------------------------------------
    mats_c, mc = K.materials_for("aluminum", "polymer", "steel", "rubber", "accent")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    K.box(bm, uv, (0.239, 0.0, 0.2700), (0.036, 0.012, 0.0065),
          mat=mc["aluminum"], bevel=0.0012, seg=1)
    K.box(bm, uv, (0.258, 0.0, 0.2740), (0.014, 0.062, 0.0110),
          mat=mc["polymer"], bevel=0.0022, seg=2)
    for sy in (-0.030, 0.030):
        K.box(bm, uv, (0.258, sy, 0.2740), (0.014, 0.012, 0.0090),
              mat=mc["polymer"], bevel=0.0015, seg=1)
        for i in range(3):
            K.box(bm, uv, (0.265, sy - 0.004 + i * 0.004, 0.2740),
                  (0.0030, 0.0012, 0.0080), mat=mc["rubber"], bevel=0.0002, seg=1)
    # Latch and pivot
    K.box(bm, uv, (0.2495, -0.0335, 0.2755), (0.012, 0.011, 0.0060),
          mat=mc["steel"], bevel=0.0010, seg=1)
    K.cyl(bm, uv, (0.2495, -0.0310, 0.2730), 0.0022, 0.012,
          mat=mc["steel"], axis="Y", segments=12)
    K.box(bm, uv, (0.2495, -0.0355, 0.2770), (0.0070, 0.0040, 0.0020),
          mat=mc["accent"], bevel=0.0004, seg=1)
    # Roll pin / rear face detailing
    K.cyl(bm, uv, (0.266, 0.0, 0.2740), 0.0020, 0.010,
          mat=mc["steel"], axis="Y", segments=12)

    objects.append(K.finalize("VK7_ChargingHandle", bm, collection, mats_c, sharp_deg=34.0))
    return objects
