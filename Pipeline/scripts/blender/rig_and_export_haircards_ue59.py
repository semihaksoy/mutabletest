"""Generic HairCard Rigging, KawaiiPhysics Bone Chain, Morph Baking, LOD1 & UE 5.9 FBX Export CLI.
Exports: main
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
SCRIPTS_ROOT = SCRIPT_DIR.parent
for p in (str(SCRIPT_DIR), str(SCRIPTS_ROOT)):
    if p not in sys.path:
        sys.path.insert(0, p)

import bpy
from mathutils import Matrix

from hair_rig.bone_skinning import add_tail_bones_to_armature, detect_tail_islands_and_spine, skin_hair_mesh
from hair_rig.mesh_builder import build_ue59_rigged_mesh
from hair_rig.morph_and_lod import bake_all_morphs_and_underhat, optimize_lod1_scalp
from hair_rig.stress_and_export import export_fbx, render_deformation_stress, roundtrip_verify_fbx


def parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    p = argparse.ArgumentParser(description="HairCard Rig + Morph + LOD1 + UE 5.9 FBX Export CLI")
    p.add_argument("--blend", required=True)
    p.add_argument("--hair-obj", default="MH_SK_Hair_Murim_HighPonytail_01_UE59")
    p.add_argument("--out-name", default="MH_SK_Hair_Murim_HighPonytail_01")
    p.add_argument("--head", default="SK_Male_MH_Head")
    p.add_argument("--body", default="SK_Male_MH_Body")
    p.add_argument("--armature", default="root")
    p.add_argument("--hair-mat", default="M_HE_Hair_L_Straight_Attr")
    p.add_argument("--scalp-mat", default="M_HR_Cycles_ScalpRoot")
    p.add_argument("--acc-mat", default="M_Acc_ClothWrap_Charcoal")
    p.add_argument("--out-dir", required=True)
    p.add_argument("--qa-dir", required=True)
    p.add_argument("--no-tail-bones", action="store_true")
    p.add_argument("--lod1-row-keep", type=float, default=0.72)
    p.add_argument("--export-lod2", action="store_true")
    p.add_argument("--lod2-row-keep", type=float, default=0.30)
    p.add_argument("--lod2-prune", type=float, default=0.26)
    p.add_argument("--lod2-width-boost", type=float, default=0.14)
    p.add_argument("--save-blend", action="store_true")
    return p.parse_args(argv)


def _strip_unused_material_slots(me: bpy.types.Mesh) -> None:
    used = sorted({int(p.material_index) for p in me.polygons})
    if len(used) == len(me.materials):
        return
    old_mats = list(me.materials)
    remap = {old_i: new_i for new_i, old_i in enumerate(used)}
    for p in me.polygons:
        p.material_index = remap[int(p.material_index)]
    me.materials.clear()
    for old_i in used:
        me.materials.append(old_mats[old_i])
    me.update()


def main() -> None:
    t0 = time.perf_counter()
    args = parse_args()
    from hair_mold import alignment as mth
    from mh_qa.haircard_lod_generator import generate_strip_aware_lod
    out_dir, qa_dir = Path(args.out_dir).resolve(), Path(args.qa_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    qa_dir.mkdir(parents=True, exist_ok=True)

    bpy.ops.wm.open_mainfile(filepath=args.blend)
    scene = bpy.context.scene
    arm = bpy.data.objects.get(args.armature)
    head_obj = bpy.data.objects.get(args.head)
    body_obj = bpy.data.objects.get(args.body)
    src_hair = bpy.data.objects.get(args.hair_obj)
    if not (arm and head_obj and src_hair):
        raise RuntimeError(f"Missing required objects: arm={args.armature}, head={args.head}, hair={args.hair_obj}")

    for o in (arm, head_obj, body_obj, src_hair):
        if o:
            o.hide_viewport = o.hide_render = False
            for c in o.users_collection:
                c.hide_viewport = c.hide_render = False
    bpy.context.view_layer.update()

    col_name = "UE59_Rigged_Export"
    if old_c := bpy.data.collections.get(col_name):
        for o in list(old_c.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(old_c)
    for nm in (args.out_name, f"{args.out_name}_LOD1", f"{args.out_name}_LOD2"):
        for o in list(bpy.data.objects):
            if o.name == nm or o.name.startswith(nm + "."):
                bpy.data.objects.remove(o, do_unlink=True)
    exp_col = bpy.data.collections.new(col_name)
    scene.collection.children.link(exp_col)

    lod0_obj, kind_to_idx = build_ue59_rigged_mesh(
        src_hair, arm, head_obj, args.out_name, args.hair_mat, args.scalp_mat, args.acc_mat, mth
    )
    exp_col.objects.link(lod0_obj)
    bpy.context.view_layer.update()

    tail_vset, spine_cm, p_tie_cm, ear_mid_cm, top_z_cm = detect_tail_islands_and_spine(
        lod0_obj, arm, head_obj, kind_to_idx, mth
    )
    added_bones = add_tail_bones_to_armature(arm, spine_cm) if (not args.no_tail_bones and spine_cm is not None) else []
    if args.no_tail_bones:
        spine_cm = None

    skin_hair_mesh(lod0_obj, tail_vset, spine_cm, p_tie_cm, ear_mid_cm)
    morph_cnt = bake_all_morphs_and_underhat(
        lod0_obj, head_obj, arm, tail_vset, p_tie_cm, ear_mid_cm, top_z_cm, kind_to_idx
    )
    render_deformation_stress(scene, arm, head_obj, body_obj, lod0_obj, qa_dir, mth)

    lod1_obj, lod1_meta = generate_strip_aware_lod(
        lod0_obj, out_name=f"{args.out_name}_LOD1", row_keep_ratio=args.lod1_row_keep,
        prune_flyaway_frac=0.0, prune_inner_frac=0.0, width_boost=0.06, min_rows=5, link_to_scene=False,
    )
    exp_col.objects.link(lod1_obj)
    lod1_obj.parent, lod1_obj.parent_type = arm, "OBJECT"
    lod1_obj.matrix_parent_inverse = Matrix.Identity(4)
    if not any(m.type == "ARMATURE" for m in lod1_obj.modifiers):
        lod1_obj.modifiers.new(name="Armature", type="ARMATURE").object = arm
    optimize_lod1_scalp(lod1_obj, lod1_meta, exp_col, arm, head_obj, p_tie_cm, ear_mid_cm, top_z_cm)

    lod0_fbx, lod1_fbx = out_dir / f"{args.out_name}_LOD0.fbx", out_dir / f"{args.out_name}_LOD1.fbx"
    export_fbx(arm, lod0_obj, lod0_fbx)
    export_fbx(arm, lod1_obj, lod1_fbx)

    lod2_obj, lod2_meta, rt2 = None, None, None
    if args.export_lod2:
        lod2_obj, lod2_meta = generate_strip_aware_lod(
            lod0_obj, out_name=f"{args.out_name}_LOD2", row_keep_ratio=args.lod2_row_keep,
            prune_flyaway_frac=args.lod2_prune, prune_inner_frac=0.0,
            width_boost=args.lod2_width_boost, min_rows=3, drop_scalp=True, link_to_scene=False,
        )
        _strip_unused_material_slots(lod2_obj.data)
        exp_col.objects.link(lod2_obj)
        lod2_obj.parent, lod2_obj.parent_type = arm, "OBJECT"
        lod2_obj.matrix_parent_inverse = Matrix.Identity(4)
        if not any(m.type == "ARMATURE" for m in lod2_obj.modifiers):
            lod2_obj.modifiers.new(name="Armature", type="ARMATURE").object = arm
        lod2_fbx = out_dir / f"{args.out_name}_LOD2.fbx"
        export_fbx(arm, lod2_obj, lod2_fbx)

    if args.save_blend:
        for cn in ("Stage1_Blockout", "Stage2_BaseVolume", "Grooms_Male_Hair", "Grooms_Male_Hair_LOD1", "Tripo_SculptMold", "UE59_HairCards"):
            if c := bpy.data.collections.get(cn):
                c.hide_viewport = c.hide_render = True
        lod1_obj.hide_viewport = lod1_obj.hide_render = True
        if lod2_obj is not None:
            lod2_obj.hide_viewport = lod2_obj.hide_render = True
        bpy.ops.wm.save_as_mainfile(filepath=args.blend)

    rt0, rt1 = roundtrip_verify_fbx(lod0_fbx), roundtrip_verify_fbx(lod1_fbx)
    if args.export_lod2:
        rt2 = roundtrip_verify_fbx(out_dir / f"{args.out_name}_LOD2.fbx")
    report = {
        "asset_name": args.out_name,
        "elapsed_sec": round(time.perf_counter() - t0, 2),
        "added_tail_bones": added_bones,
        "morph_targets_baked": morph_cnt,
        "lod1_meta": lod1_meta,
        "lod2_meta": lod2_meta,
        "roundtrip_lod0": rt0,
        "roundtrip_lod1": rt1,
        "roundtrip_lod2": rt2,
    }
    rep_path = qa_dir / f"{args.out_name}_rig_export_report.json"
    rep_path.write_text(json.dumps(report, indent=2), encoding="utf-8")
    res = {"ok": True, "stage": "hair_rig_export", "report": str(rep_path), "tris_lod0": rt0["tris"], "tris_lod1": rt1["tris"]}
    if rt2 is not None:
        res["tris_lod2"] = rt2["tris"]
    print("PIPELINE_RESULT:" + json.dumps(res))


if __name__ == "__main__":
    main()
