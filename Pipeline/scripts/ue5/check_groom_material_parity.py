"""Automated UE 5.9 Groom Material Parity QA Gate (checks Hair, Eyebrows, Beard, Mustache MIs).
Exports: check_parity, main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

PIPELINE_DIR = Path(__file__).resolve().parents[2]
if str(PIPELINE_DIR) not in sys.path:
    sys.path.insert(0, str(PIPELINE_DIR))

from scripts.ue5.mcp_client import UeMcpClient

# Canonical category Marschner shader baselines so SaltPepper_Mix & Hair_Tint_RGB stay 100% consistent
CATEGORY_BASELINES: dict[str, dict[str, float]] = {
    "Hair": {
        "Hair_Specular": 0.46,
        "Hair_Scatter": 0.28,
        "Hair_Backlit": 0.48,
        "Roughness_Min": 0.26,
        "Roughness_Max": 0.39,
    },
    "Eyebrows": {
        "Hair_Specular": 0.34,
        "Hair_Scatter": 0.24,
        "Hair_Backlit": 0.30,
        "Roughness_Min": 0.36,
        "Roughness_Max": 0.48,
        "Coverage_Power": 0.28,
        "PDO_Depth_cm": 0.0,
        "NormalPush_cm": 0.02,
    },
    "Beard": {
        "Hair_Specular": 0.40,
        "Hair_Scatter": 0.26,
        "Hair_Backlit": 0.40,
        "Roughness_Min": 0.30,
        "Roughness_Max": 0.44,
        "Coverage_Power": 0.40,
        "PDO_Depth_cm": 0.02,
        "NormalPush_cm": 0.02,
    },
    "Mustache": {
        "Hair_Specular": 0.40,
        "Hair_Scatter": 0.26,
        "Hair_Backlit": 0.40,
        "Roughness_Min": 0.30,
        "Roughness_Max": 0.44,
        "Coverage_Power": 0.38,
        "PDO_Depth_cm": 0.02,
        "NormalPush_cm": 0.02,
    },
}


def check_parity(fix: bool = False, max_drift: float = 0.08) -> dict[str, Any]:
    mcp = UeMcpClient()
    mcp.connect()
    payload = json.dumps({"baselines": CATEGORY_BASELINES, "fix": fix, "max_drift": max_drift})
    code = f"""
import unreal, json

CFG = json.loads({payload!r})
baselines = CFG["baselines"]
do_fix = CFG["fix"]
max_drift = float(CFG["max_drift"])

mel = unreal.MaterialEditingLibrary
ar = unreal.AssetRegistryHelpers.get_asset_registry()
mm = unreal.load_asset('/Game/MurimSim/Characters/Materials/Hair/M_Murim_Hair_Marschner_PDO')
mm_defaults = {{
    str(p): float(mel.get_material_default_scalar_parameter_value(mm, p))
    for p in mel.get_scalar_parameter_names(mm)
}}

checked = 0
fixed_list = []
outliers = []

for ad in ar.get_assets_by_path('/Game/MurimSim/Characters/Materials/Hair', recursive=True):
    if ad.asset_class_path.asset_name != 'MaterialInstanceConstant':
        continue
    mi = ad.get_asset()
    if not mi or not mi.parent or 'Marschner' not in mi.parent.get_name():
        continue
    nm = str(ad.asset_name)
    cat = (
        'Eyebrows' if 'Eyebrows' in nm else
        ('Beard' if ('Beard' in nm or 'Goatee' in nm) else
        ('Mustache' if 'Mustache' in nm else
        ('Hair' if 'Hair' in nm else None)))
    )
    if cat is None or cat not in baselines:
        continue
    checked += 1
    spec = baselines[cat]
    sc_map = {{str(p.parameter_info.name): float(p.parameter_value) for p in mi.scalar_parameter_values}}
    drifts = {{}}
    for k, target in spec.items():
        cur = sc_map.get(k, mm_defaults.get(k, target))
        if abs(cur - target) > max_drift:
            drifts[k] = [round(cur, 3), round(target, 3)]

    if do_fix and (drifts or any(k in sc_map for k in ('RootBreak_Strength', 'RootTangFade'))):
        for k, target in spec.items():
            mel.set_material_instance_scalar_parameter_value(mi, k, float(target))
        # Reset unintended RootBreak_Strength / RootTangFade overrides back to master default for parity
        for k in ('RootBreak_Strength', 'RootTangFade'):
            if k in sc_map and k in mm_defaults:
                mel.set_material_instance_scalar_parameter_value(mi, k, float(mm_defaults[k]))
        mel.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi, only_if_is_dirty=False)
        fixed_list.append(nm)
    elif drifts:
        outliers.append({{'name': nm, 'category': cat, 'drifts': drifts}})

if do_fix and fixed_list:
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)

# Verify M_Murim_ScalpRoot soft-dither hairline & SaltPepper parity (prevents jagged black forehead rim)
scalp_issues = []
sr = unreal.load_asset('/Game/MurimSim/Characters/Materials/Hair/M_Murim_ScalpRoot')
if sr is None:
    scalp_issues.append('M_Murim_ScalpRoot missing')
else:
    sr_scals = {{str(p) for p in mel.get_scalar_parameter_names(sr)}}
    sr_vecs = {{str(p) for p in mel.get_vector_parameter_names(sr)}}
    if 'SaltPepper_Mix' not in sr_scals:
        scalp_issues.append('Missing SaltPepper_Mix scalar')
    if 'Hair_Tint_RGB' not in sr_vecs:
        scalp_issues.append('Missing Hair_Tint_RGB vector')
    alp_node = mel.get_material_property_input_node(sr, unreal.MaterialProperty.MP_OPACITY_MASK)
    alp_code = alp_node.get_editor_property('code') if (alp_node and alp_node.get_class().get_name() == 'MaterialExpressionCustom') else ''
    if 'SvPosition' not in alp_code or 'step(' not in alp_code:
        scalp_issues.append('OpacityMask missing screen-space IGN dither (causes jagged masked hairline)')

dirty = len(unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()) + len(unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages())
json.dumps({{
    'ok': len(outliers) == 0 and len(scalp_issues) == 0,
    'checked_mis': checked,
    'fixed_count': len(fixed_list),
    'fixed_names': fixed_list,
    'outlier_count': len(outliers),
    'outliers': outliers,
    'scalproot_ok': len(scalp_issues) == 0,
    'scalproot_issues': scalp_issues,
    'dirty': dirty,
}})
"""
    res = json.loads(mcp.exec_python(code))
    print("PIPELINE_RESULT:" + json.dumps(res))
    return res


def main() -> int:
    ap = argparse.ArgumentParser(description="Audit or unify Marschner shader parity across all groom MIs.")
    ap.add_argument("--fix", action="store_true", help="Apply canonical category shader baselines and save.")
    ap.add_argument("--max-drift", type=float, default=0.08)
    args = ap.parse_args()
    res = check_parity(fix=args.fix, max_drift=args.max_drift)
    return 0 if res["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
