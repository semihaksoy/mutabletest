"""Groom classification, MetaHuman rig/skin discovery, ear box & skin BVH helpers.
Exports: GROOM_TRI_BUDGETS, NON_CARD_MAT_TOKENS, SCALP_MAT_TOKENS, classify_groom,
         find_core_rig_and_skin, eval_basis_local_np, to_world_meters,
         detect_ear_exclusion_box, build_skin_bvh, classify_region
"""
from __future__ import annotations

import bmesh
import bpy
import numpy as np
from mathutils import bvhtree

NON_CARD_MAT_TOKENS = (
    "m_acc_", "scalproot", "scalp_root", "metal", "ribbon", "cloth", "jade", "gold", "wood", "cap"
)
SCALP_MAT_TOKENS = ("scalproot", "scalp_root")

GROOM_TRI_BUDGETS: dict[str, int] = {
    "Hair_LOD0": 22_000,
    "Hair_Long_LOD0": 30_000,
    "Hair_LOD1": 8_500,
    "Hair_LOD2": 2_500,
    "Hair_LOD3": 800,
    "Beard": 3_000,
    "Beard_Long": 4_500,
    "Mustache": 2_600,
    "Eyebrow": 4_500,
}


def classify_groom(name: str) -> str:
    low = name.lower()
    if "_lod3" in low:
        return "Hair_LOD3"
    if "_lod2" in low:
        return "Hair_LOD2"
    if "_lod1" in low:
        return "Hair_LOD1"
    if "eyebrow" in low or "brow" in low:
        return "Eyebrow"
    if "beard" in low or "goatee" in low:
        return "Beard"
    if "mustache" in low or "moustache" in low:
        return "Mustache"
    return "Hair_LOD0"


def find_core_rig_and_skin() -> tuple[bpy.types.Object | None, bpy.types.Object | None, bpy.types.Object | None]:
    arm = bpy.data.objects.get("root")
    if arm is None or arm.type != "ARMATURE":
        arm = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    head = (
        bpy.data.objects.get("SK_Male_MH_Head")
        or bpy.data.objects.get("SK_Female_MH_Head")
        or next((o for o in bpy.data.objects if o.type == "MESH" and "head" in o.name.lower() and "mh" in o.name.lower()), None)
    )
    body = (
        bpy.data.objects.get("SK_Male_MH_Body")
        or bpy.data.objects.get("SK_Female_MH_Body")
        or next((o for o in bpy.data.objects if o.type == "MESH" and "body" in o.name.lower() and "mh" in o.name.lower()), None)
    )
    return arm, head, body


def eval_basis_local_np(obj: bpy.types.Object) -> np.ndarray:
    me = obj.data
    n = len(me.vertices)
    if n == 0:
        return np.zeros((0, 3), dtype=np.float64)
    buf = np.empty(n * 3, dtype=np.float32)
    sk = me.shape_keys
    if sk is not None and sk.key_blocks:
        sk.key_blocks[0].data.foreach_get("co", buf)
    else:
        me.vertices.foreach_get("co", buf)
    return buf.reshape(n, 3).astype(np.float64)


def to_world_meters(obj: bpy.types.Object, arm: bpy.types.Object | None, pts_local: np.ndarray) -> np.ndarray:
    if arm is not None and (obj.parent == arm or any(m.type == "ARMATURE" and m.object == arm for m in obj.modifiers)):
        m = np.array(arm.matrix_world, dtype=np.float64)
    else:
        m = np.array(obj.matrix_world, dtype=np.float64)
    w = pts_local @ m[:3, :3].T + m[:3, 3]
    if len(w) > 0 and float(np.abs(w[:, 2]).max()) > 10.0:
        w = w * 0.01
    return w


