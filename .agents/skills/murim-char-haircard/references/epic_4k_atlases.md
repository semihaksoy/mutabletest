# Hair & Facial Groom Atlases, LOD 0 Texture Budget & UE 5.9 3-Tier Hair Shaders (`MutableSample`)

Companion reference to [../SKILL.md](../SKILL.md) (`murim-char-haircard`).

---

## 1. Two-Tier Atlas Workflow & Source Preservation

LOD 0 resolution caps (`Hair <= 2048`, `Beard <= 1024`, `Mustache/Eyebrows/ScalpRoot/Eyelashes <= 512`, linear `sRGB = False`, `0 NoMipmaps / 0 NeverStream`) are owned by [ue5-asset-optimization](../../ue5-asset-optimization/SKILL.md) and enforced by `Pipeline/scripts/ue5/check_groom_texture_budget.py` (`161/161 PASS`, `225.25 MB` VRAM).
- **Existing Shared UE 5.9 Hair Atlases (Preferred — `0.00 MB` Extra VRAM):** Before authoring any new custom groom, audit all candidate `Content/MurimSim/Characters/Textures/Hair/T_M_Hair_*_Attr.uasset` textures (already paired with 3-tier `MI_HE_Hair_*_Attr`, `_LOD1`, `_LOD2` Material Instances). Reusing a verified existing UE atlas adds zero VRAM and guarantees instant UE shader parity.
- **Existing Epic MetaHuman Grooms:** Keep per-style UV layouts with non-destructive UE `MaxTextureSize` caps (UE performs SSAA downsampling from 4K source and strips source data at Cook). Never overwrite original 4K source PNGs in `RawAssets/`.
- **Custom Baked Grooms (Only When No Existing UE Atlas Matches):** Map haircards onto shared **Master Strand Atlases** (`T_MurimHair_Master_*` 2K / `T_MurimFacial_Master_*` 1K), baked at **2× SSAA** in `RawAssets/04_Grooms/` and externally Lanczos-downscaled to LOD 0 target size before UE 5.9 import.

### 1.1 Mandatory Pre-Authoring UE Hair Atlas Discovery & Pixel-Density Audit

Never default blindly to `Hair_M_Layered` or `Hair_L_Straight`:
1. **Inventory Candidates:** Scan `Content/MurimSim/Characters/Textures/Hair/T_M_Hair_*_Attr.uasset` (filtering out mismatched categories such as afro/braids/mohawk/bald when authoring straight/wavy cuts) and confirm matching `MI_HE_Hair_*_Attr`, `_LOD1`, and `_LOD2` Material Instances exist.
2. **Dual Visual + Pixel-Density Screening:** Export candidate `_Attr.png` sheets read-only into a scratch/textures folder, inspect via `read_file`, and measure per-cell `peakR` / mean alpha coverage + inter-row bleed boundaries:
   - `Hair_M_Layered` top clumps are thin opposing C-hooks (`cov 0.15–0.39`) and bottom flyaways are nearly empty (`0.04–0.07`) — avoid for dense silky or lush wavy styles.
   - `Hair_L_Straight` delivers the highest silky strand density (`peakR 0.55–0.61`), but top-right clumps MUST stay at `v >= 0.635` (never down to `0.505`) to prevent bleeding into the mid-right flyaway band.
   - `Hair_M_SideSweptFringe` (`8×4` mirrored L/R `2B` wavy atlas) delivers natural wavy tufts when each cell is tightly ink-cropped (`u_span ≈ 0.092–0.105`) and mirrored per hemisphere via `flip_u = (hemi > 0)` — `audit_haircards_aaa_gate.py` `gate8` checks V root→tip orientation only, so `flip_u` keeps `0% UV_FLIP` while keeping `gate10` `uv_aspect_stretch_p90 <= 2.9` (`<= 3.60` limit) and `gate1` `dense_base_TL >= 45%` / `sparse_bottom_L3 <= 28%`.
3. **Top-2 Look-Dev Option Rule:** When two strong existing atlases offer genuinely different look-dev tradeoffs (e.g., dense straight `Hair_L_Straight` + sculpted 3D S-wave vs native wavy `Hair_M_SideSweptFringe`), build and pass `10/10` QA on both and compare side-by-side at Stage 3.5 before UE export.
4. **Live Texture Wiring Before Saving `.blend`:** Always export read-only `_Attr.png`, `_Tangent.png`, and `T_M_Cycles_ScalpRoot.png` into `RawAssets/04_Grooms/<GroomName>/textures/` and wire their paths into the Blender shader nodes BEFORE saving `.blend` so Material Preview never opens purple/missing.

---

## 2. Curated Epic Style-to-Atlas Selection Matrix

Never assign `Hair_L_Straight` uniformly across female hairstyles — match each concept to its strand silhouette:

