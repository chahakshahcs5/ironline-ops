"""Generates AAA multi-part PBR GLB weapons, attachments, throwables, pickables, and FPS tactical arms."""
import math
import os
import numpy as np
from PIL import Image, ImageDraw
from gltf_pbr_builder import MeshBuilder, make_weapon_pbr_set, tileable_fbm, height_to_normal_pil


def build_tex_mats():
    """Shared material specs: 0=parkerized, 1=blued_steel, 2=polymer, 3=chrome_bolt, 4=fde_tan, 5=od_green, 6=walnut, 7=brass, 8=optic_glass, 9=tritium_green, 10=red_emissive."""
    styles = [
        ("ParkerizedSteel", "parkerized", 1.0, 1.0, None),
        ("BluedSteel", "blued_steel", 1.0, 1.0, None),
        ("TacticalPolymer", "polymer", 1.0, 1.0, None),
        ("ChromeBolt", "chrome_bolt", 1.0, 1.0, None),
        ("FdeCerakote", "fde_tan", 1.0, 1.0, None),
        ("OdGreen", "od_green", 1.0, 1.0, None),
        ("WalnutWood", "walnut", 1.0, 1.0, None),
        ("CartridgeBrass", "brass", 1.0, 1.0, None),
        ("CoatedOpticGlass", "optic_glass", 1.0, 1.0, [0.06, 0.14, 0.25]),
    ]
    mats = []
    for i, (name, st, mf, rf, em) in enumerate(styles):
        bc, arm, nrm = make_weapon_pbr_set(st, size=256, seed=101 + i * 17)
        m = {
            "name": name, "metallicFactor": mf, "roughnessFactor": rf,
            "baseColorTex": bc, "armTex": arm, "normalTex": nrm,
        }
        if em is not None:
            m["emissiveFactor"] = em
        mats.append(m)
    # 9: Tritium green front/rear sight dots
    mats.append({
        "name": "TritiumGreen", "baseColorFactor": [0.15, 0.95, 0.35, 1.0],
        "metallicFactor": 0.1, "roughnessFactor": 0.25, "emissiveFactor": [0.35, 2.2, 0.65],
    })
    # 10: Red emissive laser/reticle/LED
    mats.append({
        "name": "TacticalRedLed", "baseColorFactor": [0.95, 0.12, 0.08, 1.0],
        "metallicFactor": 0.1, "roughnessFactor": 0.20, "emissiveFactor": [2.4, 0.28, 0.12],
    })
    # 11: Yellow/hazard paint
    mats.append({
        "name": "OrdnanceYellow", "baseColorFactor": [0.88, 0.72, 0.14, 1.0],
        "metallicFactor": 0.15, "roughnessFactor": 0.52,
    })
    # 12: Incendiary copper/crimson band
    mats.append({
        "name": "IncendiaryCopper", "baseColorFactor": [0.76, 0.24, 0.12, 1.0],
        "metallicFactor": 0.65, "roughnessFactor": 0.34, "emissiveFactor": [0.45, 0.08, 0.02],
    })
    return mats


def add_curved_mag(mb, x0, y0, count=7, step_x=0.014, step_y=-0.022, curve=0.0045, w=0.056, t=0.022, mat=1):
    """Builds a sleek continuous curved banana magazine loft + tactical floorplate bumper."""
    spine = [(x0 + i * step_x + curve * (i * i), y0 + i * step_y) for i in range(count + 1)]
    mb.add_curved_mag_loft(spine, width_x=w, thick_z=t, mat=mat, uv_scale=10.0)
    xb, yb = spine[-1]
    prev_x, prev_y = spine[-2]
    tilt = math.atan2(yb - prev_y, xb - prev_x) + math.pi * 0.5
    mb.add_chamfer_box((xb, yb, 0.0), (w * 1.12, 0.014, t * 1.22), bevel=0.002, mat=2, rot_xyz=(0.0, 0.0, tilt))


def add_pistol_grip(mb, x0=-0.03, y0=-0.035, angle=-0.34, length=0.105, w=0.038, t=0.028, mat=2):
    """Ergonomic textured tactical pistol grip with beavertail & finger swell."""
    cx = x0 - math.sin(-angle) * (length * 0.5)
    cy = y0 - math.cos(-angle) * (length * 0.5)
    mb.add_chamfer_box((cx, cy, 0.0), (w, length, t), bevel=0.005, mat=mat, rot_xyz=(0.0, 0.0, angle))
    mb.add_chamfer_box((cx - 0.003, cy - length * 0.48, 0.0), (w * 1.12, 0.012, t * 1.12), bevel=0.002, mat=0, rot_xyz=(0.0, 0.0, angle))
    # Trigger guard + curved shoe
    mb.add_chamfer_box((x0 + 0.044, y0 + 0.016, 0.0), (0.042, 0.005, 0.010), bevel=0.001, mat=mat)
    mb.add_chamfer_box((x0 + 0.064, y0 + 0.028, 0.0), (0.005, 0.028, 0.010), bevel=0.001, mat=mat)
    mb.add_chamfer_box((x0 + 0.042, y0 + 0.030, 0.0), (0.004, 0.020, 0.005), bevel=0.001, mat=3, rot_xyz=(0.0, 0.0, 0.28))


def add_iron_sights(mb, x_rear, x_front, y_top, post_h=0.018):
    """Crisp 3-dot tritium iron sights centered cleanly at Z=0 for clear ADS sight picture."""
    # Rear aperture / U-notch wings
    mb.add_chamfer_box((x_rear, y_top + post_h * 0.42, 0.0), (0.024, post_h * 0.55, 0.024), bevel=0.0012, mat=0)
    mb.add_chamfer_box((x_rear, y_top + post_h * 0.85, -0.0085), (0.016, post_h * 0.58, 0.0065), bevel=0.0008, mat=0)
    mb.add_chamfer_box((x_rear, y_top + post_h * 0.85, 0.0085), (0.016, post_h * 0.58, 0.0065), bevel=0.0008, mat=0)
    # Glowing green rear flanking tritium dots
    mb.add_cylinder((x_rear - 0.008, y_top + post_h * 0.90, -0.0082), (x_rear - 0.006, y_top + post_h * 0.90, -0.0082), 0.0016, segs=8, mat=9)
    mb.add_cylinder((x_rear - 0.008, y_top + post_h * 0.90, 0.0082), (x_rear - 0.006, y_top + post_h * 0.90, 0.0082), 0.0016, segs=8, mat=9)
    # Front sight tower + center glowing tritium blade
    mb.add_chamfer_box((x_front, y_top + post_h * 0.42, 0.0), (0.018, post_h * 0.72, 0.018), bevel=0.0012, mat=0)
    mb.add_chamfer_box((x_front, y_top + post_h * 0.95, 0.0), (0.008, post_h * 0.50, 0.0036), bevel=0.0006, mat=0)
    mb.add_cylinder((x_front - 0.0045, y_top + post_h * 1.04, 0.0), (x_front + 0.001, y_top + post_h * 1.04, 0.0), 0.0018, segs=10, mat=9)


