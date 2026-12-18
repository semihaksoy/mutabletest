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
3. **Groom Rigging, Attachment & Physics Contracts (4-LOD Shader/Culling Ladder → [ue5-asset-optimization](../ue5-asset-optimization/SKILL.md)):**
   - Follow the 3-tier Hair shader & LOD 0–3 culling stack (`M_Murim_Hair_Marschner_PDO` → `NoPDO` → `M_Murim_Hair_LOD_Far`, `BrowLOD2` painted mask at LOD 2–3, `KawaiiPhysics` `LODThreshold = 1`) defined in [ue5-asset-optimization](../ue5-asset-optimization/SKILL.md).
   - **CRITICAL UE 5.9 Pitfall — `bSyncAttachParentLOD = false`:** Keep `bSyncAttachParentLOD = false` on groom attachments so LOD 1+ grooms never vanish when parent body switches LODs (`130/130` grooms verified visible across LOD 0/1/2/3).
   - **KawaiiPhysics Re-Bind:** Mutable transient `Body_N` meshes drop `PostProcessAnimBlueprint`; `UMurimClothSyncComponent::EnsureHairKawaiiPostProcess()` automatically re-binds `/Game/MurimSim/Characters/Base/ABP_MurimHair_KawaiiPostProcess` (`LODThreshold = 1`, `TeleportRotationThreshold = 90°`) on every Mutable update.
   - **Rigid vs Dynamic Bones:** Keep `ScalpRoot`, forehead hairline, bangs, and `M_Acc_*` accessories 100% rigid on `head`; attach dynamic hanging tails (`>= 3.8 cm` off skull) to shared `hair_tail_01..05` under `head`.

4. **Atlas Discovery, Texture Caps & Master Strand Atlas Authoring (Full Budget Table → [ue5-asset-optimization](../ue5-asset-optimization/SKILL.md)):**
   - Enforce LOD 0 resolution caps (`2048/1024/512`, linear `sRGB = False`, `0 NoMipmaps`, `0 NeverStream`) via `check_groom_texture_budget.py` (`161/161 PASS`, `225.25 MB`).
   - **Mandatory Pre-Authoring Atlas Research (Zero Blind Defaults):** Before authoring cards for ANY new hairstyle, audit existing shared UE 5.9 hair atlases (`Content/MurimSim/Characters/Textures/Hair/T_M_Hair_*_Attr.uasset`, already paired with 3-tier `MI_HE_Hair_*_Attr` / `_LOD1` / `_LOD2` at `0.00 MB` extra VRAM) via both visual inspection (`read_file`) and pixel-density coverage (`peakR`, wave silhouette, row bleed margins — see [references/epic_4k_atlases.md](./references/epic_4k_atlases.md)). Never default blindly to `Hair_M_Layered` or `Hair_L_Straight`; select the best matching existing atlas (or compare top 2 candidates visually at Stage 3.5), and bake custom strands onto shared **Master Strand Atlases** (`T_MurimHair_Master_*` 2K / `T_MurimFacial_Master_*` 1K at **2× SSAA**, Lanczos-downscaled to LOD 0) only when no existing UE atlas fits.

5. **Mandatory Hybrid Groom Fit QA (NEVER Prune/Edit from 3D Metrics Alone!):**
   - Always pair automated 3D screening (`audit_haircards_aaa_gate.py` in Blender + UE 5.9 C++ `AuditLiveGroomFit3D` via `Pipeline/scripts/ue5/run_groom_fit_audit.py` across `Base`, `SubId_Mix`, `Heavy_Wide`, `Gaunt_Narrow`) with **mandatory 1:1 Neutral Studio Contact Sheet / angled debug-marker visual inspection (`read_file`)** to separate true floating/scalp defects from benign ear-pinna or nose-wing contact.
   - Fix floating haircards non-destructively via `Pipeline/scripts/blender/seat_haircards_to_head.py` (per-island rigid root seating preserving curl shape & all 52 MorphTargets), re-import to UE 5.9, `await` CO recompile, and verify live in PIE.
   - Never spend Tripo credits without explicit user approval first.
6. **Mandatory Pre-Presentation Visual Self-Critique & User Sign-Off Gate (HARD STOP Before UE Export):**
   - **Self-Critique Loop First (Before Showing the User):** Even after `audit_haircards_aaa_gate.py` passes (`10/10 PASS`), inspect EVERY full-res multi-angle render (`FRONT`, `3/4`, `SIDE`, `BACK`) 1:1 via `read_file` side-by-side against the concept reference and check the **Pre-Presentation Hair Red-List** in [references/anatomy_and_pitfalls.md](./references/anatomy_and_pitfalls.md) *(side spikes, pre-auricular/over-ear/nape skin gaps, thin part/hairline, flat wave/volume mismatch vs reference, floating cards, plastic sheen, blocky lashes/pink eyes)*. If ANY visual defect exists, fix it in Blender, re-pass `10/10` QA, and re-inspect until clean **before** presenting to the user.
   - **User Sign-Off Hard Stop:** Only after passing both `10/10` automated QA and your own visual self-critique, present the multi-angle renders in a user-facing review artifact and explicitly ask the user for approval. **NEVER** export `_LOD{0,1,2}.fbx` for UE or import into UE 5.9 without explicit user approval.