def detect_ear_exclusion_box(head_pts_w: np.ndarray, head_top_z: float) -> dict[str, float] | None:
    if len(head_pts_w) == 0:
        return None
    above = head_pts_w[
        (head_pts_w[:, 2] >= head_top_z - 0.095)
        & (head_pts_w[:, 2] <= head_top_z - 0.060)
        & (head_pts_w[:, 1] > -0.04) & (head_pts_w[:, 1] < 0.04)
    ]
    if len(above) == 0:
        return None
    skull_x = float(np.abs(above[:, 0]).max())
    pinna = head_pts_w[(np.abs(head_pts_w[:, 0]) > skull_x + 0.004) & (head_pts_w[:, 2] < head_top_z - 0.085)]
    if len(pinna) < 10:
        return None
    return {
        "skull_x": round(skull_x, 4),
        "abs_x_min": round(skull_x - 0.012, 4),
        "y_min": round(float(pinna[:, 1].min()) - 0.008, 4),
        "y_max": round(float(pinna[:, 1].max()) + 0.006, 4),
        "z_min": round(float(pinna[:, 2].min()) - 0.005, 4),
        "z_max": round(float(pinna[:, 2].max()) + 0.002, 4),
    }


def build_skin_bvh(
    head: bpy.types.Object | None, body: bpy.types.Object | None, arm: bpy.types.Object | None
) -> tuple[bvhtree.BVHTree | None, np.ndarray, float, float, dict[str, float] | None]:
    bm = bmesh.new()
    head_pts_w = np.zeros((0, 3), dtype=np.float64)
    for ob in (head, body):
        if ob is None or ob.type != "MESH":
            continue
        pts = to_world_meters(ob, arm, eval_basis_local_np(ob))
        if ob == head:
            head_pts_w = pts
        skip_slots = {
            i for i, m in enumerate(ob.data.materials)
            if m is not None and any(k in m.name.lower() for k in ("lash", "eye", "cornea", "teeth", "saliva", "lacrimal", "brow"))
        }
        v_map = [bm.verts.new((float(v[0]), float(v[1]), float(v[2]))) for v in pts]
        for p in ob.data.polygons:
            if p.material_index in skip_slots:
                continue
            try:
                bm.faces.new([v_map[vi] for vi in p.vertices])
            except ValueError:
                pass

    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()
    bm.normal_update()
    bvh = bvhtree.BVHTree.FromBMesh(bm, epsilon=1e-5) if len(bm.faces) > 0 else None
    bm.free()

    if len(head_pts_w) > 0:
        z_min, z_max = float(head_pts_w[:, 2].min()), float(head_pts_w[:, 2].max())
        upper = head_pts_w[head_pts_w[:, 2] >= z_min + (z_max - z_min) * 0.35]
        pts_ref = upper if len(upper) > 0 else head_pts_w
        head_ctr = 0.5 * (pts_ref.min(axis=0) + pts_ref.max(axis=0))
        ear_box = detect_ear_exclusion_box(head_pts_w, z_max)
    else:
        head_ctr = np.array([0.0, 0.0, 1.66], dtype=np.float64)
        z_max, z_min, ear_box = 1.78, 1.50, None
    return bvh, head_ctr, z_max, z_min, ear_box


def classify_region(pt_m: np.ndarray, head_ctr: np.ndarray) -> str:
    dx, dy, dz = float(pt_m[0] - head_ctr[0]), float(pt_m[1] - head_ctr[1]), float(pt_m[2] - head_ctr[2])
    if dz > 0.075:
        return "Crown/Top"
    if dz < -0.10:
        return "Shoulder/Lower"
    if abs(dx) >= 0.065 and dy < 0.045:
        if dy < -0.045:
            return "Left Temple" if dx > 0 else "Right Temple"
        return "Left Ear/Side" if dx > 0 else "Right Ear/Side"
    if dy < -0.055:
        return "Forehead/Front"
    if dy > 0.045:
        return "Back/Nape"
    if dx > 0.055:
        return "Left Ear/Side"
    if dx < -0.055:
        return "Right Ear/Side"
    return "Mid-Scalp"
