"""Studio 6-angle + ROM visual review renderer for Male -> Female outfit transfer.
Exports: set_mask_modifiers_viewport, render_visual_qa_views
"""
from __future__ import annotations

from pathlib import Path

import bpy
from mathutils import Vector


def set_mask_modifiers_viewport(objs: list[bpy.types.Object], enabled: bool) -> None:
    for o in objs:
        for m in o.modifiers:
            if m.type == "MASK" and m.name.startswith("QA_Hide_"):
                m.show_viewport = enabled
                m.show_render = enabled


def _setup_studio_scene(scene) -> tuple[bpy.types.Object, list[bpy.types.Object]]:
    for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE", "CYCLES"):
        try:
            scene.render.engine = eng
            break
        except Exception:
            continue
    if scene.render.engine == "CYCLES":
        try:
            from murim_auto_tailor.stage_a_adaptive_bake import _enable_cycles_gpu
            _enable_cycles_gpu(scene)
        except Exception:
            scene.cycles.device = "CPU"
        scene.cycles.samples = 24
    scene.render.resolution_x = 960
    scene.render.resolution_y = 1080
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.exposure = 0.0

    if scene.world is None:
        scene.world = bpy.data.worlds.new("QA_World")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.14, 0.14, 0.16, 1.0)
        bg.inputs[1].default_value = 0.7

    tmp_objs: list[bpy.types.Object] = []
    cam_data = bpy.data.cameras.new("QA_Cam")
    cam_data.lens = 65.0
    cam_obj = bpy.data.objects.new("QA_Cam", cam_data)
    scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj
    tmp_objs.append(cam_obj)

    for lname, ltype, loc, energy, size in (
        ("QA_Key", "AREA", (1.8, -2.4, 2.2), 180.0, 2.0),
        ("QA_Fill", "AREA", (-2.0, -1.8, 1.6), 90.0, 2.4),
        ("QA_Rim", "AREA", (0.2, 2.6, 2.1), 160.0, 2.0),
    ):
        ld = bpy.data.lights.new(lname, type=ltype)
        ld.energy = energy
        if hasattr(ld, "size"):
            ld.size = size
        lo = bpy.data.objects.new(lname, ld)
        lo.location = loc
        lo.rotation_euler = (Vector((0.0, 0.0, 0.95)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(lo)
        tmp_objs.append(lo)
    return cam_obj, tmp_objs


def render_visual_qa_views(
    dst_arm: bpy.types.Object,
    dst_body: bpy.types.Object,
    dst_head: bpy.types.Object | None,
    dst_garments: list[bpy.types.Object],
    render_dir: Path,
) -> list[str]:
    """Render Front, Back, Side, 3/4, BareLegs Close-Up, and HighKick/ArmsUp ROM views."""
    from murim_auto_tailor.qa_lod_risk import _set_rig_pose

    render_dir.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    hidden_prev: list[tuple[bpy.types.Object, bool, bool]] = []
    keep_names = {dst_body.name} | ({dst_head.name} if dst_head else set()) | {g.name for g in dst_garments}
    for o in bpy.data.objects:
        if o.type == "MESH" and o.name not in keep_names:
            hidden_prev.append((o, o.hide_viewport, o.hide_render))
            o.hide_viewport = True
            o.hide_render = True

    cam_obj, tmp_objs = _setup_studio_scene(scene)

    def aim_and_render(fname: str, loc: tuple[float, float, float], tgt: tuple[float, float, float]) -> str:
        cam_obj.location = Vector(loc)
        cam_obj.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        out_p = render_dir / fname
        scene.render.filepath = str(out_p)
        bpy.ops.render.render(write_still=True)
        return str(out_p)

    legs_obj = next((g for g in dst_garments if "_Legs_" in g.name), None)
    head_obj = next((g for g in dst_garments if "_Head_" in g.name), None)
    set_mask_modifiers_viewport([dst_body] + dst_garments, True)
    if legs_obj and legs_obj.data.shape_keys and "Fit_UnderRobe" in legs_obj.data.shape_keys.key_blocks:
        legs_obj.data.shape_keys.key_blocks["Fit_UnderRobe"].value = 1.0
    if head_obj and head_obj.data.shape_keys and "Fit_OverTorso" in head_obj.data.shape_keys.key_blocks:
        head_obj.data.shape_keys.key_blocks["Fit_OverTorso"].value = 1.0

    rendered = [
        aim_and_render(fname, loc, tgt)
        for fname, loc, tgt in (
            ("01_front.png", (0.0, -3.15, 0.92), (0.0, 0.0, 0.86)),
            ("02_back.png", (0.0, 3.15, 0.92), (0.0, 0.0, 0.86)),
            ("03_side_l.png", (3.15, 0.0, 0.92), (0.0, 0.0, 0.86)),
            ("04_threequarter.png", (-2.15, -2.25, 0.96), (0.0, 0.0, 0.86)),
        )
    ]

    for o in (legs_obj, head_obj):
        if o:
            o.hide_render = True
            o.hide_viewport = True
    for m in dst_body.modifiers:
        if m.type == "MASK" and "Legs" in m.name:
            m.show_render = False
            m.show_viewport = False
    rendered.append(aim_and_render("05_barelegs_closeup.png", (-0.85, -1.85, 0.82), (0.0, 0.0, 0.78)))

    for o in (legs_obj, head_obj):
        if o:
            o.hide_render = False
            o.hide_viewport = False
    for m in dst_body.modifiers:
        if m.type == "MASK" and "Legs" in m.name:
            m.show_render = True
            m.show_viewport = True

    tmp_body_vg = tmp_body_mod = None
    if legs_obj is not None:
        foot_z = (dst_arm.matrix_world @ dst_arm.data.bones["foot_l"].head_local).z
        spine02_z = (dst_arm.matrix_world @ dst_arm.data.bones["spine_02"].head_local).z
        tmp_body_vg = dst_body.vertex_groups.new(name="_QA_Tmp_Hide_UnderLegs")
        hide_ids = [
            v.index for v in dst_body.data.vertices
            if (foot_z + 0.03) <= (dst_body.matrix_world @ v.co).z <= (spine02_z - 0.04)
        ]
        if hide_ids:
            tmp_body_vg.add(hide_ids, 1.0, "REPLACE")
        tmp_body_mod = dst_body.modifiers.new("_QA_Tmp_Hide_UnderLegs", "MASK")
        tmp_body_mod.vertex_group = tmp_body_vg.name
        tmp_body_mod.invert_vertex_group = True

    rom_act = bpy.data.actions.get("ROM_StressTest_8F")
    if rom_act is not None:
        if dst_arm.animation_data is None:
            dst_arm.animation_data_create()
        dst_arm.animation_data.action = rom_act
        for fname, fidx, cloc in (
            ("06_rom_arms_up.png", 2, (-1.95, -2.55, 0.96)),
            ("07_rom_highkick.png", 4, (-2.25, -2.35, 0.90)),
        ):
            scene.frame_set(fidx)
            bpy.context.view_layer.update()
            rendered.append(aim_and_render(fname, cloc, (0.0, 0.0, 0.86)))
        dst_arm.animation_data.action = None
        scene.frame_set(1)

    if tmp_body_mod is not None:
        dst_body.modifiers.remove(tmp_body_mod)
    if tmp_body_vg is not None:
        dst_body.vertex_groups.remove(tmp_body_vg)
    _set_rig_pose(dst_arm, [], forearm_twist=False)
    for o, sk_name in ((legs_obj, "Fit_UnderRobe"), (head_obj, "Fit_OverTorso")):
        if o and o.data.shape_keys and sk_name in o.data.shape_keys.key_blocks:
            o.data.shape_keys.key_blocks[sk_name].value = 0.0
    for o, hv, hr in hidden_prev:
        o.hide_viewport = hv
        o.hide_render = hr
    for to in tmp_objs:
        bpy.data.objects.remove(to, do_unlink=True)
    return rendered
