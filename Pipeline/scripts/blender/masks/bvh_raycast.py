"""BVH 5-ray cone coverage, interior island fill, boundary erosion & Solo Visibility Gate.
Exports: build_bvh, build_vert_adj, find_covered_body_verts
"""
from __future__ import annotations

import math

import bmesh
import bpy
from mathutils import Vector, kdtree
from mathutils.bvhtree import BVHTree


def build_bvh(obj, mat_index_filter=None) -> BVHTree:
    bm = bmesh.new()
    deps = bpy.context.evaluated_depsgraph_get()
    eval_obj = obj.evaluated_get(deps)
    mesh = eval_obj.to_mesh()
    bm.from_mesh(mesh)
    bmesh.ops.transform(bm, matrix=obj.matrix_world, verts=bm.verts)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    if mat_index_filter is not None:
        del_faces = [f for f in bm.faces if f.material_index not in mat_index_filter]
        if del_faces:
            bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    bvh = BVHTree.FromBMesh(bm)
    bm.free()
    eval_obj.to_mesh_clear()
    return bvh


def _ortho_basis(n: Vector):
    up = Vector((0.0, 0.0, 1.0)) if abs(n.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    t1 = n.cross(up).normalized()
    t2 = n.cross(t1).normalized()
    return t1, t2


def _cone_dirs(n: Vector, cone_tan: float):
    t1, t2 = _ortho_basis(n)
    return (
        n,
        (n + t1 * cone_tan).normalized(),
        (n - t1 * cone_tan).normalized(),
        (n + t2 * cone_tan).normalized(),
        (n - t2 * cone_tan).normalized(),
    )


def build_vert_adj(mesh) -> list[set[int]]:
    adj: list[set[int]] = [set() for _ in range(len(mesh.vertices))]
    for p in mesh.polygons:
        vs = list(p.vertices)
        nv = len(vs)
        for i in range(nv):
            a, b = vs[i], vs[(i + 1) % nv]
            adj[a].add(b)
            adj[b].add(a)
    return adj


def _collect_bone_verts(body_obj, substrings: tuple[str, ...], min_weight: float = 0.05) -> set[int]:
    if not substrings:
        return set()
    vg_ids = {
        vg.index for vg in body_obj.vertex_groups
        if any(sub in vg.name.lower() for sub in substrings)
    }
    if not vg_ids:
        return set()
    return {
        v.index for v in body_obj.data.vertices
        if any(g.group in vg_ids and g.weight >= min_weight for g in v.groups)
    }


def _fill_enclosed_islands(
    covered: set[int], excluded: set[int], adj: list[set[int]], max_island_verts: int
) -> None:
    if max_island_verts <= 0:
        return
    visited = set(covered)
    for start in range(len(adj)):
        if start in visited:
            continue
        stack = [start]
        visited.add(start)
        comp: list[int] = []
        touches_excluded = False
        while stack:
            cur = stack.pop()
            comp.append(cur)
            if cur in excluded:
                touches_excluded = True
            for nb in adj[cur]:
                if nb not in visited:
                    visited.add(nb)
                    stack.append(nb)
        if not touches_excluded and len(comp) <= max_island_verts:
            covered.update(comp)


def _erode_rings(
    covered: set[int], adj: list[set[int]], rings: int, predicate
) -> None:
    for _ in range(rings):
        boundary = {
            vid for vid in covered
            if predicate(vid) and any(nb not in covered for nb in adj[vid])
        }
        covered -= boundary


def _prune_near_open_rims(
    body_obj, garment_obj, covered: set[int], min_rim_dist_m: float
) -> None:
    """Remove body verts within min_rim_dist_m (3D) of any open garment boundary loop (>= 6 verts)."""
    if min_rim_dist_m <= 0.0 or not covered:
        return
    bm_g = bmesh.new()
    deps = bpy.context.evaluated_depsgraph_get()
    eval_g = garment_obj.evaluated_get(deps)
    mesh_g = eval_g.to_mesh()
    bm_g.from_mesh(mesh_g)
    bmesh.ops.transform(bm_g, matrix=garment_obj.matrix_world, verts=bm_g.verts)
    bm_g.edges.ensure_lookup_table()
    visited: set[int] = set()
    rim_pts: list[Vector] = []
    for e in bm_g.edges:
        if not e.is_boundary or e.index in visited:
            continue
        stack, lp = [e], []
        visited.add(e.index)
        while stack:
            cur = stack.pop()
            for v in cur.verts:
                lp.append(v.co.copy())
                for le in v.link_edges:
                    if le.is_boundary and le.index not in visited:
                        visited.add(le.index)
                        stack.append(le)
        if len(lp) >= 6:
            rim_pts.extend(lp)
    bm_g.free()
    eval_g.to_mesh_clear()
    if not rim_pts:
        return
    kd = kdtree.KDTree(len(rim_pts))
    for i, p in enumerate(rim_pts):
        kd.insert(p, i)
    kd.balance()
    mw = body_obj.matrix_world
    verts = body_obj.data.vertices
    covered -= {vid for vid in covered if kd.find(mw @ verts[vid].co)[2] < min_rim_dist_m}


def find_covered_body_verts(
    body_obj,
    garment_obj,
    mat_index_filter=None,
    max_ray_m: float = 0.22,
    erode_rings: int = 3,
    z_min_m: float = -10.0,
    z_max_m: float = 10.0,
    cone_deg: float = 28.0,
    min_cone_hits: int = 4,
    solid_below_z_m: float | None = None,
    erode_above_z_m: float = -10.0,
    exclude_bone_substrings: tuple[str, ...] = (),
    extra_erode_bone_substrings: tuple[str, ...] = (),
    extra_erode_rings: int = 0,
    max_interior_island_verts: int = 300,
    min_rim_dist_m: float = 0.0,
):
    bvh = build_bvh(garment_obj, mat_index_filter=mat_index_filter)
    body_bvh = build_bvh(body_obj, mat_index_filter=None)
    mw = body_obj.matrix_world
    nmat = mw.to_3x3().inverted_safe().transposed()
    mesh = body_obj.data
    adj = build_vert_adj(mesh)
    cone_tan = math.tan(math.radians(cone_deg))

    excluded_verts = _collect_bone_verts(body_obj, exclude_bone_substrings)
    extra_erode_zone_verts = _collect_bone_verts(body_obj, extra_erode_bone_substrings)

    g_pts = [garment_obj.matrix_world @ v.co for v in garment_obj.data.vertices]
    g_min = Vector((min(p.x for p in g_pts) - 0.02, min(p.y for p in g_pts) - 0.02, min(p.z for p in g_pts) - 0.02))
    g_max = Vector((max(p.x for p in g_pts) + 0.02, max(p.y for p in g_pts) + 0.02, max(p.z for p in g_pts) + 0.02))

    covered: set[int] = set()
    for v in mesh.vertices:
        if v.index in excluded_verts:
            continue
        wp = mw @ v.co
        if wp.z < z_min_m or wp.z > z_max_m:
            continue
        if solid_below_z_m is not None and wp.z <= solid_below_z_m:
            covered.add(v.index)
            continue

        wn = (nmat @ v.normal).normalized()
        dirs = _cone_dirs(wn, cone_tan)
        center_hit, _, _, _ = bvh.ray_cast(wp - wn * 0.012, wn, max_ray_m + 0.012)
        in_garment_aabb = (
            g_min.x <= wp.x <= g_max.x and g_min.y <= wp.y <= g_max.y and g_min.z <= wp.z <= g_max.z
        )
        center_self_occl = (
            center_hit is None
            and in_garment_aabb
            and body_bvh.ray_cast(wp + wn * 0.008, wn, 0.14)[0] is not None
        )
        if center_hit is not None or center_self_occl:
            hits = 1
            for d in dirs[1:]:
                h, _, _, _ = bvh.ray_cast(wp - d * 0.010, d, max_ray_m + 0.010)
                if h is not None:
                    hits += 1
                else:
                    sh, _, _, sdist = body_bvh.ray_cast(wp + d * 0.015, d, 0.12)
                    if sh is not None and sdist > 0.0:
                        hits += 1
            if hits >= min_cone_hits:
                covered.add(v.index)
        else:
            loc, cn, _, _ = bvh.find_nearest(wp, 0.012)
            if loc is not None and (loc - wp).dot(cn) > -0.003:
                covered.add(v.index)

    # Interior pinhole fill (2 passes) + enclosed fold pockets
    for _ in range(2):
        to_add = set()
        for vid in range(len(mesh.vertices)):
            if vid in covered or vid in excluded_verts:
                continue
            wp = mw @ mesh.vertices[vid].co
            if wp.z < z_min_m or wp.z > z_max_m:
                continue
            nbs = adj[vid]
            if nbs and sum(1 for nb in nbs if nb in covered) >= max(3, int(len(nbs) * 0.80)):
                to_add.add(vid)
        covered |= to_add
    _fill_enclosed_islands(covered, excluded_verts, adj, max_interior_island_verts)

    _erode_rings(covered, adj, erode_rings, lambda vid: (mw @ mesh.vertices[vid].co).z > erode_above_z_m)
    if extra_erode_rings > 0 and extra_erode_zone_verts:
        _erode_rings(covered, adj, extra_erode_rings, lambda vid: vid in extra_erode_zone_verts)
    if min_rim_dist_m > 0.0:
        _prune_near_open_rims(body_obj, garment_obj, covered, min_rim_dist_m)

    # Solo Visibility Safety Trim Pass (3 passes)
    for _ in range(3):
        exposed_bnd: set[int] = set()
        for vid in covered:
            wp = mw @ mesh.vertices[vid].co
            if solid_below_z_m is not None and wp.z <= solid_below_z_m:
                continue
            if not any(nb not in covered for nb in adj[vid]):
                continue
            wn = (nmat @ mesh.vertices[vid].normal).normalized()
            dirs = _cone_dirs(wn, cone_tan)
            center_h, _, _, _ = bvh.ray_cast(wp - wn * 0.006, wn, max_ray_m + 0.006)
            if center_h is None and body_bvh.ray_cast(wp + wn * 0.015, wn, 0.14)[0] is None:
                exposed_bnd.add(vid)
                continue
            oblique_hits = sum(
                1 for d in dirs[1:]
                if bvh.ray_cast(wp - d * 0.006, d, max_ray_m + 0.006)[0] is not None
                or body_bvh.ray_cast(wp + d * 0.015, d, 0.14)[0] is not None
            )
            if oblique_hits < 3:
                exposed_bnd.add(vid)
        if not exposed_bnd:
            break
        to_remove = set(exposed_bnd)
        for vid in exposed_bnd:
            to_remove.update(nb for nb in adj[vid] if nb in covered)
        covered -= to_remove

    # Final Solo Cone-Visibility Audit
    remaining_exposed = []
    boundary_total = 0
    for vid in covered:
        wp = mw @ mesh.vertices[vid].co
        if solid_below_z_m is not None and wp.z <= solid_below_z_m:
            continue
        if not any(nb not in covered for nb in adj[vid]):
            continue
        boundary_total += 1
        wn = (nmat @ mesh.vertices[vid].normal).normalized()
        if (
            bvh.ray_cast(wp - wn * 0.006, wn, max_ray_m + 0.006)[0] is None
            and body_bvh.ray_cast(wp + wn * 0.015, wn, 0.14)[0] is None
        ):
            remaining_exposed.append((round(wp.x * 100, 2), round(wp.y * 100, 2), round(wp.z * 100, 2)))

    audit = {
        "boundary_verts_checked": boundary_total,
        "exposed_boundary_verts": len(remaining_exposed),
        "exposed_samples_cm": remaining_exposed[:10],
        "gate_passed": len(remaining_exposed) == 0,
    }
    return covered, audit
