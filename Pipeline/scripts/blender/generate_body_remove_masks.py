"""Universal Body RemoveMesh Mask Generator + Solo Cone-Visibility Gate CLI (Blender 5.2).
Exports: main
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

import bpy
from masks.bvh_raycast import build_vert_adj, find_covered_body_verts
from masks.fbx_export import export_mask_fbx


def _parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    p = argparse.ArgumentParser(description="Universal BVH 5-ray cone RemoveMesh mask generator")
    p.add_argument("--body", required=True, help="Base body mesh object name in .blend")
    p.add_argument("--torso", default="", help="Torso garment object name")
    p.add_argument("--torso-mask", default="", help="Output mask name for UnderTorso")
    p.add_argument("--torso-z-min", type=float, default=0.90)
    p.add_argument("--torso-z-max", type=float, default=1.55)
    p.add_argument("--torso-erode", type=int, default=4)
    p.add_argument("--torso-wrist-extra-erode", type=int, default=3)
    p.add_argument("--torso-collar-extra-erode", type=int, default=1)
    p.add_argument("--legs", default="", help="Legs garment object name")
    p.add_argument("--legs-mask", default="", help="Output mask name for UnderLegs")
    p.add_argument("--legs-z-min", type=float, default=0.12)
    p.add_argument("--legs-z-max", type=float, default=1.08)
    p.add_argument("--legs-erode", type=int, default=3)
    p.add_argument("--feet", default="", help="Feet garment object name")
    p.add_argument("--feet-mask", default="", help="Output mask name for UnderFeet")
    p.add_argument("--feet-z-max", type=float, default=0.38)
    p.add_argument("--feet-solid-z", type=float, default=0.085)
    p.add_argument("--feet-erode", type=int, default=3)
    p.add_argument("--hands", default="", help="Hands garment object name")
    p.add_argument("--hands-mask", default="", help="Output mask name for UnderHands")
    p.add_argument("--hands-erode", type=int, default=1)
    p.add_argument("--hands-exclude-fingers", action="store_true", help="Exclude finger bones (for fingerless wraps)")
    p.add_argument("--rim-clearance-cm", type=float, default=4.4, help="3D open-rim clearance in cm for Torso/Legs/Feet masks")
    p.add_argument("--hands-rim-clearance-cm", type=float, default=3.2, help="3D open-rim clearance in cm for Hands masks")
    p.add_argument("--cone-deg", type=float, default=28.0)
    p.add_argument("--out-dir", required=True, help="Directory to export FBX masks")
    p.add_argument("--also-copy-dir", default="", help="Optional secondary mirror directory")
    p.add_argument("--audit-json", default="", help="Optional JSON path to write mask audit stats")
    return p.parse_args(argv)


def _erode_collar_zone(body, v_torso: set[int], rings: int) -> None:
    if rings <= 0:
        return
    adj_t = build_vert_adj(body.data)
    collar_vgs = {
        vg.index for vg in body.vertex_groups
        if any(s in vg.name.lower() for s in ("clavicle_", "neck_", "spine_05"))
    }
    collar_verts = {
        v.index for v in body.data.vertices
        if any(g.group in collar_vgs and g.weight >= 0.10 for g in v.groups)
    }
    for _ in range(rings):
        v_torso -= {
            vid for vid in v_torso
            if vid in collar_verts and any(nb not in v_torso for nb in adj_t[vid])
        }


def main() -> None:
    args = _parse_args()
    body = bpy.data.objects[args.body]
    arm = body.find_armature()
    out_dirs = [Path(args.out_dir)]
    if args.also_copy_dir:
        out_dirs.append(Path(args.also_copy_dir))

    results: list[dict] = []
    all_passed = True

    rim_m = max(0.0, args.rim_clearance_cm / 100.0)
    hands_rim_m = max(0.0, args.hands_rim_clearance_cm / 100.0)

    if args.torso and args.torso_mask:
        torso = bpy.data.objects[args.torso]
        rigid_mats = {
            i for i, m in enumerate(torso.data.materials)
            if m and ("cloth" not in m.name.lower() and "skirt" not in m.name.lower())
        } or {0}
        v_torso, audit_t = find_covered_body_verts(
            body, torso, mat_index_filter=rigid_mats, max_ray_m=0.22,
            erode_rings=args.torso_erode, z_min_m=args.torso_z_min, z_max_m=args.torso_z_max,
            cone_deg=args.cone_deg, min_cone_hits=4,
            exclude_bone_substrings=("hand_", "thumb_", "index_", "middle_", "ring_", "pinky_", "wrist"),
            extra_erode_bone_substrings=("lowerarm_twist_02", "lowerarm_"),
            extra_erode_rings=args.torso_wrist_extra_erode, max_interior_island_verts=800,
            min_rim_dist_m=rim_m,
        )
        _erode_collar_zone(body, v_torso, args.torso_collar_extra_erode)
        st = export_mask_fbx(body, arm, v_torso, args.torso_mask, out_dirs)
        st["solo_visibility_gate"] = audit_t
        all_passed = all_passed and audit_t["gate_passed"]
        results.append(st)

    if args.legs and args.legs_mask:
        legs = bpy.data.objects[args.legs]
        v_legs, audit_l = find_covered_body_verts(
            body, legs, mat_index_filter=None, max_ray_m=0.18,
            erode_rings=args.legs_erode, z_min_m=args.legs_z_min, z_max_m=args.legs_z_max,
            cone_deg=args.cone_deg, min_cone_hits=4, max_interior_island_verts=1500,
            min_rim_dist_m=rim_m,
        )
        st = export_mask_fbx(body, arm, v_legs, args.legs_mask, out_dirs)
        st["solo_visibility_gate"] = audit_l
        all_passed = all_passed and audit_l["gate_passed"]
        results.append(st)

    if args.feet and args.feet_mask:
        feet = bpy.data.objects[args.feet]
        v_feet, audit_f = find_covered_body_verts(
            body, feet, mat_index_filter=None, max_ray_m=0.065,
            erode_rings=args.feet_erode, z_min_m=-0.05, z_max_m=args.feet_z_max,
            cone_deg=args.cone_deg, min_cone_hits=4,
            solid_below_z_m=args.feet_solid_z, erode_above_z_m=args.feet_solid_z + 0.015,
            min_rim_dist_m=rim_m,
        )
        st = export_mask_fbx(body, arm, v_feet, args.feet_mask, out_dirs)
        st["solo_visibility_gate"] = audit_f
        all_passed = all_passed and audit_f["gate_passed"]
        results.append(st)

    if args.hands and args.hands_mask:
        hands = bpy.data.objects[args.hands]
        excl = ("thumb_", "index_", "middle_", "ring_", "pinky_") if args.hands_exclude_fingers else ()
        v_hands, audit_h = find_covered_body_verts(
            body, hands, mat_index_filter=None, max_ray_m=0.055,
            erode_rings=args.hands_erode, z_min_m=0.70, z_max_m=1.40,
            cone_deg=args.cone_deg, min_cone_hits=4,
            exclude_bone_substrings=excl, max_interior_island_verts=350,
            min_rim_dist_m=hands_rim_m,
        )
        st = export_mask_fbx(body, arm, v_hands, args.hands_mask, out_dirs)
        st["solo_visibility_gate"] = audit_h
        all_passed = all_passed and audit_h["gate_passed"]
        results.append(st)

    payload = {"all_gates_passed": all_passed, "masks": results}
    if args.audit_json:
        Path(args.audit_json).parent.mkdir(parents=True, exist_ok=True)
        Path(args.audit_json).write_text(json.dumps(payload, indent=2), encoding="utf-8")

    print("PIPELINE_RESULT:" + json.dumps({"ok": all_passed, "stage": "bvh_masks", "masks": payload["masks"]}))
    if not all_passed:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
