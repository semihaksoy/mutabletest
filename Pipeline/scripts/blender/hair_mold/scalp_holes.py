"""Enclosed scalp hole detection/filling, boundary stitching & vertex-group helpers.
Exports: get_main_skin_shell_vert_indices, is_forehead_bang_zone, find_enclosed_scalp_holes,
         fill_enclosed_scalp_holes, stitch_boundaries_and_clean_mold, tag_part_vertex_group,
         get_vg_vert_mask, build_scalp_only_bvh
"""
from __future__ import annotations

import bmesh
import bpy
import numpy as np
from mathutils.bvhtree import BVHTree

from hair_mold.alignment import build_bvh_world, get_head_landmarks, world_verts_np
from hair_mold.conformance import is_ear_point, is_face_point


def get_main_skin_shell_vert_indices(bm_head):
    bm_head.verts.ensure_lookup_table()
    visited, best_comp = set(), set()
    for v in bm_head.verts:
        if v.index in visited:
            continue
        comp, q = set(), [v]
        visited.add(v.index)
        while q:
            cur = q.pop()
            comp.add(cur.index)
            for e in cur.link_edges:
                ov = e.other_vert(cur)
                if ov.index not in visited:
                    visited.add(ov.index)
                    q.append(ov)
        if len(comp) > len(best_comp):
            best_comp = comp
    return best_comp


def is_forehead_bang_zone(loc, hlm):
    return (loc.y < hlm["ear_mid"][1] - 0.035) and (loc.z < hlm["mx"][2] - 0.038)


def find_enclosed_scalp_holes(bm_head, skin_indices, scalp_bvh, hlm, min_hole_verts=1):
    ear_z = hlm["ear_mid"][2]
    covered, inner_dist, outer_dist = set(), {}, {}
    for vi in skin_indices:
        v = bm_head.verts[vi]
        hit_out, _, _, d_in = scalp_bvh.ray_cast(v.co + v.normal * 0.0005, v.normal, 0.06)
        if hit_out is not None:
            covered.add(vi)
            inner_dist[vi] = d_in
            hit_in, _, _, d_from_out = scalp_bvh.ray_cast(v.co + v.normal * 0.045, -v.normal, 0.045)
            outer_dist[vi] = max(d_in, 0.045 - d_from_out) if hit_in is not None else d_in

    visited, hole_comps = set(), []
    for vi in skin_indices:
        if vi in covered or vi in visited:
            continue
        comp, q = [], [bm_head.verts[vi]]
        visited.add(vi)
        touches_boundary = touches_excluded = False
        min_z = 1e9
        while q:
            cur = q.pop()
            comp.append(cur.index)
            if cur.is_boundary:
                touches_boundary = True
            if is_face_point(cur.co, hlm) or is_ear_point(cur.co, hlm) or is_forehead_bang_zone(cur.co, hlm):
                touches_excluded = True
            min_z = min(min_z, cur.co.z)
            for e in cur.link_edges:
                ov = e.other_vert(cur)
                if ov.index in skin_indices and ov.index not in covered and ov.index not in visited:
                    visited.add(ov.index)
                    q.append(ov)
        if (not touches_boundary) and (not touches_excluded) and (min_z > ear_z - 0.085) and (min_hole_verts <= len(comp) < 2500):
            hole_comps.append(comp)
    return hole_comps, covered, inner_dist, outer_dist


