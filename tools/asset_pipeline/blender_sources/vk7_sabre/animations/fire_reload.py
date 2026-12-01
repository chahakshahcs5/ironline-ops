"""VK-7 Clip 02: Three-round burst, empty-mag reload and bolt release."""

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
        mag = rig_obj.pose.bones["mag_release"]

        # Three sharp shots, with a visible carrier cycle and muzzle climb.
        burst = 0.0
        bolt_cycle = 0.0
        if t < 0.34:
            local = t / 0.34
            shot = math.sin(local * math.pi * 3.0) ** 4
            burst = shot
            bolt_cycle = max(0.0, math.sin(local * math.pi * 3.0 + 0.35)) ** 6
        body.rotation_euler = (
            math.radians(2.5 * burst),
            math.radians(3.8 * burst),
            math.radians(-3.2 * burst),
        )
        body.location = (0.0, 0.0, -0.006 * burst)
        bolt.location = (0.0, -0.042 * bolt_cycle, 0.0)
        trigger.rotation_euler = (
            0.0, 0.0,
            math.radians(16.0 * max(0.0, math.sin(t / 0.34 * math.pi * 3.0))) if t < 0.34 else 0.0,
        )

        # Reload: tip the weapon, drop the magazine, insert a fresh one.
        reload_present = _phase(t, 0.34, 0.46) * (1.0 - _phase(t, 0.76, 0.94))
        body.rotation_euler = (
            body.rotation_euler[0] + math.radians(3.0 * reload_present),
            body.rotation_euler[1] + math.radians(10.0 * reload_present),
            body.rotation_euler[2] + math.radians(-8.0 * reload_present),
        )
        mag_drop = _phase(t, 0.40, 0.50) * (1.0 - _phase(t, 0.60, 0.70))
        mag.location = (0.0, 0.150 * mag_drop, 0.0)
        mag.rotation_euler = (0.0, math.radians(-9.0 * mag_drop), 0.0)

        # Lock the bolt back, then release it with the charging handle.
        bolt_back = _phase(t, 0.34, 0.38) * (1.0 - _phase(t, 0.78, 0.84))
        charge_pull = _phase(t, 0.78, 0.81) * (1.0 - _phase(t, 0.83, 0.90))
        bolt.location = (0.0, -0.040 * max(bolt_back, charge_pull), 0.0)
        charge.location = (0.0, -0.040 * charge_pull, 0.0)

        # Selector stays on fire; stock stays deployed.
        key_pose_bones(rig_obj, names, f, loc=True, rot_euler=True)
    return act
