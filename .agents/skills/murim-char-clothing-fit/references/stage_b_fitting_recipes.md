# Stage-B MetaHuman Fitting, Slot Anatomy & Anti-Regression Tailoring Recipes (`MutableSample`)

Set-agnostic Stage-B tailoring, skinning, Male→Female transfer, and anti-regression recipes distilled from **Blender 5.2 LTS → UE 5.9 Mutable** runs (`Legs`, `Feet`, `Torso`, `Hands`, `Head`).
*(For Stage-A raw prep & 4K→2K bake see [stage_a_tripo_bake.md](./stage_a_tripo_bake.md); for UE 5.9 Mutable 3D `ClipWithMesh` layering see [ue5_mutable_layering.md](./ue5_mutable_layering.md); for QA & LOD 0/1 Chaos Cloth gates see [qa_and_rig_gates.md](./qa_and_rig_gates.md).)*

---

## 1. Standalone (Body-First) Piece-by-Piece Order & Concept Pre-Check

1. **Independent Body-First Piece-by-Piece Order (STRICT):** Build, QA-verify, and get explicit visual user approval ONE slot at a time (recommended: `Feet` → `Legs` → `Torso` → `Hands` → `Head`, or `Legs` before `Feet`):
   - **Fit EVERY slot directly onto bare `SK_*_MH_Body` FIRST** (`PhysiqueFat = 0.5` Normal Base from read-only `RawAssets/02_Templates/{male,female}_mh_base.blend`) and verify standalone (`bootless_standalone_pants` at `Fit_UnderRobe = 0.0`, `gloveless_torso`, pantless `Torso`).
   - **NEVER balloon or conform an outer layer (`Torso`, `Feet`, `Hands`) outward around an inner layer!** Outer layers keep fixed Body-First silhouettes: tight `Feet`/`Hands` outer walls **`5–8 mm`** (`<= 10 mm` armor) with **`3–5 mm` Rim + `1–2 cm` short inner wall**, untucked `Torso` waist **`>= 14 mm`**, below-knee skirt & `WideSleeves` **`>= 15–18 mm`**.
   - **Inner layers adapt to locked outer layers:** Baggy `Legs` (`thigh P90 > 12 mm`) requires `Fit_UnderRobe <= 10 mm` at `value = 1.0`; `Legs` shins & `Torso` forearms get **`1.2 cm` horizontal cut-loops** so bone-attached `ClipMorphPlane` tucks/clips cleanly **`2–4 cm` (boot) / `2–3 cm` (glove) DEEP inside** cuffs (never flush!).
   - **Male → Female Transfer:** After Male set passes QA, run `Pipeline/scripts/blender/transfer_male_to_female.py` (`RawAssets/03_Outfits/<SetName>/source/<set_snake>_f.blend`), then build Female 3D `SM_ClipVol_*_F` volumes separately from `SK_Female_MH_Body`.
2. **Concept Art Audit Before Coding:** Check hem/skirt length (`>= 12 cm` off ground), armor coverage (outer half-shell plate + leather underside straps vs. 360° closed tube), and cuff junction style (bloused overhang vs. straight tucked).

---

## 2. Slot-Specific Anatomy & Fitting Recipes

