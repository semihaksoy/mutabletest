"""54-scenario Leave-One-Out + Live Animated + 5-Extreme-Physique Mask-Boundary QA Gate (UE 5.9).
Exports: main. Emits PIPELINE_RESULT:<json>.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mcp_client import UeMcpClient, load_pipeline_config

UE_QA_SCRIPT = r'''
import unreal, asyncio, json, os

OUTFIT = {outfit_json}
OUT_JSON = {out_json_path}
CO_MALE = {co_male_json}
CO_FEMALE = {co_female_json}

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

ANIMS = {{
    "Walk":        unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_Walk"),
    "Run":         unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_Run"),
    "CrouchWalk":  unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_CrouchWalk"),
    "SitBench":    unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_SitBench"),
    "KatanaCombo": unreal.load_asset("/Game/MurimSim/Animations/AS_Katana_Combo"),
    "ClimbHigh":   unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_ClimbHigh"),
}}

COMBOS = [
    ("Full",      OUTFIT, OUTFIT, OUTFIT, OUTFIT, OUTFIT),
    ("NoHead",    "None", OUTFIT, OUTFIT, OUTFIT, OUTFIT),
    ("NoHands",   OUTFIT, OUTFIT, "None", OUTFIT, OUTFIT),
    ("NoLegs",    OUTFIT, OUTFIT, OUTFIT, "None", OUTFIT),
    ("NoFeet",    OUTFIT, OUTFIT, OUTFIT, OUTFIT, "None"),
    ("TorsoSolo", "None", OUTFIT, "None", "None", "None"),
    ("LegsSolo",  "None", "None", "None", OUTFIT, "None"),
    ("FeetSolo",  "None", "None", "None", "None", OUTFIT),
]

ANIM_TESTS = [
    ("NoHeadNoHands_Walk",        ("None", OUTFIT, "None", OUTFIT, OUTFIT), "Walk",        [0.25, 0.55], unreal.MurimAnimationTier.TIER1_CORE),
    ("NoHeadNoHands_Run",         ("None", OUTFIT, "None", OUTFIT, OUTFIT), "Run",         [0.20, 0.45], unreal.MurimAnimationTier.TIER1_CORE),
    ("NoHeadNoHands_CrouchWalk",  ("None", OUTFIT, "None", OUTFIT, OUTFIT), "CrouchWalk",  [0.20, 0.45], unreal.MurimAnimationTier.TIER2_DYNAMIC),
    ("NoHeadNoHands_SitBench",    ("None", OUTFIT, "None", OUTFIT, OUTFIT), "SitBench",    [0.50],       unreal.MurimAnimationTier.TIER1_CORE),
    ("NoHeadNoHands_KatanaCombo", ("None", OUTFIT, "None", OUTFIT, OUTFIT), "KatanaCombo", [0.40, 0.85], unreal.MurimAnimationTier.TIER2_DYNAMIC),
    ("NoHeadNoHands_ClimbHigh",   ("None", OUTFIT, "None", OUTFIT, OUTFIT), "ClimbHigh",   [0.35, 0.65], unreal.MurimAnimationTier.TIER2_DYNAMIC),
    ("TorsoSolo_Run",             ("None", OUTFIT, "None", "None", "None"), "Run",         [0.25, 0.50], unreal.MurimAnimationTier.TIER2_DYNAMIC),
    ("TorsoSolo_SitBench",        ("None", OUTFIT, "None", "None", "None"), "SitBench",    [0.50],       unreal.MurimAnimationTier.TIER1_CORE),
]

PHYSIQUE_TESTS = [
    ("NoHeadNoHands_Lean",         ("None", OUTFIT, "None", OUTFIT, OUTFIT), 0.0, 0.0),
    ("NoHeadNoHands_LeanAthletic", ("None", OUTFIT, "None", OUTFIT, OUTFIT), 0.0, 1.0),
    ("NoHeadNoHands_Heroic",       ("None", OUTFIT, "None", OUTFIT, OUTFIT), 0.5, 1.0),
    ("NoHeadNoHands_Heavy",        ("None", OUTFIT, "None", OUTFIT, OUTFIT), 1.0, 0.0),
    ("NoHeadNoHands_Titan",        ("None", OUTFIT, "None", OUTFIT, OUTFIT), 1.0, 1.0),
]

report = {{"outfit": OUTFIT, "genders": {{}}, "total_tests": 0, "failed_tests": 0, "failures": [], "rigid_pen_fails": []}}

for gender, co_path in (("Male", CO_MALE), ("Female", CO_FEMALE)):
    co = unreal.load_asset(co_path)
    coi = co.create_instance()
    body_csk.set_customizable_object_instance(coi)
    g_results = []

    async def apply_outfit(slots, pf=0.5, pm=0.0):
        h, t, ha, l, f = slots
        for p, v in (("Outfit_Head", h), ("Outfit_Torso", t), ("Outfit_Hands", ha), ("Outfit_Legs", l), ("Outfit_Feet", f)):
            coi.set_enum_parameter_selected_option(p, v)
        coi.set_enum_parameter_selected_option("HairStyle", "None")
        coi.set_enum_parameter_selected_option("ClothingReshape", "On")
        unreal.MurimMutableTestLibrary.set_murim_physique_on_instance(coi, float(pf), float(pm), True)
        coi.update_skeletal_mesh_async(True, True)
        await asyncio.sleep(0.90)

    def set_pose(anim_asset, t_sec):
        body_comp.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
        if anim_asset is None:
            body_comp.set_animation(None)
        else:
            body_comp.set_animation(anim_asset)
            body_comp.set_position(float(t_sec), False)
            body_comp.play(False)
            body_comp.set_play_rate(0.0)

    def record_audit(case_name, tier=unreal.MurimAnimationTier.TIER1_CORE):
        rep = unreal.MurimClothingAuditLibrary.audit_live_skeletal_mesh3d(body_comp, 3.0, 8, False, 1.0, "", tier)
        d = json.loads(rep.json_report)
        rigid_fails = [p for p in d.get("penetration_pairs", []) if not p["passed"] and "ClothSkirt" not in p["pair"]]
        entry = {{
            "case": case_name,
            "mask_passed": d.get("mask_boundary_passed", False),
            "exposed_verts": d.get("exposed_mask_boundary_verts", 0),
            "worst_region": d.get("worst_exposed_mask_region", ""),
            "worst_bone": d.get("worst_exposed_mask_bone", ""),
            "rigid_pen_fails": [p["pair"] for p in rigid_fails],
        }}
        g_results.append(entry)
        report["total_tests"] += 1
        if not entry["mask_passed"]:
            report["failed_tests"] += 1
            report["failures"].append({{"gender": gender, **entry}})
        if rigid_fails:
            report["rigid_pen_fails"].append({{"gender": gender, "case": case_name, "pairs": [p["pair"] for p in rigid_fails]}})

    for cname, h, t, ha, l, f in COMBOS:
        await apply_outfit((h, t, ha, l, f), 0.5, 0.0)
        set_pose(None, 0.0)
        await asyncio.sleep(0.20)
        record_audit(f"APose_{{cname}}")

    for aname, slots, akey, times, tier in ANIM_TESTS:
        await apply_outfit(slots, 0.5, 0.0)
        for ti in times:
            set_pose(ANIMS.get(akey), ti)
            await asyncio.sleep(0.25)
            record_audit(f"Anim_{{aname}}_t{{ti:.2f}}", tier)

    for pname, slots, pf, pm in PHYSIQUE_TESTS:
        await apply_outfit(slots, pf, pm)
        set_pose(None, 0.0)
        await asyncio.sleep(0.20)
        record_audit(f"Physique_{{pname}}")

    report["genders"][gender] = g_results

les.editor_request_end_play()
await asyncio.sleep(0.4)

os.makedirs(os.path.dirname(OUT_JSON), exist_ok=True)
with open(OUT_JSON, "w", encoding="utf-8") as fp:
    json.dump(report, fp, indent=2)

json.dumps({{
    "ok": report["failed_tests"] == 0 and len(report["rigid_pen_fails"]) == 0,
    "outfit": OUTFIT,
    "total_tests": report["total_tests"],
    "failed_tests": report["failed_tests"],
    "rigid_pen_fails": len(report["rigid_pen_fails"]),
    "report_path": OUT_JSON,
}})
'''


def main() -> None:
    root, cfg = load_pipeline_config()
    p = argparse.ArgumentParser()
    p.add_argument("--outfit", default="CrimsonAssassin")
    p.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    p.add_argument("--out-json", default="")
    args = p.parse_args()

    out_json = (
        Path(args.out_json)
        if args.out_json
        else root / cfg["raw_assets_root_rel"] / "03_Outfits" / args.outfit / "qa" / "qa_mask_boundary_48_report.json"
    )
    mcp = UeMcpClient(args.mcp_url)
    mcp.connect()
    raw = mcp.exec_python(
        UE_QA_SCRIPT.format(
            outfit_json=json.dumps(args.outfit),
            out_json_path=json.dumps(str(out_json)),
            co_male_json=json.dumps(cfg["defaults"]["male_co_asset"]),
            co_female_json=json.dumps(cfg["defaults"]["female_co_asset"]),
        )
    )
    print(f"PIPELINE_RESULT:{raw}")
    parsed = json.loads(raw)
    if not parsed.get("ok"):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