| Concept Strand Character | Recommended Epic Atlas | Grid & V-Dir | Best Use Cases |
| :--- | :--- | :--- | :--- |
| **Silky Flowing Waves (`2B–2C`) & Soft Short Side-Swept** | `Hair_M_SideSweptFringe` (`Attr + Tangent`) | `8×4`, **Descending `V`** (Top=Root) | Swept wavy Murim bangs, half-up wavy ponytails, tousled bobs; keep `tip_scale = 0.52..0.68`, `tip_fade_start = 0.94..0.96` on short cuts. |
| **Straight-to-C-Hook Layered** | `Hair_M_Layered` (`Attr + Tangent`) | Mirrored C-hooks + lower-half wisps, **Desc. `V`** | Medium/long soft layered cuts & feathered bangs. Always reach `v_min <= 0.530` on forehead bangs (NEVER crop at `v_min ≈ 0.65`!). |
| **Deeper Waves / Curls (`2C–3A`)** | `Hair_M_BobCurly` (`Attr + Tangent`) | `8×4`, **Descending `V`** (Top=Root) | Deep wavy/curly cascades; drop-in mirrored swap with `SideSweptFringe`. |
| **Sleek Straight / Pulled-Back** | `Hair_L_Straight` (`Attr + Tangent`) | Top row `v=[0.505..0.996]` + lower-half `transition` / `flyaway` | Sleek topknots, twin loops, long straight capes. Never span a clump across `v ≈ 0.50`. |
| **Dry Spiky / Swept-Up / Wolf-Cut** | `Hair_S_SweptUp` (`Attr + Tangent`) | Spears + tufts, **Desc. `V`** | Spiky warrior manes, swept-up quiffs, 5-row wolf-cut backs (`cov_power = 0.30`). |
| **Sleek Combed / Slick-Back** | `Hair_S_SlickBack` (`Attr + Tangent`) | Band 2 `v=[0.634..0.995]`, **Desc. `V`** | Combed-back sleek styles; hide outer roots under `ScalpRoot`. |
| **Long Messy / Tousled Clumps** | `Hair_L_MessyClumps` (`Attr + Tangent`) | Multi-row clumps | Wandering martial artist long tangled cascades. |
| **Wavy / Curly Beards & Mustaches** | `Goatee_L_Wavy`, `Beard_M_Curly`, `Beard_S_Curly`, `Mustache_L_Wavy`, `Mustache_M_Curly` | Per-asset `Attr + Tangent` | Matching facial hair wave character to head hair. |

### Pixel-Verified Descending-V UV Rects (`v1 = Root`, `v0 = Tip`)

| Atlas | `cov_power` | Main (`base` / `hero` / `airy`) | Hairline `transition` (Lower-Half Sparse) | Silhouette `flyaway` (Curly 2–4 Strands) |
| :--- | :---: | :--- | :--- | :--- |
| **`Hair_L_Straight`** | `0.48` | Top row `v=[0.505..0.996]` (`u 0.004..0.988`) | `v=[0.015..0.490]`, `u∈{0.012..0.116, 0.135..0.242, 0.258..0.360, 0.382..0.488}` | `v=[0.258..0.618]` (`u 0.506..0.985`) & `v=[0.020..0.238]` (`u 0.515..0.742`) |
| **`Hair_M_Layered`** | `0.46` | L `u=0.008..0.498`, R `u=0.512..0.994`, `v=[0.525..0.992]` | `v=[0.015..0.492]`, `u∈{0.004..0.088, 0.098..0.180, 0.192..0.278, 0.288..0.368}` | `v=[0.015..0.492]`, `u∈{0.532..0.588, 0.590..0.645, 0.672..0.752, 0.772..0.855}` |
| **`Hair_M_SideSweptFringe`** | `0.46–0.48` | L Row 3 `v=[0.757..0.997]` / R Row 1 `v=[0.257..0.497]` | L Row 2 `v=[0.508..0.746]` (`u 0.010..0.244`) / R Row 0 `v=[0.008..0.246]` (`u 0.756..0.990`) | L Row 2 (`u 0.136..0.492`) / R Row 0 (`u 0.508..0.864`) |
| **`Hair_M_BobCurly`** | `0.46` | L Row 3/2 `v=[0.755..0.996]` / R Row 1/0 `v=[0.255..0.496]` | L `(0.380..0.496, 0.755..0.996)`, `(0.256..0.370, 0.505..0.746)` / R mirror | L `(0.756..0.994, 0.755..0.996)`, `(0.632..0.744, 0.505..0.746)` / R mirror |
| **`Hair_S_SweptUp`** | `0.30` | Top spears `v=[0.505..0.998]` + Mid-right tufts `v=[0.252..0.495]` | Use `airy` or `Straight`/`Layered` `transition` | Use `Straight`/`Layered` `flyaway` |
| **`Hair_S_SlickBack`** | `0.46` | Band 2 `v=[0.634..0.995]` | Use `Straight` `transition` | Use `Straight` `flyaway` |

```python
# CRITICAL 8x4 Descending-V formula (Root t=0 at TOP, Tip t=1 at BOTTOM):
v_local = (1.0 - v_top) - ((1.0 - v_top) - (1.0 - v_bot)) * t
```

---

## 3. Shader Parity — Blender Cycles+AgX ↔ UE 5.9 3-Tier Hair Shaders

