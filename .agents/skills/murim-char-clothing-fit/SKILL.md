---
name: murim-char-clothing-fit
description: >-
  Fit, layer, skin, weight-transfer, 3D-ClipWithMesh mask, Chaos-Cloth-rig (LOD 0 & LOD 1
  700v QEM proxy), and QA-test modular 3D clothing and armor onto rigged Murim UE 5.9
  MetaHuman characters (`male_mh_base.blend` / `female_mh_base.blend`, `SK_Male_MH_Body` /
  `SK_Female_MH_Body` on the 92/93-bone UE5 `root` skeleton) in Blender 5.2 LTS and
  MutableSample UE 5.9. Use whenever authoring, fitting, transferring Male->Female, building
  3D watertight `SM_ClipVol_*` body-masking volumes, registering Child-CO outfits, configuring
  Chaos Cloth, or running 48-scenario Mask / 22-scenario Cloth / 4-LOD QA.
---

# Blender 5.2 → UE 5.9 Mutable Modular Clothing Pipeline (`MutableSample`)

Lean router for **Blender 5.2 LTS → Unreal Engine 5.9 Mutable** modular clothing in `MutableSample`.
- **Workspace Constitution:** `AGENTS.md` · `Pipeline/AGENTS.md` · `Source/MutableSample/AGENTS.md`
- **Active Rule:** `.agents/rules/murim-architecture.md`
- **Progressive Disclosure (STRICT):** Read **ONLY** the 1 reference file in §5 matching your current stage!

---

## 1. Engine, Pipeline & File-Placement Map (`MutableSample`)

Zero dependency on external `C:\Projects\MurimSim` paths. Keep all raw art, exports, and manifests inside `MutableSample`:

| Domain / Artifact | Exact Location | Canonical Naming (Zero `_v2` / `_final` Suffixes) |
| :--- | :--- | :--- |
| **Read-Only Base Templates** | `RawAssets/02_Templates/` | `male_mh_base.blend`, `female_mh_base.blend` (NEVER overwrite!) |
| **Outfit Raw Workspace** | `RawAssets/03_Outfits/<SetName>/{concepts,source,textures,exports,qa}` | `<set_snake>_<m\|f>.blend` (`source/`), `<Set>_<Slot>_baked.blend` (`source/bake/`) |
| **Exported Outfit FBX** | `RawAssets/03_Outfits/<SetName>/exports/` | `SK_<M\|F>_<Slot>_<Set>.fbx` |
| **3D Watertight Clip Volumes** | `RawAssets/03_Outfits/<SetName>/exports/ClipVolumes/` | `SM_ClipVol_<Set>_Under<Slot>_<M\|F>.fbx` *(LOD 0–3 universal masking!)* |
| **PBR & 3-ch Dye Textures** | `RawAssets/03_Outfits/<SetName>/textures/` | `T_<Set>_<Slot>_<BC\|N\|ORM\|TintMask>.png` |
| **Pipeline Manifest** | `Pipeline/manifests/outfits/<set_snake>.json` | Tracked by Pipeline Hub (`127.0.0.1:8787`) |
| **UE 5.9 Game Assets** | `Content/MurimSim/Outfits/<SetName>/` | `SK_<M\|F>_<Slot>_<Set>`, `MI_<Set>_<Slot>`, `CO_<Set>_<M\|F>`, `Masks/ClipVolumes/SM_ClipVol_*` |

### Active Modular Scripts (`Pipeline/scripts/` + Installed Blender `murim_auto_tailor` Addon)
- **Blender Workers (`Pipeline/scripts/blender/`):** `generate_clip_volumes.py` (watertight 3D `SM_ClipVol_*` generator for LOD 0–3 `ClipWithMesh`), `transfer_male_to_female.py` (`transfer/`), `generate_dye_tintmask.py`, `generate_body_remove_masks.py` (`masks/`, legacy LOD0-only BVH mask generator).
- **UE 5.9 MCP Workers (`Pipeline/scripts/ue5/`):** `register_outfit_child_co.py` (`--dry-run` supported), `reimport_masks_and_compile.py`, `run_mask_hole_anim_qa_gate.py` (48-scenario Leave-One-Out + Animated Mask QA), `run_cpp_clothing_audit_ue5.py` (22-scenario Chaos Cloth & Penetration QA), `generate_4lod_summary.py` (live PIE 4-LOD infographic), `run_quick_co_health_check.py`.
- **Blender 5.2 Installed Addon (`murim_auto_tailor`):** Stage-A adaptive bake (`stage_a_adaptive_bake`, `stage_a_cage`, `stage_a_tex_ops`), Stage-B fitting/skinning (`mcp_fitting`, `mcp_bake_export`, `mcp_weights_qa`, `tailor_ops`), and L1–L12 static/rig QA (`qa_standards_audit`, `qa_micro_defects`, `qa_bake_and_fold`, `qa_visual_scans`, `qa_xray_scan`, `qa_rig_runner`).

