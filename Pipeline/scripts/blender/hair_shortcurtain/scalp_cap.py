"""Watertight ScalpRoot under-cap extraction from MetaHuman Head with zero ear/edge leaks.
Exports: build_scalp_root_cap, compute_head_bvh_and_landmarks
"""
from __future__ import annotations

import math
from typing import Any

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree


def compute_head_bvh_and_landmarks(
    head_obj: bpy.types.Object, body_obj: bpy.types.Object | None
) -> dict[str, Any]:
    """Build world-space BVHTrees (meters) for SK_Male_MH_Head (skin slot 0) and body."""
    bm_h = bmesh.new()
    bm_h.from_mesh(head_obj.data)
    bm_h.transform(head_obj.matrix_world)
    bmesh.ops.delete(bm_h, geom=[f for f in bm_h.faces if f.material_index != 0], context="FACES")
    bmesh.ops.delete(bm_h, geom=[v for v in bm_h.verts if not v.link_faces], context="VERTS")
    bm_h.normal_update()
    h_pts = np.array([[v.co.x, v.co.y, v.co.z] for v in bm_h.verts], dtype=np.float64)
    z_top = float(h_pts[:, 2].max())
    z_bot = float(h_pts[:, 2].min())
    y_back = float(h_pts[:, 1].max())
    y_front = float(h_pts[:, 1].min())

    # Merge upper neck/shoulder skin of SK_Male_MH_Body into continuous head_bvh (eliminates head-neck seam!)
    body_bvh = None
    if body_obj is not None:
        bm_b = bmesh.new()
        bm_b.from_mesh(body_obj.data)
        bm_b.transform(body_obj.matrix_world)
        bm_b.normal_update()
        body_bvh = BVHTree.FromBMesh(bm_b)
        bmesh.ops.delete(bm_b, geom=[v for v in bm_b.verts if v.co.z < z_top - 0.38], context="VERTS")
        vmap = {}
        for f in bm_b.faces:
            fvs = [vmap.setdefault(v.index, bm_h.verts.new(v.co)) for v in f.verts]
            try:
                bm_h.faces.new(fvs)
            except ValueError:
                pass
        bm_b.free()
        bm_h.normal_update()

    head_bvh = BVHTree.FromBMesh(bm_h)
    bm_h.free()
    head_ctr = np.array([0.0, 0.5 * (y_front + y_back) + 0.012, z_top - 0.114], dtype=np.float64)
    ear_box = {
        "abs_x_min": 0.071,
        "y_min": -0.028,
        "y_max": 0.025,
        "z_min": z_top - 0.172,
        "z_max": z_top - 0.080,
    }
    return {
        "head_bvh": head_bvh,
        "body_bvh": body_bvh,
        "head_ctr": head_ctr,
        "z_top": z_top,
        "z_bot": z_bot,
        "y_back": y_back,
        "y_front": y_front,
        "ear_box": ear_box,
    }


def _in_ear_exclusion(pt: np.ndarray, ear_box: dict[str, float], pad: float = 0.006) -> bool:
    return (
        abs(float(pt[0])) >= (ear_box["abs_x_min"] - pad)
        and (ear_box["y_min"] - pad) <= float(pt[1]) <= (ear_box["y_max"] + pad)
        and (ear_box["z_min"] - pad) <= float(pt[2]) <= (ear_box["z_max"] + pad)
    )


