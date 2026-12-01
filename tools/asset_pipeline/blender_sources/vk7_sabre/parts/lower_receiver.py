"""VK-7 Part 02: Lower receiver, flared magwell, trigger guard and lower controls."""

import math
import os
import sys

import bmesh

_ASSET_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _ASSET_DIR not in sys.path:
    sys.path.insert(0, _ASSET_DIR)
from parts import vk7_kit as K


def build(collection, params: dict, ctx):
    mats, m = K.materials_for("aluminum", "steel", "polymer", "accent", "rubber")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    # --- Lower receiver body ---------------------------------------------
    K.box(bm, uv, (0.090, 0.0, 0.2020), (0.220, 0.044, 0.034),
          mat=m["aluminum"], bevel=0.0032, seg=3)
    K.box(bm, uv, (0.176, 0.0, 0.1980), (0.048, 0.041, 0.022),
          mat=m["aluminum"], bevel=0.0030, seg=2)

    # --- Flared magazine well --------------------------------------------
    K.box(bm, uv, (-0.002, 0.0, 0.1860), (0.092, 0.050, 0.050),
          mat=m["aluminum"], bevel=0.0035, seg=3)
    K.box(bm, uv, (-0.024, 0.0, 0.1640), (0.070, 0.056, 0.015),
          mat=m["aluminum"], bevel=0.0030, seg=2)
    K.box(bm, uv, (-0.024, 0.0, 0.1570), (0.058, 0.048, 0.004),
          mat=m["polymer"], bevel=0.0010, seg=1)
    for sy in (-0.0261, 0.0261):
        for x in (-0.040, -0.018, 0.004, 0.026):
            K.box(bm, uv, (x, sy, 0.1840), (0.012, 0.0012, 0.0038),
                  mat=m["polymer"], bevel=0.0004, seg=1)

    # --- Slim trigger guard ----------------------------------------------
    K.box(bm, uv, (0.0715, 0.0, 0.1775), (0.0095, 0.0135, 0.0300),
          mat=m["aluminum"], bevel=0.0020, seg=2)
    K.strut(bm, uv, (0.0730, 0.0, 0.1625), (0.1410, 0.0, 0.1625),
            width=0.0090, depth=0.0125, mat=m["aluminum"], bevel=0.0018)
    K.box(bm, uv, (0.1420, 0.0, 0.1775), (0.0095, 0.0135, 0.0310),
          mat=m["aluminum"], bevel=0.0020, seg=2)
    K.box(bm, uv, (0.0715, 0.0, 0.1915), (0.0140, 0.0160, 0.0070),
          mat=m["steel"], bevel=0.0012, seg=1)
    K.screw(bm, uv, (0.1420, 0.0, 0.1905), mat=m["steel"], axis="Y",
            radius=0.0020, depth=0.0014)
    # Finger shelf at the front of the guard.
    K.box(bm, uv, (0.0680, 0.0, 0.1665), (0.0090, 0.0120, 0.0100),
          mat=m["polymer"], bevel=0.0012, seg=1)

    # --- Pins / takedown hardware ---------------------------------------
    for x in (-0.0040, 0.1950):
        K.cyl(bm, uv, (x, 0.0, 0.1995), 0.0048, 0.0480,
              mat=m["steel"], axis="Y", segments=20)
        for sy in (-0.0250, 0.0250):
            K.cyl(bm, uv, (x, sy, 0.1995), 0.0060, 0.0020,
                  mat=m["steel"], axis="Y", segments=20)
            K.box(bm, uv, (x, sy, 0.1995), (0.0080, 0.0012, 0.0024),
                  mat=m["polymer"], bevel=0.0002, seg=1)
    K.cyl(bm, uv, (0.205, 0.0, 0.2220), 0.0021, 0.0090,
          mat=m["steel"], axis="Z", segments=12)
    K.cyl(bm, uv, (0.108, 0.0, 0.1875), 0.0028, 0.0460,
          mat=m["steel"], axis="Y", segments=16)
    K.cyl(bm, uv, (0.135, 0.0, 0.1880), 0.0028, 0.0460,
          mat=m["steel"], axis="Y", segments=16)

    # --- Magazine release (right side) ---------------------------------
    K.cyl(bm, uv, (0.058, 0.0235, 0.1980), 0.0088, 0.0060,
          mat=m["polymer"], axis="Y", segments=24)
    K.cyl(bm, uv, (0.058, 0.0280, 0.1980), 0.0068, 0.0062,
          mat=m["steel"], axis="Y", segments=24)
    for i in range(8):
        a = 2.0 * math.pi * i / 8.0
        K.box(bm, uv, (0.058 + 0.0063 * math.cos(a), 0.0312, 0.1980 + 0.0063 * math.sin(a)),
              (0.0016, 0.0014, 0.0016), mat=m["polymer"], bevel=0.0002, seg=1)
    K.box(bm, uv, (0.058, 0.0315, 0.1980), (0.0060, 0.0010, 0.0026),
          mat=m["steel"], bevel=0.0002, seg=1)

    # --- Bolt catch (left side) -----------------------------------------
    K.box(bm, uv, (0.062, -0.0268, 0.2100), (0.020, 0.0042, 0.0130),
          mat=m["steel"], bevel=0.0010, seg=2)
    K.box(bm, uv, (0.071, -0.0268, 0.2040), (0.010, 0.0040, 0.0080),
          mat=m["steel"], bevel=0.0008, seg=1)
    K.cyl(bm, uv, (0.055, -0.0260, 0.2050), 0.0020, 0.0080,
          mat=m["steel"], axis="Y", segments=12)

    # --- Serial / selector markings -------------------------------------
    K.box(bm, uv, (0.132, 0.0221, 0.1945), (0.048, 0.0008, 0.0085),
          mat=m["steel"], bevel=0.0004, seg=1)
    K.cyl(bm, uv, (0.168, 0.0230, 0.2005), 0.0016, 0.0010,
          mat=m["accent"], axis="Y", segments=12)
    K.cyl(bm, uv, (0.168, 0.0230, 0.1955), 0.0012, 0.0010,
          mat=m["steel"], axis="Y", segments=12)
    K.screw(bm, uv, (0.115, 0.0232, 0.1945), mat=m["steel"], axis="Y",
            radius=0.0016, depth=0.0010)
    K.screw(bm, uv, (0.150, 0.0232, 0.1945), mat=m["steel"], axis="Y",
            radius=0.0016, depth=0.0010)

    # --- Rear grip anchor / sling point ---------------------------------
    K.box(bm, uv, (0.176, 0.0, 0.1970), (0.044, 0.041, 0.020),
          mat=m["aluminum"], bevel=0.0030, seg=2)
    K.torus(bm, uv, (0.196, 0.0, 0.1840), 0.0058, 0.0014,
            mat=m["steel"], axis="X", major_seg=16, minor_seg=6)

    # --- Small fences and hardware --------------------------------------
    K.box(bm, uv, (0.028, 0.0, 0.2220), (0.012, 0.036, 0.004),
          mat=m["polymer"], bevel=0.0008, seg=1)
    K.screw(bm, uv, (0.045, 0.0230, 0.2100), mat=m["steel"], axis="Y",
            radius=0.0020, depth=0.0012)
    K.screw(bm, uv, (0.045, -0.0230, 0.2100), mat=m["steel"], axis="Y",
            radius=0.0020, depth=0.0012)
    K.box(bm, uv, (0.125, 0.0, 0.1860), (0.050, 0.030, 0.004),
          mat=m["rubber"], bevel=0.0010, seg=1)

    # --- Machined side panels and ambidextrous controls ------------------
    for sy, sign in ((0.0224, 1.0), (-0.0224, -1.0)):
        # Recessed panel with two raised accent rules.
        K.box(bm, uv, (0.108, sy, 0.2040), (0.085, 0.0008, 0.0150),
              mat=m["polymer"], bevel=0.0004, seg=1)
        for z in (0.1985, 0.2095):
            K.box(bm, uv, (0.108, sy + sign * 0.0006, z), (0.070, 0.0006, 0.0014),
                  mat=m["steel"], bevel=0.0002, seg=1)
        # Ambi magazine release paddle.
        K.cyl(bm, uv, (0.058, sign * 0.0250, 0.1980), 0.0078, 0.0038,
              mat=m["polymer"], axis="Y", segments=20)
        K.box(bm, uv, (0.058, sign * 0.0270, 0.1980), (0.0120, 0.0020, 0.0060),
              mat=m["steel"], bevel=0.0010, seg=1)
        # Magwell grip ridges.
        for x in (-0.030, -0.012, 0.006, 0.024):
            K.box(bm, uv, (x, sign * 0.0256, 0.1740), (0.0060, 0.0012, 0.0180),
                  mat=m["rubber"], bevel=0.0006, seg=1)

    # Magwell flare lip and front strap.
    K.box(bm, uv, (-0.024, 0.0, 0.1530), (0.062, 0.0500, 0.0045),
          mat=m["steel"], bevel=0.0012, seg=1)
    K.box(bm, uv, (-0.030, 0.0, 0.1760), (0.0080, 0.0360, 0.0300),
          mat=m["polymer"], bevel=0.0018, seg=2)

    # Serial / maker plate on the left side of the magwell.
    K.box(bm, uv, (0.006, -0.0258, 0.1830), (0.040, 0.0009, 0.0100),
          mat=m["steel"], bevel=0.0004, seg=1)
    for i, x in enumerate((0.000, 0.008, 0.016)):
        K.box(bm, uv, (x, -0.0264, 0.1830), (0.0030, 0.0005, 0.0050),
              mat=m["accent"], bevel=0.0002, seg=1)

    return [K.finalize("VK7_Lower", bm, collection, mats, sharp_deg=34.0)]
