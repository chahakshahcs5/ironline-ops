"""VK-7 Clip 01: Showcase presentation with functional controls (selector, magnifier, stock, charging handle)."""

import math
import os
import sys

from kits.anim_helpers import get_or_create_action, key_pose_bones, reset_pose

_ASSET_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if _ASSET_DIR not in sys.path:
    sys.path.insert(0, _ASSET_DIR)


def _smooth(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def _phase(t: float, start: float, end: float) -> float:
    return _smooth((t - start) / max(1e-6, end - start))


def _pulse(t: float, start: float, end: float) -> float:
    x = max(0.0, min(1.0, (t - start) / max(1e-6, end - start)))
    return math.sin(x * math.pi)


def build_action(rig_obj, clip_cfg: dict, ctx):
    act = get_or_create_action(rig_obj, clip_cfg["name"])
    f_start, f_end = int(clip_cfg["start"]), int(clip_cfg["end"])
    step = int(clip_cfg.get("step", 2))
    span = max(1, f_end - f_start)
    names = [
        "weapon_body", "bolt_slide", "charge_handle", "trigger_pull",
        "mag_release", "stock_slide", "safety_selector", "magnifier_flip",
    ]

    for f in range(f_start, f_end + 1, step):
        t = (f - f_start) / float(span)
        reset_pose(rig_obj)
        body = rig_obj.pose.bones["weapon_body"]
        bolt = rig_obj.pose.bones["bolt_slide"]
        charge = rig_obj.pose.bones["charge_handle"]
        trigger = rig_obj.pose.bones["trigger_pull"]
        stock = rig_obj.pose.bones["stock_slide"]
        selector = rig_obj.pose.bones["safety_selector"]
        magnifier = rig_obj.pose.bones["magnifier_flip"]

        # Presentation tilt: roll the weapon toward the hero camera, then relax.
        present = _phase(t, 0.0, 0.16) * (1.0 - _phase(t, 0.88, 1.0))
        body.rotation_euler = (
            math.radians(4.0 * present),
            math.radians(14.0 * present),
            math.radians(5.0 * present),
        )
        body.location = (0.0, 0.006 * math.sin(t * math.pi * 2.0) * present, 0.0)

        # Ambidextrous safety: fire -> safe -> fire.
        selector.rotation_euler = (
            0.0,
            math.radians(88.0 * _pulse(t, 0.18, 0.34)),
            0.0,
        )

        # Flip-to-side magnifier: swing out, hold, swing back.
        magnifier.rotation_euler = (
            0.0,
            math.radians(96.0 * _phase(t, 0.36, 0.46) * (1.0 - _phase(t, 0.58, 0.68))),
            0.0,
        )

        # Collapsible stock: retract one notch and extend again.
        stock.location = (
            0.0,
            -0.030 * _pulse(t, 0.62, 0.76),
            0.0,
        )

        # Charging handle + bolt: pull to the rear and release.
        charge_pull = _pulse(t, 0.74, 0.86)
        charge.location = (0.0, -0.038 * charge_pull, 0.0)
        bolt.location = (0.0, -0.034 * charge_pull, 0.0)

        # A quick trigger press at the end of the function check.
        trigger.rotation_euler = (
            0.0,
            0.0,
            math.radians(13.0 * _pulse(t, 0.86, 0.94)),
        )

        key_pose_bones(rig_obj, names, f, loc=True, rot_euler=True)
    return act
