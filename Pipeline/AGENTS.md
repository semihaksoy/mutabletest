# Pipeline AI Quick-Map (`MutableSample/Pipeline`)

Read this file first before touching any Pipeline or Hub code. Zero dependency on `C:\Projects\MurimSim`.

## Golden Rules
- **Max file size:** Every `.py`, `.html`, `.css`, `.js` file across ALL of `Pipeline/` is strictly **<= 350 lines** (enforced by `pytest`). Keep top-of-file 1-line purpose + `Exports:`.
- **No hard-coded legacy paths:** Resolve roots via `Pipeline/pipeline_config.json` or CLI args (enforced by `pytest`).
- **Worker output contract:** End every Blender/UE5 worker with `PIPELINE_RESULT:<single-line-json>`.
- **Single Source of Truth:** Blender = geometry/rig/UV/bake/BVH-masks/FBX; UE5 = Mutable/look-dev/physics/randomizer/runtime-QA; Hub = manifests/watcher/jobs.
- **Read-only templates:** NEVER edit `RawAssets/02_Templates/*.blend`.
- **Zero-bundler UI:** Pure HTML + semantic CSS + vanilla JS IIFE modules (no Tailwind/npm).

## Directory Map
```text
Pipeline/
├── pipeline_config.json        # Relative roots + Blender/UE5/MCP tool paths
├── verify.py                   # Single-command verification gatekeeper (--fast / --build / --live)
├── start_hub.bat               # Double-click launcher (127.0.0.1:8787)
├── manifests/<kind>/<id>.json  # Asset manifests (outfits/, grooms/, animations/)
├── scripts/
│   ├── blender/                # Modular headless Blender 5.2 workers (every file <= 350 lines)
│   │   ├── generate_clip_volumes.py       # Watertight 3D SM_ClipVol_* generator for LOD 0-3 ClipWithMesh
│   │   ├── generate_body_remove_masks.py  + masks/{bvh_raycast, fbx_export}.py (legacy LOD0 BVH masks)
│   │   ├── generate_dye_tintmask.py       # 3-ch RGB TintMask generator (standalone or Blender)
│   │   ├── transfer_male_to_female.py     + transfer/{transfer_ops, visual_qa}.py
│   │   ├── align_tripo_hair_mold.py       + hair_mold/{alignment, conformance, scalp_holes, qa_metrics, render_views}.py
│   │   ├── rig_and_export_haircards_ue59.py + hair_rig/{mesh_builder, bone_skinning, morph_and_lod, stress_and_export}.py
│   │   ├── seat_haircards_to_head.py      # Per-island rigid root seating onto Base HeadSkin (preserves morphs & curls)
│   │   └── audit_haircards_aaa_gate.py    + hair_audit/{skin_bvh, island_metrics, flow_and_gates1_8, gate9_scalp_seams, gate10_overdraw, visual_renders}.py
│   ├── ue5/                    # Active UE 5.9 MCP / Python workers
│   │   ├── mcp_client.py                  # Shared lightweight UE 5.9 MCP HTTP client
│   │   ├── run_quick_co_health_check.py   # UE 5.9 MCP health & CO parameter check
│   │   ├── register_outfit_child_co.py    # Scalable auto Child-CO & outfit/mask/texture importer (--dry-run supported)
│   │   ├── reimport_masks_and_compile.py  # Reimport BVH mask FBXs & recompile COs
│   │   ├── run_mask_hole_anim_qa_gate.py  # 48-scenario Leave-One-Out + Animated Mask QA
│   │   ├── run_cpp_clothing_audit_ue5.py  # 22-scenario Chaos Cloth & Penetration QA
│   │   ├── run_groom_fit_audit.py         + {groom_audit_ue_ops, groom_audit_contact_sheet}.py (Hybrid 3D + visual Groom QA)
│   │   ├── check_groom_material_parity.py # Automated 79-MI Marschner shader & ScalpRoot parity gate
│   │   ├── check_groom_texture_budget.py  # Automated LOD0 Groom MaxTextureSize & sRGB budget gate (2048/1024/512)
│   │   ├── generate_4lod_summary.py       + lod_summary_render.py (Live PIE 4-LOD telemetry & master infographic)
│   │   └── run_hair_runtime_qa_gate.py    # Live hairline & headgear-hide QA
│   └── cascadeur/              # Mocap / Cascadeur batch helpers
└── hub/
    ├── server/                 # FastAPI backend (every module <= 250 lines)
    │   ├── config.py           # Loads pipeline_config.json & resolves safe paths
    │   ├── models.py           # Pydantic schemas (Manifest, Stage, FileEntry, Job)
    │   ├── stage_rules.py      # PASS/STALE/TODO/FAIL rules & stage action wiring
    │   ├── scanner.py          # Scans manifests + disk files into AssetDetail
    │   ├── watcher.py          # Watchdog live file observer -> WebSocket broadcast
    │   ├── job_builders.py     # Whitelisted CLI command builders (8 actions)
    │   ├── jobs.py             # Async job queue + WebSocket log streaming
    │   ├── actions.py          # Open Blender/Explorer, upload concept, scaffold asset
    │   ├── routes.py           # Thin FastAPI REST + WebSocket routes
    │   └── app.py              # App wiring, lifespan watcher, static web mount
    ├── web/                    # Zero-bundler modular Web UI
    │   ├── index.html          # Semantic shell (0 inline CSS/JS)
    │   ├── css/                # tokens.css, layout.css, components.css, studio_panels.css, animations.css
    │   └── js/                 # api.js, store.js, router.js, icons.js, catalog_view.js, detail_view.js,
    │                           # stepper_view.js, parts_view.js, job_drawer.js, modals.js, app.js
    └── tests/                  # Pytest API, scanner, STALE, action builders & 350-line cap gates
```

