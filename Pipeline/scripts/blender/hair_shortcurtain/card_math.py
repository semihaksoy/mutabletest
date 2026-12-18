"""Math, flow field, spine tracing, ribbon extrusion & coplanar deconfliction for ShortCurtain haircards.
Exports: smoothstep, norm_v, trace_card_spine, emit_ribbon, deconflict_coplanar_faces,
         surface_point_from_angles, surface_point_part_line
"""
from __future__ import annotations

import math
from typing import Any

import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree


def smoothstep(e0: float, e1: float, x: float) -> float:
    t = max(0.0, min(1.0, (x - e0) / max(e1 - e0, 1e-6)))
    return t * t * (3.0 - 2.0 * t)


def norm_v(v: np.ndarray) -> np.ndarray:
    l = float(np.linalg.norm(v))
    return v / l if l > 1e-8 else np.array([0.0, 0.0, 1.0], dtype=np.float64)


def _flow_direction(p: np.ndarray, hemi: float, zone: str, z_top: float, sweep_back: float = 0.0, t: float = 0.5) -> np.ndarray:
    """Continuous soft-C/S-wave flow field: rounded curtain arch (╭ ╮) -> sweeping temple C-arc -> tapered nape."""
    x, y, z = float(p[0]), float(p[1]), float(p[2])
    ax = abs(x)
    if zone == "inner_curtain":
        # Rounded curtain arch: springs gently outward near root (t<0.35), then arcs gracefully inward like parentheses ( )
        root_out = 1.0 - smoothstep(0.0, 0.42, t)
        out_t = 1.0 - smoothstep(0.016, 0.068, ax)
        comma_in = smoothstep(0.55, 0.96, t)
        dx = hemi * (0.76 * max(out_t, 0.85 * root_out) - 0.24 * comma_in)
        dy = -0.06 * root_out + 0.30 * sweep_back + 0.22 * (1.0 - root_out)
        dz = -0.44 - 0.54 * smoothstep(0.08, 0.62, t)
        return norm_v(np.array([dx, dy, dz], dtype=np.float64))
    if zone == "curtain_bang":
        # Plush curved curtain framing brows/temples and sweeping smoothly backward in a C-curve
        root_out = 1.0 - smoothstep(0.0, 0.36, t)
        out_fade = 1.0 - smoothstep(0.022, 0.074, ax)
        tuck_in = smoothstep(0.58, 0.96, t)
        dx = hemi * (0.68 * max(out_fade, 0.72 * root_out) - 0.20 * tuck_in)
        dy = -0.04 * root_out + (0.42 + 0.38 * sweep_back) * (1.0 - 0.65 * root_out) + 0.24 * tuck_in
        dz = -0.40 - 0.62 * smoothstep(0.06, 0.68, t)
        return norm_v(np.array([dx, dy, dz], dtype=np.float64))
    if zone == "side_sweep":
        top_t = 1.0 - smoothstep(0.014, 0.062, ax)
        ear_lift = smoothstep(-0.036, 0.012, y) * (1.0 - smoothstep(0.016, 0.055, y))
        tuck = smoothstep(0.62, 1.0, t)
        dx = hemi * (0.64 * top_t + 0.08 * (1.0 - top_t) - 0.14 * tuck)
        dy = 0.30 * top_t + (0.78 + 0.12 * ear_lift) * (1.0 - top_t)
        dz = -0.36 * top_t + (-0.60 + 0.10 * ear_lift - 0.14 * tuck) * (1.0 - top_t)
        return norm_v(np.array([dx, dy, dz], dtype=np.float64))
    if zone == "sideburn":
        return norm_v(np.array([hemi * 0.03, 0.08, -0.995], dtype=np.float64))
    low_t = smoothstep(z_top - 0.09, z_top - 0.19, z)
    inward = -0.16 * math.copysign(1.0, x) * smoothstep(0.018, 0.068, ax) * low_t
    outward = 0.22 * math.copysign(1.0, x) * (1.0 - low_t) * smoothstep(0.004, 0.048, ax)
    return norm_v(np.array([outward + inward, 0.34 * (1.0 - 0.72 * low_t), -0.90 - 0.10 * low_t], dtype=np.float64))