def build_ar_m4(mats):
    mb = MeshBuilder()
    # Forged upper & lower receiver
    mb.add_chamfer_box((0.02, 0.010, 0.0), (0.21, 0.044, 0.036), bevel=0.004, mat=0)
    mb.add_chamfer_box((0.02, 0.042, 0.0), (0.22, 0.034, 0.034), bevel=0.005, mat=0)
    # Brass deflector + forward assist + chrome bolt carrier port
    mb.add_chamfer_box((0.01, 0.038, 0.019), (0.068, 0.020, 0.008), bevel=0.0015, mat=3)
    mb.add_chamfer_box((-0.035, 0.040, 0.021), (0.022, 0.018, 0.014), bevel=0.002, mat=0)
    # Charging handle T-latch
    mb.add_chamfer_box((-0.098, 0.052, 0.0), (0.022, 0.012, 0.042), bevel=0.002, mat=1)
    # Top Picatinny rail across receiver & quad rail
    mb.add_picatinny_rail(-0.08, 0.34, 0.059, width=0.022, height=0.008, pitch=0.013, mat=0)
    # Free-float M-LOK / Quad handguard + rail covers
    mb.add_chamfer_box((0.23, 0.036, 0.0), (0.22, 0.044, 0.042), bevel=0.006, mat=0)
    for k in range(5):
        vx = 0.14 + k * 0.038
        mb.add_chamfer_box((vx, 0.036, 0.0), (0.016, 0.036, 0.046), bevel=0.001, mat=2)
    # Barrel, gas block, 3-prong flash hider
    mb.add_cylinder((0.33, 0.038, 0.0), (0.48, 0.038, 0.0), 0.010, segs=18, mat=1)
    mb.add_chamfer_box((0.35, 0.046, 0.0), (0.026, 0.034, 0.022), bevel=0.003, mat=0)
    mb.add_cylinder((0.48, 0.038, 0.0), (0.525, 0.038, 0.0), 0.0125, 0.0115, segs=16, mat=1)
    # Magwell + 30rd curved STANAG magazine
    mb.add_chamfer_box((0.068, -0.022, 0.0), (0.064, 0.036, 0.032), bevel=0.0025, mat=0)
    add_curved_mag(mb, 0.068, -0.045, count=6, step_x=0.005, step_y=-0.022, curve=0.0022, w=0.056, t=0.022, mat=1)
    add_pistol_grip(mb, -0.030, -0.012, angle=-0.32, mat=2)
    # Buffer tube + collapsible SOPMOD Crane stock
    mb.add_cylinder((-0.09, 0.036, 0.0), (-0.27, 0.036, 0.0), 0.016, segs=16, mat=0)
    mb.add_chamfer_box((-0.24, 0.010, 0.0), (0.15, 0.105, 0.042), bevel=0.008, mat=2)
    mb.add_chamfer_box((-0.312, 0.002, 0.0), (0.016, 0.118, 0.040), bevel=0.003, mat=2)
    add_iron_sights(mb, -0.065, 0.325, 0.066, post_h=0.018)
    return mb.export_glb("assets/models/weapons/assaultrifle-1.glb", mats, "M4A1_SOPMOD")


def build_ar_scar(mats):
    mb = MeshBuilder()
    # Monolithic FDE extruded upper receiver
    mb.add_chamfer_box((0.07, 0.042, 0.0), (0.42, 0.050, 0.042), bevel=0.006, mat=4)
    mb.add_chamfer_box((0.02, 0.006, 0.0), (0.23, 0.040, 0.036), bevel=0.004, mat=4)
    mb.add_picatinny_rail(-0.12, 0.27, 0.067, width=0.022, height=0.008, pitch=0.013, mat=0)
    # Reciprocating steel charging handle + chrome bolt
    mb.add_chamfer_box((0.04, 0.044, 0.018), (0.072, 0.018, 0.010), bevel=0.001, mat=3)
    mb.add_cylinder((0.12, 0.046, 0.020), (0.12, 0.046, 0.038), 0.0055, segs=12, mat=0)
    # Fluted heavy .308 barrel + PWS muzzle brake
    mb.add_cylinder((0.28, 0.040, 0.0), (0.49, 0.040, 0.0), 0.012, 0.0105, segs=18, mat=1)
    mb.add_chamfer_box((0.505, 0.040, 0.0), (0.042, 0.024, 0.024), bevel=0.003, mat=1)
    # 20rd straight heavy mag + FDE basepad
    mb.add_chamfer_box((0.072, -0.018, 0.0), (0.074, 0.038, 0.034), bevel=0.003, mat=4)
    add_curved_mag(mb, 0.072, -0.042, count=5, step_x=0.001, step_y=-0.023, curve=0.0, w=0.068, t=0.024, mat=4)
    add_pistol_grip(mb, -0.032, -0.012, angle=-0.30, mat=2)
    # Iconic UGG-boot FDE folding stock with raised cheek piece
    mb.add_chamfer_box((-0.16, 0.032, 0.0), (0.13, 0.056, 0.038), bevel=0.006, mat=4)
    mb.add_chamfer_box((-0.26, 0.008, 0.0), (0.14, 0.110, 0.040), bevel=0.007, mat=4)
    mb.add_chamfer_box((-0.21, 0.060, 0.0), (0.11, 0.018, 0.034), bevel=0.003, mat=2)
    add_iron_sights(mb, -0.10, 0.255, 0.074, post_h=0.018)
    return mb.export_glb("assets/models/weapons/assaultrifle-2.glb", mats, "SCAR_H_CQC")


def build_smg_mp5(mats):
    mb = MeshBuilder()
    # Stamped steel upper tube + cocking tube above barrel
    mb.add_cylinder((-0.11, 0.034, 0.0), (0.17, 0.034, 0.0), 0.018, segs=20, mat=0)
    mb.add_cylinder((-0.02, 0.058, 0.0), (0.24, 0.058, 0.0), 0.013, segs=18, mat=0)
    # Angled cocking lever handle on left side
    mb.add_cylinder((0.20, 0.058, -0.012), (0.19, 0.072, -0.034), 0.005, segs=10, mat=2)
    # Navy polymer SEF lower receiver
    mb.add_chamfer_box((-0.01, 0.006, 0.0), (0.17, 0.036, 0.032), bevel=0.004, mat=2)
    # Low-profile claw mount rail
    mb.add_picatinny_rail(-0.07, 0.08, 0.068, width=0.021, height=0.007, pitch=0.013, mat=0)
    # Tropical polymer forend handguard
    mb.add_chamfer_box((0.15, 0.028, 0.0), (0.145, 0.044, 0.038), bevel=0.010, mat=2)
    # Fluted tri-lug 9mm barrel
    mb.add_cylinder((0.22, 0.034, 0.0), (0.31, 0.034, 0.0), 0.0095, segs=16, mat=1)
    # Iconic curved 30rd steel MP5 banana mag
    add_curved_mag(mb, 0.058, -0.028, count=7, step_x=0.008, step_y=-0.021, curve=0.0028, w=0.034, t=0.020, mat=1)
    add_pistol_grip(mb, -0.036, -0.010, angle=-0.34, length=0.10, mat=2)
    # Telescoping twin-rail steel buttstock
    mb.add_cylinder((-0.11, 0.032, -0.018), (-0.29, 0.032, -0.018), 0.0045, segs=10, mat=0)
    mb.add_cylinder((-0.11, 0.032, 0.018), (-0.29, 0.032, 0.018), 0.0045, segs=10, mat=0)
    mb.add_chamfer_box((-0.295, 0.008, 0.0), (0.020, 0.105, 0.038), bevel=0.004, mat=2)
    # Classic MP5 rotary drum rear sight + hooded front ring sight!
    mb.add_cylinder((-0.078, 0.076, 0.0), (-0.078, 0.092, 0.0), 0.010, segs=14, mat=0)
    mb.add_cylinder((-0.086, 0.086, -0.006), (-0.080, 0.086, -0.006), 0.0014, segs=8, mat=9)
    mb.add_cylinder((-0.086, 0.086, 0.006), (-0.080, 0.086, 0.006), 0.0014, segs=8, mat=9)
    mb.add_cylinder((0.242, 0.076, 0.0), (0.262, 0.076, 0.0), 0.012, segs=16, mat=0)
    mb.add_chamfer_box((0.252, 0.082, 0.0), (0.006, 0.014, 0.003), bevel=0.0005, mat=9)
    return mb.export_glb("assets/models/weapons/submachinegun-1.glb", mats, "MP5A3_Tactical")


