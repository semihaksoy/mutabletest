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
| **Stray horizontal side spikes poking past temples/ears (`FRONT` view)** | `free_bang` skull-detachment kept active past orbital eye zone (`\|x\| >= 5.6 cm`) or outward radial wave on outer side cards | Scope `free_bang` strictly to the orbital eye box (`\|x\| < 5.6 cm, y < -5.2 cm, z < z_top - 5.2 cm`) so temple cards wrap the curved skull, and keep outer-side 3D waves strictly tangential. |
| **Bare pale skin triangle above/in front of ear (`SIDE` view)** | `side_sweep` stops too high above ear helix without dedicated pre-auricular sideburn locks | Add pre-auricular sideburn locks (`a_abs ≈ 1.16–1.33`, flowing straight down `dy=0.08, dz=-0.995` at `>= 3 mm` ahead of ear cartilage) + lower over-ear `side_sweep` (`el_base ≈ 0.62–0.63`) with gentle `ear_lift` (`y > -3.6 cm`). |
| **Hair looks straight/flat despite wave parameters** | `wave_amp` divided by `n_int` during stepping or washed out by post-generation Laplacian smoothing | Apply coherent neighbor-phased 3D S-wave **after** spine smoothing, paired with rounded `╭ ╮` curtain root-arch lift. |
| **`gate9` `SHINGLE_RING_SURFACE_PIERCE` or `gate8` `UV_FLIP` on multi-layer short cuts** | Upper shingle card tips diving below lower shingle roots, or Layer 1/2 tips below the `10 mm` descending-V vote threshold | Enforce monotonic roof-tile loft (`r_h = max(r_h, lofts[0] + 0.0003 * t)`), gentle Layer 1/2 tip rise (`+3.2 / +5.2 mm`), and 6-pass KDTree coplanar deconfliction. |
| **`gate10` `UV_ASPECT_STRETCH > 3.6×` on `8×4` atlases (`SideSweptFringe`, `BobCurly`)** | Sampling full `0.125` cell width on a `v_span = 0.24` row stretches elongated card UVs | Tightly ink-crop each UV cell to `u_span ≈ 0.092–0.105` around actual strand pixels (`uv_aspect_stretch_p90 <= 2.9 <= 3.60`). |
| **Pink eyes, blocky lashes, or purple missing textures in `.blend` previews** | Template eye/lash/occlusion slots lack preview shaders and stale relative texture links are broken | Assign temporary clay eye + `Transparent BSDF` to `lash/edge/saliva/lacrimal/occlusion/tear` during preview renders (restored post-render), and wire local `textures/*.png` BEFORE saving `.blend`. |
| **`audit_haircards_aaa_gate.py` CLI argument error** | Passing nonexistent `--hair` or `--out-json` flags | Always invoke with `--object <MeshName> --json <OutJson> --render-dir <Dir> --strict`. |

---

## 2.5 Mandatory Pre-Presentation Hair Visual Self-Critique Red-List (Before Stage 3.5)

Passing `audit_haircards_aaa_gate.py` (`10/10 PASS`) is **necessary but NOT sufficient** to show renders to the user. Before presenting ANY Blender haircard preview for Stage 3.5 sign-off, open the original concept reference and all 4 full-res renders (`FRONT`, `3/4`, `SIDE`, `BACK`) via `read_file` and ruthlessly audit every item below — fix any failure in Blender and re-pass `10/10` QA **before** showing the user:

1. **Outer Silhouette & Side Spikes (`FRONT` / `3/4`):** Zero stray straight/pointed cards poking horizontally out past the temples, cheeks, or ears; outer contour wraps smoothly around the skull.
2. **Pre-Auricular, Over-Ear & Nape Skin Coverage (`SIDE` / `BACK`):** Zero pale bare-skin triangles above/in front of the ear, zero bald gaps behind the ear or along the tapered nape, and zero cards piercing ear cartilage.
3. **Parting Line, Forehead Hairline & Crown Density (`FRONT` / `3/4`):** No bald parting slit, no floating forehead bar, natural tapered wispy tips, and full crown silhouette without flat spots or "Megamind" high hairline.
4. **Reference Wave, Volume & Flow Parity (All 4 Angles):** Compare strand wave character (`1A/2B/3A`), curtain arch (`╭ ╮`), length landmarks (brow/eye/ear/nape), and overall silhouette directly against the concept turnaround — reject if noticeably flatter, thinner, or boxier than the reference.
5. **Floating / Detached Cards & Z-Fighting:** Zero detached hover strands, zero dark card-intersection flicker, and smooth shingle layering from crown to tips.
6. **Preview Material Honesty:** Neutral clay head/eyes (zero pink eyes or blocky eyelash cards), Velvet-Silk specularity (zero silver/plastic sheen), and live viewport textures wired inside the saved `.blend`.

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
