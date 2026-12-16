# Murim Base Head Landmarks & HairCard Pitfall Diagnostics (`MutableSample`)

Companion reference to [../SKILL.md](../SKILL.md) (`murim-char-haircard`).

---

## 1. Measured MetaHuman Head Landmarks (World cm, Blender 5.2.3 LTS)

### Male — `SK_Male_MH_Head` / `SK_Male_MH_Body` (`RawAssets/02_Templates/male_mh_base.blend`, `180.27 cm`)
- **Head Skin BBox:** `x ∈ [-9.54, 9.53]`, `y ∈ [-14.99, 7.49]`, `z ∈ [155.34, 180.27]`
- **Front Profile (`x ≈ 0`):** Nose tip `z = 165.06, y = -14.99` · Eyes center `z = 168.87` · Crown top `z = 180.27, y = -1.16` · Occiput `z = 170.94, y = +7.49`
- **Outer Ear Pinna (`+X`, mirror for `-X`):** `x ∈ [7.40, 9.53]`, `y ∈ [-2.50, +2.17]`, `z ∈ [163.39, 171.80]`
- **Upper Torso / Shoulders (`SK_Male_MH_Body`):** `x ∈ [-30.04, 30.04]`, `y ∈ [-13.06, +12.55]`

### Female — `SK_Female_MH_Head` / `SK_Female_MH_Body` (`RawAssets/02_Templates/female_mh_base.blend`, `168.21 cm`)
- **Head Skin BBox:** `x ∈ [-8.73, 8.72]`, `y ∈ [-12.71, 7.85]`, `z ∈ [145.36, 168.21]`
- **Front Profile (`x ≈ 0`):** Nose tip `z = 154.29, y = -12.71` · Eyes center `z = 157.78` · Crown top `z = 168.21, y = -0.06` · Occiput `z = 159.68, y = +7.85`
- **Outer Ear Pinna (`+X`, mirror for `-X`):** `x ∈ [7.40, 8.72]`, `y ∈ [-1.53, +1.46]`, `z ∈ [152.68, 160.63]`
- **Upper Torso / Shoulders (`SK_Female_MH_Body`):** `x ∈ [-27.80, 27.80]`, `y ∈ [-14.24, +9.33]`

---

## 2. Rapid Visual & Engine Diagnostic Table (Symptom → Root Cause → Fix)