def build_smg_ump_silenced(mats):
    mb = MeshBuilder()
    # Chunky polymer UMP/Vector-inspired PDW chassis + integral suppressed shroud
    mb.add_chamfer_box((0.03, 0.026, 0.0), (0.27, 0.062, 0.036), bevel=0.005, mat=2)
    mb.add_picatinny_rail(-0.08, 0.15, 0.056, width=0.022, height=0.008, pitch=0.013, mat=0)
    # Knurled matte suppressor integrated forward
    mb.add_cylinder((0.16, 0.032, 0.0), (0.37, 0.032, 0.0), 0.020, segs=22, mat=0)
    mb.add_cylinder((0.16, 0.032, 0.0), (0.19, 0.032, 0.0), 0.022, segs=18, mat=1)
    # Straight stick 32rd SMG magazine + molded handstop
    mb.add_chamfer_box((0.065, -0.068, 0.0), (0.034, 0.155, 0.022), bevel=0.0025, mat=2, rot_xyz=(0.0, 0.0, -0.10))
    mb.add_chamfer_box((0.135, -0.016, 0.0), (0.024, 0.036, 0.026), bevel=0.004, mat=2)
    add_pistol_grip(mb, -0.032, -0.010, angle=-0.30, length=0.10, mat=2)
    # Folding skeleton stock
    mb.add_chamfer_box((-0.18, 0.036, 0.0), (0.15, 0.014, 0.016), bevel=0.002, mat=0)
    mb.add_chamfer_box((-0.18, -0.002, 0.0), (0.15, 0.014, 0.016), bevel=0.002, mat=0, rot_xyz=(0.0, 0.0, -0.25))
    mb.add_chamfer_box((-0.26, 0.014, 0.0), (0.018, 0.095, 0.032), bevel=0.004, mat=2)
    add_iron_sights(mb, -0.072, 0.142, 0.064, post_h=0.017)
    return mb.export_glb("assets/models/weapons/submachinegun-2.glb", mats, "PDW9_Suppressed")


def build_smg_p90(mats):
    mb = MeshBuilder()
    # Futuristic P90 thumbhole bullpup frame + horizontal 50rd top mag with brass rounds!
    mb.add_chamfer_box((-0.07, 0.012, 0.0), (0.36, 0.072, 0.044), bevel=0.010, mat=2)
    mb.add_chamfer_box((-0.19, -0.010, 0.0), (0.13, 0.115, 0.044), bevel=0.008, mat=2)
    mb.add_chamfer_box((0.02, -0.032, 0.0), (0.16, 0.048, 0.036), bevel=0.007, mat=2)
    # Horizontal top magazine housing with visible stacked brass cartridges!
    mb.add_chamfer_box((0.01, 0.056, 0.0), (0.24, 0.026, 0.042), bevel=0.004, mat=5)
    for k in range(10):
        bx = -0.09 + k * 0.019
        mb.add_cylinder((bx, 0.056, -0.014), (bx, 0.056, 0.014), 0.0042, segs=8, mat=7)
    # Elevated optic bridge receiver
    mb.add_chamfer_box((0.15, 0.068, 0.0), (0.095, 0.042, 0.032), bevel=0.004, mat=0)
    mb.add_picatinny_rail(0.11, 0.195, 0.088, width=0.022, height=0.008, pitch=0.013, mat=0)
    # Short P90 barrel & ported compensator
    mb.add_cylinder((0.16, 0.034, 0.0), (0.255, 0.034, 0.0), 0.012, segs=16, mat=1)
    mb.add_cylinder((0.255, 0.034, 0.0), (0.280, 0.034, 0.0), 0.014, segs=14, mat=0)
    add_iron_sights(mb, 0.118, 0.188, 0.095, post_h=0.016)
    return mb.export_glb("assets/models/weapons/bullpup-1.glb", mats, "P90_Bullpup")


def build_shotgun_m870(mats):
    mb = MeshBuilder()
    # Steel shotgun receiver + chrome breech bolt + side shell saddle!
    mb.add_chamfer_box((0.02, 0.018, 0.0), (0.195, 0.054, 0.038), bevel=0.004, mat=0)
    mb.add_chamfer_box((0.03, 0.026, 0.018), (0.062, 0.020, 0.006), bevel=0.001, mat=3)
    # Side saddle holding 5 12-gauge shells (crimson hull + brass base)
    for i in range(5):
        sx = -0.04 + i * 0.022
        mb.add_cylinder((sx, 0.012, -0.022), (sx, 0.038, -0.022), 0.0068, segs=10, mat=10)
        mb.add_cylinder((sx, 0.004, -0.022), (sx, 0.013, -0.022), 0.0072, segs=10, mat=7)
    # Heavy 12ga barrel + tubular magazine underneath + barrel clamp
    mb.add_cylinder((0.11, 0.034, 0.0), (0.58, 0.034, 0.0), 0.0125, segs=20, mat=1)
    mb.add_cylinder((0.11, 0.006, 0.0), (0.54, 0.006, 0.0), 0.0115, segs=18, mat=0)
    mb.add_chamfer_box((0.50, 0.020, 0.0), (0.022, 0.042, 0.028), bevel=0.002, mat=0)
    # Ribbed pump action forend
    mb.add_cylinder((0.16, 0.006, 0.0), (0.36, 0.006, 0.0), 0.024, segs=18, mat=2)
    for r in range(8):
        rx = 0.175 + r * 0.022
        mb.add_cylinder((rx, 0.006, 0.0), (rx + 0.010, 0.006, 0.0), 0.0265, segs=18, mat=2)
    mb.add_picatinny_rail(-0.06, 0.10, 0.045, width=0.021, height=0.007, pitch=0.013, mat=0)
    add_pistol_grip(mb, -0.042, -0.006, angle=-0.38, mat=2)
    # Tactical stock
    mb.add_chamfer_box((-0.18, 0.002, 0.0), (0.20, 0.095, 0.038), bevel=0.009, mat=2, rot_xyz=(0.0, 0.0, 0.12))
    add_iron_sights(mb, -0.055, 0.56, 0.051, post_h=0.016)
    return mb.export_glb("assets/models/weapons/shotgun-1.glb", mats, "M870_Tactical")


