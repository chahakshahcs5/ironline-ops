"""VK-7 Part 04: Ergonomic polymer pistol grip with rubber side panels and base cap."""

import math
import os
import sys

import bmesh

_ASSET_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _ASSET_DIR not in sys.path:
    sys.path.insert(0, _ASSET_DIR)
from parts import vk7_kit as K


def build(collection, params: dict, ctx):
    mats, m = K.materials_for("polymer", "rubber", "steel", "accent")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    rings = [
        {"z": 0.2100, "cx": 0.1570, "cy": 0.0, "hx": 0.0225, "hy": 0.0148, "r": 0.0060},
        {"z": 0.1900, "cx": 0.1620, "cy": 0.0, "hx": 0.0235, "hy": 0.0155, "r": 0.0060},
        {"z": 0.1600, "cx": 0.1680, "cy": 0.0, "hx": 0.0242, "hy": 0.0165, "r": 0.0060},
        {"z": 0.1300, "cx": 0.1740, "cy": 0.0, "hx": 0.0240, "hy": 0.0172, "r": 0.0060},
        {"z": 0.1000, "cx": 0.1800, "cy": 0.0, "hx": 0.0232, "hy": 0.0175, "r": 0.0060},
        {"z": 0.0700, "cx": 0.1850, "cy": 0.0, "hx": 0.0222, "hy": 0.0170, "r": 0.0060},
        {"z": 0.0450, "cx": 0.1900, "cy": 0.0, "hx": 0.0228, "hy": 0.0180, "r": 0.0070},
        {"z": 0.0330, "cx": 0.1920, "cy": 0.0, "hx": 0.0232, "hy": 0.0185, "r": 0.0070},
    ]
    K.loft_z(bm, uv, rings, mat=m["polymer"], corner_seg=3)

    # Beavertail / upper web that blends into the lower receiver
    K.box(bm, uv, (0.184, 0.0, 0.2040), (0.052, 0.032, 0.0140),
          mat=m["polymer"], bevel=0.0032, seg=2)
    K.box(bm, uv, (0.199, 0.0, 0.1970), (0.030, 0.030, 0.0110),
          mat=m["polymer"], bevel=0.0025, seg=2)

    # Rubber stippled side panels, following the rearward grip rake.
    rake = math.radians(-11.2)
    for sy in (-0.0172, 0.0172):
        K.box(bm, uv, (0.1680, sy, 0.1740), (0.030, 0.0024, 0.040),
              mat=m["rubber"], bevel=0.0020, seg=2, rot=(0.0, rake, 0.0))
        K.box(bm, uv, (0.1800, sy * 1.02, 0.1100), (0.028, 0.0026, 0.050),
              mat=m["rubber"], bevel=0.0022, seg=2, rot=(0.0, rake, 0.0))
        # Groove pattern across the rubber panels
        for i in range(4):
            t = (i - 1.5) / 4.0
            K.box(bm, uv, (0.1680 + 0.0040 * t, sy + (0.0015 if sy > 0 else -0.0015),
                           0.1740 + 0.010 * i - 0.015),
                  (0.028, 0.0008, 0.0020), mat=m["polymer"], bevel=0.0002, seg=1,
                  rot=(0.0, rake, 0.0))
            K.box(bm, uv, (0.1800 + 0.0040 * t, sy * 1.02 + (0.0015 if sy > 0 else -0.0015),
                           0.1100 + 0.012 * i - 0.018),
                  (0.026, 0.0008, 0.0020), mat=m["polymer"], bevel=0.0002, seg=1,
                  rot=(0.0, rake, 0.0))
        # Raised stipple dots for a molded grip texture.
        for row in range(2):
            for col in range(4):
                K.cyl(bm, uv, (0.1740 + row * 0.010 + col * 0.0022,
                               sy + (0.0022 if sy > 0 else -0.0022),
                               0.1480 - col * 0.0105),
                      0.0016, 0.0012, mat=m["rubber"], axis="Y", segments=8)

    # Front finger grooves
    for z, x in ((0.160, 0.1470), (0.135, 0.1530), (0.110, 0.1590), (0.085, 0.1650)):
        K.rod(bm, uv, (x, -0.0145, z), (x, 0.0145, z), 0.0040,
              mat=m["rubber"], segments=12)

    # Palm swell and backstrap detail
    K.box(bm, uv, (0.1985, 0.0, 0.1550), (0.0100, 0.029, 0.058),
          mat=m["rubber"], bevel=0.0030, seg=2, rot=(0.0, rake, 0.0))
    K.box(bm, uv, (0.1950, 0.0, 0.0900), (0.0075, 0.031, 0.052),
          mat=m["polymer"], bevel=0.0025, seg=2, rot=(0.0, rake, 0.0))

    # Base cap, lanyard hole and screw
    K.box(bm, uv, (0.1935, 0.0, 0.0250), (0.048, 0.041, 0.016),
          mat=m["polymer"], bevel=0.0040, seg=3)
    K.box(bm, uv, (0.1935, 0.0, 0.0165), (0.042, 0.035, 0.0030),
          mat=m["rubber"], bevel=0.0012, seg=1)
    K.cyl(bm, uv, (0.2070, 0.0, 0.0250), 0.0030, 0.019,
          mat=m["rubber"], axis="Z", segments=14)
    K.screw(bm, uv, (0.1680, 0.0, 0.2110), mat=m["steel"], axis="Z",
            radius=0.0026, depth=0.0018)
    K.screw(bm, uv, (0.1810, 0.0, 0.0235), mat=m["steel"], axis="Z",
            radius=0.0022, depth=0.0014)

    return [K.finalize("VK7_Grip", bm, collection, mats, sharp_deg=36.0)]
