"""Opt-in 3D-armpit-masked DirectX normal terminator softener and global L6B B<0.72 backface spike clamp (dry_run=True default).
Exports: repair_armpit_normal_terminators
"""
from __future__ import annotations

import math
from pathlib import Path
from typing import Any

import bpy
import numpy as np

from .sleeve_armpit_ops import bone_head_world


def _rasterize_armpit_uv_mask(
    ob: bpy.types.Object,
    arm: bpy.types.Object,
    W: int,
    H: int,
    feathers: int = 10,
) -> np.ndarray:
    """Rasterize 3D armpit-vault triangles onto a feathered [0,1] UV mask (chest/collar/sash/outer sleeves stay 0.0)."""
    ua = bone_head_world(arm, "upperarm_l")
    ua_x, ua_z = abs(float(ua[0])), float(ua[2])
    me = ob.data
    me.calc_loop_triangles()
    uv_lay = me.uv_layers.active
    if uv_lay is None:
        return np.zeros((H, W), dtype=np.float32)
    uv_data = uv_lay.data
    mw = ob.matrix_world

    mask = np.zeros((H, W), dtype=np.float32)
    for lt in me.loop_triangles:
        pts = [mw @ me.vertices[vi].co for vi in lt.vertices]
        c = (pts[0] + pts[1] + pts[2]) / 3.0
        ax = abs(c.x)
        if not (ua_x - 0.042 <= ax <= ua_x + 0.092 and ua_z - 0.215 <= c.z <= ua_z - 0.025 and abs(c.y) <= 0.13):
            continue
        u0, v0 = uv_data[lt.loops[0]].uv
        u1, v1 = uv_data[lt.loops[1]].uv
        u2, v2 = uv_data[lt.loops[2]].uv
        xs = np.array([u0, u1, u2]) * (W - 1)
        ys = np.array([v0, v1, v2]) * (H - 1)
        x0, x1 = max(0, int(math.floor(xs.min()))), min(W - 1, int(math.ceil(xs.max())))
        y0, y1 = max(0, int(math.floor(ys.min()))), min(H - 1, int(math.ceil(ys.max())))
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1, dtype=np.float32), np.arange(y0, y1 + 1, dtype=np.float32))
        e0 = (xs[1] - xs[0]) * (gy - ys[0]) - (ys[1] - ys[0]) * (gx - xs[0])
        e1 = (xs[2] - xs[1]) * (gy - ys[1]) - (ys[2] - ys[1]) * (gx - xs[1])
        e2 = (xs[0] - xs[2]) * (gy - ys[2]) - (ys[0] - ys[2]) * (gx - xs[2])
        inside = ((e0 >= -0.5) & (e1 >= -0.5) & (e2 >= -0.5)) | ((e0 <= 0.5) & (e1 <= 0.5) & (e2 <= 0.5))
        mask[y0 : y1 + 1, x0 : x1 + 1] = np.maximum(mask[y0 : y1 + 1, x0 : x1 + 1], inside.astype(np.float32))

    # Feathered box blur so transition into outer linen weave is invisible
    for _ in range(feathers):
        p = np.pad(mask, 1, mode="edge")
        mask = (
            p[:-2, :-2] + p[:-2, 1:-1] + p[:-2, 2:]
            + p[1:-1, :-2] + p[1:-1, 1:-1] + p[1:-1, 2:]
            + p[2:, :-2] + p[2:, 1:-1] + p[2:, 2:]
        ) / 9.0
    return np.clip(mask, 0.0, 1.0)


