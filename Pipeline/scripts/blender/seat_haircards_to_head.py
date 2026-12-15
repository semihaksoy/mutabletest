"""Seat floating haircard islands rigidly onto a base HeadSkin mesh while preserving curl shape & morph targets.
Exports: seat_haircard_fbx, main
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

import bmesh
import bpy
import numpy as np
from mathutils import Vector, bvhtree


def _extract_head_bvh(head_fbx: Path) -> bvhtree.BVHTree:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(head_fbx))
    head_obj = next((o for o in bpy.data.objects if o.type == "MESH"), None)
    if head_obj is None:
        raise RuntimeError(f"No mesh found in head FBX: {head_fbx}")

    bm = bmesh.new()
    bm.from_mesh(head_obj.data)
    bm.transform(head_obj.matrix_world)
    head_slots = {i for i, m in enumerate(head_obj.data.materials) if m and "headskin" in m.name.lower()}
    if head_slots:
        del_faces = [f for f in bm.faces if f.material_index not in head_slots]
        if del_faces:
            bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    verts = [tuple(v.co) for v in bm.verts]
    polys = [tuple(v.index for v in f.verts) for f in bm.faces]
    bm.free()
    return bvhtree.BVHTree.FromPolygons(verts, polys)


def _find_vertex_islands(me: bpy.types.Mesh) -> list[list[int]]:
    adj: list[list[int]] = [[] for _ in range(len(me.vertices))]
    for e in me.edges:
        a, b = int(e.vertices[0]), int(e.vertices[1])
        adj[a].append(b)
        adj[b].append(a)
    visited = bytearray(len(me.vertices))
    islands: list[list[int]] = []
    for i in range(len(me.vertices)):
        if visited[i]:
            continue
        stack = [i]
        visited[i] = 1
        comp: list[int] = []
        while stack:
            u = stack.pop()
            comp.append(u)
            for nb in adj[u]:
                if not visited[nb]:
                    visited[nb] = 1
                    stack.append(nb)
        islands.append(comp)
    return islands


def _measure_fit(me: bpy.types.Mesh, mw, head_bvh: bvhtree.BVHTree, islands: list[list[int]]) -> dict[str, Any]:
    all_out_mm: list[float] = []
    island_min_mm: list[float] = []
    buried = 0
    for comp in islands:
        best = 1e9
        for vi in comp:
            wp = mw @ me.vertices[vi].co
            loc, nrm, _, dist = head_bvh.find_nearest(wp)
            d_mm = float(dist) * 1000.0
            signed = (wp - loc).dot(nrm)
            if signed < -0.0015:
                buried += 1
            out_mm = 0.0 if signed < -0.0005 else d_mm
            all_out_mm.append(out_mm)
            if out_mm < best:
                best = out_mm
        island_min_mm.append(best)
    ad = np.array(all_out_mm, dtype=np.float64)
    imd = np.array(island_min_mm, dtype=np.float64)
    return {
        "vert_p05_mm": round(float(np.percentile(ad, 5)), 2),
        "vert_p10_mm": round(float(np.percentile(ad, 10)), 2),
        "vert_p25_mm": round(float(np.percentile(ad, 25)), 2),
        "island_root_med_mm": round(float(np.median(imd)), 2),
        "island_root_p90_mm": round(float(np.percentile(imd, 90)), 2),
        "floating_islands_gt3mm": int((imd > 3.0).sum()),
        "buried_vert_pct": round(100.0 * buried / max(1, len(all_out_mm)), 2),
    }


def seat_haircard_fbx(
    head_fbx: Path,
    hair_fbx: Path,
    out_fbx: Path,
    embed_mm: float = 0.4,
    float_threshold_mm: float = 0.6,
    max_shift_mm: float = 18.0,
) -> dict[str, Any]:
    head_bvh = _extract_head_bvh(head_fbx)

    # Load hair FBX into a 100% clean factory scene (zero .001 naming collisions)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(hair_fbx))
    arm = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    hair_obj = next((o for o in bpy.data.objects if o.type == "MESH"), None)
    if arm is None or hair_obj is None:
        raise RuntimeError(f"Missing armature or mesh in hair FBX: {hair_fbx}")

    me: bpy.types.Mesh = hair_obj.data
    mw = hair_obj.matrix_world.copy()
    mw_inv_rot = mw.inverted().to_3x3()
    islands = _find_vertex_islands(me)
    before = _measure_fit(me, mw, head_bvh, islands)

    embed_m = embed_mm / 1000.0
    max_shift_m = max_shift_mm / 1000.0
    sk_blocks = list(me.shape_keys.key_blocks) if me.shape_keys else []
    seated_count = 0

    for comp in islands:
        best_out = 1e9
        best_wp = None
        best_loc = None
        best_nrm = None
        for vi in comp:
            wp = mw @ me.vertices[vi].co
            loc, nrm, _, dist = head_bvh.find_nearest(wp)
            signed = (wp - loc).dot(nrm)
            out_m = 0.0 if signed < -0.0005 else float(dist)
            if out_m < best_out:
                best_out = out_m
                best_wp = wp
                best_loc = loc
                best_nrm = nrm

        if best_wp is None or (best_out * 1000.0) <= float_threshold_mm:
            continue

        # Target root slightly tucked into scalp (-embed_m along outward normal)
        target_root = best_loc - best_nrm * embed_m
        world_delta = target_root - best_wp
        if world_delta.length > max_shift_m:
            world_delta = world_delta.normalized() * max_shift_m

        # Guard against burying the opposite tip of a curved island deep inside the skull
        worst_pen_m = 0.0
        for vi in comp:
            wp_new = (mw @ me.vertices[vi].co) + world_delta
            loc2, nrm2, _, _ = head_bvh.find_nearest(wp_new)
            signed2 = (wp_new - loc2).dot(nrm2)
            if signed2 < -0.0022:
                worst_pen_m = max(worst_pen_m, (-signed2) - 0.0022)
        if worst_pen_m > 0.0 and world_delta.length > 1e-6:
            pull_back = min(worst_pen_m, world_delta.length * 0.6)
            world_delta = world_delta.normalized() * max(0.0, world_delta.length - pull_back)

        local_delta = mw_inv_rot @ world_delta
        for vi in comp:
            me.vertices[vi].co += local_delta
        for kb in sk_blocks:
            for vi in comp:
                kb.data[vi].co += local_delta
        seated_count += 1

    me.update()
    after = _measure_fit(me, mw, head_bvh, islands)

    out_fbx.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    hair_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(
        filepath=str(out_fbx),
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
        colors_type="SRGB",
        path_mode="STRIP",
        embed_textures=False,
        bake_anim=False,
    )

    result = {
        "hair_fbx": str(hair_fbx),
        "out_fbx": str(out_fbx),
        "islands_total": len(islands),
        "islands_seated": seated_count,
        "shape_keys_preserved": len(sk_blocks),
        "before": before,
        "after": after,
    }
    print("PIPELINE_RESULT:" + json.dumps(result))
    return result


def main() -> int:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="Seat floating haircard islands onto Base HeadSkin.")
    ap.add_argument("--head-fbx", required=True, type=Path)
    ap.add_argument("--hair-fbx", required=True, type=Path)
    ap.add_argument("--out-fbx", required=True, type=Path)
    ap.add_argument("--embed-mm", type=float, default=0.4)
    args = ap.parse_args(argv)
    seat_haircard_fbx(args.head_fbx, args.hair_fbx, args.out_fbx, embed_mm=args.embed_mm)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