### A. Trousers (`Legs`) — Pristine Silhouette, Centerline & Skinning
- **Smooth bone-anchored centerlines only:** Never track folded cloth via per-slice `np.median(Y)` (fold density jumps inject `±8 cm` horizontal zig-zag shelves). Track smoothly using MetaHuman skeleton anchors (`foot -> calf -> thigh -> pelvis -> spine_02`).
- **Keep inner trousers un-pinched & C1-smooth:** Use pure linear Z mapping and a single **C1 monotonic flare curve** (no piecewise knee-gather kink, no abrupt bell-pinch bands, and no hard `|X|` cutoffs).
- **Canonical taper band & deep-inside boot masking (`calf_l - 7..8 cm`, `3–5 cm` deep):** Finish bloused knee gathers at or above **`calf_l - 7..8 cm`** (`>= 41.5–42.5 cm` M / `>= 39.5–40.5 cm` F) into a `4–6 mm` shin tube so tall boots (`HARD MAX calf_l - 8 cm`) always seat below the gather. Place `UnderLegs` / `UnderFeet` 3D `SM_ClipVol_*` cutoffs **`3–5 cm` DEEP inside** open rims (never within `1–3 cm` of the rim!).
- **`Fit_UnderRobe` calibrated to locked Body-First `Torso`:** Fit `Legs` standalone (`value = 0.0`) first, then calibrate `Fit_UnderRobe` (`value = 1.0`) directly against the locked Body-First `Torso`.
- **Outward normals after `clean_garment_topology()`:** Verify radial outward normal dot `> 0` after cleanup and BEFORE skinning.
- **Lower-body-only skinning donor + L/R isolation + Crotch Cross-Leg Stretch Guard (`0` faces!):** Transfer `Legs` weights from a temporary copy of `SK_*_MH_Body` pruned to **lower-body bones ONLY** (`pelvis`, `spine_01..03`, `thigh_*`, `calf_*`, `foot_*`, `ball_*`), enforce **strict L/R isolation below crotch** (`x > +0.003` → zero `*_r`; `x < -0.003` → zero `*_l`), AND on low-crotch baggy pants (`Z < pelvis_z - 5 cm`) NEVER allow any polygon across `X ≈ 0` to have one corner `thigh_l > 0.35` and another `thigh_r > 0.35` (blend center crotch smoothly into `pelvis`).
- **Waistband Rim (`7–8 mm`, `min >= 3.5 mm`) & Spine Weight Parity:** Exposed upper waistband (`Z >= spine_02`) MUST stay **`7–8 mm` outer (`min >= 3.5 mm`)** with `3–4 mm` inward rim + `1–2 cm` inner wall AND match the underlying belly skin's dominant bone (`pelvis`/`spine_01..03`). Clamp ankle `Z <= 14 cm` `<= 9.0 mm`.
- **Scissor-crease guard:** Never run naive rest-normal outward push on 120° `back_knee`/`hip_front` creases; resolve via balanced joint weights.

### B. Boots (`Feet`) — Exact Yaw Alignment & Hidden-Foot Best Practice
- **Exact toe-out yaw parity:** MetaHuman right foot toes out (`BODY_FOOT_YAW ≈ -8.14°`). Turning the right toe outward toward `-X` requires **`ang = +target_yaw`** (NEVER `-yaw`!). Assert `|BOOT_YAW_DEG - BODY_FOOT_YAW_DEG| < 1.5°`.
- **Preserve sculpted toe-boxes (`Z < foot_l + 3% leg_h`) & Tight Rimmed Cuffs (`5–8 mm`):** Never shrinkwrap/bloat sculpted toes around hidden bare toes (`SM_ClipVol_*_UnderFeet_*` clips covered feet `3–5 cm` below cuff across LOD 0–3; paint bone-relative `VertexColor R = 0.0` below `foot_l + 3% leg_h` ramping smoothly to `1.0` at `foot_l + 13.5% leg_h` so `MeshReshape` never warps the shoe last). Keep boot top outer wall **`5–8 mm`** (`<= 10 mm` armor) with `3–5 mm` inward rim + `1–2 cm` short inner wall.

### C. Body-First `Torso` / Robes, Articulated Sleeves & `Hands` Entry Rims
- **Pure Body-First `Torso` / Robes:** Fit strictly to bare `SK_*_MH_Body` (untucked waist/hip **`>= 14 mm`**, below-knee skirt & `WideSleeves` **`>= 15–18 mm`**, Chaos Cloth A-line skirt **`+20 mm` radial-monotonic** with `0` SI; `TuckInPants` `3–5 mm`) — NEVER push the skirt outward with `bvh_legs`.
- **Anatomical Shoulder-Slope Seating (Clavicle→Acromion):** Apply smooth `-Z` trapezius→acromion drape above chest (`Z > spine_04`) so shoulder tops sit **`8–18 mm`** above bare skin (`shoulder_top_float <= 28 mm`) and collar frames neck cleanly below jaw.
- **Identity-Start C1 2-Bone Sleeve Warp + Oval Forearm Centering:** Anchor 2-bone elbow Bezier AT `C_core(0)` (`s = 0` = exact identity), parallel-transport cross-sections onto bare forearm skin centerline, center radially (`ecc < 5 mm`, `gap ≈ 7–11 mm`), taper upper-forearm fullness at `lowerarm + 6..7 cm` into a `4–6 mm` tube by `+8 cm`, perpendicular `bisect_plane` cuff at `forearm_len - 1.5..2.0 cm`, and clip sleeves `2–3 cm` DEEP inside `Hands` bracers.
- **Upper-Body Rigging & Single-Shell Chaos Cloth Robes (ZERO Double-Wall Cloth):** Transfer from an **upper-body-only donor excluding `hand_l/r`** (`extra_smooth_iters = 1`). Zero `neck_02` and cap `neck_01 <= 0.30` strictly in upper collar (`Z > neck_01.z + 2 cm`). Strip arm weights strictly on ribcage side wall below armpit crease (`Z < upperarm_l.z - 8 cm, |X| < shoulder_x`). For long Chaos Cloth robes, merge into ONE unified `Torso` outer shell, **strip the hidden solidified inner lining wall below the belt** (`inward/outward <= 0.35`, **Single-Shell + UE5 `Two Sided = True`**), and assign hanging skirt faces starting cleanly **right below the belt/sash/waistband (`spine_01..spine_02` band; NEVER below pelvis)** to **`M_<Set>_Torso_Cloth`** (`ue5_chaos_cloth = True`) with **`100% pelvis`** weights and bone-relative **`VertexColor R`** (`calf + 6.5% leg_h` → `1.0`, lower hem `foot + 32% leg_h` → `0.0`).
- **Modular `Hands` Canonical Band (`below lowerarm_l`) & Pure-Quad 5-Finger Gloves:** Short wrist (`hand_l/r + 1..3 cm`) OR Long bracer (`lowerarm + 8..10 cm`, HARD MAX below `lowerarm_l`). Fingers/thumb `2.3–3.7 mm`, forearm cuff `5–8 mm` (`<= 10 mm` armor) + `3–5 mm` rim + `1–2 cm` inner wall. For body-extracted 5-finger gloves, use `join_triangles` → `DECIMATE(UNSUBDIV, 2)` → selective pure-quad loop dissolve preserving `>= 9–10` sides/finger and all 15 joint rings.
- **Razor-Straight Planar Cuff Cuts (`bisect_plane`):** Snap verts within `2.5 mm` of `cut_p` → `bmesh.ops.bisect_plane(..., clear_inner=True)` → merge `< 3.5 mm` on cut ring → triangulate 5-gons.