def build_scalp_root_cap(
    head_obj: bpy.types.Object,
    mold_bvh: BVHTree,
    card_bvh: BVHTree | None,
    lm: dict[str, Any],
    offset_m: float = 0.0009,
) -> dict[str, Any]:
    """Extract recessed ScalpRoot triangles strictly covered by haircards & clear of ears."""
    bm = bmesh.new()
    bm.from_mesh(head_obj.data)
    bm.transform(head_obj.matrix_world)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index != 0], context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.normal_update()

    z_top = lm["z_top"]
    ear_box = lm["ear_box"]
    head_ctr = lm["head_ctr"]

    keep_faces = []
    for f in bm.faces:
        fc = np.array([f.calc_center_median().x, f.calc_center_median().y, f.calc_center_median().z])
        fn = np.array([f.normal.x, f.normal.y, f.normal.z])
        if _in_ear_exclusion(fc, ear_box, pad=0.007):
            continue
        # Anatomical hairline + nape inset so ScalpRoot stays strictly beneath haircards
        x_abs, y_v, z_v = abs(float(fc[0])), float(fc[1]), float(fc[2])
        # Forehead hairline arch (higher at center part, curving gently over temples)
        z_fore_min = (z_top - 0.062) - 0.014 * min(1.0, (x_abs / 0.065) ** 1.4)
        if y_v < -0.055 and z_v < z_fore_min:
            continue
        # Temporal/sideburn cutoff above ear & jaw
        if -0.055 <= y_v <= 0.022 and z_v < (z_top - 0.095 - 0.014 * max(0.0, -y_v / 0.055)):
            continue
        # Nape cutoff (recessed ~1.6 cm above nape hair tips so zero exposed lower rim)
        if y_v > 0.022 and z_v < (z_top - 0.168):
            continue
        # Must be covered by Tripo_HairMold outward
        ro = Vector((float(fc[0]), float(fc[1]), float(fc[2]))) + Vector((float(fn[0]), float(fn[1]), float(fn[2]))) * 0.0005
        rd = Vector((float(fn[0]), float(fn[1]), float(fn[2]))).normalized()
        if mold_bvh.ray_cast(ro, rd, 0.045)[0] is None:
            continue
        # If card_bvh is supplied, require actual haircard coverage above every kept face!
        if card_bvh is not None:
            if card_bvh.ray_cast(ro - rd * 0.002, rd, 0.045)[0] is None:
                continue
        keep_faces.append(f)

    keep_set = set(keep_faces)
    del_f = [f for f in bm.faces if f not in keep_set]
    if del_f:
        bmesh.ops.delete(bm, geom=del_f, context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")

    # Erode only true outer perimeter vertices (keep interior intact) if enough faces exist
    bm.verts.ensure_lookup_table()
    if len(bm.faces) > 400:
        bnd_verts = [v for v in bm.verts if v.is_boundary]
        erode_faces = list({f for v in bnd_verts for f in v.link_faces})
        if erode_faces and len(erode_faces) < len(bm.faces) * 0.45:
            bmesh.ops.delete(bm, geom=erode_faces, context="FACES")
            bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")

    # Keep only largest connected scalp island (discard tiny stray patches)
    visited = set()
    comps = []
    for f in bm.faces:
        if f in visited:
            continue
        stack, comp = [f], []
        visited.add(f)
        while stack:
            cf = stack.pop()
            comp.append(cf)
            for e in cf.edges:
                for nf in e.link_faces:
                    if nf not in visited:
                        visited.add(nf)
                        stack.append(nf)
        comps.append(comp)
    if len(comps) > 1:
        comps.sort(key=len, reverse=True)
        drop_f = [f for c in comps[1:] for f in c]
        bmesh.ops.delete(bm, geom=drop_f, context="FACES")
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")

    # Prune any ScalpRoot boundary vertex where ray along normal OR radial misses card_bvh (0 exposed edge verts!)
    if card_bvh is not None:
        head_bvh = lm["head_bvh"]
        for _ in range(12):
            bm.verts.ensure_lookup_table()
            bm.normal_update()
            bad_faces = set()
            for v in bm.verts:
                if not v.is_boundary:
                    continue
                n_v = v.normal.normalized() if v.normal.length > 1e-6 else (v.co - Vector(tuple(head_ctr))).normalized()
                pt_off = v.co + n_v * offset_m
                _, sn_h, _, _ = head_bvh.find_nearest(pt_off, 0.04)
                dirs = [n_v, (pt_off - Vector(tuple(head_ctr))).normalized()]
                if sn_h is not None:
                    dirs.append(sn_h.normalized())
                nloc, _, _, ndist = card_bvh.find_nearest(pt_off, 0.05)
                if any(card_bvh.ray_cast(pt_off - d * 0.002, d, 0.035)[0] is None for d in dirs) or nloc is None or float(ndist) > 0.0038:
                    for f in v.link_faces:
                        bad_faces.add(f)
            if not bad_faces:
                break
            bmesh.ops.delete(bm, geom=list(bad_faces), context="FACES")
            bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")

    # Compute boundary ring distance for soft alpha fade on outer 2 rings
    bm.verts.ensure_lookup_table()
    bm.normal_update()
    ring = {v.index: (0 if v.is_boundary else 99) for v in bm.verts}
    for r in range(4):
        for v in bm.verts:
            if ring[v.index] == r:
                for e in v.link_edges:
                    ov = e.other_vert(v)
                    if ring[ov.index] > r + 1:
                        ring[ov.index] = r + 1

    # Triangulate & offset cleanly outward by offset_m along skin normal
    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    bm.normal_update()

    verts_out = []
    uvs_per_v = []
    vcols_per_v = []
    norms_out = []
    for v in bm.verts:
        p = np.array([v.co.x, v.co.y, v.co.z], dtype=np.float64)
        n = np.array([v.normal.x, v.normal.y, v.normal.z], dtype=np.float64)
        nl = np.linalg.norm(n)
        n = n / nl if nl > 1e-6 else np.array([0.0, 0.0, 1.0])
        p_off = p + n * offset_m
        verts_out.append(p_off)
        norms_out.append(n)
        # Spherical UV clamped safely inside [0.006, 0.994] x [0.055, 0.875]
        rel = p_off - head_ctr
        az = math.atan2(float(rel[0]), -float(rel[1]))  # [-pi, pi]
        u = 0.008 + 0.984 * ((az + math.pi) / (2.0 * math.pi))
        el = math.atan2(float(rel[2]), math.hypot(float(rel[0]), float(rel[1])))
        v_uv = 0.060 + 0.810 * float(np.clip((el + 0.45) / (0.5 * math.pi + 0.45), 0.0, 1.0))
        uvs_per_v.append((u, v_uv))
        rd = ring.get(v.index, 3)
        alpha_r = 0.08 if rd == 0 else (0.55 if rd == 1 else 1.0)
        vcols_per_v.append((alpha_r, 0.5, 0.25, 1.0))

    faces_out = [[v.index for v in f.verts] for f in bm.faces]
    bm.free()
    return {
        "verts": np.array(verts_out, dtype=np.float64),
        "norms": np.array(norms_out, dtype=np.float64),
        "faces": faces_out,
        "uvs_per_v": uvs_per_v,
        "vcols_per_v": vcols_per_v,
    }
