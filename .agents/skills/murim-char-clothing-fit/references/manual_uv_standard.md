# Manual UV Unwrapping Standard & Hard-Fail Contract (Post-LP Step 2)

Authoritative single-source specification for authoring and certifying manual UV maps right after Step 1B LP certification (`run_universal_preuv_gate == PASS`), before Step 3/4 texturing & baking.

> **Why this is strict in `MutableSample`:** Every outfit slot renders through `M_MurimOutfit_PBR` with directional tiled micro-weave (`DetailNormalTex_{R,G,B}`, `DetailTiling = 16–22`) across 4 UE 5.9 LODs + mipmap streaming. Any zigzag UV seam, upside-down/oblique island, cross-seam UV twist, thin padding, or double-flipped DirectX green channel produces sharp sawtooth shading cliffs and directional fabric breaks in PIE.

---

## 1. Core Principles (What to Aim For)

1. **Tailoring Edge-Loop Seams:** Cut seams strictly along clean, unbroken **edge loops** matching real garment tailoring lines hidden from the primary camera (inseam, outseam, under-sleeve `-Z`, side ribs, shoulder top, under-collar/cuff/waistband, back seam). Use natural material borders (`cloth ↔ leather ↔ metal`) as seam boundaries to keep `TintMask`/`UtilMask` transitions crisp.
2. **Upright Gravity / Fabric Grain Alignment (`+Z → +V`):** Align all major `Torso`, `Legs`, and upright `Head` cloth islands vertically upright (`+Z` world UP mapped to `+V` UV UP within `<= 22°`, never upside-down) so tiled fabric weave flows consistently across every panel. On `Torso` A-pose sleeves (separated arm islands), `stage_a_uv_rules.py` automatically measures along the **3D wrist→shoulder sleeve axis** (not world `+Z`) and exempts body↔sleeve armhole junctions from cross-seam rotation cliffs to avoid geometric false positives.
3. **Uniform Texel Density & Minimal Stretch:** Unwrap with Blender 5.2 **`MINIMUM_STRETCH` (`iterations=30`)** followed by **`Average Islands Scale`** (`td_p95 / td_p05 <= 2.5×`, target `<= 1.5×`). Only unseen inner rim walls / linings may be scaled down slightly.
4. **Mipmap-Safe Padding (4-LOD Streaming):**
   - `1K`: gutter `>= 4–6 px`, border `>= 4 px`
   - `2K` *(Gate-2 canonical basis)*: gutter **`>= 8.0 px`**, border **`>= 6.0 px`**
   - `4K`: gutter `>= 14–16 px`, border `>= 10–12 px`
5. **Efficient Packing & Rectified Strips:** Target **`65–75%`** UV coverage (`>= 62%` hard floor). Rectify belts, waistbands, cuffs, collars, and trim bands into straight horizontal/vertical rectangles.
6. **DirectX (`-Y`) Normal Parity (`Blender → UE 5.9`):** All baked `T_<Set>_<Slot>_N.png` files are **DirectX (`-Y`)**. UE 5.9 MUST import them with `CompressionSettings = TC_Normalmap`, `sRGB = False`, and **`FlipGreenChannel = False`** (never double-flip!).

---

## 2. Code-Enforced 2-Layer Hybrid Hard-Fail & Scoped Waiver Matrix

Enforced automatically by **`murim_auto_tailor.stage_a_uv_rules.audit_manual_uv_standards`** inside **`run_step2_uv_gate`** (`Pipeline/scripts/blender/run_stage_a_step.py --step 2 --slot <Slot> --fail-on-block`) and on the UE 5.9 side by `outfit_ue5_import.py` + `run_outfit_surface_qa.py`. **Any single violation sets `pass = False`, writes a `FAIL` SHA-256 certificate, highlights offending edges in bright red/yellow on `stage2_uv_audit.png`, and blocks Step 3/4.**

