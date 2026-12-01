"""
VK-7 SABRE look-dev override for the shared export stage.

The stock pipeline studio is tuned for bright, mid-grey props.  A black
anodised rifle needs a darker floor, a slightly hotter key-to-fill ratio and
a longer lens so the silhouette fills the frame.  Wrapping the shared stage
keeps all GLB/FBX/GIF plumbing intact while giving the renders a premium
catalogue look.
"""

from __future__ import annotations

import math

import bpy
from mathutils import Vector

import stages.stage_10_export as _base
from pipeline_core.blender_utils import compute_scene_mesh_aabb

_orig_setup = _base.setup_auto_studio


def _tuned_studio(collection, samples: int = 12, engine_mode: str = "eevee"):
    cam_hero, cam_front = _orig_setup(collection, samples=samples, engine_mode=engine_mode)
    scene = bpy.context.scene

    # Give the black rifle a darker stage and a little more contrast.
    scene.view_settings.exposure = -0.72
    try:
        scene.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        pass

    for obj in bpy.data.objects:
        if obj.type == 'LIGHT' and obj.name.startswith("Studio_"):
            obj.data.energy *= 0.58

    world = scene.world
    if world and world.use_nodes and world.node_tree:
        bg = world.node_tree.nodes.get("Background")
        if bg:
            bg.inputs[0].default_value = (0.045, 0.052, 0.062, 1.0)
            bg.inputs[1].default_value = 0.55

    ped = bpy.data.objects.get("Studio_Pedestal")
    if ped and ped.data.materials:
        mat = ped.data.materials[0]
        mat.diffuse_color = (0.035, 0.038, 0.044, 1.0)
        if mat.use_nodes and mat.node_tree:
            bsdf = mat.node_tree.nodes.get("Principled BSDF")
            if bsdf:
                bsdf.inputs["Base Color"].default_value = (0.032, 0.035, 0.041, 1.0)
                bsdf.inputs["Roughness"].default_value = 0.58

    # Tighter long-lens framing and a hero three-quarter from the right side,
    # so the ejection port, forward assist and selector read in the beauty shot.
    mins, maxs = compute_scene_mesh_aabb()
    center = (mins + maxs) * 0.5
    extents = maxs - mins
    radius = max(0.35, extents.length * 0.5)
    dist = max(1.2, (radius * 1.38) / math.tan(math.radians(22.0)))

    cam_hero.data.lens = 72.0
    cam_front.data.lens = 70.0
    cam_hero.location = center + Vector((-0.60 * dist, 0.82 * dist, 0.29 * dist))
    cam_hero.rotation_euler = (center - cam_hero.location).to_track_quat('-Z', 'Y').to_euler()

    # EEVEE Next ray tracing gives the metal and glass real reflections.
    eevee = getattr(scene, "eevee", None)
    if eevee is not None:
        for attr in ("use_raytracing", "use_gtao", "use_ssr"):
            if hasattr(eevee, attr):
                try:
                    setattr(eevee, attr, True)
                except Exception:
                    pass
        rt_opts = getattr(eevee, "ray_tracing_options", None)
        if rt_opts is not None:
            for attr in ("use_denoise", "use_denoising"):
                if hasattr(rt_opts, attr):
                    try:
                        setattr(rt_opts, attr, True)
                    except Exception:
                        pass

    return cam_hero, cam_front


_base.setup_auto_studio = _tuned_studio


def run(ctx):
    return _base.run(ctx)
