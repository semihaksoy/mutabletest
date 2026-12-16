"""Automated Blender 5.2 Performance, Triangle, Material-Slot & UV Budget Validator for MurimSim UE 5.9.

Enforces the Kenshi-scale asset optimization budgets defined in .agents/skills/ue5-asset-optimization/SKILL.md:
  - Per-class LOD0 triangle ceilings
  - Per-class material slot (draw-call) ceilings
  - Zero-area UV face detection (must be 0)
  - UV texel-density distortion ratio (p90/p10)

Usage (Standalone CLI):
  blender --background path/to/Kit.blend --python .agents/skills/ue5-asset-optimization/scripts/perf_budget_check.py -- [--strict] [--json out.json]

Usage (Programmatic inside kit generators):
  import perf_budget_check
  report = perf_budget_check.run(objects=mesh_names, strict=True)
"""

import argparse
from collections import defaultdict
import json
import math
import statistics
import sys

import bpy

MAX_ONE_POLY_UV_RATIO = 0.15  # Hard ceiling: <= 15% disconnected 1-poly UV islands (bans bevel/curve UV confetti!)


# (class_name, soft_tri_target, hard_tri_cap, hard_mat_cap, max_uv_spread)
CLASS_BUDGETS = {
    "consumable": ("Consumable/Crop",             1500,  2500, 3, 1.65),
    "gear":       ("NPC Socket Gear",             1400,  2200, 3, 1.40),
    "subpart":    ("Animated Sub-Part",           1500,  2500, 3, 1.35),
    "prop_med":   ("Medium Prop",                 3500,  5000, 4, 1.35),
    "prop_hero":  ("Hero Workstation",            7000, 10000, 5, 1.35),
    "vehicle":    ("Vehicle/Hoard/Large",        10000, 18000, 6, 1.35),
    "arch_bay":   ("Modular Arch Bay",            2800,  4500, 4, 1.25),
    "arch_roof":  ("Ornate Roof/Stairs",          5500,  9000, 4, 1.35),
    "monumental": ("Monumental 1:1 Landmark/Ship", 14000, 28000, 6, 1.45),
}

MONUMENTAL_TOKENS = (
    "GrandRotunda", "GrandPagoda", "Paifang_3Bay", "Paifang_TempleGate",
    "WumenGate", "PirateWarJunk", "HQFort_Gatehouse", "HQFort_Watchtower",
    "HQFort_Paifang_Archway",
)

HERO_WORKSTATION_TOKENS = (
    "ApothecaryWall", "WeavingLoom", "Bookshelf", "ScrollRack", "StoneWaterWell",
    "CarrierBirdCoop", "ForgeHearth", "BlastFurnace", "IronVault", "MineAdit",
    "GristMill", "Scaffold", "CustodyCage", "PrisonCart", "Watchtower", "Gatehouse",
    "Sampan", "Silkworm", "Millstone", "HoistFrame", "Gibbet", "BrazierTower",
    "Yurt_Small", "Yurt_Grand", "Leitai", "Sarcophagus", "TombPortal", "CaveMouth",
    "OathAltar", "AncestralShrine", "Pendulum", "Lockbox", "LiftingFrame", "GreatHall",
    "BanditLodge", "SpiceStand", "CarpetRack", "Divan", "SaddleRack", "FeltFrame",
    "AirCuringRack", "SmokeCuringPavilion", "FlueCuringKiln", "ScrewPressBench",
    "GuillotineShredBench", "FermentationCask", "SeedlingNurseryBench",
    "LeafStringingTable", "SnuffGrindingBench", "PipeRetailStall", "BrickGiftStall",
)

SUBPART_SUFFIXES = (
    "_Door", "_DoorL", "_DoorR", "_Drawer", "_DoorLeaf", "_Shutter", "_ShutterLeaf", "_ShopShutter", "_AwningLeaf",
    "_Strut", "_Wheel", "_Wheel_Large", "_Wheel_Small", "_Lid", "_LockWheel",
    "_BellowsHandle", "_Stone", "_Spindle", "_Windlass", "_Bucket", "_TopYoke", "_SleighRunner",
    "_Grate", "_Portcullis", "_BoomArm", "_Gong", "_Bag", "_Sack", "_Arm", "_Runner",
    "_HalfGate", "_GateLeaf", "_Oar", "_SlabDoor",
)


