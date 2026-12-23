# Blender 5.2 LTS & UE 5.9 Clothing Export Reference (`MutableSample`)

Verified against **Blender 5.2.3 LTS** and **Unreal Engine 5.9** in `MutableSample`.

---

## 1. Blender 5.x `bpy` API Changes (Avoid Legacy 3.x/4.x Calls)

| Legacy (broken/deprecated) | Blender 5.2 LTS Equivalent |
| --- | --- |
| `mesh.use_auto_smooth`, `auto_smooth_angle` | Removed. Use `bpy.ops.object.shade_smooth_by_angle(angle=...)` or `mesh.normals_split_custom_set(...)` directly. |
| `mesh.calc_normals_split()`, `loop.normal` | `mesh.corner_normals` (read-only), `mesh.normals_domain`. |
| `material.use_nodes = True` | Deprecated; new materials already come with Principled BSDF + Output. Find Principled by `next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")`. |
| Principled `Subsurface`, `Specular`, `Coat`, `Sheen`, `Emission` | `Subsurface Weight`, `Specular IOR Level`, `Coat Weight`, `Sheen Weight`, `Emission Color`. |
| `mod["Socket_2"] = 1.0` on Geometry Nodes | `getattr(mod.properties.inputs, sock.identifier).value = 1.0` (5.2 RNA API). |
| `bone.select`, `armature.layers` | `pose_bone.select` / `edit_bone.select`; `arm.collections.new(...)` instead of bone layers. |
| `action.fcurves` directly | Slotted/layered actions: `from bpy_extras import anim_utils; cb = anim_utils.action_ensure_channelbag_for_slot(action, slot)` → `cb.fcurves`. (`ob.keyframe_insert(...)` still handles slots automatically.) |
| `BLENDER_EEVEE_NEXT` | `BLENDER_EEVEE` (5.0+). |
| `image_settings.file_format = "PNG"` alone | Set `image_settings.media_type = "IMAGE"` before `file_format`. |

When unsure of any RNA property or operator argument in Blender 5.2, introspect live via `dir(obj)` or `obj.bl_rna.properties.keys()`.

---

## 2. Fast & Safe `bpy` Patterns for Clothing & Clip-Volume Scripts

- **Context override for modifier/vertex-group ops (headless & MCP safe):**
  ```python
  with bpy.context.temp_override(
      object=ob, active_object=ob, selected_objects=[ob], selected_editable_objects=[ob]
  ):
      bpy.ops.object.modifier_apply(modifier="Weights_Transfer")
  ```
- **Evaluate mesh without mutating the object:**
  ```python
  dg = bpy.context.evaluated_depsgraph_get()
  eo = ob.evaluated_get(dg)
  tmp = eo.to_mesh()
  # ... read tmp.vertices / tmp.polygons ...
  eo.to_mesh_clear()
  ```
- **Watertight 3D `SM_ClipVol_*` Recipe (Blender 5.2 → UE 5.9 `ClipWithMesh`):**
  - Duplicate covered body-shell region (pulled `3–5 cm` inside open cuffs/waist rims) → `SOLIDIFY` (`thickness = 0.008..0.011 m`, `offset = 0.0` for `±0.8–1.1 cm` envelope) → `REMESH` (`mode = 'VOXEL'`, clean watertight manifold) → `DECIMATE` (`decimate_type = 'COLLAPSE'`, preserving manifold topology to `3.4K–5.1K` tris).
  - Verify via BMesh BEFORE FBX export: **`0` boundary edges (`sum(1 for e in bm.edges if e.is_boundary) == 0`) and `0` non-manifold edges (`sum(1 for e in bm.edges if not e.is_manifold) == 0`)**.
