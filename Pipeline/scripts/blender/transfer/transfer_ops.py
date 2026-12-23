"""Core Male -> Female outfit transfer, ROM penetration audit, pre-export QA gate, and UE 5.9 FBX export helpers.
Exports: find_armature, rename_m_to_f, run_transfer_and_validate, run_female_pre_export_gates, export_female_fbxs
"""
from __future__ import annotations

from pathlib import Path
from typing import Any

import bpy
from transfer.visual_qa import set_mask_modifiers_viewport


def find_armature(objs: list[bpy.types.Object]) -> bpy.types.Object | None:
    for o in objs:
        if o.type == "ARMATURE" and o.name.startswith("root"):
            return o
    return next((o for o in objs if o.type == "ARMATURE"), None)


def rename_m_to_f(name: str) -> str:
    n = name
    for suf in ("_Transferred", ".001", ".002", ".003"):
        if n.endswith(suf):
            n = n[: -len(suf)]
    if n.startswith("SK_M_"):
        return "SK_F_" + n[5:]
    if "_M_" in n:
        return n.replace("_M_", "_F_", 1)
    return n + "_F"


def run_rom_penetration_audit(
    dst_arm: bpy.types.Object,
    dst_body: bpy.types.Object,
    dst_body_meshes: list[bpy.types.Object],
    dst_garments: list[bpy.types.Object],
) -> dict[str, dict[str, Any]]:
    from murim_auto_tailor.qa_lod_risk import _set_rig_pose
    from murim_auto_tailor.qa_penetration_math import audit_pose_penetration_and_clearance

    set_mask_modifiers_viewport([dst_body] + dst_garments, True)
    rom_act = bpy.data.actions.get("ROM_StressTest_8F")
    rom_audit: dict[str, dict[str, Any]] = {}
    if rom_act is not None:
        if dst_arm.animation_data is None:
            dst_arm.animation_data_create()
        dst_arm.animation_data.action = rom_act
        for pname, fidx in (
            ("F1_Rest_APose", 1),
            ("F2_ArmsUp_125", 2),
            ("F4_HighKick_Squat", 4),
            ("F6_ForearmTwist_135", 6),
            ("F7_DeepSquat", 7),
        ):
            bpy.context.scene.frame_set(fidx)
            bpy.context.view_layer.update()
            rom_audit[pname] = {}
            for g in dst_garments:
                chk = audit_pose_penetration_and_clearance(
                    g, dst_body_meshes, respect_masks=True, exclude_cloth_panels=True, top_k=3
                )
                rom_audit[pname][g.name] = {
                    "pass": bool(chk["pass"]),
                    "inside": int(chk["inside_body_count"]),
                    "ov": int(chk["tri_overlap_pairs"]),
                    "min_mm": round(float(chk["min_clearance_mm"]), 2),
                }
        dst_arm.animation_data.action = None
        bpy.context.scene.frame_set(1)
    _set_rig_pose(dst_arm, [], forearm_twist=False)
    set_mask_modifiers_viewport([dst_body] + dst_garments, False)
    return rom_audit


def _reset_export_state(obj: bpy.types.Object) -> None:
    if obj.data and obj.data.shape_keys:
        for kb in obj.data.shape_keys.key_blocks:
            if kb.name.startswith("Fit_"):
                kb.value = 0.0
    for mod in obj.modifiers:
        if mod.type == "MASK" and any(t in mod.name for t in ("QA_Hide", "Boot", "Glove")):
            mod.show_viewport = False
            mod.show_render = False


def run_female_pre_export_gates(
    out_blend: Path, garment_names: list[str], run_rig_qa: bool = True
) -> dict[str, dict[str, Any]]:
    """Run canonical slot_export_gates.run_pre_export_qa_gate on every transferred SK_F_* slot."""
    from slot_export_gates import run_pre_export_qa_gate
    from transfer.validator import detect_slot

    results: dict[str, dict[str, Any]] = {}
    for gname in garment_names:
        slot = detect_slot(gname)
        results[gname] = run_pre_export_qa_gate(out_blend, gname, "F", slot, run_rig_qa=run_rig_qa)
    return results


def export_female_fbxs(
    out_blend: Path, garment_names: list[str], fbx_dir: Path
) -> tuple[list[str], dict[str, dict[str, Any]]]:
    """Export canonical UE 5.9 SkeletalMesh FBXs from saved Female .blend and certify via audit_ue5_fbx_contract."""
    from murim_auto_tailor.mcp_bake_export import audit_ue5_fbx_contract

    bpy.ops.wm.open_mainfile(filepath=str(out_blend))
    dst_arm = find_armature(list(bpy.data.objects))
    if dst_arm is None:
        raise RuntimeError(f"Missing root armature in {out_blend}")

    fbx_dir.mkdir(parents=True, exist_ok=True)
    exported: list[str] = []
    contracts: dict[str, dict[str, Any]] = {}
    for gname in garment_names:
        g = bpy.data.objects.get(gname)
        if g is None or g.type != "MESH":
            continue
        _reset_export_state(g)
        g.hide_viewport, dst_arm.hide_viewport = False, False
        bpy.ops.object.select_all(action="DESELECT")
        dst_arm.select_set(True)
        g.select_set(True)
        bpy.context.view_layer.objects.active = g
        fbx_p = fbx_dir / f"{g.name}.fbx"
        bpy.ops.export_scene.fbx(
            filepath=str(fbx_p),
            use_selection=True,
            object_types={"ARMATURE", "MESH"},
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_NONE",
            axis_forward="-Z",
            axis_up="Y",
            mesh_smooth_type="FACE",
            use_mesh_modifiers=True,
            use_triangles=True,
            use_tspace=True,
            add_leaf_bones=False,
            use_armature_deform_only=False,
            primary_bone_axis="Y",
            secondary_bone_axis="X",
            armature_nodetype="NULL",
            bake_anim=False,
        )
        exported.append(str(fbx_p))

    bpy.ops.wm.read_factory_settings(use_empty=True)
    for fbx_s in exported:
        fp = Path(fbx_s)
        contracts[fp.stem] = audit_ue5_fbx_contract(fp)
    return exported, contracts


