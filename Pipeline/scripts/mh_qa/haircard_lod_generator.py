"""Haircard strip-aware LOD generator (preserves quad strips, UVs, Col, weights & all shape keys).
NEVER uses quadric decimation on haircard strips; instead reduces rows smoothly along each strip
and widens strips slightly to preserve alpha silhouette coverage at LOD1 / LOD2.
Exports: generate_strip_aware_lod
"""
from __future__ import annotations

from collections import deque
from typing import Any

import bmesh
import bpy
import numpy as np


def _extract_strip_rows(bm: bmesh.types.BMesh, face_idxs: set[int]) -> list[list[int]]:
    """Order a single haircard island's vertices into [row][col] along its V (root->tip) axis."""
    uv_lay = bm.loops.layers.uv.active
    verts_set = {v for fi in face_idxs for v in bm.faces[fi].verts}
    if not verts_set:
        return []
    # Average UV per vertex
    uv_map: dict[int, tuple[float, float]] = {}
    for fi in face_idxs:
        for lp in bm.faces[fi].loops:
            vi = lp.vert.index
            if vi not in uv_map:
                uv_map[vi] = (float(lp[uv_lay].uv[0]), float(lp[uv_lay].uv[1])) if uv_lay else (0.0, 0.0)
    # Cluster vertices into rows by quantized V coordinate (descending V: root first)
    vs_sorted = sorted(verts_set, key=lambda v: (-uv_map[v.index][1], uv_map[v.index][0]))
    rows: list[list[int]] = []
    for v in vs_sorted:
        v_coord = uv_map[v.index][1]
        if not rows or abs(v_coord - uv_map[rows[-1][0]][1]) > 0.015:
            rows.append([v.index])
        else:
            rows[-1].append(v.index)
    # Sort each row left-to-right by U
    for r in rows:
        r.sort(key=lambda vi: uv_map[vi][0])
    # Verify uniform column count (2 or 3 cols typical for haircard strips)
    col_n = len(rows[0]) if rows else 0
    if col_n < 2 or any(len(r) != col_n for r in rows):
        return []
    return rows