def build_shotgun_breacher(mats):
    mb = MeshBuilder()
    mb.add_chamfer_box((0.02, 0.018, 0.0), (0.17, 0.052, 0.036), bevel=0.004, mat=1)
    mb.add_cylinder((0.10, 0.034, 0.0), (0.33, 0.034, 0.0), 0.013, segs=18, mat=0)
    mb.add_cylinder((0.10, 0.006, 0.0), (0.31, 0.006, 0.0), 0.012, segs=16, mat=0)
    # Aggressive toothed breacher standoff choke
    mb.add_cylinder((0.33, 0.034, 0.0), (0.365, 0.034, 0.0), 0.016, segs=16, mat=3)
    mb.add_cylinder((0.14, 0.006, 0.0), (0.28, 0.006, 0.0), 0.023, segs=16, mat=2)
    mb.add_picatinny_rail(-0.05, 0.085, 0.044, width=0.021, height=0.007, pitch=0.013, mat=0)
    add_pistol_grip(mb, -0.082, -0.002, angle=-0.46, length=0.11, mat=6)
    add_iron_sights(mb, -0.048, 0.315, 0.050, post_h=0.015)
    return mb.export_glb("assets/models/weapons/shotgun-sawedoff.glb", mats, "Breacher_Shorty")


def build_sniper_dmr(mats):
    mb = MeshBuilder()
    # MK14 EBR billet aluminum chassis + ventilated handguard
    mb.add_chamfer_box((0.06, 0.016, 0.0), (0.42, 0.052, 0.040), bevel=0.005, mat=0)
    mb.add_chamfer_box((0.02, 0.038, 0.0), (0.18, 0.026, 0.034), bevel=0.003, mat=3)
    mb.add_picatinny_rail(-0.06, 0.27, 0.050, width=0.022, height=0.008, pitch=0.013, mat=0)
    # Long fluted stainless match barrel + Vortex flash suppressor
    mb.add_cylinder((0.27, 0.030, 0.0), (0.64, 0.030, 0.0), 0.0125, 0.0105, segs=20, mat=1)
    mb.add_cylinder((0.64, 0.030, 0.0), (0.685, 0.030, 0.0), 0.014, segs=16, mat=0)
    # Folded bipod legs forward under forearm
    mb.add_cylinder((0.28, -0.016, -0.018), (0.42, -0.024, -0.022), 0.007, segs=10, mat=0)
    mb.add_cylinder((0.28, -0.016, 0.018), (0.42, -0.024, 0.022), 0.007, segs=10, mat=0)
    add_curved_mag(mb, 0.068, -0.024, count=5, step_x=0.002, step_y=-0.022, curve=0.001, w=0.072, t=0.024, mat=1)
    add_pistol_grip(mb, -0.05, -0.006, angle=-0.30, mat=2)
    # Dual-rod EBR telescoping chassis stock + adjustable cheek rest
    mb.add_cylinder((-0.14, 0.028, -0.018), (-0.33, 0.028, -0.018), 0.0055, segs=10, mat=3)
    mb.add_cylinder((-0.14, 0.028, 0.018), (-0.33, 0.028, 0.018), 0.0055, segs=10, mat=3)
    mb.add_chamfer_box((-0.24, 0.048, 0.0), (0.12, 0.024, 0.038), bevel=0.005, mat=2)
    mb.add_chamfer_box((-0.34, 0.002, 0.0), (0.028, 0.115, 0.040), bevel=0.004, mat=2)
    add_iron_sights(mb, -0.055, 0.61, 0.058, post_h=0.017)
    return mb.export_glb("assets/models/weapons/sniperrifle-2.glb", mats, "MK14_EBR")


def build_lmg_m249(mats):
    mb = MeshBuilder()
    # Heavy stamped LMG receiver + top feed tray cover
    mb.add_chamfer_box((0.02, 0.026, 0.0), (0.29, 0.078, 0.056), bevel=0.005, mat=0)
    mb.add_chamfer_box((0.01, 0.068, 0.0), (0.19, 0.018, 0.048), bevel=0.003, mat=1)
    mb.add_picatinny_rail(-0.08, 0.10, 0.076, width=0.022, height=0.008, pitch=0.013, mat=0)
    # 200-round OD Green polymer ammo drum box underneath + linked brass cartridge belt!
    mb.add_chamfer_box((0.05, -0.068, -0.010), (0.155, 0.115, 0.095), bevel=0.008, mat=5)
    for i in range(6):
        by = -0.018 + i * 0.011
        bz = -0.040 + i * 0.0025
        mb.add_cylinder((0.035, by, bz), (0.085, by, bz), 0.0045, segs=8, mat=7)
    # Perforated heat-shielded handguard + quick-change heavy barrel + carry handle
    mb.add_chamfer_box((0.24, 0.026, 0.0), (0.18, 0.062, 0.050), bevel=0.006, mat=0)
    mb.add_cylinder((0.33, 0.036, 0.0), (0.59, 0.036, 0.0), 0.013, 0.0115, segs=18, mat=1)
    mb.add_cylinder((0.59, 0.036, 0.0), (0.635, 0.036, 0.0), 0.015, segs=14, mat=0)
    # Carry handle
    mb.add_curved_tube([(0.16, 0.052, -0.01), (0.18, 0.105, -0.03), (0.28, 0.105, -0.03), (0.30, 0.052, -0.01)], 0.006, segs=10, mat=2)
    # Folded heavy bipod
    mb.add_cylinder((0.26, -0.018, -0.026), (0.43, -0.026, -0.028), 0.008, segs=10, mat=0)
    mb.add_cylinder((0.26, -0.018, 0.026), (0.43, -0.026, 0.028), 0.008, segs=10, mat=0)
    add_pistol_grip(mb, -0.075, -0.015, angle=-0.30, mat=2)
    mb.add_chamfer_box((-0.24, 0.014, 0.0), (0.21, 0.105, 0.044), bevel=0.008, mat=2)
    add_iron_sights(mb, -0.072, 0.56, 0.084, post_h=0.018)
    return mb.export_glb("assets/models/weapons/assaultrifle-3.glb", mats, "M249_SAW")


def build_launcher_rpg(mats):
    mb = MeshBuilder()
    # Carl Gustaf M3 / AT4 olive fiberglass recoilless tube with flared venturi exhaust bell & yellow stripes
    mb.add_cylinder((-0.34, 0.04, 0.0), (0.58, 0.04, 0.0), 0.044, segs=26, mat=5)
    mb.add_cylinder((-0.34, 0.04, 0.0), (-0.48, 0.04, 0.0), 0.044, 0.068, segs=26, mat=0)
    mb.add_cylinder((0.55, 0.04, 0.0), (0.61, 0.04, 0.0), 0.052, 0.048, segs=24, mat=2)
    mb.add_cylinder((-0.22, 0.04, 0.0), (-0.18, 0.04, 0.0), 0.047, segs=24, mat=2)
    mb.add_cylinder((0.22, 0.04, 0.0), (0.25, 0.04, 0.0), 0.046, segs=22, mat=11)  # HE ordnance yellow band
    # Shoulder pad + pistol grip + vertical foregrip
    mb.add_chamfer_box((-0.08, -0.010, 0.0), (0.16, 0.022, 0.056), bevel=0.005, mat=2)
    add_pistol_grip(mb, 0.08, 0.0, angle=-0.20, mat=2)
    mb.add_cylinder((0.26, 0.0, 0.0), (0.26, -0.105, 0.0), 0.015, segs=14, mat=2)
    # Offset optical launcher sight bracket on left
    mb.add_chamfer_box((0.12, 0.072, -0.052), (0.14, 0.036, 0.028), bevel=0.003, mat=0)
    mb.add_cylinder((0.06, 0.086, -0.056), (0.18, 0.086, -0.056), 0.016, segs=16, mat=1)
    mb.add_cylinder((0.175, 0.086, -0.056), (0.182, 0.086, -0.056), 0.014, segs=16, mat=8)
    add_iron_sights(mb, 0.02, 0.52, 0.084, post_h=0.020)
    return mb.export_glb("assets/models/weapons/shotgun-2.glb", mats, "M3_MAAWS")


