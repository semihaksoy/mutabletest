# UE 5.9 Mutable Layering, 3D Watertight ClipWithMesh Masking & 4-LOD Reference (`MutableSample`)

Companion reference to [../SKILL.md](../SKILL.md) (`murim-char-clothing-fit`). Verified directly against UE 5.9 Engine C++ source and live `CO_MurimBase_Male` / `CO_MurimBase_Female` PIE builds.

---

## 1. The 5 Official UE 5.9 Mutable Clothing Mechanisms (4-LOD Verified)

| Mutable Node / Mechanism | What It Does | `MutableSample` Usage (LOD 0–3 Verified) |
| :--- | :--- | :--- |
| **`Clip Mesh With Mesh`** (`UCONodeClipMeshWithMesh` / `UCustomizableObjectNodeModifierClipWithMesh`) | Deletes ONLY underlying triangles physically inside a closed 3D static mesh volume — **100% LOD- and UDIM-independent!** | **CANONICAL LOD 0–3 Body Masking** under `Torso`, `Legs`, `Feet` (and `Hands`) using watertight `SM_ClipVol_<Set>_Under<Slot>_<M\|F>` (`RequiredTags = ("BaseBodySkin")`). Replaces `RemoveMesh` for all multi-LOD outfits! |
| **`Clip Mesh With Plane And Morph`** (`ClipMorphPlane`) | Bone-attached plane + ellipse gizmo tapers & clips an inner cylinder cleanly inside a tight outer cuff (`MaxEffectRadius = -1.0`, `bLocalStartOffset = False`). | `Feet` clips `Pants` (`calf_l/r → foot_l/r`, `2–4 cm` deep); `Hands` clips `NormalSleeves` (`lowerarm_l/r → hand_l/r`, `2–3 cm` deep; skips `WideSleeves`). Requires **`1.2 cm` limb cut-loops**. |
| **`Remove Mesh` / `Remove Mesh Blocks`** | Strips exact-matching base-body polygons (`1e-5f * bbox_len` tolerance in `OpMeshClipWithMesh.cpp:977`). | **LOD 0 ONLY or exact-topology cases (e.g., `HideHair`, `HideBeard`)** — **NEVER** use as sole body-masking mechanism on quadric-decimated LOD 1/2/3 bodies (vertices shift and polygons stop matching!). |
| **`Clip Deform`** | Compresses underlying geometry inward without deleting it. | Hair crowns under open hats (`UnderHat` / `Fit_UnderHat`). |
| **`Mesh Reshape`** (`CONodeSkeletalMeshReshape`) | Transfers the **5 curated core body morphs** (`BodySkinny <= 0.85`, `BodyHeroic <= 1.00`, `BodyFat <= 0.85`, `BodyBulky <= 0.70`, `BodyMuscleDef <= 1.00`) from the **2-Stat Physique Controller** (`PhysiqueFat [-1..+1]`, `PhysiqueMuscle [0..1]`) onto neutral A-Pose clothing. | Driven by **3-zone linear `VertexColor` (`R = MaskWeight`)** using bone-relative bands: body-hugging & upper-thigh skirt `1.0`, tattered skirt hem tips `0.0`, rigid plates & boot toe-box (`Z <= foot_z + 2.5 cm`) `0.0`. Base body morphs lock feet (`Z <= foot_z + 1 cm`) at `0.0 mm`. |

---

## 2. Why `SM_ClipVol_*` + `ClipWithMesh` Replaced `RemoveMesh` & `ClipWithUVMask`

