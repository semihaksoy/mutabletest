"""CLI: Build 3-layer HairCards + ScalpRoot for Murim_ShortCurtain_01 from aligned Tripo_HairMold.
Exports: main
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

from hair_shortcurtain.cycles_render import render_cycles_turnaround, wire_hair_preview_materials
from hair_shortcurtain.flow_and_cards import build_three_layer_cards
from hair_shortcurtain.scalp_cap import build_scalp_root_cap, compute_head_bvh_and_landmarks


def parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="Build 3-Layer HairCards for Murim_ShortCurtain_01")
    ap.add_argument("--blend", required=True)
    ap.add_argument("--out-obj", default="MH_SK_Hair_Murim_ShortCurtain_01_UE59")
    ap.add_argument("--mold-obj", default="Tripo_HairMold")
    ap.add_argument("--head", default="SK_Male_MH_Head")
    ap.add_argument("--body", default="SK_Male_MH_Body")
    ap.add_argument("--tex-dir", required=True)
    ap.add_argument("--atlas", choices=["l_straight", "side_swept_fringe"], default="l_straight")
    ap.add_argument("--out-blend", default="")
    ap.add_argument("--render-dir", default="")
    ap.add_argument("--save-blend", action="store_true")
    return ap.parse_args(argv)


def _build_bvh_world(obj: bpy.types.Object) -> BVHTree:
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.transform(obj.matrix_world)
    bvh = BVHTree.FromBMesh(bm)
    bm.free()
    return bvh


def _create_combined_mesh(
    out_name: str, scalp_data: dict, card_data: dict, scalp_mat_name: str, hair_mat_name: str
) -> bpy.types.Object:
    me = bpy.data.meshes.new(out_name)
    sv, cv = scalp_data["verts"], card_data["verts"]
    n_sv = len(sv)
    all_verts = np.vstack([sv, cv]) if n_sv > 0 else cv
    all_norms = np.vstack([scalp_data["norms"], card_data["norms"]]) if n_sv > 0 else card_data["norms"]
    all_faces = list(scalp_data["faces"]) + [[vi + n_sv for vi in f] for f in card_data["faces"]]

    me.from_pydata(all_verts.tolist(), [], all_faces)
    me.update()

    m_scalp = bpy.data.materials.get(scalp_mat_name) or bpy.data.materials.new(scalp_mat_name)
    m_hair = bpy.data.materials.get(hair_mat_name) or bpy.data.materials.new(hair_mat_name)
    me.materials.append(m_scalp)
    me.materials.append(m_hair)

    n_sf = len(scalp_data["faces"])
    mat_idxs = np.empty(len(me.polygons), dtype=np.int32)
    mat_idxs[:n_sf] = 0
    mat_idxs[n_sf:] = 1
    me.polygons.foreach_set("material_index", mat_idxs)
    me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), dtype=bool))

    all_uvs = list(scalp_data["uvs_per_v"]) + list(card_data["uvs"])
    all_vcols = list(scalp_data["vcols_per_v"]) + list(card_data["vcols"])

    uv_layer = me.uv_layers.new(name="UVMap")
    uv_flat = np.empty(len(me.loops) * 2, dtype=np.float32)
    vc_attr = me.color_attributes.new(name="Col", type="BYTE_COLOR", domain="CORNER")
    vc_flat = np.empty(len(me.loops) * 4, dtype=np.float32)
    loop_norms = []
    for li, lp in enumerate(me.loops):
        vi = lp.vertex_index
        uv_flat[2 * li], uv_flat[2 * li + 1] = all_uvs[vi]
        r, g, b, a = all_vcols[vi]
        vc_flat[4 * li : 4 * li + 4] = (r, g, b, a)
        loop_norms.append(tuple(float(x) for x in all_norms[vi]))
    uv_layer.data.foreach_set("uv", uv_flat)
    vc_attr.data.foreach_set("color", vc_flat)
    me.normals_split_custom_set(loop_norms)
    me.update()
    return bpy.data.objects.new(out_name, me)


def main() -> None:
    t0 = time.perf_counter()
    args = parse_args()
    bpy.ops.wm.open_mainfile(filepath=args.blend)
    scene = bpy.context.scene
    head_obj = bpy.data.objects.get(args.head)
    body_obj = bpy.data.objects.get(args.body)
    mold_obj = bpy.data.objects.get(args.mold_obj)
    if not (head_obj and mold_obj):
        raise RuntimeError(f"Missing head={args.head} or mold={args.mold_obj}")

    # CRITICAL: Unhide Tripo_SculptMold & head before evaluating matrix_world/BVH!
    for cn in ("Tripo_SculptMold",):
        if c := bpy.data.collections.get(cn):
            c.hide_viewport = c.hide_render = False
    for o in (head_obj, body_obj, mold_obj):
        if o:
            o.hide_viewport = o.hide_render = False
    bpy.context.view_layer.update()

    lm = compute_head_bvh_and_landmarks(head_obj, body_obj)
    mold_bvh = _build_bvh_world(mold_obj)

    # 1. Build 3-layer haircards first so ScalpRoot can verify strict overhead coverage
    card_data = build_three_layer_cards(mold_bvh, lm, seed=42, atlas_mode=args.atlas)
    # Build card_bvh in world meters for ScalpRoot interior-exposure clipping
    card_tris = []
    for f in card_data["faces"]:
        card_tris.append((f[0], f[1], f[2]))
        if len(f) == 4:
            card_tris.append((f[0], f[2], f[3]))
    card_bvh = BVHTree.FromPolygons([Vector(tuple(p)) for p in card_data["verts"]], card_tris)

    # 2. Build recessed ScalpRoot under-cap strictly covered by cards & clear of ears
    scalp_data = build_scalp_root_cap(head_obj, mold_bvh, card_bvh, lm, offset_m=0.0009)

    col_name = "UE59_HairCards"
    if old_c := bpy.data.collections.get(col_name):
        for o in list(old_c.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(old_c)
    if old_o := bpy.data.objects.get(args.out_obj):
        bpy.data.objects.remove(old_o, do_unlink=True)
    hc_col = bpy.data.collections.new(col_name)
    scene.collection.children.link(hc_col)

    hair_mat_name = wire_hair_preview_materials(Path(args.tex_dir), atlas_mode=args.atlas)
    hair_obj = _create_combined_mesh(
        args.out_obj, scalp_data, card_data,
        scalp_mat_name="M_HR_Cycles_ScalpRoot",
        hair_mat_name=hair_mat_name,
    )
    hc_col.objects.link(hair_obj)

    # Hide mold and legacy grooms for clean viewport/render
    for cn in ("Tripo_SculptMold", "Grooms_Male_Hair", "Grooms_Male_Hair_LOD1",
               "Grooms_Male_Beard", "Grooms_Male_Mustache"):
        if c := bpy.data.collections.get(cn):
            c.hide_viewport = c.hide_render = True
    bpy.context.view_layer.update()

    save_path = args.out_blend or args.blend
    if args.save_blend or args.out_blend:
        bpy.ops.wm.save_as_mainfile(filepath=save_path)

    renders = []
    if args.render_dir:
        renders = render_cycles_turnaround(
            scene, hair_obj, head_obj, body_obj,
            Path(args.render_dir), Path(args.tex_dir),
            Vector(tuple(lm["head_ctr"])), atlas_mode=args.atlas,
        )

    n_tris = sum(max(1, len(p.vertices) - 2) for p in hair_obj.data.polygons)
    print("PIPELINE_RESULT:" + json.dumps({
        "ok": True, "stage": "build_shortcurtain_haircards",
        "object": hair_obj.name, "tris": n_tris, "cards": card_data["card_count"],
        "scalp_tris": len(scalp_data["faces"]), "renders": renders,
        "elapsed_sec": round(time.perf_counter() - t0, 2),
    }))


if __name__ == "__main__":
    main()