### Layer 1 — Unwaivable Technical Hard-Fails (ZERO Exceptions, Code-Rejected If Waived)

| # | Never-Do Violation | Hard-Fail Threshold | Enforcing Module |
| :-: | :--- | :--- | :--- |
| **1** | **Upside-down major cloth island** | `|angle(ref_axis vs +V)| > 135°` on `Torso`/`Legs`/`Head` (`area >= 8%`, `coherence >= 0.50`) | `stage_a_uv_rules.py` |
| **2** | **Unapplied object transform before UV** | `|scale - 1| > 1e-4` or `|rotation| > 1e-4` | `stage_a_uv_rules.py` |
| **3** | **Flipped UV winding** | `flipped_uv > 0` | `stage_a_gates_geom.py` |
| **4** | **Overlapping UV islands** | `overlap_pct > 0.10%` | `stage_a_gates_geom.py` |
| **5** | **Zero-area, smeared, or out-of-bounds `[0..1]` UV** | `zero_area_uv > 0` or `oob_loops > 0` or `smear_uv > 0` | `stage_a_gates_geom.py` |
| **6** | **Thin mipmap padding (bleed risk)** | `min_gutter_px_2k < 8.0 px` or `min_border_px_2k < 6.0 px` | `stage_a_gates_geom.py` |
| **7** | **Bad texel density or wasted UV space** | `td_p95_p05_ratio > 2.5x` or `coverage_pct < 62.0%` | `stage_a_gates_geom.py` |
| **8** | **Quad loss (`.glb` triangulation) or drift** | `quad_pct < 99.0%` or `drift_mm > 0.05 mm` or `ngons / non-manifold / SI > 0` | `stage_a_gates_geom.py` |
| **9** | **Double-flipped DirectX Normal in UE 5.9** | `T_<Set>_<Slot>_N` has `flip_green_channel == True` | `outfit_ue5_import.py` & `run_outfit_surface_qa.py` |

### Layer 2 — Design-Sensitive Hard-Fails (Waivable ONLY After AI Visual `read_file` Inspection)

These block `pass` by default, but if **1:1 visual inspection of `stage2_uv_audit.png` via `read_file`** proves a legitimate garment/design cause, pass `--waive-uv-rules <code1,code2> --waive-reason "<evidence >= 12 chars>"` (logged permanently inside `{prefix}_stage_2_uv_cert.json`; missing/short reason or unwaivable codes are hard-rejected!):

| Rule Code (`WAIVABLE_UV_RULES`) | Hard-Fail Trigger | Legitimate Visual Waiver Examples ONLY |
| :--- | :--- | :--- |
| **`staircase_seam`** | `max_staircase_run >= 4` alternating 90° quad-corner teeth | Curved collar/armhole or conical hat brim where quad grid cannot curve along the cut (NEVER waive straight/flat front/back cloth sawtooth!) |
| **`hero_front_seam`** | `hero_front_seam_edges >= 4` on `Legs`, `Head`, or closed `Torso` | Intentional straight vertical center-front trouser seam (e.g. 4-panel tailored pants) or front-buttoned single-shell robe opening |
| **`grain_sideways`** | Major cloth island tilted `22° < |angle| <= 135°` *(upside-down `> 135°` is UNWAIVABLE!)* | Non-directional solid metal/leather armor panel rotated `90°` to achieve packing efficiency |
| **`rot_cliff`** | Vertical major-island seam (`>= 5` edges, excluding Torso armhole) with median `uvRotDiff > 35°` | Verified non-parallel structural panel junction inspected cleanly on 3D UV Checker |

> **Genus > 0 Guard:** Never blindly dissolve `< 20f` micro-islands on garments with welded loops/drawstrings/bow ties (`genus > 0`); verify topology first so closed handles can open without self-folding. Never pass `.glb` through UV transfer (permanently triangulates quads — use native `.fbx` or in-Blender UV transfer only).

---

## 3. 6-Phase Manual UV Authoring Plan (Post-LP Step 2)

