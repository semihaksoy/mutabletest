"""Opt-in 32-deg->52.6-deg anti-crush sleeve warp and high-scye armpit lift/equalization (Blender 5.2).
Exports: smoothstep, bone_head_world, spatial_gaussian_smooth, anti_crush_sleeve_warp, lift_and_equalize_high_scye_armpit
"""
from __future__ import annotations

import math
from typing import Any

import bmesh
import bpy
from mathutils import Vector, bvhtree, kdtree
import numpy as np


def smoothstep(edge0: float, edge1: float, x: np.ndarray | float) -> np.ndarray | float:
    t = np.clip((x - edge0) / max(edge1 - edge0, 1e-8), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def bone_head_world(arm: bpy.types.Object, name: str) -> np.ndarray:
    p = arm.matrix_world @ arm.data.bones[name].head_local
    return np.array([p.x, p.y, p.z], dtype=np.float64)


def _world_verts(ob: bpy.types.Object) -> np.ndarray:
    me = ob.data
    n = len(me.vertices)
    co = np.empty(n * 3, dtype=np.float64)
    me.vertices.foreach_get("co", co)
    pts = co.reshape((n, 3))
    mw = np.array(ob.matrix_world, dtype=np.float64)
    return pts @ mw[:3, :3].T + mw[:3, 3]


def _set_world_verts(ob: bpy.types.Object, pts: np.ndarray) -> None:
    inv = np.array(ob.matrix_world.inverted(), dtype=np.float64)
    loc = pts @ inv[:3, :3].T + inv[:3, 3]
    ob.data.vertices.foreach_set("co", loc.ravel())
    ob.data.update()


def spatial_gaussian_smooth(V: np.ndarray, disp: np.ndarray, sigma: float = 0.024, radius_mult: float = 2.5) -> np.ndarray:
    n = len(V)
    nz = np.linalg.norm(disp, axis=1) > 1e-7
    if not nz.any():
        return np.zeros_like(disp)
    kd = kdtree.KDTree(n)
    for i in range(n):
        kd.insert(Vector(V[i]), i)
    kd.balance()
    rad = sigma * radius_mult
    inv_2s2 = 0.5 / (sigma * sigma)
    out = np.zeros_like(disp)
    active: set[int] = set()
    for i in np.flatnonzero(nz):
        for _co, j, _d in kd.find_range(Vector(V[i]), rad):
            active.add(j)
    for j in active:
        w_sum = 0.0
        acc = np.zeros(3, dtype=np.float64)
        for _co, i, d in kd.find_range(Vector(V[j]), rad):
            w = math.exp(-(d * d) * inv_2s2)
            w_sum += w
            acc += w * disp[i]
        if w_sum > 1e-12:
            out[j] = acc / w_sum
    return out


def _bezier_quad_eval(P0: np.ndarray, P1: np.ndarray, P2: np.ndarray, t: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    tt = np.clip(t, 0.0, 1.0)[:, None]
    omt = 1.0 - tt
    pos = (omt * omt) * P0 + (2.0 * omt * tt) * P1 + (tt * tt) * P2
    tan = 2.0 * omt * (P1 - P0) + 2.0 * tt * (P2 - P1)
    over = t > 1.0
    if np.any(over):
        t_end = P2 - P1
        len_end = float(np.linalg.norm(t_end)) * 2.0
        t_end = t_end / max(float(np.linalg.norm(t_end)), 1e-8)
        pos[over] = P2 + (t[over, None] - 1.0) * len_end * t_end
        tan[over] = t_end
    return pos, tan / np.maximum(np.linalg.norm(tan, axis=1, keepdims=True), 1e-8)


def _parallel_frame(T: np.ndarray, ref_up: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    dot = np.sum(T * ref_up[None, :], axis=1, keepdims=True)
    N = ref_up[None, :] - dot * T
    N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-8)
    B = np.cross(T, N)
    return N, B / np.maximum(np.linalg.norm(B, axis=1, keepdims=True), 1e-8)


def anti_crush_sleeve_warp(
    V: np.ndarray,
    arm: bpy.types.Object,
    b_pts: np.ndarray,
    hinge_gain: float = 1.05,
    hip_safe_z_guard: bool = False,
    preserve_shoulder_cap: bool = False,
    wrist_offset_m: float = 0.015,
) -> np.ndarray:
    """2-bone Bezier sleeve warp with neutral armpit-underside anti-crush hinge (prevents 32->52.6 deg edge crush).

    Opt-in flags (default=False, agent-supervised only):
      - hip_safe_z_guard: restricts root slice & torso-adjacent warp strictly above belt/hip (ua_z - 0.20 m)
        while keeping w_z = 1.0 across the full free sleeve (|X| >= 0.255 m) out to the wrist cuff.
      - preserve_shoulder_cap: skips outer deltoid c_N squish so overhanging shoulder-cap flaps stay SI-free.
      - wrist_offset_m: offset along forearm axis from hand_l/r (default +0.015; use -0.018 for rolled cuffs).
    """
    V_out = V.copy()
    pel_z = float(bone_head_world(arm, "pelvis")[2])
    for side, sgn in (("l", 1.0), ("r", -1.0)):
        ua = bone_head_world(arm, f"upperarm_{side}")
        la = bone_head_world(arm, f"lowerarm_{side}")
        ha = bone_head_world(arm, f"hand_{side}")
        ua_x = abs(float(ua[0]))
        ua_z = float(ua[2])
        z_floor = (ua_z - 0.34) if hip_safe_z_guard else (pel_z + 0.04)
        z_root = (ua_z - 0.20) if hip_safe_z_guard else z_floor

        if hip_safe_z_guard:
            arm_mask = ((V[:, 0] * sgn >= 0.24) & (V[:, 2] > z_floor)) | (
                (V[:, 0] * sgn >= ua_x + 0.015) & (V[:, 2] > z_root)
            )
        else:
            arm_mask = (V[:, 0] * sgn >= ua_x + 0.005) & (V[:, 2] > z_floor)
        if arm_mask.sum() < 50:
            continue
        x_max = float((V[arm_mask, 0] * sgn).max())

        def _slice_ctr(x_lo: float, x_hi: float, zf: float = z_floor) -> np.ndarray:
            m = (V[:, 0] * sgn >= x_lo) & (V[:, 0] * sgn <= x_hi) & (V[:, 2] > zf)
            pts = V[m]
            return np.array([
                sgn * 0.5 * (x_lo + x_hi),
                0.5 * (float(pts[:, 1].min()) + float(pts[:, 1].max())),
                0.5 * (float(pts[:, 2].min()) + float(pts[:, 2].max())),
            ], dtype=np.float64)

        P0_src = _slice_ctr(ua_x + (0.025 if hip_safe_z_guard else 0.014), ua_x + (0.075 if hip_safe_z_guard else 0.064), z_root)
        P1_src = _slice_ctr(0.5 * (ua_x + x_max) - 0.035, 0.5 * (ua_x + x_max) + 0.035, z_floor)
        P2_src = _slice_ctr(x_max - 0.045, x_max, z_floor)

        seg_fa = ha - la
        L_fa = float(np.linalg.norm(seg_fa))
        u_fa = seg_fa / max(L_fa, 1e-8)
        rel_b = b_pts - la[None, :]
        t_b = (rel_b @ u_fa) / L_fa
        r_b = np.linalg.norm(rel_b - (t_b * L_fa)[:, None] * u_fa[None, :], axis=1)
        bm_el = (np.abs(t_b - 0.05) < 0.12) & (r_b < 0.085)
        bm_wr = (np.abs(t_b - (0.88 if hip_safe_z_guard else 0.92)) < (0.06 if hip_safe_z_guard else 0.10)) & (r_b < (0.055 if hip_safe_z_guard else 0.065))
        el_skin = b_pts[bm_el].mean(axis=0) if bm_el.sum() > 15 else la
        wr_ref_t = 0.88 if hip_safe_z_guard else 0.92
        wr_skin = b_pts[bm_wr].mean(axis=0) if bm_wr.sum() > 15 else (la + wr_ref_t * seg_fa)

        ha_target = ha + wrist_offset_m * u_fa
        wr_target = ha_target + (wr_skin - (la + wr_ref_t * seg_fa))
        el_target = la + (el_skin - (la + 0.05 * seg_fa))

        P0_dst = P0_src.copy()
        P0_dst[1] = 0.45 * P0_src[1] + 0.55 * ua[1]
        P0_dst[2] = 0.45 * P0_src[2] + 0.55 * (ua[2] - 0.018)
        P1_dst = 2.0 * el_target - 0.5 * (P0_dst + wr_target)
        P1_src_ctrl = 2.0 * P1_src - 0.5 * (P0_src + P2_src)

        ts_grid = np.linspace(0.0, 1.08, 240)
        C_src_g, _ = _bezier_quad_eval(P0_src, P1_src_ctrl, P2_src, ts_grid)
        cand = np.flatnonzero((V[:, 0] * sgn >= ua_x - 0.031) & (V[:, 2] > z_floor))
        pts = V[cand]
        ax_pts = pts[:, 0] * sgn
        t_v = ts_grid[np.argmin(np.sum((pts[:, None, :] - C_src_g[None, :, :]) ** 2, axis=2), axis=1)]

        w_x = smoothstep(ua_x - 0.031, ua_x + 0.079, ax_pts)
        w = np.clip(0.55 * w_x + 0.45 * smoothstep(0.0, 0.24, t_v), 0.0, 1.0) * smoothstep(ua_x - 0.041, ua_x + 0.009, ax_pts)
        if hip_safe_z_guard:
            # Keep w_z = 1.0 across entire free sleeve (|X| >= 0.255m); gate Z only near belt/hip!
            w_free_arm = smoothstep(0.215, 0.255, ax_pts)
            w = w * np.maximum(w_free_arm, smoothstep(ua_z - 0.27, ua_z - 0.21, pts[:, 2]))

        C_s, T_s = _bezier_quad_eval(P0_src, P1_src_ctrl, P2_src, t_v)
        C_d, T_d = _bezier_quad_eval(P0_dst, P1_dst, wr_target, t_v)
        ref_up = np.array([0.0, 0.0, 1.0], dtype=np.float64)
        N_s, B_s = _parallel_frame(T_s, ref_up)
        N_d, B_d = _parallel_frame(T_d, ref_up)

        rel = pts - C_s
        c_T = np.sum(rel * T_s, axis=1)
        c_N = np.sum(rel * N_s, axis=1)
        c_B = np.sum(rel * B_s, axis=1)

        # Anti-crush hinge: shift underside (c_N < 0) outward by |c_N|*sin(theta) so pivot sits at armpit crease
        sin_th = np.sqrt(np.maximum(0.0, 1.0 - np.clip(np.sum(T_s * T_d, axis=1), -1.0, 1.0) ** 2))
        c_T = c_T + np.maximum(0.0, -c_N) * sin_th * hinge_gain * (1.0 - smoothstep(0.14, 0.55, t_v))

        if not preserve_shoulder_cap:
            delt_w = smoothstep(0.02, 0.18, t_v) * (1.0 - smoothstep(0.28, 0.50, t_v))
            c_N = np.where(c_N > 0.045, c_N - (c_N - 0.045) * 0.26 * delt_w, c_N)

        mapped = C_d + c_T[:, None] * T_d + c_N[:, None] * N_d + c_B[:, None] * B_d
        V_out[cand] = pts * (1.0 - w[:, None]) + mapped * w[:, None]
    return V_out


def lift_and_equalize_high_scye_armpit(
    ob: bpy.types.Object,
    arm: bpy.types.Object,
    body_bvh: bvhtree.BVHTree,
    body_normals: list[Vector],
    target_edge_mm: float = 14.5,
    spring_iters: int = 45,
) -> dict[str, Any]:
    """Lift armpit vault via +Z ray-cast (~12 mm high-scye) then run shoulder-cap-safe tangential spring equalization."""
    ua = bone_head_world(arm, "upperarm_l")
    ua_x, ua_z = abs(float(ua[0])), float(ua[2])
    V = _world_verts(ob)

    for _ in range(4):
        disp = np.zeros_like(V)
        hits = 0
        for i in range(len(V)):
            ax, vy, vz = abs(float(V[i, 0])), float(V[i, 1]), float(V[i, 2])
            if not (ua_x - 0.026 <= ax <= ua_x + 0.099 and ua_z - 0.278 <= vz <= ua_z - 0.068 and abs(vy) <= 0.115):
                continue
            loc, hn, hidx, dist = body_bvh.ray_cast(Vector(V[i]) + Vector((0, 0, 0.002)), Vector((0, 0, 1)), 0.14)
            if hidx is not None and hn.z < -0.18 and dist > 0.0135:
                wx = float(smoothstep(ua_x - 0.026, ua_x + 0.006, ax) * (1.0 - smoothstep(ua_x + 0.059, ua_x + 0.099, ax)))
                wy = float(1.0 - smoothstep(0.068, 0.115, abs(vy)))
                disp[i, 2] = min(0.032, (dist - 0.0120) * 0.75) * wx * wy
                hits += 1
        if hits == 0:
            break
        V += spatial_gaussian_smooth(V, disp, sigma=0.024, radius_mult=2.4)
        disp_c = np.zeros_like(V)
        for i in range(len(V)):
            if not (ua_x - 0.056 <= abs(V[i, 0]) <= ua_x + 0.144 and ua_z - 0.328 <= V[i, 2] <= ua_z + 0.002):
                continue
            p = Vector(V[i])
            loc, _n, idx, _d = body_bvh.find_nearest(p)
            if loc is not None and idx is not None:
                bn = body_normals[idx]
                sd = float((p - loc).dot(bn))
                if sd < 0.0068:
                    disp_c[i] = np.array([bn.x, bn.y, bn.z], dtype=np.float64) * (0.0074 - sd)
        if np.linalg.norm(disp_c, axis=1).max() > 1e-5:
            V += spatial_gaussian_smooth(V, disp_c, sigma=0.018, radius_mult=2.4) * 1.35

    _set_world_verts(ob, V)

    bm_surf = bmesh.new()
    bm_surf.from_mesh(ob.data)
    bm_surf.transform(ob.matrix_world)
    bm_surf.normal_update()
    surf_bvh = bvhtree.BVHTree.FromBMesh(bm_surf)

    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bm.transform(ob.matrix_world)
    bm.verts.ensure_lookup_table()
    L_tgt = target_edge_mm * 0.001
    z_cap = ua_z + 0.002
    for _ in range(spring_iters):
        bm.normal_update()
        new_pos: dict[Any, Vector] = {}
        for v in bm.verts:
            if v.is_boundary:
                continue
            p = v.co
            ax = abs(p.x)
            if not (ua_x - 0.086 <= ax <= ua_x + 0.164 and ua_z - 0.348 <= p.z <= z_cap):
                continue
            wx = float(smoothstep(ua_x - 0.086, ua_x - 0.041, ax) * (1.0 - smoothstep(ua_x + 0.104, ua_x + 0.164, ax)))
            wz = float(smoothstep(ua_z - 0.348, ua_z - 0.278, p.z) * (1.0 - smoothstep(z_cap - 0.050, z_cap, p.z)))
            w = wx * wz
            if w < 0.01:
                continue
            nbrs = [e.other_vert(v).co for e in v.link_edges]
            if not nbrs:
                continue
            force = Vector((0.0, 0.0, 0.0))
            for q in nbrs:
                dv = q - p
                ln = dv.length
                if ln > 1e-6:
                    force += (-(dv / ln) * (L_tgt - ln) * 1.35) if ln < L_tgt else ((dv / ln) * (ln - L_tgt) * 0.45)
            avg = sum(nbrs, Vector((0.0, 0.0, 0.0))) / len(nbrs)
            delta = (force / len(nbrs)) * 0.65 + (avg - p) * 0.35
            delta_tan = delta - v.normal * delta.dot(v.normal)
            if delta_tan.length > 0.0025:
                delta_tan = delta_tan.normalized() * 0.0025
            cand = p + delta_tan * w
            sloc, _sn, _si, _sd = surf_bvh.find_nearest(cand)
            if sloc is not None:
                cand = sloc
            bloc, _bn, bidx, _bd = body_bvh.find_nearest(cand)
            if bloc is not None and bidx is not None:
                bn = body_normals[bidx]
                sd = float((cand - bloc).dot(bn))
                if sd < 0.0068:
                    cand = cand + bn * (0.0074 - sd)
            new_pos[v] = cand
        for v, co in new_pos.items():
            v.co = co

    bm.normal_update()
    bm.transform(ob.matrix_world.inverted())
    bm.to_mesh(ob.data)
    bm.free()
    bm_surf.free()
    ob.data.update()

    mw = ob.matrix_world
    lens = [
        ((mw @ ob.data.vertices[e.vertices[1]].co) - (mw @ ob.data.vertices[e.vertices[0]].co)).length * 1000.0
        for e in ob.data.edges
        if ua_z - 0.178 <= 0.5 * ((mw @ ob.data.vertices[e.vertices[0]].co).z + (mw @ ob.data.vertices[e.vertices[1]].co).z) <= ua_z - 0.068
        and ua_x - 0.026 <= abs(0.5 * ((mw @ ob.data.vertices[e.vertices[0]].co).x + (mw @ ob.data.vertices[e.vertices[1]].co).x)) <= ua_x + 0.064
    ]
    return {
        "armpit_edges": len(lens),
        "min_mm": round(min(lens), 2) if lens else 0.0,
        "med_mm": round(float(np.median(lens)), 2) if lens else 0.0,
        "lt8mm": int(sum(1 for x in lens if x < 8.0)),
    }