- **Shape-key authoring pitfall & Shape-Key-Safe Edit-Mode `bmesh` Rule:** `ob.shape_key_add(...)` and `modifier_apply_as_shapekey(...)` initialize `.value = 1.0`; always set `.value = 0.0` right afterward. **NEVER** run `bm.from_mesh(me)` → `bm.to_mesh(me)` on meshes that carry shape keys (`Fit_UnderRobe`, `Fit_OverTorso`, `Fit_UnderBoot`, `Fit_UnderHat`) — it silently zeroes/destroys shape keys! Always perform topology/cut-loop edits in Edit Mode via `bmesh.from_edit_mesh(me)` + `bmesh.update_edit_mesh(me)` with `ob.active_shape_key_index = 0` so all shape keys, UVs, weights, and `Color` interpolate natively (`0.00 mm` drift verified afterward).
- **Weight cleanup order:** `vertex_group_clean(..., keep_single=True)` → `vertex_group_limit_total(limit=4)` → `vertex_group_normalize_all(lock_active=False)` → delete completely unused vertex groups.
- **`bm.verts.index_update()` after `verts.new()` / `bm.copy()`:** Newly created or copied `BMVert` elements have `v.index == -1` until `bm.verts.index_update()` is called (`ensure_lookup_table()` alone does NOT populate `.index`).
- **`BVHTree.FromBMesh` vs. `bmesh.ops.triangulate` diagonal parity:** `BVHTree.FromBMesh(bm)` splits quads using fixed `0-1-2 / 0-2-3` diagonals, whereas `bmesh.ops.triangulate(bm)` defaults to `BEAUTY` splits (`1-3`). Build `BVHTree.FromBMesh(bm, epsilon=1e-5)` directly on the raw quad BMesh so it matches `check_mesh_tri_overlap` bit-for-bit.
- **Chord-sagitta relief in narrow limb corridors (`subdivide_edges` > `poke` — limbs ONLY):** For isolated limb pinches, bisect ONLY the longest pinched edge (`bmesh.ops.subdivide_edges(..., cuts=1, use_grid_fill=False)`), triangulate resulting 5-gons (`ngons = 0`), and place the midpoint at the raycast corridor center (`4×` sagitta reduction). **NEVER** apply `subdivide_edges` inside an automated loop on clean quad waistbands/cuffs.
- **A-Pose trunk raycast direction & `|X| < 0.24 m` filter:** Always cast trunk/waist rays **OUTWARD from the inner spine axis `(0, -0.015, z)` with `max_dist <= 0.23 m`**, and filter waist/trunk checks by **`abs(p.x) < 0.24`** so outstretched A-Pose forearms (`|X| ≈ 38–42 cm`) are never hit.
- **Relative texture path preservation (avoid magenta skin):** Never open a backup `.blend` stored in `scratch/` and `save_as_mainfile` back into `RawAssets/03_Outfits/<SetName>/source/` — relative paths break and turn MetaHuman skin magenta. Keep staging copies in the **same directory** or pull meshes cleanly via `bpy.data.libraries.load`.
- **True-quad wireframe rendering (L9):** Use a duplicate mesh with a **`WIREFRAME` modifier (`use_replace=False, material_offset=1`)** over matte Grey Clay + AO Cavity (`ShaderNodeWireframe` draws triangulated diagonals).
- **Clear mesh selections before saving:** Set `v.select = e.select = f.select = False` before `bm.to_mesh()`.
- **180° hairpin fold-backs beat BOTH BVH `same_island_SI` and `e.is_contiguous`:** Always snapshot `orig_co`/`orig_z` before boundary edits, zip pinched `< 2.5 mm` 4-vert slits with `bmesh.ops.pointmerge`, and enforce `detect_folded_back_faces(garment)["folded_back_count"] == 0`.
- **Headless CLI & Windows PowerShell 5.1:** Always pass `--python-exit-code 1` to headless Blender. After headless saves to a `.blend` open in GUI, remind the user to use **`File → Revert`**. In PowerShell 5.1, use `;` (not `&&`/`||`), and avoid complex nested `-c` strings — write helper scripts in `scratch/`.
- **Blender 5.2 embedded Python lacks `PIL/Pillow`:** Keep Blender headless scripts pure `bpy`/`numpy`, and run Pillow contact-sheet stitchers via `Pipeline\.venv\Scripts\python.exe`.
- **Descending `smoothstep(edge0, edge1, x)` bug guard:** Never clamp the denominator with `max(edge1 - edge0, 1e-6)` — it breaks descending ramps where `edge0 > edge1`!
- **Non-destructive temporary material overrides (NEVER `materials.clear()`):** Assign temporary clay/debug materials to `bpy.context.view_layer.material_override` and reset to `None` in `finally:` — calling `obj.data.materials.clear()` permanently resets every polygon's `material_index` to `0`.
- **Cycles GPU backend matching (`HIP` on AMD RX GPUs):** Iterate `("OPTIX", "CUDA", "HIP", "ONEAPI")` and select the first backend with matching devices (`~10.6s` on `HIP` vs `~256s` CPU fallback for 2K PBR bakes).
- **Mandatory `bm.normal_update()` before `BVHTree.FromBMesh`:** Freshly built temporary `BMesh` copies have zero-length `(0,0,0)` normals until `bm.normal_update()` is called.
- **Never push folded cloth cuffs along raw `v.normal`:** Compute radial relief perpendicular to the local limb bone segment (`p - closest_point_on_bone`).
- **Slanted A-Pose forearm boundary loops:** Select cuff boundary loops by edge-connectedness + mean `|X|` (never a hard `|X|` cutoff), and call `bmesh.ops.recalc_face_normals` after `bmesh.ops.extrude_edge_only`.

