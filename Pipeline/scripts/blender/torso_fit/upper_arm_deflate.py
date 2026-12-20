"""Opt-in fold-preserving low-frequency Gaussian upper-arm/deltoid balloon deflator (Blender 5.2).
Exports: deflate_upper_arm_balloon_fold_preserving
"""
from __future__ import annotations

import math

import bpy
from mathutils import Vector, bvhtree, kdtree
import numpy as np

from .sleeve_armpit_ops import _set_world_verts, _world_verts, bone_head_world, smoothstep, spatial_gaussian_smooth


def deflate_upper_arm_balloon_fold_preserving(
    ob: bpy.types.Object,
    arm: bpy.types.Object,
    body_bvh: bvhtree.BVHTree,
    body_normals: list[Vector],
    sigma_lf: float = 0.032,
    min_clearance_m: float = 0.0138,
    iters: int = 3,
) -> dict[str, float]:
    """Deflate hollow upper-arm/deltoid air bubbles via wide Gaussian mean clearance while keeping sculpted folds crisp."""
    V = _world_verts(ob)
    n_v = len(V)
    max_pull_mm = 0.0
    ua_x_ref = abs(float(bone_head_world(arm, "upperarm_l")[0]))

    for _ in range(iters):
        sd_arr = np.zeros(n_v, dtype=np.float64)
        bn_arr = np.zeros((n_v, 3), dtype=np.float64)
        w_mask = np.zeros(n_v, dtype=np.float64)
        tgt_arr = np.full(n_v, 0.0165, dtype=np.float64)

        for side, sgn in (("l", 1.0), ("r", -1.0)):
            ua = bone_head_world(arm, f"upperarm_{side}")
            la = bone_head_world(arm, f"lowerarm_{side}")
            seg = la - ua
            L = float(np.linalg.norm(seg))
            u = seg / max(L, 1e-8)
            n_up = np.array([-u[2] * sgn, 0.0, u[0] * sgn], dtype=np.float64)
            if n_up[2] < 0.0:
                n_up = -n_up
            n_up /= max(float(np.linalg.norm(n_up)), 1e-8)

            rel = V - ua[None, :]
            t = (rel @ u) / L
            c_up = rel @ n_up
            r = np.linalg.norm(rel - (t * L)[:, None] * u[None, :], axis=1)
            cand = (V[:, 0] * sgn >= ua_x_ref + 0.009) & (t >= -0.05) & (t <= 1.10) & (r < 0.18)

            for vi in np.flatnonzero(cand):
                p = Vector(V[vi])
                loc, _n, idx, _d = body_bvh.find_nearest(p)
                if loc is None or idx is None:
                    continue
                bn = body_normals[idx]
                sd_arr[vi] = float((p - loc).dot(bn))
                bn_arr[vi] = (bn.x, bn.y, bn.z)

                tv, ax, cu = float(t[vi]), abs(float(V[vi, 0])), float(c_up[vi])
                w_t = float(smoothstep(0.02, 0.22, tv) * (1.0 - smoothstep(0.84, 1.04, tv)))
                w_x = float(smoothstep(ua_x_ref + 0.039, ua_x_ref + 0.079, ax))
                ap_zone = float(1.0 - smoothstep(0.40, 0.68, tv))
                w_not_ap = 1.0 - ap_zone * float(1.0 - smoothstep(-0.030, 0.015, cu))
                w_mask[vi] = max(w_mask[vi], w_t * w_x * w_not_ap)

                w_top = float(smoothstep(-0.015, 0.035, cu))
                base_tgt = 0.0180 * (1.0 - w_top) + 0.0165 * w_top
                elbow_tgt = 0.0145 * (1.0 - w_top) + 0.0130 * w_top
                f_el = float(smoothstep(0.32, 0.92, tv))
                tgt_arr[vi] = base_tgt * (1.0 - f_el) + elbow_tgt * f_el

        active = np.flatnonzero(w_mask > 0.01)
        if len(active) == 0:
            break
        kd = kdtree.KDTree(n_v)
        for i in range(n_v):
            kd.insert(Vector(V[i]), i)
        kd.balance()
        inv_2s2 = 0.5 / (sigma_lf * sigma_lf)
        disp = np.zeros_like(V)
        for vi in active:
            w_sum = 0.0
            sd_sum = 0.0
            for _co, j, d in kd.find_range(Vector(V[vi]), sigma_lf * 2.2):
                if w_mask[j] > 0.01 or sd_arr[j] > 0.0:
                    kw = math.exp(-(d * d) * inv_2s2)
                    w_sum += kw
                    sd_sum += kw * sd_arr[j]
            sd_lf = (sd_sum / w_sum) if w_sum > 1e-8 else sd_arr[vi]
            excess = sd_lf - tgt_arr[vi]
            if excess > 0.001:
                pull = min(excess * 0.62 * w_mask[vi], max(0.0, sd_arr[vi] - min_clearance_m))
                if pull > 0.0:
                    disp[vi] = -bn_arr[vi] * pull
                    max_pull_mm = max(max_pull_mm, pull * 1000.0)
        if np.linalg.norm(disp, axis=1).max() < 1e-4:
            break
        V += spatial_gaussian_smooth(V, disp, sigma=0.020, radius_mult=2.3)

    _set_world_verts(ob, V)
    return {"max_pull_mm": round(max_pull_mm, 2)}