**Workspace Hygiene:**
1. Call `get_addon_status` (once) + `get_scene_info` before live Blender edits; use headless Blender CLI (`--python-exit-code 1`) for heavy Cycles HIP GPU bakes and multi-camera renders.
2. Never overwrite `RawAssets/02_Templates/*.blend` and never touch `RawAssets/03_Outfits/Ronin/` unless explicitly requested.
3. Require explicit user approval before every credit-spending Tripo MCP call, and visually inspect every 1:1 audit sheet via `read_file` before presenting results.
4. Keep every new `Pipeline/` `.py` worker `<= 350` lines (enforced by `pytest`), reading roots from `Pipeline/pipeline_config.json` and printing `PIPELINE_RESULT:<json>`.

---

## 2. Piece-by-Piece Standalone (Body-First) 5-Stage Flow

Build, QA-verify, and get visual approval **ONE canonical slot at a time** (`Head`, `Torso`, `Hands`, `Legs`, `Feet` — never `Boots`/`Pants`/`Helmet`):

> **Golden Body-First Rule:** Fit **EVERY** slot independently onto bare `SK_*_MH_Body` (`PhysiqueFat = 0.5` Normal Base) and verify standalone (`Legs` bootless with `Fit_UnderRobe = 0.0`, `Torso` gloveless & pantless). **Outer layers stay FIXED** with tight rimmed openings (`Feet`/`Hands` outer `5–8 mm`, armor `<= 10 mm`, `3–5 mm` rim + `1–2 cm` short inner wall; untucked `Torso` waist `>= 14 mm`, below-knee skirt & `WideSleeves >= 15–18 mm`, Chaos Cloth A-line thigh `>= 22 mm`); **inner layers yield** (`Legs` `Fit_UnderRobe <= 10 mm`; bone-attached `ClipMorphPlane` + `1.2 cm` limb cut-loops clip inner tubes `2–4 cm` DEEP inside cuffs).

1. **Stage 0 — Concept & Raw Audit:** 4-view sheet + raw LP/HP orientation & caps (`references/outfit_concept_generation.md`).
2. **Stage A — Clean Raw Prep & Adaptive 4K→2K Bake (`0.000 mm` drift, BEFORE fitting):** Open HP (`1A`) → Calibrated `quad=true` remesh (`1B`) → Native `.fbx` Smart UV (`2`) → 4K `detailed` `delight=true` + PBR (`3`) → Reverse-Envelope Cage `4K→2K` Cycles Bake + 5 Bake/SSOT gates (`4`) + 3-ch RGB `TintMask` (`generate_dye_tintmask.py`). *(See `references/stage_a_tripo_bake.md`)*
3. **Stage B — Body-First Fit, Male→Female Transfer, Skinning & 3D Watertight Clip Volumes:** Bone-anchored centerlines, C1 anatomy, 2-bone sleeves, `bisect_plane` cuffs, outward normals, donor-pruned skinning, Male→Female transfer (`transfer_male_to_female.py`), and **3D Watertight `SM_ClipVol_*` generation** (for LOD 0–3 universal body masking). *(See `references/stage_b_fitting_recipes.md` & `references/ue5_mutable_layering.md`)*
4. **Stage C — UE 5.9 Import, 4-LOD & Unified `M_MurimOutfit_PBR` + Child-CO:** DirectX `-Y` normal, Linear `ORM`, `M_MurimOutfit_PBR` (**4 samplers, 100% mipmap streaming across LOD 0–3 — NEVER build a separate LOD 3 outfit shader!**), `SM_ClipVol_*` + `ClipWithMesh` (`RequiredTags = ("BaseBodySkin")`), 700v Chaos Cloth Proxy on **LOD 0 & LOD 1** (`MaxClothLOD = 1`, `0.00 ms` skinned on LOD 2 & LOD 3).
5. **Stage D — Offline Blender QA + Live UE 5.9 PIE 4-LOD Verification:** Blender L1–L12 + X-Ray QA → UE 5.9 `run_mask_hole_anim_qa_gate.py` (48-scenario) + `run_cpp_clothing_audit_ue5.py` (22-scenario) + **LOD 0/1/2/3 live PIE visual proof** across Run, CrouchWalk, and Titan Heavy (`0.95/0.95`). *(See `references/qa_and_rig_gates.md`)*

