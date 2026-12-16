---
name: murim-char-haircard
description: >-
  End-to-end production workflow for UE 5.9 game-ready Murim 3D hair, topknot, ponytail,
  beard, mustache, eyebrow, and eyelash hair-card grooms on 92/93-bone MetaHuman characters
  (`male_mh_base.blend` / `female_mh_base.blend`) in Blender 5.2 LTS and MutableSample UE 5.9.
  Covers Tripo Clay Mold -> HairCard -> 10-Gate AAA QA -> KawaiiPhysics Rig -> 4-LOD Material
  & Culling Tiers (Marschner+PDO -> NoPDO -> DefaultLit Far), Hybrid 3D+Visual Fit QA, and
  LOD0 Texture & Master Strand Atlas Budgets (2048/1024/512 + 2x SSAA). Use whenever building,
  seating, optimizing, auditing, or importing any hair or facial groom in MutableSample.
---

# Murim Hair-Card & Facial Groom Production (`MutableSample`, UE 5.9 4-LOD)

Build, optimize, and QA-verify photoreal Murim hair & facial hair-card grooms across **Blender 5.2 LTS → UE 5.9 Mutable + KawaiiPhysics** (pilot verified: `MH_SK_Hair_Murim_HighPonytail_01` + `130/130` MetaHuman grooms across LOD 0/1/2/3, `161/161` texture budget PASS at `225.25 MB` VRAM, `127/127` material parity PASS).

**Progressive-Disclosure References (Read ONLY what your current step needs):**
- [references/anatomy_and_pitfalls.md](./references/anatomy_and_pitfalls.md) — Measured `SK_{Male,Female}_MH_Head` cm landmarks, root-cause pitfall table, and active `MutableSample` scripts.
- [references/epic_4k_atlases.md](./references/epic_4k_atlases.md) — Shared 4K Epic & Master Strand Atlases, descending-V / `transition` / `flyaway` UV rects, Cycles+AgX ↔ UE 5.9 3-Tier Hair Shader parity (`Marschner+PDO → NoPDO → LOD_Far`), and `2048/1024/512` `2× SSAA` budget rules.

---

## 1. Non-Negotiable Constraints (`MutableSample`)

1. **NEVER Run Automatic Quadric Decimation on Haircard Grooms:**
   - Standard quadric/mesh decimation tears haircard quads, collapses alpha coverage, and causes bald patches. Build groom `LOD 1` / `LOD 2` strictly via haircard-aware row reduction (`rig_and_export_haircards_ue59.py`: `row_keep=0.72, min_rows=5, width_boost=0.06`, `prune_flyaway_frac=0.0`) or Epic MetaHuman native LODs (`130/130` grooms verified with LOD 0/1/2).
2. **Read-Only Templates & Canonical `MutableSample` Paths (Zero `C:\Projects\MurimSim`):**
   - Base templates (`RawAssets/02_Templates/{male,female}_mh_base.blend`, `92` Blender / `93` UE5 `root` bones, `scale = 0.01`) are **READ-ONLY**.
   - Work strictly inside `RawAssets/04_Grooms/<GroomName>/{concepts,source,textures,exports,qa}`, register a manifest in `Pipeline/manifests/grooms/<id>.json`, and import UE assets to `Content/MurimSim/Characters/Grooms/` (`MH_SK_Hair_<Name>`, `MH_SK_Beard_<Name>`, etc.).
   - Heavy MetaHuman Hair Card `.uasset` meshes (`Content/MurimSim/Characters/Grooms/`) and 4K hair atlas textures (`Content/MurimSim/Characters/Textures/Hair/`) are `.gitignore`d and distributed via Google Drive.
