"""Export RemoveMesh skeletal body-mask subset meshes to UE 5.9 FBX.
Exports: export_mask_fbx
"""
from __future__ import annotations

from pathlib import Path

import bmesh
import bpy


def export_mask_fbx(body_obj, arm_obj, covered_verts: set[int], out_name: str, out_dirs: list[Path]) -> dict:
    if bpy.context.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.select_all(action="DESELECT")

    dup_mesh = body_obj.data.copy()
    dup_mesh.name = out_name + "_Mesh"
    dup_obj = bpy.data.objects.new(out_name, dup_mesh)
    bpy.context.collection.objects.link(dup_obj)
    dup_obj.matrix_world = body_obj.matrix_world.copy()

    for vg in body_obj.vertex_groups:
        dup_obj.vertex_groups.new(name=vg.name)
    for i, v in enumerate(body_obj.data.vertices):
        for g in v.groups:
            dup_obj.vertex_groups[g.group].add([i], g.weight, "REPLACE")

    if dup_obj.data.shape_keys:
        dup_obj.shape_key_clear()

    bm = bmesh.new()
    bm.from_mesh(dup_obj.data)
    bm.verts.ensure_lookup_table()
    del_faces = [f for f in bm.faces if not all(v.index in covered_verts for v in f.verts)]
    if del_faces:
        bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    loose_v = [v for v in bm.verts if not v.link_faces]
    if loose_v:
        bmesh.ops.delete(bm, geom=loose_v, context="VERTS")
    bm.to_mesh(dup_obj.data)
    bm.free()
    dup_obj.data.update()

    dup_obj.data.materials.clear()
    mat = bpy.data.materials.get("M_Mask_Dummy") or bpy.data.materials.new("M_Mask_Dummy")
    dup_obj.data.materials.append(mat)

    if arm_obj:
        dup_obj.parent = arm_obj
        dup_obj.matrix_parent_inverse = body_obj.matrix_parent_inverse.copy()
        dup_obj.matrix_basis = body_obj.matrix_basis.copy()
        mod = dup_obj.modifiers.new("Armature", "ARMATURE")
        mod.object = arm_obj

    mw = dup_obj.matrix_world
    zs = [(mw @ v.co).z * 100.0 for v in dup_obj.data.vertices]
    front_mid_zs = [
        (mw @ v.co).z * 100.0
        for v in dup_obj.data.vertices
        if abs((mw @ v.co).x) <= 0.04 and (mw @ v.co).y < -0.02 and (mw @ v.co).z > 1.15
    ]

    exported_paths: list[str] = []
    for d in out_dirs:
        d.mkdir(parents=True, exist_ok=True)
        out_path = d / f"{out_name}.fbx"
        bpy.ops.object.select_all(action="DESELECT")
        if arm_obj:
            arm_obj.hide_set(False)
            arm_obj.hide_viewport = False
            arm_obj.select_set(True)
        dup_obj.select_set(True)
        bpy.context.view_layer.objects.active = dup_obj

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
            path_mode="STRIP",
            embed_textures=False,
            bake_anim=False,
        )
        exported_paths.append(str(out_path))

    stats = {
        "name": out_name,
        "verts": len(dup_obj.data.vertices),
        "polys": len(dup_obj.data.polygons),
        "z_min_cm": round(min(zs), 2) if zs else 0.0,
        "z_max_cm": round(max(zs), 2) if zs else 0.0,
        "front_mid_max_z_cm": round(max(front_mid_zs), 2) if front_mid_zs else None,
        "exported_paths": exported_paths,
    }
    bpy.data.objects.remove(dup_obj, do_unlink=True)
    bpy.data.meshes.remove(dup_mesh, do_unlink=True)
    return stats
