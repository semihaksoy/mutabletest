"""One-Command Male -> Female Modular Outfit Transfer, Pre-Export QA Gate & Visual QA CLI (Blender 5.2).
Exports: main
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
PROJECT_ROOT = SCRIPT_DIR.parents[2]
ADDON_PARENT = SCRIPT_DIR.parents[1] / "addon"
APPDATA_ADDONS = Path(os.environ.get("APPDATA", "")) / "Blender Foundation" / "Blender" / "5.2" / "scripts" / "addons"
for p in (SCRIPT_DIR, ADDON_PARENT, APPDATA_ADDONS):
    if p.is_dir() and str(p) not in sys.path:
        sys.path.insert(0, str(p))

from transfer.transfer_ops import export_female_fbxs, run_female_pre_export_gates, run_transfer_and_validate
from transfer.visual_qa import render_visual_qa_views

DEFAULT_TEMPLATE_F = PROJECT_ROOT / "RawAssets" / "02_Templates" / "Outfit_Template_F.blend"


def _parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="Male -> Female Modular Outfit Transfer & Pre-Export QA CLI")
    ap.add_argument("--src", required=True, help="Source Male outfit .blend (e.g. crimson_assassin_m.blend)")
    ap.add_argument("--template-f", default=str(DEFAULT_TEMPLATE_F), help="Female template .blend")
    ap.add_argument("--out", required=True, help="Destination Female outfit .blend")
    ap.add_argument("--json", default="", help="Optional JSON report output path")
    ap.add_argument("--render-dir", default="", help="Optional directory for visual review renders")
    ap.add_argument("--export-fbx-dir", default="", help="Optional directory to export UE5 SK_F_*.fbx")
    ap.add_argument("--no-motion-repair", action="store_true", help="Skip Katana/ForearmTwist repair")
    ap.add_argument("--skip-pre-export-gate", action="store_true", help="Skip slot_export_gates.run_pre_export_qa_gate")
    ap.add_argument("--skip-rig-qa", action="store_true", help="Run Standards + UV pre-export gate only (skip Rig/Motion QA)")
    ap.add_argument("--export-on-fail", action="store_true", help="Export FBXs even for slots that fail pre-export QA gate")
    return ap.parse_args(argv)


def main() -> None:
    args = _parse_args()
    src_path = Path(args.src).resolve()
    tpl_f_path = Path(args.template_f).resolve()
    out_path = Path(args.out).resolve()
    if not src_path.exists():
        raise FileNotFoundError(f"Source blend not found: {src_path}")
    if not tpl_f_path.exists():
        raise FileNotFoundError(f"Female template not found: {tpl_f_path}")

    dst_arm, dst_body, dst_head, dst_garments, meta = run_transfer_and_validate(
        src_path, tpl_f_path, out_path, args.no_motion_repair
    )
    garment_names = [g.name for g in dst_garments]
    rendered_paths = (
        render_visual_qa_views(dst_arm, dst_body, dst_head, dst_garments, Path(args.render_dir).resolve())
        if args.render_dir else []
    )

    pre_export_gates: dict[str, dict] = {}
    if not args.skip_pre_export_gate:
        pre_export_gates = run_female_pre_export_gates(out_path, garment_names, run_rig_qa=not args.skip_rig_qa)
    failed_gate_slots = [gn for gn, rep in pre_export_gates.items() if not rep.get("pass")]

    exported_fbxs: list[str] = []
    fbx_contracts: dict[str, dict] = {}
    skipped_fbx_slots: list[str] = []
    if args.export_fbx_dir:
        if args.skip_pre_export_gate or args.export_on_fail:
            export_targets = list(garment_names)
        else:
            export_targets = [gn for gn in garment_names if pre_export_gates.get(gn, {}).get("pass")]
            skipped_fbx_slots = [gn for gn in garment_names if gn not in export_targets]
        if export_targets:
            exported_fbxs, fbx_contracts = export_female_fbxs(
                out_path, export_targets, Path(args.export_fbx_dir).resolve()
            )

    failed_fbx_contracts = [k for k, v in fbx_contracts.items() if not v.get("pass")]
    tr = meta["transfer_rep"]
    total_errors = meta["total_errors"]
    overall_pass = (total_errors == 0) and (len(failed_gate_slots) == 0) and (len(failed_fbx_contracts) == 0)
    final_report = {
        "source": str(src_path),
        "template_f": str(tpl_f_path),
        "output": str(out_path),
        "correspondence": tr["correspondence"],
        "inliers": tr["inliers"],
        "outliers_dropped": tr["outliers_dropped"],
        "transferred_garments": garment_names,
        "modular_finish": tr["modular_finish"],
        "validator_errors": total_errors,
        "validator_warnings": meta["total_warnings"],
        "validator_reports": meta["val_reports"],
        "rom_check9": meta["rom_audit"],
        "pre_export_gates": pre_export_gates,
        "failed_pre_export_slots": failed_gate_slots,
        "exported_fbxs": exported_fbxs,
        "skipped_fbx_slots": skipped_fbx_slots,
        "fbx_contracts": fbx_contracts,
        "renders": rendered_paths,
        "overall_pass": overall_pass,
    }

    if args.json:
        jp = Path(args.json).resolve()
        jp.parent.mkdir(parents=True, exist_ok=True)
        jp.write_text(json.dumps(final_report, indent=2), encoding="utf-8")

    print("PIPELINE_RESULT:" + json.dumps({
        "ok": overall_pass,
        "stage": "male_to_female_transfer",
        "output": str(out_path),
        "garments": garment_names,
        "errors": total_errors,
        "warnings": meta["total_warnings"],
        "pre_export_passed": [gn for gn in garment_names if pre_export_gates.get(gn, {}).get("pass")],
        "pre_export_failed": failed_gate_slots,
        "exported_fbxs_count": len(exported_fbxs),
        "skipped_fbx_slots": skipped_fbx_slots,
        "fbx_contract_failed": failed_fbx_contracts,
    }))
    if not overall_pass:
        sys.exit(1)


if __name__ == "__main__":
    main()