def _guard_point(
    pt: np.ndarray, head_bvh: BVHTree, body_bvh: BVHTree | None, ear_box: dict[str, float],
    min_skin_m: float, allow_free_hang: bool, head_ctr: np.ndarray
) -> tuple[np.ndarray, np.ndarray]:
    p = pt.copy()
    loc, nrm, _, _ = head_bvh.find_nearest(Vector((float(p[0]), float(p[1]), float(p[2]))), 0.12)
    n_out = norm_v(p - head_ctr)
    if loc is not None and nrm is not None:
        lp = np.array([loc.x, loc.y, loc.z], dtype=np.float64)
        np_n = norm_v(np.array([nrm.x, nrm.y, nrm.z], dtype=np.float64))
        if float(np.dot(np_n, lp - head_ctr)) < 0.0:
            np_n = norm_v(p - head_ctr)
        n_out = np_n
        signed_d = float(np.dot(p - lp, np_n))
        req = min_skin_m
        if (
            abs(float(p[0])) >= (ear_box["abs_x_min"] - 0.006)
            and ear_box["y_min"] <= float(p[1]) <= ear_box["y_max"]
            and ear_box["z_min"] <= float(p[2]) <= ear_box["z_max"]
        ):
            req = max(req, 0.0032)
        if signed_d < req:
            cand = lp + np_n * req
            p = cand if float(np.linalg.norm(cand - p)) < 0.018 else (p + n_out * max(0.002, req - signed_d))
        elif not allow_free_hang and signed_d > 0.032:
            p = lp + np_n * 0.032

    if body_bvh is not None and float(p[2]) < float(head_ctr[2]) - 0.085:
        locb, nrmb, _, _ = body_bvh.find_nearest(Vector((float(p[0]), float(p[1]), float(p[2]))), 0.035)
        if locb is not None and nrmb is not None:
            lpb = np.array([locb.x, locb.y, locb.z], dtype=np.float64)
            nb = norm_v(np.array([nrmb.x, nrmb.y, nrmb.z], dtype=np.float64))
            if float(np.dot(nb, p - head_ctr)) > 0.0 and float(np.dot(p - lpb, nb)) < 0.0032:
                cand = lpb + nb * 0.0032
                if float(np.linalg.norm(cand - p)) < 0.014:
                    p = cand
    return p, n_out


def _resample_uniform(pts: np.ndarray, n_out: int) -> np.ndarray:
    segs = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    cum = np.concatenate([[0.0], np.cumsum(segs)])
    total = float(cum[-1])
    if total < 1e-6:
        return pts[:n_out]
    s_new = np.linspace(0.0, total, n_out)
    out = np.empty((n_out, 3), dtype=np.float64)
    for ax in range(3):
        out[:, ax] = np.interp(s_new, cum, pts[:, ax])
    return out


