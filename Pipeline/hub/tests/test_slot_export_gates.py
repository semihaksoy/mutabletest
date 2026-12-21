"""Unit tests for Stage-B pre-export QA hard-fail gate and opt-in Torso skinning flags.
Exports: test_evaluate_gate_results_passes_only_when_all_clean, test_evaluate_gate_results_blocks_each_failure_domain, test_compute_feet_hidden_zone_z_m_respects_collar_margin, test_promote_dry_run_enables_qa_gate, test_torso_skinning_opt_in_defaults_false
"""
from __future__ import annotations

import ast
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BLENDER_SCRIPTS = ROOT / "Pipeline" / "scripts" / "blender"
if str(BLENDER_SCRIPTS) not in sys.path:
    sys.path.insert(0, str(BLENDER_SCRIPTS))

from slot_export_gates import FEET_HIDDEN_FOOT_Z_M, compute_feet_hidden_zone_z_m, evaluate_gate_results


def test_evaluate_gate_results_passes_only_when_all_clean() -> None:
    obj = "SK_M_Torso_Test"
    res = evaluate_gate_results(
        std_rep={"pass": True, "errors": []},
        uv_rep={"pass": True, "per_garment": {obj: {"p95_stretch": 1.8, "issues": []}}},
        obj_name=obj,
        rig_rep={"pass": True, "hard_failures": [], "chaos_cloth_readiness": {"pass": True, "hard_failures": []}},
    )
    assert res["pass"] is True
    assert res["blocking_reasons"] == []
    assert res["standards_pass"] is True
    assert res["uv_pass"] is True
    assert res["rig_pass"] is True
    assert res["chaos_cloth_pass"] is True


def test_evaluate_gate_results_blocks_each_failure_domain() -> None:
    obj = "SK_M_Feet_Test"
    res = evaluate_gate_results(
        std_rep={"pass": False, "errors": ["L6B oversized_limb_faces: 106"]},
        uv_rep={"pass": False, "per_garment": {obj: {"p95_stretch": 4.2, "issues": ["uv_overlap"]}}},
        obj_name=obj,
        rig_rep={
            "pass": False,
            "hard_failures": ["Katana_f59_MATH_PEN(-9.5mm)"],
            "chaos_cloth_readiness": {"pass": False, "hard_failures": ["SkirtApron stretch 7.9% > 5.0%"]},
        },
    )
    assert res["pass"] is False
    assert any(r.startswith("STANDARDS:") for r in res["blocking_reasons"])
    assert any(r.startswith("UV:") for r in res["blocking_reasons"])
    assert any(r.startswith("RIG:") for r in res["blocking_reasons"])
    assert any(r.startswith("CHAOS_CLOTH:") for r in res["blocking_reasons"])


def test_compute_feet_hidden_zone_z_m_respects_collar_margin() -> None:
    assert compute_feet_hidden_zone_z_m(0.37) == FEET_HIDDEN_FOOT_Z_M
    assert compute_feet_hidden_zone_z_m(0.16) == FEET_HIDDEN_FOOT_Z_M
    assert abs(compute_feet_hidden_zone_z_m(0.12) - 0.08) < 1e-9
    assert compute_feet_hidden_zone_z_m(0.03) == 0.0


def test_promote_dry_run_enables_qa_gate() -> None:
    script = BLENDER_SCRIPTS / "promote_fitted_slot.py"
    proc = subprocess.run(
        [sys.executable, str(script), "--wip-blend", "dummy.blend", "--set", "CrimsonAssassin", "--slot", "Torso", "--dry-run"],
        capture_output=True,
        text=True,
        check=True,
    )
    line = next(l for l in proc.stdout.splitlines() if l.startswith("PIPELINE_RESULT:"))
    payload = json.loads(line.split("PIPELINE_RESULT:", 1)[1])
    assert payload["ok"] is True
    assert payload["qa_gate_enabled"] is True
    assert payload["run_rig_qa"] is True


def test_torso_skinning_opt_in_defaults_false() -> None:
    src = (BLENDER_SCRIPTS / "torso_fit" / "torso_skinning_ops.py").read_text(encoding="utf-8")
    tree = ast.parse(src)
    fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "skin_torso_body_parity")
    arg_names = [a.arg for a in fn.args.args]
    defaults = fn.args.defaults
    default_map = dict(zip(arg_names[len(arg_names) - len(defaults) :], defaults))
    for flag in ("consolidate_rear_shoulder_slots", "lock_cloth_seam_pelvis"):
        assert flag in default_map, f"Missing opt-in flag: {flag}"
        assert isinstance(default_map[flag], ast.Constant) and default_map[flag].value is False
