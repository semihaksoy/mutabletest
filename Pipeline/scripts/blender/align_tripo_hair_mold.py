"""Generic Tripo 3D Hair Sculpt Mold -> MetaHuman Head Aligner CLI (Blender 5.2).
Exports: main
"""
from __future__ import annotations

import argparse
import json
import math
import os
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import bpy
import numpy as np
from mathutils import Matrix, Vector

from hair_mold.alignment import (
    apply_np_matrix,
    build_bvh_world,
    classify_scalp_vs_hanging_parts,
    detect_tripo_forward_and_parts,
    get_head_landmarks,
    run_trimmed_icp,
    world_verts_np,
)
from hair_mold.conformance import apply_anatomical_conformance_passes
from hair_mold.qa_metrics import compute_comprehensive_fit_qa
from hair_mold.render_views import hide_legacy_hair_collections, render_audit_views
from hair_mold.scalp_holes import (
    fill_enclosed_scalp_holes,
    get_vg_vert_mask,
    stitch_boundaries_and_clean_mold,
    tag_part_vertex_group,
)


def parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    p = argparse.ArgumentParser(description="Tripo 3D Hair Sculpt Mold -> MetaHuman Head Aligner")
    p.add_argument("--blend", required=True)
    p.add_argument("--glb", required=True)
    p.add_argument("--head", default="SK_Male_MH_Head")
    p.add_argument("--body", default="SK_Male_MH_Body")
    p.add_argument("--head-parts", default="")
    p.add_argument("--accessory-parts", default="")
    p.add_argument("--out-collection", default="Tripo_SculptMold")
    p.add_argument("--qa-dir", required=True)
    p.add_argument("--scalp-clear-mm", type=float, default=4.5)
    p.add_argument("--body-clear-mm", type=float, default=9.0)
    p.add_argument("--ear-clear-mm", type=float, default=2.0)
    p.add_argument("--face-clear-mm", type=float, default=1.8)
    p.add_argument("--boundary-stitch-mm", type=float, default=2.2)
    p.add_argument("--save-blend", action="store_true")
    return p.parse_args(argv)


def _decimate_accessory(acc_parts, out_col) -> list:
    if not acc_parts:
        return []
    bpy.ops.object.select_all(action="DESELECT")
    for o in acc_parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = acc_parts[0]
    if len(acc_parts) > 1:
        bpy.ops.object.join()
    acc_obj = bpy.context.view_layer.objects.active
    acc_obj.name = "Tripo_Accessory_Sculpt"

    acc_lp = acc_obj.copy()
    acc_lp.data = acc_obj.data.copy()
    acc_lp.name = "Tripo_Accessory_LowPoly"
    out_col.objects.link(acc_lp)
    acc_lp.data.calc_loop_triangles()
    cur_tris = len(acc_lp.data.loop_triangles)
    if cur_tris > 400:
        mod = acc_lp.modifiers.new("Decimate", "DECIMATE")
        mod.ratio = max(0.005, 360.0 / cur_tris)
        bpy.ops.object.select_all(action="DESELECT")
        acc_lp.select_set(True)
        bpy.context.view_layer.objects.active = acc_lp
        bpy.ops.object.modifier_apply(modifier=mod.name)
    acc_lp.hide_viewport = acc_lp.hide_render = True
    return [acc_obj]


