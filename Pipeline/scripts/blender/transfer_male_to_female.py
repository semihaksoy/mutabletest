"""One-Command Male -> Female Modular Outfit Transfer, Validation & Visual QA CLI (Blender 5.2).
Exports: main
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
PROJECT_ROOT = SCRIPT_DIR.parents[2]
ADDON_PARENT = SCRIPT_DIR.parents[1] / "addon"
for p in (str(SCRIPT_DIR), str(ADDON_PARENT)):
    if p not in sys.path:
        sys.path.insert(0, p)

from transfer.transfer_ops import export_female_fbxs, run_transfer_and_validate
from transfer.visual_qa import render_visual_qa_views

DEFAULT_TEMPLATE_F = PROJECT_ROOT / "RawAssets" / "02_Templates" / "Outfit_Template_F.blend"


def _parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="Male -> Female Modular Outfit Transfer CLI")
    ap.add_argument("--src", required=True, help="Source Male outfit .blend (e.g. crimson_m.blend)")
    ap.add_argument("--template-f", default=str(DEFAULT_TEMPLATE_F), help="Female template .blend")
    ap.add_argument("--out", required=True, help="Destination Female outfit .blend")
    ap.add_argument("--json", default="", help="Optional JSON report output path")
    ap.add_argument("--render-dir", default="", help="Optional directory for visual review renders")
    ap.add_argument("--export-fbx-dir", default="", help="Optional directory to export UE5 SK_F_*.fbx")
    ap.add_argument("--no-motion-repair", action="store_true", help="Skip Katana/ForearmTwist repair")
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
    exported_fbxs = export_female_fbxs(dst_arm, dst_garments, Path(args.export_fbx_dir).resolve()) if args.export_fbx_dir else []
    rendered_paths = (
        render_visual_qa_views(dst_arm, dst_body, dst_head, dst_garments, Path(args.render_dir).resolve())
        if args.render_dir else []
    )

    tr = meta["transfer_rep"]
    total_errors = meta["total_errors"]
    final_report = {
        "source": str(src_path),
        "template_f": str(tpl_f_path),
        "output": str(out_path),
        "correspondence": tr["correspondence"],
        "inliers": tr["inliers"],
        "outliers_dropped": tr["outliers_dropped"],
        "transferred_garments": [g.name for g in dst_garments],
        "modular_finish": tr["modular_finish"],
        "validator_errors": total_errors,
        "validator_warnings": meta["total_warnings"],
        "validator_reports": meta["val_reports"],
        "rom_check9": meta["rom_audit"],
        "exported_fbxs": exported_fbxs,
        "renders": rendered_paths,
        "overall_pass": (total_errors == 0),
    }

    if args.json:
        jp = Path(args.json).resolve()
        jp.parent.mkdir(parents=True, exist_ok=True)
        jp.write_text(json.dumps(final_report, indent=2), encoding="utf-8")

    print("PIPELINE_RESULT:" + json.dumps({
        "ok": total_errors == 0,
        "stage": "male_to_female_transfer",
        "output": str(out_path),
        "garments": final_report["transferred_garments"],
        "errors": total_errors,
        "warnings": meta["total_warnings"],
    }))
    if total_errors > 0:
        sys.exit(1)


if __name__ == "__main__":
    main()