def run_transfer_and_validate(
    src_path: Path, tpl_f_path: Path, out_path: Path, no_motion_repair: bool
) -> tuple[bpy.types.Object, bpy.types.Object, bpy.types.Object | None, list[bpy.types.Object], dict[str, Any]]:
    bpy.ops.wm.open_mainfile(filepath=str(tpl_f_path))
    dst_arm = find_armature(list(bpy.data.objects))
    dst_body = bpy.data.objects.get("SK_Female_MH_Body")
    dst_head = bpy.data.objects.get("SK_Female_MH_Head")
    if dst_arm is None or dst_body is None:
        raise RuntimeError("Destination template missing root armature or SK_Female_MH_Body!")
    dst_body_meshes = [o for o in (dst_body, dst_head) if o is not None]

    with bpy.data.libraries.load(str(src_path), link=False) as (data_from, data_to):
        data_to.objects = [
            n for n in data_from.objects
            if n == "root" or n in ("SK_Male_MH_Body", "SK_Male_MH_Head") or n.startswith("SK_M_")
        ]

    src_objs = []
    for o in data_to.objects:
        if o is not None:
            bpy.context.scene.collection.objects.link(o)
            src_objs.append(o)

    src_arm = next((o for o in src_objs if o.type == "ARMATURE"), None)
    src_body = next((o for o in src_objs if o.type == "MESH" and o.name.startswith("SK_Male_MH_Body")), None)
    src_head = next((o for o in src_objs if o.type == "MESH" and o.name.startswith("SK_Male_MH_Head")), None)
    src_garments = sorted([o for o in src_objs if o.type == "MESH" and o.name.startswith("SK_M_")], key=lambda o: o.name)
    if src_arm is None or src_body is None or not src_garments:
        raise RuntimeError(f"Source blend missing armature/body/garments: arm={src_arm} body={src_body} g={len(src_garments)}")
    src_body_meshes = [o for o in (src_body, src_head) if o is not None]

    for o in src_body_meshes + dst_body_meshes + src_garments:
        if o.data.shape_keys:
            for kb in o.data.shape_keys.key_blocks:
                kb.value = 0.0
    bpy.context.view_layer.update()

    from murim_auto_tailor.ops_gender_transfer import transfer_outfit_gender

    transfer_rep = transfer_outfit_gender(
        garments=src_garments, src_body_meshes=src_body_meshes, dst_body_meshes=dst_body_meshes,
        src_arm=src_arm, dst_arm=dst_arm, duplicate=True, name_suffix="_Transferred",
        smooth_iters=3, min_clearance_mm=3.2, rigid_slots=("Head",), retransfer_weights="auto",
        preserve_shape_keys=True, run_check9_cleanup=True, transfer_body_masks=True,
        finalize_modular_set=True, repair_motion_poses=(not no_motion_repair),
    )

    outfit_col = bpy.data.collections.get("Outfit_F") or bpy.data.collections.new("Outfit_F")
    if outfit_col.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(outfit_col)

    dst_garments: list[bpy.types.Object] = []
    for cname in transfer_rep["created_objects"]:
        obj = bpy.data.objects.get(cname)
        if obj is None:
            continue
        final_name = rename_m_to_f(obj.name)
        obj.name = final_name
        obj.data.name = final_name
        obj.parent = dst_arm
        obj.matrix_parent_inverse = dst_arm.matrix_world.inverted()
        for m in obj.modifiers:
            if m.type == "ARMATURE":
                m.object = dst_arm
        for c in list(obj.users_collection):
            c.objects.unlink(obj)
        outfit_col.objects.link(obj)
        if obj.data.shape_keys:
            for kb in obj.data.shape_keys.key_blocks:
                kb.value = 0.0
        dst_garments.append(obj)

    for so in src_objs:
        if so.name in bpy.data.objects:
            bpy.data.objects.remove(so, do_unlink=True)
    bpy.ops.outliner.orphans_purge(do_local_ids=True, do_linked_ids=True, do_recursive=True)
    try:
        bpy.ops.file.make_paths_relative()
    except Exception:
        pass

    set_mask_modifiers_viewport([dst_body] + dst_garments, False)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(out_path))

    from transfer.validator import build_skin_bvh, validate_garment_object

    bvh_skin = build_skin_bvh(dst_body_meshes)
    val_reports = [validate_garment_object(g, dst_arm, bvh_skin) for g in dst_garments]
    rom_audit = run_rom_penetration_audit(dst_arm, dst_body, dst_body_meshes, dst_garments)
    meta = {
        "transfer_rep": transfer_rep,
        "val_reports": val_reports,
        "total_errors": sum(len(r["errors"]) for r in val_reports),
        "total_warnings": sum(len(r["warnings"]) for r in val_reports),
        "rom_audit": rom_audit,
    }
    return dst_arm, dst_body, dst_head, dst_garments, meta