def fill_enclosed_scalp_holes(scalp_parts, head_obj, out_col, scalp_clear_mm=4.5):
    if not scalp_parts:
        return None, {"holes_found": 0, "hole_head_verts": 0, "patch_verts": 0, "patch_tris": 0}

    bm_s = bmesh.new()
    for so in scalp_parts:
        tmp = bmesh.new()
        tmp.from_mesh(so.data)
        tmp.transform(so.matrix_world)
        me_tmp = bpy.data.meshes.new("_TmpScalpMerge")
        tmp.to_mesh(me_tmp)
        tmp.free()
        bm_s.from_mesh(me_tmp)
        bpy.data.meshes.remove(me_tmp)
    scalp_bvh = BVHTree.FromBMesh(bm_s)
    bm_s.free()

    hlm = get_head_landmarks(world_verts_np(head_obj))
    head_bvh = build_bvh_world(head_obj)
    bm_h = bmesh.new()
    bm_h.from_mesh(head_obj.data)
    bm_h.transform(head_obj.matrix_world)
    bm_h.normal_update()
    bm_h.verts.ensure_lookup_table()
    bm_h.faces.ensure_lookup_table()

    skin_indices = get_main_skin_shell_vert_indices(bm_h)
    hole_comps, _, inner_dist, outer_dist = find_enclosed_scalp_holes(bm_h, skin_indices, scalp_bvh, hlm)
    if not hole_comps:
        bm_h.free()
        return None, {"holes_found": 0, "hole_head_verts": 0, "patch_verts": 0, "patch_tris": 0}

    hole_set = {vi for comp in hole_comps for vi in comp}
    ring1 = {e.other_vert(bm_h.verts[vi]).index for vi in hole_set for e in bm_h.verts[vi].link_edges} & skin_indices - hole_set
    ring2 = {e.other_vert(bm_h.verts[vi]).index for vi in ring1 for e in bm_h.verts[vi].link_edges} & skin_indices - hole_set - ring1
    patch_v_indices = hole_set | ring1 | ring2
    min_hole_offset = max(0.0050, (scalp_clear_mm + 0.5) / 1000.0)

    offsets = {}
    for vi in ring1:
        offsets[vi] = max(min_hole_offset, min(0.0105, outer_dist.get(vi, min_hole_offset) - 0.0005))
    for vi in ring2:
        offsets[vi] = max(0.0028, min(0.0065, min(inner_dist.get(vi, min_hole_offset), outer_dist.get(vi, min_hole_offset) - 0.0022)))
    avg_r1 = float(np.mean([offsets[vi] for vi in ring1])) if ring1 else min_hole_offset
    for vi in hole_set:
        offsets[vi] = max(min_hole_offset, avg_r1)
    for _ in range(50):
        new_off = {}
        for vi in hole_set:
            vals = [offsets[e.other_vert(bm_h.verts[vi]).index] for e in bm_h.verts[vi].link_edges if e.other_vert(bm_h.verts[vi]).index in offsets]
            if vals:
                new_off[vi] = max(min_hole_offset, sum(vals) / len(vals))
        offsets.update(new_off)

    bm_p = bmesh.new()
    v_map = {vi: bm_p.verts.new(bm_h.verts[vi].co + bm_h.verts[vi].normal * offsets[vi]) for vi in patch_v_indices}
    bm_p.verts.ensure_lookup_table()
    for f in bm_h.faces:
        if all(v.index in v_map for v in f.verts):
            try:
                bm_p.faces.new([v_map[v.index] for v in f.verts])
            except ValueError:
                pass
    bm_h.free()
    bmesh.ops.recalc_face_normals(bm_p, faces=bm_p.faces)

    me_p = bpy.data.meshes.new("Tripo_ScalpHolePatch")
    bm_p.to_mesh(me_p)
    bm_p.free()
    patch_obj = bpy.data.objects.new("Tripo_ScalpHolePatch", me_p)
    out_col.objects.link(patch_obj)
    sub = patch_obj.modifiers.new("Subsurf", "SUBSURF")
    sub.levels = sub.render_levels = 2
    bpy.ops.object.select_all(action="DESELECT")
    patch_obj.select_set(True)
    bpy.context.view_layer.objects.active = patch_obj
    bpy.ops.object.modifier_apply(modifier=sub.name)

    bm_chk = bmesh.new()
    bm_chk.from_mesh(patch_obj.data)
    bm_chk.verts.ensure_lookup_table()
    boundary_set = {v.index for v in bm_chk.verts if v.is_boundary}
    for v in bm_chk.verts:
        loc, hn, _, _ = head_bvh.find_nearest(v.co)
        if loc is not None:
            sd = (v.co - loc).dot(hn)
            req = 0.0026 if v.index in boundary_set else (scalp_clear_mm / 1000.0)
            if sd < req:
                v.co += hn * (req - sd + 0.0004)
    for f in bm_chk.faces:
        loc, hn, _, _ = head_bvh.find_nearest(f.calc_center_median())
        if loc is not None and f.normal.dot(hn) < 0.0:
            f.normal_flip()
    bm_chk.to_mesh(patch_obj.data)
    bm_chk.free()
    for p in patch_obj.data.polygons:
        p.use_smooth = True
    patch_obj.data.update()
    patch_obj.data.calc_loop_triangles()

    return patch_obj, {
        "holes_found": len(hole_comps),
        "hole_head_verts": len(hole_set),
        "patch_verts": len(patch_obj.data.vertices),
        "patch_tris": len(patch_obj.data.loop_triangles),
    }


