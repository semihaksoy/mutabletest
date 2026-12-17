# Gold-Standard Stage-A Clean Raw Asset & 4K→2K Adaptive Cage Bake (`Adım 1A → 1B → 2 → 3 → 4`)

Set-agnostic raw-space asset preparation pipeline executed **strictly BEFORE MetaHuman fitting (`0.000 mm` drift)** in `MutableSample`.
*(For Stage B MetaHuman fitting see [stage_b_fitting_recipes.md](./stage_b_fitting_recipes.md); for concept sheets see [outfit_concept_generation.md](./outfit_concept_generation.md).)*

> **Mandatory Controls:** Always get **explicit user approval before every credit-spending Tripo MCP call**, never log signed URLs/grants/keys, and **NEVER rubber-stamp a green automated `PASS` without an adversarial 1:1 visual critique (`read_file`)** comparing `Raw / HP` vs. `Processed LP` across every panel!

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
   - **Hard Mix-and-Match Slot Caps:** `Torso / Robe <= 16,500` (floor `6,500`), `Legs <= 8,500` (floor `5,500`), `Head <= 4,500`, `Feet <= 3,500`, `Hands <= 2,500` (`FULL_SET_TRI_BUDGET = 35,500`), continuous Stage B density guard `<= 8,200 tris/m²`, target `~7,300 tris/m²` (Tripo HD v3.5 delivery ratio **`0.98`** across cloth slots; always pass measured `cap_trash_ratio` = inner-lining + cap area fraction so `face_limit` is deterministic with zero manual guessing).
   - **Thin Micro-Appendage Budget Rule (`diameter < 1.5 cm` — Cords, Beads, Tassels, Thin Straps):** NEVER inflate the whole garment's Tripo remesh `face_limit` trying to resolve `< 1.5 cm` cords or beads (isotropic remeshing wastes thousands of quads on flat cloth while still leaving cords 4-sided/squashed). Keep the main garment at its exact deterministic budget and reconstruct thin cords, beads, and flared bell tassels in Blender during Step 1B (`0` credits) as clean **8-sided pure-quad cylindrical geometry** (`4 → 6 → 8` pure-quad transition or clean closed tubes, `+250–500` tris) matching the HP centerline & bead silhouette 1:1.
