"""Unified reusable CLI runner for Stage-A Steps 0, 1A, 1B, 2, 3, and 4 in Blender 5.2.
Exports: main
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from typing import Any

import bpy


def _parse_argv() -> list[str]:
    return sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []


def _import_mesh(path: str, name_hint: str | None = None) -> bpy.types.Object:
    abs_p = os.path.abspath(path)
    ext = os.path.splitext(abs_p)[1].lower()
    before = set(bpy.data.objects)
    if ext == ".blend":
        with bpy.data.libraries.load(abs_p, link=False) as (df, dt):
            dt.objects = [name_hint] if (name_hint and name_hint in df.objects) else list(df.objects)
        for o in dt.objects:
            if o is not None:
                bpy.context.collection.objects.link(o)
    elif ext == ".fbx":
        bpy.ops.import_scene.fbx(filepath=abs_p)
    elif ext in (".glb", ".gltf"):
        bpy.ops.import_scene.gltf(filepath=abs_p)
    else:
        raise ValueError(f"Unsupported mesh extension: {ext}")
    meshes = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    if not meshes:
        raise RuntimeError(f"No MESH loaded from {abs_p}")
    meshes.sort(key=lambda o: (0 if (name_hint and o.name == name_hint) else 1, -len(o.data.polygons)))
    return meshes[0]


def _run_step0(args: argparse.Namespace) -> dict[str, Any]:
    from murim_auto_tailor.stage_a_gates import run_stage0_plates_gate

    plates = {"front": args.front, "back": args.back, "left": args.left, "right": args.right}
    res = run_stage0_plates_gate(
        plates, args.out_dir, args.prefix, slot=args.slot, sleeve_style=args.sleeve_style
    )
    return {"ok": bool(res.get("pass")), "step": "0", "blocking_reasons": res.get("blocking_reasons", []), "cert_path": res.get("cert_path"), "sheets": res.get("sheets", {})}


def _run_step1a(args: argparse.Namespace) -> dict[str, Any]:
    from murim_auto_tailor.stage_a_gates import load_external_hp_readonly, run_step1a_hp_gate

    bpy.ops.wm.read_factory_settings(use_empty=True)
    hp = load_external_hp_readonly(args.hp, hp_name=args.hp_name or "StageA_HP")
    res = run_step1a_hp_gate(
        hp, args.out_dir, args.prefix, slot=args.slot,
        cap_trash_ratio=args.cap_trash_ratio, cloth_mode=args.cloth_mode,
        gender=args.gender, sleeve_style=args.sleeve_style,
    )
    return {"ok": bool(res.get("pass")), "step": "1a", "blocking_reasons": res.get("blocking_reasons", []), "cert_path": res.get("cert_path"), "sheets": res.get("sheets", {})}


def _run_step1b_triage(args: argparse.Namespace) -> dict[str, Any]:
    from murim_auto_tailor.stage_a_gates import open_stage_a_workspace, triage_raw_garment_lp

    if args.hp:
        lp, hp = open_stage_a_workspace(args.lp, args.hp, lp_name=args.lp_name, auto_align_lp_to_hp=True)
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        lp, hp = _import_mesh(args.lp, args.lp_name), None
    res = triage_raw_garment_lp(
        lp, hp, out_dir=args.out_dir, prefix=args.prefix, render_sheet=bool(args.out_dir and not args.no_render),
    )
    res["step"] = "1b-triage"
    return res


def _run_step1b_prep(args: argparse.Namespace) -> dict[str, Any]:
    from murim_auto_tailor.stage_a_gates import (
        open_hollow_garment_shell,
        open_stage_a_workspace,
        run_universal_preuv_gate,
        save_lightweight_lp_blend,
    )
    from murim_auto_tailor.stage_a_preuv_repair import repair_preuv_shading_and_topology

    lp, hp = open_stage_a_workspace(args.lp, args.hp, lp_name=args.lp_name, auto_align_lp_to_hp=True)
    if args.lp_rename:
        lp.name = args.lp_rename
    sh = open_hollow_garment_shell(
        lp, hp, slot=args.slot,
        prune_tiny_scraps=args.prune_scraps,
        open_closed_cavities=args.open_closed_cavities,
        open_top_cap=args.open_top_cap,
        open_finger_tips=args.open_finger_tips,
        has_sleeves=args.has_sleeves,
        cloth_lower_skirt=args.cloth_lower_skirt,
        skirt_top_ratio=args.skirt_top_ratio,
        add_missing_inner_lips=args.add_rolled_lips,
        equalize_cuffs=args.equalize_cuffs,
        collar_depth_mm=args.collar_depth_mm,
        cuff_depth_mm=args.cuff_depth_mm,
        trim_deep_funnels_mm=args.trim_deep_funnels_mm,
    )
    rep = {} if args.no_repair else repair_preuv_shading_and_topology(lp, hp, equalize_cuffs=args.equalize_cuffs)
    gate = run_universal_preuv_gate(lp, hp, slot=args.slot, mode="fast")
    saved = save_lightweight_lp_blend(lp, args.out_blend, qa_dir_to_clean=args.out_dir) if args.out_blend else None
    return {
        "ok": bool(gate.get("pass")),
        "step": "1b-prep",
        "shell": {
            "mode": sh.get("mode"),
            "loops": sh.get("boundary_loop_count"),
            "final_faces": sh.get("final_faces"),
            "top_cups": sh.get("top_cups_opened", 0),
            "finger_cups": sh.get("finger_cups_opened", 0),
            "rolled_lips": len(sh.get("rolled_lips_added", [])),
        },
        "repaired": not args.no_repair,
        "repair_cuffs_eq": rep.get("cuffs_equalized", 0),
        "blocking_reasons": gate.get("blocking_reasons", []),
        "cuff_pairs": gate.get("cuff_symmetry_guard", {}).get("pairs", []),
        "skirt_pockets": gate.get("skirt_double_wall_guard", {}).get("cluster_count", 0),
        "saved_blend_mb": saved.get("size_mb") if saved else None,
        "mesh_sha256": gate.get("mesh_sha256"),
    }


def _run_step1b_gate(args: argparse.Namespace) -> dict[str, Any]:
    from murim_auto_tailor.stage_a_gates import (
        export_verified_preuv_fbx,
        open_stage_a_workspace,
        run_universal_preuv_gate,
    )

    lp, hp = open_stage_a_workspace(args.lp, args.hp, lp_name=args.lp_name, auto_align_lp_to_hp=True)
    ver_rims = [int(x) for x in args.verified_rim_loops.split(",") if x.strip()] if args.verified_rim_loops else None
    gate = run_universal_preuv_gate(
        lp, hp, out_dir=args.out_dir, prefix=args.prefix, slot=args.slot,
        mode=args.mode, verified_asymmetric_rim_loops=ver_rims,
    )
    exp_res = None
    if args.export_fbx:
        cert_p = args.cert or gate.get("cert_path")
        exp_res = export_verified_preuv_fbx(lp, args.export_fbx, cert_p)
    return {
        "ok": bool(gate.get("pass")) and (True if exp_res is None else bool(exp_res.get("ok", True))),
        "step": "1b-gate",
        "mode": gate.get("mode"),
        "blocking_reasons": gate.get("blocking_reasons", []),
        "cert_path": gate.get("cert_path"),
        "mesh_sha256": gate.get("mesh_sha256"),
        "sheets": gate.get("sheets", {}),
        "export": exp_res,
    }


def _run_step2(args: argparse.Namespace) -> dict[str, Any]:
    from murim_auto_tailor.stage_a_gates import repack_uv_clean_seams, run_step2_uv_gate, save_lightweight_lp_blend

    bpy.ops.wm.read_factory_settings(use_empty=True)
    lp_uv = _import_mesh(args.lp_uv, args.lp_name)
    lp_clean = _import_mesh(args.lp_clean, args.lp_name) if args.lp_clean else None
    repack_res = repack_uv_clean_seams(lp_uv) if args.repack_seams else None
    waive_list = [r.strip() for r in (args.waive_uv_rules or "").split(",") if r.strip()]
    res = run_step2_uv_gate(
        lp_uv, lp_clean, args.out_dir, args.prefix,
        slot=args.slot, min_quad_pct=args.min_quad_pct,
        allow_center_front_seam=args.allow_center_front_seam,
        waive_rules=waive_list, waive_reason=args.waive_reason,
    )
    if args.out_blend:
        save_lightweight_lp_blend(lp_uv, args.out_blend, qa_dir_to_clean=args.out_dir)
    return {
        "ok": bool(res.get("pass")), "step": "2", "repack": repack_res,
        "blocking_reasons": res.get("blocking_reasons", []),
        "warnings": res.get("warnings", []),
        "waived_rules": res.get("waived_rules", []),
        "cert_path": res.get("cert_path"), "sheets": res.get("sheets", {}),
    }


def _run_step3(args: argparse.Namespace) -> dict[str, Any]:
    from murim_auto_tailor.stage_a_gates import run_step3_pbr_gate

    bpy.ops.wm.read_factory_settings(use_empty=True)
    lp_pbr = _import_mesh(args.lp_pbr, args.lp_name)
    lp_uv = _import_mesh(args.lp_uv, args.lp_name) if args.lp_uv else None
    res = run_step3_pbr_gate(lp_pbr, lp_uv, args.out_dir, args.prefix, expected_tex_res=args.expected_tex_res)
    return {"ok": bool(res.get("pass")), "step": "3", "blocking_reasons": res.get("blocking_reasons", []), "cert_path": res.get("cert_path"), "sheets": res.get("sheets", {})}


def _run_step4(args: argparse.Namespace) -> dict[str, Any]:
    from murim_auto_tailor.stage_a_gates import (
        open_stage_a_workspace,
        run_step4_bake_gate,
        save_lightweight_lp_blend,
    )

    lp, hp = open_stage_a_workspace(args.lp, args.hp, lp_name=args.lp_name, auto_align_lp_to_hp=True)
    res = run_step4_bake_gate(
        lp, hp, args.tex_dir, args.tex_prefix,
        qa_dir=args.qa_dir or args.out_dir,
        preset=args.preset,
        zone_profiles=args.zone_profiles,
        tintmask_path=args.tintmask,
        synthesize_flat_roughness=args.synthesize_flat_roughness,
        metallic_cleanup=args.metallic_cleanup,
        clamp_albedo_bounds=args.clamp_albedo_bounds,
        tame_bright_neons=args.tame_bright_neons,
        bake_res=args.bake_res,
        final_res=args.final_res,
        run_bake=not args.no_bake,
        require_tintmask=args.require_tintmask,
        auto_repair_blindspots=args.auto_repair_blindspots,
        auto_repair_chroma_outliers=args.auto_repair_chroma,
    )
    saved = save_lightweight_lp_blend(lp, args.out_blend, qa_dir_to_clean=args.qa_dir or args.out_dir) if args.out_blend else None
    return {
        "ok": bool(res.get("pass")),
        "step": "4",
        "blocking_reasons": res.get("blocking_reasons", []),
        "pbr_diagnostics": (res.get("metrics") or {}).get("pbr_diagnostics", {}),
        "cert_path": res.get("cert_path"),
        "sheets": res.get("sheets", {}),
        "saved_blend_mb": saved.get("size_mb") if saved else None,
    }


def _build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="MutableSample Stage-A Unified Blender CLI Runner")
    p.add_argument("--step", required=True, choices=["0", "1a", "1b-triage", "1b-prep", "1b-gate", "2", "3", "4"])
    p.add_argument("--slot", default="Torso")
    p.add_argument("--prefix", default="garment")
    p.add_argument("--out-dir", default=None)
    p.add_argument("--out-blend", default=None)
    p.add_argument("--lp", default=None)
    p.add_argument("--hp", default=None)
    p.add_argument("--lp-name", default=None)
    p.add_argument("--lp-rename", default=None)
    p.add_argument("--hp-name", default=None)
    p.add_argument("--gender", default="male")
    p.add_argument("--sleeve-style", default="normal")
    p.add_argument("--front", default=None)
    p.add_argument("--back", default=None)
    p.add_argument("--left", default=None)
    p.add_argument("--right", default=None)
    p.add_argument("--cap-trash-ratio", type=float, default=0.0)
    p.add_argument("--cloth-mode", default="auto")
    p.add_argument("--prune-scraps", action="store_true")
    p.add_argument("--open-closed-cavities", action="store_true")
    p.add_argument("--open-top-cap", choices=["none", "cup", "flat"], default="none")
    p.add_argument("--open-finger-tips", action="store_true")
    p.add_argument("--has-sleeves", action="store_true")
    p.add_argument("--cloth-lower-skirt", action="store_true")
    p.add_argument("--skirt-top-ratio", type=float, default=0.45)
    p.add_argument("--add-rolled-lips", action="store_true")
    p.add_argument("--equalize-cuffs", action="store_true")
    p.add_argument("--no-render", action="store_true")
    p.add_argument("--collar-depth-mm", type=float, default=20.0)
    p.add_argument("--cuff-depth-mm", type=float, default=19.0)
    p.add_argument("--trim-deep-funnels-mm", type=float, default=0.0)
    p.add_argument("--no-repair", action="store_true")
    p.add_argument("--mode", choices=["fast", "certify"], default="fast")
    p.add_argument("--verified-rim-loops", default=None)
    p.add_argument("--export-fbx", default=None)
    p.add_argument("--cert", default=None)
    p.add_argument("--lp-uv", default=None)
    p.add_argument("--lp-clean", default=None)
    p.add_argument("--lp-pbr", default=None)
    p.add_argument("--min-quad-pct", type=float, default=99.0)
    p.add_argument("--repack-seams", action="store_true")
    p.add_argument("--allow-center-front-seam", action="store_true")
    p.add_argument("--waive-uv-rules", default="")
    p.add_argument("--waive-reason", default="")
    p.add_argument("--expected-tex-res", type=int, default=4096)
    p.add_argument("--tex-dir", default=None)
    p.add_argument("--tex-prefix", default=None)
    p.add_argument("--qa-dir", default=None)
    p.add_argument("--preset", default="fabric")
    p.add_argument("--zone-profiles", default=None)
    p.add_argument("--tintmask", default=None)
    p.add_argument("--synthesize-flat-roughness", action="store_true")
    p.add_argument("--metallic-cleanup", choices=["passthrough", "zero_all", "zero_dielectric_zones"], default="passthrough")
    p.add_argument("--clamp-albedo-bounds", action="store_true")
    p.add_argument("--tame-bright-neons", action="store_true")
    p.add_argument("--bake-res", type=int, default=4096)
    p.add_argument("--final-res", type=int, default=2048)
    p.add_argument("--no-bake", action="store_true")
    p.add_argument("--require-tintmask", action="store_true")
    p.add_argument("--auto-repair-blindspots", action="store_true")
    p.add_argument("--auto-repair-chroma", action="store_true")
    p.add_argument("--fail-on-block", action="store_true")
    return p


def main() -> int:
    args = _build_parser().parse_args(_parse_argv())
    dispatch = {
        "0": _run_step0,
        "1a": _run_step1a,
        "1b-triage": _run_step1b_triage,
        "1b-prep": _run_step1b_prep,
        "1b-gate": _run_step1b_gate,
        "2": _run_step2,
        "3": _run_step3,
        "4": _run_step4,
    }
    res = dispatch[args.step](args)
    print("PIPELINE_RESULT:" + json.dumps(res, ensure_ascii=False))
    if args.fail_on_block and not res.get("ok"):
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
