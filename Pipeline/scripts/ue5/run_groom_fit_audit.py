"""Full UE 5.9 Live 3D Groom Fit QA Scanner (Male & Female Hair, Beard, Mustache, Eyebrows).

Runs native C++ UMurimClothingAuditLibrary::AuditLiveGroomFit3D across all active Mutable
groom options on Base + Morph Stress poses, saves a ranked JSON report, and renders labeled
Contact Sheet PNGs of all FAIL/WARN grooms in the Neutral LookDev Studio.
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path
from typing import Any

PIPELINE_DIR = Path(__file__).resolve().parents[2]
PROJECT_ROOT = PIPELINE_DIR.parent
if str(PIPELINE_DIR) not in sys.path:
    sys.path.insert(0, str(PIPELINE_DIR))

from scripts.ue5.groom_audit_contact_sheet import build_contact_sheet
from scripts.ue5.groom_audit_ue_ops import (
    STRESS_POSES,
    capture_flagged_shots,
    scan_gender_batch,
    setup_pie_and_list_options,
)
from scripts.ue5.mcp_client import UeMcpClient

CATEGORY_PARAMS = {
    "Male": [
        ("Hair", "HairStyle"),
        ("Beard", "BeardStyle"),
        ("Mustache", "MustacheStyle"),
        ("Eyebrows", "EyebrowsStyle"),
    ],
    "Female": [
        ("Hair", "HairStyle"),
        ("Eyebrows", "EyebrowsStyle"),
    ],
}

STATUS_RANK = {"PASS": 0, "NONE": 0, "WARN": 1, "FAIL": 2}


def _pack_bundles(gender: str, options: dict[str, list[str]]) -> list[dict[str, str]]:
    cat_defs = CATEGORY_PARAMS[gender]
    max_len = max((len(options.get(p, [])) for _, p in cat_defs), default=0)
    bundles: list[dict[str, str]] = []
    for idx in range(max_len):
        b: dict[str, str] = {}
        for _, p_name in cat_defs:
            lst = options.get(p_name, [])
            b[p_name] = lst[idx] if idx < len(lst) else "None"
        bundles.append(b)
    return bundles


def run_full_scan(out_dir: Path, genders: list[str], max_shots: int = 0) -> dict[str, Any]:
    mcp = UeMcpClient()
    for _ in range(75):
        try:
            mcp.connect()
            break
        except Exception:
            time.sleep(1.0)
    else:
        raise RuntimeError("UE5 MCP server did not respond on port 8000 within 75s")

    init_info = setup_pie_and_list_options(mcp)
    all_options = init_info["options"]
    groom_records: dict[str, dict[str, Any]] = {}

    for gender in genders:
        bundles = _pack_bundles(gender, all_options.get(gender, {}))
        param_to_cat = {p: c for c, p in CATEGORY_PARAMS[gender]}
        for start in range(0, len(bundles), 8):
            chunk = bundles[start : start + 8]
            print(f"[GroomQA] Scanning {gender} bundles {start + 1}-{start + len(chunk)} / {len(bundles)}...", flush=True)
            batch_res = scan_gender_batch(mcp, gender, chunk, STRESS_POSES)
            for row in batch_res:
                pose_name = row["pose"]
                by_cat = {c["category"]: c for c in row["report"].get("categories", [])}
                # Track fixed Eyelashes mesh alongside selectable groom categories
                if "Eyelashes" in by_cat:
                    el_key = f"{gender}:Eyelashes:M_MurimChar_Eyelashes"
                    el_rec = groom_records.setdefault(
                        el_key,
                        {
                            "gender": gender, "category": "Eyelashes", "param": "EyebrowsStyle",
                            "option": "M_MurimChar_Eyelashes", "worst_status": "PASS",
                            "worst_pose": "Base", "worst_metrics": {}, "poses": {},
                        },
                    )
                    em = by_cat["Eyelashes"]
                    el_rec["poses"][pose_name] = em
                    if STATUS_RANK.get(em.get("status", "PASS"), 0) >= STATUS_RANK.get(el_rec["worst_status"], 0) or not el_rec["worst_metrics"]:
                        el_rec["worst_status"] = em.get("status", "PASS")
                        el_rec["worst_pose"] = pose_name
                        el_rec["worst_metrics"] = em
                for p_name, opt_val in row["bundle"].items():
                    if opt_val == "None":
                        continue
                    cat = param_to_cat[p_name]
                    key = f"{gender}:{cat}:{opt_val}"
                    rec = groom_records.setdefault(
                        key,
                        {
                            "gender": gender,
                            "category": cat,
                            "param": p_name,
                            "option": opt_val,
                            "worst_status": "PASS",
                            "worst_pose": "Base",
                            "worst_metrics": {},
                            "poses": {},
                        },
                    )
                    m = by_cat.get(
                        cat,
                        {
                            "status": "NONE",
                            "reason": "MissingSection",
                            "severe_poke_verts": 0,
                            "max_poke_mm": 0.0,
                            "root_p10_mm": 0.0,
                        },
                    )
                    rec["poses"][pose_name] = m
                    cur_rank = STATUS_RANK.get(rec["worst_status"], 0)
                    new_rank = STATUS_RANK.get(m.get("status", "PASS"), 0)
                    cur_score = rec["worst_metrics"].get("max_poke_mm", 0.0) + rec["worst_metrics"].get("root_p10_mm", 0.0)
                    new_score = m.get("max_poke_mm", 0.0) + m.get("root_p10_mm", 0.0)
                    if new_rank > cur_rank or (new_rank == cur_rank and new_score > cur_score) or not rec["worst_metrics"]:
                        rec["worst_status"] = m.get("status", "PASS")
                        rec["worst_pose"] = pose_name
                        rec["worst_metrics"] = m

    items = sorted(
        groom_records.values(),
        key=lambda r: (
            -STATUS_RANK.get(r["worst_status"], 0),
            -(
                r["worst_metrics"].get("root_p05_mm", 0.0) * 25.0
                + r["worst_metrics"].get("root_p10_mm", 0.0) * 15.0
                + r["worst_metrics"].get("buried_pct", 0.0) * 2.0
                + r["worst_metrics"].get("severe_poke_verts", 0) * 5.0
                + r["worst_metrics"].get("max_poke_mm", 0.0)
            ),
            r["gender"],
            r["category"],
            r["option"],
        ),
    )

    shots_dir = out_dir / "groom_shots"
    flagged_all = [r for r in items if r["worst_status"] in ("FAIL", "WARN") and r["category"] != "Eyelashes"]
    flagged = flagged_all if max_shots <= 0 else flagged_all[:max_shots]
    for gender in genders:
        g_flagged = [r for r in flagged if r["gender"] == gender]
        if g_flagged:
            print(f"[GroomQA] Capturing {len(g_flagged)} flagged {gender} close-up screenshots...", flush=True)
            shot_map = capture_flagged_shots(mcp, gender, g_flagged, shots_dir)
            for r in g_flagged:
                k = f"{r['gender']}:{r['category']}:{r['option']}"
                if k in shot_map:
                    r["screenshot"] = shot_map[k]

    fail_items = [r for r in items if r["worst_status"] == "FAIL"]
    warn_items = [r for r in items if r["worst_status"] == "WARN"]
    pass_items = [r for r in items if r["worst_status"] == "PASS"]

    sheet_fail = build_contact_sheet(
        fail_items[:16],
        out_dir / "groom_fit_qa_fails_sheet.png",
        f"MurimSim 3D Groom Fit QA — FAILURES ({len(fail_items)} total, showing top {min(16, len(fail_items))})",
    )
    sheet_warn = build_contact_sheet(
        warn_items[:16],
        out_dir / "groom_fit_qa_warns_sheet.png",
        f"MurimSim 3D Groom Fit QA — WARNINGS ({len(warn_items)} total, showing top {min(16, len(warn_items))})",
    )

    summary = {
        "total_grooms_scanned": len(items),
        "poses_per_groom": len(STRESS_POSES),
        "total_evaluations": len(items) * len(STRESS_POSES),
        "pass_count": len(pass_items),
        "warn_count": len(warn_items),
        "fail_count": len(fail_items),
        "fails_contact_sheet": str(sheet_fail) if sheet_fail else None,
        "warns_contact_sheet": str(sheet_warn) if sheet_warn else None,
        "items": items,
    }
    out_dir.mkdir(parents=True, exist_ok=True)
    report_path = out_dir / "groom_fit_audit_report.json"
    report_path.write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(f"PIPELINE_RESULT:{json.dumps({k: v for k, v in summary.items() if k != 'items'})}")
    return summary


def main() -> int:
    parser = argparse.ArgumentParser(description="Run full UE5 3D Groom Fit QA audit.")
    parser.add_argument("--out-dir", default=str(PROJECT_ROOT / "Pipeline" / "qa" / "groom_fit"))
    parser.add_argument("--genders", nargs="+", default=["Male", "Female"], choices=["Male", "Female"])
    parser.add_argument("--max-shots", type=int, default=0, help="0 = unlimited (capture all FAIL & WARN grooms)")
    args = parser.parse_args()
    run_full_scan(Path(args.out_dir), args.genders, args.max_shots)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