3. **4-LOD Groom Material, Culling & Physics Architecture (Verified Live in `CO_MurimBase_{Male,Female}`):**

   | LOD Tier | Isometric Distance / `ScreenSize` | Hair Master Material | Active Grooms & Culling Rules | Physics (`KawaiiPhysics`) |
   | :--- | :---: | :--- | :--- | :---: |
   | **LOD 0** *(Hero)* | `0–4.5 m` · `1.00` | `M_Murim_Hair_Marschner_PDO` *(Marschner + PDO)* | **ALL ON:** Hair, ScalpRoot, Beard, Mustache, Eyebrows, Eyelashes, Teeth (SSS — kept for dialogue mimics!) | **ON** (`ABP_MurimHair_KawaiiPostProcess`) |
   | **LOD 1** *(Mid)* | `4.5–9 m` · `0.52` | `M_Murim_Hair_Marschner_NoPDO` *(Marschner, PDO OFF)* | **CULLED:** `Eyelashes`, `Teeth`. Hair, ScalpRoot, Beard, Mustache, Eyebrows stay ON. | **ON** (`LODThreshold = 1`) |
   | **LOD 2** *(Tactical)* | `9–14 m` · `0.28` | `M_Murim_Hair_LOD_Far` *(`MSM_DEFAULT_LIT`, 1-Tex, black sheen parity)* | **CULLED:** `ScalpRoot`, `Eyebrows` *(replaced by baked 4-ch `T_MH_Head_BrowLOD2_RGBA` in Skin LOD_Far!)*, `Mustache`. Hair & Beard stay ON. | **OFF** (`0.00 ms`) |
   | **LOD 3** *(Crowd)* | `14 m+` · `0.16` | `M_Murim_Hair_LOD_Far` *(`MSM_DEFAULT_LIT`, 1-Tex)* | **CULLED:** `Eyes` (`-2 DC`). Hair & Beard stay ON (`M_MurimChar_Skin_LOD3_Crowd` keeps `BrowLOD2` painted brows!). | **OFF** (`0.00 ms`) |

   - **CRITICAL UE 5.9 Pitfall — `bSyncAttachParentLOD = false`:** Keep `bSyncAttachParentLOD = false` on groom attachments so LOD 1+ grooms never vanish when parent body switches LODs (`130/130` grooms verified visible across LOD 0/1/2/3).
   - **KawaiiPhysics Re-Bind:** Mutable transient `Body_N` meshes drop `PostProcessAnimBlueprint`; `UMurimClothSyncComponent::EnsureHairKawaiiPostProcess()` automatically re-binds `/Game/MurimSim/Characters/Base/ABP_MurimHair_KawaiiPostProcess` (`LODThreshold = 1`, `TeleportRotationThreshold = 90°`) on every Mutable update.
   - **Rigid vs Dynamic Bones:** Keep `ScalpRoot`, forehead hairline, bangs, and `M_Acc_*` accessories 100% rigid on `head`; attach dynamic hanging tails (`>= 3.8 cm` off skull) to shared `hair_tail_01..05` under `head`.

4. **Hair & Facial Groom LOD 0 Texture & Two-Tier Atlas Budget (Enforced by `check_groom_texture_budget.py` — 161/161 PASS, `225.25 MB`):**
   - `Hair` (`*_Attr`): **`<= 2048`** (`Tangent <= 512`)
   - `Beard` / `Goatee` (`*_Attr`): **`<= 1024`** (`Tangent <= 256`)
   - `Mustache` / `Eyebrows` (`*_Attr`): **`<= 512`** (`Tangent <= 256`)
   - `ScalpRoot` & `Eyelashes`: **`<= 512`**
   - All `Attr`/`Tangent` maps MUST be linear (`sRGB = False`, `TC_BC7` / `TC_Masks`), with **`0` `NoMipmaps` and `0` `NeverStream`**.
   - **Two-Tier Atlas Policy:**
     - *Existing Epic MetaHuman Grooms:* Keep per-style UV layouts with non-destructive UE `MaxTextureSize` caps (4K source → SSAA downscaled & stripped at Cook).
     - *ALL New Custom Murim Grooms:* MUST map haircards onto shared **Master Strand Atlases** (`T_MurimHair_Master_*` 2K / `T_MurimFacial_Master_*` 1K) baked at **2× SSAA** in `RawAssets/` and externally Lanczos-downscaled to LOD 0 target resolution before UE 5.9 import.

