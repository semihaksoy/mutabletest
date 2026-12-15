"""Gate 9: ScalpRoot Hygiene (Ear Leak, Exposed Edge/Interior), Soft-Root UV & Surface-Crossing Seams.
Exports: evaluate_gate9
"""
from __future__ import annotations

from collections import Counter
from typing import Any

import bpy
import numpy as np
from mathutils import Vector

from hair_audit.skin_bvh import SCALP_MAT_TOKENS


def _audit_scalproot_coverage(
    me: bpy.types.Mesh, scalp_pidxs: list[int], w_verts: np.ndarray,
    vcol_domain, vcol_arr, skin_bvh, card_bvh, head_ctr: np.ndarray,
    ear_box: dict[str, float] | None, poly_defects: dict[int, str], g9_issues: list[str]
) -> dict[str, Any]:
    ear_leak_verts = exposed_edge_verts = int_exposed_faces = int_total_faces = 0
    exposed_max_mm = int_exposed_pct = int_max_pocket_cm2 = 0.0
    if not scalp_pidxs:
        return {
            "scalproot_ear_leak_verts": 0, "scalproot_exposed_edge_verts": 0,
            "scalproot_exposed_max_mm": 0.0, "scalproot_interior_exposed_faces": 0,
            "scalproot_interior_total_faces": 0, "scalproot_interior_exposed_pct": 0.0,
            "scalproot_interior_max_pocket_cm2": 0.0,
        }

    scalp_vset = sorted({int(vi) for pi in scalp_pidxs for vi in me.polygons[pi].vertices})
    ear_leak_vset: set[int] = set()
    if ear_box is not None and scalp_vset:
        sp = w_verts[scalp_vset]
        mask_ear = (
            (np.abs(sp[:, 0]) >= ear_box["abs_x_min"])
            & (sp[:, 1] >= ear_box["y_min"]) & (sp[:, 1] <= ear_box["y_max"])
            & (sp[:, 2] >= ear_box["z_min"]) & (sp[:, 2] <= ear_box["z_max"])
        )
        ear_leak_vset = {scalp_vset[int(idx)] for idx in np.nonzero(mask_ear)[0]}
        ear_leak_verts = len(ear_leak_vset)

    exposed_vset: set[int] = set()
    if card_bvh is not None:
        edge_cnt: Counter[tuple[int, int]] = Counter()
        for pi in scalp_pidxs:
            vs = list(me.polygons[pi].vertices)
            for k in range(len(vs)):
                a, b = int(vs[k]), int(vs[(k + 1) % len(vs)])
                edge_cnt[(min(a, b), max(a, b))] += 1
        bnd_vs = sorted({vi for (a, b), c in edge_cnt.items() if c == 1 for vi in (a, b)})
        for vi in bnd_vs:
            pt = w_verts[vi]
            nd = (Vector(pt) - Vector(head_ctr)).normalized()
            if skin_bvh is not None:
                _, nrm, _, _ = skin_bvh.find_nearest(Vector((float(pt[0]), float(pt[1]), float(pt[2]))), 0.04)
                if nrm is not None:
                    nd = Vector(nrm).normalized()
            if card_bvh.ray_cast(Vector(pt) - nd * 0.002, nd, 0.035)[0] is None:
                nloc, _, _, ndist = card_bvh.find_nearest(Vector(pt), 0.05)
                d_mm = float(ndist) * 1000.0 if nloc is not None else 999.0
                if d_mm > 4.0:
                    exposed_vset.add(vi)
                    exposed_max_mm = max(exposed_max_mm, d_mm)
        exposed_edge_verts = len(exposed_vset)

        bnd_vset = set(bnd_vs)
        exposed_int_pidxs: set[int] = set()
        int_face_area: dict[int, float] = {}
        total_int_area = exposed_int_area = 0.0
        for pi in scalp_pidxs:
            p = me.polygons[pi]
            pvs = [int(vi) for vi in p.vertices]
            if any(vi in bnd_vset for vi in pvs):
                continue
            if vcol_arr is not None:
                mean_r = float(vcol_arr[list(p.loop_indices), 0].mean()) if vcol_domain == "CORNER" else float(vcol_arr[pvs, 0].mean())
                if mean_r < 0.45:
                    continue
            int_total_faces += 1
            pts_f = w_verts[pvs]
            a_cm2 = sum(0.5 * float(np.linalg.norm(np.cross(pts_f[k] - pts_f[0], pts_f[k + 1] - pts_f[0]))) for k in range(1, len(pts_f) - 1)) * 10000.0
            int_face_area[pi] = a_cm2
            total_int_area += a_cm2
            fc = pts_f.mean(axis=0)
            nd = (Vector(fc) - Vector(head_ctr)).normalized()
            if skin_bvh is not None:
                _, nrm, _, _ = skin_bvh.find_nearest(Vector((float(fc[0]), float(fc[1]), float(fc[2]))), 0.04)
                if nrm is not None:
                    nd = Vector(nrm).normalized()
            if card_bvh.ray_cast(Vector(fc) - nd * 0.002, nd, 0.045)[0] is None:
                exposed_int_pidxs.add(pi)
                exposed_int_area += a_cm2

        int_exposed_faces = len(exposed_int_pidxs)
        int_exposed_pct = round(100.0 * exposed_int_area / max(total_int_area, 1e-6), 2) if total_int_area > 0 else 0.0
        if exposed_int_pidxs:
            ev_to_ps: dict[int, list[int]] = {}
            for pi in exposed_int_pidxs:
                for vi in me.polygons[pi].vertices:
                    ev_to_ps.setdefault(int(vi), []).append(pi)
            seen_ep: set[int] = set()
            for pi in exposed_int_pidxs:
                if pi in seen_ep:
                    continue
                q, comp_area = [pi], 0.0
                seen_ep.add(pi)
                while q:
                    cur_p = q.pop()
                    comp_area += int_face_area.get(cur_p, 0.0)
                    for vi in me.polygons[cur_p].vertices:
                        for nb in ev_to_ps.get(int(vi), ()):
                            if nb not in seen_ep:
                                seen_ep.add(nb)
                                q.append(nb)
                int_max_pocket_cm2 = max(int_max_pocket_cm2, comp_area)
            for pi in exposed_int_pidxs:
                poly_defects.setdefault(pi, "SCALPROOT_INTERIOR")

    if ear_leak_vset or exposed_vset:
        for pi in scalp_pidxs:
            pvs = me.polygons[pi].vertices
            if any(int(vi) in ear_leak_vset for vi in pvs):
                poly_defects[pi] = "SCALPROOT_EAR"
            elif any(int(vi) in exposed_vset for vi in pvs):
                poly_defects[pi] = "SCALPROOT_EXPOSED"

    if ear_leak_verts > 0:
        g9_issues.append(f"SCALPROOT_EAR_LEAK({ear_leak_verts}v)")
    if exposed_edge_verts > 0:
        g9_issues.append(f"SCALPROOT_EXPOSED_EDGE({exposed_edge_verts}v,max {exposed_max_mm:.1f}mm)")
    if int_exposed_pct > 2.5 or int_max_pocket_cm2 > 0.65:
        g9_issues.append(f"SCALPROOT_INTERIOR_EXPOSED({int_exposed_pct:.1f}%,pocket {int_max_pocket_cm2:.2f}cm2)")

    return {
        "scalproot_ear_leak_verts": ear_leak_verts, "scalproot_exposed_edge_verts": exposed_edge_verts,
        "scalproot_exposed_max_mm": round(exposed_max_mm, 1),
        "scalproot_interior_exposed_faces": int_exposed_faces, "scalproot_interior_total_faces": int_total_faces,
        "scalproot_interior_exposed_pct": int_exposed_pct, "scalproot_interior_max_pocket_cm2": round(int_max_pocket_cm2, 2),
    }


