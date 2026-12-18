# AAA Clothing QA Gates (Stage 0 + L1–L13), Rig Deformation & LOD 0/1 Chaos Cloth (`MutableSample`)

Mandatory verification gates for every `MutableSample` modular garment before saving over the working `.blend` or presenting to the user.
*(Blender QA implemented in installed `murim_auto_tailor` addon; UE 5.9 runtime QA implemented in `Source/MutableSample/Audit/` and `Pipeline/scripts/ue5/`.)*

---

## 1. Mandatory Pre-Presentation Gate (Every Piece, Every Time)

Never rely on vertex-only `poke_verts` (long chords slice curved limbs while vertices sit outside; outward needle spikes have `0` body overlap) or shaded perspective renders alone. Before presenting **any** slot for user approval, run BOTH offline Blender QA AND live UE 5.9 PIE QA:

1. **Blender Static, Modular & Export Contract Standards:** `audit_garment_standards(obj, arm, [body], slot=...)` (incl. `me.validate()`, `Fit_* = 1.0` penetration test, 5-slot `audit_limb_cuff_concentricity` & `inward_limb_faces`) + `audit_modular_clothing_standard(garments, arm, [body], run_swap_tests=True)` (auto-style `Torso` sleeves, `Legs` `short/knee/full`, `Feet` `short/mid/tall`) + `audit_ue5_fbx_contract(fbx)` (`92` bones, `VertexColor R`, `Fit_* == 0.0`, `0` forbidden body morphs) + `audit_clip_volume_rim_margin(clipvol, garment)` (`watertight`, `>= 3.0 cm` rim inset; `>= 2.0 cm` for `Hands`).
2. **18-Camera Full-Sphere Neon Red (`run_full_sphere_neon_red_scan`):** True 3D `3.5 cm` flare-aware rim-inset covered-body Neon Red shading across all 5 slots (including folded inner hem/waistband walls up to `4` rings / `<= 3.8 cm` from open boundary, matching UE 5.9 `SM_ClipVol_*`; strict `pure_red_px == 0` across 16/16 views, isolated AA-only fringe `<= 3 px` logged as `aa_advisory_views`).
3. **Universal 5-Slot Penetration & Motion QA:** `audit_pose_set_penetration` & `run_aaa_rig_and_motion_qa` (Slot→Pose policy skips irrelevant slots and omits all-`SKIP` sheets, gates `Legs`/`Feet` `HighKick_110` & `DeepSquat` as **`HARD`**, uses covered-body `3 cm` inset Clownpass + neutral skin clay for textured strips, loads live `AS_Katana_Combo.fbx` exported from UE 5.9 via `Pipeline/scripts/ue5/export_qa_anims_to_fbx.py`, and enforces universal 5-slot **Body-Weight Parity**) + PBR/UV health (`0.0%` UV overlap).
4. **Orthographic X-Ray Silhouette & Air-Gap QA (`run_xray_silhouette_gap_qa`):** 2×2 TRUE ORTHOGRAPHIC X-Ray sheet (Front, 90° Side, Back, Slot Macro) with gap-heatmap (`<3 mm` magenta, `3–14 mm` cyan/green, `14–28 mm` yellow, `>28 mm` orange/red) + `2.5 cm` Z-slice & shoulder-top detector (`sudden_steps = []`, `air_pockets = []`, `lr_asymmetry = []`, `shoulder_top_float <= 28 mm`).
5. **Visual, Macro Junction & Bottom-Up Under-Cuff Self-Critique:** 6-panel sheet (plus style-aware `render_slot_clay_wireframe_qa`: short/knee `Legs` with `z_min > 0.30 m` automatically frame `hem_back_34`, `hem_front_wire`, `hem_bottom_up` instead of bare ankles) proving `3–5 cm` / `2–3 cm` deep-inside mask cutoffs leave ZERO bare-skin slivers.
6. **Live UE 5.9 PIE 4-LOD & Dynamic Cloth Gates (`Pipeline/scripts/ue5/`):**
   - `Pipeline\.venv\Scripts\python.exe Pipeline/scripts/ue5/run_mask_hole_anim_qa_gate.py --outfit <SetName>` (**48-scenario** Leave-One-Out + Animated Mask-Hole QA)
   - `Pipeline\.venv\Scripts\python.exe Pipeline/scripts/ue5/run_cpp_clothing_audit_ue5.py --outfit <SetName> --gender both [--cross-set <Partner>]` (Live playback `play_rate = 1.0` across Male & Female: 8 core scenarios with clean A-Pose `ForceClothNextUpdateTeleportAndReset`, `AuditLodAndMaterialParity` enforcing `0` cloth on `LOD >= 2` & `bAllowCPUAccess` on `LOD 0–1`, live **`ForcedLOD = 1`** Chaos Cloth `Run` + 16-frame flicker stress, LOD 0 `Flicker`, `SmoothWorldMotion` + `Recovery`, and `Cross-Set` mix-and-match; parsed strictly by Hub `8. Cloth & LOD QA` from `qa_cpp_clothing_*.json`). For the extended 21-scenario Tier 1–3 UE Automation suite (`MurimClothingAutomationTests.cpp`), target any outfit via `murim.AutomationTestOutfit <SetName>`.
   - **4-LOD Visual Verification (`LOD 0 | LOD 1 | LOD 2 | LOD 3`):** Confirm zero poke-through on clothed LOD 1–3 (`SM_ClipVol_*`), live billowing 700v Chaos Cloth Proxy on **BOTH `LOD 0` and `LOD 1`**, and clean skinned fallback on `LOD 2` & `LOD 3` across Run, CrouchWalk, and Titan Heavy (`0.95/0.95`).