Verified directly in UE 5.9 Engine C++ source and PIE tests:
1. **Why `UCONodeRemoveMesh` Fails on LOD 1–3:** `OpMeshClipWithMesh.cpp:977` compares base-body vertices against the mask mesh with `1e-5f * bbox_len` exact tolerance. Quadric decimation on `SK_Male_MH` / `SK_Female_MH` LOD 1, LOD 2, and LOD 3 moves/merges vertices, leaving unclipped skin poking through pants, torso, shoulders, modesty shorts, and boots!
2. **Why `ClipWithUVMask` Fails on MetaHuman Body:** `UCustomizableObjectNodeModifierClipWithUVMask` (`Image.cpp:329`) **clamps `Coords.X` to `[0, 1]`** with zero UV wrapping. MetaHuman `BodySkin` UV0 lives on **UDIM 1002 (`u ∈ [1.0, 2.0]`)**, resulting in **0% mask coverage**!
3. **The Verified Solution — Blender 5.2 Watertight 3D Clip Volumes (`SM_ClipVol_*`):**
   - Start from the covered body shell for each slot (`UnderTorso`, `UnderLegs`, `UnderFeet` — pulled `3–5 cm` deep inside waist/boot/cuff rims so open rims never expose bare-skin slivers).
   - Build a mathematically watertight solid in Blender 5.2: **`Solidify (±0.8–1.1 cm)` → `Voxel Remesh` → `Manifold Decimate`** to **`3.4K–5.1K` tris**, asserting **`0` boundary edges and `0` non-manifold edges**.
   - Export FBXs to `RawAssets/03_Outfits/<SetName>/exports/ClipVolumes/SM_ClipVol_<Set>_Under<Slot>_<M|F>.fbx` and import to `Content/MurimSim/Outfits/<SetName>/Masks/ClipVolumes/`.
   - **Tagging Contract (CRITICAL):** Tag **ONLY** the `BodySkin` sections (`LOD 0/1`, `LOD 2`, `LOD 3`) in `CO_MurimBase_Male` and `CO_MurimBase_Female` with `("BaseBody", "BaseBodySkin")` — **NEVER tag `HeadSkin` with `BaseBodySkin`** (prevents `Torso` collar/neck volumes from clipping the chin/jaw). For **100% closed opaque full-face helmets/masks ONLY** (`FullFaceHelmet`, zero eye/mouth/ear skin openings — NEVER open-face or open-eye-slit masks), use a separate dedicated **`HeadSkin` / `FullFaceHelmet` hide rule** (hiding `HeadSkin` + eyes/teeth + `HideHair` + `HideBeard` ONLY when a sealed full-face helmet is equipped, saving ~25K+ hidden head tris and allowing sleek `~1.07–1.10×` mask proportions).
   - Wire `UCONodeClipMeshWithMesh` (for direct CO slots like Torso/Legs) and `UCustomizableObjectNodeModifierClipWithMesh` (for modifier slots like Feet) with `RequiredTags = ("BaseBodySkin")`.
   - **Proven Result (CrimsonAssassin):** 0 poke-through on LOD 0/1/2/3 across Run, CrouchWalk, and Titan Heavy (`0.95/0.95`), AND reduced clothed tris by **-37.7% at LOD 1**, **-36.6% at LOD 2**, and **-24.0% at LOD 3**.

---

## 3. Critical Layering, Rim & Deep-Clip Rules

### A. Body-First & Unified Tight-Rim Layer Ruler
- **Author EVERY slot independently onto bare `SK_*_MH_Body`** (`PhysiqueFat = 0.5`) — NEVER balloon outer layers around inner layers.
- **Tight Rimmed Cuffs (Zero Bucket Gaps):** `Feet` and `Hands` outer wall sits **`5–8 mm`** off bare skin (heavy armor `<= 10 mm`) with a **`3–5 mm` inward Rim + `1–2 cm` short inner wall** (added BEFORE Smart UV/Texture). `ClipMorphPlane` smoothly tapers inner `Legs`/`NormalSleeves` inside the tight rim (`-5 mm` inside).
- **Waist, Skirt & Hood Clearance:**
  - `TuckInPants` `Torso`: `3–5 mm` (clips `-3 mm` inside pant waist).
  - `Legs` waist outer wall: **`7–8 mm`** (`min >= 3.5 mm`, `3–4 mm` rim + `1–2 cm` inner wall, matched `spine_01/02/03` weights); baggy `Legs` (`thigh P90 > 12 mm`) requires **`Fit_UnderRobe <= 10 mm`** (`0.0` standalone, `1.0` under `LongRobe`).
  - Untucked `Torso` waist/hip: **`>= 14 mm`**; below-knee skirt & `WideSleeves`: **`>= 15–18 mm`**; Chaos Cloth A-line skirt: **`+20 mm` radial clearance** over `Fit_UnderRobe`/capsules.
  - Shoulder-descending `Head`: `Basis` `5–8 mm` (rimmed) → **`Fit_OverTorso = 1.0` `>= 20–22 mm`** over `10–15 mm` `Torso` shoulders.

### B. Deep-Inside Masking & `1.2 cm` Limb Cut-Loops
- **NEVER clip/mask flush at an open rim** (opens bare-skin slivers from bottom-up/bending angles). Keep body-hide cutoffs **`3–5 cm` deep** below pant waist & boot rims and **`2–3 cm` deep** inside glove rims.
- **NEVER use a flat world-Z cut** through bloused knee pouches — use 3D `SM_ClipVol_*` volume-inside masking so overhanging folds stay intact.
- **Limb Cut-Loops:** Slice `Legs` shins (knee→ankle) and `Torso` forearms (elbow→wrist) at **`1.2 cm`** horizontal intervals so `ClipMorphPlane` produces smooth, non-jagged cut edges.

