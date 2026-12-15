"""Haircard connected-island decomposition and per-island geometry/spine/curvature/skin metrics.
Exports: collect_island_metrics, build_haircard_bvh
"""
from __future__ import annotations

import math
from typing import Any

import bmesh
import bpy
import numpy as np
from mathutils import Vector, bvhtree

from hair_audit.skin_bvh import classify_region


def _min_skin_dist_mm(skin_bvh, p_arr: np.ndarray) -> float:
    if skin_bvh is None or len(p_arr) == 0:
        return 0.0
    ds = [float(h[3]) * 1000.0 for pt in p_arr if (h := skin_bvh.find_nearest(Vector((float(pt[0]), float(pt[1]), float(pt[2]))), 1.0))[0] is not None]
    return min(ds) if ds else 999.0


def _measure_spine_curvature(pts, v_per_vert, v_span_i, root_at_low_v, card_len_m, skin_bvh):
    max_bend = max_shaft = max_arch = max_jump = 0.0
    is_kink = is_arch = is_wave = False
    spine_segs = 0
    spine_arr = np.zeros((0, 3), dtype=np.float64)
    arc_len_m, mean_w_m = card_len_m, 0.02
    if not (v_span_i > 1e-4 and len(pts) >= 6):
        return spine_arr, arc_len_m, mean_w_m, spine_segs, max_bend, max_shaft, max_arch, max_jump, is_kink, is_arch, is_wave

    order = np.argsort(v_per_vert)
    v_sorted, p_sorted = v_per_vert[order], pts[order]
    row_tol = max(1e-4, 0.005 * v_span_i)
    rows_pts: list[list[np.ndarray]] = [[p_sorted[0]]]
    row_v_ref = float(v_sorted[0])
    for k in range(1, len(order)):
        if float(v_sorted[k]) - row_v_ref <= row_tol:
            rows_pts[-1].append(p_sorted[k])
        else:
            rows_pts.append([p_sorted[k]])
            row_v_ref = float(v_sorted[k])

    has_multi = sum(1 for r in rows_pts if len(r) >= 2) >= 3
    valid_rows = [r for r in rows_pts if (len(r) >= 2 or not has_multi)]
    spine_pts = [np.mean(r, axis=0) for r in valid_rows]
    row_ws = [float(np.linalg.norm(np.asarray(r).max(axis=0) - np.asarray(r).min(axis=0))) for r in valid_rows if len(r) >= 2]
    if row_ws:
        mean_w_m = float(np.mean(row_ws))
    if not root_at_low_v:
        spine_pts.reverse()

    if len(spine_pts) >= 4:
        sp = np.asarray(spine_pts, dtype=np.float64)
        spine_arr = sp
        seg_vecs = np.diff(sp, axis=0)
        seg_lens = np.linalg.norm(seg_vecs, axis=1)
        if (seg_lens > 1e-4).all() and float(seg_lens.sum()) > 0.015:
            arc_len_m = float(seg_lens.sum())
            tangents = seg_vecs / seg_lens[:, None]
            cum_arc = np.concatenate([[0.0], np.cumsum(seg_lens)])
            total_arc = float(cum_arc[-1])
            spine_segs = len(tangents)
            bends, shaft_bends, arch_bends = [], [], []
            for k in range(len(tangents) - 1):
                ang = math.degrees(math.acos(max(-1.0, min(1.0, float(np.dot(tangents[k], tangents[k + 1]))))))
                bends.append(ang)
                arc_frac = float(cum_arc[k + 1]) / total_arc
                if arc_frac >= 0.28:
                    shaft_bends.append(ang)
                elif arc_frac >= 0.06 and skin_bvh is not None:
                    pt_b = sp[k + 1]
                    hl_b = skin_bvh.find_nearest(Vector((float(pt_b[0]), float(pt_b[1]), float(pt_b[2]))), 0.20)
                    if (float(hl_b[3]) * 1000.0 if hl_b[0] is not None else 999.0) > 15.0:
                        arch_bends.append(ang)
            if bends:
                max_bend = max(bends)
                max_shaft = max(shaft_bends) if shaft_bends else 0.0
                max_arch = max(arch_bends) if arch_bends else 0.0
                is_kink = max_bend > 68.0 or max_shaft > 28.0
                is_arch = max_arch > 18.0
                if len(shaft_bends) >= 3:
                    max_jump = max(abs(shaft_bends[k + 1] - shaft_bends[k]) for k in range(len(shaft_bends) - 1))
                    mid = max(1, len(shaft_bends) // 2)
                    if (float(np.mean(shaft_bends[:mid])) < 6.0 and float(np.max(shaft_bends[mid:])) > 24.0 and max_jump > 20.0) or max_jump > 26.0:
                        is_wave = True
    return spine_arr, arc_len_m, mean_w_m, spine_segs, max_bend, max_shaft, max_arch, max_jump, is_kink, is_arch, is_wave


def collect_island_metrics(
    me: bpy.types.Mesh, card_pidx: list[int], w_verts: np.ndarray, rot_w: np.ndarray,
    uv_layer, uv_arr: np.ndarray, vcol_domain, vcol_arr, mat_names: list[str],
    skin_bvh, head_ctr: np.ndarray, head_top_z: float
) -> tuple[list[dict[str, Any]], int, int]:
    parent = np.arange(len(me.vertices), dtype=np.int32)

    def _find(x: int) -> int:
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for pi in card_pidx:
        vs = me.polygons[pi].vertices
        r0 = _find(int(vs[0]))
        for vi in vs[1:]:
            ri = _find(int(vi))
            if ri != r0:
                parent[ri] = r0

    islands_polys: dict[int, list[int]] = {}
    for pi in card_pidx:
        islands_polys.setdefault(_find(int(me.polygons[pi].vertices[0])), []).append(pi)

    islands_data: list[dict[str, Any]] = []
    bowtie_total = inward_face_cnt = 0

    for iid, pidxs in enumerate(islands_polys.values()):
        vset: set[int] = set()
        v_uv_u: dict[int, list[float]] = {}
        v_uv_v: dict[int, list[float]] = {}
        vcb_vals, vcr_vals, vca_vals = [], [], []
        max_edge_m = area_m2 = 0.0
        normal_sum = np.zeros(3, dtype=np.float64)
        mat_i = me.polygons[pidxs[0]].material_index

        for pi in pidxs:
            p = me.polygons[pi]
            vs = list(p.vertices)
            vset.update(vs)
            pts_p = w_verts[vs]
            nvp = len(vs)
            for k in range(nvp):
                max_edge_m = max(max_edge_m, float(np.linalg.norm(pts_p[(k + 1) % nvp] - pts_p[k])))
            for k in range(1, nvp - 1):
                cr = np.cross(pts_p[k] - pts_p[0], pts_p[k + 1] - pts_p[0])
                area_m2 += 0.5 * float(np.linalg.norm(cr))
                normal_sum += cr
            if nvp == 4:
                n1 = np.cross(pts_p[1] - pts_p[0], pts_p[2] - pts_p[0])
                n2 = np.cross(pts_p[2] - pts_p[0], pts_p[3] - pts_p[0])
                l1, l2 = float(np.linalg.norm(n1)), float(np.linalg.norm(n2))
                if l1 > 1e-10 and l2 > 1e-10 and float(np.dot(n1, n2) / (l1 * l2)) < 0.15:
                    bowtie_total += 1
            pn_w = rot_w @ np.array(p.normal, dtype=np.float64)
            pn_len = float(np.linalg.norm(pn_w))
            if pn_len > 1e-8:
                rad = pts_p.mean(axis=0) - head_ctr
                rlen = float(np.linalg.norm(rad))
                if rlen > 1e-6 and float(np.dot(pn_w / pn_len, rad / rlen)) < -0.50:
                    inward_face_cnt += 1
            for li in p.loop_indices:
                vi = int(me.loops[li].vertex_index)
                if uv_layer is not None:
                    v_uv_u.setdefault(vi, []).append(float(uv_arr[li, 0]))
                    v_uv_v.setdefault(vi, []).append(float(uv_arr[li, 1]))
                if vcol_arr is not None:
                    c = vcol_arr[li] if vcol_domain == "CORNER" else vcol_arr[vi]
                    vcr_vals.append(float(c[0])); vcb_vals.append(float(c[2])); vca_vals.append(float(c[3]))

        vlist = sorted(vset)
        pts = w_verts[vlist]
        ctr = pts.mean(axis=0)
        mean_u = float(np.mean([np.mean(v_uv_u[vi]) for vi in vlist])) if v_uv_u else 0.5
        mean_v = float(np.mean([np.mean(v_uv_v[vi]) for vi in vlist])) if v_uv_v else 0.5
        mean_vcb = float(np.mean(vcb_vals)) if vcb_vals else 1.0
        mean_vcr = float(np.mean(vcr_vals)) if vcr_vals else 1.0
        mean_vca = float(np.mean(vca_vals)) if vca_vals else 1.0

        nlen = float(np.linalg.norm(normal_sum))
        card_n = (normal_sum / nlen) if nlen > 1e-10 else np.array([0.0, 0.0, 1.0])
        rad_v = ctr - head_ctr
        rad_dist_m = float(np.linalg.norm(rad_v))
        rad_dir = (rad_v / rad_dist_m) if rad_dist_m > 1e-6 else np.array([0.0, 0.0, 1.0])
        fin_align = 1.0 - abs(float(np.dot(card_n, rad_dir)))
        max_rad_m = float(np.linalg.norm(pts - head_ctr, axis=1).max())

        v_per_vert = np.array([float(np.mean(v_uv_v[vi])) if vi in v_uv_v else float(w_verts[vi, 2]) for vi in vlist])
        v_min_i, v_max_i = float(v_per_vert.min()), float(v_per_vert.max())
        v_span_i = v_max_i - v_min_i
        if v_span_i > 1e-4:
            low_mask = v_per_vert <= v_min_i + 0.16 * v_span_i
            high_mask = v_per_vert >= v_max_i - 0.16 * v_span_i
        else:
            low_mask = np.zeros(len(vlist), dtype=bool); low_mask[0] = True
            high_mask = np.zeros(len(vlist), dtype=bool); high_mask[-1] = True
        pts_low = pts[low_mask] if low_mask.any() else pts[:1]
        pts_high = pts[high_mask] if high_mask.any() else pts[-1:]

        d_low_mm, d_high_mm = _min_skin_dist_mm(skin_bvh, pts_low), _min_skin_dist_mm(skin_bvh, pts_high)
        root_at_low_v = d_low_mm <= d_high_mm
        root_dist_mm = min(d_low_mm, d_high_mm)
        p_low, p_high = pts_low.mean(axis=0), pts_high.mean(axis=0)
        card_len_m = float(np.linalg.norm(p_high - p_low))

        u_per_vert = np.array([float(np.mean(v_uv_u[vi])) if vi in v_uv_u else 0.5 for vi in vlist])
        u_span_i = float(u_per_vert.max() - u_per_vert.min()) if len(u_per_vert) > 0 else 0.0
        spine_arr, arc_len_m, mean_w_m, spine_segs, max_bend, max_shaft, max_arch, max_jump, is_kink, is_arch, is_wave = (
            _measure_spine_curvature(pts, v_per_vert, v_span_i, root_at_low_v, card_len_m, skin_bvh)
        )
        cm_per_v = (arc_len_m * 100.0) / max(v_span_i, 1e-4) if v_span_i > 0.02 else 0.0
        cm_per_u = (mean_w_m * 100.0) / max(u_span_i, 1e-4) if u_span_i > 0.01 else 0.0
        uv_aspect = (cm_per_v / max(cm_per_u, 0.1)) if (cm_per_v > 0 and cm_per_u > 0) else 1.0

        min_signed_mm = 999.0
        if skin_bvh is not None:
            t_param = (v_per_vert - v_min_i) / max(v_span_i, 1e-4)
            if not root_at_low_v:
                t_param = 1.0 - t_param
            body_verts = pts[t_param >= 0.18]
            if len(body_verts) == 0:
                body_verts = pts
            for pt in body_verts:
                loc, norm, _, _ = skin_bvh.find_nearest(Vector((float(pt[0]), float(pt[1]), float(pt[2]))), 0.12)
                if loc is not None and norm is not None:
                    min_signed_mm = min(min_signed_mm, float((Vector((float(pt[0]), float(pt[1]), float(pt[2]))) - loc).dot(norm)) * 1000.0)

        is_topknot = float(ctr[2]) > (head_top_z - 0.015) and math.hypot(float(ctr[0] - head_ctr[0]), float(ctr[1] - head_ctr[1])) < 0.075
        islands_data.append({
            "id": iid, "pidxs": pidxs, "mat": mat_names[mat_i] if 0 <= mat_i < len(mat_names) else "<None>",
            "faces": len(pidxs), "ctr": ctr, "region": classify_region(ctr, head_ctr),
            "area_cm2": round(area_m2 * 10000.0, 2), "max_edge_cm": round(max_edge_m * 100.0, 2),
            "card_len_cm": round(card_len_m * 100.0, 2), "mean_u": round(mean_u, 3), "mean_v": round(mean_v, 3),
            "v_min": round(v_min_i, 4), "v_max": round(v_max_i, 4), "u_span": round(u_span_i, 4), "v_span": round(v_span_i, 3),
            "cm_per_v": round(cm_per_v, 1), "uv_aspect_stretch": round(uv_aspect, 2),
            "mean_vcb": round(mean_vcb, 3), "mean_vcr": round(mean_vcr, 3), "mean_vca": round(mean_vca, 3),
            "root_dist_mm": round(root_dist_mm, 2), "d_low_mm": round(d_low_mm, 2), "d_high_mm": round(d_high_mm, 2),
            "pts_low": pts_low, "pts_high": pts_high, "is_topknot_zone": is_topknot, "fin_align": round(fin_align, 3),
            "rad_dist_m": rad_dist_m, "max_rad_m": max_rad_m, "p_low": p_low, "p_high": p_high, "spine_arr": spine_arr,
            "max_bend_deg": round(max_bend, 1), "max_shaft_bend_deg": round(max_shaft, 1),
            "max_arch_bend_deg": round(max_arch, 1), "max_curv_jump_deg": round(max_jump, 1),
            "is_angular_kink": is_kink, "is_arch_facet": is_arch, "is_sudden_wave": is_wave, "spine_segs": spine_segs,
            "min_signed_dist_mm": round(min_signed_mm, 2) if min_signed_mm < 900 else 0.0,
        })
    return islands_data, bowtie_total, inward_face_cnt


def build_haircard_bvh(me: bpy.types.Mesh, card_pidx: list[int], w_verts: np.ndarray, rot_w: np.ndarray, islands_data: list[dict[str, Any]]):
    poly_to_island = {pi: d["id"] for d in islands_data for pi in d["pidxs"]}
    bm_c = bmesh.new()
    vmap_c: dict[int, Any] = {}
    bvh_face_island: list[int] = []
    bvh_face_nrm: list[np.ndarray] = []
    bvh_face_ctr: list[np.ndarray] = []
    for pi in card_pidx:
        p = me.polygons[pi]
        fvs = [vmap_c.setdefault(int(vi), bm_c.verts.new(tuple(float(x) for x in w_verts[int(vi)]))) for vi in p.vertices]
        try:
            bm_c.faces.new(fvs)
            bvh_face_island.append(poly_to_island.get(pi, -1))
            fn = rot_w @ np.array(p.normal, dtype=np.float64)
            bvh_face_nrm.append(fn / max(float(np.linalg.norm(fn)), 1e-8))
            bvh_face_ctr.append(w_verts[list(p.vertices)].mean(axis=0))
        except ValueError:
            pass
    bm_c.verts.ensure_lookup_table()
    bm_c.faces.ensure_lookup_table()
    card_bvh = bvhtree.BVHTree.FromBMesh(bm_c, epsilon=1e-5) if len(bm_c.faces) > 0 else None
    bm_c.free()
    return card_bvh, poly_to_island, bvh_face_island, bvh_face_nrm, bvh_face_ctr
