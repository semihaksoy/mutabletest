"""4-panel Hair Rig Deformation Stress Renderer & UE 5.9 FBX Export + Round-Trip Verifier.
Exports: render_deformation_stress, export_fbx, roundtrip_verify_fbx
"""
from __future__ import annotations

import json
import math
from pathlib import Path

import bpy
from mathutils import Vector

from hair_rig.bone_skinning import TAIL_BONE_NAMES


def render_deformation_stress(scene, arm, head_obj, body_obj, hair_obj, qa_dir: Path, mth_mod) -> None:
    """Render 4-panel Rig & KawaiiPhysics/AnimDynamics Deformation Stress Test in Blender."""
    qa_dir.mkdir(parents=True, exist_ok=True)
    keep = {head_obj.name, hair_obj.name} | ({body_obj.name} if body_obj else set())
    orig_hide = {}
    for o in scene.objects:
        if o.type in ("MESH", "CURVE", "CURVES"):
            orig_hide[o.name] = (o.hide_render, o.hide_viewport)
            show = o.name in keep
            o.hide_render = not show
            o.hide_viewport = not show

    hlm = mth_mod.get_head_landmarks(mth_mod.world_verts_np(head_obj))
    head_ctr = Vector((0.0, (hlm["mn"][1] + hlm["mx"][1]) * 0.5, (hlm["mn"][2] + hlm["mx"][2]) * 0.5 + 0.01))

    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 768
    scene.render.resolution_y = 768
    scene.render.image_settings.file_format = "PNG"
    try:
        scene.view_settings.view_transform = "AgX"
        scene.view_settings.look = "AgX - Punchy"
    except Exception:
        scene.view_settings.view_transform = "Filmic"
    scene.view_settings.exposure = 0.10

    world = bpy.data.worlds.new("RigStressWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    bg.inputs["Color"].default_value = (0.16, 0.18, 0.22, 1.0)
    bg.inputs["Strength"].default_value = 0.65

    tmp_objs = []
    for nm, loc, en, sz, col in (
        ("RSKey", (head_ctr.x + 0.9, head_ctr.y - 1.15, head_ctr.z + 0.7), 26.0, 1.4, (1.0, 0.97, 0.94)),
        ("RSFill", (head_ctr.x - 1.0, head_ctr.y - 0.65, head_ctr.z + 0.25), 14.0, 1.3, (0.86, 0.92, 1.0)),
        ("RSRim", (head_ctr.x + 0.15, head_ctr.y + 1.15, head_ctr.z + 0.75), 16.0, 1.2, (0.95, 0.98, 1.0)),
    ):
        ld = bpy.data.lights.new(nm, type="AREA")
        ld.energy, ld.size, ld.color = en, sz, col
        lo = bpy.data.objects.new(nm, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (head_ctr - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        tmp_objs.append(lo)

    cam_d = bpy.data.cameras.new("RSCam")
    cam_d.lens = 68.0
    cam_o = bpy.data.objects.new("RSCam", cam_d)
    scene.collection.objects.link(cam_o)
    scene.camera = cam_o
    tmp_objs.append(cam_o)

    def reset_pose():
        for pb in arm.pose.bones:
            pb.rotation_mode = "XYZ"
            pb.rotation_euler = (0.0, 0.0, 0.0)
            pb.location = (0.0, 0.0, 0.0)
        bpy.context.view_layer.update()

    def snap(fn, yaw_deg, pitch_deg, dist, tgt):
        yaw, pitch = math.radians(yaw_deg), math.radians(pitch_deg)
        cam_o.location = (
            tgt.x + dist * math.cos(pitch) * math.sin(yaw),
            tgt.y - dist * math.cos(pitch) * math.cos(yaw),
            tgt.z + dist * math.sin(pitch),
        )
        cam_o.rotation_euler = (tgt - cam_o.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str(qa_dir / fn)
        bpy.ops.render.render(write_still=True)

    reset_pose()
    if pb_h := arm.pose.bones.get("head"):
        pb_h.rotation_mode = "XYZ"
        pb_h.rotation_euler = (math.radians(32.0), 0.0, 0.0)
        bpy.context.view_layer.update()
    snap("stress_01_head_turn.png", 0, 5, 0.72, head_ctr + Vector((0, 0, -0.02)))

    reset_pose()
    for i, bn in enumerate(TAIL_BONE_NAMES):
        if pb := arm.pose.bones.get(bn):
            pb.rotation_mode = "XYZ"
            pb.rotation_euler = (math.radians(14.0 - i * 1.5), 0.0, 0.0)
    bpy.context.view_layer.update()
    snap("stress_02_tail_sprint_back.png", 95, 4, 0.80, head_ctr + Vector((0, 0.06, -0.04)))

    reset_pose()
    for i, bn in enumerate(TAIL_BONE_NAMES):
        if pb := arm.pose.bones.get(bn):
            pb.rotation_mode = "XYZ"
            pb.rotation_euler = (math.radians(6.0), 0.0, math.radians(13.0 - i * 1.2))
    bpy.context.view_layer.update()
    snap("stress_03_tail_dodge_side.png", 172, 4, 0.82, head_ctr + Vector((0, 0.02, -0.04)))

    reset_pose()
    sk_uh = hair_obj.data.shape_keys.key_blocks.get("Fit_UnderHat") if hair_obj.data.shape_keys else None
    if sk_uh:
        sk_uh.value = 1.0
        bpy.context.view_layer.update()
    snap("stress_04_fit_underhat.png", 38, 8, 0.70, head_ctr + Vector((0, 0, -0.01)))
    if sk_uh:
        sk_uh.value = 0.0

    reset_pose()
    for o in tmp_objs:
        bpy.data.objects.remove(o, do_unlink=True)
    bpy.data.worlds.remove(world, do_unlink=True)
    for nm, (hr, hv) in orig_hide.items():
        if o := bpy.data.objects.get(nm):
            o.hide_render, o.hide_viewport = hr, hv


def export_fbx(arm: bpy.types.Object, mesh_obj: bpy.types.Object, out_path: Path) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    mesh_obj.hide_viewport = mesh_obj.hide_render = False
    mesh_obj.hide_set(False)
    arm.hide_viewport = False
    arm.hide_set(False)
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(
        filepath=str(out_path),
        use_selection=True,
        object_types={"ARMATURE", "MESH"},
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        bake_space_transform=False,
        add_leaf_bones=False,
        use_armature_deform_only=False,
        armature_nodetype="NULL",
        use_mesh_modifiers=False,
        mesh_smooth_type="FACE",
        use_tspace=True,
        path_mode="STRIP",
        embed_textures=False,
        bake_anim=False,
    )


def roundtrip_verify_fbx(fbx_path: Path) -> dict:
    """Re-import exported FBX into clean Blender factory scene and verify bones, morphs & mats."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(fbx_path))
    arm = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    mesh = next((o for o in bpy.data.objects if o.type == "MESH"), None)
    if not (arm and mesh):
        raise RuntimeError(f"FBX round-trip missing armature or mesh: {fbx_path}")
    bones = [b.name for b in arm.data.bones]
    me = mesh.data
    sks = [k.name for k in me.shape_keys.key_blocks] if me.shape_keys else []
    res = {
        "fbx": str(fbx_path),
        "size_kb": round(fbx_path.stat().st_size / 1024.0, 1),
        "bones_total": len(bones),
        "tail_bones": [bn for bn in TAIL_BONE_NAMES if bn in bones],
        "verts": len(me.vertices),
        "tris": sum(max(1, len(p.vertices) - 2) for p in me.polygons),
        "materials": [m.name.split(".")[0] for m in me.materials if m],
        "color_attributes": [c.name for c in me.color_attributes],
        "shape_key_count": len(sks),
        "has_fit_underhat": "Fit_UnderHat" in sks,
        "has_body_strong": "BodyStrong" in sks,
        "dimensions_m": [round(float(x), 4) for x in mesh.dimensions],
        "arm_scale": [round(float(x), 4) for x in arm.scale],
    }
    print("[FBX RoundTrip]", json.dumps(res))
    return res