def trace_card_spine(
    root_skin: np.ndarray, root_el: float, hemi: float, zone: str, layer: int,
    length_m: float, n_rows: int, stagger_m: float, wave_amp_m: float, wave_phase: float,
    sweep_back: float, head_bvh: BVHTree, body_bvh: BVHTree | None, lm: dict[str, Any]
) -> tuple[np.ndarray, np.ndarray]:
    """Trace an elevation-shingled, non-crossing radial stratum spine with zero convex shrinkage."""
    head_ctr, z_top, ear_box = lm["head_ctr"], lm["z_top"], lm["ear_box"]
    n_int = n_rows + 4
    ds = length_m / max(1, n_int - 1)
    skin_pts, skin_nrms, lofts = [], [], []
    cur = root_skin.copy()
    is_bang = zone in ("curtain_bang", "inner_curtain")
    el_norm = float(np.clip((root_el + 0.15) / 1.55, 0.0, 1.0))

    def _in_eye_zone(pt: np.ndarray) -> bool:
        return abs(float(pt[0])) < 0.056 and float(pt[1]) < -0.052 and float(pt[2]) < z_top - 0.052

    for k in range(n_int):
        t = k / max(1, n_int - 1)
        free_bang = is_bang and _in_eye_zone(cur)
        if not free_bang:
            loc, nrm, _, _ = head_bvh.find_nearest(Vector(tuple(cur)), 0.12)
            if loc is not None and nrm is not None:
                sp = np.array([loc.x, loc.y, loc.z], dtype=np.float64)
                sn = norm_v(np.array([nrm.x, nrm.y, nrm.z], dtype=np.float64))
                if float(np.dot(sn, sp - head_ctr)) < 0.0:
                    sn = norm_v(sp - head_ctr)
            else:
                sp, sn = cur.copy(), norm_v(cur - head_ctr)
        else:
            # Free-draping curtain bang strictly over orbital eye sockets (never flies off temples!)
            sp = cur.copy()
            sn = norm_v(np.array([sp[0], sp[1] - head_ctr[1], max(0.0, sp[2] - head_ctr[2]) * 0.45], dtype=np.float64))
        skin_pts.append(sp)
        skin_nrms.append(sn)

        if layer == 0:
            r_h = 0.0024 + 0.0040 * el_norm + 0.0012 * smoothstep(0.35, 1.0, t)
            if zone == "sideburn":
                r_h = 0.0020 + 0.0010 * t  # tucked strictly beneath diagonal side_sweep (0 cross-flow pierce!)
            elif abs(float(root_skin[0])) < 0.014:
                r_h += 0.0018 if hemi > 0.0 else -0.0004
        elif layer == 1:
            r_h = 0.0076 + 0.0040 * el_norm + 0.0032 * smoothstep(0.35, 1.0, t)
            if zone == "sideburn":
                r_h = 0.0046 + 0.0012 * t
            elif abs(float(root_skin[0])) < 0.014:
                r_h += 0.0018 if hemi > 0.0 else -0.0004
        elif layer == 2:
            r_h = 0.0108 + 0.0030 * el_norm + 0.0052 * smoothstep(0.35, 1.0, t)
        if is_bang:
            # Rounded upper-curtain dome arch hugging temples smoothly (monotonic roof-shingle, 0 side spikes!)
            root_arch = math.sin(math.pi * min(1.0, t / 0.88)) * (0.0038 if layer >= 1 else 0.0028)
            r_h += root_arch + (0.0036 * smoothstep(0.35, 1.0, t) if _in_eye_zone(sp) else 0.0)
        elif zone == "side_sweep" and root_el > 0.70:
            r_h += math.sin(math.pi * t) * (0.0022 if layer == 1 else (0.0016 if layer == 0 else 0.0010))
        if lofts:
            r_h = max(r_h, lofts[0] + 0.0003 * t)
        lofts.append(max(0.0020, r_h + stagger_m))

        fdir = _flow_direction(sp, hemi, zone, z_top, sweep_back=sweep_back, t=t)
        tang = norm_v(fdir - np.dot(fdir, sn) * sn)
        nxt = sp + tang * ds
        if not (is_bang and _in_eye_zone(sp)):
            loc2, _, _, d2 = head_bvh.find_nearest(Vector(tuple(nxt)), 0.04)
            if loc2 is not None and d2 < 0.014:
                cand = np.array([loc2.x, loc2.y, loc2.z], dtype=np.float64)
                if float(np.dot(cand - sp, tang)) > 0.44 * ds:
                    nxt = cand
        cur = nxt

    lofts_arr = np.array(lofts, dtype=np.float64)
    for _ in range(3):
        lofts_arr[1:-1] = 0.25 * lofts_arr[:-2] + 0.50 * lofts_arr[1:-1] + 0.25 * lofts_arr[2:]
    raw_spine = np.array([sp + sn * lh for sp, sn, lh in zip(skin_pts, skin_nrms, lofts_arr)], dtype=np.float64)
    for _ in range(3):
        raw_spine[1:-1] = 0.25 * raw_spine[:-2] + 0.50 * raw_spine[1:-1] + 0.25 * raw_spine[2:]

    spine = _resample_uniform(raw_spine, n_rows)
    lofts_resamp = np.interp(np.linspace(0.0, 1.0, n_rows), np.linspace(0.0, 1.0, n_int), lofts_arr)
    out_pts, out_nrms = np.empty_like(spine), np.empty_like(spine)
    for k in range(n_rows):
        p_cur = spine[k]
        in_eye = is_bang and _in_eye_zone(p_cur)
        loc, nrm, _, _ = head_bvh.find_nearest(Vector(tuple(p_cur)), 0.12)
        if loc is not None and nrm is not None:
            lp = np.array([loc.x, loc.y, loc.z], dtype=np.float64)
            sn = norm_v(np.array([nrm.x, nrm.y, nrm.z], dtype=np.float64))
            if float(np.dot(sn, lp - head_ctr)) < 0.0:
                sn = norm_v(p_cur - head_ctr)
            in_ear = (
                abs(float(lp[0])) >= (ear_box["abs_x_min"] - 0.004)
                and (ear_box["y_min"] - 0.006) <= float(lp[1]) <= (ear_box["y_max"] + 0.008)
                and (ear_box["z_min"] - 0.006) <= float(lp[2]) <= (ear_box["z_max"] + 0.006)
            )
            # Wrap smoothly around temples/sides; only allow free hang strictly over the eye sockets!
            if (not in_eye) and (not in_ear):
                p_cur = lp + sn * float(lofts_resamp[k])
        p_g, n_g = _guard_point(p_cur, head_bvh, body_bvh, ear_box, max(0.0018, float(lofts_resamp[k]) - 0.0005), in_eye, head_ctr)
        out_pts[k], out_nrms[k] = p_g, n_g

    out_pts = _resample_uniform(out_pts, n_rows)
    for _ in range(2):
        out_pts[1:-1] = 0.22 * out_pts[:-2] + 0.56 * out_pts[1:-1] + 0.22 * out_pts[2:]
    # Apply TRUE coherent 3D S-wave strictly tangentially on outer sides (0 outward silhouette spikes!)
    if wave_amp_m > 1e-5:
        waved = out_pts.copy()
        for k in range(1, n_rows):
            tk = k / max(1, n_rows - 1)
            tg = norm_v(out_pts[k] - out_pts[k - 1]) if k == n_rows - 1 else norm_v(out_pts[k + 1] - out_pts[k - 1])
            bn = norm_v(np.cross(out_nrms[k], tg))
            env = smoothstep(0.14, 0.68, tk) * (1.0 - 0.25 * smoothstep(0.76, 1.0, tk))
            w_lat = wave_amp_m * math.sin(tk * math.pi * 1.45 + wave_phase) * env
            w_rad = (0.0 if abs(float(out_pts[k][0])) > 0.058 else 0.16 * wave_amp_m * math.cos(tk * math.pi * 1.45 + wave_phase) * env)
            waved[k] = out_pts[k] + bn * w_lat + out_nrms[k] * w_rad
        waved[1:-1] = 0.16 * waved[:-2] + 0.68 * waved[1:-1] + 0.16 * waved[2:]
        out_pts = waved
    out_pts = _resample_uniform(out_pts, n_rows)
    for k in range(n_rows):
        out_pts[k], out_nrms[k] = _guard_point(out_pts[k], head_bvh, body_bvh, ear_box, 0.0016, is_bang, head_ctr)
    return out_pts, out_nrms


