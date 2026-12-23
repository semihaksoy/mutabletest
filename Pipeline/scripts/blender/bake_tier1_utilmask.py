"""Headless Blender 5.2 Tier-1 Hybrid (2-File: MacroNormal + UtilMask) Cycles GPU Baker for UE 5.9 Outfits.
Bakes HP->LP (or LP self-AO) directly into T_<Set>_<Slot>_N.png (DX -Y, 2x SSAA) and
T_<Set>_<Slot>_UtilMask.png (Linear RGBA: R=Zone1, G=Zone2, B=CyclesAO, A=Multi-Scale Curvature).
Exports: compute_normal_curvature, bake_tier1_textures, main
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import time
from pathlib import Path
from typing import Any

import numpy as np


def _parse_argv() -> list[str]:
    return sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []


def _ensure_addon_path() -> None:
    addon_dir = Path(os.environ.get("APPDATA", "")) / "Blender Foundation" / "Blender" / "5.2" / "scripts" / "addons"
    if addon_dir.is_dir() and str(addon_dir) not in sys.path:
        sys.path.insert(0, str(addon_dir))


def _box_blur_2d(arr: np.ndarray, radius: int) -> np.ndarray:
    """Fast separable 2D box blur using cumulative sums (zero external deps)."""
    if radius <= 0:
        return arr.copy()
    k = 2 * radius + 1
    py = np.pad(arr, ((radius, radius), (0, 0)), mode="edge")
    csy = np.cumsum(np.pad(py, ((1, 0), (0, 0)), mode="constant"), axis=0)
    by = (csy[k:] - csy[:-k]) / float(k)
    px = np.pad(by, ((0, 0), (radius, radius)), mode="edge")
    csx = np.cumsum(np.pad(px, ((0, 0), (1, 0)), mode="constant"), axis=1)
    return (csx[:, k:] - csx[:, :-k]) / float(k)


def compute_normal_curvature(n_gl_rgb: np.ndarray, uv_mask: np.ndarray, strength: float = 2.6) -> np.ndarray:
    """Multi-scale tangent-space curvature [0..1] from OpenGL (+Y) normal (0.5=flat, >0.5=ridge, <0.5=crease)."""
    res = int(n_gl_rgb.shape[0])
    sc = max(1.0, res / 1024.0)
    nx = n_gl_rgb[:, :, 0].astype(np.float32) * 2.0 - 1.0
    ny = n_gl_rgb[:, :, 1].astype(np.float32) * 2.0 - 1.0
    dnx, dny = np.zeros_like(nx), np.zeros_like(ny)
    dnx[:, 1:-1] = 0.5 * (nx[:, 2:] - nx[:, :-2])
    dny[1:-1, :] = 0.5 * (ny[2:, :] - ny[:-2, :])
    div = np.where(uv_mask, dnx + dny, 0.0)
    curv = (
        0.45 * _box_blur_2d(div, max(1, int(round(1.5 * sc))))
        + 0.35 * _box_blur_2d(div, max(2, int(round(5.0 * sc))))
        + 0.20 * _box_blur_2d(div, max(4, int(round(14.0 * sc))))
    )
    out = 0.5 + 0.5 * np.tanh(curv * float(strength) * (res / 512.0))
    return np.clip(np.where(uv_mask, out, 0.5), 0.0, 1.0).astype(np.float32)


def _save_rgba_png(arr_rgba: np.ndarray, out_path: Path) -> None:
    import bpy

    h, w, c = arr_rgba.shape
    if c != 4:
        raise ValueError(f"Expected RGBA array, got {arr_rgba.shape}")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    name = f"_Tier1Save_{out_path.stem}"
    if name in bpy.data.images:
        bpy.data.images.remove(bpy.data.images[name])
    img = bpy.data.images.new(name, width=w, height=h, alpha=True, float_buffer=False)
    img.colorspace_settings.name = "Non-Color"
    img.pixels.foreach_set(np.clip(arr_rgba, 0.0, 1.0).astype(np.float32).ravel())
    img.filepath_raw, img.file_format = str(out_path), "PNG"
    s = bpy.context.scene.render.image_settings
    pm, pd = s.color_mode, s.color_depth
    s.color_mode, s.color_depth = "RGBA", "8"
    img.save_render(str(out_path), scene=bpy.context.scene)
    s.color_mode, s.color_depth = pm, pd
    bpy.data.images.remove(img)


def _downsample_rgba(arr: np.ndarray, target_res: int) -> np.ndarray:
    cur = arr.astype(np.float32)
    while cur.shape[0] > target_res:
        h, w, c = cur.shape
        cur = cur.reshape(h // 2, 2, w // 2, 2, c).mean(axis=(1, 3))
    return np.clip(cur, 0.0, 1.0).astype(np.float32)


def _resolve_zones_rg(
    lp_obj: Any, bake_res: int, tintmask_path: str | None,
    zone1_mats: set[str], zone2_mats: set[str], uv_mask: np.ndarray,
) -> tuple[np.ndarray, np.ndarray, str]:
    """Resolve Tier 1 Zone1 (R=Leather/Belt) and Zone2 (G=Metal/Accent) at bake_res."""
    from murim_auto_tailor.stage_a_tex_ops import _load_image_file_rgb, dilate_outside_mask

    if tintmask_path and os.path.isfile(tintmask_path):
        tm = _load_image_file_rgb(tintmask_path, bake_res)
        z1 = np.clip(tm[:, :, 1], 0.0, 1.0).astype(np.float32)
        z2 = np.clip(tm[:, :, 2], 0.0, 1.0).astype(np.float32)
        s = z1 + z2
        over = s > 1.0
        if np.any(over):
            z1[over] /= s[over]
            z2[over] /= s[over]
        pack = dilate_outside_mask(np.stack([z1, z2, np.zeros_like(z1)], axis=2), uv_mask, iters=16)
        return pack[:, :, 0], pack[:, :, 1], f"tintmask:{Path(tintmask_path).name}"

    if zone1_mats or zone2_mats:
        z1 = np.zeros((bake_res, bake_res), dtype=np.float32)
        z2 = np.zeros((bake_res, bake_res), dtype=np.float32)
        me = lp_obj.data
        uv_layer = me.uv_layers.active
        me.calc_loop_triangles()
        mat_names = [m.name if m else "" for m in me.materials]
        for lt in me.loop_triangles:
            mname = mat_names[lt.material_index] if lt.material_index < len(mat_names) else ""
            target = z1 if mname in zone1_mats else (z2 if mname in zone2_mats else None)
            if target is None:
                continue
            pts = np.array([uv_layer.data[li].uv[:] for li in lt.loops], dtype=np.float32) * (bake_res - 1)
            x0, x1 = max(0, int(np.floor(pts[:, 0].min()))), min(bake_res - 1, int(np.ceil(pts[:, 0].max())))
            y0, y1 = max(0, int(np.floor(pts[:, 1].min()))), min(bake_res - 1, int(np.ceil(pts[:, 1].max())))
            if x1 < x0 or y1 < y0:
                continue
            yy, xx = np.mgrid[y0 : y1 + 1, x0 : x1 + 1]
            v0, v1, v2 = pts[0], pts[1], pts[2]
            e0 = (xx - v1[0]) * (v2[1] - v1[1]) - (yy - v1[1]) * (v2[0] - v1[0])
            e1 = (xx - v2[0]) * (v0[1] - v2[1]) - (yy - v2[1]) * (v0[0] - v2[0])
            e2 = (xx - v0[0]) * (v1[1] - v0[1]) - (yy - v0[1]) * (v1[0] - v0[0])
            inside = ((e0 >= -1e-4) & (e1 >= -1e-4) & (e2 >= -1e-4)) | ((e0 <= 1e-4) & (e1 <= 1e-4) & (e2 <= 1e-4))
            target[y0 : y1 + 1, x0 : x1 + 1][inside] = 1.0
        pack = dilate_outside_mask(np.stack([z1, z2, np.zeros_like(z1)], axis=2), uv_mask, iters=16)
        return pack[:, :, 0], pack[:, :, 1], "material_slots"

    z = np.zeros((bake_res, bake_res), dtype=np.float32)
    return z, z.copy(), "single_zone_cloth"


def _attach_tier1_preview_material(lp_obj: Any, normal_path: Path, util_path: Path, mat_name: str) -> None:
    """Attach clean 2-file Tier 1 Blender preview material (N + UtilMask) and tag object."""
    import bpy

    lp_obj["murim_texture_tier"] = "tier1"
    mat = bpy.data.materials.get(mat_name) or bpy.data.materials.new(mat_name)
    if not mat.node_tree:
        mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out, bsdf = nt.nodes.new("ShaderNodeOutputMaterial"), nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Roughness"].default_value = 0.85
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    img_n = bpy.data.images.load(str(normal_path), check_existing=True)
    img_n.colorspace_settings.name = "Non-Color"
    tn, sep_n = nt.nodes.new("ShaderNodeTexImage"), nt.nodes.new("ShaderNodeSeparateColor")
    inv_g, cmb_n, nmap = nt.nodes.new("ShaderNodeMath"), nt.nodes.new("ShaderNodeCombineColor"), nt.nodes.new("ShaderNodeNormalMap")
    tn.image, inv_g.operation = img_n, "SUBTRACT"
    inv_g.inputs[0].default_value = 1.0
    nt.links.new(tn.outputs["Color"], sep_n.inputs["Color"])
    nt.links.new(sep_n.outputs["Red"], cmb_n.inputs["Red"])
    nt.links.new(sep_n.outputs["Green"], inv_g.inputs[1])
    nt.links.new(inv_g.outputs["Value"], cmb_n.inputs["Green"])
    nt.links.new(sep_n.outputs["Blue"], cmb_n.inputs["Blue"])
    nt.links.new(cmb_n.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

    img_u = bpy.data.images.load(str(util_path), check_existing=True)
    img_u.colorspace_settings.name = "Non-Color"
    tu, sep_u = nt.nodes.new("ShaderNodeTexImage"), nt.nodes.new("ShaderNodeSeparateColor")
    tu.image = img_u
    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type, mix_ao.blend_type = "RGBA", "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 1.0
    mix_ao.inputs[6].default_value = (0.42, 0.44, 0.48, 1.0)
    nt.links.new(tu.outputs["Color"], sep_u.inputs["Color"])
    nt.links.new(sep_u.outputs["Blue"], mix_ao.inputs[7])
    nt.links.new(mix_ao.outputs[2], bsdf.inputs["Base Color"])

    lp_obj.data.materials.clear()
    lp_obj.data.materials.append(mat)


def bake_tier1_textures(
    lp_obj: Any, hp_obj: Any | None, out_dir: Path, tex_prefix: str, *,
    bake_res: int = 2048, final_res: int = 1024, normal_samples: int = 16, ao_samples: int = 64,
    ao_floor: float = 0.28, curvature_strength: float = 2.6, tintmask_path: str | None = None,
    existing_normal_path: str | None = None, zone1_mats: set[str] | None = None, zone2_mats: set[str] | None = None,
) -> dict[str, Any]:
    """Bake 2-file Tier 1 Hybrid textures (MacroNormal DX -Y + RGBA UtilMask) on Cycles GPU."""
    import bpy
    from murim_auto_tailor.mesh_utils import ensure_object_mode
    from murim_auto_tailor.stage_a_adaptive_bake import _cycles_bake_to_array, _enable_cycles_gpu
    from murim_auto_tailor.stage_a_cage import build_adaptive_custom_cage, rebake_backface_miss_texels_frontfacing, verify_hp_lp_alignment
    from murim_auto_tailor.stage_a_tex_ops import (
        _dilate_bool_mask, _erode_bool_mask, _load_image_file_rgb, _save_rgb_image,
        dilate_outside_mask, rasterize_uv_mask, repair_zero_area_uv_faces, smooth_overhang_normal_cliffs, ssaa_downsample_2x,
    )

    t0 = time.perf_counter()
    ensure_object_mode()
    out_dir.mkdir(parents=True, exist_ok=True)
    zero_uv = repair_zero_area_uv_faces(lp_obj)
    uv_mask = rasterize_uv_mask(lp_obj, bake_res)
    device = _enable_cycles_gpu(bpy.context.scene)

    cage_obj, align_res = None, None
    if hp_obj is not None:
        align_res = verify_hp_lp_alignment(hp_obj, lp_obj)
        if not align_res.get("pass"):
            raise RuntimeError(f"HP/LP alignment lock FAILED: {align_res}")
        cage_obj, _ = build_adaptive_custom_cage(lp_obj, hp_obj)

    vis_bak = [(o, o.hide_render) for o in bpy.data.objects if o.type == "MESH"]
    for o, _ in vis_bak:
        o.hide_render = o not in (lp_obj, hp_obj)
    n_path, u_path = out_dir / f"{tex_prefix}_N.png", out_dir / f"{tex_prefix}_UtilMask.png"
    bf_rescued = np.zeros((bake_res, bake_res), dtype=bool)

    try:
        if hp_obj is not None:
            raw_n, n_img = _cycles_bake_to_array(lp_obj, hp_obj, cage_obj, "NORMAL", bake_res, normal_samples, margin=48)
            bpy.data.images.remove(n_img)
            raw_n, bf_rescued, _ = rebake_backface_miss_texels_frontfacing(lp_obj, hp_obj, raw_n, uv_mask)
            er_n = _erode_bool_mask(uv_mask, max(1, round(bake_res / 2048.0)))
            n_seed = (er_n & (raw_n[:, :, 2] >= 0.65)) | (uv_mask & (~_dilate_bool_mask(er_n, 2 * max(1, round(bake_res / 2048.0)))))
            n_gl_hi = dilate_outside_mask(raw_n, n_seed, iters=20)
            n_gl_hi[er_n] = raw_n[er_n]
            n_gl_hi, _ = smooth_overhang_normal_cliffs(n_gl_hi, uv_mask)
            n_gl_hi = dilate_outside_mask(n_gl_hi, n_seed, iters=20)
            hp_ao_rgb, hp_ao_img = _cycles_bake_to_array(lp_obj, hp_obj, cage_obj, "AO", bake_res, ao_samples, margin=48)
            bpy.data.images.remove(hp_ao_img)
            hp_obj.hide_render = True
            lp_ao_rgb, lp_ao_img = _cycles_bake_to_array(lp_obj, None, None, "AO", bake_res, ao_samples, margin=48)
            bpy.data.images.remove(lp_ao_img)
            ao_raw = np.clip(0.60 * np.where(bf_rescued, lp_ao_rgb[:, :, 0], hp_ao_rgb[:, :, 0]) + 0.40 * lp_ao_rgb[:, :, 0], 0.0, 1.0)
        else:
            if existing_normal_path and os.path.isfile(existing_normal_path):
                n_gl_hi = _load_image_file_rgb(existing_normal_path, bake_res).copy()
                n_gl_hi[:, :, 1] = 1.0 - n_gl_hi[:, :, 1]
            else:
                raw_n, n_img = _cycles_bake_to_array(lp_obj, None, None, "NORMAL", bake_res, normal_samples, margin=48)
                bpy.data.images.remove(n_img)
                n_gl_hi = dilate_outside_mask(raw_n, uv_mask, iters=20)
            lp_ao_rgb, lp_ao_img = _cycles_bake_to_array(lp_obj, None, None, "AO", bake_res, ao_samples, margin=48)
            bpy.data.images.remove(lp_ao_img)
            ao_raw = np.clip(lp_ao_rgb[:, :, 0], 0.0, 1.0)
    finally:
        for o, prev in vis_bak:
            o.hide_render = prev
        if cage_obj is not None and cage_obj.name in bpy.data.objects:
            bpy.data.objects.remove(cage_obj, do_unlink=True)

    ao_hi = dilate_outside_mask(np.repeat(np.clip(ao_floor + (1.0 - ao_floor) * ao_raw, ao_floor, 1.0)[:, :, None], 3, axis=2), uv_mask, iters=16)[:, :, 0]
    curv_hi = dilate_outside_mask(np.repeat(compute_normal_curvature(n_gl_hi, uv_mask, strength=curvature_strength)[:, :, None], 3, axis=2), uv_mask, iters=16)[:, :, 0]
    z1_hi, z2_hi, zone_src = _resolve_zones_rg(lp_obj, bake_res, tintmask_path, zone1_mats or set(), zone2_mats or set(), uv_mask)
    util_final = _downsample_rgba(np.stack([z1_hi, z2_hi, ao_hi, curv_hi], axis=2), final_res)
    _save_rgba_png(util_final, u_path)

    wrote_normal = False
    if not (existing_normal_path and os.path.isfile(existing_normal_path) and hp_obj is None):
        n_dx_hi = n_gl_hi.copy()
        n_dx_hi[:, :, 1] = 1.0 - n_dx_hi[:, :, 1]
        n_final = ssaa_downsample_2x(n_dx_hi, is_normal=True) if bake_res == final_res * 2 else _downsample_rgba(
            np.concatenate([n_dx_hi, np.ones((bake_res, bake_res, 1), dtype=np.float32)], axis=2), final_res
        )[:, :, :3]
        _save_rgb_image(n_final, str(n_path), f"_Tier1N_{n_path.stem}", "Non-Color")
        wrote_normal = True
    else:
        n_path = Path(existing_normal_path)

    _attach_tier1_preview_material(lp_obj, n_path, u_path, f"M_{tex_prefix}_Tier1")
    u_in = util_final[_downsample_rgba(uv_mask[:, :, None].astype(np.float32), final_res)[:, :, 0] > 0.5]
    ao_std = float(u_in[:, 2].std()) if len(u_in) else 0.0
    curv_std = float(u_in[:, 3].std()) if len(u_in) else 0.0
    return {
        "ok": (ao_std > 0.01 and curv_std > 0.01), "tier": "tier1", "device": device,
        "bake_res": bake_res, "final_res": final_res, "zone_source": zone_src,
        "wrote_normal": wrote_normal, "normal_png": str(n_path), "utilmask_png": str(u_path),
        "zero_uv_repaired": zero_uv, "alignment": align_res,
        "stats": {
            "z1_mean": round(float(u_in[:, 0].mean()), 4) if len(u_in) else 0.0,
            "z2_mean": round(float(u_in[:, 1].mean()), 4) if len(u_in) else 0.0,
            "ao_min_mean_std": [round(float(u_in[:, 2].min()), 3), round(float(u_in[:, 2].mean()), 3), round(ao_std, 4)] if len(u_in) else [],
            "curv_min_mean_std": [round(float(u_in[:, 3].min()), 3), round(float(u_in[:, 3].mean()), 3), round(curv_std, 4)] if len(u_in) else [],
        },
        "seconds": round(time.perf_counter() - t0, 2),
    }


def main() -> int:
    _ensure_addon_path()
    import bpy
    from murim_auto_tailor.stage_a_gates import open_stage_a_workspace, save_lightweight_lp_blend

    p = argparse.ArgumentParser(description="Tier 1 Hybrid 2-File (N + UtilMask) Cycles GPU Baker")
    p.add_argument("--lp", required=True)
    p.add_argument("--lp-name", default=None)
    p.add_argument("--hp", default=None)
    p.add_argument("--out-dir", required=True)
    p.add_argument("--tex-prefix", required=True)
    p.add_argument("--bake-res", type=int, default=2048)
    p.add_argument("--final-res", type=int, default=1024)
    p.add_argument("--normal-samples", type=int, default=16)
    p.add_argument("--ao-samples", type=int, default=64)
    p.add_argument("--ao-floor", type=float, default=0.28)
    p.add_argument("--curvature-strength", type=float, default=2.6)
    p.add_argument("--tintmask", default=None)
    p.add_argument("--existing-normal", default=None)
    p.add_argument("--zone1-mats", default="")
    p.add_argument("--zone2-mats", default="")
    p.add_argument("--out-blend", default=None)
    ns = p.parse_args(_parse_argv())

    if ns.hp:
        lp, hp = open_stage_a_workspace(ns.lp, ns.hp, lp_name=ns.lp_name, auto_align_lp_to_hp=True)
    else:
        if ns.lp.lower().endswith(".blend"):
            bpy.ops.wm.open_mainfile(filepath=os.path.abspath(ns.lp))
        else:
            bpy.ops.wm.read_factory_settings(use_empty=True)
            (bpy.ops.import_scene.fbx if ns.lp.lower().endswith(".fbx") else bpy.ops.import_scene.gltf)(filepath=os.path.abspath(ns.lp))
        meshes = [o for o in bpy.data.objects if o.type == "MESH"]
        lp = bpy.data.objects.get(ns.lp_name) if ns.lp_name else max(meshes, key=lambda o: len(o.data.polygons))
        hp = None

    res = bake_tier1_textures(
        lp, hp, Path(ns.out_dir).resolve(), ns.tex_prefix,
        bake_res=ns.bake_res, final_res=ns.final_res, normal_samples=ns.normal_samples, ao_samples=ns.ao_samples,
        ao_floor=ns.ao_floor, curvature_strength=ns.curvature_strength,
        tintmask_path=os.path.abspath(ns.tintmask) if ns.tintmask else None,
        existing_normal_path=os.path.abspath(ns.existing_normal) if ns.existing_normal else None,
        zone1_mats={s.strip() for s in ns.zone1_mats.split(",") if s.strip()},
        zone2_mats={s.strip() for s in ns.zone2_mats.split(",") if s.strip()},
    )
    if ns.out_blend:
        res["saved_blend_mb"] = save_lightweight_lp_blend(lp, ns.out_blend).get("size_mb")
    print("PIPELINE_RESULT:" + json.dumps(res, ensure_ascii=False))
    return 0 if res.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
