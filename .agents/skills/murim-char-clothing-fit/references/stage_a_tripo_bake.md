# Gold-Standard Stage-A Clean Raw Asset & 4K→2K Adaptive Cage Bake (`Adım 1A → 1B → 2 → 3 → 4`)

Set-agnostic raw-space asset preparation pipeline executed **strictly BEFORE MetaHuman fitting (`0.000 mm` drift)** in `MutableSample`.
*(For Stage B MetaHuman fitting see [stage_b_fitting_recipes.md](./stage_b_fitting_recipes.md); for concept sheets see [outfit_concept_generation.md](./outfit_concept_generation.md).)*

> **Mandatory Controls:** Always get **explicit user approval before every credit-spending Tripo MCP call**, never log signed URLs/grants/keys, and **NEVER skip a 1:1 visual inspection (`read_file`)** between steps!

---

## Step 1A — Clean Open High-Poly (`0` Credits)

1. **glTF `QUATERNION` Alignment Guard:** `.glb` imports parented to an empty with `rotation_mode = 'QUATERNION'` (mutating `rotation_euler.z` silently fails!). Always unparent (`mw = hp.matrix_world.copy(); hp.parent = None; hp.matrix_world = mw`), set `hp.rotation_mode = 'XYZ'`, apply rot/scale.
2. **Open Caps, Strip Buried Linings & Pre-UV Single-Shell Split (BEFORE Smart UV & Texture):**
   - Remove closed waist/ankle/neck/wrist caps on `source/raw/<Set>_<Slot>_highpoly.glb` and run **1:1 Interior X-Ray + Cutaway + Face Orientation** visual inspection (`read_file`) to confirm zero buried Tripo inner linings or interior confetti.
   - **Chaos Cloth Loose Regions → Full `Single-Shell` + Pre-UV Anti-Fold Hygiene BEFORE UV:** On ANY loose cloth region eligible for UE 5.9 Chaos Cloth (**long robe skirts, wide Wuxia sleeves `WideSleeves`, capes/shawls, hanging aprons/sashes**):
     - Strip the **ENTIRE** solidified inner lining wall & folded edge thickness BEFORE Step 2 Smart UV (`inward/outward <= 0.35`; UE5 uses `Two Sided = True`).
     - **ZERO 3-Layer Z-Folds / Hollow Pocket Creases (`> 135°`):** Flatten or cut/re-bridge folded-over multi-layer pockets/pleats BEFORE UV unwrap — otherwise Chaos Cloth + 700v QEM proxy welding crushes them into jagged crumples.
     - **ZERO Hem-Tip Sliver Triangles (`height/base < 0.14`) & Clean Horizontal Waistline Cut Loop:** Clean needle-thin slivers along jagged slit tips BEFORE UV unwrap (prevents QEM proxy barycentric extrapolation spikes on morphs), ensure a smooth horizontal edge loop directly below the garment's belt/sash/waistband (`spine_01..spine_02` band, NEVER below pelvis) for `*_Cloth`, and keep natural A-line hip/thigh flare clearance (`>= 1.5–2.0 cm`).
   - **Non-Cloth Rigid/Fitted Openings → Proportion Cut + Short Rim BEFORE UV:** Any **length-limit cut** (boot shaft past `calf_l - 8 cm`, gauntlet past `lowerarm_l`, robe hem `< 12 cm` off ground) MUST be cut on **HP + LP together** BEFORE Step 2 Smart UV. Apply **`3–5 mm` inward Rim + `1–2 cm` short inner wall** ONLY on non-cloth openings (boot cuffs, glove/bracer cuffs, pant waistbands, fitted collars, hood openings — NEVER on Chaos Cloth skirts/wide sleeves!).

---

## Step 1B — Empirically Calibrated All-Quad Remesh & Pre-UV Hygiene

1. **Continuous HP-Area Dynamic Budget + Single Mix-and-Match Hard Slot Caps:**
   ```python
   from murim_auto_tailor.qa_topology import compute_tripo_remesh_face_limit
   face_limit = compute_tripo_remesh_face_limit(slot, cap_trash_ratio, complexity="detailed", hp_obj=hp_open_obj)
   ```
   - **Hard Mix-and-Match Slot Caps:** `Torso / Robe <= 16,500` (floor `6,500`), `Legs <= 8,500` (floor `5,500`), `Head <= 4,500`, `Feet <= 3,500`, `Hands <= 2,500` (`FULL_SET_TRI_BUDGET = 35,500`), continuous Stage B density guard `<= 8,200 tris/m²`, target `~7,300 tris/m²` (delivery ratio `0.96` Torso / `0.82` Legs).