---

## 2. Stage 0 + 12-Layer Static QA Matrix (`run_full_aaa_garment_qa`)

| Layer | Function / Check | Hard Pass Criterion |
| :--- | :--- | :--- |
| **Stage 0** | `audit_raw_source_fbx` | Inspect raw LP FBX (`SI`, `NM`, `ZA`, `NG`, UVs, caps, inner linings) BEFORE fitting. |
| **L1 — 3D Tri BVH** | `check_mesh_tri_overlap(garment, [body])` & adjacent garments | **`0` overlapping triangle pairs** on unmasked visible body & adjacent locked garments. |
| **L2 — Mesh Hygiene & Clearance** | `same_island_SI`, `NM`, `ZA`, `ngons`, `dupF`, `loose`, `inverted_normals`, `detect_mesh_holes_and_normals`, `detect_folded_back_faces` (`dot < -0.65`), `check_min_skin_clearance`, orphan islands, slot tri budget, clear `v/e/f.select = False` | **All defects `= 0`**, clearance PASS (`Legs/Torso >= 3.8–4.0 mm`, ankle `>= 3.2–3.5 mm`, `Hands >= 1.0 mm`, `Feet Z>=12cm >= 3.5 mm`, outer belt `>= 9–12 mm`), tris `<=` LOD0 budget (`Torso <= 16.5K · Legs <= 8.5K · Head <= 4.5K · Feet <= 3.5K · Hands <= 2.5K · Set <= 35.5K`, density guard `<= 8,200 tris/m²`). |
| **L3 — 18-Cam Neon Red** | `run_full_sphere_neon_red_scan` + motion poses | **`0` gated red pixels**. |
| **L4 — Rigid Distortion** | `check_mesh_distortion(before, after)` on rigid armor/boots/helmets | Edge strain `max <= 18%`, face normal delta `<= 35°`, zero crushed plates. |
| **L5 — Spike / Needle** | `detect_mesh_spikes(garment)` (`angle_sum < 215°`, `protrude >= 15 mm`, `ratio >= 0.55`) | **`spike_count == 0`**. |
| **L6 — Blister & Ceiling** | `detect_surface_blisters(garment, body, slot)` (2-ring dome `>= 6 mm`, `Legs` waist `<= 9.5 mm`, ankle `<= 12.0 mm`) | **`blister_count == 0` & `ceiling_violation_count == 0`**. |
| **L6B — Micro-Defects, Folds, Bake & UV Seams** | `detect_interior_valence2_and_craters`, `detect_local_uv_smear_anomalies`, `audit_limb_cuff_concentricity`, 12-sector `audit_cuff_clip_depth`, `detect_limb_folds_and_sharp_creases`, `audit_raw_normal_bake_misses` (`0/0`), `audit_normal_map_bake_quality`, `audit_uv_seam_and_padding_health`, `audit_normal_map_coverage_and_dead_zones` | **All micro-defects `= 0`, `cuff_clip_depth` 12/12 PASS, `raw_misses = 0/0`, `normal_bake PASS`, `uv_seam_padding PASS`, `dead_zones PASS`**. |
| **L7 — Topology Guard** | `capture_topology_snapshot` + `check_topology_regression` (quad drop `<= 2.5%`, waistband tri surge `<= 12`) | **PASS** (blocks `subdivide_edges` triangle soup). |
| **L8 — Inter-Island Clip** | `check_inter_island_overlap(garment, baseline)` | `after <= before`, target `= 0` on clean shells. |
| **L9 — Clay + Quad Wire** | `render_slot_clay_wireframe_qa` (8 views incl. 45° top-down & true-quad `WIREFRAME`) | Zero blind spots across all 8 views. |
| **L9B — Ortho X-Ray Gap** | `run_xray_silhouette_gap_qa` (2×2 TRUE ORTHO gap-heatmap + `2.5 cm` Z-slice detector) | **`sudden_steps = []`**, **`air_pockets = []`**, **`lr_asymmetry = []`**. |
| **L10 — Open Rim Trench** | `detect_open_rim_gaps(garment, slot)` | **`trench_vert_count == 0`** (blocks floating hollow buckets `> 3.8 mm`). |
| **L11 — Boundary Notches** | `detect_boundary_notches(garment)` | **`notch_count == 0`**. |
| **L12 — Transactional Save** | `run_full_aaa_garment_qa` + `run_stress_pose_qa_gate` | Overwrite `.blend` ONLY when gate passes. |