def main() -> None:
    args = parse_args()
    bpy.ops.wm.open_mainfile(filepath=args.blend)
    scene = bpy.context.scene
    head_obj = bpy.data.objects.get(args.head)
    body_obj = bpy.data.objects.get(args.body)
    if not head_obj:
        raise RuntimeError(f"Target head object not found: {args.head}")

    if old_col := bpy.data.collections.get(args.out_collection):
        for o in list(old_col.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(old_col)
    out_col = bpy.data.collections.new(args.out_collection)
    scene.collection.children.link(out_col)

    before = set(bpy.data.objects.keys())
    bpy.ops.import_scene.gltf(filepath=args.glb)
    imported_all = [bpy.data.objects[k] for k in bpy.data.objects.keys() if k not in before]
    imported_meshes = [o for o in imported_all if o.type == "MESH"]
    bpy.context.view_layer.update()
    for o in imported_meshes:
        mw = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = mw
    for e in [o for o in imported_all if o.type != "MESH"]:
        bpy.data.objects.remove(e, do_unlink=True)

    rot_z_deg, head_parts, hair_parts, acc_parts = detect_tripo_forward_and_parts(
        imported_meshes, args.head_parts, args.accessory_parts
    )
    Rz = np.array(Matrix.Rotation(math.radians(rot_z_deg), 4, "Z"), dtype=np.float64)
    tripo_head_raw = np.vstack([world_verts_np(o) for o in head_parts])
    tripo_head_rot = apply_np_matrix(tripo_head_raw, Rz)
    t_lm, m_lm = get_head_landmarks(tripo_head_rot), get_head_landmarks(world_verts_np(head_obj))
    s0 = m_lm["ear_width"] / max(1e-6, t_lm["ear_width"])
    M_coarse = np.eye(4, dtype=np.float64)
    M_coarse[:3, :3] = s0 * Rz[:3, :3]
    M_coarse[:3, 3] = 0.5 * (m_lm["ear_mid"] + m_lm["nose"]) - s0 * (0.5 * (t_lm["ear_mid"] + t_lm["nose"]))

    z_lo, z_hi = tripo_head_rot[:, 2].min(), tripo_head_rot[:, 2].max()
    hair_bvhs = [build_bvh_world(ho) for ho in hair_parts]
    stride = max(1, len(tripo_head_raw) // 6500)
    exposed_raw = np.array(
        [pr for pr, prot in zip(tripo_head_raw[::stride], tripo_head_rot[::stride])
         if prot[2] >= z_lo + (z_hi - z_lo) * 0.12 and min(b.find_nearest(Vector(pr))[3] for b in hair_bvhs) > 0.008],
        dtype=np.float64,
    )

    mh_bvh = build_bvh_world(head_obj)
    M_icp, rms, med, p90 = run_trimmed_icp(exposed_raw, mh_bvh, M_coarse, iters=35, trim_frac=0.80)
    M_bl = Matrix(M_icp.tolist())
    for o in imported_meshes:
        o.matrix_world = M_bl @ o.matrix_world
        for c in list(o.users_collection):
            c.objects.unlink(o)
        out_col.objects.link(o)
    bpy.context.view_layer.update()

    for o in hair_parts + acc_parts:
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)

    scalp_parts, hanging_parts = classify_scalp_vs_hanging_parts(hair_parts, mh_bvh, dist_thresh_m=0.025)
    guard_stats = apply_anatomical_conformance_passes(
        scalp_parts, hanging_parts, acc_parts, head_obj, body_obj,
        scalp_clear_mm=args.scalp_clear_mm, body_clear_mm=args.body_clear_mm,
        ear_clear_mm=args.ear_clear_mm, face_clear_mm=args.face_clear_mm,
    )
    patch_obj, hole_patch_stats = fill_enclosed_scalp_holes(scalp_parts, head_obj, out_col, scalp_clear_mm=args.scalp_clear_mm)
    if patch_obj is not None:
        tag_part_vertex_group(patch_obj, "VG_ScalpPatch")
        scalp_parts.append(patch_obj)
        hair_parts.append(patch_obj)

    for o in scalp_parts:
        tag_part_vertex_group(o, "VG_ScalpCap")
    for o in hanging_parts:
        tag_part_vertex_group(o, "VG_HangingTail")

    bpy.ops.object.select_all(action="DESELECT")
    for o in hair_parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = hair_parts[0]
    bpy.ops.object.join()
    hair_mold = bpy.context.view_layer.objects.active
    hair_mold.name = "Tripo_HairMold"

    acc_merged = _decimate_accessory(acc_parts, out_col)
    stitch_boundaries_and_clean_mold(hair_mold, head_obj=head_obj, stitch_mm=args.boundary_stitch_mm, min_island_verts=300)
    for o in head_parts:
        o.name = f"Tripo_MannequinRef_{o.name}"
        o.hide_viewport = o.hide_render = True

    qa = compute_comprehensive_fit_qa(hair_mold, head_obj, body_obj)
    hair_mold.data.calc_loop_triangles()
    qa.update({
        "icp_rms_mm": round(rms * 1000.0, 2), "icp_median_mm": round(med * 1000.0, 2), "icp_p90_mm": round(p90 * 1000.0, 2),
        "guard_stats": guard_stats, "hole_patch_stats": hole_patch_stats,
        "hair_mold_verts": len(hair_mold.data.vertices), "hair_mold_tris": len(hair_mold.data.loop_triangles),
        "vg_scalp_verts": int(np.sum(get_vg_vert_mask(hair_mold, "VG_ScalpCap"))),
        "vg_hanging_verts": int(np.sum(get_vg_vert_mask(hair_mold, "VG_HangingTail"))),
        "rot_z_deg": rot_z_deg, "head_target": args.head,
    })

    os.makedirs(args.qa_dir, exist_ok=True)
    qa_json_path = os.path.join(args.qa_dir, "tripo_alignment_qa.json")
    Path(qa_json_path).write_text(json.dumps(qa, indent=2), encoding="utf-8")
    render_audit_views(scene, head_obj, body_obj, [hair_mold], acc_merged, args.qa_dir)
    hide_legacy_hair_collections(scene, args.out_collection)
    if args.save_blend:
        bpy.ops.wm.save_as_mainfile(filepath=args.blend)
    print("PIPELINE_RESULT:" + json.dumps({"ok": True, "stage": "hair_mold_align", "qa_json": qa_json_path, "icp_rms_mm": qa["icp_rms_mm"]}))


if __name__ == "__main__":
    main()