def generate_strip_aware_lod(
    src_obj: bpy.types.Object,
    out_name: str,
    row_keep_ratio: float = 0.72,
    prune_flyaway_frac: float = 0.0,
    prune_inner_frac: float = 0.0,
    width_boost: float = 0.06,
    min_rows: int = 5,
    drop_scalp: bool = False,
    link_to_scene: bool = False,
) -> tuple[bpy.types.Object, dict[str, Any]]:
    """Build haircard-aware LOD mesh preserving every shape key, vertex group, UV & Col."""
    me_src: bpy.types.Mesh = src_obj.data
    lod0_tris = sum(max(1, len(p.vertices) - 2) for p in me_src.polygons)

    dst_obj = src_obj.copy()
    dst_obj.data = me_src.copy()
    dst_obj.name = out_name
    dst_obj.data.name = out_name
    if link_to_scene:
        bpy.context.scene.collection.objects.link(dst_obj)

    me: bpy.types.Mesh = dst_obj.data
    import re
    acc_tokens = {"acc", "tie", "ribbon", "pin", "guan", "wrap", "cord", "ring", "jade"}
    scalp_slots = {
        i for i, m in enumerate(me.materials)
        if m and ({"scalp", "scalproot"} & set(re.split(r"[^a-z0-9]+", m.name.lower())))
    }
    non_card_slots = scalp_slots | {
        i for i, m in enumerate(me.materials)
        if m and (acc_tokens & set(re.split(r"[^a-z0-9]+", m.name.lower())))
    }

    bm = bmesh.new()
    bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    # Find connected haircard face islands
    visited: set[int] = set()
    card_islands: list[set[int]] = []
    for f in bm.faces:
        if f.index in visited or f.material_index in non_card_slots:
            continue
        q, comp = deque([f]), set()
        visited.add(f.index)
        while q:
            cf = q.popleft()
            comp.add(cf.index)
            for e in cf.edges:
                for nf in e.link_faces:
                    if nf.index not in visited and nf.material_index == f.material_index:
                        visited.add(nf.index)
                        q.append(nf)
        card_islands.append(comp)

    # Optionally prune sparse/outermost cards (e.g. for LOD2 <= 2.5K)
    prune_faces: set[int] = set()
    if prune_flyaway_frac > 0.0 and card_islands:
        ca = bm.loops.layers.color.active
        scored = []
        for idx_i, comp in enumerate(card_islands):
            vcb_vals = [float(lp[ca][2]) for fi in comp for lp in bm.faces[fi].loops] if ca else [0.5]
            scored.append((float(np.mean(vcb_vals)), idx_i, comp))
        scored.sort(key=lambda x: -x[0])
        n_drop = int(round(len(scored) * prune_flyaway_frac))
        for _, _, comp in scored[:n_drop]:
            prune_faces.update(comp)

    if drop_scalp and scalp_slots:
        for f in bm.faces:
            if f.material_index in scalp_slots:
                prune_faces.add(f.index)

    # Identify row edge-loops to dissolve (row reduction along each strip) and width boost pairs
    dissolve_edges: set[bmesh.types.BMEdge] = set()
    widen_triples: list[tuple[int, int, int]] = []
    rows_removed = 0
    for comp in card_islands:
        if comp & prune_faces:
            continue
        rows = _extract_strip_rows(bm, comp)
        n_r = len(rows)
        if n_r <= min_rows:
            continue
        target_r = max(min_rows, int(round(n_r * row_keep_ratio)))
        keep_idx = set(np.round(np.linspace(0, n_r - 1, target_r)).astype(int).tolist())
        keep_idx.add(0)
        keep_idx.add(n_r - 1)
        for ri, row_vs in enumerate(rows):
            if ri in keep_idx:
                if width_boost > 0.0 and len(row_vs) == 3:
                    widen_triples.append((row_vs[0], row_vs[1], row_vs[2]))
                continue
            rows_removed += 1
            r_set = set(row_vs)
            for vi in row_vs:
                for e in bm.verts[vi].link_edges:
                    if e.verts[0].index in r_set and e.verts[1].index in r_set:
                        dissolve_edges.add(e)

    # Apply subtle width boost directly across Basis + every bmesh shape-key layer BEFORE dissolving rows
    if widen_triples and width_boost > 0.0:
        for l_i, m_i, r_i in widen_triples:
            vl, vm, vr = bm.verts[l_i], bm.verts[m_i], bm.verts[r_i]
            vl.co = vm.co + (vl.co - vm.co) * (1.0 + width_boost)
            vr.co = vm.co + (vr.co - vm.co) * (1.0 + width_boost)
        for sh_lay in bm.verts.layers.shape.values():
            for l_i, m_i, r_i in widen_triples:
                vl, vm, vr = bm.verts[l_i], bm.verts[m_i], bm.verts[r_i]
                vl[sh_lay] = vm[sh_lay] + (vl[sh_lay] - vm[sh_lay]) * (1.0 + width_boost)
                vr[sh_lay] = vm[sh_lay] + (vr[sh_lay] - vm[sh_lay]) * (1.0 + width_boost)

    if prune_faces:
        del_fs = [bm.faces[fi] for fi in prune_faces if fi < len(bm.faces)]
        if del_fs:
            bmesh.ops.delete(bm, geom=del_fs, context="FACES")
    if dissolve_edges:
        valid_es = [e for e in dissolve_edges if e.is_valid]
        if valid_es:
            bmesh.ops.dissolve_edges(bm, edges=valid_es, use_verts=True, use_face_split=False)
    loose = [v for v in bm.verts if not v.link_faces]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")

    bm.to_mesh(me)
    bm.free()
    me.update()

    new_tris = sum(max(1, len(p.vertices) - 2) for p in me.polygons)
    meta = {
        "lod0_tris": lod0_tris,
        "new_lod_tris": new_tris,
        "reduction_pct": round(100.0 * (1.0 - new_tris / max(1, lod0_tris)), 1),
        "rows_removed": rows_removed,
        "card_islands": len(card_islands),
    }
    return dst_obj, meta