---

## 3. Hard Contracts Cheat-Sheet

| Slot | LOD0 Tri Cap (Open Quads) | Bone-Anchored Height / Canonical Band (M `180.3` / F `168.2 cm`) | Clearance / Rim Contract |
| :--- | :---: | :--- | :--- |
| **`Torso`** | Hard Cap `<= 16,500` (`8,250`) · Continuous HP-area `~7,300 tris/m²` (floor `6,500`, guard `<= 8,200/m²`) | Min bottom `<= pelvis`, Robe `>= 12 cm` off ground → `neck_01 + 1..4 cm`; sleeves taper `lowerarm + 6..7 cm` → `4–6 mm` by `+8 cm` + `1.2 cm` cut-loops | Untucked waist `>= 14 mm` (`TuckInPants 3–5 mm`), shoulders `10–15 mm`, below-knee skirt & `WideSleeves >= 15–18 mm`; Chaos Cloth A-line `+20 mm` radial |
| **`Legs`** | `<= 8,500` (`4,250`) | Full-length `foot_l - 1..2 cm` → `spine_02/03` (`105–113` M / `100–106` F); bloused gathers finish `>= calf_l - 7..8 cm`; `1.2 cm` shin cut-loops | Waist outer **`7–8 mm`** (`min >= 3.5 mm`, `3–4 mm` rim, matched spine weights); `Fit_UnderRobe <= 10 mm` (`0.0` export); **0 crotch cross-leg stretch faces** |
| **`Head`** | `<= 4,500` (`2,250`) | Bottom `~neck_01` / shoulder; under-helmet balaclava to `spine_05` | `Basis 5–8 mm` (rimmed), `Fit_OverTorso >= 20–22 mm`; rigid `head = 1.0`; `HairFull`/`UnderHat`/`HideHair`/`HideBeard` |
| **`Feet`** | `<= 3,500` (`1,750`) | Short `foot_l + 3..6 cm` · Mid `31–34` M · Tall **`HARD MAX calf_l - 8 cm`** (`41.5` M / `39.4` F) | Tight outer **`5–8 mm`** (armor `<= 10 mm`) + `3–5 mm` rim + `1–2 cm` inner wall; preserve toe-box (`foot_l + 3% leg_h` rigid `R = 0.0`) |
| **`Hands`** | `<= 2,500` (`1,250`) | Short wrist (`hand + 1..3 cm`) · Long bracer **`HARD MAX below lowerarm_l`** (`+8..10 cm`) | Fingers `2.3–2.6 mm` (`<= 3.7 mm`); tight forearm outer **`5–8 mm`** (armor `<= 10 mm`) + `3–5 mm` rim + `1–2 cm` inner wall |
| **Full Set** | **`<= 35,500`** | Calibrate Tripo `quad=true` from Step 1A open HP area (`~7,300 tris/m²`, delivery `0.96` Torso / `0.82` Legs) | **Zero** body-morph shape keys (UE5 Mutable `Mesh Reshape` 3-zone `VertexColor R` + base foot lock `Z <= 9.5 cm`); `SI/NM/ZA/ngons/holes/folded/spikes/crotch_stretch = 0`, `max_inf <= 4`, `FACIAL_* = 0` |

---

## 4. Verified UE 5.9 Mutable 4-LOD Masking & Cloth Invariants (CRITICAL)

1. **LOD 0–3 Body Masking = 3D Watertight `SM_ClipVol_*` + `ClipWithMesh` (NEVER `RemoveMesh` or `ClipWithUVMask` for Multi-LOD):**
   - `UCONodeRemoveMesh` uses `1e-5f * bbox_len` exact vertex matching and **ALWAYS fails on quadric-decimated LOD 1/2/3** (causing severe thigh/shoulder/boot poke-through!).
   - `UCustomizableObjectNodeModifierClipWithUVMask` clamps `Coords.X` to `[0, 1]` (zero wrapping) and **produces 0% coverage on MetaHuman Body UDIM 1002 (`u ∈ [1.0, 2.0]`)**.
   - **Canonical Fix:** Build 6 mathematically watertight 3D clip volumes in Blender 5.2 (`Solidify ±0.8–1.1 cm → Voxel Remesh → Manifold Decimate`, `0` boundary / `0` non-manifold edges, `3.4K–5.1K` tris), import as `SM_ClipVol_<Set>_Under{Torso,Legs,Feet}_{M,F}`, tag ONLY `BodySkin` sections (`LOD 0/1`, `LOD 2`, `LOD 3`) with `("BaseBody", "BaseBodySkin")` (never `HeadSkin`!), and wire `UCONodeClipMeshWithMesh` / `UCustomizableObjectNodeModifierClipWithMesh` (`RequiredTags = ("BaseBodySkin")`). Eliminates 100% of LOD 1–3 poke-through and cuts clothed LOD 1–3 tris by **24–39%**.
