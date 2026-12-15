"""Blender 10-Gate AAA Haircard QA Gate CLI (Geometry, Curvature, ScalpRoot, Overdraw & Atlas).
Exports: audit_haircard_object, main
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path
from typing import Any

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import bpy
import numpy as np

from hair_audit.flow_and_gates1_8 import evaluate_gates_1_to_8
from hair_audit.gate9_scalp_seams import evaluate_gate9
from hair_audit.gate10_overdraw import evaluate_gate10
from hair_audit.island_metrics import build_haircard_bvh, collect_island_metrics
from hair_audit.skin_bvh import (
    NON_CARD_MAT_TOKENS,
    SCALP_MAT_TOKENS,
    build_skin_bvh,
    classify_groom,
    eval_basis_local_np,
    find_core_rig_and_skin,
    to_world_meters,
)
from hair_audit.visual_renders import render_diagnostic_views


def audit_haircard_object(
    obj: bpy.types.Object, arm: bpy.types.Object | None, skin_bvh, head_ctr: np.ndarray,
    head_top_z: float, ear_box: dict[str, float] | None = None, strict: bool = True, stage2_mode: bool = False
) -> tuple[dict[str, Any], dict[int, str]]:
    t0 = time.perf_counter()
    me: bpy.types.Mesh = obj.data
    cat = classify_groom(obj.name)
    n_tris = sum(max(1, len(p.vertices) - 2) for p in me.polygons)
    mat_names = [m.name if m else "<None>" for m in me.materials]
    has_scalp_cap = any(any(tok in mn.lower() for tok in SCALP_MAT_TOKENS) for mn in mat_names)
    skip_slots = {i for i, mn in enumerate(mat_names) if any(tok in mn.lower() for tok in NON_CARD_MAT_TOKENS)}
    card_pidx = [i for i, p in enumerate(me.polygons) if p.material_index not in skip_slots]
    w_verts = to_world_meters(obj, arm, eval_basis_local_np(obj))

    uv_layer = me.uv_layers[0] if me.uv_layers else None
    uv_arr = np.zeros((len(me.loops), 2), dtype=np.float32)
    if uv_layer is not None and len(me.loops) > 0:
        flat = np.empty(len(me.loops) * 2, dtype=np.float32)
        uv_layer.data.foreach_get("uv", flat)
        uv_arr = flat.reshape(-1, 2)

    vcol_domain = vcol_arr = None
    if me.color_attributes:
        ca = me.color_attributes[0]
        vcol_domain = ca.domain
        flat_c = np.empty(len(ca.data) * 4, dtype=np.float32)
        ca.data.foreach_get("color", flat_c)
        vcol_arr = flat_c.reshape(-1, 4)

    rot_w = np.array((arm if arm is not None else obj).matrix_world.to_3x3().normalized(), dtype=np.float64)
    islands_data, bowtie_total, inward_face_cnt = collect_island_metrics(
        me, card_pidx, w_verts, rot_w, uv_layer, uv_arr, vcol_domain, vcol_arr, mat_names, skin_bvh, head_ctr, head_top_z
    )
    poly_defects: dict[int, str] = {}
    if not islands_data:
        return {"object": obj.name, "category": cat, "overall_passed": False, "error": "NO_HAIRCARD_ISLANDS"}, poly_defects

    gates, global_root_is_low_v = evaluate_gates_1_to_8(
        me, cat, n_tris, len(card_pidx), has_scalp_cap, w_verts, head_ctr, uv_layer,
        islands_data, bowtie_total, inward_face_cnt, poly_defects,
    )
    card_bvh, poly_to_island, bvh_face_island, bvh_face_nrm, bvh_face_ctr = build_haircard_bvh(
        me, card_pidx, w_verts, rot_w, islands_data
    )
    is_hair_lod0 = cat == "Hair_LOD0"
    gates["gate9_scalproot_and_surface_seams"] = evaluate_gate9(
        me, mat_names, card_pidx, w_verts, vcol_domain, vcol_arr, islands_data, is_hair_lod0,
        global_root_is_low_v, skin_bvh, card_bvh, poly_to_island, bvh_face_island, bvh_face_nrm,
        head_ctr, head_top_z, ear_box, poly_defects,
    )
    gates["gate10_overdraw_zfight_and_silhouette"] = evaluate_gate10(
        islands_data, is_hair_lod0, stage2_mode, skin_bvh, card_bvh,
        bvh_face_ctr, bvh_face_nrm, bvh_face_island, head_ctr, head_top_z,
    )

    failed_gates = [k for k, v in gates.items() if not v["passed"]]
    report = {
        "object": obj.name, "category": cat, "triangles": n_tris, "card_islands": len(islands_data),
        "materials": mat_names, "overall_passed": len(failed_gates) == 0,
        "passed_gates": len(gates) - len(failed_gates), "total_gates": len(gates),
        "failed_gates": failed_gates, "elapsed_sec": round(time.perf_counter() - t0, 2), "gates": gates,
    }
    return report, poly_defects


def main() -> int:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="Blender 10-Gate AAA Haircard QA")
    ap.add_argument("--object", type=str, default=None)
    ap.add_argument("--json", type=Path, default=None)
    ap.add_argument("--render-dir", type=Path, default=None)
    ap.add_argument("--stage2", action="store_true", default=False)
    ap.add_argument("--strict", action="store_true", default=True)
    args = ap.parse_args(argv)

    arm, head, body = find_core_rig_and_skin()
    skin_bvh, head_ctr, head_top_z, _, ear_box = build_skin_bvh(head, body, arm)
    if args.object:
        obj = bpy.data.objects.get(args.object)
        if obj is None or obj.type != "MESH":
            print(f"[ERROR] Hair mesh object not found: {args.object}", flush=True)
            return 2
        targets = [obj]
    else:
        targets = sorted([o for o in bpy.data.objects if o.type == "MESH" and o.name.startswith("MH_SK_")], key=lambda o: o.name)

    reports, any_fail = [], False
    for obj in targets:
        rep, poly_defects = audit_haircard_object(
            obj, arm, skin_bvh, head_ctr, head_top_z, ear_box=ear_box, strict=args.strict, stage2_mode=args.stage2
        )
        if args.render_dir and len(targets) == 1:
            rep["diagnostic_renders"] = render_diagnostic_views(obj, head, body, head_ctr, poly_defects, args.render_dir)
        reports.append(rep)
        if not rep["overall_passed"]:
            any_fail = True
        print(f"[{'PASS' if rep['overall_passed'] else 'FAIL'}] {rep['object']} ({rep['triangles']} tris, {rep['card_islands']} cards) | Gates {rep['passed_gates']}/{rep['total_gates']}", flush=True)
        if rep["failed_gates"]:
            print(f"   FAILED GATES: {', '.join(rep['failed_gates'])}", flush=True)

    payload = reports[0] if len(reports) == 1 else {"count": len(reports), "reports": reports}
    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps(payload, indent=2), encoding="utf-8")
    print("PIPELINE_RESULT:" + json.dumps({"ok": not any_fail, "stage": "haircard_aaa_qa", "count": len(reports), "any_fail": any_fail}))
    return 1 if any_fail else 0


if __name__ == "__main__":
    raise SystemExit(main())
