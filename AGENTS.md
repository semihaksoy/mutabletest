# MutableSample Project Architecture & Coding Standards (`AGENTS.md`)

Single-source architecture constitution for AI agents and developers working in `MutableSample` (UE 5.9 Mutable + Chaos Cloth + Blender 5.2 + Pipeline Hub). Zero dependency on external `C:\Projects\MurimSim` paths.

## 1. Domain Boundaries (Single Source of Truth)
- **Blender 5.2 (`RawAssets/` + `Pipeline/scripts/blender/`):** Geometry, topology, rigging/weights, UVs, texture baking, 3-ch RGB TintMask, Male→Female transfer, watertight 3D `SM_ClipVol_*` clip volumes (LOD 0–3 `ClipWithMesh`), haircard rig/export, offline mesh QA. **NEVER** author character randomization, skin aging, or runtime look-dev in Blender.
- **Unreal Engine 5.9 (`Content/MurimSim/` + `Source/MutableSample/`):** Mutable CustomizableObjects & Child-COs, 4-LOD isometric character architecture (`LOD 0–3`), Chaos Cloth (`700v` QEM proxy on `LOD 0` & `LOD 1`), KawaiiPhysics (`LOD 0` & `LOD 1`), C++ NPC randomization, aging/complexion/makeup look-dev, runtime Lobby WebUI, live PIE 3D QA.
- **Pipeline Hub (`Pipeline/hub/`):** Manifests, live file watcher, STALE/PASS tracking, whitelisted Blender & UE5 MCP job execution.
- **Read-Only Templates:** NEVER overwrite or strip `RawAssets/02_Templates/*.blend`.

## 2. Where New Files Must Go
| New File Type | Exact Target Directory | Notes |
|---|---|---|
| New Outfit raw assets | `RawAssets/03_Outfits/<SetName>/{concepts,source,textures,exports,qa}` | Register manifest in `Pipeline/manifests/outfits/<id>.json` |
| New Groom raw assets | `RawAssets/04_Grooms/<GroomName>/{concepts,source,textures,exports,qa}` | Register manifest in `Pipeline/manifests/grooms/<id>.json` |
| New Mocap / Cascadeur | `RawAssets/04_Animations/{Master_Rigs,Raw_Mocap,Work_Cascadeur,Exports_UE5,Previews}` | Manifest in `Pipeline/manifests/animations/` |
| New Blender CLI / helper | `Pipeline/scripts/blender/<script>.py` + `<subpkg>/*.py` | Emit `PIPELINE_RESULT:<json>`; paths via CLI/config |
| New UE 5.9 MCP worker | `Pipeline/scripts/ue5/<script>.py` | Reuse `mcp_client.py`; emit `PIPELINE_RESULT:<json>` |
| New Hub server module | `Pipeline/hub/server/<module>.py` | Thin routes; command builders in `job_builders.py` |
| New Hub Web UI file | `Pipeline/hub/web/{css,js}/<file>` | Zero-bundler: pure HTML + semantic CSS + vanilla JS IIFE |
| New UE game asset | `Content/MurimSim/{Outfits,Characters,Mutable,Lobby,Animations,Maps,UI}/` | Pure `Content/MurimSim/` only (legacy starter folders removed) |
| New In-Game Lobby UI | `Content/MurimSim/UI/{css,js}/<file>` | Zero inline CSS/JS in HTML |
| New C++ public header | `Source/MutableSample/<Class>.h` | Public `UCLASS`/`USTRUCT`/`UFUNCTION` headers stay at root |
| New C++ implementation | `Source/MutableSample/{Mutable,UI,Audit}/<Module>.cpp` | One responsibility per file |

## 3. File Size Caps & Code Standards (Enforced by `pytest`, Zero Exceptions)
- **`Pipeline/` (`.py`, `.html`, `.css`, `.js`):** Hard cap **`<= 350` lines** per file; zero hardcoded `C:\Projects\MurimSim` paths. Start every file with a 1-line purpose + `Exports:` comment/docstring.
- **`Content/MurimSim/UI/` (`.html`, `.css`, `.js`):** Hard cap **`<= 350` lines** per file (zero grandfathered exceptions). Zero inline `<style>` / `<script>`.
- **`Source/MutableSample/` (`.h`, `.cpp`):** Hard cap **`<= 550` lines** per file (zero grandfathered exceptions). Never define `TAutoConsoleVariable` in headers. Always follow IWYU include order.
- **UE 5.9 C++ Builds:** Never rely on Live Coding `.patch_*.dll` for permanent changes. Stop `UnrealEditor.exe` and compile cleanly with `Build.bat MutableSampleEditor Win64 Development -Project=".../MutableSample.uproject" -WaitMutex -FromMsBuild`.

