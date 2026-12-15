"""21-view Hair Mold visual audit renderer (Lit, Cyan, X-Ray, Sagittal Slice, Bare Occiput).
Exports: render_audit_views, hide_legacy_hair_collections
"""
from __future__ import annotations

import math
import os

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

from hair_mold.alignment import get_head_landmarks, world_verts_np
from hair_mold.scalp_holes import get_vg_vert_mask


def _make_mat(name, color, roughness=0.48, spec=0.35):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = color
    bsdf.inputs["Roughness"].default_value = roughness
    if "Specular IOR Level" in bsdf.inputs:
        bsdf.inputs["Specular IOR Level"].default_value = spec
    return mat


def _make_xray_mat(name, color=(0.08, 0.72, 1.0, 1.0), alpha=0.40):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out_n = nt.nodes.new("ShaderNodeOutputMaterial")
    mix_n = nt.nodes.new("ShaderNodeMixShader")
    trans_n = nt.nodes.new("ShaderNodeBsdfTransparent")
    bsdf_n = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf_n.inputs["Base Color"].default_value = color
    bsdf_n.inputs["Roughness"].default_value = 0.35
    if "Emission Color" in bsdf_n.inputs:
        bsdf_n.inputs["Emission Color"].default_value = color
        bsdf_n.inputs["Emission Strength"].default_value = 0.25
    mix_n.inputs["Fac"].default_value = alpha
    nt.links.new(trans_n.outputs["BSDF"], mix_n.inputs[1])
    nt.links.new(bsdf_n.outputs["BSDF"], mix_n.inputs[2])
    nt.links.new(mix_n.outputs["Shader"], out_n.inputs["Surface"])
    if hasattr(mat, "blend_method"):
        mat.blend_method = "BLEND"
    if hasattr(mat, "surface_render_method"):
        mat.surface_render_method = "BLENDED"
    return mat


def _make_emission_mat(name, color, strength=1.2):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out_n = nt.nodes.new("ShaderNodeOutputMaterial")
    em_n = nt.nodes.new("ShaderNodeEmission")
    em_n.inputs["Color"].default_value = color
    em_n.inputs["Strength"].default_value = strength
    nt.links.new(em_n.outputs["Emission"], out_n.inputs["Surface"])
    return mat


def _create_sagittal_slice_copy(src_obj, name, mat, keep_positive_x=False):
    cp = src_obj.copy()
    cp.data = src_obj.data.copy()
    cp.name = name
    bpy.context.scene.collection.objects.link(cp)
    bm = bmesh.new()
    bm.from_mesh(cp.data)
    bm.transform(cp.matrix_world)
    bmesh.ops.bisect_plane(
        bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces),
        plane_co=Vector((0.0, 0.0, 0.0)),
        plane_no=Vector((1.0 if not keep_positive_x else -1.0, 0.0, 0.0)),
        clear_outer=True, clear_inner=False,
    )
    bm.to_mesh(cp.data)
    bm.free()
    cp.matrix_world = Matrix.Identity(4)
    cp.hide_render = cp.hide_viewport = False
    cp.data.materials.clear()
    cp.data.materials.append(mat)
    cp.data.update()
    return cp