def classify_mesh(name, max_dim_m):
    if not name.startswith("SM_HQProp_FloorRug") and (name.endswith(SUBPART_SUFFIXES) or any(tok in name for tok in ("DoorLeaf", "ShutterLeaf", "AwningLeaf", "WindowShutter"))):
        return "subpart"
    if any(tok in name for tok in MONUMENTAL_TOKENS) or (max_dim_m >= 10.0 and name.startswith(("SM_Land_", "SM_Imp", "SM_HQFort_", "SM_HQTrav_"))):
        return "monumental"
    if name.startswith(("SM_HQWep_", "SM_HQTool_", "SM_HQHat_", "SM_HQPack_", "SM_HQScab_", "SM_HQWaist_", "SM_HQMask_")):
        return "gear"
    if name.startswith(("SM_HQTrav_", "SM_HQCamp_")) or any(tok in name for tok in ("VaultPile", "TreasuryChest", "PrisonCart", "Sampan", "Yurt_Grand")):
        return "vehicle"
    if name.startswith(("SM_HQCons_", "SM_HQCrop_", "SM_HQMoney_")):
        return "consumable"
    if name.startswith(("SM_Mod_", "SM_MT_", "SM_BW_", "SM_VL_", "SM_HQFort_", "SM_HQJail_", "SM_HQRuin_", "SM_DS_", "SM_HQTribe_", "SM_HQAlp_", "SM_HQBand_")):
        if any(tok in name for tok in ("Roof_", "Pagoda", "Stairs_", "Bridge", "Paifang", "Gatehouse", "Watchtower", "TombPortal", "CaveMouth", "Yurt_", "Bastion", "Lodge", "GreatHall")):
            return "arch_roof"
        return "arch_bay"
    if any(tok in name for tok in HERO_WORKSTATION_TOKENS) or max_dim_m >= 2.2:
        return "prop_hero"
    return "prop_med"


def audit_object(ob):
    me = ob.data
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    mats = len(me.materials)
    max_dim = max(ob.dimensions.x, ob.dimensions.y, ob.dimensions.z)
    cls_key = classify_mesh(ob.name, max_dim)
    cls_label, tri_tgt, tri_cap, mat_cap, uv_cap = CLASS_BUDGETS[cls_key]

    uv_l = me.uv_layers.active.data if me.uv_layers.active else None
    zuv = 0
    densities = []
    if uv_l:
        for p in me.polygons:
            a3 = p.area
            if a3 < 1e-9:
                continue
            li = p.loop_indices
            uv0 = uv_l[li[0]].uv
            auv = 0.0
            for k in range(1, len(li) - 1):
                u1 = uv_l[li[k]].uv - uv0
                u2 = uv_l[li[k + 1]].uv - uv0
                auv += abs(u1.x * u2.y - u1.y * u2.x) * 0.5
            if auv < 1e-10:
                zuv += 1
            else:
                densities.append(math.sqrt(auv / a3))
    else:
        zuv = len(me.polygons)

    d_s = sorted(densities)
    if len(d_s) >= 10:
        uv_spread = d_s[int(len(d_s) * 0.90)] / max(1e-6, d_s[int(len(d_s) * 0.10)])
    else:
        uv_spread = 1.0

    # Connected UV island count & 1-poly island confetti detector
    n_polys = len(me.polygons)
    uv_islands = 0
    one_poly_islands = 0
    if uv_l and n_polys > 0:
        edge_to_f = defaultdict(list)
        for pi, p in enumerate(me.polygons):
            li = p.loop_indices
            m = len(li)
            for k in range(m):
                u0 = uv_l[li[k]].uv
                u1 = uv_l[li[(k + 1) % m]].uv
                a = (round(u0.x, 4), round(u0.y, 4))
                b = (round(u1.x, 4), round(u1.y, 4))
                edge_to_f[(a, b) if a <= b else (b, a)].append(pi)
        parent = list(range(n_polys))

        def _find(x):
            while parent[x] != x:
                parent[x] = parent[parent[x]]
                x = parent[x]
            return x

        for fs in edge_to_f.values():
            r0 = _find(fs[0])
            for j in range(1, len(fs)):
                rj = _find(fs[j])
                if r0 != rj:
                    parent[rj] = r0
        counts = defaultdict(int)
        for i in range(n_polys):
            counts[_find(i)] += 1
        uv_islands = len(counts)
        one_poly_islands = sum(1 for c in counts.values() if c == 1)
    one_poly_ratio = (one_poly_islands / n_polys) if n_polys > 0 else 0.0

    errors = []
    warnings = []
    if tris > tri_cap:
        errors.append(f"tris={tris} > hard_cap={tri_cap} ({cls_label})")
    elif tris > tri_tgt:
        warnings.append(f"tris={tris} > soft_target={tri_tgt} ({cls_label})")
    if mats > mat_cap:
        errors.append(f"mat_slots={mats} > hard_cap={mat_cap} ({cls_label})")
    if zuv > 0:
        errors.append(f"zero_uv_faces={zuv}")
    if one_poly_ratio > MAX_ONE_POLY_UV_RATIO and n_polys >= 24:
        errors.append(
            f"uv_confetti={one_poly_islands}/{n_polys} ({one_poly_ratio * 100:.0f}% 1-poly islands > {int(MAX_ONE_POLY_UV_RATIO * 100)}%)"
        )
    if uv_spread > uv_cap:
        warnings.append(f"uv_spread={uv_spread:.2f}x > {uv_cap:.2f}x ({cls_label})")

    return {
        "name": ob.name,
        "class": cls_key,
        "tris": tris,
        "mat_slots": mats,
        "max_dim_m": round(max_dim, 3),
        "uv_islands": uv_islands,
        "one_poly_uv_ratio": round(one_poly_ratio, 3),
        "uv_spread": round(uv_spread, 2),
        "zero_uv": zuv,
        "errors": errors,
        "warnings": warnings,
    }


