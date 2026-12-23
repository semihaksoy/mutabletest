---
name: ue5-asset-optimization
description: >-
  Isometric Murim RPG 4-LOD Character, Groom, Skin, Outfit, Chaos Cloth & Texture
  Optimization Protocol for Blender 5.2 and Unreal Engine 5.9 in MutableSample (plus rigid
  NPC socket-gear & accessory budgets with scripts/perf_budget_check.py). Enforces verified
  LOD 0-3 ScreenSize/triangle/draw-call budgets, 3-tier Skin and Hair shaders, LOD 0-3 3D
  ClipWithMesh masking, LOD 0-1 shared 700v Chaos Cloth Proxy, KawaiiPhysics LOD caps, and
  244-texture mipmap/streaming VRAM hygiene. Use whenever optimizing, budgeting, auditing,
  or adding LODs/materials/textures to any character, groom, outfit, or accessory asset.
---

# UE 5.9 Isometric 4-LOD Character & Asset Optimization Protocol (`MutableSample`)

Authoritative performance & LOD standard for **`MutableSample`** targeting an **isometric Murim RPG** (1,000+ persistent world NPCs, 40–150+ visible simultaneously inside dense settlements at `4.5–22 m+` tactical zoom as well as close-up Lobby/dialogue inspection).

**Target Frame Budget:** Solid **60+ FPS on mid-range GPUs (RTX 3060 / RX 6700 XT @ 1440p TSR)** and **100–120+ FPS on AMD RX 6900 XT** in crowded towns.

---

## 1. Isometric 4-LOD Character Architecture (Verified Live Baseline)

### A. Calibrated Isometric `ScreenSize` Ladder & Lobby Zoom
- **4 LODs (`NumLODs = 4`)** enforced in `CO_MurimBase_Male`, `CO_MurimBase_Female`, and `Source/MutableSample/Mutable/MurimMutableCOBuilder.cpp`:

| LOD | `ScreenSize` | Typical Isometric Distance | Primary Optimization Goal |
| :---: | :---: | :---: | :--- |
| **LOD 0** *(Hero / Dialogue)* | **`1.00`** | `0 – 4.5 m` | Full hero fidelity: SSS Skin, Marschner+PDO Hair, Teeth SSS (for dialogue mimics), Eyelashes, 700v Chaos Cloth, KawaiiPhysics. |
| **LOD 1** *(Mid Gameplay)* | **`0.52`** | `4.5 – 9 m` | Cut body tris `-76%`, drop Hair PDO (`Marschner NoPDO`), cull `Teeth` & `Eyelashes`, keep **shared 700v Chaos Cloth Proxy** & **KawaiiPhysics**. |
| **LOD 2** *(Tactical View)* | **`0.28`** | `9 – 14 m` | Switch Skin → `M_MurimChar_Skin_LOD_Far` (`DefaultLit`, no `AgeNormalTex`), Hair → `M_Murim_Hair_LOD_Far` (1-Tex `DefaultLit`), cull `ScalpRoot` / `Eyebrows` (replaced by `BrowLOD2` mask) / `Mustache`, **disable Chaos Cloth & KawaiiPhysics (`0.00 ms` CPU)**. |
| **LOD 3** *(Crowd / Far)* | **`0.16`** | `14 m+` *(Lobby zooms to `22 m`)* | Switch Skin → `M_MurimChar_Skin_LOD3_Crowd` (`DefaultLit`, **2–3 tex**), cull `Eyes` (`-2 DC`), ultra-lean `4.5K` Body+Head + `6.4K–9.3K` clothed crowd total. |

### B. Live Measured 4-LOD Triangle & Draw-Call Budgets (Verified PIE Baseline)

| Character Configuration | LOD 0 | LOD 1 | LOD 2 | LOD 3 | Total Reduction |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **Body + Head Core** | `108.8K` | `24.8K` | `11.6K` | `4.5K` | **`-95.9%`** |
| **Male Bare (No Groom)** | `121,964` (`6 DC`) | `25,052` (`4 DC`) | `11,718` (`4 DC`) | `4,476` (`2 DC`) | **`-96.3%`** |
| **Male Bare + Full Groom** | `147,313` (`10 DC`) | `33,538` (`8 DC`) | `16,114` (`6 DC`) | `7,445` (`4 DC`) | **`-94.9%`** |
| **Male Full Crimson + Full Groom** | `137,078` (`15 DC`) | `28,569` (`13 DC`) | `13,781` (`11 DC`) | `9,348` (`9 DC`) | **`-93.2%`** |
| **Female Bare (No Groom)** | `121,964` (`6 DC`) | `25,028` (`4 DC`) | `11,716` (`4 DC`) | `4,448` (`2 DC`) | **`-96.4%`** |
| **Female HighPonytail + Full Crimson** | `126,211` (`15 DC`) | `27,139` (`13 DC`) | `12,256` (`11 DC`) | `7,951` (`9 DC`) | **`-93.7%`** |

