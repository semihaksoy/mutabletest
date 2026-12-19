"""Whitelisted pipeline job command builders for Blender headless & UE 5.9 MCP workers.
Exports: build_job_command.
"""
from __future__ import annotations

from pathlib import Path
from typing import Any

from .config import PipelinePaths
from .scanner import scan_asset_detail


def _resolve_gender_blend(paths: PipelinePaths, raw_dir: Path, detail, gender: str) -> Path:
    gcfg = detail.manifest.get("genders", {}).get(gender, {})
    blend_rel = gcfg.get("blend_rel", "")
    if blend_rel:
        cand = raw_dir / blend_rel
        if cand.is_file():
            return cand
    token = "_m." if gender == "male" else "_f."
    for e in detail.files.get("source", []):
        if e.is_blend and (token in e.name.lower() or (gender == "male" and "baked" in e.name.lower())):
            return paths.resolve_safe(e.rel_path)
    raise ValueError(f"No {gender} .blend source found for {detail.id}")


def build_job_command(
    paths: PipelinePaths,
    action_id: str,
    asset_id: str,
    params: dict[str, Any],
) -> tuple[str, list[str]]:
    """Return (human_label, argv_list) for a whitelisted Pipeline Hub action."""
    if action_id == "ue5_health_check":
        script = paths.scripts_root / "ue5" / "run_quick_co_health_check.py"
        return "UE 5.9 Health & CO Check", [str(paths.python_exe), str(script)]

    detail = scan_asset_detail(paths, asset_id)
    if detail is None:
        raise ValueError(f"Asset not found: {asset_id}")

    raw_dir = paths.resolve_safe(detail.raw_dir_rel)
    opt_name = detail.ue_option_name or detail.name.replace(" ", "")

    if action_id == "transfer_male_to_female":
        src_blend = _resolve_gender_blend(paths, raw_dir, detail, "male")
        f_cfg = detail.manifest.get("genders", {}).get("female", {})
        f_rel = f_cfg.get("blend_rel") or f"source/{detail.id}_f.blend"
        out_blend = raw_dir / f_rel
        script = paths.scripts_root / "blender" / "transfer_male_to_female.py"
        cmd = [
            str(paths.blender_exe), "--background", "--python", str(script), "--",
            "--src", str(src_blend),
            "--out", str(out_blend),
            "--json", str(raw_dir / "qa" / "transfer_m2f_report.json"),
            "--render-dir", str(raw_dir / "qa" / "transfer_renders"),
            "--export-fbx-dir", str(raw_dir / "exports"),
        ]
        return f"Male → Female Transfer ({detail.name})", cmd

    if action_id == "generate_dye_tintmask":
        tex_dir = raw_dir / "textures"
        if not tex_dir.is_dir():
            raise ValueError(f"Textures directory missing: {tex_dir}")
        script = paths.scripts_root / "blender" / "generate_dye_tintmask.py"
        suffix = str(params.get("suffix", "_BC.png"))
        mode = str(params.get("mode", "auto"))
        cmd = [str(paths.python_exe), str(script), "--dir", str(tex_dir), "--suffix", suffix, "--mode", mode]
        return f"RGB Dye TintMask ({detail.name})", cmd

    if action_id == "generate_bvh_masks":
        gender = str(params.get("gender", "male")).lower()
        blend_path = _resolve_gender_blend(paths, raw_dir, detail, gender)
        gcfg = detail.manifest.get("genders", {}).get(gender, {})
        slots = gcfg.get("slot_objs", {})
        masks = gcfg.get("mask_names", {})
        script = paths.scripts_root / "blender" / "generate_body_remove_masks.py"
        out_dir = raw_dir / "exports" / "Masks"
        audit_json = raw_dir / "qa" / f"bvh_masks_{gender}_audit.json"
        cmd = [
            str(paths.blender_exe), "--background", str(blend_path), "--python", str(script), "--",
            "--body", gcfg.get("body_obj", "SK_Male_MH_Body" if gender == "male" else "SK_Female_MH_Body"),
            "--out-dir", str(out_dir), "--audit-json", str(audit_json),
        ]
        if slots.get("torso") and masks.get("torso"):
            cmd += [
                "--torso", slots["torso"], "--torso-mask", masks["torso"],
                "--torso-z-min", "0.94" if gender == "male" else "0.88",
                "--torso-z-max", "1.54" if gender == "male" else "1.44",
                "--torso-erode", "4" if gender == "male" else "3",
                "--torso-wrist-extra-erode", "3" if gender == "male" else "4",
                "--torso-collar-extra-erode", "1" if gender == "male" else "2",
            ]
        if slots.get("legs") and masks.get("legs"):
            cmd += [
                "--legs", slots["legs"], "--legs-mask", masks["legs"],
                "--legs-z-max", "1.07" if gender == "male" else "1.04",
                "--legs-erode", "3" if gender == "male" else "2",
            ]
        if slots.get("feet") and masks.get("feet"):
            cmd += [
                "--feet", slots["feet"], "--feet-mask", masks["feet"],
                "--feet-z-max", "0.37" if gender == "male" else "0.36",
                "--feet-erode", "3",
            ]
        return f"BVH Masks ({detail.name} / {gender.title()})", cmd

    if action_id == "generate_clip_volumes":
        script = paths.scripts_root / "blender" / "generate_clip_volumes.py"
        genders_cfg = detail.manifest.get("genders", {})
        inferred_g = [c for k, c in (("male", "M"), ("female", "F")) if genders_cfg.get(k, {}).get("enabled")]
        slot_map = {"torso": "UnderTorso", "legs": "UnderLegs", "feet": "UnderFeet"}
        inferred_s: list[str] = []
        for gcfg in genders_cfg.values():
            for sk in gcfg.get("mask_names", {}):
                mapped = slot_map.get(str(sk).lower())
                if mapped and mapped not in inferred_s:
                    inferred_s.append(mapped)
        genders = str(params.get("genders") or (",".join(inferred_g) if inferred_g else "M,F")).upper()
        slots = str(params.get("slots") or (",".join(inferred_s) if inferred_s else "UnderTorso,UnderLegs,UnderFeet"))
        cmd = [
            str(paths.blender_exe), "--background", "--python", str(script), "--",
            "--set", opt_name, "--slots", slots, "--genders", genders,
            "--report-json", str(raw_dir / "qa" / "clip_volumes_report.json"),
        ]
        if params.get("dry_run"):
            cmd.append("--dry-run")
        return f"3D ClipVolumes ({detail.name})", cmd

    if action_id == "register_outfit_child_co":
        script = paths.scripts_root / "ue5" / "register_outfit_child_co.py"
        gender = str(params.get("gender", "both")).lower()
        cmd = [str(paths.python_exe), str(script), "--asset-id", detail.id, "--gender", gender]
        if params.get("dry_run"):
            cmd.append("--dry-run")
        return f"Register Child-CO ({detail.name})", cmd

    if action_id == "reimport_masks_ue5":
        script = paths.scripts_root / "ue5" / "reimport_masks_and_compile.py"
        return f"UE5 Reimport & Compile ({detail.name})", [str(paths.python_exe), str(script), "--outfit", opt_name]

    if action_id == "run_mask_qa_48":
        script = paths.scripts_root / "ue5" / "run_mask_hole_anim_qa_gate.py"
        return f"48-Case Mask & Anim QA ({detail.name})", [str(paths.python_exe), str(script), "--outfit", opt_name]

    if action_id == "run_cloth_qa_ue5":
        script = paths.scripts_root / "ue5" / "run_cpp_clothing_audit_ue5.py"
        gender = str(params.get("gender", "both")).lower()
        cmd = [str(paths.python_exe), str(script), "--outfit", opt_name, "--gender", gender]
        cross_set = str(params.get("cross_set", "")).strip()
        if cross_set:
            cmd += ["--cross-set", cross_set]
        return f"UE5 Live Cloth & LOD QA ({detail.name})", cmd

    if action_id == "run_haircard_qa":
        blends = [e for e in detail.files.get("source", []) if e.is_blend]
        if not blends:
            raise ValueError(f"No source .blend found for groom {detail.id}")
        blend_path = paths.resolve_safe(blends[0].rel_path)
        script = paths.scripts_root / "blender" / "audit_haircards_aaa_gate.py"
        out_json = raw_dir / "qa" / "haircard_aaa_gate_report.json"
        cmd = [
            str(paths.blender_exe), "--background", str(blend_path), "--python", str(script), "--",
            "--json", str(out_json),
        ]
        if params.get("render_diagnostics"):
            cmd += ["--render-dir", str(raw_dir / "qa" / "renders")]
        return f"Haircard 10-Gate AAA QA ({detail.name})", cmd

    raise ValueError(f"Unsupported action_id: {action_id}")