---

## 3. Master Rig, Motion & UE 5.9 LOD 0/1 Chaos Cloth QA (`run_aaa_rig_and_motion_qa`)

Run on full multi-piece sets after skinning:
1. **Edge-Length Stretch & Tension Heatmap:** Green `0%` → Yellow `22%` → Red `>= 45%` (catches "skirt taffy/webbing stretch").
2. **Universal 5-Slot Body-Weight Parity, Armpit Bat-Wing & Cross-Side (`_l ↔ _r`) Bleed:**
   - Universal Body-Weight Parity compares every fitted garment vertex (`dist <= 28 mm`, excl. `Cloth_*`/`Rigid_*`) against the nearest `SK_*_MH_Body` bone family (`pelvis/thigh`, `ribcage/arm`, `shin/foot`, `forearm/hand`), blocking `> 1.5%` (`>= 35` verts) mismatches across all 5 slots.
   - Armpit Bat-Wing (`d_arm_skin >= 5.5 cm` AND `d_rib < d_arm_skin - 1.0 cm`) + Cross-side L/R bleed = **`0`**; **crotch cross-leg stretch = `0` faces**; upper waistband (`Z >= spine_02`) min clearance `>= 3.5 mm`.
3. **Rigid Armor/Metal Distortion:** Rigid islands `max stretch <= 2.5%`, `dihedral bend <= 3.5°`.
4. **Universal 5-Slot Pose Matrix + Katana Peak Frames (Covered-Body `3 cm` Inset Clownpass):**
   - `ArmsUp_135` / `ArmsCross_Guard`: `HARD` if `Torso`/`Hands`, else `SKIP`; `ForearmTwist_135`: `HARD` if sleeved `Torso`/`Hands`, else `SKIP`; `HeadTurn_55`: `HARD` if `Head`/collared `Torso`, else `SKIP`; `HighKick_110`: **`HARD` if `Legs`** (`ADVISORY` for Chaos Cloth skirts, else `SKIP`); `DeepSquat`: **`HARD` if `Legs`/`Feet`** (`ADVISORY` for Chaos Cloth skirts, else `SKIP`); `Katana_f*`: `HARD`.
