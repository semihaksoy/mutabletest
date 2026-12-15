"""4-panel Haircard QA diagnostic renderer highlighting defect cards over Neon-Cyan head skin.
Exports: render_diagnostic_views
"""
from __future__ import annotations

import math
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

TAG_TO_SLOT = {
    "RADIAL_FIN": 1, "STRETCH": 1, "SCALPROOT_EAR": 1,
    "ANGULAR_KINK": 2, "ARCH_FACET": 2, "SUDDEN_WAVE": 2,
    "SCALPROOT_EXPOSED": 2, "SHELL_CLIFF": 2, "SURFACE_SEAM": 2,
    "FLOATING_ROOT": 3, "FLOW_ERR": 3,
    "PIERCE": 4, "SCALPROOT_INTERIOR": 4,
}


def _make_mat(name: str, rgba: tuple[float, float, float, float], emit: float = 0.0) -> bpy.types.Material:
    m = bpy.data.materials.new(name)
    if m.node_tree is None:
        m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    if emit > 0.0:
        em = nt.nodes.new("ShaderNodeEmission")
        em.inputs[0].default_value = rgba
        em.inputs[1].default_value = emit
        nt.links.new(em.outputs[0], out.inputs[0])
    else:
        bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = 0.55
        nt.links.new(bsdf.outputs[0], out.inputs[0])
    return m


def render_diagnostic_views(
    obj: bpy.types.Object, head: bpy.types.Object | None, body: bpy.types.Object | None,
    head_ctr: np.ndarray, poly_defects: dict[int, str], render_dir: Path
) -> list[str]:
    render_dir.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    if scene.world is None:
        scene.world = bpy.data.worlds.new("QA_World")
    if scene.world.node_tree is None:
        scene.world.use_nodes = True
    if bg := scene.world.node_tree.nodes.get("Background"):
        bg.inputs[0].default_value = (0.14, 0.15, 0.18, 1.0)
        bg.inputs[1].default_value = 1.0

    keep = {obj, head, body}
    for o in bpy.data.objects:
        if o.type == "MESH":
            o.hide_viewport = o.hide_render = o not in keep
    bpy.context.view_layer.update()

    mats = (
        _make_mat("QA_Hair_OK", (0.12, 0.12, 0.14, 1.0)),
        _make_mat("QA_Hair_FIN_STRETCH", (1.0, 0.06, 0.06, 1.0), emit=1.6),
        _make_mat("QA_Hair_KINK_WAVE", (1.0, 0.45, 0.02, 1.0), emit=1.4),
        _make_mat("QA_Hair_FLOW_ROOT", (1.0, 0.88, 0.05, 1.0), emit=1.3),
        _make_mat("QA_Hair_PIERCE", (0.95, 0.10, 0.85, 1.0), emit=1.4),
    )
    me = obj.data
    me.materials.clear()
    for m in mats:
        me.materials.append(m)
    for pi, p in enumerate(me.polygons):
        p.material_index = TAG_TO_SLOT.get(poly_defects.get(pi, ""), 0)

    if head is not None:
        mat_cyan = _make_mat("QA_Neon_Cyan_Scalp", (0.0, 1.0, 1.0, 1.0), emit=1.2)
        head.data.materials.clear()
        head.data.materials.append(mat_cyan)
        for p in head.data.polygons:
            p.material_index = 0

    for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE", "CYCLES"):
        try:
            scene.render.engine = eng
            break
        except Exception:
            continue
    scene.render.resolution_x = scene.render.resolution_y = 640
    scene.render.image_settings.file_format = "PNG"

    light_data = bpy.data.lights.new("QA_Key", type="SUN")
    light_data.energy = 3.0
    light_obj = bpy.data.objects.new("QA_Key", light_data)
    scene.collection.objects.link(light_obj)
    light_obj.rotation_euler = (math.radians(45), math.radians(20), math.radians(-30))

    cam_data = bpy.data.cameras.new("QA_Cam")
    cam_data.lens = 65.0
    cam_obj = bpy.data.objects.new("QA_Cam", cam_data)
    scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj

    cx, cy, cz = float(head_ctr[0]), float(head_ctr[1]), float(head_ctr[2])
    out_paths: list[str] = []
    for fname, loc, target in (
        ("01_front.png", (cx, cy - 0.56, cz + 0.02), (cx, cy, cz + 0.01)),
        ("02_left_ear.png", (cx + 0.44, cy - 0.14, cz + 0.01), (cx + 0.04, cy, cz + 0.01)),
        ("03_right_ear.png", (cx - 0.44, cy - 0.14, cz + 0.01), (cx - 0.04, cy, cz + 0.01)),
        ("04_top_55deg.png", (cx, cy - 0.34, cz + 0.48), (cx, cy, cz + 0.03)),
    ):
        cam_obj.location = Vector(loc)
        cam_obj.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        out_p = render_dir / fname
        scene.render.filepath = str(out_p)
        bpy.ops.render.render(write_still=True)
        out_paths.append(str(out_p))
    return out_paths