2. **Raw Remesh Hole Gate & 0-Credit Watertight QuadriFlow Fallback (BEFORE Cap Cut):** Run `audit_raw_remesh_holes_and_islands(raw_obj)`. If Tripo ripped wide holes (`large_hole_count > 0` [`> 3.0 cm`] or `interior_hole_count > 2` or `p95/p05 > 25.0`), switch directly to the **`0`-credit watertight Voxel (`~5 mm`) → `clean_manifold_shell` → Blender `QuadriFlow` → planar cuff `bisect_plane` → guarded HP shrinkwrap** path (`~99%` uniform quads, `0` holes).
3. **Post-Cap-Cut Surgical Cleanup:**
   - Open caps cleanly (`bmesh.ops.bisect_plane` or cap flood-fill; protect outer back-collar faces on `Torso`).
   - **Keep largest connected component immediately after cap cut** (eliminates detached cap scraps).
   - Strip hidden double-walled rim linings (and strip FULL inner wall on Chaos Cloth zones to Single-Shell `inward/outward <= 0.35`).
   - Peel dangling boundary teeth (`bnd_e >= 3`), collapse rim spiral poles, zip pinched `< 2.5 mm` 4-vert slits via `bmesh.ops.pointmerge`, and relax isolated `>= 139.5°` creases (`folded_back = 0`).
4. **Mandatory Universal Pre-UV Audit & Repair Gate (BEFORE spending UV credits):**
   - Run `murim_auto_tailor.stage_a_preuv_repair.repair_preuv_shading_and_topology(lp, hp)` (clears frozen Tripo `.fbx` custom split normals & `sharp_edge` marks, prunes micro-scraps, repairs bowties/webbing bridges/concave darts/needle slivers, replaces stale Tripo retopo UV/materials with `Mat_Step1B_NeutralClay`).
   - Run `murim_auto_tailor.stage_a_preuv_audit_gate.run_universal_preuv_gate(lp_obj, hp_obj, out_dir, prefix, bake_res=2048, run_dryrun_bake=True, render_sheets=True)`:
     - Assert `has_custom_normals = False`, `sharp_edges = 0`, `self_intersection_count = 0`, `razor_edge_count = 0`, `concave_quad_count = 0`, `non_manifold_vert_count = 0`, `webbing_bridge_handle_count = 0`, `universal_hotspot_count = 0`, `folded_back = 0`, `island_count = 1`.
     - Zero-credit 2K Cycles Normal Bake Dry-Run (~5 s) catches early cage/ray-miss issues BEFORE UV credits.
     - Inspect all 5 visual sheets 1:1 via `read_file` (6-Hotspot Auto-Zoom `HP | LP`, 12-Panel 360° + 4× 45° Top-Down Isometric Studio Solid, 6-Panel True Wireframe incl. Bottom `-Z`, 6-Panel Calibrated Medium-Gray MatCap).

---

## Step 2 — Quad-Preserving Tripo Smart UV

1. **Upload Native `.fbx` (NEVER `.glb`!):** Uploading `.glb` permanently triangulates all quads. Export clean open LP as `.fbx` (`axis_forward='-Z', axis_up='Y', apply_scale_options='FBX_SCALE_ALL'`, assert `0.00000 mm` round-trip drift) → `tripo_create_model_upload_grant(format="fbx")` + HTTP PUT → `tripo_import_model(skip_normalization=true, use_original_uv=false)` → `tripo_uv_unwrap` → download native quad `.fbx` from `tripo_get_model_asset` (`0` extra export credits).
2. **Mandatory Automated + 1:1 Visual UV Gate:**
   - Exact vertex/face/quad count preserved (`>= 99%` quads) and **`drift_vs_lp_clean = 0.00000 mm`**.
   - `coverage >= 62%` (AAA cloth benchmark `65–75%`), `overlap <= 0.1%`, `flipped = 0`, `zero_area = 0`, `OOB = 0`, `td_p95_p05 <= 2.5x`, `detect_local_uv_smear_anomalies = PASS`.
   - Visual (`read_file`): **1:1 UV Checker + Island Layout Sheet**.

---

## Step 3 — Tripo 4K `detailed` + `delight=true` Texture + PBR