| Symptom / Defect | Root Cause | Exact Fix |
| :--- | :--- | :--- |
| **Groom disappears completely at LOD 1 / LOD 2 / LOD 3 in UE 5.9** | `bSyncAttachParentLOD = true` or missing LOD 1/2 sections on groom SkeletalMesh | Enforce **`bSyncAttachParentLOD = false`** and ensure every groom carries verified LOD 0/1/2 (`130/130` grooms verified in `MutableSample`). |
| **Black hair shifts color / glows glossy grey at LOD 2–3** | `M_Murim_Hair_LOD_Far` specular/roughness mismatch vs `M_Murim_Hair_Marschner_PDO` | Match `M_Murim_Hair_LOD_Far` dark-hair sheen/roughness parity to `Marschner` and verify side-by-side in Studio & Daylight presets. |
| **Eyebrows pop/disappear abruptly switching LOD 1 → LOD 2** | Mesh eyebrows culled at LOD 2 without matching `BrowLOD2` painted skin mask | Bake all 4 eyebrow styles into 4-channel `T_MH_Head_BrowLOD2_RGBA`, sampled by both `M_MurimChar_Skin_LOD_Far` (LOD 2) and `M_MurimChar_Skin_LOD3_Crowd` (LOD 3). |
| **KawaiiPhysics stops moving hair after Mutable customization update** | Mutable transient `Body_N` meshes drop `PostProcessAnimBlueprint` | `UMurimClothSyncComponent::EnsureHairKawaiiPostProcess()` re-binds `ABP_MurimHair_KawaiiPostProcess` (`LODThreshold = 1`) on every Mutable update. |
| **Floating haircard roots on Morph Stress (`SubId_Mix` / `Heavy_Wide`)** | Rigid root drift or unseated islands | Confirm visually on Neutral Studio Contact Sheets first (hybrid QA!), then run `Pipeline/scripts/blender/seat_haircards_to_head.py` (per-island rigid root seating preserving curls & 52 morphs). |
| **High receding "Megamind" forehead** | `phi ≈ 1.00` hits `z = 170.3+`, or double alpha fade (`ScalpRoot` texture × vertex R) | Set forehead hairline `phi ≈ 1.22–1.24`; keep `ScalpRoot` vertex R `≈ 1.0` (only soft 12% rim). |
| **Boxy / mushroom upper silhouette** | Excess radial loft on `|nx| > 0.70` sides or corner `lat_flare` | Apply Vertical-Oval `|nx|` Loft Law (95–105% crown, tight sides) and taper forehead loft by `cos(a)^1.4`. |
| **Shiny grey plastic dome / silvery rim washout under Cycles AgX** | High `Coat Weight (0.14)` + white `Sheen (0.16)` + high `Specular (0.085)` | Velvet-Silk calibration: `Roughness 0.64→0.46`, `Specular = 0.048 * vcol.B`, `Coat <= 0.022`, `Sheen <= 0.040`, `Anisotropic = 0.74`. |
| **Square bald notch or boomerang card around ear** | 90° box clamp around ear or `ear_mode = "drape"` on pre-ear cards (`y < 0`) | Continuous `C1` smoothstep ear-pinna clearance (`|x| > 7.35`), never `"drape"` on pre-ear cards, plus 2 behind-ear seal locks (`y = 1.48–1.56`). |
| **Upside-down strands on 4K Epic MetaHuman cards** | Mapping `t = 0→1` with ascending `V` instead of Epic's descending `V` | Map root (`t=0`) to TOP of cell `(row+1)/4` and tip (`t=1`) to BOTTOM `row/4`. |
| **Horizontal antenna twigs poking out of ponytail top** | 3D wave/flick driven by local `u_l` on short outer ponytail cards | Gate ALL ponytail 3D wave & flick by centerline arch `arch_gate = smoothstep(0.24, 0.62, tv)`. |
| **Flat dark horizontal bar behind wispy bangs** | Inner bang cards cropped mid-tile (`v_min ≈ 0.65`) with opaque bottom alpha | Reach true wispy tip floor (`v_min <= 0.530` Layered / `0.508` Straight), fade inner alpha `t = 0.48→1.0` to `0.0`, stagger lengths `±5 mm`. |
| **Hair polygons clipping skull even when all vertices are `+1.5 mm` outside** | Flat polygon chord cuts convex skull dome | Run iterative polygon-polygon `BVHTree.overlap == 0` against FULL head mesh across `Basis` + extreme deformed morphs. |
| **Headless Blender BVH audit reporting false `0` overlaps on hidden grooms** | Hidden child hair under `0.01`-scale `root` keeps stale Identity `ob.matrix_world` | Transform hidden child hair coordinates using `arm.matrix_world` (`0.01` scale), never `ob.matrix_world`. |
| **Collapsed `(0,0)` accessory UV, `ScalpRoot` OOB UV, or stray loose verts** | Procedural tie rings missing unwrap or spherical wrap exceeding `[0,1]` | `rig_and_export_haircards_ue59.py` clamps `ScalpRoot` UV to `[0.005, 0.995] × [0.05, 0.88]`, PCA-unwraps collapsed `M_Acc_*` UVs, and purges loose verts. |
| **`LOD 1` hair failing Gate 5 (arch facets `>18°`) or Gate 6 (inverted flow)** | Aggressive decimation flattening tight ponytail arches | NEVER auto-decimate! Use `row_keep_ratio = 0.72`, `prune_flyaway_frac = 0.0`, `min_rows = 5`, `width_boost = 0.06` + `ScalpRoot` decimate (`LOD 1 <= 8.5K`, `10/10 PASS`). |

---

## 3. Active `MutableSample` Groom Scripts (`Pipeline/scripts/`)

- **Blender (`Pipeline/scripts/blender/`):**
  - `align_tripo_hair_mold.py` (`hair_mold/`) — Align Tripo Clay Hair Mold & seal occiput/nape holes
  - `rig_and_export_haircards_ue59.py` (`hair_rig/`) — Rig (`hair_tail_01..05`), 52 morphs + `Fit_UnderHat`, haircard `LOD 1`, UV repair & FBX export
  - `seat_haircards_to_head.py` — Non-destructive per-island rigid root seating onto Base `HeadSkin` (preserves curls & morphs)
  - `audit_haircards_aaa_gate.py` (`hair_audit/`) — 10-Gate AAA HairCard QA auditor + visual renders
- **UE 5.9 MCP (`Pipeline/scripts/ue5/`):**
  - `check_groom_texture_budget.py` — Automated LOD 0 Groom `MaxTextureSize` (`2048/1024/512`), `sRGB = False` & mipmap/streaming gate (`161/161 PASS`, supports `--apply`)
  - `check_groom_material_parity.py` — Automated Marschner / NoPDO / LOD_Far & `ScalpRoot` parity gate (`127/127 PASS`)
  - `run_groom_fit_audit.py` (`groom_audit_ue_ops.py`, `groom_audit_contact_sheet.py`) — Hybrid 3D (`AuditLiveGroomFit3D`) + Neutral Studio Contact Sheet QA
  - `run_hair_runtime_qa_gate.py` — Live PIE hairline & headgear-hide QA