2. **Raw Remesh Hole Gate & 0-Credit Watertight QuadriFlow Fallback (BEFORE Cap Cut):** Run `audit_raw_remesh_holes_and_islands(raw_obj)`. If Tripo ripped wide holes (`large_hole_count > 0` [`> 3.0 cm`] or `interior_hole_count > 2` or `p95/p05 > 25.0`), switch directly to the **`0`-credit watertight Voxel (`~5 mm`) → `clean_manifold_shell` → Blender `QuadriFlow` → planar cuff `bisect_plane` → guarded HP shrinkwrap** path (`~99%` uniform quads, `0` holes).
3. **Post-Cap-Cut Surgical Cleanup:**
   - Open caps cleanly (`bmesh.ops.bisect_plane` or cap flood-fill; protect outer back-collar faces on `Torso`).
   - **Keep largest connected component immediately after cap cut** (eliminates detached cap scraps).
   - Strip buried double-walled inner linings cleanly: on hollow watertight HD v3.5 shells (`boundary_edges = 0`), NEVER use per-face inward-normal raycasts (they punch holes in exterior folds/pockets). Strip ONLY the **single largest connected enclosed-tube interior patch** (12 horizontal compass rays hitting surrounding walls within the safe Z rim band), cleanly seal any interior-connected side-pocket slits with all-quad fills, and assert exact expected open rim loops (e.g., Waist + 2 Cuffs = 3 loops). On Chaos Cloth zones, strip the FULL inner wall to Single-Shell (`inward/outward <= 0.35`).
   - **AAA LP Micro-Detail Contract (Pockets, Belt Loops & Hanging Cords/Tassels):**
     - *Side Pockets & Belt Loops (`Baked-In`, ZERO Hollow Tunnels/Slits):* Delete `< 3 mm` hollow tunnels behind belt loops and open/pinched side-pocket slits on the LP, sealing the outer shell with an **Edge-Flow-Preserving Patch** (see below) + outside-in HP projection so Step 4 `4K→2K` Normal + AO Bake transfers crisp 3D relief cleanly from the untouched HP without animation tear or LOD crumble.
     - *Hanging Cords, Ties, Bows & Tassels (Full Detachment — ZERO Half-Fused Bridges or Spaghetti):* Strip `~1 mm` frayed tassel fingers and cloth-fused webbing bridges on LP. **NEVER leave a hanging cord, strap, tie, or bow loop half-fused to the cloth or welded to an adjacent loop** (e.g., upper half merged into fabric and lower half floating in air, or bow loop fused onto a hanging cord). Detach EVERY hanging cord/tie/bow loop cleanly along its **entire** length from knot to tip as a closed rounded quad tube (`~4–6 mm` clear of cloth), seal the cloth behind it with an edge-flow-preserving quad patch, and verify **exact expected topological `genus`** (e.g., shorts with 2 bow loops = exact `genus = 2.0`, zero stray bridge handles!) plus **`3/4 Left` & `3/4 Right` oblique close-ups** proving clean air separation from both sides.
   - **Edge-Flow-Preserving Patch Replacement (`M × N` Rectangular Closure + `3-to-1` Step-Down Coons Fill):**
     - NEVER cut spherical/irregular zigzag holes and rely on raw `fill_grid(offset=0)` (produces diagonal/rotated patches, extra poles, and pinched micro-squares).
     - After deleting defect seed faces, iteratively absorb concave staircase teeth (`>= 2` edges on hole boundary) into a clean 4-sided quad-grid opening, split at the 4 `deg >= 4` corners, and fill using exact bilinear Coons interpolation (when opposite sides match) or centered **`3-to-1` pure-quad step-down rows** (when opposite sides differ by `2k`), followed by tangential fairing + outside-in HP projection — keeping horizontal/vertical edge flow straight across **EVERY** patched zone (waistbands, side pockets, cloth behind cords).
   - Peel dangling boundary teeth (`bnd_e >= 3`), collapse rim spiral poles, zip pinched `< 2.5 mm` 4-vert slits via `bmesh.ops.pointmerge`, and relax isolated `>= 139.5°` creases (`folded_back = 0`).
