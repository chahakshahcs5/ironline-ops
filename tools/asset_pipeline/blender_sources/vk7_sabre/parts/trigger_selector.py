"""VK-7 Part 09: Two-stage trigger blade, pins and ambidextrous safety selector."""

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

    # --- Trigger ----------------------------------------------------------
    mats_t, mt = K.materials_for("steel", "polymer", "accent")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    K.box(bm, uv, (0.1075, 0.0, 0.1825), (0.0070, 0.0100, 0.0150),
          mat=mt["steel"], bevel=0.0010, seg=2,
          rot=(0.0, math.radians(-8.0), 0.0))
    K.box(bm, uv, (0.1110, 0.0, 0.1675), (0.0065, 0.0090, 0.0170),
          mat=mt["steel"], bevel=0.0010, seg=2,
          rot=(0.0, math.radians(-17.0), 0.0))
    K.box(bm, uv, (0.1040, 0.0, 0.1690), (0.0022, 0.0048, 0.0120),
          mat=mt["polymer"], bevel=0.0006, seg=1,
          rot=(0.0, math.radians(-13.0), 0.0))
    K.cyl(bm, uv, (0.1080, 0.0, 0.1885), 0.0030, 0.018,
          mat=mt["steel"], axis="Y", segments=14)
    K.cyl(bm, uv, (0.1090, 0.0, 0.1710), 0.0020, 0.012,
          mat=mt["steel"], axis="Y", segments=12)

    objects.append(K.finalize("VK7_Trigger", bm, collection, mats_t, sharp_deg=36.0))

    # --- Ambidextrous safety selector ------------------------------------
    mats_s, ms = K.materials_for("steel", "accent", "polymer")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.verify()

    K.cyl(bm, uv, (0.155, 0.0, 0.1920), 0.0062, 0.056,
          mat=ms["steel"], axis="Y", segments=24)
    for sy, sign in ((0.0310, 1.0), (-0.0310, -1.0)):
        K.box(bm, uv, (0.1550, sy, 0.1920), (0.030, 0.0042, 0.0085),
              mat=ms["accent"], bevel=0.0012, seg=1,
              rot=(0.0, 0.0, math.radians(-16.0 * sign)))
        K.cyl(bm, uv, (0.1690, sy * 1.06, 0.1920), 0.0046, 0.0046,
              mat=ms["accent"], axis="Y", segments=16)
        K.box(bm, uv, (0.1410, sy * 1.02, 0.1920), (0.0140, 0.0030, 0.0050),
              mat=ms["polymer"], bevel=0.0005, seg=1,
              rot=(0.0, 0.0, math.radians(-16.0 * sign)))
    K.cyl(bm, uv, (0.155, 0.0330, 0.1920), 0.0030, 0.0030,
          mat=ms["steel"], axis="Y", segments=12)
    K.cyl(bm, uv, (0.155, -0.0330, 0.1920), 0.0030, 0.0030,
          mat=ms["steel"], axis="Y", segments=12)

    objects.append(K.finalize("VK7_Selector", bm, collection, mats_s, sharp_deg=36.0))
    return objects