def build_revolver_tac(mats):
    mb = MeshBuilder()
    # Heavy tactical .357 revolver with ventilated rib + fluted 6-shot cylinder + checkered walnut grips!
    mb.add_chamfer_box((0.02, 0.015, 0.0), (0.105, 0.044, 0.028), bevel=0.004, mat=3)
    mb.add_cylinder((0.012, 0.022, 0.0), (0.062, 0.022, 0.0), 0.022, segs=18, mat=0)  # cylinder
    # Visible brass cartridge rims on back of cylinder
    for k in range(6):
        ang = k * math.pi / 3.0
        cz = math.cos(ang) * 0.0125
        cy = 0.022 + math.sin(ang) * 0.0125
        mb.add_cylinder((0.008, cy, cz), (0.013, cy, cz), 0.0048, segs=8, mat=7)
    # Heavy underlugged ventilated barrel
    mb.add_chamfer_box((0.14, 0.030, 0.0), (0.145, 0.032, 0.020), bevel=0.003, mat=3)
    mb.add_cylinder((0.065, 0.036, 0.0), (0.215, 0.036, 0.0), 0.008, segs=14, mat=1)
    mb.add_picatinny_rail(0.065, 0.175, 0.046, width=0.018, height=0.006, pitch=0.013, mat=0)
    add_pistol_grip(mb, -0.028, -0.004, angle=-0.38, length=0.095, w=0.036, t=0.028, mat=6)
    add_iron_sights(mb, -0.015, 0.20, 0.052, post_h=0.014)
    return mb.export_glb("assets/models/weapons/revolver-1.glb", mats, "Magnum_357")


def build_karambit(mats):
    mb = MeshBuilder()
    # Curved claw DLC Karambit blade + index finger ring + G10 grip scales
    spine = [(-0.085, 0.0, 0.0), (-0.035, 0.005, 0.0), (0.015, 0.010, 0.0), (0.055, 0.002, 0.0), (0.088, -0.020, 0.0), (0.112, -0.048, 0.0)]
    rads = [0.012, 0.014, 0.015, 0.012, 0.007, 0.0015]
    # Blade spine + keen steel edge
    for k in range(len(spine) - 1):
        p0, p1 = spine[k], spine[k + 1]
        mat_idx = 2 if k < 2 else 3
        mb.add_chamfer_box(((p0[0] + p1[0]) * 0.5, (p0[1] + p1[1]) * 0.5, 0.0),
                           (math.hypot(p1[0] - p0[0], p1[1] - p0[1]) * 1.15, rads[k] * 1.9, 0.006 if k < 2 else 0.003),
                           bevel=0.0012, mat=mat_idx, rot_xyz=(0.0, 0.0, math.atan2(p1[1] - p0[1], p1[0] - p0[0])))
    # Pommel tactical finger ring
    ring_pts = [(-0.105 + 0.018 * math.cos(a), 0.018 * math.sin(a), 0.0) for a in np.linspace(0, 2 * math.pi, 17)]
    mb.add_curved_tube(ring_pts, 0.0045, segs=8, mat=0, cap0=False, cap1=False)
    return mb.export_glb("assets/models/weapons/bayonet.glb", mats, "Carbon_Karambit")


