"""Comprehensive fit, occiput exposure, body clip & nape rim-gap QA calculator.
Exports: compute_comprehensive_fit_qa
"""
from __future__ import annotations

import math

import bmesh
import numpy as np
from mathutils import Vector

from hair_mold.alignment import build_bvh_world, get_head_landmarks, world_normals_np, world_verts_np
from hair_mold.conformance import is_ear_point, is_face_point
from hair_mold.scalp_holes import (
    build_scalp_only_bvh,
    find_enclosed_scalp_holes,
    get_main_skin_shell_vert_indices,
    get_vg_vert_mask,
)


def compute_comprehensive_fit_qa(hair_mold, head_obj, body_obj) -> dict:
    """Measure clearance, occiput poke-through, body clipping, and nape rim gaps."""
    head_bvh = build_bvh_world(head_obj)
    hlm = get_head_landmarks(world_verts_np(head_obj))
    ear_z, ear_y = hlm["ear_mid"][2], hlm["ear_mid"][1]

    hair_pts, hair_nrm = world_verts_np(hair_mold), world_normals_np(hair_mold)
    hang_mask = get_vg_vert_mask(hair_mold, "VG_HangingTail")
    scalp_mask = get_vg_vert_mask(hair_mold, "VG_ScalpCap")
    has_vg = bool(np.any(scalp_mask))
    step = max(1, len(hair_pts) // 90000)

    ear_pen, face_pen, scalp_outer_pen = [], [], []
    nape_bins_L, nape_bins_R, nape_bins_back = {}, {}, {}

    for idx in range(0, len(hair_pts), step):
        p = hair_pts[idx]
        v = Vector((p[0], p[1], p[2]))
        loc, norm, _, dist = head_bvh.find_nearest(v)
        if loc is None:
            continue
        sd = (v - loc).dot(norm)
        if is_ear_point(loc, hlm):
            if sd < 0.0:
                ear_pen.append(sd)
        elif is_face_point(loc, hlm):
            if sd < 0.0:
                face_pen.append(sd)
        elif (loc.y > ear_y - 0.015 or loc.z > ear_z + 0.030) and dist < 0.03:
            if float(hair_nrm[idx, 0] * norm.x + hair_nrm[idx, 1] * norm.y + hair_nrm[idx, 2] * norm.z) > 0.25 and sd < 0.0:
                scalp_outer_pen.append(sd)

        if (not has_vg or scalp_mask[idx]) and p[1] > ear_y - 0.005 and (ear_z - 0.095) < p[2] < (ear_z - 0.005) and dist < 0.028 and not is_ear_point(loc, hlm):
            k = (int(math.floor(p[0] / 0.012)), int(math.floor(p[2] / 0.012)))
            sd_mm = sd * 1000.0
            if p[0] > 0.025:
                nape_bins_L[k] = min(nape_bins_L.get(k, 999.0), sd_mm)
            elif p[0] < -0.025:
                nape_bins_R[k] = min(nape_bins_R.get(k, 999.0), sd_mm)
            else:
                nape_bins_back[k] = min(nape_bins_back.get(k, 999.0), sd_mm)

    scalp_only_bvh = build_scalp_only_bvh(hair_mold)
    bm_h = bmesh.new()
    bm_h.from_mesh(head_obj.data)
    bm_h.transform(head_obj.matrix_world)
    bm_h.normal_update()
    bm_h.verts.ensure_lookup_table()
    skin_indices = get_main_skin_shell_vert_indices(bm_h)
    hole_comps, _, _, _ = find_enclosed_scalp_holes(bm_h, skin_indices, scalp_only_bvh, hlm)

    occiput_exposed = 0
    for vi in skin_indices:
        v = bm_h.verts[vi]
        if v.co.y > ear_y + 0.015 and v.co.z > ear_z - 0.045 and not is_ear_point(v.co, hlm):
            if scalp_only_bvh.ray_cast(v.co + v.normal * 0.0005, v.normal, 0.06)[0] is None and scalp_only_bvh.find_nearest(v.co)[3] < 0.030:
                occiput_exposed += 1
    bm_h.free()

    hanging_body_pen = []
    if body_obj is not None:
        body_bvh = build_bvh_world(body_obj)
        has_hang = bool(np.any(hang_mask))
        for idx in range(0, len(hair_pts), step):
            if (has_hang and not hang_mask[idx]) or hair_pts[idx, 2] > ear_z:
                continue
            v = Vector((hair_pts[idx, 0], hair_pts[idx, 1], hair_pts[idx, 2]))
            loc, norm, _, dist = body_bvh.find_nearest(v)
            if loc is not None and dist < 0.045 and (v - loc).dot(norm) < 0.0:
                hanging_body_pen.append((v - loc).dot(norm))

    def bin_summary(d):
        if not d:
            return {"bins": 0, "med_mm": 0.0, "max_mm": 0.0}
        vals = list(d.values())
        return {
            "bins": len(vals),
            "med_mm": round(float(np.median(vals)), 2),
            "p90_mm": round(float(np.percentile(vals, 90)), 2),
            "max_mm": round(float(max(vals)), 2),
        }

    return {
        "sampled_hair_verts": int((len(hair_pts) + step - 1) // step),
        "ear_clip_count": len(ear_pen),
        "ear_max_pen_mm": round(float(-min(ear_pen) * 1000.0), 2) if ear_pen else 0.0,
        "face_clip_count": len(face_pen),
        "face_max_pen_mm": round(float(-min(face_pen) * 1000.0), 2) if face_pen else 0.0,
        "hanging_body_clip_count": len(hanging_body_pen),
        "hanging_body_max_pen_mm": round(float(-min(hanging_body_pen) * 1000.0), 2) if hanging_body_pen else 0.0,
        "scalp_outer_pen_count": len(scalp_outer_pen),
        "enclosed_scalp_hole_count": len(hole_comps),
        "enclosed_scalp_hole_verts": sum(len(c) for c in hole_comps),
        "occiput_exposed_head_verts_no_ponytail": occiput_exposed,
        "nape_rim_gap_left": bin_summary(nape_bins_L),
        "nape_rim_gap_right": bin_summary(nape_bins_R),
        "nape_rim_gap_center": bin_summary(nape_bins_back),
    }