---

## 2. Active `MutableSample` Groom Production & QA Pipeline

1. **Stage 1 — Concept & Tripo Clay Sculpt Mold:**
   - Store references in `RawAssets/04_Grooms/<GroomName>/concepts/`. Obtain user-approved clay sculpt mold (`.glb`) and align/seal occiput/nape holes onto `male_mh_base.blend` / `female_mh_base.blend` via **`Pipeline/scripts/blender/align_tripo_hair_mold.py`**.
2. **Stage 2–3 — Atlas Audit, Live Texture Wiring & 3-Layer HairCard Authoring:**
   - Audit existing UE hair atlases against the concept turnaround (`1A/2B/3A` wave, strand density, cell aspect); export read-only `_Attr`/`_Tangent`/`ScalpRoot` PNGs to `RawAssets/04_Grooms/<GroomName>/textures/` and wire live image paths BEFORE saving `.blend`.
   - Linear `Col` RGBA (`R ≈ 1.0` body with soft root/tip fade, `G` = width, `B` = 3-layer AO `deep <0.50 >=35%`, `A >= 0.90`), `max_influences <= 4`, `0` loose verts, `0` OOB/collapsed UVs (`ScalpRoot` inside `[0.005, 0.995] × [0.05, 0.88]`), `0` bowtie quads, Dome Custom Normals, `overdrawP95 <= 16.0`.
   - Budgets: Hero `LOD 0` `14K–22K` (long Wuxia `20K–28K`, max `30K`), Gameplay `LOD 1` `<= 7.5K` (long `<= 8.5K`), Tactical `LOD 2` `<= 2.5K`; Beard `<= 3.0K` (long `4.5K`), Mustache `<= 2.6K`, Brow `<= 4.5K`.
   - Audit in Blender with **`Pipeline/scripts/blender/audit_haircards_aaa_gate.py`** (`--object <Mesh> --json <Out> --render-dir <Dir> --strict`, `10/10 PASS`).
3. **Stage 3.2 — Mandatory Pre-Presentation Visual Self-Critique Loop (Before Showing User):**
   - Inspect all 4 full-res renders (`FRONT`, `3/4`, `SIDE`, `BACK`) 1:1 via `read_file` against the concept reference using the Hair Visual Self-Critique Red-List ([references/anatomy_and_pitfalls.md](./references/anatomy_and_pitfalls.md)). Fix every visible flaw in Blender and re-pass `10/10` QA before moving to Stage 3.5.
4. **Stage 3.5 — Mandatory User Visual Approval Gate (HARD STOP Before UE Export):**
   - Present the self-critiqued multi-angle renders (or side-by-side top-2 atlas options) in a review artifact and ask for explicit user approval. Do **NOT** run Stage 4 UE FBX export or Stage 5 UE 5.9 import until approved.
5. **Stage 4 — Rig (`hair_tail_01..05` or `--no-tail-bones`), 52 Morphs + `Fit_UnderHat`, Haircard `LOD 1/2` & UE Export (Only After User Approval):**
   - Run **`Pipeline/scripts/blender/rig_and_export_haircards_ue59.py`** (binds to `0.01`-scale `root`, transfers all 51 morphs + `Fit_UnderHat`, clamps `ScalpRoot` UV, repairs collapsed `M_Acc_*` UVs, purges loose verts, exports verified `_LOD0.fbx`, strip-aware `_LOD1.fbx`, and `_LOD2.fbx`).
   - If any root islands float on base/morphs, run **`Pipeline/scripts/blender/seat_haircards_to_head.py`**.
6. **Stage 5 — UE 5.9 Import, 3-Tier Materials & Mandatory Automated + Visual Gates:**
   - Wire `LOD 0` (`M_Murim_Hair_Marschner_PDO`), `LOD 1` (`M_Murim_Hair_Marschner_NoPDO`), and `LOD 2/3` (`M_Murim_Hair_LOD_Far`), ensure `bSyncAttachParentLOD = false`, `await` CO compile (`dirty = 0`).
   - Run ALL 4 UE 5.9 Groom QA Gates via `Pipeline\.venv\Scripts\python.exe`:
     ```powershell
     $py = "Pipeline\.venv\Scripts\python.exe"
     & $py Pipeline/scripts/ue5/check_groom_texture_budget.py
     & $py Pipeline/scripts/ue5/check_groom_material_parity.py
     & $py Pipeline/scripts/ue5/run_groom_fit_audit.py
     & $py Pipeline/scripts/ue5/run_hair_runtime_qa_gate.py
     ```
   - Inspect Neutral Studio Contact Sheets & `LOD 0 / 1 / 2 / 3` comparisons via `read_file` following [ue5-live-editor-visual-qa](../ue5-live-editor-visual-qa/SKILL.md) to confirm hairline, black-hair sheen parity on LOD 2, eyebrow transition (`LOD 1` → `BrowLOD2` mask), and zero LOD 1+ vanishing.