---

## 2. Shader, Material & Static-Switch Hierarchy (Zero Overengineering)

### A. Skin 3-Tier Shader Stack (`Content/MurimSim/Characters/Materials/`)
1. **LOD 0–1 — `M_MurimChar_Skin` (Subsurface):** Uses `bIsHeadSurface` Static Switch to isolate Head vs Body texture samplers & instructions (`HeadSkin`: **650 px / 14 tex**; `BodySkin`: **634 px / 15 tex**).
2. **LOD 2 — `M_MurimChar_Skin_LOD_Far` (`MSM_DEFAULT_LIT`, 12 tex):** Drops Subsurface Scattering and drops `AgeNormalTex` (Body Age Normals capped to `1024`, saving `-8 MB`); integrates 4-channel baked painted eyebrows (`T_MH_Head_BrowLOD2_RGBA`) to replace culled eyebrow cards seamlessly.
3. **LOD 3 — `M_MurimChar_Skin_LOD3_Crowd` (`MSM_DEFAULT_LIT`, `0 MB` extra VRAM):** 2 Static Switches (`bIsHeadSurface`, `bUseModestyTopMask` → only **3 permutations** total):
   - `MI_MurimChar_HeadSkin_LOD3` & `MI_MurimChar_HeadSkin_F_LOD3`: **3 tex · 422 px** (`BaseAlbedoTex`, `BaseNormalTex`, `BrowLod2MaskTex`).
   - `MI_MurimChar_BodySkin_LOD3`: **2 tex · 394 px** (`BaseAlbedoTex`, `BaseNormalTex`).
   - `MI_MurimChar_BodySkin_F_LOD3`: **3 tex · 400 px** (`BaseAlbedoTex`, `BaseNormalTex`, `ModestyTopMaskTex`).
   - *Shader Pitfall:* `MaterialExpressionPreSkinnedPosition` is vertex-only — ALWAYS route it through `MaterialExpressionVertexInterpolator` (unnamed input pin `""`) before connecting to pixel-shader nodes!

### B. Groom 3-Tier Shader Stack + Culling
- **LOD 0:** `M_Murim_Hair_Marschner_PDO` (`MSM_HAIR`, PDO ON) — all grooms + `M_MurimChar_Teeth` SSS active.
- **LOD 1:** `M_Murim_Hair_Marschner_NoPDO` (`MSM_HAIR`, PDO OFF) — `Teeth` & `Eyelashes` culled.
- **LOD 2 & LOD 3:** `M_Murim_Hair_LOD_Far` (`MSM_DEFAULT_LIT`, 1-Tex, tuned for black hair sheen parity) — `ScalpRoot`, `Eyebrows`, `Mustache` culled at LOD 2; `Eyes` culled at LOD 3 (`-2 DC`).
- **Authoring & Rigging Rules:** Keep `bSyncAttachParentLOD = false`, NEVER auto-decimate haircard grooms, and NEVER remove `M_MurimChar_Teeth` SSS at LOD 0. *(For haircard authoring, KawaiiPhysics re-bind, and Hybrid Fit QA see [murim-char-haircard](../murim-char-haircard/SKILL.md).)*