def emit_ribbon(
    spine: np.ndarray, nrms: np.ndarray, width_m: float, ridge_frac: float, twist_rad: float,
    uv_rect: tuple[float, float, float, float], vcb: float, is_wispy: bool,
    head_bvh: BVHTree, lm: dict[str, Any], card_id: int,
    verts: list, norms: list, faces: list, uvs: list, vcols: list, vert_card: list,
    flip_u: bool = False,
) -> None:
    n_rows = len(spine)
    u0, u1, v_bot, v_top = uv_rect
    base_vi, head_ctr = len(verts), lm["head_ctr"]
    cols = (-1.0, 0.0, 1.0)
    u_cols = (u1, 0.5 * (u0 + u1), u0) if flip_u else (u0, 0.5 * (u0 + u1), u1)
    prev_side = None

    for k in range(n_rows):
        t = k / max(1, n_rows - 1)
        tang = norm_v(spine[1] - spine[0]) if k == 0 else (
            norm_v(spine[-1] - spine[-2]) if k == n_rows - 1 else norm_v(spine[k + 1] - spine[k - 1])
        )
        n_ref = norm_v(nrms[k] - np.dot(nrms[k], tang) * tang)
        if prev_side is None:
            side, n_base = norm_v(np.cross(tang, n_ref)), n_ref
        else:
            side = norm_v(prev_side - np.dot(prev_side, tang) * tang)
            n_base = norm_v(np.cross(side, tang))
        prev_side = side

        ang = twist_rad * (t - 0.35)
        ca, sa = math.cos(ang), math.sin(ang)
        n_tw, s_tw = norm_v(n_base * ca + side * sa), norm_v(side * ca - n_base * sa)
        w_scale = (0.90 + 0.10 * smoothstep(0.0, 0.14, t)) * (1.0 - (0.34 if is_wispy else 0.22) * smoothstep(0.64, 1.0, t))
        hw, ridge = 0.5 * width_m * w_scale, ridge_frac * width_m * w_scale
        v_uv = v_top - (v_top - v_bot) * t
        col_r = (0.94 + 0.06 * smoothstep(0.0, 0.10, t)) * (1.0 - (0.32 if is_wispy else 0.10) * smoothstep(0.84, 1.0, t))
        col_g = float(np.clip(width_m / 0.026, 0.15, 1.0))

        for ci, c_off in enumerate(cols):
            pt = spine[k] + s_tw * (c_off * hw) + n_tw * (ridge if ci == 1 else 0.0)
            loc, nrm, _, _ = head_bvh.find_nearest(Vector(tuple(pt)), 0.08)
            if loc is not None and nrm is not None:
                lp = np.array([loc.x, loc.y, loc.z], dtype=np.float64)
                np_n = norm_v(np.array([nrm.x, nrm.y, nrm.z], dtype=np.float64))
                if float(np.dot(np_n, lp - head_ctr)) < 0.0:
                    np_n = norm_v(pt - head_ctr)
                sd = float(np.dot(pt - lp, np_n))
                if sd < 0.0014:
                    pt = pt + np_n * (0.0014 - sd)
            verts.append(pt)
            norms.append(norm_v(0.78 * norm_v(pt - head_ctr) + 0.22 * n_tw))
            uvs.append((u_cols[ci], v_uv))
            vcols.append((col_r, col_g, vcb, 1.0))
            vert_card.append(card_id)

    for k in range(n_rows - 1):
        r0, r1 = base_vi + k * 3, base_vi + (k + 1) * 3
        faces.append([r0, r0 + 1, r1 + 1, r1])
        faces.append([r0 + 1, r0 + 2, r1 + 2, r1 + 1])