def render_audit_views(scene, head_obj, body_obj, hair_objs, acc_objs, qa_dir: str) -> None:
    os.makedirs(qa_dir, exist_ok=True)
    keep_names = {head_obj.name} | ({body_obj.name} if body_obj else set()) | {o.name for o in hair_objs + acc_objs}
    orig_hide = {}
    for o in scene.objects:
        if o.type == "MESH":
            orig_hide[o.name] = (o.hide_render, o.hide_viewport)
            o.hide_render = o.hide_viewport = o.name not in keep_names

    mat_hair = _make_mat("TripoMold_HairClay", (0.045, 0.048, 0.055, 1.0), 0.46, 0.40)
    mat_acc = _make_mat("TripoMold_HairTie", (0.14, 0.24, 0.36, 1.0), 0.58, 0.22)
    mat_skin = _make_mat("MH_InspectSkin", (0.48, 0.32, 0.25, 1.0), 0.52, 0.28)
    for objs, mat in ((hair_objs, mat_hair), (acc_objs, mat_acc)):
        for o in objs:
            o.data.materials.clear()
            o.data.materials.append(mat)
            for p in o.data.polygons:
                p.use_smooth = True

    orig_head_mats = [s.material for s in head_obj.material_slots]
    orig_body_mats = [s.material for s in body_obj.material_slots] if body_obj else []
    added_head_mat = not head_obj.material_slots
    added_body_mat = bool(body_obj and not body_obj.material_slots)
    if added_head_mat:
        head_obj.data.materials.append(mat_skin)
    if added_body_mat:
        body_obj.data.materials.append(mat_skin)

    hlm = get_head_landmarks(world_verts_np(head_obj))
    head_ctr = Vector((0.0, (hlm["mn"][1] + hlm["mx"][1]) * 0.5, (hlm["mn"][2] + hlm["mx"][2]) * 0.5 + 0.015))
    ear_z, ear_y = hlm["ear_mid"][2], hlm["ear_mid"][1]

    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = scene.render.resolution_y = 1024
    scene.render.image_settings.file_format = "PNG"
    try:
        scene.view_settings.view_transform = "AgX"
        scene.view_settings.look = "AgX - Punchy"
    except Exception:
        scene.view_settings.view_transform = "Filmic"
    scene.view_settings.exposure = 0.0

    world = bpy.data.worlds.new("MoldAuditWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    bg.inputs["Color"].default_value = (0.14, 0.16, 0.20, 1.0)
    bg.inputs["Strength"].default_value = 0.55

    tmp_objs = []
    for name, loc, energy, size, col in (
        ("AuditKey", (head_ctr.x + 0.90, head_ctr.y - 1.15, head_ctr.z + 0.70), 22.0, 0.85, (1.0, 0.97, 0.94)),
        ("AuditFill", (head_ctr.x - 1.00, head_ctr.y - 0.65, head_ctr.z + 0.25), 11.0, 1.10, (0.86, 0.92, 1.0)),
        ("AuditRim", (head_ctr.x + 0.15, head_ctr.y + 1.15, head_ctr.z + 0.75), 18.0, 0.85, (0.95, 0.98, 1.0)),
    ):
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy, ld.size, ld.color = energy, size, col
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (head_ctr - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        tmp_objs.append(lo)

    cam_d = bpy.data.cameras.new("AuditCam")
    cam_d.lens = 70.0
    cam_o = bpy.data.objects.new("AuditCam", cam_d)
    scene.collection.objects.link(cam_o)
    scene.camera = cam_o
    tmp_objs.append(cam_o)

    def snap(fn, yaw_deg, pitch_deg, dist, tgt):
        yaw, pitch = math.radians(yaw_deg), math.radians(pitch_deg)
        cam_o.location = (tgt.x + dist * math.cos(pitch) * math.sin(yaw), tgt.y - dist * math.cos(pitch) * math.cos(yaw), tgt.z + dist * math.sin(pitch))
        cam_o.rotation_euler = (tgt - cam_o.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(qa_dir, fn)
        bpy.ops.render.render(write_still=True)

    for fn, yaw, pitch, dist, tgt in (
        ("01_front.png", 0, 3, 0.68, head_ctr + Vector((0, 0, -0.01))),
        ("02_front34_left.png", 38, 6, 0.68, head_ctr + Vector((0, 0, -0.01))),
        ("03_left_profile.png", 90, 3, 0.74, head_ctr + Vector((0, 0.035, -0.03))),
        ("04_back.png", 180, 3, 0.76, head_ctr + Vector((0, 0, -0.04))),
        ("05_right_profile.png", -90, 3, 0.74, head_ctr + Vector((0, 0.035, -0.03))),
        ("06_top_crown.png", 0, 78, 0.62, head_ctr + Vector((0, 0.03, 0.04))),
        ("07_closeup_left_ear_bangs.png", 72, 2, 0.34, Vector((0.06, ear_y - 0.02, ear_z + 0.01))),
        ("08_closeup_right_ear_nape.png", -105, 0, 0.34, Vector((-0.06, ear_y + 0.02, ear_z))),
        ("16_oblique_behind_left_ear.png", 58, -14, 0.34, Vector((0.045, ear_y + 0.022, ear_z - 0.038))),
        ("17_oblique_behind_right_ear.png", -58, -14, 0.34, Vector((-0.045, ear_y + 0.022, ear_z - 0.038))),
    ):
        snap(fn, yaw, pitch, dist, tgt)

    mat_cyan = _make_emission_mat("NeonCyan_ScalpAudit", (0.0, 1.0, 0.95, 1.0), 1.4)
    for s in head_obj.material_slots:
        s.material = mat_cyan
    snap("09_cyan_top_crown.png", 0, 78, 0.60, head_ctr + Vector((0, 0.03, 0.04)))
    snap("10_cyan_left_ear.png", 90, 2, 0.44, Vector((0.05, ear_y + 0.01, ear_z + 0.01)))
    snap("11_cyan_right_ear.png", -90, 2, 0.44, Vector((-0.05, ear_y + 0.01, ear_z + 0.01)))
    snap("12_cyan_back_nape.png", 180, -8, 0.58, head_ctr + Vector((0, 0.02, -0.02)))

    if added_head_mat:
        head_obj.data.materials.clear()
    else:
        for s, m in zip(head_obj.material_slots, orig_head_mats):
            s.material = m

    mat_xray = _make_xray_mat("XRay_HairMold", (0.10, 0.72, 1.0, 1.0), 0.42)
    for o in hair_objs:
        o.data.materials.clear(); o.data.materials.append(mat_xray)
    snap("13_xray_left_profile.png", 90, 2, 0.74, head_ctr + Vector((0, 0.035, -0.03)))
    snap("14_xray_front.png", 0, 3, 0.68, head_ctr + Vector((0, 0, -0.01)))
    snap("15_xray_back_oblique.png", 132, -8, 0.64, head_ctr + Vector((0.02, 0.02, -0.03)))
    for o in hair_objs:
        o.data.materials.clear(); o.data.materials.append(mat_hair)

    for nm in keep_names:
        if o := bpy.data.objects.get(nm):
            o.hide_render = True
    slices = [_create_sagittal_slice_copy(head_obj, "_TmpSlice_Head", _make_mat("Slice_Head", (0.85, 0.42, 0.22, 1.0), 0.65, 0.1))]
    if body_obj:
        slices.append(_create_sagittal_slice_copy(body_obj, "_TmpSlice_Body", _make_mat("Slice_Body", (0.68, 0.36, 0.24, 1.0), 0.65, 0.1)))
    for ho in hair_objs:
        slices.append(_create_sagittal_slice_copy(ho, "_TmpSlice_Hair", _make_mat("Slice_Hair", (0.12, 0.65, 0.92, 1.0), 0.45, 0.2)))
    for ao in acc_objs:
        slices.append(_create_sagittal_slice_copy(ao, "_TmpSlice_Acc", _make_mat("Slice_Acc", (0.95, 0.80, 0.20, 1.0), 0.45, 0.2)))
    cam_d.type, cam_d.ortho_scale = "ORTHO", 0.44
    snap("18_sagittal_cross_section.png", 90, 0, 1.0, head_ctr + Vector((0.0, 0.02, -0.04)))
    cam_d.type = "PERSP"
    for sl in slices:
        bpy.data.objects.remove(sl, do_unlink=True)

    for nm in keep_names:
        if o := bpy.data.objects.get(nm):
            o.hide_render = False
    scalp_copies = []
    for ho in hair_objs:
        ho.hide_render = True
        cp = ho.copy(); cp.data = ho.data.copy(); cp.name = f"_TmpScalpOnly_{ho.name}"
        bpy.context.scene.collection.objects.link(cp)
        hang_m, scalp_m = get_vg_vert_mask(ho, "VG_HangingTail"), get_vg_vert_mask(ho, "VG_ScalpCap")
        if np.any(hang_m):
            bm_so = bmesh.new(); bm_so.from_mesh(cp.data); bm_so.verts.ensure_lookup_table()
            del_f = [f for f in bm_so.faces if all(hang_m[v.index] and not scalp_m[v.index] for v in f.verts)]
            if del_f:
                bmesh.ops.delete(bm_so, geom=del_f, context="FACES")
            bm_so.to_mesh(cp.data); bm_so.free()
        cp.hide_render = cp.hide_viewport = False
        cp.data.materials.clear(); cp.data.materials.append(mat_hair)
        for p in cp.data.polygons:
            p.use_smooth = True
        cp.data.update()
        scalp_copies.append(cp)
    for ao in acc_objs:
        ao.hide_render = True
    snap("19_rear_occiput_no_ponytail.png", 180, 14, 0.56, head_ctr + Vector((0, 0.02, 0.01)))
    for s in head_obj.material_slots:
        s.material = mat_cyan
    snap("20_cyan_rear_occiput_no_ponytail.png", 180, 14, 0.56, head_ctr + Vector((0, 0.02, 0.01)))
    snap("21_cyan_rear_oblique_no_ponytail.png", 142, 4, 0.48, head_ctr + Vector((0.01, 0.04, 0.00)))

    if added_head_mat:
        head_obj.data.materials.clear()
    else:
        for s, m in zip(head_obj.material_slots, orig_head_mats):
            s.material = m
    for sc in scalp_copies:
        bpy.data.objects.remove(sc, do_unlink=True)
    for o in hair_objs + acc_objs:
        o.hide_render = False
    if body_obj:
        if added_body_mat:
            body_obj.data.materials.clear()
        else:
            for s, m in zip(body_obj.material_slots, orig_body_mats):
                s.material = m
    for o in tmp_objs:
        bpy.data.objects.remove(o, do_unlink=True)
    for nm, (hr, hv) in orig_hide.items():
        if o := bpy.data.objects.get(nm):
            o.hide_render, o.hide_viewport = hr, hv


def hide_legacy_hair_collections(scene, keep_collection_name: str) -> None:
    legacy_prefixes = ("Stage1_", "Stage2_", "Grooms_Male_Hair", "Grooms_Female_Hair")
    for col in bpy.data.collections:
        if col.name == keep_collection_name:
            col.hide_viewport = col.hide_render = False
            continue
        if any(col.name.startswith(pref) for pref in legacy_prefixes):
            col.hide_viewport = col.hide_render = True
            for o in col.objects:
                o.hide_viewport = o.hide_render = True

    def set_lc(lc):
        if any(lc.collection.name.startswith(pref) for pref in legacy_prefixes):
            lc.hide_viewport = True
        elif lc.collection.name == keep_collection_name:
            lc.hide_viewport = False
        for ch in lc.children:
            set_lc(ch)

    for vl in scene.view_layers:
        set_lc(vl.layer_collection)