## Quick Commands
- **Single-Command Verify Gatekeeper:** `Pipeline\.venv\Scripts\python.exe Pipeline/verify.py` *(add `--build` for Win64 Unity C++, `--live` for UE 5.9 MCP checks)*
- **Start Hub:** `Pipeline\start_hub.bat` (serves `http://127.0.0.1:8787`)
- **Run Hub Tests:** `Pipeline\.venv\Scripts\python.exe -m pytest Pipeline/hub/tests -v`
- **Build Watertight 3D Clip Volumes (LOD 0–3):** `blender --background --python-exit-code 1 --python Pipeline/scripts/blender/generate_clip_volumes.py -- --set <SetName>`
- **Generate Live 4-LOD Master Summary Infographic:** `Pipeline\.venv\Scripts\python.exe Pipeline/scripts/ue5/generate_4lod_summary.py --outfit <SetName>`
- **Register Child-CO (Dry-Run):** `Pipeline\.venv\Scripts\python.exe Pipeline/scripts/ue5/register_outfit_child_co.py --asset-id ronin --dry-run`
- **Generate Masks:** `blender --background <set.blend> --python Pipeline/scripts/blender/generate_body_remove_masks.py -- ...`
- **48-Scenario Mask QA:** `Pipeline\.venv\Scripts\python.exe Pipeline/scripts/ue5/run_mask_hole_anim_qa_gate.py --outfit CrimsonAssassin`
- **Hybrid Groom Fit QA (3D Scan + Contact Sheets):** `Pipeline\.venv\Scripts\python.exe Pipeline/scripts/ue5/run_groom_fit_audit.py` *(always pair 3D metrics with visual Contact Sheet review before editing/pruning grooms)*
- **Groom Material & Texture Budget Gates:** `Pipeline\.venv\Scripts\python.exe Pipeline/scripts/ue5/check_groom_material_parity.py` & `check_groom_texture_budget.py` *(use `--apply` to enforce LOD0 `2048/1024/512` caps)*
