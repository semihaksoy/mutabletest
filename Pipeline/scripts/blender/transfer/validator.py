"""Self-contained modular outfit mesh validator for Male -> Female transfer (zero external deps).
Exports: build_skin_bvh, detect_slot, validate_garment_object.
"""
from __future__ import annotations

from typing import Any

import bmesh
import bpy
from mathutils.bvhtree import BVHTree

SLOT_BUDGETS = {"Head": 7000, "Torso": 24000, "Legs": 13000, "Feet": 6000, "Hands": 5000}


def detect_slot(name: str) -> str:
    low = name.lower()
    for tok, slot in (
        ("head", "Head"), ("hood", "Head"), ("helmet", "Head"), ("hat", "Head"),
        ("torso", "Torso"), ("robe", "Torso"), ("tunic", "Torso"), ("chest", "Torso"),
        ("legs", "Legs"), ("pant", "Legs"), ("trouser", "Legs"),
        ("feet", "Feet"), ("boot", "Feet"), ("shoe", "Feet"),
        ("hands", "Hands"), ("glove", "Hands"), ("bracer", "Hands"),
    ):
        if tok in low:
            return slot
    return "Torso"


def build_skin_bvh(body_meshes: list[bpy.types.Object]) -> BVHTree | None:
    deps = bpy.context.evaluated_depsgraph_get()
    bm = bmesh.new()
    for ob in body_meshes:
        if ob is None or ob.type != "MESH":
            continue
        eval_ob = ob.evaluated_get(deps)
        me = eval_ob.to_mesh()
        try:
            tmp = bmesh.new()
            tmp.from_mesh(me)
            bmesh.ops.transform(tmp, matrix=eval_ob.matrix_world, verts=tmp.verts)
            for v in tmp.verts:
                bm.verts.new(v.co)
            bm.verts.ensure_lookup_table()
            base = len(bm.verts) - len(tmp.verts)
            for f in tmp.faces:
                try:
                    bm.faces.new([bm.verts[base + v.index] for v in f.verts])
                except ValueError:
                    pass
            tmp.free()
        finally:
            eval_ob.to_mesh_clear()
    bvh = BVHTree.FromBMesh(bm) if len(bm.faces) > 0 else None
    bm.free()
    return bvh


def validate_garment_object(
    obj: bpy.types.Object,
    arm: bpy.types.Object,
    bvh_skin: BVHTree | None,
) -> dict[str, Any]:
    errors: list[str] = []
    warnings: list[str] = []
    me: bpy.types.Mesh = obj.data
    slot = detect_slot(obj.name)
    tri_count = sum(max(1, len(p.vertices) - 2) for p in me.polygons)
    budget = SLOT_BUDGETS.get(slot, 24000)
    if tri_count > int(budget * 1.15):
        warnings.append(f"Tri count {tri_count} exceeds {slot} budget ({budget})")

    if not me.uv_layers:
        errors.append("Missing UV0 map")

    deform_bones = {b.name for b in arm.data.bones if b.use_deform}
    vg_idx = {g.index for g in obj.vertex_groups if g.name in deform_bones}
    unweighted = sum(
        1 for v in me.vertices if not any(g.group in vg_idx and g.weight > 1e-4 for g in v.groups)
    )
    if unweighted > 0:
        errors.append(f"{unweighted} unweighted vertices")

    if any(abs(s - 1.0) > 1e-3 for s in obj.scale):
        warnings.append(f"Unapplied scale: {tuple(round(s, 3) for s in obj.scale)}")

    return {
        "object": obj.name,
        "slot": slot,
        "tris": tri_count,
        "unweighted": unweighted,
        "has_bvh_skin": bvh_skin is not None,
        "errors": errors,
        "warnings": warnings,
    }
