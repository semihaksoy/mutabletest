"""Generate 32-deg Open A-Pose 4-View orthographic mannequin templates for Stage 0B Torso authoring.
Exports: main, pose_armature_to_open_apose, render_4view_mannequin
"""
from __future__ import annotations

import argparse
import json
import math
import os
import sys
from pathlib import Path
from typing import Any

import bpy
from mathutils import Vector
import numpy as np


def _find_project_root() -> tuple[Path, dict[str, Any]]:
    here = Path(__file__).resolve()
    for parent in (here.parent, *here.parents):
        cfg = parent / "Pipeline" / "pipeline_config.json"
        if cfg.is_file():
            return parent, json.loads(cfg.read_text(encoding="utf-8"))
    raise FileNotFoundError("Pipeline/pipeline_config.json not found.")


def _ensure_addon_path() -> None:
    addons = os.path.expandvars(r"%APPDATA%\Blender Foundation\Blender\5.2\scripts\addons")
    if os.path.isdir(addons) and addons not in sys.path:
        sys.path.insert(0, addons)


def _measure_arm_angles(arm: bpy.types.Object) -> dict[str, float]:
    """Measure downward arm angles (deg below horizontal) from evaluated pose bones."""
    bpy.context.view_layer.update()
    mw = arm.matrix_world
    out: dict[str, float] = {}
    for side in ("l", "r"):
        u = (mw @ arm.pose.bones[f"upperarm_{side}"].matrix).translation
        lo = (mw @ arm.pose.bones[f"lowerarm_{side}"].matrix).translation
        ha = (mw @ arm.pose.bones[f"hand_{side}"].matrix).translation
        d_ul, d_uh = lo - u, ha - u
        out[f"upper_to_lower_{side}"] = round(math.degrees(math.atan2(-d_ul.z, max(abs(d_ul.x), 1e-6))), 2)
        out[f"upper_to_hand_{side}"] = round(math.degrees(math.atan2(-d_uh.z, max(abs(d_uh.x), 1e-6))), 2)
    return out


def pose_armature_to_open_apose(
    arm: bpy.types.Object,
    target_angle_deg: float = 32.0,
    clavicle_share: float = 0.20,
) -> dict[str, float]:
    """Temporarily pose MetaHuman arms in-memory to exact `target_angle_deg` below horizontal."""
    _ensure_addon_path()
    from murim_auto_tailor.align_pose import rotate_pose_bone_world

    for pb in arm.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.location = (0.0, 0.0, 0.0)
        pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)
    bpy.context.view_layer.update()

    rest_ang = _measure_arm_angles(arm)
    fwd = Vector((0.0, 1.0, 0.0))
    # Iterative refinement (2 passes) hits exact target_angle_deg within +-0.05 deg
    for it in range(2):
        cur = _measure_arm_angles(arm)
        for side, sgn in (("l", -1.0), ("r", 1.0)):
            diff = cur[f"upper_to_lower_{side}"] - target_angle_deg
            if abs(diff) < 0.05:
                continue
            clav_d = diff * clavicle_share if it == 0 else 0.0
            ua_d = diff - clav_d
            if abs(clav_d) > 1e-3:
                rotate_pose_bone_world(arm, f"clavicle_{side}", fwd, sgn * clav_d)
            rotate_pose_bone_world(arm, f"upperarm_{side}", fwd, sgn * ua_d)
        bpy.context.view_layer.update()

    final_ang = _measure_arm_angles(arm)
    return {
        "rest_arm_angle_l_deg": rest_ang["upper_to_lower_l"],
        "rest_arm_angle_r_deg": rest_ang["upper_to_lower_r"],
        "posed_arm_angle_l_deg": final_ang["upper_to_lower_l"],
        "posed_arm_angle_r_deg": final_ang["upper_to_lower_r"],
        "posed_upper_to_hand_l_deg": final_ang["upper_to_hand_l"],
        "posed_upper_to_hand_r_deg": final_ang["upper_to_hand_r"],
    }