5. **Check 9 Mathematical Penetration:** Camera-independent 3D BVH penetration + `< 1.5 mm` near-miss clearance + adjacent garment-pair overlap.
6. **Virtual LOD1/LOD2 Risk:** Verifies chord sagitta stays outside skin under LOD decimation.
7. **UE 5.9 Skinning & Mask Hygiene:** `unweighted = 0`, `max_inf <= 4`, `FACIAL_* = 0`, `unnormalized = 0`, `< 0.005` micro-weights `= 0`.
8. **Open-Sleeve Sightline Cinch:** Cinch cuff rim + 2-ring transition radially toward the forearm bone axis (`>= 3.2 mm` clear of `Hands`, NEVER along inward-facing `v.normal`).
9. **UE 5.9 Chaos Cloth Readiness, Shared 700v QEM Proxy (`LOD 0` & `LOD 1`), 7 Tapered Capsules & Anti-Explosion Rules:**
   - **Never weight a single center-bridging apron (`FrontApron`/`BackApron`) 1:1 to `thigh_l` / `thigh_r`.** Sync single-leg side panels (`LeftFlap`/`RightFlap`) 1:1 to `Pants(Fit_UnderRobe=1.0)` → `0%` stretch, `0.00 ms` CPU.
   - **Single-Shell Robes & Waistline `Torso_Cloth` Boundary (ZERO Physical Double-Wall Cloth):** Strip hidden inner walls (`inward/outward <= 0.35`, UE5 `Two Sided = True`), flatten 3-layer Z-fold pockets (`> 135°`), and remove hem-tip slivers (`height/base < 0.14`) **BEFORE Step 2 Smart UV**. Start **`M_*_Cloth`** (`ue5_chaos_cloth = True`, `100% pelvis`) right below the belt/sash/waistband (`spine_01..spine_02` band — NEVER below pelvis). Hard-lock waist-seam vertices (`MaxDistance = 0`, proxy `SourceMeshVertIndices[3] = 0xFFFF`).
   - **Shared Runtime 700v QEM Proxy Sim Mesh for BOTH `LOD 0` & `LOD 1` (`murim.ClothUseProxySimMesh = 1`, `MaxClothLOD = 1`):**
     - `Source/MutableSample/Mutable/MurimClothProxyBuilder.cpp` & `MurimClothProxyQem.cpp` simplify live reshaped `LOD 0` via manifold Link-Condition Garland-Heckbert QEM (`~700v`, `MaxAllowedEdge = 5.8 cm`, `36×` open-boundary wall, sharp corner `< 120°` `20×` penalty, sliver guard `height/base >= 0.14`), binding with 2-ring topological `FMeshToMeshFilterSet`s + `[0, 1]` Barycentric Extrapolation Sanitizer (`~2.89 ms` Dev / `~1.2 ms` Shipping).
     - **`LOD 1` Shared Proxy Mapping (`BuildLod1ClothMappingForProxy` in `MurimMutableClothReshapeSync.cpp`):** Maps LOD 1 cloth render sections directly onto the **exact same single 700v QEM proxy** (`~10 ms` one-time setup, `distP95 = 1.20–1.50 cm`, `66–69` waist seam verts pinned).
     - **UE 5.9 LOD 1 Pitfalls (ALWAYS enforce):**
       1. Resolve `FSkelMeshRenderSection::MaterialIndex` via **`SkelMesh->GetLODInfo(LodIdx)->LODMaterialMap[RawMatIdx]`** (on LOD 1+, raw `MaterialIndex` is shifted `-2` by culled `Teeth`/`Eyelashes` — skipping `LODMaterialMap` misbinds cloth to Boots and causes white-shin artifacts!).
       2. Set **`ClothAsset->LodMap[1] = Sec.ClothingData.AssetLodIndex`** (otherwise `ChaosClothingSimulationSkeletalMesh.cpp:55` skips LOD 1 simulation!).
       3. Keep **`CONodeSkeletalMeshObjectMake_0.LODInfo[0..1].bAllowCPUAccess = True`** so Mutable exposes CPU `PositionVertexBuffer` on both LOD 0 and LOD 1.
     - **`LOD 2` & `LOD 3`:** `UMurimClothSyncComponent` (`MaxClothLOD = 1`, `EffectiveLod > MaxClothLOD`) disables Chaos Cloth cleanly (`0.00 ms` CPU skinned).
   - **Dynamic Tapered Capsules & A-Pose Cyan Hard Gate:** Runtime height-independent **7 Tapered Capsules** (`pelvis`, `2× thigh`, `2× calf`, `2× foot`) + automatic secondary oval-quad guard (`ThLQ`/`ThRQ`) scoped strictly to `ClothAsset->PhysicsAsset`. All 6 physique states MUST have **100% Cyan capsules** (`redUpper == 0`, `maxOverlap == 0.0 mm`).
   - **Real Woven Fabric Feel, Multi-Garment Weight Maps & Seamless Loop Guard:** Paint `AnimDriveDamping` weight map (`{0.0, 0.04}`, `AnimDriveStiffness = {0.0, 0.08}` — NEVER unmasked `AnimDriveDamping.Low > 0.02`!). `PaintClothWeightMaps`, `BuildClothSeamAndLegSkinning`, and `OrientSkirtSimNormalsOutward` branch by `EMurimClothGarmentType`: `Skirt`/`FullCircleHanfu` use waist-to-thigh Z ramps + lower-body leg capsules, while `WideSleeves` (`0–14 cm` arm-pin geodesic ramp, `0` hip backstop, arm capsules) and `Cloak` (`0–18 cm` collar geodesic ramp, upper `16 cm` shoulder seal, spine/upperarm capsules) preserve authored render skinning with zero hip-Z coupling. `Density = 0.36`, `Damping = 0.01`, `LocalDamping = 0.025`, `Drag = 0.03`, `Lift = 0.015`, `GravityScale = 1.0`, `Bending = 0.025`, `Area = 0.32`, `Edge = 0.92`, `Tether = 0.75 / 1.04`, `CollisionThickness = 0.65 cm`. *(For `UMurimClothSyncComponent` seamless-loop vs discontinuous-clip wrap-reset rules see [murim-anim-retarget-qa](../../murim-anim-retarget-qa/SKILL.md).)*