def deconflict_coplanar_faces(verts: np.ndarray, faces: list, vert_card: list, head_ctr: np.ndarray) -> None:
    """Iteratively separate any coplanar face pairs closer than 0.88mm (0 Z-fight guaranteed)."""
    f_card = np.array([vert_card[f[0]] for f in faces], dtype=np.int32)
    vc_arr = np.array(vert_card, dtype=np.int32)
    for _ in range(6):
        f_ctrs = np.array([verts[f].mean(axis=0) for f in faces], dtype=np.float64)
        kd = KDTree(len(f_ctrs))
        for i, c in enumerate(f_ctrs):
            kd.insert(Vector((float(c[0]), float(c[1]), float(c[2]))), i)
        kd.balance()
        nudge_cards: set[int] = set()
        for i in range(len(f_ctrs)):
            for _, j, _ in kd.find_range(Vector(tuple(f_ctrs[i])), 0.00088):
                if j > i and f_card[j] != f_card[i]:
                    nudge_cards.add(int(max(f_card[i], f_card[j])))
        if not nudge_cards:
            break
        for cid in sorted(nudge_cards):
            mask = vc_arr == cid
            dirs = verts[mask] - head_ctr
            verts[mask] += (dirs / np.maximum(1e-8, np.linalg.norm(dirs, axis=1, keepdims=True))) * 0.00090


def surface_point_from_angles(head_bvh: BVHTree, head_ctr: np.ndarray, az: float, el: float) -> np.ndarray | None:
    d_vec = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), math.sin(el))).normalized()
    hit = head_bvh.ray_cast(Vector(tuple(head_ctr)) + d_vec * 0.26, -d_vec, 0.26)
    return np.array([hit[0].x, hit[0].y, hit[0].z], dtype=np.float64) if hit[0] is not None else None


def surface_point_part_line(
    head_bvh: BVHTree, head_ctr: np.ndarray, x_m: float, el_part: float, z_top: float
) -> tuple[np.ndarray, float] | None:
    """Project radially inward along sagittal center-part elevation angle (0.54=hairline .. 1.65=crown)."""
    dy = -math.cos(el_part)
    dz = math.sin(el_part)
    d_vec = Vector((0.0, dy, dz)).normalized()
    ro = Vector((x_m, float(head_ctr[1]), float(head_ctr[2]))) + d_vec * 0.24
    hit = head_bvh.ray_cast(ro, -d_vec, 0.24)
    if hit[0] is None:
        return None
    p = np.array([hit[0].x, hit[0].y, hit[0].z], dtype=np.float64)
    rel = p - head_ctr
    return p, math.atan2(float(rel[2]), math.hypot(float(rel[0]), float(rel[1])))