def run(objects=None, strict=False):
    targets = []
    if objects:
        for nm in objects:
            o = bpy.data.objects.get(nm)
            if o and o.type == "MESH":
                targets.append(o)
    else:
        targets = [o for o in bpy.data.objects if o.type == "MESH" and o.name.startswith("SM_")]

    results = [audit_object(o) for o in sorted(targets, key=lambda x: x.name)]
    fail_rows = [r for r in results if r["errors"]]
    warn_rows = [r for r in results if r["warnings"]]

    tris_all = [r["tris"] for r in results] or [0]
    mats_all = [r["mat_slots"] for r in results] or [0]
    summary = {
        "checked": len(results),
        "passed": len(results) - len(fail_rows),
        "failed": len(fail_rows),
        "warnings": len(warn_rows),
        "median_tris": int(statistics.median(tris_all)),
        "max_tris": max(tris_all),
        "avg_mat_slots": round(statistics.mean(mats_all), 2),
        "failures": fail_rows,
        "warning_items": warn_rows,
    }

    print(
        f"[PERF_BUDGET_CHECK] checked={summary['checked']} | passed={summary['passed']} "
        f"| failed={summary['failed']} | warnings={summary['warnings']} "
        f"| med_tris={summary['median_tris']} max_tris={summary['max_tris']} avg_mats={summary['avg_mat_slots']}"
    )
    for r in fail_rows:
        print(f"  FAIL {r['name']:36s} | {', '.join(r['errors'])}")
    for r in warn_rows[:15]:
        print(f"  WARN {r['name']:36s} | {', '.join(r['warnings'])}")

    if strict and fail_rows:
        raise RuntimeError(f"perf_budget_check FAILED: {len(fail_rows)}/{len(results)} meshes exceeded Kenshi-scale budgets")
    return summary


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--strict", action="store_true")
    ap.add_argument("--json", dest="json_out", default="")
    args = ap.parse_args(argv)
    rep = run(strict=args.strict)
    if args.json_out:
        with open(args.json_out, "w", encoding="utf-8") as f:
            json.dump(rep, f, indent=2)


if __name__ == "__main__":
    main()