### D. Single-Shell Forged Armor & Procedural PBR
- **Single-Shell + 45° Chamfered Bevel Rim:** Never keep hidden duplicate interior backing sheets behind rigid metal plates. Chamfer outer perimeter `~0.7 mm` inward and weld manifold 45° bevel walls cleanly onto underlying cloth. End rigid forearm plates `2–3 cm` before wrist joint.
- **Flush-Seated Ornaments:** Seat open bottom rims `-1.5 mm` flush via scalar radial raycast + harmonic interior solve.
- **Hybrid Helmet/Mask (`Head`):** Match concept hat-to-mask ratio, terminate rear cheeks cleanly in front of ears (`Y ≈ -2.5..-2.9 cm`), preserve under-helmet balaclava.
- **Leather, Metal & Neutral-Trim PBR Separation:** Drive matte leather grain in `Roughness` (`0.36–0.56`) and subtle `Bump` (`~0.12–0.15`). Brushed metal: `Metallic 0.93–0.96`, `Roughness 0.17–0.29`. Cluster neutral trims by Oklab chroma `C` + HSV saturation (`S < 0.30`).

---

## 3. Anti-Regression Tailoring Primitives

1. **Idempotent Single-Source Rebuild (No Patch Stacking):** Rebuild cleanly in one pass from untouched raw/Stage-A snapshots; overwrite `.blend` only when QA passes.
2. **3D Spatial-Kernel Double-Wall Clearance + Face-Center Chord Clearance:** Smooth paired double-wall displacements via 3D KDTree Gaussian kernel (`σ ≈ 1.8 cm`) across ALL vertices; lift ONLY outer wall if opposite-normal SI kisses; follow with face-center chord clearance (`signed_dist(poly_center) < 3.6–4.2 mm`).
3. **Smooth Cylindrical Envelope + Hard Upper Ceilings:** Project anchor bands (waistbands, cuffs) onto a smoothed cylindrical body envelope `r_body_smooth(z, θ) + offset` (prevents L6 dome blisters).
4. **Belt/Obi Stacking & Multi-Panel Skirt Shingles:** Seat tucked upper cloth behind outer belt via `max(r_skin + 12.4 mm, r_belt - 2.2 mm)`; stagger multi-panel skirts by `1.4–1.6 mm` per tier (Back outer, Sides middle, Front inner); freeze belt-tuck rows (`Z >= pelvis_z + 2 cm`) when slimming lower panels.
5. **Strictly Monotone Tuck Shape Keys (`Fit_UnderRobe` / `Fit_UnderTunic`):** Compress radially via `r_new = r_floor + (r - r_floor) * (1 - k * w)` (`k ≈ 0.55`), initialized to `value = 0.0`.
6. **Mask Creation Order & Metadata Parity:** Set BOTH `obj.murim_tailor.slot` and `obj["murim_slot"]`. Create reversible `QA_Hide_*` Blender preview masks **AFTER** `robust_weight_transfer()`, then author **3D Watertight `SM_ClipVol_*`** volumes for UE 5.9 LOD 0–3 `ClipWithMesh` masking.