### C. UE 5.9 CO Graph, CPU Access & Export Safety Rules
- **Neutral A-Pose & Export Hygiene:** Applied `(0,0,0)/(1,1,1)` world transform (`FBX_SCALE_NONE` on `0.01`-scale `root`). Reset **ALL `Fit_* = 0.0`** and disable **ALL `QA_Hide_*` masks** before UE 5.9 FBX export.
- **CPU Vertex Access for LOD 0 & LOD 1 Chaos Cloth Proxy:** Keep `LODInfo = "((bAllowCPUAccess=True),(bAllowCPUAccess=True),(),())"` on `CONodeSkeletalMeshObjectMake_0` in `CO_MurimBase_{Male,Female}` and `Source/MutableSample/Mutable/MurimMutableCOBuilder.cpp` so `MurimMutableClothReshapeSync` can read reshaped `PositionVertexBuffer` on both LOD 0 and LOD 1.
- **Dynamic StaticMesh Node Pin Discovery:** On `UCustomizableObjectNodeStaticMesh`, the mesh output pin is named `"WorldGridMaterial Mesh"` (not `"Static Mesh"`). Always resolve it dynamically from `ni.pins` where `direction == "Output"`.
- **Material, Deprecated-Pin & Async Compile Gates:** Keep unified `M_MurimOutfit_PBR` across LOD 0–3, spawn fresh `UCONodeSkeletalMeshSection` nodes via `co_sub.remove_nodes(co, [name])` instead of in-place Material swaps, and never `delete_all_material_expressions` on CO-referenced master materials ([ue5-asset-optimization](../../ue5-asset-optimization/SKILL.md)). Always `await` CO compilation before saving or entering PIE ([ue5-live-editor-visual-qa](../../ue5-live-editor-visual-qa/SKILL.md)).
- **Batch UE5 Edits Before CO Compile / PIE:** Group all slot imports, `MI_*` params, `SM_ClipVol_*` wiring, and Child-CO graph edits together and run **ONE** `CO` compile + PIE QA pass at the end rather than compiling/opening PIE after each minor tweak.

---

## 4. Slot-by-Slot `MutableSample` Matrix (5-Slot Contract)

| Layer Pair | Standalone Requirement (Blender) | Combined Behavior (UE 5.9 Mutable LOD 0–3) |
| :--- | :--- | :--- |
| **Body ↔ Closed Garment** | Body untouched (reversible `QA_Hide_Body_*` preview only) | Watertight 3D `SM_ClipVol_*` (`ClipWithMesh`, `RequiredTags=("BaseBodySkin")`) clips covered body across **ALL 4 LODs (`0–3`)** `3–5 cm` deep inside waist/boot rims, `2–3 cm` inside cuffs. |
| **`Legs` ↔ `Feet`** | `Legs` full-length to `foot_l`, `1.2 cm` shin cut-loops, bloused gather `>= calf_l - 7..8 cm`; `Feet` `<= calf_l - 8 cm`, tight `5–8 mm` rim (`<= 10 mm` armor). | `Outfit_Feet` runs bone-attached `ClipMorphPlane` (`2–4 cm` deep); ultra-wide Hakama (`> 20 mm`) uses `Fit_UnderBoot` or `Tag: OverBoots`. |
| **`Legs` ↔ `Torso`** | Untucked `Torso` `>= 14 mm` waist (`>= 15–18 mm` skirt); `Legs` `7–8 mm` waist (`Fit_UnderRobe = 0.0` standalone). | Zone 1 closed waist clipped via `SM_ClipVol_*_UnderTorso_*`; Zone 2 thighs KEPT VISIBLE for high kicks while `BaggyPants` triggers `Fit_UnderRobe = 1.0` (`<= 10 mm`). `TuckInPants` clips inside waist. |
| **`Torso` ↔ `Hands`** | `Torso` `NormalSleeves` taper `lowerarm + 6..8 cm` + `1.2 cm` forearm cut-loops; `Hands` tight `5–8 mm` rim (`<= 10 mm` armor), below `lowerarm_l`. | `Outfit_Hands` runs `ClipMorphPlane` (`2–3 cm` deep) on `NormalSleeves` ONLY; `WideSleeves` (`>= 15–18 mm`) flow cleanly over bracers. |
| **`Head` ↔ `Torso` / Hair** | Open-face `Head` keeps `0` overlap vs `SK_*_MH_Head` + `SK_*_MH_Body`; **100% closed opaque full-face masks ONLY** (`murim_full_face_helmet = True`) fit sleekly (`~1.07–1.10×`) with `0` overlap vs `SK_*_MH_Body` (`Basis` `5–8 mm`, `Fit_OverTorso = 0.0` standalone). | `Outfit_Torso` triggers `Fit_OverTorso = 1.0` (`>= 20–22 mm`) on over-shoulder hoods; `HairFull` / `UnderHat` (`Fit_UnderHat`) / `HideHair` + `HideBeard` govern grooms; **100% closed opaque full-face masks ONLY** trigger separate `HeadSkin` (`FullFaceHelmet`) hiding (`BaseBodySkin` stays strictly body-only). |
