"""Read-only 3D UV-seam (BC/Normal/ORM/TintMask) & rivet-offset QA CLI with opt-in seam/gutter repair.
Exports: main. Emits PIPELINE_RESULT:<json>. Default is strictly read-only (zero texture mutation).
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
from collections import defaultdict
from pathlib import Path
from typing import Any

import bpy
import numpy as np
from mathutils import Vector

from murim_auto_tailor.stage_a_seam_and_rivet_qa import audit_seam_and_rivet_parity
from murim_auto_tailor.stage_a_tex_ops import rasterize_uv_mask


def _load_topdown_u8(path: Path) -> np.ndarray:
    img = bpy.data.images.load(str(path), check_existing=False)
    try:
        w, h = img.size[0], img.size[1]
        buf = np.empty(w * h * 4, dtype=np.float32)
        img.pixels.foreach_get(buf)
        return np.clip(np.round(buf.reshape((h, w, 4))[::-1, :, :3] * 255.0), 0, 255).astype(np.uint8)
    finally:
        bpy.data.images.remove(img)


def _save_topdown_u8(arr_topdown: np.ndarray, path: Path, is_srgb: bool = False) -> None:
    h, w = arr_topdown.shape[0], arr_topdown.shape[1]
    img = bpy.data.images.new(name="_SeamOutTmp", width=w, height=h, alpha=False, float_buffer=False)
    try:
        img.colorspace_settings.name = "sRGB" if is_srgb else "Non-Color"
        rgba = np.ones((h, w, 4), dtype=np.float32)
        rgba[..., :3] = arr_topdown[::-1, :, :].astype(np.float32) / 255.0
        img.pixels.foreach_set(rgba.ravel())
        img.update()
        img.filepath_raw = str(path)
        img.file_format = "PNG"
        img.save()
    finally:
        bpy.data.images.remove(img)


def _dilate_gutter_u8(img_u8: np.ndarray, uv_mask: np.ndarray, iters: int, bg_rgb: tuple[int, int, int]) -> np.ndarray:
    h, w = img_u8.shape[0], img_u8.shape[1]
    cur_v = uv_mask.copy()
    cur = np.zeros_like(img_u8)
    cur[cur_v] = img_u8[cur_v]
    for _ in range(max(1, iters)):
        nv, ni = cur_v.copy(), cur.copy()
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (-1, 1), (1, -1), (1, 1)):
            ys0, ys1 = max(0, -dy), h + min(0, -dy)
            xs0, xs1 = max(0, -dx), w + min(0, -dx)
            yt0, yt1 = max(0, dy), h + min(0, dy)
            xt0, xt1 = max(0, dx), w + min(0, dx)
            can = (~nv[yt0:yt1, xt0:xt1]) & cur_v[ys0:ys1, xs0:xs1]
            ni[yt0:yt1, xt0:xt1][can] = cur[ys0:ys1, xs0:xs1][can]
            nv[yt0:yt1, xt0:xt1][can] = True
        cur_v, cur = nv, ni
    cur[~cur_v] = list(bg_rgb)
    return cur


def _sample_bi(arr: np.ndarray, px: float, py: float) -> np.ndarray:
    h, w = arr.shape[0], arr.shape[1]
    x0, y0 = int(np.clip(np.floor(px), 0, w - 2)), int(np.clip(np.floor(py), 0, h - 2))
    fx, fy = float(np.clip(px - x0, 0.0, 1.0)), float(np.clip(py - y0, 0.0, 1.0))
    return (
        arr[y0, x0] * (1 - fx) * (1 - fy) + arr[y0, x0 + 1] * fx * (1 - fy)
        + arr[y0 + 1, x0] * (1 - fx) * fy + arr[y0 + 1, x0 + 1] * fx * fy
    )


def _extract_seams(obj: bpy.types.Object, z_min_cm: float, z_max_cm: float) -> list[dict[str, Any]]:
    me = obj.data
    me.calc_tangents(uvmap=me.uv_layers.active.name)
    wmat3 = obj.matrix_world.to_3x3()
    linfo: dict[tuple[int, int], tuple[Vector, np.ndarray, np.ndarray, np.ndarray]] = {}
    pcent: dict[int, Vector] = {}
    for poly in me.polygons:
        c = Vector((0.0, 0.0))
        for li in poly.loop_indices:
            l = me.loops[li]
            uv = me.uv_layers.active.data[li].uv
            c += uv
            linfo[(poly.index, l.vertex_index)] = (
                Vector((uv.x, uv.y)),
                np.array((wmat3 @ l.tangent).normalized(), dtype=np.float32),
                np.array((wmat3 @ l.bitangent).normalized(), dtype=np.float32),
                np.array((wmat3 @ l.normal).normalized(), dtype=np.float32),
            )
        pcent[poly.index] = c / max(1, len(poly.loop_indices))

    ep: dict[tuple[int, int], list[int]] = defaultdict(list)
    for poly in me.polygons:
        vs = list(poly.vertices)
        for i in range(len(vs)):
            a, b = vs[i], vs[(i + 1) % len(vs)]
            ep[(min(a, b), max(a, b))].append(poly.index)

    out: list[dict[str, Any]] = []
    for (va, vb), pl in ep.items():
        if len(pl) != 2:
            continue
        p0, p1 = pl[0], pl[1]
        u0a, t0a, b0a, n0a = linfo[(p0, va)]
        u0b, t0b, b0b, n0b = linfo[(p0, vb)]
        u1a, t1a, b1a, n1a = linfo[(p1, va)]
        u1b, t1b, b1b, n1b = linfo[(p1, vb)]
        if (u0a - u1a).length < 1e-4 and (u0b - u1b).length < 1e-4:
            continue
        z_cm = float((obj.matrix_world @ ((me.vertices[va].co + me.vertices[vb].co) * 0.5)).z * 100.0)
        if not (z_min_cm <= z_cm <= z_max_cm):
            continue
        f0 = [v / (float(np.linalg.norm(v)) + 1e-8) for v in (t0a + t0b, b0a + b0b, n0a + n0b)]
        f1 = [v / (float(np.linalg.norm(v)) + 1e-8) for v in (t1a + t1b, b1a + b1b, n1a + n1b)]
        out.append({
            "p0": [(u0a.x, 1.0 - u0a.y), (u0b.x, 1.0 - u0b.y)],
            "p1": [(u1a.x, 1.0 - u1a.y), (u1b.x, 1.0 - u1b.y)],
            "c0": (pcent[p0].x, 1.0 - pcent[p0].y),
            "c1": (pcent[p1].x, 1.0 - pcent[p1].y),
            "f0": f0, "f1": f1,
        })
    return out


def _blend_scalar_map(arr_u8: np.ndarray, uv_mask: np.ndarray, seams: list[dict[str, Any]], rad: float) -> np.ndarray:
    h, w = arr_u8.shape[0], arr_u8.shape[1]
    orig = arr_u8.astype(np.float32)
    dsum = np.zeros_like(orig)
    wsum = np.zeros((h, w), dtype=np.float32)
    for s in seams:
        p0a, p0b = np.array(s["p0"][0]) * [w - 1, h - 1], np.array(s["p0"][1]) * [w - 1, h - 1]
        p1a, p1b = np.array(s["p1"][0]) * [w - 1, h - 1], np.array(s["p1"][1]) * [w - 1, h - 1]
        c0, c1 = np.array(s["c0"]) * [w - 1, h - 1], np.array(s["c1"]) * [w - 1, h - 1]
        e0, e1 = p0b - p0a, p1b - p1a
        elen = max(float(np.linalg.norm(e0)), float(np.linalg.norm(e1)), 1.0)
        in0 = c0 - 0.5 * (p0a + p0b); e0u = e0 / (np.linalg.norm(e0) + 1e-6)
        in0 = in0 - np.dot(in0, e0u) * e0u; in0 /= (np.linalg.norm(in0) + 1e-6)
        in1 = c1 - 0.5 * (p1a + p1b); e1u = e1 / (np.linalg.norm(e1) + 1e-6)
        in1 = in1 - np.dot(in1, e1u) * e1u; in1 /= (np.linalg.norm(in1) + 1e-6)
        n_st = max(5, int(np.ceil(elen * 1.6)))
        for k in range(n_st + 1):
            t = k / n_st
            b0, b1 = p0a * (1 - t) + p0b * t, p1a * (1 - t) + p1b * t
            c0e = _sample_bi(orig, b0[0] + in0[0] * 3.0, b0[1] + in0[1] * 3.0)
            c1e = _sample_bi(orig, b1[0] + in1[0] * 3.0, b1[1] + in1[1] * 3.0)
            cm = 0.5 * (c0e + c1e)
            for d in range(0, int(rad) + 1):
                u = d / max(1.0, rad)
                fl = 1.0 - u * u * (3.0 - 2.0 * u)
                if fl < 1e-4:
                    continue
                for bp, iv, ce in ((b0, in0, c0e), (b1, in1, c1e)):
                    px, py = int(np.clip(round(bp[0] + iv[0] * d), 0, w - 1)), int(np.clip(round(bp[1] + iv[1] * d), 0, h - 1))
                    if not uv_mask[py, px]:
                        continue
                    dd = (cm - orig[py, px]) * 0.90 if d <= 2 else (cm - ce) * fl
                    dsum[py, px] += dd * fl
                    wsum[py, px] += fl
    out = orig.copy()
    m = wsum > 1e-4
    out[m] = np.clip(orig[m] + dsum[m] / wsum[m][:, None], 0.0, 255.0)
    return np.clip(np.round(out), 0, 255).astype(np.uint8)


def _blend_normal_map(nm_u8: np.ndarray, uv_mask: np.ndarray, seams: list[dict[str, Any]], rad: float) -> np.ndarray:
    h, w = nm_u8.shape[0], nm_u8.shape[1]
    nf = nm_u8.astype(np.float32)
    nt = np.stack([(nf[..., 0] - 128.0) / 127.0, -(nf[..., 1] - 128.0) / 127.0, (nf[..., 2] - 128.0) / 127.0], axis=-1)
    nt /= (np.linalg.norm(nt, axis=-1, keepdims=True) + 1e-8)
    asum = np.zeros_like(nt)
    aw = np.zeros((h, w), dtype=np.float32)
    for s in seams:
        f0, f1 = s["f0"], s["f1"]
        p0a, p0b = np.array(s["p0"][0]) * [w - 1, h - 1], np.array(s["p0"][1]) * [w - 1, h - 1]
        p1a, p1b = np.array(s["p1"][0]) * [w - 1, h - 1], np.array(s["p1"][1]) * [w - 1, h - 1]
        c0, c1 = np.array(s["c0"]) * [w - 1, h - 1], np.array(s["c1"]) * [w - 1, h - 1]
        e0, e1 = p0b - p0a, p1b - p1a
        elen = max(float(np.linalg.norm(e0)), float(np.linalg.norm(e1)), 1.0)
        in0 = c0 - 0.5 * (p0a + p0b); e0u = e0 / (np.linalg.norm(e0) + 1e-6)
        in0 = in0 - np.dot(in0, e0u) * e0u; in0 /= (np.linalg.norm(in0) + 1e-6)
        in1 = c1 - 0.5 * (p1a + p1b); e1u = e1 / (np.linalg.norm(e1) + 1e-6)
        in1 = in1 - np.dot(in1, e1u) * e1u; in1 /= (np.linalg.norm(in1) + 1e-6)
        n_st = max(4, int(np.ceil(elen * 1.5)))
        for k in range(n_st + 1):
            t = k / n_st
            b0, b1 = p0a * (1 - t) + p0b * t, p1a * (1 - t) + p1b * t
            n0e = _sample_bi(nt, b0[0] + in0[0] * 2.0, b0[1] + in0[1] * 2.0)
            n1e = _sample_bi(nt, b1[0] + in1[0] * 2.0, b1[1] + in1[1] * 2.0)
            w0 = n0e[0] * f0[0] + n0e[1] * f0[1] + n0e[2] * f0[2]
            w1 = n1e[0] * f1[0] + n1e[1] * f1[1] + n1e[2] * f1[2]
            wm = (w0 / (np.linalg.norm(w0) + 1e-8)) + (w1 / (np.linalg.norm(w1) + 1e-8))
            wm /= (np.linalg.norm(wm) + 1e-8)
            ts0 = np.array([np.dot(wm, f0[0]), np.dot(wm, f0[1]), np.dot(wm, f0[2])], dtype=np.float32)
            ts1 = np.array([np.dot(wm, f1[0]), np.dot(wm, f1[1]), np.dot(wm, f1[2])], dtype=np.float32)
            ts0 /= (np.linalg.norm(ts0) + 1e-8); ts1 /= (np.linalg.norm(ts1) + 1e-8)
            for d in range(0, int(rad) + 1):
                u = d / max(1.0, rad)
                wt = (1.0 - u * u * (3.0 - 2.0 * u)) * 0.85
                if wt < 1e-4:
                    continue
                for bp, iv, tgt in ((b0, in0, ts0), (b1, in1, ts1)):
                    px, py = int(np.clip(round(bp[0] + iv[0] * d), 0, w - 1)), int(np.clip(round(bp[1] + iv[1] * d), 0, h - 1))
                    if not uv_mask[py, px]:
                        continue
                    vb = nt[py, px] * (1.0 - wt) + tgt * wt
                    vb /= (np.linalg.norm(vb) + 1e-8)
                    asum[py, px] += vb * wt
                    aw[py, px] += wt
    m = aw > 1e-4
    out_n = nt.copy()
    avg = asum[m] / aw[m][:, None]
    out_n[m] = avg / (np.linalg.norm(avg, axis=-1, keepdims=True) + 1e-8)
    r = np.clip(np.round(out_n[..., 0] * 127.0 + 128.0), 0, 255)
    g = np.clip(np.round(-out_n[..., 1] * 127.0 + 128.0), 0, 255)
    b = np.clip(np.round(out_n[..., 2] * 127.0 + 128.0), 0, 255)
    return np.stack([r, g, b], axis=-1).astype(np.uint8)


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    p = argparse.ArgumentParser(description="Read-only 3D UV-seam & rivet QA with opt-in gutter/seam repair")
    p.add_argument("--blend", required=True, help="Source .blend containing UV-mapped garment mesh")
    p.add_argument("--mesh", default="", help="Mesh object name (auto-picks largest UV mesh if empty)")
    p.add_argument("--tex-dir", required=True, help="Directory holding T_<Set>_<Slot>_{BC,N,ORM,TintMask}.png")
    p.add_argument("--prefix", required=True, help="Texture prefix e.g. T_Ronin_Torso")
    p.add_argument("--apply-tint-gutter", action="store_true", default=False, help="Opt-in: dilate TintMask into UV gutter")
    p.add_argument("--apply-seam-blend", action="store_true", default=False, help="Opt-in: 3D seam-blend BC/N/ORM")
    p.add_argument("--maps", default="bc,n,orm", help="Comma-separated maps for --apply-seam-blend (bc,n,orm)")
    p.add_argument("--radius-px", type=float, default=22.0, help="Seam blend ribbon radius in pixels")
    p.add_argument("--gutter-px", type=int, default=24, help="UV gutter dilation width in pixels")
    p.add_argument("--z-min-cm", type=float, default=-999.0, help="Min 3D world Z (cm) for --apply-seam-blend")
    p.add_argument("--z-max-cm", type=float, default=999.0, help="Max 3D world Z (cm) for --apply-seam-blend")
    args = p.parse_args(argv)

    blend_path = str(Path(args.blend).resolve())
    tex_dir = Path(args.tex_dir).resolve()
    bpy.ops.wm.open_mainfile(filepath=blend_path)
    obj = bpy.data.objects.get(args.mesh) if args.mesh else None
    if obj is None:
        cands = [o for o in bpy.data.objects if o.type == "MESH" and len(o.data.polygons) > 200 and o.data.uv_layers]
        if not cands:
            raise SystemExit(f"No UV-mapped mesh found in {blend_path}")
        obj = max(cands, key=lambda o: len(o.data.polygons))

    before = audit_seam_and_rivet_parity(obj, str(tex_dir), args.prefix)
    mutated: list[str] = []

    if args.apply_tint_gutter or args.apply_seam_blend:
        bak_dir = tex_dir.parent / "qa" / "_seam_backup"
        bak_dir.mkdir(parents=True, exist_ok=True)
        ref_p = next((tex_dir / f"{args.prefix}_{s}.png" for s in ("BC", "N", "TintMask") if (tex_dir / f"{args.prefix}_{s}.png").is_file()), None)
        res = _load_topdown_u8(ref_p).shape[1] if ref_p else 2048
        uv_mask = rasterize_uv_mask(obj, res)

        if args.apply_tint_gutter:
            tp = tex_dir / f"{args.prefix}_TintMask.png"
            if tp.is_file():
                shutil.copy2(tp, bak_dir / tp.name)
                dil = _dilate_gutter_u8(_load_topdown_u8(tp), uv_mask, args.gutter_px, (255, 0, 0))
                _save_topdown_u8(dil, tp, is_srgb=False)
                mutated.append(tp.name)

        if args.apply_seam_blend:
            seams = _extract_seams(obj, args.z_min_cm, args.z_max_cm)
            want = {m.strip().lower() for m in args.maps.split(",") if m.strip()}
            for key, suf, srgb, bg in (
                ("bc", "BC", True, (38, 41, 44)),
                ("orm", "ORM", False, (255, 180, 0)),
                ("n", "N", False, (128, 128, 255)),
            ):
                fp = tex_dir / f"{args.prefix}_{suf}.png"
                if key not in want or not fp.is_file():
                    continue
                shutil.copy2(fp, bak_dir / fp.name)
                arr = _load_topdown_u8(fp)
                blended = _blend_normal_map(arr, uv_mask, seams, min(args.radius_px, 18.0)) if key == "n" else _blend_scalar_map(arr, uv_mask, seams, args.radius_px)
                blended = _dilate_gutter_u8(blended, uv_mask, args.gutter_px, bg)
                _save_topdown_u8(blended, fp, is_srgb=srgb)
                mutated.append(fp.name)

    after = audit_seam_and_rivet_parity(obj, str(tex_dir), args.prefix) if mutated else before
    res_obj = {
        "ok": bool(after.get("pass", False)),
        "stage": "audit_and_blend_uv_seams",
        "mesh": obj.name,
        "prefix": args.prefix,
        "mutated": mutated,
        "audit": after,
        "before_warnings": before.get("warnings", []) if mutated else [],
    }
    print("PIPELINE_RESULT:" + json.dumps(res_obj))


if __name__ == "__main__":
    main()