4. **Mandatory Universal Pre-UV Audit, Independent Self-Critique & Post-Edit Regression Gate (BEFORE Reporting "Done" or Spending UV Credits):**
   - Run `murim_auto_tailor.stage_a_preuv_repair.repair_preuv_shading_and_topology(lp, hp)` (clears frozen Tripo `.fbx` custom split normals & `sharp_edge` marks, prunes micro-scraps, repairs bowties/webbing bridges/concave darts/needle slivers, replaces stale Tripo retopo UV/materials with `Mat_Step1B_NeutralClay`).
   - **Raw-vs-Repaired Anti-Regression Guard (MANDATORY):** Always compare `raw_tripo` (custom normals cleared) vs. repaired `LP` on quad purity (`quad_pct`), fine appendages (drawstrings, tassels, knots, belt loops, straps), and MatCap shading. If aggressive global repair crushes fine geometry, drops `quad_pct` notably (`> 1.5%`), or introduces shading scars/spikes, **ROLL BACK** to the clean minimally-stripped `raw_tripo` mesh and apply targeted surgical edge-flow patches (`M × N` Coons + `3-to-1` step-down) ONLY to confirmed defect zones.
   - **4 Mandatory Pre-UV Topology Pinch & Distortion Detectors (`stage_a_preuv_qa.py` → Auto-Zoom):**
     1. `Pole Clustering + Micro-Crumple`: `>= 3` non-4-valence poles (`valence != 4`) within a 2-ring AND local face area `< 18%` of neighbor median.
     2. `Sliver / Distortion Quad`: `max_edge / min_edge > 5.5`, min internal angle `< 18°`, max internal angle `> 145°`, or non-planar quad warp `> 28°`.
     3. `LP-vs-HP Fake Shading Crease`: LP edge dihedral `> 60°` where HP surface normal spread at the same point is smooth (`< 25°`, delta `> 40°`).
     4. `Fused Webbing / Spaghetti`: `>= 3` poles in 2-ring combined with `dot(n_LP, n_HP) < 0.70`, `dist_to_HP > 3 mm`, or non-manifold vertices.
   - Run `murim_auto_tailor.stage_a_preuv_audit_gate.run_universal_preuv_gate(lp_obj, hp_obj, out_dir, prefix, bake_res=2048, run_dryrun_bake=True, render_sheets=True)`:
     - Assert `has_custom_normals = False`, `sharp_edges = 0`, `self_intersection_count = 0`, `razor_edge_count = 0`, `concave_quad_count = 0`, `non_manifold_vert_count = 0`, `webbing_bridge_handle_count = 0`, `universal_hotspot_count = 0`, `folded_back = 0`, `island_count = 1`.
     - **Detect-Only Rim Inner-Wall Triage (`audit_rim_inner_wall_continuity` + Automatic Neon-Red Backface Sheet `rim_backface_audit`):** `run_universal_preuv_gate` automatically renders `{prefix}_preuv_rim_backface_audit.png` (`Front = neutral clay`, **`Backfacing = bright neon red`** — mirrors UE 5.9 one-sided backface culling honesty!) + True-Quad Wireframe looking inside every open rim, and reports `depth_mm` (`p95/p05`) + radial `rim_thickness_mm`. Keep non-cloth inner-wall perimeter edge count `1:1` with the outer rim (`1–2` depth rows only) and level wavy openings along the hem curve to uniform `12–25 mm` real-scale depth (`p95/p05 <= 2.0×`) rather than leaving uneven flat-Z cuts. NEVER auto-extrude, trim, or blindly edit an opening solely from `rim_inner_wall` metrics (asymmetric V-necks/slits can trigger false positives; narrow `< 12%` missing notches can slip past as false negatives). Whether `rim_inner_wall["pass"]` is `True` or `False`, you **MUST** inspect `rim_backface_audit` (`read_file`) — repair ONLY visually confirmed neon-red missing inner-wall arcs (before Step 2 UV) and leave visually healthy asymmetric necklines/drapes untouched.
     - Zero-credit 2K Cycles Normal Bake Dry-Run (~5 s) catches early cage/ray-miss issues BEFORE UV credits.
   - **Independent Self-Critique & Post-Edit Peak/Regression Gate (HARD STOP BEFORE REPORTING "DONE"):**
     - **NEVER** tell the user a cleanup/edit pass is "finished" or ask for Step 2 approval without FIRST running an independent, unprompted self-audit on the **exact final edited mesh** (re-run after EVERY edit, even a `1–2 mm` vertex nudge!):
       1. **Zero Ignored Scanner Warnings:** Visually inspect EVERY remaining high-severity cluster (`fused_webbing`, `pole_crumple`, `fake_crease`, `non_manifold`, `partial_missing_inner_wall`) — never rationalize away a top scanner flag from a single straight-on angle!
       2. **Oblique `3/4 Left` & `3/4 Right` Appendage + Top-Down/Bottom-Up Rim Inspection:** Always render and inspect (`read_file`) close-up `3/4 Left` and `3/4 Right` oblique views of EVERY hanging cord, bow loop, tie, strap, and knot junction (straight-on front views hide half-fused attachments!), **top-down/bottom-up oblique views looking inside EVERY open rim** (waistband, collar, cuffs — visually verifying 360° uniform `3–5 mm` rim + `1–2 cm` inner wall on non-cloth openings regardless of whether `rim_inner_wall` passed or failed), plus exact `genus` check.
       3. **True-Quad Wireframe Flow Audit:** Inspect non-triangulated True-Quad Wireframe close-ups of **EVERY** patched zone (`read_file`) verifying straight horizontal/vertical edge flow, zero diagonal rotated patches, and zero pinched micro-squares.
       4. **Post-Edit Peak / Bump (`Tepe Yapması`) & Garment Regression Check:** Re-run the full garment Pre-UV checks (`4-detector pinch scan` + `2K Cycles Normal Bake Dry-Run` + `6-panel calibrated Cycles AgX MatCap` + `FBX round-trip drift`) after the final edit and actively check for outward vertex peaks/bumps/pimples, grazing-angle Cycles shadow-terminator slashes, or any regression on previously clean areas. Fix every caught issue autonomously and re-verify BEFORE presenting to the user!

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
4. **Mandatory Post-Texture 4-View Occluded Blind-Spot Audit (HARD GATE BEFORE PASSING STEP 3):**
   - Straight-on `Front / Left / Right / Back` renders NEVER reveal textures occluded behind overlapping geometry. Immediately after Step 3 generates textures, you **MUST** explicitly inspect EVERY surface hidden from the 4 cardinal cameras:
     - **Behind hanging appendages:** cords, drawstrings, bow loops, collar beads, tassels, belt straps, sashes, and buckles.
     - **Behind & under limbs/sleeves:** armpits, inner sleeves, torso flanks behind resting arms, and under wide cuffs.
     - **Deep recesses & overlaps:** inner thighs/crotch, under crossover lapels/collars, inner waist/hem lips, and layered skirt gaps.
   - **Mandatory Inspection Protocol (`read_file`):**
     1. Render oblique/peeking close-up macros specifically angled *past* cords, straps, arms, and recesses (never rely only on flat 4-view turnarounds).
     2. Inspect the 2D `BaseColor` UV map (`RawMaps_CyanUV` + zoomed crops of occluded UV bands behind appendages/arms) to catch:
        - **2D projection overhang ghost specks** (e.g., bright cord/bead/sleeve pixels accidentally stamped onto the dark cloth directly behind them), and
        - **Blurred / low-detail blind-spot bands** or **ghost shadow silhouettes** where the 4 input cameras had no direct line of sight.
     3. Report every caught occluded defect honestly to the user and schedule surgical 4K BaseColor healing + blind-spot weave restoration (`0` credits) in Step 4 BEFORE `4K → 2K` SSAA downscale.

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
3. **4K GPU Bake + Feathered Backface Re-Bake + Gutter Re-Dilation + RNM + DirectX `-Y` + SSOT `ORM` + `4K → 2K` SSAA:** Cycles HIP GPU bakes 4K float `HP → LP` Tangent Normal + AO, rescues `B < 0.60` backface misses, dilates gutters cleanly, runs detection-first Oklab weave blind-spot & chroma-outlier audits (always inspect both yellow/magenta overlays 1:1 via `read_file` to protect intentional trims/ropes before healing plain-cloth blind-spots & any Step 3 occluded projection specks at 4K!), blends RNM micro-weave (`strength = 0.55`), flips `G = 1 - G` (DirectX `-Y`), packs Linear `ORM`, and Lanczos-downscales `4K → 2K` with unit-normal re-normalization.
4. **Mandatory 5 Hardened Bake & SSOT QA Gates + 1:1 Visual Sign-Off (ALL MUST PASS before Stage B):**
   1. `audit_raw_normal_bake_misses` *(pre-fallback raw 4K)*: **`ray_miss = 0`, `backface_hit = 0`**
   2. `audit_normal_map_bake_quality`: `cliffs_85 <= 0.14%`, `steep_b <= 0.50%`
   3. `audit_uv_seam_and_padding_health`: `gutter_bad <= 0.35%`, `seam_spike <= 3.5%`, `world_seam_gt40 <= 10.0%`
   4. `audit_normal_map_coverage_and_dead_zones`: `dead_flat <= 12.0%`, `patch_cliff <= 0.35%`
   5. PBR sanity audit (`PASS`, `0` errors, `0` warnings) + 3-ch RGB dye mask via `Pipeline/scripts/blender/generate_dye_tintmask.py` (visually inspect `TintMask` via `read_file`; switch to `--mode material-id` if `auto` speckles low-saturation cloth!) + 1:1 healed-zone 2K macro & Clay+Normal verification.
   - Deploy final 2K maps to `RawAssets/03_Outfits/<SetName>/textures/T_<Set>_<Slot>_<BC|N|ORM|TintMask>.png` and save `RawAssets/03_Outfits/<SetName>/source/bake/<Set>_<Slot>_baked.blend`.