### C. Outfits — Unified `M_MurimOutfit_PBR` (Full PBR + Tier-1 Hybrid) & 3D `SM_ClipVol_*` Masking
- **`M_MurimOutfit_PBR` across ALL 4 LODs:** Supports both **Full PBR Hero (`UseTier1Mask = 0.0`, 4 maps)** and **Tier-1 Hybrid NPC/Sect (`UseTier1Mask = 1.0`, 2 maps: `N + UtilMask`)** on ONE master shader — paired with shared `512px` seamless `_N` + `_Cav` micro-albedo textures (`/Game/MurimSim/Outfits/Shared/T_Shared_{LinenWeave,SilkWeave,LeatherGrain,BrushedMetal}_{N,Cav}`) and zone `RoughnessMin/Max`, `Metallic`, `Specular` presets from `Pipeline/outfit_material_presets.json` (`0` extra per-outfit detail files, 100% hardware mipmap streaming). **DO NOT** create a separate `M_MurimOutfit_LOD3_Crowd` shader.
- **3D Watertight `SM_ClipVol_*` (`ClipWithMesh`):** Clips covered `BodySkin` triangles across **LOD 0, 1, 2, AND 3** (`RequiredTags = ("BaseBodySkin")`), cutting clothed LOD 1–3 tris by **24–39%** with zero poke-through *(authoring & CO wiring spec: [murim-char-clothing-fit](../murim-char-clothing-fit/SKILL.md))*.

### D. Physics LOD Caps (`0.00 ms` CPU at LOD 2 & LOD 3)
- **Chaos Cloth (`UMurimClothSyncComponent`, `MaxClothLOD = 1`):** Single shared **700v QEM Proxy** active on `LOD 0` & `LOD 1` (`~1.2 ms` Shipping); disabled (`0.00 ms` CPU skinned) on `LOD 2` & `LOD 3` *(implementation & `LODMaterialMap`/`LodMap[1]` spec: [murim-char-clothing-fit/references/qa_and_rig_gates.md](../murim-char-clothing-fit/references/qa_and_rig_gates.md))*.
- **KawaiiPhysics (`ABP_MurimHair_KawaiiPostProcess`, `LODThreshold = 1`):** Active on `LOD 0` & `LOD 1`; disabled (`0.00 ms`) on `LOD 2` & `LOD 3` *(re-bind contract: [murim-char-haircard](../murim-char-haircard/SKILL.md))*.

---

## 3. Texture VRAM, Groom LOD 0 Caps & Mipmap Streaming Budget (244 Character Textures Verified)

Every character texture MUST stream with full mipmaps (**`0` `NoMipmaps`, `0` `NeverStream`** — UE 5.9 hardware mipmapping automatically steps down texel fetch resolution at LOD 1/2/3):

| Texture Domain | Verified Total VRAM | Hard LOD 0 Cap & Standard | Automated Gate |
| :--- | :---: | :--- | :--- |
| **Grooms (`161` tex)** | **`225.25 MB`** | `Hair_Attr <= 2048` (`Tangent <= 512`), `Beard`/`Goatee_Attr <= 1024` (`Tangent <= 256`), `Mustache`/`Eyebrows_Attr <= 512` (`Tangent <= 256`), `ScalpRoot` & `Eyelashes <= 512`; all `Attr`/`Tangent` linear (`sRGB = False`, `TC_BC7` / `TC_Masks`); visual-QA exceptions ONLY in `DOCUMENTED_EXCEPTIONS` | `Pipeline/scripts/ue5/check_groom_texture_budget.py` (`161/161 PASS`) |
| **Skin & Eyes (`63` tex)** | **`156.92 MB`** | Head/Body base `2048`, Body Age Normals capped **`<= 1024`** (`-8 MB`), Eye Atlas **`1024`** (`3.33 MB`), `BrowLOD2` 4-ch mask `512` | Mipmap/streaming & `MaxTextureSize` audit |
| **Hero Outfit Set (`20` tex/set)** | **`46.70 MB`** | Full PBR (`BC/N/ORM/TintMask`): Hero slots (`Torso`, `Legs`, `Head`) `2048` (`4K→2K` SSAA); compact slots (`Hands`, `Feet`) `1024` (`2K→1K` SSAA); DirectX `-Y` Normal, Linear `TC_Masks` `ORM` & `TintMask` | Blender Stage-A Bake + UE import check |
| **Tier-1 NPC/Sect Set (`10` tex/set)** | **`~9.34 MB`** *(~2.3 MB iso)* | 2-file Tier-1 Hybrid (`N` BC5 + `UtilMask` linear `TC_BC7` RGBA): `Torso`/`Legs`/`Head` `1024` (`2K→1K` SSAA), `Hands`/`Feet` `512` (`1K→512` SSAA); **5× lighter** than Full PBR via shared `512px` `_N`/`_Cav` | `bake_tier1_utilmask.py` + `qa_modular_uv` |

