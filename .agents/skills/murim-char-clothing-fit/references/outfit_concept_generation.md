# `MutableSample` Modular Outfit Concept & Folder Hygiene Reference

Companion reference to [../SKILL.md](../SKILL.md) (`murim-char-clothing-fit`).

---

## 1. Stage 0A — Master Concept Sheet (`0` Tripo Credits)

- Convert **1–5 raw reference images** (manhwa panels, sketches, screenshots) into ONE 2K 2-Row Master Concept Sheet (`RawAssets/03_Outfits/<SetName>/concepts/<Set>_Master_Concept.png`):
  - **Top row:** 5 full-body `~35°` A-Pose **invisible hollow mannequin** turnaround views (`3/4 Front-Left`, `Left ->`, `Front`, `Right <-`, `Back`, ZERO human head/face/hair/hands) on dark neutral studio charcoal backdrop.
  - **Bottom row:** 5 square macro fabric/seam/fastening close-ups showing raw slub-linen yarns, stitching, leather grain, and dye mottling (ZERO skin/face/hands).
- Keep photorealistic Song/Ming live-action wardrobe look (strip weapons/claws/VFX/speech bubbles).
- **Mandatory Gate:** Visually inspect via `read_file` and get explicit user approval before splitting into modular `2×2` sheets.

## 2. Stage 0B — Approved Master → 5 Modular `2×2` Turnarounds (`0` Tripo Credits)

- Generate standalone `2048×2048` `#FFFFFF` orthographic 4-view sheets (`FRONT | LEFT <- | RIGHT -> | BACK`) for the 5 canonical slots (`Torso`, `Head`, `Legs`, `Feet`, `Hands`) named `<Set>_<Slot>_4View.png` inside `RawAssets/03_Outfits/<SetName>/concepts/`.
- **Single-Piece Default for `Feet` & `Hands`:** Generate ONE right boot (`Feet`) and ONE left glove/forearm wrap (`Hands`, strictly weapon/claw-free) for 2× Tripo voxel/UV density and zero opposing-side-profile errors; mirror along X in Blender (`Scale X = -1` + flip normals) for a mathematically symmetrical Left+Right pair.
- **Tripo Side-Camera Law:** `left` plate must face `<-`, `right` plate must face `->`, `height_drift <= 3%`, `border_white >= 99%`.
- **Mandatory Gate:** Visually inspect all 5 sheets via `read_file` and get explicit user approval before spending Tripo Studio credits.

---

## 3. Post-Approval Tripo Studio Handoff (Gold-Standard Stage-A — See `stage_a_tripo_bake.md`)

- **Step 1A — Sculpt & Open HP (`~15` cr):** `tripo_multiview_to_model` (`texture=false`) → open caps + Interior X-Ray/Cutaway audit (`0` cr).
- **Step 1B — Calibrated Quad Remesh (`quad=true`):** Compute `face_limit` continuously from Step 1A open HP surface area (`~7,300 tris/m²` inside hard slot caps: `Torso <= 16.5K`, `Legs <= 8.5K`, `Head <= 4.5K`, `Feet <= 3.5K`, `Hands <= 2.5K`; Full Set `<= 35.5K`) → cut caps, keep largest shell, run pre-UV topology/shading repair + 0-cr 2K Normal Bake dry-run + 1:1 visual audit.
- **Step 2 — Quad-Preserving Smart UV:** Export clean open LP as **native `.fbx`** (NEVER `.glb`) → `tripo_import_model(skip_normalization=true, use_original_uv=false)` → `tripo_uv_unwrap` → verify `0.000 mm` drift, `>= 99%` quads, `cov >= 62%`, `0` flips/OOB/smear + 1:1 UV Checker.
- **Step 3 — 4K `detailed` Delight Texture + PBR:** `tripo_texture_model(texture_quality="detailed", delight=true, texture_alignment="geometry", images=...)` → `tripo_generate_pbr` → download native `.fbx` (`0` export cr) → verify 4× `4096×4096` maps, Directional Delight `< 3 sRGB`, and 1:1 PBR + Unlit Emission + Macro + UV-Boundary sheets.
- **Step 4 — Adaptive Custom Cage 4K→2K Cycles Bake (`0` cr):** Run `murim_auto_tailor.stage_a_adaptive_bake.bake_stage_a_adaptive(...)` → pass all 5 Bake/SSOT PBR gates + 1:1 Clay-Normal & PBR audit → generate 3-ch RGB dye mask via `Pipeline/scripts/blender/generate_dye_tintmask.py`.

---

## 4. Mandatory Outfit Folder Hygiene Contract (`RawAssets/03_Outfits/<SetName>/`)

Keep `RawAssets/03_Outfits/<SetName>/` strictly aligned with Pipeline Hub (`Pipeline/manifests/outfits/<set_snake>.json`) and zero version suffixes (`_v2`, `_final`, `_new`):

- **`concepts/`:** `<Set>_Master_Concept.png` and `<Set>_<Slot>_4View.png` (delete `_tmp_gate_a/`, `*_PREUPLOAD_CHECK.png`, and scratch previews once Tripo intake completes).
- **`source/`:**
  - `<set_snake>_m.blend` and `<set_snake>_f.blend` (master Blender assemblies)
  - `source/bake/<Set>_<Slot>_baked.blend` (Stage-A Material-Preview archives)
  - `source/raw/<Set>_<Slot>_highpoly.glb` & `raw_tripo_<set>_<slot>.fbx` (untouched source geometry)
- **`textures/`:** Final calibrated 2K PBR + 3-ch Dye maps ONLY: `T_<Set>_<Slot>_BC.png`, `_N.png`, `_ORM.png`, `_TintMask.png` (delete intermediate `textures_tripo_raw/` once baked).
- **`exports/`:**
  - `SK_<M|F>_<Slot>_<Set>.fbx` (modular skeletal garments)
  - `ClipVolumes/SM_ClipVol_<Set>_Under<Slot>_<M|F>.fbx` (watertight 3D LOD 0–3 clip volumes)
- **`qa/`:** Final verified QA contact sheets & JSON reports only.
