# Murim Character Forge — Pipeline Architecture & Single Source of Truth

This project (`MutableSample`) is a **self-contained Character / Outfit / Groom / Animation Studio** with **zero external dependency on `MurimSim`**. All engine assets live under `/Game/MurimSim/...` so the entire character kit can be migrated cleanly into `MurimSim` later with zero broken references.

## 1. Strict Responsibility Boundaries

| Domain | Owns (Single Source of Truth) | Strictly Forbidden |
| :--- | :--- | :--- |
| **Blender (`RawAssets/`, `scripts/blender/`)** | Read-only base templates (`02_Templates/`), garment modeling/retopo/UV/PBR/TintMask bake, Male→Female transfer, BVH 5-ray cone `RemoveMesh` masks, hair mold→groom/haircard→KawaiiPhysics rig, FBX export | Character randomization / DNA, skin/age/makeup/dye look-dev, body-morph garment variants (always fit on Normal Base `PhysiqueFat=0.5`), Chaos Cloth/KawaiiPhysics gameplay QA, manual Z-box mask slicing |
| **Unreal Engine 5.9 (`Content/MurimSim/`, `Source/MutableSample/`)** | Mutable CO assembly (Base CO + Child CO `ObjectGroup` for 50+ sets), Master Materials (Skin/Complexion8/Elder75/Iris9/Makeup/Marschner Hair/3-ch Dye), Chaos Cloth & KawaiiPhysics, C++ deterministic NPC randomizer, live animated 3D QA (`ExposedMaskBoundary` + Cloth + Penetration) | Editing source meshes/UVs/skin weights in-engine, manual mask cutting, hand-wiring 50 outfits into one monolithic CO graph |
| **Pipeline Hub (`Pipeline/hub/`)** | `asset_manifest.json` catalog, concept & QA gallery, live filesystem watcher (`STALE` detection), single/batch job runner (Blender CLI & UE 5.9 MCP), creating new standardized set/groom folders | Mesh geometry editing, rendering, heavy binary storage inside Git |
| **Cascadeur / Mocap (`RawAssets/04_Animations/`)** | `Master_Rigs` (`.casc` + AnimBase FBX), `Raw_Mocap` FBX/BVH, `Work_Cascadeur` AutoPhysics/Fulcrum cleanup, `Exports_UE5` animation FBX | Storing multi-GB raw video captures inside Git (keep raw video outside repo) |

## 2. Directory Layout

```text
MutableSample/
├── Content/MurimSim/           # UE5 .uasset ONLY (mirrors RawAssets categories)
├── Source/MutableSample/       # Modular C++ (Mutable/, UI/, Audit/, Randomizer, Cloth)
├── RawAssets/                  # (.gitignore) Self-contained DCC sources
│   ├── 02_Templates/           # READ-ONLY master .blend templates
│   ├── 03_Outfits/<SetName>/   # concepts/, source/, textures/, exports/, qa/
│   ├── 04_Grooms/<Name>/       # concepts/, source/, textures/, exports/, qa/
│   └── 04_Animations/          # Master_Rigs/, Raw_Mocap/, Work_Cascadeur/, Exports_UE5/, Previews/
└── Pipeline/                   # (Git-tracked) Standalone orchestration & active workers
    ├── AGENTS.md               # <120-line AI quick-map (read first!)
    ├── pipeline_config.json    # Tool paths & relative roots
    ├── manifests/              # Standard asset_manifest.json per outfit/groom/anim pack
    ├── scripts/{blender,ue5,cascadeur}/
    └── hub/{server,web,tests}/
```

## 3. Coding & Token-Minimization Standards

1. **File size caps:** Python & Frontend (HTML/CSS/JS) **80–350 lines** hard max; C++ implementation files **300–550 lines** target.
2. **Module header:** Every Python/JS file starts with a 1-line purpose + `Exports:` summary.
3. **Zero hard-coded external paths:** Every script accepts CLI args or reads `Pipeline/pipeline_config.json`.
4. **Standard worker stdout:** Every pipeline worker prints `PIPELINE_RESULT:<compact_json>` as its final line so both Hub and AI parse concise structured results instead of thousands of log lines.
5. **Zero-bundler Web UI:** Pure HTML5 + semantic CSS (`tokens/layout/components/animations.css`) + modular vanilla JS — offline, 0 build step, low token footprint.