2. **LOD 0 & LOD 1 700v Chaos Cloth Proxy (`MaxClothLOD = 1`):**
   - `Source/MutableSample/Mutable/MurimMutableClothReshapeSync.cpp` (`BuildLod1ClothMappingForProxy`) maps LOD 1 cloth sections directly onto the **exact same single 700v QEM proxy**, resolving shifted LOD 1 material indices via `SkelMesh->GetLODInfo(LodIdx)->LODMaterialMap`, setting `ClothAsset->LodMap[1] = Sec.ClothingData.AssetLodIndex`, and uploading `LOD1.ClothVertexBuffer`.
   - Requires `CONodeSkeletalMeshObjectMake_0.LODInfo[0..1].bAllowCPUAccess = True` in `CO_MurimBase_{Male,Female}` and `MurimMutableCOBuilder.cpp`.
   - `UMurimClothSyncComponent` (`MaxClothLOD = 1`) keeps Chaos Cloth active on `LOD 0` & `LOD 1`, and disables it cleanly (`0.00 ms` CPU skinned) on `LOD 2` & `LOD 3`.
3. **Async Compile & Clean CO Edits:** Always `await co_sub.compile_customizable_object(co, True)` before saving or entering PIE (`dirty = 0`). Resolve `UCustomizableObjectNodeStaticMesh` output pins dynamically (`direction == "Output"` — pin name is `"WorldGridMaterial Mesh"`, not `"Static Mesh"`).

---

## 5. Progressive-Disclosure Reference Router (Read ONLY Your Current Step)

| Reference | When to Read |
| :--- | :--- |
| [references/stage_a_tripo_bake.md](./references/stage_a_tripo_bake.md) | **Stage A ONLY (`Adım 1A → 1B → 2 → 3 → 4`):** Open HP X-Ray, calibrated `quad=true` remesh, native `.fbx` Smart UV, 4K `detailed` `delight=true` + PBR, Reverse-Envelope Cage `4K→2K` bake & 5 Bake/SSOT QA gates. |
| [references/stage_b_fitting_recipes.md](./references/stage_b_fitting_recipes.md) | **Stage B ONLY (MetaHuman Fitting & Skinning):** Body-First slot recipes (`Legs`, `Feet`, `Torso`, `Hands`, `Head`), 2-bone sleeves, `bisect_plane` cuffs, single-shell armor, chord clearance, donor skinning, `Fit_UnderRobe`. |
| [references/ue5_mutable_layering.md](./references/ue5_mutable_layering.md) | **UE 5.9 Mutable Layering & 3D `ClipWithMesh` Masking:** 3D watertight `SM_ClipVol_*` recipe, `BaseBodySkin` tags, why `RemoveMesh`/`ClipWithUVMask` fail on LOD 1–3 / UDIM 1002, `ClipMorphPlane`, `Mesh Reshape`, and CO build safety. |
| [references/qa_and_rig_gates.md](./references/qa_and_rig_gates.md) | **Stage D (QA, Rig & LOD 0/1 Chaos Cloth):** Blender L1–L12 + X-Ray QA, 9-check motion QA, 700v QEM Proxy (`LOD 0` & `LOD 1`), 7 Tapered Capsules, A-Pose Cyan Gate, 48-scenario Mask & 22-scenario Cloth PIE QA. |
| [references/blender_52_ue5_notes.md](./references/blender_52_ue5_notes.md) | **Blender 5.2 API & UE 5.9 FBX Export:** API removals, `BVHTree` traps, AMD `HIP` Cycles setup, `FBX_SCALE_NONE`, `use_armature_deform_only = False`, and UE Python `Rotator` pitfalls. |
| [references/outfit_concept_generation.md](./references/outfit_concept_generation.md) | **Stage 0 (Concept & Folder Hygiene):** Photorealistic 4-view sheets, single-piece `Feet`/`Hands` mirroring, PBR SSOT audit, and `RawAssets/03_Outfits/<SetName>/` hygiene contract. |