def _measure_body_geometry(body: bpy.types.Object, arm: bpy.types.Object) -> dict[str, Any]:
    """Capture exact posed 32-deg body metrics (armpit Z, shoulder Z, rib X, height, span)."""
    deps = bpy.context.evaluated_depsgraph_get()
    ev = body.evaluated_get(deps)
    me = ev.to_mesh()
    mw = body.matrix_world
    V = np.array([list(mw @ v.co) for v in me.vertices], dtype=np.float64)
    ev.to_mesh_clear()

    mw_a = arm.matrix_world
    ua_l = (mw_a @ arm.pose.bones["upperarm_l"].matrix).translation
    ua_r = (mw_a @ arm.pose.bones["upperarm_r"].matrix).translation
    la_l = (mw_a @ arm.pose.bones["lowerarm_l"].matrix).translation
    la_r = (mw_a @ arm.pose.bones["lowerarm_r"].matrix).translation
    sh_x = 0.5 * (abs(float(ua_l.x)) + abs(float(ua_r.x)))
    sh_z = 0.5 * (float(ua_l.z) + float(ua_r.z))

    # Measure bare armpit crease Z directly outside ribcage
    chest_m = (V[:, 2] >= sh_z - 0.24) & (V[:, 2] <= sh_z - 0.14) & (np.abs(V[:, 0]) < sh_x + 0.04)
    rib_x = float(np.percentile(np.abs(V[chest_m, 0]), 98)) if chest_m.sum() >= 20 else sh_x - 0.015
    ap_l = (V[:, 0] >= rib_x + 0.012) & (V[:, 0] <= rib_x + 0.048) & (V[:, 2] >= sh_z - 0.22) & (V[:, 2] <= sh_z + 0.02)
    ap_r = (V[:, 0] <= -(rib_x + 0.012)) & (V[:, 0] >= -(rib_x + 0.048)) & (V[:, 2] >= sh_z - 0.22) & (V[:, 2] <= sh_z + 0.02)
    sh_top_m = (np.abs(V[:, 0]) >= rib_x * 0.60) & (np.abs(V[:, 0]) <= sh_x + 0.02) & (V[:, 2] >= sh_z)
    body_pit_z = 0.5 * (float(V[ap_l, 2].min()) + float(V[ap_r, 2].min()))
    sh_top_z = float(np.percentile(V[sh_top_m, 2], 98)) if sh_top_m.sum() >= 10 else sh_z + 0.075
    return {
        "body_z_min_cm": round(float(V[:, 2].min()) * 100.0, 2),
        "body_z_max_cm": round(float(V[:, 2].max()) * 100.0, 2),
        "arm_span_cm": round(float(V[:, 0].max() - V[:, 0].min()) * 100.0, 2),
        "rib_x_cm": round(rib_x * 100.0, 2),
        "shoulder_width_cm": round(2.0 * sh_x * 100.0, 2),
        "shoulder_top_z_cm": round(sh_top_z * 100.0, 2),
        "body_armpit_z_cm": round(body_pit_z * 100.0, 2),
        "shoulder_to_armpit_cm": round((sh_top_z - body_pit_z) * 100.0, 2),
        "armpit_to_shoulder_width_ratio": round((sh_top_z - body_pit_z) / max(2.0 * sh_x, 1e-4), 4),
        "upperarm_l_cm": [round(float(ua_l.x) * 100.0, 2), round(float(ua_l.y) * 100.0, 2), round(float(ua_l.z) * 100.0, 2)],
        "lowerarm_l_cm": [round(float(la_l.x) * 100.0, 2), round(float(la_l.y) * 100.0, 2), round(float(la_l.z) * 100.0, 2)],
        "upperarm_r_cm": [round(float(ua_r.x) * 100.0, 2), round(float(ua_r.y) * 100.0, 2), round(float(ua_r.z) * 100.0, 2)],
        "lowerarm_r_cm": [round(float(la_r.x) * 100.0, 2), round(float(la_r.y) * 100.0, 2), round(float(la_r.z) * 100.0, 2)],
    }


def _setup_clay_material() -> bpy.types.Material:
    mat = bpy.data.materials.new("_Ref32_MannequinClay")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    n_out = nt.nodes.new("ShaderNodeOutputMaterial")
    n_bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    n_bsdf.inputs["Base Color"].default_value = (0.38, 0.40, 0.43, 1.0)
    n_bsdf.inputs["Roughness"].default_value = 0.58
    n_bsdf.inputs["Specular IOR Level"].default_value = 0.30
    nt.links.new(n_bsdf.outputs["BSDF"], n_out.inputs["Surface"])
    return mat


def _composite_over_white(rgba_path: Path) -> np.ndarray:
    im = bpy.data.images.load(str(rgba_path), check_existing=False)
    w, h = int(im.size[0]), int(im.size[1])
    buf = np.empty(w * h * 4, dtype=np.float32)
    im.pixels.foreach_get(buf)
    bpy.data.images.remove(im)
    arr = np.flipud(buf.reshape((h, w, 4))).copy()
    a = arr[:, :, 3:4]
    rgb = arr[:, :, :3] * a + (1.0 - a) * 1.0
    out = np.ones((h, w, 4), dtype=np.float32)
    out[:, :, :3] = np.clip(rgb, 0.0, 1.0)
    return out


