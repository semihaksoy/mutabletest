---
trigger: always_on
description: Enforces MutableSample folder layout, Blender vs UE5 boundaries, and strict file-size/modularity rules on every task.
---

# MutableSample Workspace Standards

Always follow these placement and coding rules when creating or editing files in `MutableSample`:

1. **Strict Line Caps (Enforced by `pytest`, Zero Exceptions):**
   - `Pipeline/` (`.py`, `.html`, `.css`, `.js`): **<= 350 lines** (split into subpackages/modules before exceeding).
   - `Content/MurimSim/UI/` (`.html`, `.css`, `.js`): **<= 350 lines** across all files.
   - `Source/MutableSample/` (`.h`, `.cpp`): **<= 550 lines** across all files.
2. **Exact File Placement:**
   - Raw source art/blends/exports/QA → `RawAssets/03_Outfits/<Set>/` or `RawAssets/04_Grooms/<Groom>/` (`{concepts,source,textures,exports,qa}`). Never edit `RawAssets/02_Templates/*.blend`.
   - Blender headless workers → `Pipeline/scripts/blender/`; UE5 MCP workers → `Pipeline/scripts/ue5/` (must emit `PIPELINE_RESULT:<json>` and read roots from `Pipeline/pipeline_config.json`).
   - UE game assets → `Content/MurimSim/` only (pure root; legacy Epic starter folders removed).
   - Public C++ `UCLASS`/`USTRUCT` headers → `Source/MutableSample/`; implementations → `Source/MutableSample/{Mutable,UI,Audit}/`.
3. **Zero Legacy Paths & Zero Bundler:**
   - Never hardcode `C:\Projects\MurimSim` or machine-specific paths in `Pipeline/` or `Source/`.
   - Keep both Hub UI and Lobby UI pure HTML + semantic CSS + vanilla JS IIFE modules (no Tailwind/npm, no inline CSS/JS).
4. **Domain Split:**
   - Blender = geometry, rig, UV, bake, 3D watertight `SM_ClipVol_*` clip volumes, FBX export.
   - UE 5.9 = Mutable CO/Child-CO, 4-LOD character pipeline (`LOD 0–3`), Chaos Cloth (`700v` proxy on `LOD 0` & `LOD 1`), KawaiiPhysics (`LOD 0` & `LOD 1`), C++ Randomizer, skin/aging look-dev, runtime QA.
5. **Canonical File Naming (Zero Version Suffixes `_v2`/`_v11`):**
   - Use ONLY the 5 canonical outfit slots: `Head`, `Torso`, `Hands`, `Legs`, `Feet` (never `Boots`/`Pants`/`Helmet`).
   - Meshes: `SK_<M|F>_<Slot>_<Set>` · 3D Clip Volumes (LOD 0–3): `SM_ClipVol_<Set>_Under<Slot>_<M|F>` *(supersedes legacy LOD0-only `SK_Mask_*`)* · Textures: `T_<Set>_<Slot>_<BC|N|ORM|TintMask>` · Materials: `MI_<Set>_<Slot>` · Child-CO: `CO_<Set>_<M|F>` · Master Blends: `<set_snake>_<m|f>.blend` · Grooms: `MH_SK_Hair_<Name>`.
6. **4-LOD Isometric Character, Masking, Cloth & Groom Standards:**
   - **Project Skills (`.agents/skills/`):** Read the matching project skill BEFORE executing workflows: `murim-char-clothing-fit`, `murim-char-haircard`, `murim-anim-retarget-qa`, `ue5-asset-optimization`, `ue5-live-editor-visual-qa`.
   - **LOD 0–3 Body Masking:** Use watertight 3D `SM_ClipVol_*` (`0` boundary / `0` non-manifold edges) + `ClipWithMesh` (`RequiredTags = ("BaseBodySkin")` on `BodySkin` sections ONLY, never `HeadSkin`) — never rely on `RemoveMesh` (fails on LOD 1–3) or `ClipWithUVMask` (clamps MetaHuman Body UDIM 1002).
   - **LOD 0 & LOD 1 Chaos Cloth (`MaxClothLOD = 1`):** Both LOD 0 and LOD 1 share the single `700v` QEM proxy (`LODInfo[0..1].bAllowCPUAccess = True`, `LODMaterialMap` lookup, `ClothAsset->LodMap[1]`); LOD 2 & LOD 3 run skinned (`0.00 ms` CPU).
   - **3-Tier Skin & Groom Shaders + Culling:** Skin `M_MurimChar_Skin` (LOD 0–1) → `M_MurimChar_Skin_LOD_Far` (LOD 2, `BrowLOD2` mask) → `M_MurimChar_Skin_LOD3_Crowd` (LOD 3, 2–3 tex); Groom `Marschner+PDO` (LOD 0) → `Marschner NoPDO` (LOD 1, cull `Teeth`/`Eyelashes`) → `M_Murim_Hair_LOD_Far` (LOD 2–3, cull `ScalpRoot`/`Eyebrows`/`Mustache` at LOD 2 & `Eyes` at LOD 3); keep `bSyncAttachParentLOD = false`, NEVER auto-decimate haircard grooms, NEVER remove `M_MurimChar_Teeth` SSS at LOD 0, and keep `M_MurimOutfit_PBR` unified across LOD 0–3 (`0 NoMipmaps`, `0 NeverStream`).
   - **UE 5.9 CO Safety:** Always `await co_sub.compile_customizable_object(co, True)` before saving/PIE (`dirty = 0`); never call `delete_all_material_expressions` on CO-referenced master materials; spawn fresh section nodes instead of in-place Material swaps with deprecated pins.
7. **Verification, Hybrid Groom QA & Groom Texture Standard:**
   - Groom fit inspection (Hair/Beard/Mustache/Eyebrows) MUST be **hybrid**: automated 3D screening (`AuditLiveGroomFit3D` / `run_groom_fit_audit.py` + Blender `audit_haircards_aaa_gate.py`) followed by mandatory visual confirmation (Neutral Studio Contact Sheet / angled debug shots) before modifying or pruning any groom.
   - **Hair & Facial Groom LOD0 Texture & Atlas Standard** (enforced by `Pipeline/scripts/ue5/check_groom_texture_budget.py`):
     - `Hair_Attr <= 2048` (`Tangent <= 512`) · `Beard/Goatee_Attr <= 1024` (`Tangent <= 256`) · `Mustache/Eyebrows_Attr <= 512` (`Tangent <= 256`) · `ScalpRoot <= 512` · `Eyelashes <= 512` (all linear `sRGB=False` except optional ScalpRoot).
     - Existing Epic MetaHuman grooms keep their per-style UV maps with non-destructive UE `MaxTextureSize` caps (4K source → SSAA downscaled & stripped at cook).
     - ALL **new custom Murim grooms** MUST use shared **Master Strand Atlases** (`T_MurimHair_Master_*` / `T_MurimFacial_Master_*`) baked at **2× SSAA** in `RawAssets/` and externally Lanczos-downscaled to LOD0 target size before UE5 import.
   - After `Pipeline/`, UI, skill, or C++ changes, run the single-command gatekeeper `Pipeline\.venv\Scripts\python.exe Pipeline/verify.py` (`--fast` default; add `--build` for C++, `--live` for UE 5.9 MCP).
   - After C++ edits, close `UnrealEditor.exe` and compile cleanly via `Build.bat` (no persistent `.patch_*.dll`).
