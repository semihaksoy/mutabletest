"""Mesh world-space utilities, Tripo orientation/part detection, landmarks & Trimmed ICP.
Exports: world_verts_np, set_world_verts_np, world_normals_np, build_bvh_world,
         detect_tripo_forward_and_parts, kabsch_similarity, get_head_landmarks,
         apply_np_matrix, run_trimmed_icp, classify_scalp_vs_hanging_parts
"""
from __future__ import annotations

import bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree


def world_verts_np(obj):
    mw = obj.matrix_world
    me = obj.data
    n = len(me.vertices)
    coords = np.empty(n * 3, dtype=np.float64)
    me.vertices.foreach_get("co", coords)
    coords = coords.reshape(n, 3)
    m = np.array(mw, dtype=np.float64)
    return coords @ m[:3, :3].T + m[:3, 3]


def set_world_verts_np(obj, pts_world):
    mw_inv = np.array(obj.matrix_world.inverted(), dtype=np.float64)
    pts_local = pts_world @ mw_inv[:3, :3].T + mw_inv[:3, 3]
    obj.data.vertices.foreach_set("co", pts_local.astype(np.float32).ravel())
    obj.data.update()


def world_normals_np(obj):
    me = obj.data
    n = len(me.vertices)
    norms = np.empty(n * 3, dtype=np.float64)
    me.vertices.foreach_get("normal", norms)
    norms = norms.reshape(n, 3)
    rot = np.array(obj.matrix_world.to_3x3().normalized(), dtype=np.float64)
    wn = norms @ rot.T
    return wn / np.maximum(1e-8, np.linalg.norm(wn, axis=1, keepdims=True))


def build_bvh_world(obj):
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.transform(obj.matrix_world)
    bvh = BVHTree.FromBMesh(bm)
    bm.free()
    return bvh