def _save_rgba(arr_topdown: np.ndarray, out_path: Path) -> None:
    h, w = arr_topdown.shape[:2]
    im = bpy.data.images.new(name="_tmp_ref32_out", width=w, height=h, alpha=False)
    im.pixels.foreach_set(np.flipud(arr_topdown).astype(np.float32).ravel())
    im.filepath_raw = str(out_path)
    im.file_format = "PNG"
    im.save()
    bpy.data.images.remove(im)


def render_4view_mannequin(
    blend_path: Path,
    body_name: str,
    out_clean_png: Path,
    out_annot_png: Path,
    *,
    target_angle_deg: float = 32.0,
    tile_px: int = 1024,
    samples: int = 16,
) -> dict[str, Any]:
    """Render clean 2x2 #FFFFFF 32-deg A-Pose 4-View mannequin sheet + annotated diagnostic sheet."""
    _ensure_addon_path()
    from murim_auto_tailor.stage_a_preuv_pinch_qa import _draw_rect, _draw_text

    bpy.ops.wm.open_mainfile(filepath=str(blend_path))
    arm = bpy.data.objects["root"]
    body = bpy.data.objects[body_name]

    # Isolate ONLY headless mannequin body (hide head, hair, beard, brows, eyes)
    for obj in bpy.data.objects:
        if obj.type == "MESH":
            hide = obj != body
            obj.hide_viewport = hide
            obj.hide_render = hide
        elif obj.type == "LIGHT":
            obj.hide_render = True

    pose_stats = pose_armature_to_open_apose(arm, target_angle_deg=target_angle_deg)
    geom_stats = _measure_body_geometry(body, arm)

    mat = _setup_clay_material()
    body.data.materials.clear()
    body.data.materials.append(mat)

    sc = bpy.context.scene
    from murim_auto_tailor.stage_a_adaptive_bake import _enable_cycles_gpu
    _enable_cycles_gpu(sc)
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.render.film_transparent = True
    sc.render.resolution_x = tile_px
    sc.render.resolution_y = tile_px
    sc.render.resolution_percentage = 100
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.look = "None"
    sc.view_settings.exposure = 0.0

    # Neutral bright studio world + soft directional key/fill lights
    if not sc.world:
        sc.world = bpy.data.worlds.new("_Ref32_World")
    sc.world.use_nodes = True
    wnt = sc.world.node_tree
    wnt.nodes.clear()
    w_bg = wnt.nodes.new("ShaderNodeBackground")
    w_bg.inputs["Color"].default_value = (0.72, 0.74, 0.78, 1.0)
    w_bg.inputs["Strength"].default_value = 0.45
    w_out = wnt.nodes.new("ShaderNodeOutputWorld")
    wnt.links.new(w_bg.outputs["Background"], w_out.inputs["Surface"])

    mid_z = 0.5 * (geom_stats["body_z_min_cm"] + geom_stats["body_z_max_cm"]) * 0.01
    span = max(geom_stats["body_z_max_cm"] - geom_stats["body_z_min_cm"], geom_stats["arm_span_cm"]) * 0.01
    ortho_sc = span * 1.12
    target = Vector((0.0, 0.0, mid_z))

    cam_data = bpy.data.cameras.new("_Ref32_Cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = ortho_sc
    cam_data.clip_start = 0.05
    cam_data.clip_end = 50.0
    cam_obj = bpy.data.objects.new("_Ref32_Cam", cam_data)
    sc.collection.objects.link(cam_obj)
    sc.camera = cam_obj

    # Soft studio key light that follows each camera at a 35-deg offset for clear 3D form
    lt_data = bpy.data.lights.new("_Ref32_Key", type="AREA")
    lt_data.energy = 75.0
    lt_data.size = 2.2
    lt_obj = bpy.data.objects.new("_Ref32_Key", lt_data)
    sc.collection.objects.link(lt_obj)

    views = [
        ("FRONT",       Vector((0.0, -3.2, mid_z)), Vector((1.2, -3.0, mid_z + 1.2))),
        ("LEFT (<-)",   Vector((3.2,  0.0, mid_z)), Vector((3.0, -1.2, mid_z + 1.2))),
        ("RIGHT (->)",  Vector((-3.2, 0.0, mid_z)), Vector((-3.0, -1.2, mid_z + 1.2))),
        ("BACK",        Vector((0.0,  3.2, mid_z)), Vector((-1.2, 3.0, mid_z + 1.2))),
    ]

    tmp_png = out_clean_png.parent / f"_tmp_{out_clean_png.stem}.png"
    tiles: list[np.ndarray] = []
    for _lbl, c_pos, l_pos in views:
        cam_obj.location = c_pos
        cam_obj.rotation_euler = (target - c_pos).to_track_quat("-Z", "Y").to_euler()
        lt_obj.location = l_pos
        lt_obj.rotation_euler = (target - l_pos).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = str(tmp_png)
        bpy.ops.render.render(write_still=True)
        tiles.append(_composite_over_white(tmp_png))
    if tmp_png.is_file():
        tmp_png.unlink()

    # Assemble clean 2048x2048 2x2 #FFFFFF sheet (ZERO overlays/lines — pure Nano Banana reference!)
    clean = np.ones((tile_px * 2, tile_px * 2, 4), dtype=np.float32)
    coords = [(0, 0), (0, tile_px), (tile_px, 0), (tile_px, tile_px)]
    for t_img, (ry, rx) in zip(tiles, coords):
        clean[ry:ry + tile_px, rx:rx + tile_px, :] = t_img
    _save_rgba(clean, out_clean_png)

    # Assemble annotated diagnostic sheet (labels + 32-deg arm axis & armpit Z guides)
    annot = clean.copy()
    annot[tile_px - 1:tile_px + 1, :, :3] = (0.12, 0.65, 0.85)
    annot[:, tile_px - 1:tile_px + 1, :3] = (0.12, 0.65, 0.85)
    for (lbl, _, _), (ry, rx) in zip(views, coords):
        _draw_rect(annot, rx + 12, ry + 12, rx + 360, ry + 50, (0.08, 0.10, 0.14, 1.0))
        _draw_text(
            annot, rx + 20, ry + 20,
            f"{lbl}  ARM:{pose_stats['posed_arm_angle_l_deg']:.1f}DEG",
            (0.96, 0.98, 1.0, 1.0), scale=2,
        )
    # Draw exact armpit Z guide line on FRONT and BACK tiles
    pit_y_frac = 0.5 - ((geom_stats["body_armpit_z_cm"] * 0.01) - mid_z) / ortho_sc
    pit_py = int(np.clip(round(pit_y_frac * tile_px), 0, tile_px - 1))
    for ry, rx in ((0, 0), (tile_px, tile_px)):
        annot[ry + max(0, pit_py - 1):ry + min(tile_px, pit_py + 2), rx + 60:rx + tile_px - 60, :3] = (0.10, 0.72, 0.35)
    _save_rgba(annot, out_annot_png)

    return {
        "clean_png": f"RawAssets/02_Templates/{out_clean_png.name}",
        "annotated_png": f"RawAssets/02_Templates/{out_annot_png.name}",
        "ortho_scale_m": round(ortho_sc, 4),
        "pose": pose_stats,
        "geometry": geom_stats,
    }


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--angle", type=float, default=32.0)
    ap.add_argument("--tile-px", type=int, default=1024)
    ap.add_argument("--samples", type=int, default=16)
    ap.add_argument("--genders", default="m,f")
    args = ap.parse_args(argv)

    root, cfg = _find_project_root()
    tpl_dir = root / cfg["raw_assets_root_rel"] / "02_Templates"
    want = [g.strip().lower() for g in args.genders.split(",") if g.strip()]
    specs = {
        "m": ("male_mh_base.blend", "SK_Male_MH_Body"),
        "f": ("female_mh_base.blend", "SK_Female_MH_Body"),
    }
    meta: dict[str, Any] = {"target_arm_angle_deg": args.angle, "genders": {}}
    for g in want:
        bfn, bname = specs[g]
        res = render_4view_mannequin(
            tpl_dir / bfn,
            bname,
            tpl_dir / f"ref_32deg_apose_4view_{g}.png",
            tpl_dir / f"ref_32deg_apose_4view_{g}_annotated.png",
            target_angle_deg=args.angle,
            tile_px=args.tile_px,
            samples=args.samples,
        )
        meta["genders"][g] = res

    meta_path = tpl_dir / "ref_32deg_apose_meta.json"
    meta_path.write_text(json.dumps(meta, indent=2), encoding="utf-8")
    print("PIPELINE_RESULT:" + json.dumps({"pass": True, "meta_path": str(meta_path), "genders": list(meta["genders"].keys())}))


if __name__ == "__main__":
    main()