## 4. File Naming Convention (Mandatory for All New Packs & Assets)
Use the **5 canonical outfit slot tokens** everywhere (`Head`, `Torso`, `Hands`, `Legs`, `Feet` — never `Boots`/`Pants`/`Helmet` in final filenames) and zero version suffixes (`_v11`, `_final`, `_new`):

| Asset / File Type | Canonical Pattern | Example |
|---|---|---|
| Concept Master / Part 4-View | `<Set>_Master_Concept.png` · `<Set>_<Slot>_4View.png` | `WudangJade_Torso_4View.png` |
| Master Blender Assembly | `<set_snake>_<m\|f>.blend` (in `source/`) | `wudang_jade_m.blend` |
| Stage-A Bake / High-Poly (Archive) | `<Set>_<Slot>_baked.blend` (`source/bake/`) · `<Set>_<Slot>_highpoly.glb` (`source/raw/`) | `WudangJade_Feet_baked.blend` |
| Exported Outfit Mesh (FBX / `.uasset`) | `SK_<M\|F>_<Slot>_<Set>` | `SK_M_Feet_WudangJade` |
| Exported 3D Clip Volume (LOD 0–3, FBX / `.uasset`) | `SM_ClipVol_<Set>_Under<Slot>_<M\|F>` *(replaces legacy LOD0-only `SK_Mask_*`)* | `SM_ClipVol_WudangJade_UnderFeet_M` |
| PBR & RGB Dye Textures (PNG / `.uasset`) | `T_<Set>_<Slot>_<BC\|N\|ORM\|TintMask>` | `T_WudangJade_Torso_TintMask.png` |
| Outfit Material / Instance | `M_MurimOutfit_PBR` · `MI_<Set>_<Slot>` | `MI_WudangJade_Torso` |
| Child CustomizableObject | `CO_<Set>_<M\|F>` | `CO_WudangJade_M` |
| Hair / Groom SkeletalMesh | `MH_SK_Hair_<Name>` · `MH_SK_Beard_<Name>` | `MH_SK_Hair_Murim_HighPonytail_01` |
| Animation / AnimBP | `AS_<Pack>_<Clip>` · `ABP_<Name>` | `AS_GASP_Run`, `ABP_MurimHair_KawaiiPostProcess` |

## 5. Hybrid Groom QA Policy, Texture Budget & Verification Gate
- **Hybrid Groom Inspection (Mandatory):** Groom fit QA (Hair, Beard, Mustache, Eyebrows) MUST always be performed **hybrid** (automated 3D screening + visual inspection):
  1. **Automated 3D Screening:** Blender `audit_haircards_aaa_gate.py` for `.blend`-authored grooms and UE 5.9 C++ `AuditLiveGroomFit3D` (`Pipeline/scripts/ue5/run_groom_fit_audit.py`) across Base + Morph Stress poses (`Base`, `SubId_Mix`, `Heavy_Wide`, `Gaunt_Narrow`).
  2. **Visual Verification Gate:** NEVER delete, prune, or edit a groom from raw 3D metrics alone — always inspect the flagged candidates on Neutral Studio Contact Sheets / angled 3D debug-marker shots first to separate true floating/scalp defects from benign ear-pinna or nose-wing contact.
  3. **Non-Destructive Haircard Seating:** Fix floating haircards in Blender with `Pipeline/scripts/blender/seat_haircards_to_head.py` (per-island rigid root seating preserving curl shape & all MorphTargets), re-import to UE5, recompile CO, and confirm live in PIE.