- **Two-Tier Groom Atlas & 2× SSAA Policy:**
  - *Existing Epic MetaHuman Grooms:* Keep per-style UV layouts; apply non-destructive UE `MaxTextureSize` caps (UE performs SSAA downsampling from 4K source and strips source data at Cook so shipped builds stay lean).
  - *ALL New Custom Murim Grooms:* MUST map haircards onto shared **Master Strand Atlases** (`T_MurimHair_Master_*` 2K / `T_MurimFacial_Master_*` 1K), baked at **2× SSAA** in `RawAssets/` and externally Lanczos-downscaled to LOD 0 target size before UE 5.9 import so neither Cooked builds nor Editor `Content/` bloat.

---

## 4. Rigid NPC Socket Gear, Accessories & Props (`scripts/perf_budget_check.py`)

When authoring rigid NPC socket accessories (weapons, hats, scabbards, waist tokens/gourds, packs) or studio props in Blender 5.2:
- **Rigid NPC Socket Gear (`SM_HQWep_*`, `SM_HQHat_*`, `SM_HQScab_*`, `SM_HQWaist_*`, `SM_HQPack_*`):** Target `600–1,400` tris, hard cap **`<= 2,200`** tris, **`<= 2–3` material slots** (critical at 100+ visible NPCs!). Classic 4-LOD chain (`100% / 58% / 28% / 12%`), hide tiny waist sockets beyond `50 m` and disable `CastShadow` on `< 15 cm` accessories.
- **UV Continuity Rule:** `0` zero-area UV faces, disconnected 1-poly UV islands **`<= 15%`**, texel spread `p90/p10 <= 1.35×` (hard-surface) / `1.65×` (organic), **`generate_lightmap_u_vs = False`** (dynamic Lumen GI).
- **Automated Blender Gate** *(resolve `$blender` from `Pipeline/pipeline_config.json`)*:
  ```powershell
  $blender = (Get-Content Pipeline/pipeline_config.json | ConvertFrom-Json).tools.blender_exe
  & $blender --background --python-exit-code 1 "path\to\Asset.blend" --python ".agents\skills\ue5-asset-optimization\scripts\perf_budget_check.py" -- --strict
  ```

---

## 5. Hard Optimization Prohibitions & Safe Edit Rules

1. **NEVER** run automatic quadric decimation on Haircard Grooms.
2. **NEVER** remove `M_MurimChar_Teeth` SSS at LOD 0 (required for dialogue expressions/mimics; culled at LOD 1+).
3. **NEVER** call `delete_all_material_expressions` on a master material already referenced by `CO_MurimBase_{Male,Female}` (orphans Mutable parameter GUIDs).
4. **NEVER** swap `Material` in-place on an existing CO `CONodeSkeletalMeshSection` if parameters changed — remove old section node and spawn a fresh one to prevent `"Node contains deprecated pins"`.
5. **ALWAYS Enable BOTH `bLockEdges = True` AND `bRemapMorphTargets = True` on Auto-LODs (`SK_Male_MH`, `SK_Female_MH` LOD 1–3, plus Morph-Bearing Outfits LOD 1–2):** `bLockEdges = True` on base characters prevents UE's Quadric Simplifier from tearing the unwelded 76-edge `HeadSkin`/`BodySkin` neck seam (keep source LOD 3 `NumOfTrianglesPercentage = 0.056` because locked `Eyelashes` stay unreduced while culled by Mutable). **`bRemapMorphTargets = True`** *(UE 5.9 defaults to `false`!)* is MANDATORY on base LOD 1–3 AND on every outfit mesh carrying `Fit_*` morphs (`Fit_UnderRobe`, `Fit_OverTorso`, `Fit_UnderHat`) so all body/face morphs, clothing `Mesh Reshape`, and modular tuck morphs persist across **LOD 0–3** instead of collapsing to 0% on LOD 1+ (keep `States["Body"].RuntimeParameters = ["PhysiqueFat", "PhysiqueMuscle"]` on both `CO_MurimBase_{Male,Female}`; note that `Curve_MurimPhysiqueFat` channel `A` intentionally attenuates `BodyMuscleDef` toward `0.0` at Heavy/Titan `PhysiqueFat >= 0.935` while `BodyBulky` `0.70` dominates).
6. **2-Loop Rework Cap:** If an asset cannot meet both visual quality and poly/draw-call budgets after 2 targeted fix loops, STOP and present concrete trade-off options to the user instead of degrading quality silently. *(For workspace code line caps see [AGENTS.md](../../../AGENTS.md).)*
