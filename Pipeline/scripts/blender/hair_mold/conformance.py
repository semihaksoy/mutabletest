"""4-Pass Non-Interfering Anatomical Conformance (Scalp, Nape Rim-Hug, Body Drape, Ear/Face).
Exports: evaluate_gaussian_field, voxel_reduce_anchors, is_ear_point, is_face_point,
         apply_anatomical_conformance_passes
"""
from __future__ import annotations

import math

import bmesh
import bpy
import numpy as np
from mathutils import Vector

from hair_mold.alignment import build_bvh_world, get_head_landmarks, set_world_verts_np, world_normals_np, world_verts_np


def evaluate_gaussian_field(pts, anchors, vecs, sigma, chunk=25000):
    if len(anchors) == 0:
        return np.zeros_like(pts)
    inv_2s2 = 1.0 / (2.0 * sigma * sigma)
    out = np.zeros_like(pts)
    for start in range(0, len(pts), chunk):
        P = pts[start : start + chunk]
        diff = P[:, None, :] - anchors[None, :, :]
        W = np.exp(-np.sum(diff * diff, axis=2) * inv_2s2)
        avg_v = (W @ vecs) / np.maximum(1e-8, np.sum(W, axis=1, keepdims=True))
        out[start : start + chunk] = avg_v * np.max(W, axis=1, keepdims=True)
    return out


def voxel_reduce_anchors(pts, vecs, voxel_size=0.014, mode="max"):
    if len(pts) == 0:
        return np.empty((0, 3)), np.empty((0, 3))
    keys = np.floor(pts / voxel_size).astype(np.int64)
    mags = np.linalg.norm(vecs, axis=1)
    buckets = {}
    for i in range(len(pts)):
        k = (int(keys[i, 0]), int(keys[i, 1]), int(keys[i, 2]))
        if mode == "max":
            if k not in buckets or mags[i] > buckets[k][0]:
                buckets[k] = (mags[i], pts[i], vecs[i])
        else:
            if k not in buckets:
                buckets[k] = [pts[i].copy(), vecs[i].copy(), 1]
            else:
                buckets[k][0] += pts[i]
                buckets[k][1] += vecs[i]
                buckets[k][2] += 1
    if mode == "max":
        return np.array([v[1] for v in buckets.values()], dtype=np.float64), np.array([v[2] for v in buckets.values()], dtype=np.float64)
    return np.array([v[0] / v[2] for v in buckets.values()], dtype=np.float64), np.array([v[1] / v[2] for v in buckets.values()], dtype=np.float64)


def is_ear_point(loc, hlm):
    ear_z, ear_y, ear_x_abs = hlm["ear_mid"][2], hlm["ear_mid"][1], hlm["ear_width"] * 0.5
    return abs(loc.x) > ear_x_abs * 0.74 and (ear_y - 0.032) <= loc.y <= (ear_y + 0.030) and (ear_z - 0.042) <= loc.z <= (ear_z + 0.036)


def is_face_point(loc, hlm):
    nose_z = hlm["nose"][2]
    return loc.y < -0.058 and (nose_z - 0.088) < loc.z < (nose_z + 0.048) and abs(loc.x) < 0.074