5. **Mandatory Hybrid Groom Fit QA (NEVER Prune/Edit from 3D Metrics Alone!):**
   - Always pair automated 3D screening (`audit_haircards_aaa_gate.py` in Blender + UE 5.9 C++ `AuditLiveGroomFit3D` via `Pipeline/scripts/ue5/run_groom_fit_audit.py` across `Base`, `SubId_Mix`, `Heavy_Wide`, `Gaunt_Narrow`) with **mandatory 1:1 Neutral Studio Contact Sheet / angled debug-marker visual inspection (`read_file`)** to separate true floating/scalp defects from benign ear-pinna or nose-wing contact.
   - Fix floating haircards non-destructively via `Pipeline/scripts/blender/seat_haircards_to_head.py` (per-island rigid root seating preserving curl shape & all 52 MorphTargets), re-import to UE 5.9, `await` CO recompile, and verify live in PIE.
   - Never spend Tripo credits without explicit user approval first.

---

## 2. Active `MutableSample` Groom Production & QA Pipeline

1. **Stage 1 — Concept & Tripo Clay Sculpt Mold:**
   - Store references in `RawAssets/04_Grooms/<GroomName>/concepts/`. Obtain user-approved clay sculpt mold (`.glb`) and align/seal occiput/nape holes onto `male_mh_base.blend` / `female_mh_base.blend` via **`Pipeline/scripts/blender/align_tripo_hair_mold.py`**.
2. **Stage 2–3 — 3-Layer HairCard Authoring (Shared Master Strand Atlas):**
   - Linear `Col` RGBA (`R ≈ 1.0` body with soft root/tip fade, `G` = width, `B` = 3-layer AO `deep <0.50 >=35%`, `A >= 0.90`), `max_influences <= 4`, `0` loose verts, `0` OOB/collapsed UVs (`ScalpRoot` inside `[0.005, 0.995] × [0.05, 0.88]`), `0` bowtie quads, Dome Custom Normals, `overdrawP95 <= 16.0`.
   - Budgets: Hero `LOD 0` `14K–22K` (long Wuxia `20K–28K`, max `30K`), Gameplay `LOD 1` `<= 7.5K` (long `<= 8.5K`), Tactical `LOD 2` `<= 2.5K`; Beard `<= 3.0K` (long `4.5K`), Mustache `<= 2.6K`, Brow `<= 4.5K`.
   - Audit in Blender with **`Pipeline/scripts/blender/audit_haircards_aaa_gate.py`** (`10/10 PASS`) + 1:1 visual renders via `read_file`.
3. **Stage 4 — Rig (`hair_tail_01..05`), 52 Morphs + `Fit_UnderHat`, Haircard `LOD 1` & Export:**
   - Run **`Pipeline/scripts/blender/rig_and_export_haircards_ue59.py`** (binds to `0.01`-scale `root`, builds `hair_tail_01..05`, transfers all 51 morphs + `Fit_UnderHat`, clamps `ScalpRoot` UV, repairs collapsed `M_Acc_*` UVs, purges loose verts, exports verified `_LOD0.fbx` + `_LOD1.fbx`).
   - If any root islands float on base/morphs, run **`Pipeline/scripts/blender/seat_haircards_to_head.py`**.
4. **Stage 5 — UE 5.9 Import, 3-Tier Materials & Mandatory Automated + Visual Gates:**
   - Wire `LOD 0` (`M_Murim_Hair_Marschner_PDO`), `LOD 1` (`M_Murim_Hair_Marschner_NoPDO`), and `LOD 2/3` (`M_Murim_Hair_LOD_Far`), ensure `bSyncAttachParentLOD = false`, `await` CO compile (`dirty = 0`).
   - Run ALL 4 UE 5.9 Groom QA Gates via `Pipeline\.venv\Scripts\python.exe`:
     ```powershell
     $py = "Pipeline\.venv\Scripts\python.exe"
     & $py Pipeline/scripts/ue5/check_groom_texture_budget.py
     & $py Pipeline/scripts/ue5/check_groom_material_parity.py
     & $py Pipeline/scripts/ue5/run_groom_fit_audit.py
     & $py Pipeline/scripts/ue5/run_hair_runtime_qa_gate.py
     ```
   - Inspect Neutral Studio Contact Sheets & `LOD 0 / 1 / 2 / 3` comparisons via `read_file` to confirm hairline, black-hair sheen parity on LOD 2, eyebrow transition (`LOD 1` → `BrowLOD2` mask), and zero LOD 1+ vanishing.
