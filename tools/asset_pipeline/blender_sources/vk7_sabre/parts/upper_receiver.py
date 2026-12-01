"""VK-7 Part 01: Billet upper receiver, full top rail, ejection system, buffer tower."""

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

    # --- Billet upper receiver -------------------------------------------
    K.box(bm, uv, (0.105, 0.0, 0.246), (0.250, 0.043, 0.052),
          mat=m["aluminum"], bevel=0.0035, seg=3)
    K.box(bm, uv, (0.105, 0.0, 0.271), (0.236, 0.030, 0.010),
          mat=m["aluminum"], bevel=0.0020, seg=2)
    # Barrel socket / front receiver ring
    K.cyl(bm, uv, (-0.020, 0.0, 0.246), 0.0245, 0.016,
          mat=m["aluminum"], axis="X", segments=32)
    K.cyl(bm, uv, (-0.029, 0.0, 0.246), 0.0122, 0.0022,
          mat=m["steel"], axis="X", segments=24)
    # Subtle machined side panels
    for sy in (-0.0221, 0.0221):
        K.box(bm, uv, (0.005, sy, 0.246), (0.060, 0.0007, 0.0022),
              mat=m["polymer"], bevel=0.0002, seg=1)
        K.box(bm, uv, (0.195, sy, 0.246), (0.030, 0.0007, 0.0022),
              mat=m["polymer"], bevel=0.0002, seg=1)
    # Roll-mark style ID plate (right side, rear)
    K.box(bm, uv, (0.178, 0.0222, 0.247), (0.028, 0.0010, 0.010),
          mat=m["steel"], bevel=0.0005, seg=1)
    K.screw(bm, uv, (0.166, 0.0232, 0.247), mat=m["steel"], axis="Y",
            radius=0.0018, depth=0.0012)
    K.screw(bm, uv, (0.190, 0.0232, 0.247), mat=m["steel"], axis="Y",
            radius=0.0018, depth=0.0012)

    # --- Full-length Picatinny top rail ----------------------------------
    K.picatinny(bm, uv, -0.028, 0.238, base_z=0.275,
                mat_base=m["aluminum"], mat_tooth=m["steel"],
                width=0.030, base_h=0.006, tooth_h=0.007,
                pitch=0.0125, tooth_fraction=0.58)

    # --- Ejection port (open, right side) --------------------------------
    K.box(bm, uv, (0.095, 0.0218, 0.247), (0.080, 0.0016, 0.026),
          mat=m["polymer"], bevel=0.0008, seg=1)
    for z in (0.2330, 0.2610):
        K.box(bm, uv, (0.095, 0.0234, z), (0.090, 0.0027, 0.0042),
              mat=m["aluminum"], bevel=0.0007, seg=1)
    for x in (0.0530, 0.1370):
        K.box(bm, uv, (x, 0.0234, 0.247), (0.0042, 0.0027, 0.032),
              mat=m["aluminum"], bevel=0.0007, seg=1)
    # Hinge rod + open dust cover angled down and out
    K.cyl(bm, uv, (0.095, 0.0247, 0.2325), 0.0022, 0.086,
          mat=m["steel"], axis="X", segments=12)
    K.box(bm, uv, (0.095, 0.0305, 0.2190), (0.081, 0.0018, 0.034),
          mat=m["accent"], bevel=0.0010, seg=2,
          rot=(math.radians(26.0), 0.0, 0.0))
    K.box(bm, uv, (0.095, 0.0330, 0.2035), (0.066, 0.0022, 0.0035),
          mat=m["polymer"], bevel=0.0004, seg=1,
          rot=(math.radians(26.0), 0.0, 0.0))
    # Brass deflector
    K.box(bm, uv, (0.146, 0.0275, 0.252), (0.016, 0.012, 0.027),
          mat=m["aluminum"], bevel=0.0025, seg=2,
          rot=(math.radians(-8.0), 0.0, math.radians(-16.0)))
    # Forward assist with knurled cap
    K.cyl(bm, uv, (0.173, 0.0270, 0.2490), 0.0096, 0.012,
          mat=m["steel"], axis="Y", segments=24)
    K.cyl(bm, uv, (0.173, 0.0340, 0.2490), 0.0102, 0.0032,
          mat=m["steel"], axis="Y", segments=24)
    for i in range(8):
        a = 2.0 * math.pi * i / 8.0
        K.box(bm, uv, (0.173 + 0.0100 * math.cos(a), 0.0350, 0.2490 + 0.0100 * math.sin(a)),
              (0.0022, 0.0026, 0.0022), mat=m["polymer"], bevel=0.0002, seg=1)

    # --- Rear folded backup iron sight -----------------------------------
    K.box(bm, uv, (0.224, 0.0, 0.2910), (0.020, 0.026, 0.0050),
          mat=m["steel"], bevel=0.0010, seg=2)
    K.cyl(bm, uv, (0.218, 0.0, 0.2940), 0.0038, 0.028,
          mat=m["steel"], axis="Y", segments=16)
    K.box(bm, uv, (0.229, 0.0, 0.2965), (0.016, 0.023, 0.0032),
          mat=m["polymer"], bevel=0.0008, seg=1)
    K.box(bm, uv, (0.230, 0.0, 0.2985), (0.009, 0.012, 0.0018),
          mat=m["steel"], bevel=0.0004, seg=1)

    # --- Buffer tower, castle nut, buffer tube, end plate ----------------
    K.cyl(bm, uv, (0.238, 0.0, 0.246), 0.0215, 0.024,
          mat=m["aluminum"], axis="X", segments=32)
    K.cyl(bm, uv, (0.252, 0.0, 0.246), 0.0245, 0.012,
          mat=m["steel"], axis="X", segments=12)
    K.cyl(bm, uv, (0.335, 0.0, 0.246), 0.0185, 0.170,
          mat=m["aluminum"], axis="X", segments=28)
    for i in range(12):
        a = 2.0 * math.pi * i / 12.0
        K.box(bm, uv, (0.252 + 0.0243 * math.cos(a), 0.0, 0.246 + 0.0243 * math.sin(a)),
              (0.007, 0.004, 0.004), mat=m["steel"], bevel=0.0003, seg=1,
              rot=(a, 0.0, 0.0))
    K.box(bm, uv, (0.2435, 0.0, 0.243), (0.007, 0.050, 0.058),
          mat=m["steel"], bevel=0.0020, seg=2)
    K.torus(bm, uv, (0.2435, -0.030, 0.228), 0.0065, 0.0016,
            mat=m["steel"], axis="Y", major_seg=16, minor_seg=6)
    K.cyl(bm, uv, (0.2435, -0.026, 0.228), 0.0070, 0.005,
          mat=m["accent"], axis="Y", segments=16)
    # Stock adjustment notches under the buffer tube
    for x in (0.285, 0.305, 0.325, 0.345, 0.365, 0.385):
        K.box(bm, uv, (x, 0.0, 0.2280), (0.0060, 0.014, 0.0022),
              mat=m["polymer"], bevel=0.0003, seg=1)

    # --- Machined side panels and markings --------------------------------
    # Left-side recessed panel (the hero camera sees this face).
    K.box(bm, uv, (0.100, -0.0221, 0.2565), (0.112, 0.0006, 0.0105),
          mat=m["polymer"], bevel=0.0004, seg=1)
    for z in (0.2515, 0.2615):
        K.box(bm, uv, (0.100, -0.0226, z), (0.096, 0.0005, 0.0012),
              mat=m["steel"], bevel=0.0002, seg=1)
    # Mirrored roll-mark plate and a small accent chevron.
    K.box(bm, uv, (0.178, -0.0222, 0.2470), (0.028, 0.0010, 0.0100),
          mat=m["steel"], bevel=0.0005, seg=1)
    K.box(bm, uv, (0.170, -0.0230, 0.2470), (0.0070, 0.0006, 0.0032),
          mat=m["accent"], bevel=0.0002, seg=1)
    K.box(bm, uv, (0.180, -0.0230, 0.2470), (0.0070, 0.0006, 0.0032),
          mat=m["accent"], bevel=0.0002, seg=1)
    # Right-side rear panel, clear of the ejection port.
    K.box(bm, uv, (0.190, 0.0221, 0.2560), (0.040, 0.0006, 0.0090),
          mat=m["polymer"], bevel=0.0004, seg=1)
    K.box(bm, uv, (0.190, 0.0226, 0.2560), (0.030, 0.0005, 0.0014),
          mat=m["accent"], bevel=0.0002, seg=1)
    # QD sling socket on the right side of the buffer tower.
    K.cyl(bm, uv, (0.2435, 0.0260, 0.2280), 0.0070, 0.0050,
          mat=m["steel"], axis="Y", segments=16)
    K.cyl(bm, uv, (0.2435, 0.0285, 0.2280), 0.0040, 0.0020,
          mat=m["polymer"], axis="Y", segments=12)

    # --- Small receiver hardware -----------------------------------------
    K.screw(bm, uv, (-0.010, 0.0234, 0.2240), mat=m["steel"], axis="Y",
            radius=0.0022, depth=0.0014)
    K.screw(bm, uv, (0.210, 0.0234, 0.2620), mat=m["steel"], axis="Y",
            radius=0.0022, depth=0.0014)
    K.screw(bm, uv, (-0.010, -0.0234, 0.2240), mat=m["steel"], axis="Y",
            radius=0.0022, depth=0.0014)
    K.screw(bm, uv, (0.210, -0.0234, 0.2620), mat=m["steel"], axis="Y",
            radius=0.0022, depth=0.0014)

    return [K.finalize("VK7_Upper", bm, collection, mats, sharp_deg=34.0)]
