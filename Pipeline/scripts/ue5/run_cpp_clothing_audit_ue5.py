"""UE 5.9 Native C++ 3D Clothing, Chaos Cloth & Capsule QA Runner (MutableSample).
Drives UMurimClothingAuditLibrary::AuditLiveSkeletalMesh3D over UE 5.9 MCP across core & dynamic poses.
Exports: main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

UE_AUDIT_SCRIPT = r'''
import unreal, asyncio, json, os

OUTFIT = {outfit_json}
OUT_JSON = {out_json_path}
CO_PATH = {co_path_json}

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

if not les.is_in_play_in_editor():
    les.editor_request_begin_play()
    for _ in range(40):
        await asyncio.sleep(0.25)
        if les.is_in_play_in_editor():
            break
await asyncio.sleep(2.0)

gw = ues.get_game_world()
assert gw is not None, "PIE world not available!"
char_act = next(a for a in unreal.GameplayStatics.get_all_actors_of_class(gw, unreal.Actor) if a.get_components_by_class(unreal.CustomizableSkeletalComponent))
body_comp = next(c for c in char_act.get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name() == "Body")
body_csk = next(c for c in char_act.get_components_by_class(unreal.CustomizableSkeletalComponent) if "Body" in c.get_name())

co = unreal.load_asset(CO_PATH)
coi = co.create_instance()
body_csk.set_customizable_object_instance(coi)

ANIMS = {{
    "Walk":        unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_Walk"),
    "Run":         unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_Run"),
    "SitBench":    unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_SitBench"),
    "CrouchWalk":  unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_CrouchWalk"),
    "KatanaCombo": unreal.load_asset("/Game/MurimSim/Animations/AS_Katana_Combo"),
}}

SCENARIOS = [
    ("APose_Normal",     (OUTFIT, OUTFIT, OUTFIT, OUTFIT, OUTFIT), 0.5, 0.0, None,          0.0, unreal.MurimAnimationTier.TIER1_CORE),
    ("APose_Lean",       (OUTFIT, OUTFIT, OUTFIT, OUTFIT, OUTFIT), 0.0, 0.1, None,          0.0, unreal.MurimAnimationTier.TIER1_CORE),
    ("APose_Titan",      (OUTFIT, OUTFIT, OUTFIT, OUTFIT, OUTFIT), 0.9, 1.0, None,          0.0, unreal.MurimAnimationTier.TIER1_CORE),
    ("Walk_Mid",         (OUTFIT, OUTFIT, OUTFIT, OUTFIT, OUTFIT), 0.5, 0.0, "Walk",        0.4, unreal.MurimAnimationTier.TIER1_CORE),
    ("Run_Mid",          (OUTFIT, OUTFIT, OUTFIT, OUTFIT, OUTFIT), 0.5, 0.0, "Run",         0.3, unreal.MurimAnimationTier.TIER1_CORE),
    ("SitBench_Mid",     (OUTFIT, OUTFIT, OUTFIT, OUTFIT, OUTFIT), 0.5, 0.0, "SitBench",    0.5, unreal.MurimAnimationTier.TIER1_CORE),
    ("CrouchWalk_Mid",   (OUTFIT, OUTFIT, OUTFIT, OUTFIT, OUTFIT), 0.5, 0.0, "CrouchWalk",  0.3, unreal.MurimAnimationTier.TIER2_DYNAMIC),
    ("KatanaCombo_Mid",  (OUTFIT, OUTFIT, OUTFIT, OUTFIT, OUTFIT), 0.5, 0.0, "KatanaCombo", 0.5, unreal.MurimAnimationTier.TIER2_DYNAMIC),
]

rows = []
for name, slots, pf, pm, akey, tsec, tier in SCENARIOS:
    h, t, ha, l, f = slots
    for p, v in (("Outfit_Head", h), ("Outfit_Torso", t), ("Outfit_Hands", ha), ("Outfit_Legs", l), ("Outfit_Feet", f)):
        coi.set_enum_parameter_selected_option(p, v)
    coi.set_enum_parameter_selected_option("ClothingReshape", "On")
    unreal.MurimMutableTestLibrary.set_murim_physique_on_instance(coi, float(pf), float(pm), True)
    coi.update_skeletal_mesh_async(True, True)
    await asyncio.sleep(1.0)
    unreal.MurimMutableTestLibrary.sync_cloth_to_reshaped_mutable_mesh(body_comp)
    body_comp.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    if akey is None:
        body_comp.set_animation(None)
    else:
        body_comp.set_animation(ANIMS.get(akey))
        body_comp.set_position(float(tsec), False)
        body_comp.play(False)
        body_comp.set_play_rate(0.0)
    await asyncio.sleep(0.35)
    rep = unreal.MurimClothingAuditLibrary.audit_live_skeletal_mesh3d(body_comp, 3.0, 8, False, 1.0, "", tier)
    d = json.loads(rep.json_report)
    rows.append({{
        "scenario": name,
        "overall_passed": d.get("overall_passed"),
        "pen_passed": d.get("penetration_passed"),
        "mask_passed": d.get("mask_boundary_passed"),
        "a_pose_passed": d.get("a_pose_inflation_passed"),
        "cloth_sim_active": d.get("cloth_sim_active"),
        "exposed_mask_verts": d.get("exposed_mask_boundary_verts", 0),
    }})

les.editor_request_end_play()
await asyncio.sleep(0.4)

failed = [r for r in rows if not r["overall_passed"]]
report = {{"ok": len(failed) == 0, "outfit": OUTFIT, "total": len(rows), "failed": len(failed), "scenarios": rows}}
os.makedirs(os.path.dirname(OUT_JSON), exist_ok=True)
with open(OUT_JSON, "w", encoding="utf-8") as fp:
    json.dump(report, fp, indent=2)
json.dumps({{"ok": report["ok"], "outfit": OUTFIT, "total": len(rows), "failed": len(failed), "report_path": OUT_JSON}})
'''


def main() -> None:
    root, cfg = load_pipeline_config()
    ap = argparse.ArgumentParser(description="Run UE 5.9 C++ 3D Clothing & Cloth Audit")
    ap.add_argument("--outfit", default="CrimsonAssassin")
    ap.add_argument("--gender", choices=("male", "female"), default="male")
    ap.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    ap.add_argument("--out-json", default="")
    args = ap.parse_args()

    co_path = cfg["defaults"]["male_co_asset"] if args.gender == "male" else cfg["defaults"]["female_co_asset"]
    out_json = (
        Path(args.out_json)
        if args.out_json
        else root / cfg["raw_assets_root_rel"] / "03_Outfits" / args.outfit / "qa" / f"qa_cpp_clothing_{args.gender}.json"
    )
    mcp = UeMcpClient(args.mcp_url)
    mcp.connect()
    raw = mcp.exec_python(
        UE_AUDIT_SCRIPT.format(
            outfit_json=json.dumps(args.outfit),
            out_json_path=json.dumps(str(out_json)),
            co_path_json=json.dumps(co_path),
        )
    )
    print(f"PIPELINE_RESULT:{raw}")
    if not json.loads(raw).get("ok"):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