def tag_part_vertex_group(obj, vg_name: str) -> None:
    vg = obj.vertex_groups.get(vg_name) or obj.vertex_groups.new(name=vg_name)
    all_idx = list(range(len(obj.data.vertices)))
    if all_idx:
        vg.add(all_idx, 1.0, "REPLACE")


def get_vg_vert_mask(obj, vg_name: str) -> np.ndarray:
    mask = np.zeros(len(obj.data.vertices), dtype=bool)
    vg = obj.vertex_groups.get(vg_name)
    if vg is None:
        return mask
    for v in obj.data.vertices:
        if any(g.group == vg.index and g.weight > 0.5 for g in v.groups):
            mask[v.index] = True
    return mask


def build_scalp_only_bvh(hair_mold):
    if hair_mold.vertex_groups.get("VG_HangingTail") is None:
        return build_bvh_world(hair_mold)
    hang_mask = get_vg_vert_mask(hair_mold, "VG_HangingTail")
    scalp_mask = get_vg_vert_mask(hair_mold, "VG_ScalpCap")
    bm = bmesh.new()
    bm.from_mesh(hair_mold.data)
    bm.transform(hair_mold.matrix_world)
    bm.verts.ensure_lookup_table()
    del_f = [f for f in bm.faces if all(hang_mask[v.index] and not scalp_mask[v.index] for v in f.verts)]
    if del_f:
        bmesh.ops.delete(bm, geom=del_f, context="FACES")
    bvh = BVHTree.FromBMesh(bm)
    bm.free()
    return bvh


def stitch_boundaries_and_clean_mold(hair_mold, head_obj=None, stitch_mm=2.2, min_island_verts=300):
    bm = bmesh.new()
    bm.from_mesh(hair_mold.data)
    before_v = len(bm.verts)
    if stitch_mm > 0.0:
        bverts = [v for v in bm.verts if v.is_boundary]
        if bverts:
            bmesh.ops.remove_doubles(bm, verts=bverts, dist=stitch_mm / 1000.0)
    after_stitch_v = len(bm.verts)

    bm.verts.ensure_lookup_table()
    visited, to_del = set(), []
    for v in bm.verts:
        if v.index in visited:
            continue
        comp, q = [], [v]
        visited.add(v.index)
        while q:
            cur = q.pop()
            comp.append(cur)
            for e in cur.link_edges:
                ov = e.other_vert(cur)
                if ov.index not in visited:
                    visited.add(ov.index)
                    q.append(ov)
        if len(comp) < min_island_verts:
            to_del.extend(comp)
    dropped_v = len(to_del)
    if to_del:
        bmesh.ops.delete(bm, geom=to_del, context="VERTS")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(hair_mold.data)
    bm.free()

    if head_obj is not None and hair_mold.vertex_groups.get("VG_ScalpPatch") is not None:
        patch_mask = get_vg_vert_mask(hair_mold, "VG_ScalpPatch")
        if np.any(patch_mask):
            head_bvh = build_bvh_world(head_obj)
            bm_fix = bmesh.new()
            bm_fix.from_mesh(hair_mold.data)
            bm_fix.verts.ensure_lookup_table()
            mw, rot3 = hair_mold.matrix_world, hair_mold.matrix_world.to_3x3().normalized()
            flipped = 0
            for f in bm_fix.faces:
                if all(patch_mask[v.index] for v in f.verts):
                    loc, hn, _, _ = head_bvh.find_nearest(mw @ f.calc_center_median())
                    if loc is not None and (rot3 @ f.normal).normalized().dot(hn) < 0.0:
                        f.normal_flip()
                        flipped += 1
            if flipped > 0:
                bm_fix.to_mesh(hair_mold.data)
            bm_fix.free()

    for p in hair_mold.data.polygons:
        p.use_smooth = True
    hair_mold.data.update()
    return before_v, after_stitch_v, dropped_v