def _pass1_scalp_outward(scalp_parts, hanging_parts, acc_parts, head_obj, head_bvh, hlm, scalp_clear_mm: float) -> int:
    ear_z, ear_y, scalp_clear = hlm["ear_mid"][2], hlm["ear_mid"][1], scalp_clear_mm / 1000.0
    bm_h = bmesh.new()
    bm_h.from_mesh(head_obj.data)
    bm_h.transform(head_obj.matrix_world)
    bm_h.normal_update()
    occ_verts = [(v.co.copy(), v.normal.copy()) for v in bm_h.verts if (v.co.y > ear_y + 0.012 and v.co.z > ear_z - 0.045) or (v.co.z > ear_z + 0.065)]
    bm_h.free()

    total_anchors = 0
    for _ in range(3):
        anc_p, anc_v = [], []
        for obj in scalp_parts:
            pts, nrm = world_verts_np(obj), world_normals_np(obj)
            for idx in range(0, len(pts), max(1, len(pts) // 35000)):
                p = pts[idx]
                if p[2] < ear_z - 0.115:
                    continue
                v = Vector((p[0], p[1], p[2]))
                loc, hn, _, dist = head_bvh.find_nearest(v)
                if loc is None or dist > 0.028 or is_ear_point(loc, hlm) or is_face_point(loc, hlm):
                    continue
                if not (loc.y > ear_y - 0.010 or loc.z > ear_z + 0.030):
                    continue
                if float(nrm[idx, 0] * hn.x + nrm[idx, 1] * hn.y + nrm[idx, 2] * hn.z) < 0.20:
                    continue
                req = 0.0038 if p[2] < ear_z - 0.015 else scalp_clear
                sd = (v - loc).dot(hn)
                if sd < req:
                    push = (req - sd) + 0.0012
                    anc_p.append(p)
                    anc_v.append([hn.x * push, hn.y * push, hn.z * push])

        scalp_bvhs = [build_bvh_world(so) for so in scalp_parts]
        for hp, hn in occ_verts:
            if is_ear_point(hp, hlm) or is_face_point(hp, hlm):
                continue
            best_out, min_near = None, 1e9
            for sb in scalp_bvhs:
                hit, _, _, d_out = sb.ray_cast(hp + hn * 0.0005, hn, 0.06)
                if hit is not None:
                    best_out = d_out if best_out is None else max(best_out, d_out)
                min_near = min(min_near, sb.find_nearest(hp)[3])
            if min_near < 0.020 and (best_out is None or best_out < 0.0040):
                push = 0.0065 if best_out is None else (0.0055 - best_out)
                anc_p.append([hp.x, hp.y, hp.z])
                anc_v.append([hn.x * push, hn.y * push, hn.z * push])

        if not anc_p:
            break
        a_pts, a_vecs = voxel_reduce_anchors(np.array(anc_p), np.array(anc_v), voxel_size=0.012, mode="max")
        total_anchors += len(a_pts)
        for obj in scalp_parts + acc_parts + hanging_parts:
            op = world_verts_np(obj)
            disp = evaluate_gaussian_field(op, a_pts, a_vecs, sigma=0.024)
            if obj in hanging_parts:
                z_m = np.clip((op[:, 2] - (ear_z + 0.04)) / 0.06, 0.0, 1.0)
                disp *= (z_m * z_m * (3.0 - 2.0 * z_m))[:, None]
            set_world_verts_np(obj, op + disp)
        bpy.context.view_layer.update()
    return total_anchors


def _pass2_nape_rim_hug(scalp_parts, head_bvh, hlm) -> int:
    ear_z, ear_y = hlm["ear_mid"][2], hlm["ear_mid"][1]
    total_anchors = 0
    for _ in range(3):
        cell_outer = {}
        for obj in scalp_parts:
            pts, nrm = world_verts_np(obj), world_normals_np(obj)
            for idx in range(0, len(pts), max(1, len(pts) // 40000)):
                p = pts[idx]
                if p[1] < ear_y - 0.005 or p[2] > ear_z - 0.005 or p[2] < ear_z - 0.115:
                    continue
                v = Vector((p[0], p[1], p[2]))
                loc, hn, _, dist = head_bvh.find_nearest(v)
                if loc is None or dist > 0.032 or is_ear_point(loc, hlm):
                    continue
                if float(nrm[idx, 0] * hn.x + nrm[idx, 1] * hn.y + nrm[idx, 2] * hn.z) < 0.25:
                    continue
                sd = (v - loc).dot(hn)
                key = (int(math.floor(p[0] / 0.012)), int(math.floor(p[2] / 0.012)))
                if key not in cell_outer or sd < cell_outer[key][0]:
                    cell_outer[key] = (sd, p, np.array([hn.x, hn.y, hn.z], dtype=np.float64))

        hug_p, hug_v = [], []
        for sd, p, hn in cell_outer.values():
            if sd > 0.0065:
                hug_p.append(p)
                hug_v.append(-hn * min(sd - 0.0052, 0.010))
        if not hug_p:
            break
        a_pts, a_vecs = voxel_reduce_anchors(np.array(hug_p), np.array(hug_v), voxel_size=0.012, mode="avg")
        total_anchors += len(a_pts)
        for obj in scalp_parts:
            op = world_verts_np(obj)
            disp = evaluate_gaussian_field(op, a_pts, a_vecs, sigma=0.022)
            z_w = np.clip((ear_z + 0.015 - op[:, 2]) / 0.030, 0.0, 1.0)
            y_w = np.clip((op[:, 1] - (ear_y - 0.005)) / 0.025, 0.0, 1.0)
            disp *= (z_w * z_w * (3.0 - 2.0 * z_w) * y_w * y_w * (3.0 - 2.0 * y_w))[:, None]
            set_world_verts_np(obj, op + disp)
        bpy.context.view_layer.update()

    # Safety micro-pass on outer wall after rim-hug
    anc_p, anc_v = [], []
    for obj in scalp_parts:
        pts, nrm = world_verts_np(obj), world_normals_np(obj)
        for idx in range(0, len(pts), max(1, len(pts) // 45000)):
            p = pts[idx]
            if p[2] < ear_z - 0.115:
                continue
            v = Vector((p[0], p[1], p[2]))
            loc, hn, _, dist = head_bvh.find_nearest(v)
            if loc is None or dist > 0.025 or is_ear_point(loc, hlm) or is_face_point(loc, hlm):
                continue
            if not (loc.y > ear_y - 0.010 or loc.z > ear_z + 0.030):
                continue
            if float(nrm[idx, 0] * hn.x + nrm[idx, 1] * hn.y + nrm[idx, 2] * hn.z) < 0.20:
                continue
            sd = (v - loc).dot(hn)
            if sd < 0.0032:
                push = 0.0038 - sd
                anc_p.append(p)
                anc_v.append([hn.x * push, hn.y * push, hn.z * push])
    if anc_p:
        a_pts, a_vecs = voxel_reduce_anchors(np.array(anc_p), np.array(anc_v), voxel_size=0.010, mode="max")
        for obj in scalp_parts:
            op = world_verts_np(obj)
            set_world_verts_np(obj, op + evaluate_gaussian_field(op, a_pts, a_vecs, sigma=0.016))
        bpy.context.view_layer.update()
    return total_anchors


def apply_anatomical_conformance_passes(
    scalp_parts, hanging_parts, acc_parts, head_obj, body_obj,
    scalp_clear_mm=4.5, body_clear_mm=9.0, ear_clear_mm=2.0, face_clear_mm=1.8
):
    head_bvh = build_bvh_world(head_obj)
    hlm = get_head_landmarks(world_verts_np(head_obj))
    ear_z = hlm["ear_mid"][2]
    body_bvh = build_bvh_world(body_obj) if body_obj is not None else None
    stats = {
        "scalp_anchors": _pass1_scalp_outward(scalp_parts, hanging_parts, acc_parts, head_obj, head_bvh, hlm, scalp_clear_mm),
        "nape_hug_anchors": _pass2_nape_rim_hug(scalp_parts, head_bvh, hlm),
        "body_anchors": 0,
        "ear_anchors": 0,
        "face_anchors": 0,
    }

    if body_bvh is not None and body_clear_mm > 0.0 and hanging_parts:
        body_clear = body_clear_mm / 1000.0
        for _ in range(10):
            anc_p, anc_v = [], []
            for obj in hanging_parts:
                pts = world_verts_np(obj)
                for idx in range(0, len(pts), max(1, len(pts) // 50000)):
                    p = pts[idx]
                    if p[2] > ear_z:
                        continue
                    v = Vector((p[0], p[1], p[2]))
                    loc, bn, _, dist = body_bvh.find_nearest(v)
                    if loc is None or dist > 0.080:
                        continue
                    sd = (v - loc).dot(bn)
                    if sd < body_clear:
                        push = (body_clear - sd) + 0.003
                        dv = Vector((bn.x * 0.35, max(0.65, bn.y), max(0.0, bn.z * 0.15))).normalized()
                        anc_p.append(p)
                        anc_v.append([dv.x * push, dv.y * push, dv.z * push])
            if not anc_p:
                break
            a_pts, a_vecs = voxel_reduce_anchors(np.array(anc_p), np.array(anc_v), voxel_size=0.016, mode="max")
            stats["body_anchors"] += len(a_pts)
            for obj in hanging_parts:
                op = world_verts_np(obj)
                disp = evaluate_gaussian_field(op, a_pts, a_vecs, sigma=0.070)
                zf = np.clip((ear_z + 0.06 - op[:, 2]) / 0.14, 0.0, 1.0)
                disp *= (zf * zf * (3.0 - 2.0 * zf))[:, None]
                set_world_verts_np(obj, op + disp)
            bpy.context.view_layer.update()

    ear_clear, face_clear = ear_clear_mm / 1000.0, face_clear_mm / 1000.0
    for _ in range(3):
        ef_p, ef_v = [], []
        for obj in scalp_parts:
            pts = world_verts_np(obj)
            for idx in range(0, len(pts), max(1, len(pts) // 45000)):
                p = pts[idx]
                if p[2] < ear_z - 0.14 or p[2] > ear_z + 0.10:
                    continue
                v = Vector((p[0], p[1], p[2]))
                loc, hn, _, dist = head_bvh.find_nearest(v)
                if loc is None or dist > 0.018:
                    continue
                sd = (v - loc).dot(hn)
                if is_ear_point(loc, hlm) and sd < ear_clear:
                    push = (ear_clear - sd) + 0.0012
                    ef_p.append(p); ef_v.append([hn.x * push, hn.y * push, hn.z * push]); stats["ear_anchors"] += 1
                elif is_face_point(loc, hlm) and sd < face_clear:
                    push = (face_clear - sd) + 0.0012
                    ef_p.append(p); ef_v.append([hn.x * push, hn.y * push, hn.z * push]); stats["face_anchors"] += 1
        if not ef_p:
            break
        a_pts, a_vecs = voxel_reduce_anchors(np.array(ef_p), np.array(ef_v), voxel_size=0.008, mode="max")
        for obj in scalp_parts:
            op = world_verts_np(obj)
            set_world_verts_np(obj, op + evaluate_gaussian_field(op, a_pts, a_vecs, sigma=0.015))
        bpy.context.view_layer.update()
    return stats