### Phase 1 — Pre-UV Hygiene
- Confirm Step 1B `run_universal_preuv_gate == PASS` (`mesh_sha256` locked).
- Apply `Scale = (1,1,1)` and `Rotation = (0,0,0)`; verify `0` non-manifold verts, `0` n-gons, `0` self-intersections, outward normals, and remove stale UV layers.
- Note mesh `genus` (open handles/ties/loops).

### Phase 2 — Slot-Specific Tailoring Seam Blueprint
Mark seams strictly along continuous edge loops:
- **`Legs`:** Split into **Left Leg + Right Leg** along **inseam** (inner leg) and **outseam** (outer side) so front and back pelvis/thighs are seamless; separate **waistband** and **ankle cuffs** into horizontal strips.
- **`Torso`:** Ring-cut **armholes** + straight **`-Z` under-sleeve** seam; split torso along **side ribs** and **shoulder tops** into Front/Back; separate **waist sash/belt** and **collar trim** into straight strips; open lower **skirts** along side slits or rear gore lines.
- **`Feet`:** Ring-cut **sole perimeter** + **rear heel vertical seam**; separate upper cuff/inner wall cleanly.
- **`Hands`:** Split **palm vs. back-of-hand** along the finger/hand profile perimeter + **`-Z` underside** of forearm bracer.
- **`Head`:** Place primary seam along **back-center vertical loop** so face/front visor/hood rim is unbroken; split distinct trim bands cleanly.

### Phase 3 — Fast 3D Seam Review (Before Packing)
- Render/inspect the marked 3D seams from 4 views (`Front / Back / Left / Right`) BEFORE unwrapping/packing:
  - Zero zig-zag / staircase cuts?
  - Zero cuts across hero center-front surfaces?
  - Every closed tube (sleeve, leg, cuff, belt) has an opening seam?

### Phase 4 — Unwrap, Straighten & Gravity-Align
1. Unwrap with Blender 5.2 **`MINIMUM_STRETCH` (`iterations=30`)**.
2. Run **`Average Islands Scale`** for uniform texel density.
3. Rotate all major cloth islands (`Torso`, `Legs`, upright `Head`) to **`+Z` upright (`+V` UP, `0°`)**.
4. Rectify belts, collars, waistbands, and cuffs into straight strips.

### Phase 5 — Mipmap-Safe Packing
- Lock major cloth panels to upright `0°` (allow free rotation only on non-directional small trims/soles).
- Pack with `2K` margin **`gutter >= 8–10 px`**, **`border >= 6–8 px`**, aiming for **`65–75%`** coverage.

### Phase 6 — Certified Hard-Fail Gate & Visual Checker Sign-Off
1. Run the certified Gate-2 CLI with `--fail-on-block`:
   ```powershell
   <blender_exe> --background --python Pipeline/scripts/blender/run_stage_a_step.py -- `
     --step 2 --slot <Slot> --prefix <Set>_<Slot> `
     --lp-uv <uv_mesh.fbx|.blend> --lp-clean <step1b_clean.blend> `
     --out-dir RawAssets/03_Outfits/<Set>/qa/stage2_uv --fail-on-block
   ```
2. Inspect `<prefix>_stage2_uv_audit.png` via `read_file`: verify zero red/yellow flagged seam lines on the 2D UV layout, square undistorted upright numbers on all 4 3D UV Checker views, and `pass == True` (`blocking_reasons == []`). If a Layer-2 rule (`staircase_seam`, `hero_front_seam`, `grain_sideways`, `rot_cliff`) triggered on a visually confirmed intentional design feature, re-run with `--waive-uv-rules <code> --waive-reason "<specific visual evidence>"` so the certificate records the audited waiver cleanly.
3. After Step 4 bake & UE 5.9 import, verify `T_<Set>_<Slot>_N` has `FlipGreenChannel = False` via `Pipeline/scripts/ue5/run_outfit_surface_qa.py`.
