"""VK-7 mechanical weapon rig builder."""

from kits.rig_templates import add_bone, add_mechanical_joint


def build_rig(arm_obj, edit_bones, ctx):
    root = add_bone(
        edit_bones, "root", (0.0, 0.0, 0.0), (0.0, -0.20, 0.0),
        deform=False, roll_target=(0.0, 0.0, 1.0),
    )
    body = add_mechanical_joint(
        edit_bones, "weapon_body", (0.0, 0.0, 0.220), (-1.0, 0.0, 0.0),
        length=0.30, parent=root,
    )
    add_mechanical_joint(
        edit_bones, "bolt_slide", (0.020, 0.0, 0.247), (-1.0, 0.0, 0.0),
        length=0.10, parent=body,
    )
    add_mechanical_joint(
        edit_bones, "charge_handle", (0.235, 0.0, 0.270), (-1.0, 0.0, 0.0),
        length=0.07, parent=body,
    )
    add_mechanical_joint(
        edit_bones, "trigger_pull", (0.108, 0.0, 0.190), (0.0, 0.0, -1.0),
        length=0.040, parent=body,
    )
    add_mechanical_joint(
        edit_bones, "mag_release", (-0.005, 0.0, 0.200), (0.0, 0.0, -1.0),
        length=0.120, parent=body,
    )
    add_mechanical_joint(
        edit_bones, "stock_slide", (0.300, 0.0, 0.242), (1.0, 0.0, 0.0),
        length=0.120, parent=body,
    )
    add_mechanical_joint(
        edit_bones, "safety_selector", (0.155, 0.0, 0.192), (0.0, 1.0, 0.0),
        length=0.040, parent=body,
    )
    add_mechanical_joint(
        edit_bones, "magnifier_flip", (0.172, 0.031, 0.302), (0.0, 0.0, 1.0),
        length=0.040, parent=body,
    )