---

## 3. Unreal Engine 5.9 Skeletal Clothing Export & Python Rules

- **Scene units:** Metric, scale `1.0` (meters).
- **FBX Exporter settings (`0.01`-scale `Outfit_Template_{M,F}.blend` / `{male,female}_mh_base.blend` `root` rig — 92 Blender / 93 UE5 bones):**
  - `apply_unit_scale = True`
  - `apply_scale_options = 'FBX_SCALE_NONE'` *(CRITICAL for `0.01`-scale UE5 `*_mh_base` rigs! Use `'FBX_SCALE_UNITS'` ONLY for `1.0`-scale static meshes / non-Murim armatures.)*
  - `axis_forward = '-Z'`, `axis_up = 'Y'`
  - `mesh_smooth_type = 'FACE'` *(avoids UE "no smoothing groups" warning)*
  - `use_mesh_modifiers = True`, `use_triangles = True`, `use_tspace = True`
  - `add_leaf_bones = False`
  - `use_armature_deform_only = False` *(CRITICAL so all 92 UE5 bones export without stripping hierarchy/IK bones)*
  - `primary_bone_axis = 'Y'`, `secondary_bone_axis = 'X'`
  - `armature_nodetype = 'NULL'`, `bake_anim = False`
- **Export paths (`MutableSample`):**
  - Garments: `RawAssets/03_Outfits/<SetName>/exports/SK_<M|F>_<Slot>_<SetName>.fbx` (garment mesh + `root` armature ONLY — NEVER include base body or `MH_SK_*` grooms; `use_selection=True`).
  - 3D Clip Volumes: `RawAssets/03_Outfits/<SetName>/exports/ClipVolumes/SM_ClipVol_<SetName>_Under<Slot>_<M|F>.fbx` (static mesh, no armature).
- **Normal & ORM maps:** UE5 expects **DirectX `-Y`** Normal maps (`TC_Normalmap`, `sRGB = False`). `ORM` maps (`R=AO, G=Roughness, B=Metallic`) import as **`TC_Masks` / Linear (`sRGB = False`)**. Never set `NoMipmaps` or `NeverStream` on character textures! Enable **`Two Sided = True`** on single-shell open robes/skirts.
- **Morph targets vs. Mutable `Mesh Reshape`:** Do **NOT** bake body morphs (`BodySkinny`, `BodyHeroic`, `BodyFat`, `BodyBulky`, `BodyMuscleDef`) onto garments — UE 5.9 Mutable `Mesh Reshape` deforms neutral A-Pose garments directly from `SK_*_MH_Body`. Export garment shape keys **ONLY** for modular tucking/layering (`Fit_UnderRobe`, `Fit_UnderTunic`, `Fit_UnderBoot`, `Fit_OverTorso`, `Fit_UnderHat`), initialized to `0.0`.
- **UE 5.9 Python `Rotator` Gotcha:** `unreal.Rotator(a, b, c)` positional args are **`(roll, pitch, yaw)`** (NOT `(pitch, yaw, roll)`!). Always pass explicit keyword args: `unreal.Rotator(roll=0.0, pitch=0.0, yaw=75.0)`.