def detect_tripo_forward_and_parts(imported_objs, explicit_head_parts: str, explicit_acc_parts: str):
    """Classify Tripo GLB meshes into mannequin head+ears, accessories, and hair parts."""
    infos = []
    for obj in imported_objs:
        pts = world_verts_np(obj)
        mn, mx = pts.min(axis=0), pts.max(axis=0)
        infos.append({
            "obj": obj, "name": obj.name, "pts": pts,
            "mn": mn, "mx": mx, "ctr": (mn + mx) * 0.5, "sz": mx - mn, "n": len(pts),
        })

    largest = max(infos, key=lambda d: d["n"])

    def sym_score(pts, axis):
        q_pos = np.quantile(pts[:, axis], [0.05, 0.25, 0.5, 0.75, 0.95])
        q_neg = -np.quantile(pts[:, axis], [0.95, 0.75, 0.5, 0.25, 0.05])
        return float(np.mean(np.abs(q_pos - q_neg)))

    lat_axis, fwd_axis = (1, 0) if sym_score(largest["pts"], 1) < sym_score(largest["pts"], 0) else (0, 1)
    acc_set = {x.strip() for x in explicit_acc_parts.split(",") if x.strip()}

    if explicit_head_parts.strip():
        head_set = {x.strip() for x in explicit_head_parts.split(",") if x.strip()}
        main_head = max([d for d in infos if d["name"] in head_set], key=lambda d: d["n"])
    else:
        central = [d for d in infos if abs(d["ctr"][lat_axis]) < 0.04 and d["name"] not in acc_set]

        def head_score(d):
            bot_frac = float(np.mean(d["pts"][:, 2] < d["mn"][2] + 0.015))
            return d["n"] * (1.0 + 4.0 * bot_frac) * (d["sz"][lat_axis] * d["sz"][fwd_axis] * d["sz"][2])

        main_head = max(central, key=head_score)
        head_set = {main_head["name"]}
        mh_bvh = build_bvh_world(main_head["obj"])
        remaining = [d for d in infos if d["name"] not in head_set and d["name"] not in acc_set]
        for i, a in enumerate(remaining):
            if a["name"] in head_set or abs(a["ctr"][lat_axis]) < main_head["sz"][lat_axis] * 0.35:
                continue
            if a["sz"][2] > 0.25 or a["sz"][2] < 0.08:
                continue
            for b in remaining[i + 1 :]:
                if b["name"] in head_set:
                    continue
                if (
                    abs(a["ctr"][lat_axis] + b["ctr"][lat_axis]) < 0.025
                    and abs(a["ctr"][fwd_axis] - b["ctr"][fwd_axis]) < 0.025
                    and abs(a["ctr"][2] - b["ctr"][2]) < 0.025
                    and abs(a["n"] - b["n"]) / max(a["n"], b["n"]) < 0.25
                ):
                    sample_a = a["pts"][:: max(1, len(a["pts"]) // 200)]
                    dists = [mh_bvh.find_nearest(Vector(p))[3] for p in sample_a]
                    if np.percentile(dists, 10) < 0.012 and max(abs(a["mx"][lat_axis]), abs(a["mn"][lat_axis])) > main_head["mx"][lat_axis] * 1.05:
                        head_set.update((a["name"], b["name"]))
                        break

    mh_pts = main_head["pts"]
    z_lo, z_hi = mh_pts[:, 2].min(), mh_pts[:, 2].max()
    neck_fwd_ctr = float(np.median(mh_pts[mh_pts[:, 2] < z_lo + (z_hi - z_lo) * 0.20, fwd_axis]))
    face_band = mh_pts[
        (mh_pts[:, 2] > z_lo + (z_hi - z_lo) * 0.40)
        & (mh_pts[:, 2] < z_lo + (z_hi - z_lo) * 0.75)
        & (np.abs(mh_pts[:, lat_axis]) < 0.025)
    ]
    fwd_sign = +1 if (float(face_band[:, fwd_axis].max() - neck_fwd_ctr) >= float(neck_fwd_ctr - face_band[:, fwd_axis].min())) else -1
    if fwd_axis == 0 and fwd_sign == +1:
        rot_z_deg = -90.0
    elif fwd_axis == 0 and fwd_sign == -1:
        rot_z_deg = 90.0
    elif fwd_axis == 1 and fwd_sign == -1:
        rot_z_deg = 0.0
    else:
        rot_z_deg = 180.0

    head_objs = [d["obj"] for d in infos if d["name"] in head_set]
    acc_objs = [d["obj"] for d in infos if d["name"] in acc_set]
    hair_objs = [d["obj"] for d in infos if d["name"] not in head_set and d["name"] not in acc_set]
    return rot_z_deg, head_objs, hair_objs, acc_objs


def kabsch_similarity(src, dst, allow_aniso=True, aniso_clamp=0.06):
    mu_s, mu_d = src.mean(axis=0), dst.mean(axis=0)
    X, Y = src - mu_s, dst - mu_d
    U, _, Vt = np.linalg.svd(X.T @ Y)
    R = Vt.T @ U.T
    if np.linalg.det(R) < 0:
        Vt[-1, :] *= -1
        R = Vt.T @ U.T

    XR = X @ R.T
    s_uni = float(np.sum(XR * Y) / max(1e-12, np.sum(XR * XR)))
    if allow_aniso:
        scales = np.empty(3, dtype=np.float64)
        for k in range(3):
            sk = float(np.sum(XR[:, k] * Y[:, k]) / max(1e-12, float(np.sum(XR[:, k] ** 2))))
            scales[k] = max(s_uni * (1.0 - aniso_clamp), min(s_uni * (1.0 + aniso_clamp), sk))
    else:
        scales = np.array([s_uni, s_uni, s_uni], dtype=np.float64)

    t = mu_d - (mu_s @ R.T) * scales
    M = np.eye(4, dtype=np.float64)
    M[:3, :3] = np.diag(scales) @ R
    M[:3, 3] = t
    return M, R, scales, t


def get_head_landmarks(pts):
    mn, mx = pts.min(axis=0), pts.max(axis=0)
    z_lo, z_hi = mn[2], mx[2]
    upper = pts[pts[:, 2] > z_lo + (z_hi - z_lo) * 0.25]
    ear_l, ear_r = upper[np.argmax(upper[:, 0])], upper[np.argmin(upper[:, 0])]
    ear_width = float(ear_l[0] - ear_r[0])
    ear_mid = 0.5 * (ear_l + ear_r)
    cl = pts[
        (np.abs(pts[:, 0]) < ear_width * 0.10)
        & (pts[:, 2] > ear_mid[2] - ear_width * 0.40)
        & (pts[:, 2] < ear_mid[2] + ear_width * 0.25)
    ]
    nose = cl[np.argmin(cl[:, 1])]
    return {"ear_l": ear_l, "ear_r": ear_r, "ear_mid": ear_mid, "ear_width": ear_width, "nose": nose, "mn": mn, "mx": mx}


def apply_np_matrix(pts, M):
    return pts @ M[:3, :3].T + M[:3, 3]


def run_trimmed_icp(src_pts, target_bvh, init_M, iters=35, trim_frac=0.80):
    M = init_M.copy()
    for it in range(iters):
        cur = apply_np_matrix(src_pts, M)
        dst = np.empty_like(cur)
        dists = np.empty(len(cur), dtype=np.float64)
        for i, p in enumerate(cur):
            loc, _, _, d = target_bvh.find_nearest(Vector((p[0], p[1], p[2])))
            dst[i] = (loc.x, loc.y, loc.z)
            dists[i] = d
        k = max(50, int(len(cur) * trim_frac))
        idx = np.argpartition(dists, k)[:k]
        dM, _, _, _ = kabsch_similarity(cur[idx], dst[idx], allow_aniso=(it >= 15), aniso_clamp=0.05)
        M = dM @ M

    cur = apply_np_matrix(src_pts, M)
    dists = np.array([target_bvh.find_nearest(Vector((p[0], p[1], p[2])))[3] for p in cur])
    k = max(50, int(len(cur) * trim_frac))
    idx = np.argpartition(dists, k)[:k]
    return M, float(np.sqrt(np.mean(dists[idx] ** 2))), float(np.median(dists[idx])), float(np.percentile(dists[idx], 90))


def classify_scalp_vs_hanging_parts(hair_parts, head_bvh, dist_thresh_m=0.025):
    scalp_parts, hanging_parts = [], []
    for obj in hair_parts:
        pts = world_verts_np(obj)
        samp = pts[:: max(1, len(pts) // 1200)]
        med_d = float(np.median([head_bvh.find_nearest(Vector((p[0], p[1], p[2])))[3] for p in samp]))
        (hanging_parts if med_d > dist_thresh_m else scalp_parts).append(obj)
    return scalp_parts, hanging_parts