def build_attachments(mats):
    """Distinct, crisp metric PBR attachments matching Picatinny & barrel threads."""
    # 1. Micro Reflex Red Dot (scope-1.glb)
    mb = MeshBuilder()
    mb.add_chamfer_box((0.0, 0.008, 0.0), (0.058, 0.014, 0.028), bevel=0.002, mat=0)
    mb.add_chamfer_box((0.008, 0.028, -0.014), (0.038, 0.028, 0.0045), bevel=0.001, mat=0)
    mb.add_chamfer_box((0.008, 0.028, 0.014), (0.038, 0.028, 0.0045), bevel=0.001, mat=0)
    mb.add_chamfer_box((0.008, 0.043, 0.0), (0.038, 0.0045, 0.032), bevel=0.001, mat=0)
    mb.add_chamfer_box((0.010, 0.029, 0.0), (0.003, 0.024, 0.022), bevel=0.0005, mat=8)
    mb.add_cylinder((-0.002, 0.029, 0.0), (0.001, 0.029, 0.0), 0.0018, segs=8, mat=10)
    mb.export_glb("assets/models/weapons/scope-1.glb", mats, "Optic_RedDot")

    # 2. EOTech Holographic Box Sight (scope-holo.glb)
    mb = MeshBuilder()
    mb.add_chamfer_box((0.0, 0.010, 0.0), (0.088, 0.016, 0.034), bevel=0.0025, mat=4)
    mb.add_chamfer_box((0.012, 0.034, -0.018), (0.058, 0.036, 0.005), bevel=0.0015, mat=0)
    mb.add_chamfer_box((0.012, 0.034, 0.018), (0.058, 0.036, 0.005), bevel=0.0015, mat=0)
    mb.add_chamfer_box((0.012, 0.054, 0.0), (0.058, 0.0055, 0.040), bevel=0.002, mat=0)
    mb.add_chamfer_box((0.014, 0.035, 0.0), (0.004, 0.030, 0.028), bevel=0.0005, mat=8)
    mb.add_cylinder((0.010, 0.035, 0.0), (0.013, 0.035, 0.0), 0.0024, segs=10, mat=10)
    mb.export_glb("assets/models/weapons/scope-holo.glb", mats, "Optic_Holo")

    # 3. ACOG 4x32 Prism Scope + glowing red fiber-optic tube! (scope-2.glb)
    mb = MeshBuilder()
    mb.add_chamfer_box((0.0, 0.010, 0.0), (0.095, 0.016, 0.028), bevel=0.0025, mat=0)
    mb.add_cylinder((-0.068, 0.034, 0.0), (0.072, 0.034, 0.0), 0.018, 0.022, segs=20, mat=0)
    mb.add_cylinder((-0.01, 0.056, 0.0), (0.062, 0.056, 0.0), 0.0035, segs=10, mat=10)  # tritium light collector
    mb.add_cylinder((0.068, 0.034, 0.0), (0.074, 0.034, 0.0), 0.020, segs=18, mat=8)
    mb.add_cylinder((-0.070, 0.034, 0.0), (-0.065, 0.034, 0.0), 0.016, segs=18, mat=8)
    mb.export_glb("assets/models/weapons/scope-2.glb", mats, "Optic_ACOG_4x")

    # 4. 12x Variable Long-Range Scope (scope-3.glb)
    mb = MeshBuilder()
    mb.add_chamfer_box((-0.03, 0.010, 0.0), (0.022, 0.018, 0.026), bevel=0.002, mat=0)
    mb.add_chamfer_box((0.05, 0.010, 0.0), (0.022, 0.018, 0.026), bevel=0.002, mat=0)
    mb.add_cylinder((-0.11, 0.034, 0.0), (0.06, 0.034, 0.0), 0.016, segs=20, mat=1)
    mb.add_cylinder((0.06, 0.034, 0.0), (0.145, 0.034, 0.0), 0.024, segs=22, mat=1)
    mb.add_cylinder((-0.135, 0.034, 0.0), (-0.095, 0.034, 0.0), 0.021, segs=20, mat=0)
    # Windage/elevation turrets
    mb.add_cylinder((0.01, 0.048, 0.0), (0.01, 0.062, 0.0), 0.009, segs=14, mat=3)
    mb.add_cylinder((0.01, 0.034, 0.014), (0.01, 0.034, 0.028), 0.009, segs=14, mat=3)
    mb.add_cylinder((0.142, 0.034, 0.0), (0.148, 0.034, 0.0), 0.022, segs=18, mat=8)
    mb.export_glb("assets/models/weapons/scope-3.glb", mats, "Optic_Sniper_12x")

    # 5. CNC Muzzle Compensator (silencer-1.glb)
    mb = MeshBuilder()
    mb.add_chamfer_box((0.030, 0.0, 0.0), (0.062, 0.026, 0.026), bevel=0.004, mat=1)
    mb.add_cylinder((0.0, 0.0, 0.0), (0.015, 0.0, 0.0), 0.013, segs=14, mat=3)
    mb.export_glb("assets/models/weapons/silencer-1.glb", mats, "Muzzle_Compensator")

    # 6. Tactical QD Suppressor (silencer-long.glb)
    mb = MeshBuilder()
    mb.add_cylinder((0.0, 0.0, 0.0), (0.175, 0.0, 0.0), 0.0185, segs=22, mat=0)
    mb.add_cylinder((0.0, 0.0, 0.0), (0.028, 0.0, 0.0), 0.021, segs=18, mat=3)
    mb.add_cylinder((0.04, 0.0, 0.0), (0.155, 0.0, 0.0), 0.0195, segs=20, mat=5)
    mb.export_glb("assets/models/weapons/silencer-long.glb", mats, "Muzzle_Suppressor")

    # 7. Heavy Fluted Barrel Extension (barrel-heavy.glb)
    mb = MeshBuilder()
    mb.add_cylinder((0.0, 0.0, 0.0), (0.115, 0.0, 0.0), 0.014, 0.013, segs=20, mat=3)
    mb.add_cylinder((0.10, 0.0, 0.0), (0.125, 0.0, 0.0), 0.0155, segs=16, mat=1)
    mb.export_glb("assets/models/weapons/barrel-heavy.glb", mats, "Barrel_Heavy")

    # 8. Extended Polymer Magazine + Visible Brass Window (mag_extended.glb)
    mb = MeshBuilder()
    add_curved_mag(mb, 0.0, -0.025, count=8, step_x=0.006, step_y=-0.022, curve=0.0022, w=0.056, t=0.022, mat=4)
    mb.add_chamfer_box((0.025, -0.105, 0.0), (0.016, 0.068, 0.0235), bevel=0.001, mat=7)
    mb.export_glb("assets/models/weapons/mag_extended.glb", mats, "Mag_Extended")

    # 9. Beta Double-Drum High-Capacity Magazine (mag_drum.glb)
    mb = MeshBuilder()
    mb.add_chamfer_box((0.0, -0.040, 0.0), (0.056, 0.075, 0.024), bevel=0.003, mat=1)
    mb.add_cylinder((-0.028, -0.115, -0.052), (0.032, -0.115, -0.052), 0.054, segs=20, mat=2)
    mb.add_cylinder((-0.028, -0.115, 0.052), (0.032, -0.115, 0.052), 0.054, segs=20, mat=2)
    mb.add_cylinder((0.030, -0.115, -0.052), (0.034, -0.115, -0.052), 0.022, segs=14, mat=3)
    mb.add_cylinder((0.030, -0.115, 0.052), (0.034, -0.115, 0.052), 0.022, segs=14, mat=3)
    mb.export_glb("assets/models/weapons/mag_drum.glb", mats, "Mag_Drum")

    # 10. Vertical Tactical Foregrip (grip_vertical.glb)
    mb = MeshBuilder()
    mb.add_chamfer_box((0.0, -0.006, 0.0), (0.038, 0.014, 0.028), bevel=0.002, mat=0)
    mb.add_cylinder((0.0, -0.012, 0.0), (0.0, -0.105, 0.0), 0.0155, 0.0145, segs=16, mat=2)
    for r in range(5):
        ry = -0.028 - r * 0.014
        mb.add_cylinder((0.0, ry, 0.0), (0.0, ry - 0.007, 0.0), 0.017, segs=16, mat=2)
    mb.export_glb("assets/models/weapons/grip_vertical.glb", mats, "Grip_Vertical")

    # 11. Angled Foregrip (grip_angled.glb)
    mb = MeshBuilder()
    mb.add_chamfer_box((0.0, -0.008, 0.0), (0.108, 0.018, 0.028), bevel=0.003, mat=4)
    mb.add_chamfer_box((-0.005, -0.028, 0.0), (0.078, 0.028, 0.026), bevel=0.004, mat=2, rot_xyz=(0.0, 0.0, 0.34))
    mb.add_chamfer_box((0.044, -0.022, 0.0), (0.016, 0.022, 0.026), bevel=0.003, mat=2)
    mb.export_glb("assets/models/weapons/grip_angled.glb", mats, "Grip_Angled")