- **Hair & Facial Groom LOD0 Texture & Atlas Standard** (enforced by `Pipeline/scripts/ue5/check_groom_texture_budget.py` + `check_groom_material_parity.py`):
  - **LOD0 Resolution Caps (Texel-Density Hierarchy):**
    - `Hair` (`*_Attr`): **`<= 2048`** (`Tangent <= 512`)
    - `Beard` / `Goatee` (`*_Attr`): **`<= 1024`** (`Tangent <= 256`)
    - `Mustache` / `Eyebrows` (`*_Attr`): **`<= 512`** (`Tangent <= 256`)
    - `ScalpRoot` & `Eyelashes`: **`<= 512`**
    - All `Attr`/`Tangent` maps MUST be linear (`sRGB = False`, `TC_BC7` / `TC_Masks`). Visual-QA-justified exceptions may only be recorded in `DOCUMENTED_EXCEPTIONS`.
  - **Two-Tier Atlas & 2× SSAA Policy:**
    - *Existing Epic MetaHuman Grooms:* Keep per-style UV layouts; apply non-destructive UE `MaxTextureSize` caps (UE performs SSAA downsampling from 4K source and strips source data at Cook so shipped builds stay lean).
    - *New Custom Murim Grooms:* MUST map haircards onto shared **Master Strand Atlases** (`T_MurimHair_Master_*` 2K / `T_MurimFacial_Master_*` 1K), baked at **2× SSAA** in `RawAssets/` and externally Lanczos-downscaled to target LOD0 resolution before UE5 import so neither Cooked builds nor Editor `Content/` bloat.
- **4-LOD Isometric Character, ClipWithMesh & LOD 1 Cloth Architecture (Verified Live):**
  - **Isometric `ScreenSize` Ladder (`NumLODs = 4`):** `LOD 0 = 1.00 (0–4.5 m)` → `LOD 1 = 0.52 (4.5–9 m)` → `LOD 2 = 0.28 (9–14 m)` → `LOD 3 = 0.16 (14 m+)`.
  - **3-Tier Skin & Groom Shaders + Culling:** Skin `M_MurimChar_Skin` (LOD 0–1, `bIsHeadSurface`) → `M_MurimChar_Skin_LOD_Far` (LOD 2, `DefaultLit`, `BrowLOD2` mask) → `M_MurimChar_Skin_LOD3_Crowd` (LOD 3, 2–3 tex); Groom `Marschner+PDO` (LOD 0) → `Marschner NoPDO` (LOD 1, cull `Teeth`/`Eyelashes`) → `M_Murim_Hair_LOD_Far` (LOD 2–3, cull `ScalpRoot`/`Eyebrows`/`Mustache` at LOD 2 & `Eyes` at LOD 3). Keep `bSyncAttachParentLOD = false`, NEVER auto-decimate haircard grooms, NEVER drop `M_MurimChar_Teeth` SSS at LOD 0, and keep `M_MurimOutfit_PBR` unified across LOD 0–3 (`0 NoMipmaps`, `0 NeverStream`).
  - **LOD 0–3 Body Masking (`SM_ClipVol_*` + `ClipWithMesh`):** Watertight 3D volumes (`0` boundary / `0` non-manifold edges) targeting `RequiredTags = ("BaseBodySkin")` on `BodySkin` sections ONLY (never `HeadSkin`) — supersedes `RemoveMesh` (breaks on LOD 1–3) and `ClipWithUVMask` (clamps MetaHuman Body UDIM 1002).
  - **LOD 0 & LOD 1 Shared 700v Chaos Cloth Proxy (`MaxClothLOD = 1`):** Requires `CONodeSkeletalMeshObjectMake_0.LODInfo[0..1].bAllowCPUAccess = True`, `LODMaterialMap` resolution, and `ClothAsset->LodMap[1]`; LOD 2 & LOD 3 run skinned (`0.00 ms` CPU).
  - **Project Skills (`.agents/skills/`):** `murim-char-clothing-fit`, `murim-char-haircard`, `murim-anim-retarget-qa`, `ue5-asset-optimization`, `ue5-live-editor-visual-qa`.
- Pipeline details: [Pipeline/AGENTS.md](Pipeline/AGENTS.md)
- C++ details: [Source/MutableSample/AGENTS.md](Source/MutableSample/AGENTS.md)
- Run single-command verification gatekeeper after edits (`--fast` default, `--build` + C++, `--live` + UE 5.9 MCP):
  `Pipeline\.venv\Scripts\python.exe Pipeline/verify.py`
