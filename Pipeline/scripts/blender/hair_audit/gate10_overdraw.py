"""Gate 10: GPU Overdraw Depth, Coplanar Z-Fighting, Tail Core/Tip & UV Texel Consistency.
Exports: evaluate_gate10
"""
from __future__ import annotations

from typing import Any

import numpy as np
from mathutils import Vector
from mathutils.kdtree import KDTree


def evaluate_gate10(
    islands_data: list[dict[str, Any]], is_hair_lod0: bool, stage2_mode: bool,
    skin_bvh, card_bvh, bvh_face_ctr: list[np.ndarray], bvh_face_nrm: list[np.ndarray],
    bvh_face_island: list[int], head_ctr: np.ndarray, head_top_z: float
) -> dict[str, Any]:
    overdraw_views: dict[str, dict[str, Any]] = {}
    max_p95_layers = 0.0
    zfight_pairs = 0
    tail_hollow_ratio: float | None = None
    tail_tip_buckets: int | None = None
    tail_card_count = 0
    uv_texel_ratio = 1.0
    uv_aspect_p90 = 1.0
    g10_issues: list[str] = []

    if is_hair_lod0 and card_bvh is not None:
        cx, cy, cz = float(head_ctr[0]), float(head_ctr[1]), float(head_ctr[2])
        for v_name, rdir in (
            ("Front", Vector((0.0, 1.0, 0.0))),
            ("Side", Vector((-1.0, 0.0, 0.0))),
            ("Back", Vector((0.0, -1.0, 0.0))),
            ("Top", Vector((0.0, 0.0, -1.0))),
        ):
            counts: list[int] = []
            for u in np.linspace(-0.11, 0.11, 22):
                for v in np.linspace(-0.16, 0.16, 22):
                    if v_name == "Front":
                        ro = Vector((cx + u, cy - 0.28, cz - 0.03 + v))
                    elif v_name == "Side":
                        ro = Vector((cx + 0.30, cy + u, cz - 0.03 + v))
                    elif v_name == "Back":
                        ro = Vector((cx + u, cy + 0.32, cz - 0.03 + v))
                    else:
                        ro = Vector((cx + u, cy + 0.04 + v, head_top_z + 0.25))
                    rem = 0.55
                    if skin_bvh is not None:
                        sh = skin_bvh.ray_cast(ro, rdir, rem)
                        if sh[0] is not None:
                            rem = sh[3] + 0.002
                    cur, hits = ro, 0
                    while rem > 0.001 and hits < 30:
                        hl, _, _, hd = card_bvh.ray_cast(cur, rdir, rem)
                        if hl is None:
                            break
                        hits += 1
                        cur = cur + rdir * (hd + 0.0006)
                        rem -= hd + 0.0006
                    if hits > 0:
                        counts.append(hits)
            if counts:
                p95 = round(float(np.percentile(counts, 95)), 1)
                max_p95_layers = max(max_p95_layers, p95)
                overdraw_views[v_name] = {
                    "p50": round(float(np.percentile(counts, 50)), 1),
                    "p95": p95,
                    "max": int(max(counts)),
                    "gt_10_pct": round(100.0 * sum(1 for c in counts if c > 10) / len(counts), 1),
                }
        overdraw_limit = 14.0 if stage2_mode else 16.0
        if max_p95_layers > overdraw_limit:
            g10_issues.append(f"OVERDRAW_P95({max_p95_layers:.1f}>{overdraw_limit:.0f} layers)")

        if bvh_face_ctr:
            fc_arr = np.asarray(bvh_face_ctr, dtype=np.float64)
            fn_arr = np.asarray(bvh_face_nrm, dtype=np.float64)
            fi_arr = np.asarray(bvh_face_island, dtype=np.int32)
            kd = KDTree(len(fc_arr))
            for idx_f, fc in enumerate(fc_arr):
                kd.insert(Vector((float(fc[0]), float(fc[1]), float(fc[2]))), idx_f)
            kd.balance()
            for idx_f in range(0, len(fc_arr), 2):
                for _, j_f, _ in kd.find_range(Vector((float(fc_arr[idx_f][0]), float(fc_arr[idx_f][1]), float(fc_arr[idx_f][2]))), 0.00045):
                    if j_f > idx_f and fi_arr[j_f] != fi_arr[idx_f] and abs(float(np.dot(fn_arr[idx_f], fn_arr[j_f]))) > 0.985:
                        zfight_pairs += 1
            if zfight_pairs > 0:
                g10_issues.append(f"ZFIGHT_COPLANAR({zfight_pairs} pairs)")

        tail_islands = [
            d for d in islands_data
            if len(d["spine_arr"]) >= 6
            and d["card_len_cm"] >= 18.0
            and float(d["spine_arr"][-1][2]) < (float(head_ctr[2]) - 0.12)
            and float(d["spine_arr"][-1][1]) > (float(head_ctr[1]) + 0.06)
        ]
        tail_card_count = len(tail_islands)
        if tail_card_count >= 20:
            tip_zs_mm = [float(d["spine_arr"][-1][2]) * 1000.0 for d in tail_islands]
            tail_tip_buckets = len({int(round(z / 2.0)) for z in tip_zs_mm})
            if tail_tip_buckets < 10:
                g10_issues.append(f"TIP_QUANTIZATION({tail_tip_buckets}<10 bins across {tail_card_count} tail cards)")
            tail_pts = np.vstack([d["spine_arr"] for d in tail_islands])
            z_lo, z_hi = float(tail_pts[:, 2].min()), float(tail_pts[:, 2].max())
            h_ratios: list[float] = []
            for frac in (0.20, 0.40, 0.60, 0.78):
                sl = tail_pts[np.abs(tail_pts[:, 2] - (z_lo + (z_hi - z_lo) * frac)) < 0.015]
                if len(sl) >= 12:
                    rads = np.linalg.norm(sl[:, :2] - sl[:, :2].mean(axis=0), axis=1)
                    if float(rads.max()) > 0.012:
                        h_ratios.append(float(rads.min() / rads.max()))
            if h_ratios:
                tail_hollow_ratio = round(min(h_ratios), 2)
                if tail_hollow_ratio > 0.32:
                    g10_issues.append(f"HOLLOW_TUBE_CORE(ratio={tail_hollow_ratio:.2f}>0.32)")

        cm_v_vals = [d["cm_per_v"] for d in islands_data if d["cm_per_v"] > 0.5 and d["v_span"] > 0.08]
        asp_vals = [d["uv_aspect_stretch"] for d in islands_data if d["cm_per_v"] > 0.5 and d["u_span"] > 0.02]
        if len(cm_v_vals) >= 10:
            uv_texel_ratio = round(float(np.percentile(cm_v_vals, 90)) / max(float(np.percentile(cm_v_vals, 10)), 0.1), 2)
            if uv_texel_ratio > 2.8:
                g10_issues.append(f"UV_TEXEL_MISMATCH({uv_texel_ratio:.2f}x>2.8x)")
        if len(asp_vals) >= 10:
            uv_aspect_p90 = round(float(np.percentile(asp_vals, 90)), 2)
            if uv_aspect_p90 > 3.6:
                g10_issues.append(f"UV_ASPECT_STRETCH(p90={uv_aspect_p90:.2f}x>3.6x)")

    return {
        "passed": len(g10_issues) == 0,
        "overdraw_views": overdraw_views,
        "max_p95_layers": round(max_p95_layers, 1),
        "zfight_coplanar_pairs": zfight_pairs,
        "tail_card_count": tail_card_count,
        "tail_hollow_ratio": tail_hollow_ratio,
        "tail_tip_2mm_buckets": tail_tip_buckets,
        "uv_texel_p90_p10_ratio": uv_texel_ratio,
        "uv_aspect_stretch_p90": uv_aspect_p90,
        "issues": g10_issues,
    }