def build_throwables(mats):
    """Builds 4 authentic, dark military PBR grenades replacing washed-out glowy blobs!"""
    # M67 Frag Grenade (sphere/lemon olive-drab + yellow stripe + steel spoon & pin ring)
    mb = MeshBuilder()
    prof = [(0.0, 0.0), (0.08, 0.022), (0.28, 0.034), (0.50, 0.038), (0.72, 0.034), (0.90, 0.020), (1.0, 0.013)]
    mb.add_lathe(prof, (0.0, -0.035, 0.0), (0.0, 0.050, 0.0), segs=24, mat=5)
    mb.add_cylinder((0.0, 0.028, 0.0), (0.0, 0.035, 0.0), 0.033, segs=22, mat=11)  # yellow HE band
    mb.add_cylinder((0.0, 0.050, 0.0), (0.0, 0.072, 0.0), 0.013, segs=16, mat=3)   # steel fuze head
    mb.add_curved_tube([(0.0, 0.070, 0.010), (0.0, 0.072, 0.028), (0.0, 0.022, 0.044), (0.0, -0.022, 0.038)], 0.0045, segs=8, mat=0)
    rpts = [(0.022, 0.064 + 0.015 * math.sin(a), 0.015 * math.cos(a)) for a in np.linspace(0, 2 * math.pi, 17)]
    mb.add_curved_tube(rpts, 0.0022, segs=8, mat=3, cap0=False, cap1=False)
    mb.export_glb("assets/models/weapons/grenade_frag.glb", mats, "M67_Frag")

    # M18 Smoke Canister (tall olive cylinder + charcoal bands + vent holes + spoon)
    mb = MeshBuilder()
    mb.add_cylinder((0.0, -0.060, 0.0), (0.0, 0.058, 0.0), 0.031, segs=24, mat=5)
    mb.add_cylinder((0.0, 0.054, 0.0), (0.0, 0.062, 0.0), 0.033, segs=24, mat=2)
    mb.add_cylinder((0.0, -0.062, 0.0), (0.0, -0.054, 0.0), 0.033, segs=24, mat=2)
    mb.add_cylinder((0.0, 0.024, 0.0), (0.0, 0.034, 0.0), 0.0316, segs=24, mat=11)
    mb.add_cylinder((0.0, 0.062, 0.0), (0.0, 0.082, 0.0), 0.011, segs=14, mat=3)
    mb.add_curved_tube([(0.0, 0.080, 0.008), (0.0, 0.080, 0.032), (0.0, -0.010, 0.036)], 0.0042, segs=8, mat=0)
    mb.add_curved_tube(rpts, 0.0022, segs=8, mat=3, cap0=False, cap1=False)
    mb.export_glb("assets/models/weapons/grenade_smoke.glb", mats, "M18_Smoke")

    # M84 Flashbang (hexagonal ribbed matte black body + blue band + ported endcaps)
    mb = MeshBuilder()
    mb.add_cylinder((0.0, -0.058, 0.0), (0.0, 0.058, 0.0), 0.026, segs=8, mat=2)
    for k in range(5):
        ry = -0.038 + k * 0.019
        mb.add_cylinder((0.0, ry, 0.0), (0.0, ry + 0.006, 0.0), 0.029, segs=12, mat=0)
    mb.add_cylinder((0.0, 0.055, 0.0), (0.0, 0.064, 0.0), 0.029, segs=16, mat=3)
    mb.add_cylinder((0.0, -0.064, 0.0), (0.0, -0.055, 0.0), 0.029, segs=16, mat=3)
    mb.add_cylinder((0.0, 0.064, 0.0), (0.0, 0.086, 0.0), 0.010, segs=14, mat=3)
    mb.add_curved_tube([(0.0, 0.084, 0.008), (0.0, 0.084, 0.032), (0.0, -0.015, 0.034)], 0.004, segs=8, mat=3)
    mb.export_glb("assets/models/weapons/grenade_flash.glb", mats, "M84_Flashbang")

    # TH3 Thermite Incendiary Canister (gunmetal steel + copper/crimson hazard collar & vents)
    mb = MeshBuilder()
    mb.add_cylinder((0.0, -0.064, 0.0), (0.0, 0.062, 0.0), 0.032, segs=20, mat=0)
    mb.add_cylinder((0.0, 0.012, 0.0), (0.0, 0.032, 0.0), 0.0332, segs=20, mat=12)
    mb.add_cylinder((0.0, -0.042, 0.0), (0.0, -0.028, 0.0), 0.0332, segs=20, mat=12)
    mb.add_cylinder((0.0, 0.062, 0.0), (0.0, 0.084, 0.0), 0.012, segs=14, mat=3)
    mb.add_curved_tube([(0.0, 0.082, 0.008), (0.0, 0.082, 0.034), (0.0, -0.010, 0.038)], 0.0045, segs=8, mat=1)
    mb.export_glb("assets/models/weapons/grenade_thermite.glb", mats, "TH3_Thermite")


def build_tactical_pickups_and_c4(mats):
    """Replaces crude proxies (C4 Lego brick, DamagedHelmet, toolbox, jerrycan) with dedicated PBR props."""
    # 1. Realistic M112 C4 Satchel Charge (tactical_c4.glb & c4.glb)
    for out_p in ("assets/models/props/tactical_c4.glb", "assets/models/props/c4.glb"):
        mb = MeshBuilder()
        # Dual olive C4 putty blocks bound with nylon straps
        mb.add_chamfer_box((0.0, 0.0, -0.036), (0.24, 0.056, 0.064), bevel=0.006, mat=5)
        mb.add_chamfer_box((0.0, 0.0, 0.036), (0.24, 0.056, 0.064), bevel=0.006, mat=5)
        mb.add_chamfer_box((-0.072, 0.0, 0.0), (0.022, 0.062, 0.140), bevel=0.003, mat=2)
        mb.add_chamfer_box((0.072, 0.0, 0.0), (0.022, 0.062, 0.140), bevel=0.003, mat=2)
        # Digital steel initiator module + keypad + glowing arm LED + blasting cap + antenna!
        mb.add_chamfer_box((0.0, 0.038, 0.0), (0.095, 0.024, 0.075), bevel=0.003, mat=0)
        mb.add_chamfer_box((-0.012, 0.051, 0.0), (0.048, 0.004, 0.036), bevel=0.001, mat=1)
        mb.add_cylinder((0.028, 0.051, -0.018), (0.028, 0.055, -0.018), 0.0045, segs=10, mat=10)  # blinking LED
        mb.add_cylinder((0.028, 0.051, 0.018), (0.028, 0.055, 0.018), 0.0045, segs=10, mat=9)
        mb.add_cylinder((0.036, 0.048, -0.028), (0.036, 0.145, -0.028), 0.003, segs=10, mat=1)   # antenna
        mb.add_curved_tube([(0.045, 0.040, 0.010), (0.095, 0.052, 0.025), (0.088, 0.022, 0.042)], 0.0032, segs=8, mat=7)
        mb.export_glb(out_p, mats, "M112_C4_Satchel")

    # 2. Level-IV Ceramic Ballistic Armor Plate Carrier (armor_plate_carrier.glb)
    mb = MeshBuilder()
    # Angled curved shooter-cut SAPI ceramic armor plate inside tactical carrier pouch
    mb.add_chamfer_box((0.0, 0.02, 0.0), (0.28, 0.34, 0.042), bevel=0.014, mat=2)
    mb.add_chamfer_box((0.0, 0.02, 0.022), (0.22, 0.27, 0.022), bevel=0.010, mat=5)
    # PALS MOLLE webbing rows across plate carrier
    for r in range(4):
        ry = -0.06 + r * 0.048
        mb.add_chamfer_box((0.0, ry, 0.033), (0.21, 0.018, 0.008), bevel=0.002, mat=4)
    # Shoulder harness straps + quick-release steel buckles
    mb.add_chamfer_box((-0.09, 0.195, -0.01), (0.052, 0.065, 0.060), bevel=0.006, mat=5)
    mb.add_chamfer_box((0.09, 0.195, -0.01), (0.052, 0.065, 0.060), bevel=0.006, mat=5)
    mb.add_chamfer_box((0.0, 0.11, 0.036), (0.08, 0.022, 0.006), bevel=0.001, mat=3)
    mb.export_glb("assets/models/props/armor_plate_carrier.glb", mats, "ArmorPlate_LevelIV")

    # 3. Armored Tactical Funds / Intel Case (cash_intel_case.glb)
    mb = MeshBuilder()
    mb.add_chamfer_box((0.0, 0.0, 0.0), (0.44, 0.115, 0.32), bevel=0.010, mat=0)
    # Protective ribs across lid
    for r in range(5):
        rx = -0.14 + r * 0.07
        mb.add_chamfer_box((rx, 0.060, 0.0), (0.024, 0.012, 0.29), bevel=0.002, mat=2)
    # Brass latches & armored carry handle
    mb.add_chamfer_box((-0.14, 0.0, 0.165), (0.042, 0.048, 0.014), bevel=0.002, mat=7)
    mb.add_chamfer_box((0.14, 0.0, 0.165), (0.042, 0.048, 0.014), bevel=0.002, mat=7)
    mb.add_curved_tube([(-0.07, 0.0, 0.165), (-0.07, 0.0, 0.215), (0.07, 0.0, 0.215), (0.07, 0.0, 0.165)], 0.010, segs=10, mat=2)
    mb.add_chamfer_box((0.0, 0.062, 0.08), (0.12, 0.006, 0.022), bevel=0.001, mat=9)
    mb.export_glb("assets/models/props/cash_intel_case.glb", mats, "Tactical_Intel_Case")

    # 4. Combat Bio-Stim Auto-Injector (overdrive_stim.glb)
    mb = MeshBuilder()
    mb.add_cylinder((0.0, -0.11, 0.0), (0.0, 0.02, 0.0), 0.026, segs=18, mat=3)
    mb.add_cylinder((0.0, 0.02, 0.0), (0.0, 0.10, 0.0), 0.024, segs=18, mat=8)
    mb.add_cylinder((0.0, 0.03, 0.0), (0.0, 0.085, 0.0), 0.018, segs=16, mat=9)   # glowing green stim serum
    mb.add_cylinder((0.0, 0.10, 0.0), (0.0, 0.15, 0.0), 0.028, 0.022, segs=18, mat=2)
    mb.add_cylinder((0.0, -0.15, 0.0), (0.0, -0.11, 0.0), 0.006, 0.012, segs=12, mat=3)
    mb.export_glb("assets/models/props/overdrive_stim.glb", mats, "Overdrive_BioStim")