def repair_armpit_normal_terminators(
    ob: bpy.types.Object,
    arm: bpy.types.Object,
    normal_png_path: str | Path,
    max_armpit_tilt_deg: float = 18.0,
    global_min_b: float = 0.72,
    dry_run: bool = True,
) -> dict[str, Any]:
    """Audit (dry_run=True) or surgically soften steep V-groove armpit normal tilts & global L6B B<0.72 spikes in DirectX -Y PNG."""
    n_path = Path(normal_png_path)
    img = bpy.data.images.load(str(n_path), check_existing=False)
    img.colorspace_settings.name = "Non-Color"
    W, H = img.size
    raw = np.empty(W * H * 4, dtype=np.float32)
    img.pixels.foreach_get(raw)
    px = raw.reshape((H, W, 4))

    nx = px[:, :, 0] * 2.0 - 1.0
    ny = px[:, :, 1] * 2.0 - 1.0
    nz = np.clip(px[:, :, 2] * 2.0 - 1.0, -1.0, 1.0)
    norm = np.maximum(np.sqrt(nx * nx + ny * ny + nz * nz), 1e-6)
    nx, ny, nz = nx / norm, ny / norm, nz / norm
    tilt_deg = np.degrees(np.arccos(np.clip(nz, -1.0, 1.0)))

    ap_mask = _rasterize_armpit_uv_mask(ob, arm, W, H, feathers=10)
    ap_steep = int(((ap_mask > 0.25) & (tilt_deg > max_armpit_tilt_deg)).sum())
    glob_steep = int((px[:, :, 2] < global_min_b).sum())

    if dry_run:
        bpy.data.images.remove(img)
        return {
            "dry_run": True,
            "path": str(n_path),
            "armpit_uv_px": int((ap_mask > 0.25).sum()),
            "armpit_steep_px": ap_steep,
            "global_b_lt_thresh_px": glob_steep,
            "max_armpit_tilt_deg_found": round(float(tilt_deg[ap_mask > 0.25].max()), 1) if (ap_mask > 0.25).any() else 0.0,
        }

    # 1. Soften steep V-groove tilts strictly inside feathered 3D armpit UV mask
    sin_cap = math.sin(math.radians(max_armpit_tilt_deg))
    xy_len = np.sqrt(nx * nx + ny * ny)
    scale_ap = np.where(xy_len > sin_cap, sin_cap / np.maximum(xy_len, 1e-6), 1.0)
    nx_ap = nx * (1.0 - ap_mask + ap_mask * scale_ap)
    ny_ap = ny * (1.0 - ap_mask + ap_mask * scale_ap)
    nz_ap = np.sqrt(np.maximum(0.0, 1.0 - np.clip(nx_ap * nx_ap + ny_ap * ny_ap, 0.0, 0.9999)))

    # 2. Global L6B backface spike clamp (B >= global_min_b -> max ~36 deg tilt)
    min_nz = max(0.20, global_min_b * 2.0 - 1.0)
    max_xy = math.sqrt(max(0.0, 1.0 - min_nz * min_nz))
    xy2 = np.sqrt(nx_ap * nx_ap + ny_ap * ny_ap)
    clamp_s = np.where(xy2 > max_xy, max_xy / np.maximum(xy2, 1e-6), 1.0)
    nx_f = nx_ap * clamp_s
    ny_f = ny_ap * clamp_s
    nz_f = np.sqrt(np.maximum(0.0, 1.0 - np.clip(nx_f * nx_f + ny_f * ny_f, 0.0, 0.9999)))

    out = px.copy()
    out[:, :, 0] = np.clip(nx_f * 0.5 + 0.5, 0.0, 1.0)
    out[:, :, 1] = np.clip(ny_f * 0.5 + 0.5, 0.0, 1.0)
    out[:, :, 2] = np.clip(nz_f * 0.5 + 0.5, 0.0, 1.0)
    img.pixels.foreach_set(out.ravel())
    img.save()
    bpy.data.images.remove(img)

    return {
        "dry_run": False,
        "path": str(n_path),
        "armpit_steep_px_repaired": ap_steep,
        "global_b_lt_thresh_px_repaired": glob_steep,
        "max_armpit_tilt_deg": max_armpit_tilt_deg,
        "global_min_b": global_min_b,
    }