1. **Zero-Credit Pre-Upload Plate Verification:** Verify 4-view plates obey Tripo side-camera law (`left <-`, `right ->`, `height_drift <= 3%`, `border_white >= 99%`) via `read_file` BEFORE uploading.
2. **Generate 4K Delight Texture + PBR:** Upload all 4 PNGs via `tripo_create_image_upload_grant` → `tripo_texture_model(source_model_id=<uv_model_id>, texture_quality="detailed", delight=true, texture_alignment="geometry", images={"front": ..., "left": ..., "right": ..., "back": ...})` → `tripo_generate_pbr(source_model_id=<tex_model_id>)` → download native `.fbx` via `tripo_get_model_asset`.
3. **Mandatory Automated + 1:1 Visual Delight/PBR Gate:**
   - Assert exact `0.00000 mm` drift, exact quad count, exact UV preservation, and **all 4 packed maps are `4096×4096`** (`BC`, `Roughness`, `Metallic`, `Normal`).
   - Directional Delight Uniformity: Front/Back, Left/Right, Upper/Lower luma diff `< 3 sRGB`, `0%` crushed shadows (`< 25`) and `0%` clipped highlights (`> 220`).
   - Visual (`read_file`): 4-Angle PBR + Unlit Emission BaseColor, 4× 1:1 Macro Close-Ups, and 4K Raw Maps with Cyan UV Island Boundaries.

---

## Step 4 — Permanent Adaptive Custom Cage 4K→2K Cycles Bake (`0` Credits)

1. **Use `murim_auto_tailor.stage_a_adaptive_bake` — NEVER ad-hoc fixed-extrusion scripts or Tripo's raw 0-padding normal:**
   ```python
   from murim_auto_tailor.stage_a_adaptive_bake import bake_stage_a_adaptive
   res = bake_stage_a_adaptive(
       lp_obj, hp_obj, out_dir, tex_prefix,
       preset="fabric", bake_res=4096, final_res=2048,
       normal_samples=16, ao_samples=64, micro_detail_strength=0.55,
       auto_repair_blindspots=False,      # STRICT DEFAULT: detect-only + yellow overlay PNG!
       auto_repair_chroma_outliers=False, # STRICT DEFAULT: detect-only + magenta overlay PNG!
   )
   ```
   - **Slot Resolution Policy:** Hero slots (`Torso`, `Legs`, `Head`) bake **`4K → 2K` SSAA**; compact mirrored slots (`Hands`, optionally `Feet`) bake **`2K → 1K`** or **`4K → 2K` SSAA** (keeping cross-slot texel density `<= 3.5×`).
2. **Reverse-Envelope Adaptive Custom Cage (`stage_a_cage.py`):** `verify_hp_lp_alignment` (`median_mm <= 5.0 mm`), `repair_zero_area_uv_faces` (`zero_uv_faces = 0`), normal-filtered HP envelope projection (`SI = 0`, `max_ray_distance = 0.035 m`).
3. **4K GPU Bake + Feathered Backface Re-Bake + Gutter Re-Dilation + RNM + DirectX `-Y` + SSOT `ORM` + `4K → 2K` SSAA:** Cycles HIP GPU bakes 4K float `HP → LP` Tangent Normal + AO, rescues `B < 0.60` backface misses, dilates gutters cleanly, runs detection-first Oklab weave blind-spot & chroma-outlier audits, blends RNM micro-weave (`strength = 0.55`), flips `G = 1 - G` (DirectX `-Y`), packs Linear `ORM`, and Lanczos-downscales `4K → 2K` with unit-normal re-normalization.
4. **Mandatory 5 Hardened Bake & SSOT QA Gates + 1:1 Visual Sign-Off (ALL MUST PASS before Stage B):**
   1. `audit_raw_normal_bake_misses` *(pre-fallback raw 4K)*: **`ray_miss = 0`, `backface_hit = 0`**
   2. `audit_normal_map_bake_quality`: `cliffs_85 <= 0.14%`, `steep_b <= 0.50%`
   3. `audit_uv_seam_and_padding_health`: `gutter_bad <= 0.35%`, `seam_spike <= 3.5%`, `world_seam_gt40 <= 10.0%`
   4. `audit_normal_map_coverage_and_dead_zones`: `dead_flat <= 12.0%`, `patch_cliff <= 0.35%`
   5. PBR sanity audit (`PASS`, `0` errors, `0` warnings) + 3-ch RGB dye mask via `Pipeline/scripts/blender/generate_dye_tintmask.py`.
   - Deploy final 2K maps to `RawAssets/03_Outfits/<SetName>/textures/T_<Set>_<Slot>_<BC|N|ORM|TintMask>.png` and save `RawAssets/03_Outfits/<SetName>/source/bake/<Set>_<Slot>_baked.blend`.