def build_fps_gloved_hands():
    """Replaces smooth cylinder FPS arms with detailed multi-part tactical jacket sleeve, Mechanix-style padded combat glove, palm & articulated fingers!"""
    s_bc, s_arm, s_nrm = make_weapon_pbr_set("sleeve_camo", size=256, seed=301)
    g_bc, g_arm, g_nrm = make_weapon_pbr_set("carbon_glove", size=256, seed=302)
    k_bc, k_arm, k_nrm = make_weapon_pbr_set("polymer", size=256, seed=303)
    w_bc, w_arm, w_nrm = make_weapon_pbr_set("chrome_bolt", size=256, seed=304)
    skin_bc, skin_arm, skin_nrm = make_weapon_pbr_set("skin_tactical", size=256, seed=305)

    sleeve_mat = {"name": "CryeSleeve", "metallicFactor": 1.0, "roughnessFactor": 1.0, "baseColorTex": s_bc, "armTex": s_arm, "normalTex": s_nrm}
    glove_mat = {"name": "TacticalGlove", "metallicFactor": 1.0, "roughnessFactor": 1.0, "baseColorTex": g_bc, "armTex": g_arm, "normalTex": g_nrm}
    knuckle_mat = {"name": "CarbonKnuckle", "metallicFactor": 1.0, "roughnessFactor": 1.0, "baseColorTex": k_bc, "armTex": k_arm, "normalTex": k_nrm}
    watch_mat = {"name": "TacWatch", "metallicFactor": 1.0, "roughnessFactor": 1.0, "baseColorTex": w_bc, "armTex": w_arm, "normalTex": w_nrm, "emissiveFactor": [0.06, 0.25, 0.14]}
    skin_mat = {"name": "WristSkin", "metallicFactor": 1.0, "roughnessFactor": 1.0, "baseColorTex": skin_bc, "armTex": skin_arm, "normalTex": skin_nrm}

    # 1. Tactical Forearm Sleeve (unit diameter 1.0, Z in -0.5..+0.5 matching viewmodel rig scale)
    mb = MeshBuilder()
    prof = [(0.0, 0.52), (0.20, 0.50), (0.50, 0.46), (0.80, 0.43), (0.94, 0.41), (1.0, 0.39)]
    mb.add_lathe(prof, (0.0, 0.0, -0.50), (0.0, 0.0, 0.50), segs=20, mat=0, uv_scale=2.2)
    mb.add_cylinder((0.0, 0.0, 0.38), (0.0, 0.0, 0.50), 0.44, 0.43, segs=20, mat=1)
    mb.export_glb("assets/models/weapons/fp_sleeve_tac.glb", [sleeve_mat, knuckle_mat], "FP_Sleeve")

    # 2. Tactical Glove Palm + Carbon Fiber Knuckle Armor + Wrist Transition (unit [-0.5..+0.5])
    mb = MeshBuilder()
    mb.add_chamfer_box((0.0, 0.0, 0.0), (0.96, 0.88, 0.96), bevel=0.16, mat=0, uv_scale=2.4)
    mb.add_chamfer_box((0.0, 0.34, 0.16), (0.92, 0.36, 0.34), bevel=0.08, mat=1, uv_scale=3.0)
    mb.add_cylinder((0.0, 0.0, -0.52), (0.0, 0.0, -0.38), 0.36, 0.40, segs=16, mat=2, uv_scale=2.4)
    mb.export_glb("assets/models/weapons/fp_glove_tac.glb", [glove_mat, knuckle_mat, skin_mat], "FP_Glove")

    # 3. Articulated Padded Finger Segment (unit diameter 1.0, Z in -0.5..+0.5)
    mb = MeshBuilder()
    mb.add_cylinder((0.0, 0.0, -0.50), (0.0, 0.0, 0.50), 0.50, 0.43, segs=12, mat=0, uv_scale=2.0)
    mb.add_chamfer_box((0.0, 0.36, -0.05), (0.76, 0.28, 0.44), bevel=0.08, mat=1, uv_scale=2.0)
    mb.export_glb("assets/models/weapons/fp_finger_tac.glb", [glove_mat, knuckle_mat], "FP_Finger")

    # 4. Tactical Field Chronograph Watch (unit [-0.5..+0.5])
    mb = MeshBuilder()
    mb.add_cylinder((0.0, -0.45, 0.0), (0.0, 0.25, 0.0), 0.50, segs=18, mat=0)
    mb.add_chamfer_box((0.0, 0.36, 0.0), (0.74, 0.24, 0.74), bevel=0.06, mat=1)
    mb.export_glb("assets/models/weapons/fp_watch_tac.glb", [knuckle_mat, watch_mat], "FP_Watch")


if __name__ == "__main__":
    mats = build_tex_mats()
    builders = [
        build_ar_m4, build_ar_scar,
        build_smg_mp5, build_smg_ump_silenced, build_smg_p90,
        build_shotgun_m870, build_shotgun_breacher,
        build_sniper_dmr, build_lmg_m249, build_launcher_rpg,
        build_revolver_tac, build_karambit,
    ]
    for fn in builders:
        tc = fn(mats)
        print(f"[Weapon] {fn.__name__:22s} -> {tc} tris")
    build_attachments(mats)
    build_throwables(mats)
    build_tactical_pickups_and_c4(mats)
    build_fps_gloved_hands()
    print("[Done] Built all AAA weapons, attachments, throwables, pickables, and FPS gloved arms.")