def _detect_shell_cliffs(
    islands_data: list[dict[str, Any]], skin_bvh, card_bvh, bvh_face_island: list[int],
    head_ctr: np.ndarray, poly_defects: dict[int, str], g9_issues: list[str]
) -> tuple[int, float]:
    if skin_bvh is None or len(islands_data) < 10:
        return 0, 0.0
    cranial_mid_mm: dict[int, float] = {}
    cranial_mid_pt: dict[int, np.ndarray] = {}
    for idx_i, d in enumerate(islands_data):
        sp = d["spine_arr"]
        if len(sp) < 4 or d["is_topknot_zone"] or d["root_dist_mm"] > 16.0 or d["mean_vcb"] >= 0.50:
            continue
        k0, k1 = max(1, int(0.25 * len(sp))), max(2, int(0.75 * len(sp)))
        sdists = []
        for k in range(k0, min(k1, len(sp))):
            pt = sp[k]
            if float(pt[2]) < float(head_ctr[2]) - 0.01:
                continue
            sh = skin_bvh.find_nearest(Vector((float(pt[0]), float(pt[1]), float(pt[2]))), 0.04)
            if sh[0] is not None and sh[1] is not None:
                sd_mm = float(np.dot(pt - np.array([sh[0].x, sh[0].y, sh[0].z]), np.array([sh[1].x, sh[1].y, sh[1].z]))) * 1000.0
                if 0.0 <= sd_mm <= 20.0:
                    sdists.append(sd_mm)
        if len(sdists) >= 2:
            cranial_mid_mm[idx_i] = float(np.median(sdists))
            cranial_mid_pt[idx_i] = sp[(k0 + min(k1, len(sp)) - 1) // 2]

    outer_idxs = []
    for ii in sorted(cranial_mid_mm.keys()):
        pm = cranial_mid_pt[ii]
        sh = skin_bvh.find_nearest(Vector((float(pm[0]), float(pm[1]), float(pm[2]))), 0.04)
        nd_out = Vector(sh[1]).normalized() if sh[1] is not None else (Vector(pm) - Vector(head_ctr)).normalized()
        covered_above = False
        if card_bvh is not None:
            cur, rem = Vector(pm) + nd_out * 0.0012, 0.022
            for _ in range(4):
                hl, _, hf, hd = card_bvh.ray_cast(cur, nd_out, rem)
                if hl is None or hf is None:
                    break
                if bvh_face_island[hf] != islands_data[ii]["id"] and bvh_face_island[hf] >= 0:
                    covered_above = True
                    break
                if hd + 0.0005 >= rem:
                    break
                cur = cur + nd_out * (hd + 0.0005)
                rem -= hd + 0.0005
        if not covered_above:
            outer_idxs.append(ii)

    cliff_cards: set[int] = set()
    worst_mm = 0.0
    for ii in outer_idxs:
        di, pi_m = islands_data[ii], cranial_mid_pt[ii]
        cand = [
            (float(np.linalg.norm(pi_m - cranial_mid_pt[jj])), jj)
            for jj in outer_idxs
            if jj != ii
            and abs(di["mean_vcb"] - islands_data[jj]["mean_vcb"]) <= 0.08
            and float(np.dot(di["flow_dir"], islands_data[jj]["flow_dir"])) >= 0.88
            and float(np.linalg.norm(pi_m - cranial_mid_pt[jj])) <= 0.032
        ]
        if not cand:
            continue
        cand.sort(key=lambda x: x[0])
        max_j = max(abs(cranial_mid_mm[ii] - cranial_mid_mm[jj]) for _, jj in cand[:2])
        worst_mm = max(worst_mm, max_j)
        if max_j > 2.5:
            cliff_cards.add(ii)
    for ii in cliff_cards:
        for pi in islands_data[ii]["pidxs"]:
            poly_defects.setdefault(pi, "SHELL_CLIFF")
    cliff_limit = max(4, int(0.08 * max(1, len(outer_idxs))))
    if len(cliff_cards) > cliff_limit or worst_mm > 3.5:
        g9_issues.append(f"SHELL_STEP_CLIFF({len(cliff_cards)} cards,max {worst_mm:.1f}mm)")
    return len(cliff_cards), worst_mm


def evaluate_gate9(
    me: bpy.types.Mesh, mat_names: list[str], card_pidx: list[int], w_verts: np.ndarray,
    vcol_domain, vcol_arr, islands_data: list[dict[str, Any]], is_hair_lod0: bool,
    global_root_is_low_v: bool, skin_bvh, card_bvh, poly_to_island: dict[int, int],
    bvh_face_island: list[int], bvh_face_nrm: list[np.ndarray], head_ctr: np.ndarray,
    head_top_z: float, ear_box: dict[str, float] | None, poly_defects: dict[int, str]
) -> dict[str, Any]:
    g9_issues: list[str] = []
    scalp_slots = {i for i, mn in enumerate(mat_names) if any(tok in mn.lower() for tok in SCALP_MAT_TOKENS)}
    scalp_pidxs = [i for i, p in enumerate(me.polygons) if p.material_index in scalp_slots]
    scalp_stats = (
        _audit_scalproot_coverage(me, scalp_pidxs, w_verts, vcol_domain, vcol_arr, skin_bvh, card_bvh, head_ctr, ear_box, poly_defects, g9_issues)
        if is_hair_lod0 else {
            "scalproot_ear_leak_verts": 0, "scalproot_exposed_edge_verts": 0, "scalproot_exposed_max_mm": 0.0,
            "scalproot_interior_exposed_faces": 0, "scalproot_interior_total_faces": 0,
            "scalproot_interior_exposed_pct": 0.0, "scalproot_interior_max_pocket_cm2": 0.0,
        }
    )

    blunt_root_uv_count = top_row_root_count = 0
    min_top_row_v_root = 1.0
    blunt_pct = 0.0
    if is_hair_lod0 and not global_root_is_low_v:
        for d in islands_data:
            if d["v_max"] >= 0.90:
                top_row_root_count += 1
                min_top_row_v_root = min(min_top_row_v_root, d["v_max"])
                if d["v_max"] < 0.995:
                    blunt_root_uv_count += 1
        blunt_pct = round(100.0 * blunt_root_uv_count / max(1, top_row_root_count), 1)
        if top_row_root_count > 0 and blunt_pct > 5.0:
            g9_issues.append(f"BLUNT_ROOT_UV_CLIP({blunt_root_uv_count}/{top_row_root_count} cards V_root={min_top_row_v_root:.3f}<0.995)")

    cross_flow_piercers: set[int] = set()
    shingle_ring_piercers: set[int] = set()
    if is_hair_lod0 and card_bvh is not None:
        id_to_flow = {d["id"]: d["flow_dir"] for d in islands_data}
        for d in islands_data:
            sp = d["spine_arr"]
            if len(sp) < 4 or d["is_topknot_zone"]:
                continue
            iid, flow_i, n_segs_sp = d["id"], d["flow_dir"], len(sp) - 1
            for k in range(n_segs_sp):
                p0, p1 = Vector(tuple(float(x) for x in sp[k])), Vector(tuple(float(x) for x in sp[k + 1]))
                dv = p1 - p0
                dl = dv.length
                if dl < 1e-5:
                    continue
                sdir = dv / dl
                sdir_np = np.array([sdir.x, sdir.y, sdir.z], dtype=np.float64)
                cur, rem = p0, dl
                for _ in range(4):
                    hloc, _, hfidx, hdist = card_bvh.ray_cast(cur, sdir, rem)
                    if hloc is None or hfidx is None:
                        break
                    hit_isl = bvh_face_island[hfidx]
                    if hit_isl != iid and hit_isl >= 0:
                        sh = skin_bvh.find_nearest(hloc, 0.08) if skin_bvh is not None else (None, None, None, 999.0)
                        h_skin_mm = float(sh[3]) * 1000.0 if sh[0] is not None else 999.0
                        if h_skin_mm <= 38.0 and float(hloc.z) <= (head_top_z - 0.012):
                            sin_p = abs(float(np.dot(sdir_np, bvh_face_nrm[hfidx])))
                            fdot = float(np.dot(flow_i, id_to_flow.get(hit_isl, flow_i)))
                            arc_f = (k + 0.5) / n_segs_sp
                            if arc_f < 0.85:
                                if fdot < 0.25 and sin_p >= 0.20:
                                    cross_flow_piercers.add(iid); break
                                if arc_f <= 0.38 and sin_p >= 0.22:
                                    shingle_ring_piercers.add(iid); break
                    if hdist + 0.0005 >= rem:
                        break
                    cur = cur + sdir * (hdist + 0.0005)
                    rem -= hdist + 0.0005
        for pi in card_pidx:
            if poly_to_island.get(pi, -1) in (cross_flow_piercers | shingle_ring_piercers):
                poly_defects.setdefault(pi, "SURFACE_SEAM")
        shingle_limit = max(6, int(0.05 * len(islands_data)))
        if cross_flow_piercers:
            g9_issues.append(f"CROSS_FLOW_SURFACE_PIERCE({len(cross_flow_piercers)} cards)")
        if len(shingle_ring_piercers) > shingle_limit:
            g9_issues.append(f"SHINGLE_RING_SURFACE_PIERCE({len(shingle_ring_piercers)}>{shingle_limit} cards)")

    cliff_cnt, worst_cliff = (
        _detect_shell_cliffs(islands_data, skin_bvh, card_bvh, bvh_face_island, head_ctr, poly_defects, g9_issues)
        if is_hair_lod0 else (0, 0.0)
    )
    return {
        "passed": len(g9_issues) == 0,
        **scalp_stats,
        "shell_step_cliff_count": cliff_cnt,
        "shell_step_worst_mm": round(worst_cliff, 2),
        "top_row_cards_checked": top_row_root_count,
        "blunt_root_uv_count": blunt_root_uv_count,
        "blunt_root_uv_pct": blunt_pct,
        "min_top_row_v_root": round(min_top_row_v_root, 4) if top_row_root_count > 0 else None,
        "cross_flow_surface_piercers": len(cross_flow_piercers),
        "shingle_ring_surface_piercers": len(shingle_ring_piercers),
        "ear_box": ear_box,
        "issues": g9_issues,
    }