- **Uniform Per-Strand Salt-and-Pepper (`SaltPepper_Mix`):** Epic `_Attr.B` saturates at `1.0` on entire clumps — NEVER threshold `Attr.B` directly!
  ```hlsl
  float strandSeed = frac(UV.x * 17.31 + Attr.b * 0.71);
  float spGain = smoothstep(-0.04, 0.05, strandSeed - (1.0 - SaltPepperMix * 0.82)) * 0.85;
  float spGate = spGain * saturate(SaltPepperMix / 0.04);
  ```
- **Blender Cycles + AgX Velvet-Silk Spec (Zero Silvery Glare):**
  - `Alpha`: `pow(Attr.R, cov_power) * vcol.R * vcol.A` (`surface_render_method = "DITHERED"`, `use_backface_culling = False`, `transparent_max_bounces = 32`)
  - `Base Color`: `Hair_Tint_RGB` (mixed with grey via `spGate`) `× clamp(MapRange(Attr.G, 0.22..0.86 → 0.54..1.28) * MapRange(Attr.B, 0..1 → 0.72..1.32) * MapRange(Tangent.A, 0..0.48 → 0.60..1.16) * vcol.B, 0.20, 1.55)`
  - `Bump`: `Height = Attr.G`, `Strength = 0.44`, `Distance = 0.0040`
  - `Roughness`: `MapRange(Attr.G, 0.20..0.88 → 0.64..0.46)` | `Specular IOR Level`: `0.048 * vcol.B` | `Anisotropic`: `0.74`
  - `Coat Weight <= 0.022 * vcol.B` (`Coat Roughness = 0.48`, warm tint `(0.68, 0.64, 0.60)`) | `Sheen Weight <= 0.040` (`Sheen Roughness = 0.56`, dark tint `(0.28, 0.26, 0.25)`)
- **UE 5.9 3-Tier Master Hair Material Stack (Verified in `Content/MurimSim/Characters/Materials/`):**
  1. **`LOD 0` — `M_Murim_Hair_Marschner_PDO`:** `MSM_HAIR`, `BLEND_MASKED`, `TwoSided = True`, `DitherTemporalAA` on `OpacityMask`, `Scatter = 0.36`, `Roughness = lerp(0.62, 0.44, Attr.G)`, `Specular = 0.42 * vcol.B`, `Tangent = normalize(float3((Tang.rg*2-1)*0.65, 1.0, 0.0))`, `Backlit = 0.55 * vcol.B`, plus Fresnel-attenuated `PDO` (`1.10..1.35 cm`).
  2. **`LOD 1` — `M_Murim_Hair_Marschner_NoPDO`:** Identical Marschner hair shading (`MSM_HAIR`) with **Pixel Depth Offset disabled** (cuts shadow/depth-prepass cost cleanly at `4.5–9 m` with zero silhouette degradation).
  3. **`LOD 2` & `LOD 3` — `M_Murim_Hair_LOD_Far`:** Ultra-lean **`MSM_DEFAULT_LIT` 1-texture** hair shader (`Attr` only, no `Tangent`, no Marschner evaluation, no PDO), calibrated for black/dark-hair sheen parity with `Marschner`.
- **Material Safety Rule:** NEVER call `delete_all_material_expressions` on any hair master material already referenced by `CO_MurimBase_{Male,Female}` (orphans Mutable parameter GUIDs). Always edit in-place or author a separate master material asset and verify `127/127 PASS` with `Pipeline/scripts/ue5/check_groom_material_parity.py`.

---

## 4. Coherent Sculpted 3D S-Wave Geometry Rules

1. **Post-Smooth Coherent 3D S-Wave Injection:** NEVER divide `wave_amp` by `n_int` inside incremental spine stepping and NEVER run Laplacian smoothing after wave displacement (it washes waves flat). Apply coherent neighbor-phased 3D S-wave **after** spine smoothing (`w_ph = s * 3.8 + tier_off ± 0.35` on back cascade; `ang * 1.65 ± 0.35` on ponytail). On outer side cards, constrain 3D wave strictly along the local surface tangent (zero outward radial spikes).
2. **Rounded Curtain Root-Arch (`╭ ╮`):** For center-parted or curtain bangs, lift strands smoothly upward and outward from the parting line before arcing down so silhouette volume matches real layered hair instead of flat diagonal triangles.
3. **Tubular Cross-Section & Smooth Subdivision:** `ridge = 0.22–0.28` (`U`-arched 3-column cross-section, `half_w >= 0.4 mm`), Catmull-Rom smooth rows (`1.6–2.2×` on Hero `LOD 0`), moderate `twist_deg = ±10–16°`.
4. **Preserve Curly Tip Width & Un-Cropped Bang Tips:** Keep curly/wavy tip taper `>= 0.76`, never truncate forehead bang UVs mid-tile (`v_min <= 0.530` Layered / `0.508` Straight; `v >= 0.635` for `Hair_L_Straight` top-right clumps).
5. **Arch-Gated Ponytail Waves:** Gate all ponytail 3D wave & flick by centerline arch `tv` (`smoothstep(0.24, 0.62, tv)`).
