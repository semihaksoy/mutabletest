---
name: murim-char-clothing-fit
description: >-
  Fit, layer, skin, weight-transfer, 3D-ClipWithMesh mask, Chaos-Cloth-rig (LOD 0 & LOD 1
  700v QEM proxy), and QA-test modular 3D clothing and armor onto rigged Murim UE 5.9
  MetaHuman characters (`Outfit_Template_M.blend` / `Outfit_Template_F.blend`, `SK_Male_MH_Body` /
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
| **Read-Only Outfit Templates (Stage B)** | `RawAssets/02_Templates/` | `Outfit_Template_M.blend`, `Outfit_Template_F.blend` (canonical Stage-B clothing base with `Template_CutRings`, `Template_Cages`, `Template_RefProxies`, & `SK_*_MH_Body`; NEVER overwrite! Bare templates: `male_mh_base.blend`, `female_mh_base.blend`) |
| **Outfit Raw Workspace** | `RawAssets/03_Outfits/<SetName>/{concepts,source,textures,exports,qa}` | `<set_snake>_<m\|f>.blend` (`source/`), `<Set>_<Slot>_baked.blend` (`source/bake/`) |
| **Exported Outfit FBX** | `RawAssets/03_Outfits/<SetName>/exports/` | `SK_<M\|F>_<Slot>_<Set>.fbx` |
| **3D Watertight Clip Volumes** | `RawAssets/03_Outfits/<SetName>/exports/ClipVolumes/` | `SM_ClipVol_<Set>_Under<Slot>_<M\|F>.fbx` *(LOD 0–3 universal masking!)* |
| **PBR & 3-ch Dye Textures** | `RawAssets/03_Outfits/<SetName>/textures/` | `T_<Set>_<Slot>_<BC\|N\|ORM\|TintMask>.png` |
| **Pipeline Manifest** | `Pipeline/manifests/outfits/<set_snake>.json` | Tracked by Pipeline Hub (`127.0.0.1:8787`) |
| **UE 5.9 Game Assets** | `Content/MurimSim/Outfits/<SetName>/` | `SK_<M\|F>_<Slot>_<Set>`, `MI_<Set>_<Slot>`, `CO_<Set>_<M\|F>`, `Masks/ClipVolumes/SM_ClipVol_*` |

### Active Modular Scripts (`Pipeline/scripts/` + Installed Blender `murim_auto_tailor` Addon)
- **Blender Workers (`Pipeline/scripts/blender/`):** `run_stage_a_step.py` (unified CLI runner for Stage-A Steps `0`, `1a`, `1b-triage`, `1b-prep`, `1b-gate`, `2`, `3`, `4` — zero one-off scratch `.py` wrappers; pair with `Pipeline/scripts/tripo_io.py` for zero-leak Tripo HTTP PUT/GET), `promote_fitted_slot.py` (transactional `_wip/` → canonical `<set>_<m|f>.blend` promotion + orphan purge + FBX/`SM_ClipVol_*` export), `torso_fit/` (opt-in sleeved-Torso `32°→52.6°` anti-crush warp, high-scye spring equalization, fold-preserving upper-arm balloon deflator, body-parity skinning, & `dry_run=True` armpit normal terminator repair), `generate_32deg_apose_templates.py` (32° Open A-Pose 4-View mannequin PNGs for sleeved `Torso` Stage 0B), `generate_clip_volumes.py` (watertight 3D `SM_ClipVol_*` generator for LOD 0–3 `ClipWithMesh`), `transfer_male_to_female.py` (`transfer/`), `generate_dye_tintmask.py`, `generate_body_remove_masks.py` (`masks/`, legacy LOD0-only BVH mask generator).
- **UE 5.9 MCP Workers (`Pipeline/scripts/ue5/`):** `register_outfit_child_co.py` (`--dry-run` supported), `reimport_masks_and_compile.py`, `run_mask_hole_anim_qa_gate.py` (48-scenario Leave-One-Out + Animated Mask QA), `run_cpp_clothing_audit_ue5.py` (22-scenario Chaos Cloth & Penetration QA), `generate_4lod_summary.py` (live PIE 4-LOD infographic), `run_quick_co_health_check.py`.
- **Blender 5.2 Installed Addon (`murim_auto_tailor`):** Stage-A certified gates, pass-through/opt-in PBR calibration & adaptive bake (`stage_a_gates`, `stage_a_occluded_ghost`, `stage_a_adaptive_bake`, `stage_a_pbr_cal`, `stage_a_cage`, `stage_a_tex_ops`), Stage-B fitting/skinning (`mcp_fitting`, `mcp_bake_export`, `mcp_weights_qa`, `tailor_ops`), and L1–L12 static/rig QA (`qa_standards_audit`, `qa_micro_defects`, `qa_bake_and_fold`, `qa_visual_scans`, `qa_xray_scan`, `qa_rig_runner`).

**Workspace Hygiene:**
1. Call `get_addon_status` (once) + `get_scene_info` before live Blender edits; use headless Blender CLI (`--python-exit-code 1`) for heavy Cycles HIP GPU bakes and multi-camera renders.
2. Never overwrite `RawAssets/02_Templates/*.blend` and never touch `RawAssets/03_Outfits/Ronin/` unless explicitly requested.
3. Require explicit user approval before every credit-spending Tripo MCP call, enforce the **2-Phase Zero-Defect Pre-UV Gate (`HARD BLOCK`)** — run `run_universal_preuv_gate` both immediately after initial LP generation AND after EVERY geometry edit, inspect all sheets (`read_file` on True-Quad Wireframe, `3/4 Left/Right` appendage views, ALL open loops on Neon-Red Backface `rim_backface_audit`, pinch macros, & calibrated Cycles MatCap), and export for Step 2 UV **ONLY** via `export_verified_preuv_fbx` (hash-locked Pre-UV `PASS` certificate + `0` blocking defects + explicit user sign-off). ALWAYS inspect post-texture **4-view occluded blind-spots** (behind cords/straps/arms/armpits/inner crotch/lapels) via oblique macros + 2D UV BaseColor crops before signing off Step 3/4 (see `references/stage_a_tripo_bake.md`).
4. Keep every new `Pipeline/` `.py` worker `<= 350` lines (enforced by `pytest`), reading roots from `Pipeline/pipeline_config.json` and printing `PIPELINE_RESULT:<json>`.
5. **Single-File, GPU-First & Scratch Hygiene:** Never duplicate heavy HP-embedded `.blend` copies (`V1..Vn`) or trial QA folders; overwrite one lightweight LP working file + read-only external HP + one `qa/` folder, use Cycles GPU (`_enable_cycles_gpu`), and purge `_tmp_*.png` / one-off `.py` scripts immediately (see `references/stage_a_tripo_bake.md`).
6. **Zero Blind Step-1B Automation (Agent-Orchestrated Opt-In Only):** Before modifying any raw LP geometry, ALWAYS run `run_stage_a_step.py --step 1b-triage` and visually inspect its 4-view GPU Backface-Red sheet (`read_file`). Every geometry-modifying flag in `--step 1b-prep` (`--prune-scraps`, `--open-closed-cavities`, `--open-top-cap`, `--open-finger-tips`, `--has-sleeves`, `--cloth-lower-skirt`, `--skirt-top-ratio`, `--add-rolled-lips`, `--equalize-cuffs`, `--trim-deep-funnels-mm`) defaults to **SAFE OFF / `none`** — pass ONLY the flags visually confirmed for that specific garment (decision table in `references/stage_a_tripo_bake.md`).
7. **Zero Blind Step-4 PBR Mutation (Pass-Through Default + AI Opt-In Only):** `run_stage_a_step.py --step 4` preserves healthy Tripo `BC`/`Roughness`/`Metallic` **verbatim** by default (running only HP→LP Normal/AO bake, gutter dilation, RNM, DirectX `-Y`, `2× SSAA`, and read-only `pbr_diagnostics`). Visually compare the Stage 0 concept against Step 3 raw maps and enable opt-in flags (`--tame-bright-neons`, `--clamp-albedo-bounds`, `--metallic-cleanup`, `--zone-profiles` + `--synthesize-flat-roughness`) **ONLY** when a real defect is confirmed (`Config/murim_pbr_presets.json` = passive subtype library; see `references/stage_a_tripo_bake.md`).
8. **Shared `512px` Detail Maps = UE 5.9 Shader-Only (NEVER Bake/Embed in Blender):** Applies to **ALL outfits & slots**. NEVER bake, composite, or embed `RawAssets/03_Outfits/_SharedDetailMaps/T_Shared_{LinenWeave,LeatherGrain,BrushedMetal}_{N,Cav}.png` into per-outfit `1K`/`2K` Blender `BC`/`N`/`ORM` maps or `<Set>_<Slot>_baked.blend` materials (baking into `1K`/`2K` destroys `12–22×` tiling sharpness). Blender Stage A outputs ONLY clean `T_<Set>_<Slot>_{BC,N,ORM,TintMask}.png`; `512px` shared detail maps are wired strictly at runtime in UE 5.9 `M_MurimOutfit_PBR` / `MI_<Set>_<Slot>` via `TintMask` channels (see `references/stage_a_tripo_bake.md`).

---

## 2. Piece-by-Piece Standalone (Body-First) 5-Stage Flow

Build, QA-verify, and get visual approval **ONE canonical slot at a time** (`Head`, `Torso`, `Hands`, `Legs`, `Feet` — never `Boots`/`Pants`/`Helmet`):

> **Golden Body-First & Outfit-Template Rule:** Author/fit **EVERY** Stage-B slot directly inside a working copy of read-only **`RawAssets/02_Templates/Outfit_Template_M.blend`** (Male) / **`Outfit_Template_F.blend`** (Female) onto bare `SK_*_MH_Body` (`PhysiqueFat = 0.5` Normal Base), validating against its built-in `Template_CutRings` (`Ring_*`), `Template_Cages` (`Cage_L1/L2/L3_*`), and `Template_RefProxies` (`Ref_*`) — and verify standalone (`Legs` bootless with `Fit_UnderRobe = 0.0`, `Torso` gloveless & pantless). **Outer layers stay FIXED** with tight rimmed openings (`Feet`/`Hands` outer `5–8 mm`, armor `<= 10 mm`, `3–5 mm` rim + `1–2 cm` short inner wall; untucked `Torso` waist `>= 14 mm`, below-knee skirt & `WideSleeves >= 15–18 mm`, Chaos Cloth A-line thigh `>= 22 mm`); **inner layers yield** (`Legs` `Fit_UnderRobe <= 10 mm`; bone-attached `ClipMorphPlane` + `1.2 cm` limb cut-loops clip inner tubes `2–4 cm` DEEP inside cuffs).

1. **Stage 0 — Concept & Raw Audit:** 4-view sheet (using `RawAssets/02_Templates/ref_32deg_apose_4view_{m,f}.png` + Gate 0 `25°–38°` High-Scye check on sleeved `Torso`) & raw LP/HP orientation/caps (`references/outfit_concept_generation.md`).
2. **Stage A — Certified 6-Gate Raw Prep & Adaptive 2× SSAA Bake (`0.000 mm` drift, BEFORE fitting):** Enforce `murim_auto_tailor.stage_a_gates` SHA-256 certificates + 1:1 visual sign-off at EVERY transition: Plates (`Gate 0`) → Open HP & `32°` Torso HP Calibration (`Gate 1A` / `calibrate_step1a_torso_hp_to_32deg`) → Calibrated `quad=true` remesh & Pre-UV (`Gate 1B`) → Native `.fbx` Tripo Smart UV first, with 2 s fast repack / 0-credit tailoring-seam fallback + 2 s EEVEE seam gate (`Gate 2`) → `delight=true` Texture + PBR (`4K` Hero `Torso`/`Legs`/`Head`, `2K` Compact `Hands`/`Feet`, `use_original_uv=true` when Blender-repacked) & automated 3D occluded blind-spot gate (`Gate 3`) → Adaptive Cage `4K→2K` (Hero) / `2K→1K` (`Hands`/`Feet`) Cycles Bake + 8/8 QA (`L6B` + DirectX/ORM/TintMask + occluded ghost) & 3-ch RGB `TintMask` (`Gate 4`). *(See `references/stage_a_tripo_bake.md`)*
3. **Stage B — Body-First Fit, Male→Female Transfer, Skinning & 3D Watertight Clip Volumes:** Bone-anchored centerlines, C1 anatomy, 2-bone sleeves, `bisect_plane` cuffs, outward normals, donor-pruned skinning, Male→Female transfer (`transfer_male_to_female.py`), and **3D Watertight `SM_ClipVol_*` generation** (for LOD 0–3 universal body masking). *(See `references/stage_b_fitting_recipes.md` & `references/ue5_mutable_layering.md`)*
4. **Stage C — UE 5.9 Import, 4-LOD & Unified `M_MurimOutfit_PBR` + Child-CO:** DirectX `-Y` normal, Linear `ORM`, `M_MurimOutfit_PBR` (**4 per-outfit maps + shared `512px` `LinenWeave` / `LeatherGrain` / `BrushedMetal` detail maps wired strictly in UE 5.9 via `TintMask`, NEVER baked in Blender** + zone `Specular_R/G/B`, 100% mipmap streaming across LOD 0–3 — NEVER build a separate LOD 3 outfit shader!), `SM_ClipVol_*` + `ClipWithMesh` (`RequiredTags = ("BaseBodySkin")`), 700v Chaos Cloth Proxy on **LOD 0 & LOD 1** (`MaxClothLOD = 1`, `0.00 ms` skinned on LOD 2 & LOD 3).
5. **Stage D — Offline Blender QA + Live UE 5.9 PIE 4-LOD Verification:** Blender L1–L12 + X-Ray QA → UE 5.9 `run_mask_hole_anim_qa_gate.py` (48-scenario) + `run_cpp_clothing_audit_ue5.py` (22-scenario) + **LOD 0/1/2/3 live PIE visual proof** across Run, CrouchWalk, and Titan Heavy (`0.95/0.95`). *(See `references/qa_and_rig_gates.md`)*

---

## 3. Hard Contracts Cheat-Sheet (Cloth/Leather & Armored LOD0 Tiers)

| Slot | Standard Cloth/Leather Cap (Open Quads) | Bone-Anchored Height / Canonical Band (M `180.3` / F `168.2 cm`) | Clearance / Rim Contract |
| :--- | :---: | :--- | :--- |
| **`Torso`** | `<= 24,000` (`12,000`) · `~10,500 tris/m²` (floor `8K`, guard `<= 12.5K/m²`) | Min bottom `<= pelvis`, Robe `>= 12 cm` off ground → `neck_01 + 1..4 cm`; sleeves taper `lowerarm + 6..7 cm` → `4–6 mm` by `+8 cm` + `1.2 cm` cut-loops | Untucked waist `>= 14 mm` (`TuckInPants 3–5 mm`), shoulders `10–15 mm`, below-knee skirt & `WideSleeves >= 15–18 mm`; Chaos Cloth A-line `+20 mm` radial |
| **`Legs`** | `<= 13,000` (`6,500`) | Full-length `foot_l - 1..2 cm` → `spine_02/03` (`105–113` M / `100–106` F); bloused gathers finish `>= calf_l - 7..8 cm`; `1.2 cm` shin cut-loops | Waist outer **`7–8 mm`** (`min >= 3.5 mm`, `3–4 mm` rim, matched spine weights); `Fit_UnderRobe <= 10 mm` (`0.0` export); **0 crotch cross-leg stretch faces** |
| **`Head`** | `<= 7,000` (`3,500`) | Bottom `~neck_01` / shoulder; under-helmet balaclava to `spine_05` | `Basis 5–8 mm` (rimmed), `Fit_OverTorso >= 20–22 mm`; rigid `head = 1.0`; `HairFull`/`UnderHat`/`HideHair`/`HideBeard` |
| **`Feet`** *(pair)* | `<= 6,000` (`3,000` pair · `<= 3,000` / single) | Short `foot_l + 3..6 cm` · Mid `31–34` M · Tall **`HARD MAX calf_l - 8 cm`** (`41.5` M / `39.4` F) | Tight outer **`5–8 mm`** (armor `<= 10 mm`) + `3–5 mm` rim + `1–2 cm` inner wall; preserve toe-box (`foot_l + 3% leg_h` rigid `R = 0.0`) |
| **`Hands`** *(pair)* | `<= 5,000` (`2,500` pair · `<= 2,500` / single) | Short wrist (`hand + 1..3 cm`) · Long bracer **`HARD MAX below lowerarm_l`** (`+8..10 cm`) | Fingers `2.3–2.6 mm` (`<= 3.7 mm`); tight forearm outer **`5–8 mm`** (armor `<= 10 mm`) + `3–5 mm` rim + `1–2 cm` inner wall |
| **Full Set** | **`<= 55,000`** *(Armored: **`<= 68,000`**)* | Calibrate Tripo HD v3.5 `quad=true` from Step 1A open HP area (`single_of_pair=True` auto-halves `Feet`/`Hands` Stage-A); rebuild `< 1.5 cm` cords/beads as 8-sided quads in Blender | **Zero** body-morph shape keys (UE5 Mutable `Mesh Reshape` 3-zone `VertexColor R` + base foot lock `Z <= 9.5 cm`); `SI/NM/ZA/ngons/holes/folded/spikes/crotch_stretch = 0`, `max_inf <= 4`, `FACIAL_* = 0` |

### Armored / Hard-Surface / 5-Finger Gauntlet LOD0 Budget Tier (`obj["murim_armored"] = True`)
Applies globally across **ALL outfits** carrying rigid metal plates, layered pauldrons/lamellar, articulated greaves, ornate helmets, or full 5-finger armored gauntlets (`constants.SLOT_TRI_BUDGETS_ARMORED`; UE 5.9 LOD 1–3 still reduces `-75%..-95%` in isometric gameplay):

| Slot | Armored LOD0 Tri Cap (Open Quads) | Single-Piece Stage-A Cap | Continuous Density / Scope Trigger |
| :--- | :---: | :---: | :--- |
| **`Torso` / `Robe`** | **`<= 29,000`** (`14,500`) | `<= 29,000` | `~12,500 tris/m²` (guard `<= 15,000/m²`) — breastplate, pauldrons, lamellar/brigandine, layered tassets |
| **`Legs`** | **`<= 15,500`** (`7,750`) | `<= 15,500` | Cuisses, poleyns, armored thigh/knee plates |
| **`Head`** | **`<= 8,500`** (`4,250`) | `<= 8,500` | Full/ornate steel helmet, visor, crest, cheek/neck plates |
| **`Feet`** *(pair)* | **`<= 8,000`** (`4,000`) | **`<= 4,000`** (`2,000` q) | Armored sabatons, articulated metal greaves / shin guards |
| **`Hands`** *(pair)* | **`<= 7,000`** (`3,500`) | **`<= 3,500`** (`1,750` q) | Full 5-finger armored gauntlets, steel knuckle plates + long vambrace |
| **Full Armored Set** | **`<= 68,000`** (`34,000`) | — | Tag `obj["murim_armored"] = True` (or `armored=True` in Stage A/B QA) on armored slots only |

---

## 4. Verified UE 5.9 Mutable 4-LOD Masking & Cloth Invariants (CRITICAL)

1. **LOD 0–3 Body Masking = Watertight 3D `SM_ClipVol_*` + `ClipWithMesh`:** NEVER rely on `RemoveMesh` (breaks on quadric-decimated LOD 1–3) or `ClipWithUVMask` (clamps MetaHuman Body UDIM 1002). Tag ONLY `BodySkin` sections (`LOD 0–3`) with `("BaseBody", "BaseBodySkin")` (never `HeadSkin`!) and wire `ClipWithMesh` (`RequiredTags = ("BaseBodySkin")`). *(Full Blender recipe & UE 5.9 proof: [references/ue5_mutable_layering.md](./references/ue5_mutable_layering.md).)*
2. **LOD 0 & LOD 1 Shared 700v Chaos Cloth Proxy (`MaxClothLOD = 1`):** `BuildLod1ClothMappingForProxy` maps LOD 1 cloth onto the same single 700v QEM proxy (`LODInfo[0..1].bAllowCPUAccess = True`, `LODMaterialMap` lookup, `ClothAsset->LodMap[1]`); LOD 2 & LOD 3 run `0.00 ms` skinned. *(Full proxy, capsule & cloth spec: [references/qa_and_rig_gates.md](./references/qa_and_rig_gates.md).)*
3. **Cross-Skill Contracts:** Follow global 4-LOD `ScreenSize`/shader/VRAM budgets & CO material safety in [ue5-asset-optimization](../ue5-asset-optimization/SKILL.md), and async `await` CO compile + `Lvl_MurimLobby` PIE visual verification in [ue5-live-editor-visual-qa](../ue5-live-editor-visual-qa/SKILL.md). Resolve `UCustomizableObjectNodeStaticMesh` output pins dynamically (`direction == "Output"` — pin name is `"WorldGridMaterial Mesh"`).

---

## 5. Progressive-Disclosure Reference Router (Read ONLY Your Current Step)

| Reference | When to Read |
| :--- | :--- |
| [references/stage_a_tripo_bake.md](./references/stage_a_tripo_bake.md) | **Stage A ONLY (`Adım 1A → 1B → 2 → 3 → 4`):** Open HP X-Ray, calibrated `quad=true` remesh, Tripo Smart UV first + 2 s fast repack / 0-credit tailoring fallback (`MINIMUM_STRETCH`, `genus > 0` guard, 2 s EEVEE seam gate), `delight=true` Texture + PBR (`4K` Hero / `2K` `Hands`/`Feet`) & 3D occluded ghost gate, Reverse-Envelope Cage `4K→2K` / `2K→1K` bake & 8/8 Bake/SSOT QA gates. |
| [references/stage_b_fitting_recipes.md](./references/stage_b_fitting_recipes.md) | **Stage B ONLY (MetaHuman Fitting & Skinning):** Body-First slot recipes (`Legs`, `Feet`, `Torso`, `Hands`, `Head`), 2-bone sleeves, `bisect_plane` cuffs, single-shell armor, chord clearance, donor skinning, `Fit_UnderRobe`. |
| [references/ue5_mutable_layering.md](./references/ue5_mutable_layering.md) | **UE 5.9 Mutable Layering & 3D `ClipWithMesh` Masking:** 3D watertight `SM_ClipVol_*` recipe, `BaseBodySkin` tags, why `RemoveMesh`/`ClipWithUVMask` fail on LOD 1–3 / UDIM 1002, `ClipMorphPlane`, `Mesh Reshape`, and CO build safety. |
| [references/qa_and_rig_gates.md](./references/qa_and_rig_gates.md) | **Stage D (QA, Rig & LOD 0/1 Chaos Cloth):** Blender L1–L12 + X-Ray QA, 9-check motion QA, 700v QEM Proxy (`LOD 0` & `LOD 1`), 7 Tapered Capsules, A-Pose Cyan Gate, 48-scenario Mask & 22-scenario Cloth PIE QA. |
| [references/blender_52_ue5_notes.md](./references/blender_52_ue5_notes.md) | **Blender 5.2 API & UE 5.9 FBX Export:** API removals, `BVHTree` traps, AMD `HIP` Cycles setup, `FBX_SCALE_NONE`, `use_armature_deform_only = False`, and UE Python `Rotator` pitfalls. |
| [references/outfit_concept_generation.md](./references/outfit_concept_generation.md) | **Stage 0 (Concept & Folder Hygiene):** Photorealistic 4-view sheets, single-piece `Feet`/`Hands` mirroring, PBR SSOT audit, and `RawAssets/03_Outfits/<SetName>/` hygiene contract. |
