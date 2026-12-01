"""VK-7 Part 05: Collapsible carbine stock with cheek riser, buttpad and QD sling point."""

import math
import os
import sys

import bmesh

_ASSET_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _ASSET_DIR not in sys.path:
    sys.path.insert(0, _ASSET_DIR)
from parts import vk7_kit as K


def build(collection, params: dict, ctx):
    mats, m = K.materials_for("polymer", "rubber", "steel", "accent", "aluminum")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    # Main sliding stock body around the buffer tube: tapered, with a slight
    # downward rake toward the buttpad to break the brick silhouette.
    K.loft_x(bm, uv, [
        {"x": 0.264, "cy": 0.0, "cz": 0.2420, "hy": 0.0250, "hz": 0.0340, "r": 0.0090},
        {"x": 0.282, "cy": 0.0, "cz": 0.2415, "hy": 0.0275, "hz": 0.0405, "r": 0.0100},
        {"x": 0.322, "cy": 0.0, "cz": 0.2405, "hy": 0.0288, "hz": 0.0430, "r": 0.0105},
        {"x": 0.370, "cy": 0.0, "cz": 0.2395, "hy": 0.0272, "hz": 0.0415, "r": 0.0100},
        {"x": 0.410, "cy": 0.0, "cz": 0.2380, "hy": 0.0242, "hz": 0.0360, "r": 0.0090},
    ], mat=m["polymer"], corner_seg=4)

    # Skeleton cut-outs and reinforcing rims on both sides.
    for sign in (-1.0, 1.0):
        K.box(bm, uv, (0.344, sign * 0.0289, 0.2425), (0.058, 0.0018, 0.0240),
              mat=m["rubber"], bevel=0.0020, seg=2)
        K.box(bm, uv, (0.344, sign * 0.0296, 0.2425), (0.064, 0.0012, 0.0300),
              mat=m["accent"], bevel=0.0018, seg=2)
        K.box(bm, uv, (0.344, sign * 0.0300, 0.2425), (0.056, 0.0016, 0.0220),
              mat=m["polymer"], bevel=0.0018, seg=2)
        K.box(bm, uv, (0.290, sign * 0.0274, 0.2420), (0.022, 0.0016, 0.0160),
              mat=m["rubber"], bevel=0.0012, seg=1)

    # Adjustable cheek riser on two posts, with a rubber comb pad.
    for x in (0.286, 0.374):
        K.cyl(bm, uv, (x, 0.0, 0.2775), 0.0038, 0.020,
              mat=m["steel"], axis="Z", segments=12)
    K.box(bm, uv, (0.330, 0.0, 0.2890), (0.128, 0.043, 0.0120),
          mat=m["polymer"], bevel=0.0030, seg=2,
          rot=(0.0, math.radians(-3.0), 0.0))
    K.box(bm, uv, (0.330, 0.0, 0.2960), (0.118, 0.039, 0.0030),
          mat=m["rubber"], bevel=0.0012, seg=1,
          rot=(0.0, math.radians(-3.0), 0.0))
    for x in (0.282, 0.330, 0.378):
        K.box(bm, uv, (x, 0.0, 0.2962), (0.009, 0.036, 0.0018),
              mat=m["polymer"], bevel=0.0003, seg=1,
              rot=(0.0, math.radians(-3.0), 0.0))

    # Angled buttpad with anti-slip grooves and a rubber toe.
    K.box(bm, uv, (0.4265, 0.0, 0.2400), (0.022, 0.054, 0.092),
          mat=m["rubber"], bevel=0.0042, seg=3,
          rot=(0.0, math.radians(-6.0), 0.0))
    for z in (0.209, 0.239, 0.269):
        K.box(bm, uv, (0.4385, 0.0, z), (0.0022, 0.047, 0.0030),
              mat=m["polymer"], bevel=0.0003, seg=1,
              rot=(0.0, math.radians(-6.0), 0.0))
    K.box(bm, uv, (0.4180, 0.0, 0.1930), (0.020, 0.038, 0.0110),
          mat=m["polymer"], bevel=0.0022, seg=2,
          rot=(0.0, math.radians(14.0), 0.0))
    K.box(bm, uv, (0.4140, 0.0, 0.1860), (0.014, 0.032, 0.0050),
          mat=m["rubber"], bevel=0.0012, seg=1)

    # Adjustment lever and pivot
    K.box(bm, uv, (0.301, 0.0, 0.1960), (0.076, 0.024, 0.0120),
          mat=m["polymer"], bevel=0.0022, seg=2)
    K.cyl(bm, uv, (0.272, 0.0, 0.1970), 0.0042, 0.030,
          mat=m["steel"], axis="Y", segments=16)
    K.box(bm, uv, (0.339, 0.0, 0.1930), (0.022, 0.020, 0.0070),
          mat=m["polymer"], bevel=0.0015, seg=1)
    for i in range(3):
        K.box(bm, uv, (0.333 + i * 0.006, 0.0, 0.1965), (0.0022, 0.018, 0.0020),
              mat=m["rubber"], bevel=0.0002, seg=1)

    # Side moldings / structural ribs.
    for sy in (-0.0288, 0.0288):
        for z in (0.2085, 0.2715):
            K.box(bm, uv, (0.332, sy, z), (0.106, 0.0018, 0.0032),
                  mat=m["accent"], bevel=0.0006, seg=1)
        K.box(bm, uv, (0.304, sy, 0.2600), (0.052, 0.0014, 0.0018),
              mat=m["rubber"], bevel=0.0002, seg=1)

    # QD sling sockets and rear loop.
    for sy in (-0.0290, 0.0290):
        K.cyl(bm, uv, (0.352, sy, 0.2200), 0.0078, 0.0050,
              mat=m["steel"], axis="Y", segments=20)
        K.cyl(bm, uv, (0.352, sy * 1.14, 0.2200), 0.0042, 0.0020,
              mat=m["polymer"], axis="Y", segments=16)
    K.torus(bm, uv, (0.352, -0.0332, 0.2200), 0.0070, 0.0018,
            mat=m["steel"], axis="Y", major_seg=16, minor_seg=6)
    K.box(bm, uv, (0.4090, 0.0, 0.2110), (0.016, 0.040, 0.010),
          mat=m["polymer"], bevel=0.0020, seg=1)

    # Hardware and a small model plate.
    K.screw(bm, uv, (0.286, 0.0, 0.2040), mat=m["steel"], axis="Z",
            radius=0.0022, depth=0.0014)
    K.screw(bm, uv, (0.268, 0.0, 0.2740), mat=m["steel"], axis="Z",
            radius=0.0020, depth=0.0012)
    K.screw(bm, uv, (0.330, -0.0288, 0.2450), mat=m["steel"], axis="Y",
            radius=0.0018, depth=0.0012)
    K.box(bm, uv, (0.376, -0.0289, 0.2580), (0.020, 0.0009, 0.0060),
          mat=m["steel"], bevel=0.0004, seg=1)
    K.box(bm, uv, (0.376, -0.0294, 0.2570), (0.012, 0.0008, 0.0016),
          mat=m["accent"], bevel=0.0002, seg=1)

    return [K.finalize("VK7_Stock", bm, collection, mats, sharp_deg=36.0)]
