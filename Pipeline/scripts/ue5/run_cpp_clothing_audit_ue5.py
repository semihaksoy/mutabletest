"""UE 5.9 Native C++ Live 3D Clothing, Dynamic Chaos Cloth (LOD 0 & LOD 1), Flicker, Recovery & Cross-Set QA Runner.
Drives UMurimClothingAuditLibrary live in PIE over UE 5.9 MCP (real playback, never frozen set_play_rate(0.0)).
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
CROSS_SET_ARG = {cross_set_json}
GENDERS_PLAN = {genders_plan_json}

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
init_loc = char_act.get_actor_location()
init_rot = char_act.get_actor_rotation()

ANIMS = {{
    "StandIdle":   unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_StandIdle"),
    "Walk":        unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_Walk"),
    "Run":         unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_Run"),
    "SitBench":    unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_SitBench"),
    "CrouchWalk":  unreal.load_asset("/Game/MurimSim/Animations/GASP/AS_GASP_CrouchWalk"),
    "KatanaCombo": unreal.load_asset("/Game/MurimSim/Animations/AS_Katana_Combo"),
}}

SCENARIOS = [
    ("APose_Normal",       0.5, 0.0, None,          0.0, 0.35, unreal.MurimAnimationTier.TIER1_CORE),
    ("APose_Lean",         0.0, 0.0, None,          0.0, 0.35, unreal.MurimAnimationTier.TIER1_CORE),
    ("APose_LeanAthletic", 0.0, 1.0, None,          0.0, 0.35, unreal.MurimAnimationTier.TIER1_CORE),
    ("APose_Heroic",       0.5, 1.0, None,          0.0, 0.35, unreal.MurimAnimationTier.TIER1_CORE),
    ("APose_Heavy",        1.0, 0.0, None,          0.0, 0.35, unreal.MurimAnimationTier.TIER1_CORE),
    ("APose_Titan",        1.0, 1.0, None,          0.0, 0.35, unreal.MurimAnimationTier.TIER1_CORE),
    ("Walk_Live",          0.5, 0.0, "Walk",        0.1, 0.65, unreal.MurimAnimationTier.TIER1_CORE),
    ("Run_Live",           0.5, 0.0, "Run",         0.0, 0.65, unreal.MurimAnimationTier.TIER1_CORE),
    ("SitBench_Live",      0.5, 0.0, "SitBench",    0.2, 0.60, unreal.MurimAnimationTier.TIER1_CORE),
    ("CrouchWalk_Live",    0.5, 0.0, "CrouchWalk",  0.0, 0.65, unreal.MurimAnimationTier.TIER2_DYNAMIC),
    ("KatanaCombo_Live",   0.5, 0.0, "KatanaCombo", 0.0, 0.70, unreal.MurimAnimationTier.TIER2_DYNAMIC),
]

def _enum_opts(co_obj, param_name):
    if not co_obj.contains_parameter(param_name):
        return []
    return [co_obj.get_enum_parameter_value(param_name, i) for i in range(co_obj.get_enum_parameter_num_values(param_name))]

def _set_slot_safe(co_obj, coi_obj, param_name, opt_val):
    opts = _enum_opts(co_obj, param_name)
    if not opts:
        return
    for v in opts:
        if v.lower() == opt_val.lower():
            coi_obj.set_enum_parameter_selected_option(param_name, v)
            return
    coi_obj.set_enum_parameter_selected_option(param_name, "None")

async def _apply_slots(co_obj, coi_obj, slot_map, pf=0.5, pm=0.0):
    for p, val in slot_map.items():
        _set_slot_safe(co_obj, coi_obj, p, val)
    _set_slot_safe(co_obj, coi_obj, "ClothingReshape", "On")
    unreal.MurimMutableTestLibrary.set_murim_physique_on_instance(coi_obj, float(pf), float(pm), True)
    coi_obj.update_skeletal_mesh_async(True, True)
    await asyncio.sleep(1.0)
    unreal.MurimMutableTestLibrary.sync_cloth_to_reshaped_mutable_mesh(body_comp)

def _play_anim(akey, tsec=0.0):
    body_comp.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    if akey is None:
        body_comp.stop()
        body_comp.set_animation(None)
        body_comp.force_cloth_next_update_teleport_and_reset()
    else:
        body_comp.set_animation(ANIMS.get(akey))
        body_comp.set_position(float(tsec), False)
        body_comp.set_play_rate(1.0)
        body_comp.play(True)

summary_by_gender = {{}}
for gplan in GENDERS_PLAN:
    gkey = gplan["gender"]
    co_path = gplan["co_path"]
    out_json = gplan["out_json"]

    char_act.set_actor_location_and_rotation(init_loc, init_rot, False, True)
    body_comp.set_forced_lod(0)

    co = unreal.load_asset(co_path)
    coi = co.create_instance()
    body_csk.set_customizable_object_instance(coi)
    full_slots = {{p: OUTFIT for p in ("Outfit_Head", "Outfit_Torso", "Outfit_Hands", "Outfit_Legs", "Outfit_Feet")}}

    # 1. Core 11 Live Scenarios (LOD 0: 6 A-Pose physique extremes + 5 live animations)
    rows = []
    any_cloth_active = False
    for name, pf, pm, akey, tsec, sim_wait, tier in SCENARIOS:
        await _apply_slots(co, coi, full_slots, pf, pm)
        _play_anim(akey, tsec)
        await asyncio.sleep(float(sim_wait))
        rep = unreal.MurimClothingAuditLibrary.audit_live_skeletal_mesh3d(body_comp, 3.0, 8, False, 1.0, "", tier)
        d = json.loads(rep.json_report)
        if d.get("cloth_sim_active"):
            any_cloth_active = True
        pen_fails = [f"{{p['pair']}}({{p['severe']}}v/{{p['max_depth_mm']:.1f}}mm)" for p in d.get("penetration_pairs", []) if not p.get("passed")]
        rows.append({{
            "scenario": name, "physique": [pf, pm],
            "overall_passed": d.get("overall_passed"), "pen_passed": d.get("penetration_passed"),
            "mask_passed": d.get("mask_boundary_passed"), "a_pose_passed": d.get("a_pose_inflation_passed"),
            "topo_passed": d.get("topology_stretch_passed"), "cloth_sim_active": d.get("cloth_sim_active"),
            "static_spikes": d.get("static_spike_count", 0), "exposed_mask_verts": d.get("exposed_mask_boundary_verts", 0),
            "worst_mask_region": d.get("worst_exposed_mask_region", ""), "failed_pen_pairs": pen_fails,
            "a_pose_red_caps": d.get("a_pose_red_upper_capsules", 0), "a_pose_inflate_mm": d.get("a_pose_max_outward_inflation_mm", 0.0),
        }})

    # 2. LOD & Material Parity Audit
    await _apply_slots(co, coi, full_slots, 0.5, 0.0)
    lod_data = json.loads(unreal.MurimClothingAuditLibrary.audit_lod_and_material_parity(body_comp, "").json_report)

    # 3. Live Dynamic Chaos Cloth Audits (LOD 0 Flicker + Recovery & ForcedLOD=1 Live Cloth Stress)
    flicker_data = {{"skipped": True, "passed": True, "reason": "pure_skinned_no_cloth"}}
    recovery_data = {{"skipped": True, "passed": True, "reason": "pure_skinned_no_cloth"}}
    lod1_data = {{"skipped": True, "passed": True, "reason": "pure_skinned_no_cloth"}}

    if any_cloth_active:
        _play_anim("StandIdle", 0.0)
        await asyncio.sleep(0.8)
        unreal.MurimClothingAuditLibrary.begin_cloth_flicker_sampling(body_comp)
        for _ in range(18):
            unreal.MurimClothingAuditLibrary.sample_cloth_flicker_frame(body_comp)
            await asyncio.sleep(0.05)
        flicker_data = json.loads(
            unreal.MurimClothingAuditLibrary.finish_cloth_flicker_sampling(True, 22.0, 6.0, 125.0, "").json_report
        )

        # ForcedLOD = 1 live stress (UE SetForcedLOD is 1-indexed: 0=Auto, 1=LOD0, 2=LOD1)
        body_comp.set_forced_lod(2)
        _play_anim("Run", 0.0)
        await asyncio.sleep(0.65)
        l1_rep = json.loads(
            unreal.MurimClothingAuditLibrary.audit_live_skeletal_mesh3d(
                body_comp, 3.0, 8, False, 1.0, "", unreal.MurimAnimationTier.TIER1_CORE
            ).json_report
        )
        _play_anim("StandIdle", 0.0)
        await asyncio.sleep(0.70)
        unreal.MurimClothingAuditLibrary.begin_cloth_flicker_sampling(body_comp)
        for _ in range(16):
            unreal.MurimClothingAuditLibrary.sample_cloth_flicker_frame(body_comp)
            await asyncio.sleep(0.05)
        l1_flicker = json.loads(
            unreal.MurimClothingAuditLibrary.finish_cloth_flicker_sampling(True, 22.0, 6.0, 125.0, "").json_report
        )
        body_comp.set_forced_lod(0)
        l1_ok = bool(l1_rep.get("cloth_sim_active")) and bool(l1_rep.get("overall_passed")) and bool(l1_flicker.get("passed"))
        lod1_data = {{
            "skipped": False,
            "passed": l1_ok,
            "forced_lod_idx": 1,
            "audited_verts": l1_rep.get("total_lod0_verts", 0),
            "cloth_sim_active": bool(l1_rep.get("cloth_sim_active")),
            "run_overall_passed": bool(l1_rep.get("overall_passed")),
            "run_pen_passed": bool(l1_rep.get("penetration_passed")),
            "run_mask_passed": bool(l1_rep.get("mask_boundary_passed")),
            "run_exposed_mask_verts": l1_rep.get("exposed_mask_boundary_verts", 0),
            "run_worst_mask_region": l1_rep.get("worst_exposed_mask_region", ""),
            "flicker_passed": bool(l1_flicker.get("passed")),
            "flicker_sign_flip_pct": l1_flicker.get("sign_flip_pct", 0.0),
            "flicker_fail_reason": l1_flicker.get("fail_reason", ""),
        }}

        # Smooth world motion flare (Run + yaw turn) -> StandIdle natural recovery without cloth reset
        _play_anim("Run", 0.0)
        unreal.MurimClothingAuditLibrary.start_smooth_world_motion_test(char_act, unreal.Vector(0.0, 320.0, 0.0), 120.0, 0.75)
        await asyncio.sleep(0.80)
        _play_anim("StandIdle", 0.0)
        unreal.MurimClothingAuditLibrary.start_cloth_recovery_sampling(body_comp, 1.25)
        for _ in range(50):
            await asyncio.sleep(0.05)
            if unreal.MurimClothingAuditLibrary.is_cloth_recovery_sampling_complete():
                break
        recovery_data = json.loads(
            unreal.MurimClothingAuditLibrary.finish_cloth_recovery_sampling(35.0, 0.95, 5.0, 8.0, "").json_report
        )
        char_act.set_actor_location_and_rotation(init_loc, init_rot, False, True)

    # 4. Cross-Set Mix-and-Match Live Stress (Set A Torso + Set B Legs/Feet and vice-versa)
    partner = CROSS_SET_ARG
    if not partner:
        for slot_p in ("Outfit_Legs", "Outfit_Torso", "Outfit_Feet"):
            for opt in _enum_opts(co, slot_p):
                if opt.lower() not in ("none", OUTFIT.lower()):
                    partner = opt
                    break
            if partner:
                break

    cross_data = {{"skipped": True, "passed": True, "partner": "", "reason": "no_second_outfit_in_co", "cases": []}}
    if partner:
        cross_cases = []
        combos = [
            (f"Cross_{{OUTFIT}}_Torso_x_{{partner}}_LegsFeet_Run", {{
                "Outfit_Head": "None", "Outfit_Torso": OUTFIT, "Outfit_Hands": OUTFIT,
                "Outfit_Legs": partner, "Outfit_Feet": partner,
            }}),
            (f"Cross_{{partner}}_Torso_x_{{OUTFIT}}_LegsFeet_Run", {{
                "Outfit_Head": "None", "Outfit_Torso": partner, "Outfit_Hands": partner,
                "Outfit_Legs": OUTFIT, "Outfit_Feet": OUTFIT,
            }}),
        ]
        for cname, smap in combos:
            await _apply_slots(co, coi, smap, 0.5, 0.0)
            _play_anim("Run", 0.0)
            await asyncio.sleep(0.65)
            cre = json.loads(
                unreal.MurimClothingAuditLibrary.audit_live_skeletal_mesh3d(
                    body_comp, 3.0, 8, False, 1.0, "", unreal.MurimAnimationTier.TIER1_CORE
                ).json_report
            )
            cross_cases.append({{
                "case": cname,
                "overall_passed": bool(cre.get("overall_passed")),
                "pen_passed": bool(cre.get("penetration_passed")),
                "mask_passed": bool(cre.get("mask_boundary_passed")),
                "cloth_sim_active": bool(cre.get("cloth_sim_active")),
                "exposed_mask_verts": cre.get("exposed_mask_boundary_verts", 0),
            }})
        cross_data = {{
            "skipped": False,
            "passed": all(c["overall_passed"] for c in cross_cases),
            "partner": partner,
            "cases": cross_cases,
        }}

    failed = [r for r in rows if not r["overall_passed"]]
    extra_ok = (
        bool(lod_data.get("passed", False))
        and bool(lod1_data.get("passed", False))
        and bool(flicker_data.get("passed", False))
        and bool(recovery_data.get("passed", False))
        and bool(cross_data.get("passed", False))
    )
    report = {{
        "ok": (len(failed) == 0) and extra_ok,
        "outfit": OUTFIT,
        "gender": gkey,
        "total": len(rows),
        "failed": len(failed),
        "any_cloth_active": any_cloth_active,
        "lod_parity": lod_data,
        "lod1_live": lod1_data,
        "cloth_flicker": flicker_data,
        "cloth_recovery": recovery_data,
        "cross_set": cross_data,
        "scenarios": rows,
    }}
    os.makedirs(os.path.dirname(out_json), exist_ok=True)
    with open(out_json, "w", encoding="utf-8") as fp:
        json.dump(report, fp, indent=2)
    summary_by_gender[gkey] = {{
        "ok": report["ok"],
        "total": len(rows),
        "failed": len(failed),
        "lod_passed": lod_data.get("passed"),
        "lod1_passed": lod1_data.get("passed"),
        "lod1_verts": lod1_data.get("audited_verts", 0),
        "flicker_passed": flicker_data.get("passed"),
        "recovery_passed": recovery_data.get("passed"),
        "cross_set_passed": cross_data.get("passed"),
        "cross_set_skipped": cross_data.get("skipped"),
        "report_path": out_json,
    }}

body_comp.set_forced_lod(0)
char_act.set_actor_location_and_rotation(init_loc, init_rot, False, True)
les.editor_request_end_play()
await asyncio.sleep(0.4)

json.dumps({{
    "ok": all(v["ok"] for v in summary_by_gender.values()),
    "outfit": OUTFIT,
    "genders": summary_by_gender,
}})
'''


def main() -> None:
    root, cfg = load_pipeline_config()
    ap = argparse.ArgumentParser(description="Run UE 5.9 Live C++ 3D Clothing, Dynamic Cloth (LOD 0/1) & Cross-Set Audit")
    ap.add_argument("--outfit", default="CrimsonAssassin")
    ap.add_argument("--gender", choices=("male", "female", "both"), default="both")
    ap.add_argument("--cross-set", default="", help="Optional partner outfit for cross-set mix-and-match live QA")
    ap.add_argument("--mcp-url", default=cfg["tools"]["ue_mcp_url"])
    ap.add_argument("--out-json", default="", help="Override output JSON path (single-gender runs only)")
    args = ap.parse_args()

    genders = ("male", "female") if args.gender == "both" else (args.gender,)
    plan = []
    for g in genders:
        co_path = cfg["defaults"]["male_co_asset"] if g == "male" else cfg["defaults"]["female_co_asset"]
        out_path = (
            Path(args.out_json)
            if (args.out_json and len(genders) == 1)
            else root / cfg["raw_assets_root_rel"] / "03_Outfits" / args.outfit / "qa" / f"qa_cpp_clothing_{g}.json"
        )
        plan.append({"gender": g, "co_path": co_path, "out_json": str(out_path)})

    mcp = UeMcpClient(args.mcp_url, timeout=480.0)
    mcp.connect()
    raw = mcp.exec_python(
        UE_AUDIT_SCRIPT.format(
            outfit_json=json.dumps(args.outfit),
            cross_set_json=json.dumps(args.cross_set),
            genders_plan_json=json.dumps(plan),
        )
    )
    print(f"PIPELINE_RESULT:{raw}")


if __name__ == "__main__":
    main()
