"""Grounded support, radial fin/flow coherence post-pass & Gates 1..8 evaluator.
Exports: evaluate_gates_1_to_8, brief_island
"""
from __future__ import annotations

from typing import Any

import bmesh
import bpy
import numpy as np
from mathutils import Vector, bvhtree

from hair_audit.skin_bvh import GROOM_TRI_BUDGETS


def brief_island(d: dict[str, Any]) -> dict[str, Any]:
    return {
        "id": d["id"], "region": d["region"], "max_edge_cm": d["max_edge_cm"],
        "edge_ratio": d["edge_ratio"], "protrusion_mm": d["protrusion_mm"],
        "fin_align": d["fin_align"], "root_dist_mm": d["root_dist_mm"],
        "max_bend_deg": d["max_bend_deg"], "max_shaft_bend_deg": d["max_shaft_bend_deg"],
        "max_arch_bend_deg": d["max_arch_bend_deg"], "max_curv_jump_deg": d["max_curv_jump_deg"],
        "flow_dot": d["flow_dot"], "min_signed_dist_mm": d["min_signed_dist_mm"],
        "center_cm": [round(float(x) * 100.0, 1) for x in d["ctr"]],
    }


def evaluate_gates_1_to_8(
    me: bpy.types.Mesh, cat: str, n_tris: int, total_card_faces: int, has_scalp_cap: bool,
    w_verts: np.ndarray, head_ctr: np.ndarray, uv_layer, islands_data: list[dict[str, Any]],
    bowtie_total: int, inward_face_cnt: int, poly_defects: dict[int, str]
) -> tuple[dict[str, Any], bool]:
    n_islands = len(islands_data)
    bm_gb = bmesh.new()
    vmap_gb: dict[int, Any] = {}
    gb_face_iid: list[int] = []
    for d in islands_data:
        if min(d["d_low_mm"], d["d_high_mm"]) <= 10.0 and d["mean_vcb"] < 0.70:
            for pi in d["pidxs"]:
                fvs = [vmap_gb.setdefault(int(vi), bm_gb.verts.new(tuple(float(x) for x in w_verts[int(vi)]))) for vi in me.polygons[pi].vertices]
                try:
                    bm_gb.faces.new(fvs)
                    gb_face_iid.append(d["id"])
                except ValueError:
                    pass
    grounded_bvh = bvhtree.BVHTree.FromBMesh(bm_gb) if len(bm_gb.faces) > 0 else None
    bm_gb.free()

    def _grounded_support_mm(p_arr: np.ndarray, self_id: int) -> float:
        if grounded_bvh is None or len(p_arr) == 0:
            return 999.0
        best = 999.0
        for pt in p_arr:
            for _, _, fidx, dist_m in grounded_bvh.find_nearest_range(Vector((float(pt[0]), float(pt[1]), float(pt[2]))), 0.006):
                if 0 <= fidx < len(gb_face_iid) and gb_face_iid[fidx] != self_id:
                    best = min(best, float(dist_m) * 1000.0)
        return best

    uv_pos_dir = uv_neg_dir = 0
    for d in islands_data:
        sup_low = _grounded_support_mm(d["pts_low"], d["id"]) if (8.0 < d["d_low_mm"] <= 38.0 and (d["d_high_mm"] > 5.5 or d["d_low_mm"] > 18.0)) else 999.0
        sup_high = _grounded_support_mm(d["pts_high"], d["id"]) if (8.0 < d["d_high_mm"] <= 38.0 and (d["d_low_mm"] > 5.5 or d["d_high_mm"] > 18.0)) else 999.0
        eff_low = sup_low if (d["d_low_mm"] <= 38.0 and sup_low <= 4.5) else d["d_low_mm"]
        eff_high = sup_high if (d["d_high_mm"] <= 38.0 and sup_high <= 4.5) else d["d_high_mm"]
        d["eff_root_dist_mm"] = round(min(eff_low, eff_high), 2)
        d["root_supported_mm"] = round(min(sup_low, sup_high), 2)
        if eff_low <= eff_high and (eff_high - eff_low) >= 10.0 and d["v_span"] > 0.08:
            uv_pos_dir += 1
        elif eff_high < eff_low and (eff_low - eff_high) >= 10.0 and d["v_span"] > 0.08:
            uv_neg_dir += 1

    global_root_is_low_v = uv_pos_dir >= uv_neg_dir
    for d in islands_data:
        fv = (d["p_high"] - d["p_low"]) if global_root_is_low_v else (d["p_low"] - d["p_high"])
        fl = float(np.linalg.norm(fv))
        d["flow_dir"] = (fv / fl) if fl > 1e-5 else np.array([0.0, 0.0, -1.0])

    med_edge_cm = float(np.median([d["max_edge_cm"] for d in islands_data]))
    ctrs = np.asarray([d["ctr"] for d in islands_data], dtype=np.float64)
    flows = np.asarray([d["flow_dir"] for d in islands_data], dtype=np.float64)
    max_rads = np.asarray([d["max_rad_m"] for d in islands_data], dtype=np.float64)
    dist_mat = np.linalg.norm(ctrs[:, None, :] - ctrs[None, :, :], axis=2)

    stretch_outliers, floating_roots, radial_fins = [], [], []
    angular_kinks, arch_facets, sudden_waves = [], [], []
    inverted_flows, cross_grain_flows, skin_piercers = [], [], []
    edge_hard_cm = 6.0 if cat.startswith("Hair") else 3.5

    for idx, d in enumerate(islands_data):
        ratio = d["max_edge_cm"] / max(med_edge_cm, 0.1)
        d["edge_ratio"] = round(ratio, 2)
        dists = dist_mat[idx]
        near_nbrs = [ni for ni in np.argsort(dists)[1:13] if dists[ni] < 0.065]
        protrusion_mm = (d["max_rad_m"] - float(np.median(max_rads[near_nbrs]))) * 1000.0 if len(near_nbrs) >= 3 else 0.0
        d["protrusion_mm"] = round(protrusion_mm, 1)

        flow_nbrs = near_nbrs[:6]
        if len(flow_nbrs) >= 2:
            nmf = flows[flow_nbrs].mean(axis=0)
            nfl = float(np.linalg.norm(nmf))
            flow_dot = float(np.dot(flows[idx], nmf / nfl)) if nfl > 1e-5 else 1.0
        else:
            flow_dot = 1.0
        d["flow_dot"] = round(flow_dot, 3)

        card_tag = None
        if ratio > 2.2 or d["max_edge_cm"] > edge_hard_cm:
            stretch_outliers.append(d); card_tag = "STRETCH"
        if (protrusion_mm > 15.0 and (d["fin_align"] > 0.55 or ratio > 1.9)) or (protrusion_mm > 22.0 and d["fin_align"] > 0.40):
            radial_fins.append(d); card_tag = "RADIAL_FIN"
        if (not d["is_topknot_zone"]) and d["root_dist_mm"] > 18.0 and not (d["root_dist_mm"] <= 38.0 and d["root_supported_mm"] <= 4.5):
            floating_roots.append(d); card_tag = card_tag or "FLOATING_ROOT"
        if d["is_angular_kink"]:
            angular_kinks.append(d); card_tag = card_tag or "ANGULAR_KINK"
        if d["is_arch_facet"]:
            arch_facets.append(d); card_tag = card_tag or "ARCH_FACET"
        if d["is_sudden_wave"]:
            sudden_waves.append(d); card_tag = card_tag or "SUDDEN_WAVE"
        if flow_dot < -0.30:
            inverted_flows.append(d); card_tag = card_tag or "FLOW_ERR"
        elif flow_dot < 0.25:
            cross_grain_flows.append(d); card_tag = card_tag or "FLOW_ERR"
        if d["min_signed_dist_mm"] < -2.0:
            skin_piercers.append(d); card_tag = card_tag or "PIERCE"
        if card_tag is not None:
            for pi in d["pidxs"]:
                poly_defects[pi] = card_tag

    vc_deep_pct = round(100.0 * sum(1 for d in islands_data if d["mean_vcb"] < 0.50) / n_islands, 1)
    vc_mid_pct = round(100.0 * sum(1 for d in islands_data if 0.50 <= d["mean_vcb"] < 0.80) / n_islands, 1)
    vc_outer_pct = round(100.0 * sum(1 for d in islands_data if d["mean_vcb"] >= 0.80) / n_islands, 1)
    is_full_height = float(np.median([d["v_span"] for d in islands_data])) > 0.65
    if is_full_height:
        uv_dense = sum(1 for d in islands_data if d["mean_u"] < 0.50)
        uv_clump = sum(1 for d in islands_data if 0.50 <= d["mean_u"] < 0.75)
        uv_sparse = sum(1 for d in islands_data if d["mean_u"] >= 0.75)
    else:
        uv_dense = sum(1 for d in islands_data if d["mean_v"] >= 0.50 and d["mean_u"] < 0.50)
        uv_clump = sum(1 for d in islands_data if d["mean_v"] >= 0.50 and d["mean_u"] >= 0.50)
        uv_sparse = sum(1 for d in islands_data if d["mean_v"] < 0.50)
    uv_dense_pct, uv_clump_pct, uv_sparse_pct = round(100.0 * uv_dense / n_islands, 1), round(100.0 * uv_clump / n_islands, 1), round(100.0 * uv_sparse / n_islands, 1)

    g1_issues = []
    if cat == "Hair_LOD0":
        if not has_scalp_cap:
            g1_issues.append("MISSING_SCALP_ROOT")
        if vc_deep_pct < 35.0:
            g1_issues.append(f"LOW_VCB_DEEP_BASE({vc_deep_pct}%<35%)")
        if uv_dense_pct < 45.0:
            g1_issues.append(f"LOW_UV_DENSE_BASE({uv_dense_pct}%<45%)")
        if uv_sparse_pct > 28.0:
            g1_issues.append(f"EXCESS_UV_SPARSE({uv_sparse_pct}%>28%)")

    non_tk = max(1, sum(1 for d in islands_data if not d["is_topknot_zone"]))
    float_pct = round(100.0 * len(floating_roots) / non_tk, 2)
    max_root_mm = round(max((d["root_dist_mm"] for d in islands_data if not d["is_topknot_zone"]), default=0.0), 2)
    cross_pct = round(100.0 * len(cross_grain_flows) / n_islands, 2)
    pierce_pct = round(100.0 * len(skin_piercers) / n_islands, 2)
    worst_pierce_mm = round(min((d["min_signed_dist_mm"] for d in islands_data), default=0.0), 2)

    tot_dir = uv_pos_dir + uv_neg_dir
    uv_flip_pct = round(100.0 * min(uv_pos_dir, uv_neg_dir) / tot_dir, 2) if tot_dir >= 6 else 0.0
    inward_pct = round(100.0 * inward_face_cnt / max(1, total_card_faces), 2)
    zero_tang_pct = 0.0
    if uv_layer is not None and len(me.loops) > 0:
        try:
            me.calc_tangents(uvmap=uv_layer.name)
            t_buf = np.empty(len(me.loops) * 3, dtype=np.float32)
            me.loops.foreach_get("tangent", t_buf)
            zero_tang_pct = round(float((np.linalg.norm(t_buf.reshape(-1, 3), axis=1) < 0.1).mean() * 100.0), 2)
            me.free_tangents()
        except Exception:
            pass
    tri_budget = GROOM_TRI_BUDGETS.get(cat, 22_000)
    if cat == "Hair_LOD0" and len(w_verts) > 0 and float(w_verts[:, 2].min()) < (float(head_ctr[2]) - 0.16):
        tri_budget = GROOM_TRI_BUDGETS["Hair_Long_LOD0"]
    elif cat == "Beard" and len(w_verts) > 0 and float(w_verts[:, 2].min()) < (float(head_ctr[2]) - 0.15):
        tri_budget = GROOM_TRI_BUDGETS["Beard_Long"]
    g8_issues = []
    if n_tris > tri_budget:
        g8_issues.append(f"OVER_BUDGET({n_tris}>{tri_budget})")
    if uv_flip_pct > 5.0:
        g8_issues.append(f"UV_FLIP({uv_flip_pct}%>5%)")
    if bowtie_total > 0:
        g8_issues.append(f"BOWTIE_QUADS({bowtie_total})")
    if zero_tang_pct > 1.0:
        g8_issues.append(f"ZERO_TANGENT({zero_tang_pct}%)")
    if inward_pct > 35.0:
        g8_issues.append(f"INWARD_NORMALS({inward_pct}%>35%)")

    gates_1_8 = {
        "gate1_3layer_atlas_balance": {
            "passed": len(g1_issues) == 0, "has_scalp_cap": has_scalp_cap,
            "vcb_layers_pct": {"deep(<0.5)": vc_deep_pct, "mid(0.5-0.8)": vc_mid_pct, "outer(>=0.8)": vc_outer_pct},
            "uv_tiers_pct": {"dense_base_TL": uv_dense_pct, "clump_TR": uv_clump_pct, "sparse_bottom_L3": uv_sparse_pct},
            "issues": g1_issues,
        },
        "gate2_card_stretch": {
            "passed": len(stretch_outliers) == 0, "median_edge_cm": round(med_edge_cm, 2),
            "worst_edge_cm": round(max(d["max_edge_cm"] for d in islands_data), 2),
            "worst_ratio": round(max(d["edge_ratio"] for d in islands_data), 2),
            "outlier_count": len(stretch_outliers),
            "top_offenders": [brief_island(d) for d in sorted(stretch_outliers, key=lambda x: -x["max_edge_cm"])[:6]],
        },
        "gate3_exposed_root": {
            "passed": (float_pct <= 2.0) and (max_root_mm <= 30.0),
            "floating_gt_18mm_count": len(floating_roots), "floating_gt_18mm_pct": float_pct,
            "max_root_dist_mm": max_root_mm,
            "top_offenders": [brief_island(d) for d in sorted(floating_roots, key=lambda x: -x["root_dist_mm"])[:6]],
        },
        "gate4_radial_fins": {
            "passed": len(radial_fins) == 0, "radial_fin_count": len(radial_fins),
            "top_offenders": [brief_island(d) for d in sorted(radial_fins, key=lambda x: -x["protrusion_mm"])[:6]],
        },
        "gate5_curvature_wave_continuity": {
            "passed": (len(angular_kinks) == 0) and (len(arch_facets) == 0) and (len(sudden_waves) == 0),
            "angular_kink_gt_28deg_count": len(angular_kinks), "arch_facet_gt_18deg_count": len(arch_facets),
            "sudden_wave_jump_count": len(sudden_waves),
            "worst_bend_deg": round(max(d["max_bend_deg"] for d in islands_data), 1),
            "worst_arch_bend_deg": round(max(d["max_arch_bend_deg"] for d in islands_data), 1),
            "worst_curv_jump_deg": round(max(d["max_curv_jump_deg"] for d in islands_data), 1),
            "top_kinks": [brief_island(d) for d in sorted(angular_kinks, key=lambda x: -x["max_bend_deg"])[:5]],
            "top_arch_facets": [brief_island(d) for d in sorted(arch_facets, key=lambda x: -x["max_arch_bend_deg"])[:5]],
            "top_wave_jumps": [brief_island(d) for d in sorted(sudden_waves, key=lambda x: -x["max_curv_jump_deg"])[:5]],
        },
        "gate6_local_flow_coherence": {
            "passed": (len(inverted_flows) == 0) and (cross_pct <= 3.0),
            "inverted_count": len(inverted_flows), "cross_grain_count": len(cross_grain_flows),
            "cross_grain_pct": cross_pct,
            "top_offenders": [brief_island(d) for d in sorted(inverted_flows + cross_grain_flows, key=lambda x: x["flow_dot"])[:5]],
        },
        "gate7_skin_piercing": {
            "passed": (pierce_pct <= 1.5) and (worst_pierce_mm >= -4.5),
            "piercing_lt_neg2mm_count": len(skin_piercers), "piercing_pct": pierce_pct,
            "worst_signed_dist_mm": worst_pierce_mm,
            "top_offenders": [brief_island(d) for d in sorted(skin_piercers, key=lambda x: x["min_signed_dist_mm"])[:5]],
        },
        "gate8_tech_contract": {
            "passed": len(g8_issues) == 0, "triangles": n_tris, "tri_budget": tri_budget,
            "uv_flip_pct": uv_flip_pct, "bowtie_quads": bowtie_total, "zero_tang_pct": zero_tang_pct,
            "has_custom_normals": bool(me.has_custom_normals), "inward_norm_pct": inward_pct, "issues": g8_issues,
        },
    }
    return gates_1_8, global_root_is_low_v
