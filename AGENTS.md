# MutableSample Project Architecture & Coding Standards (`AGENTS.md`)

Single-source architecture constitution for AI agents and developers working in `MutableSample` (UE 5.9 Mutable + Chaos Cloth + Blender 5.2 + Pipeline Hub). Zero dependency on external `C:\Projects\MurimSim` paths.

## 1. Domain Boundaries (Single Source of Truth)
- **Blender 5.2 (`RawAssets/` + `Pipeline/scripts/blender/`):** Geometry, topology, rigging/weights, UVs, texture baking, 3-ch RGB TintMask, Male→Female transfer, watertight 3D `SM_ClipVol_*` clip volumes (LOD 0–3 `ClipWithMesh`), haircard rig/export, offline mesh QA. **NEVER** author character randomization, skin aging, or runtime look-dev in Blender.
- **Unreal Engine 5.9 (`Content/MurimSim/` + `Source/MutableSample/`):** Mutable CustomizableObjects & Child-COs, 4-LOD isometric character architecture (`LOD 0–3`), Chaos Cloth (`700v` QEM proxy on `LOD 0` & `LOD 1`), KawaiiPhysics (`LOD 0` & `LOD 1`), C++ NPC randomization, aging/complexion/makeup look-dev, runtime Lobby WebUI, live PIE 3D QA.
- **Pipeline Hub (`Pipeline/hub/`):** Manifests, live file watcher, STALE/PASS tracking, whitelisted Blender & UE5 MCP job execution.
- **Read-Only Templates:** NEVER overwrite or strip `RawAssets/02_Templates/*.blend`.

## 2. Where New Files Must Go
| New File Type | Exact Target Directory | Notes |
|---|---|---|
| New Outfit raw assets | `RawAssets/03_Outfits/<SetName>/{concepts,source,textures,exports,qa}` | Register manifest in `Pipeline/manifests/outfits/<id>.json` |
| New Groom raw assets | `RawAssets/04_Grooms/<GroomName>/{concepts,source,textures,exports,qa}` | Register manifest in `Pipeline/manifests/grooms/<id>.json` |
| New Mocap / Cascadeur | `RawAssets/04_Animations/{Master_Rigs,Raw_Mocap,Work_Cascadeur,Exports_UE5,Previews}` | Manifest in `Pipeline/manifests/animations/` |
| New Blender CLI / helper | `Pipeline/scripts/blender/<script>.py` + `<subpkg>/*.py` | Emit `PIPELINE_RESULT:<json>`; paths via CLI/config |
| New UE 5.9 MCP worker | `Pipeline/scripts/ue5/<script>.py` | Reuse `mcp_client.py`; emit `PIPELINE_RESULT:<json>` |
| New Hub server module | `Pipeline/hub/server/<module>.py` | Thin routes; command builders in `job_builders.py` |
| New Hub Web UI file | `Pipeline/hub/web/{css,js}/<file>` | Zero-bundler: pure HTML + semantic CSS + vanilla JS IIFE |
| New UE game asset | `Content/MurimSim/{Outfits,Characters,Mutable,Lobby,Animations,Maps,UI}/` | Pure `Content/MurimSim/` only (legacy starter folders removed) |
| New In-Game Lobby UI | `Content/MurimSim/UI/{css,js}/<file>` | Zero inline CSS/JS in HTML |
| New C++ public header | `Source/MutableSample/<Class>.h` | Public `UCLASS`/`USTRUCT`/`UFUNCTION` headers stay at root |
| New C++ implementation | `Source/MutableSample/{Mutable,UI,Audit}/<Module>.cpp` | One responsibility per file |

## 3. File Size Caps & Code Standards (Enforced by `pytest`, Zero Exceptions)
- **`Pipeline/` (`.py`, `.html`, `.css`, `.js`):** Hard cap **`<= 350` lines** per file; zero hardcoded `C:\Projects\MurimSim` paths. Start every file with a 1-line purpose + `Exports:` comment/docstring.
- **`Content/MurimSim/UI/` (`.html`, `.css`, `.js`):** Hard cap **`<= 350` lines** per file (zero grandfathered exceptions). Zero inline `<style>` / `<script>`.
- **`Source/MutableSample/` (`.h`, `.cpp`):** Hard cap **`<= 550` lines** per file (zero grandfathered exceptions). Never define `TAutoConsoleVariable` in headers. Always follow IWYU include order.
- **UE 5.9 C++ Builds:** Never rely on Live Coding `.patch_*.dll` for permanent changes. Stop `UnrealEditor.exe` and compile cleanly with `Build.bat MutableSampleEditor Win64 Development -Project=".../MutableSample.uproject" -WaitMutex -FromMsBuild`.

## 4. File Naming Convention (Mandatory for All New Packs & Assets)
Use the **5 canonical outfit slot tokens** everywhere (`Head`, `Torso`, `Hands`, `Legs`, `Feet` — never `Boots`/`Pants`/`Helmet` in final filenames) and zero version suffixes (`_v11`, `_final`, `_new`):

| Asset / File Type | Canonical Pattern | Example |
|---|---|---|
| Concept Master / Part 4-View | `<Set>_Master_Concept.png` · `<Set>_<Slot>_4View.png` | `WudangJade_Torso_4View.png` |
| Master Blender Assembly | `<set_snake>_<m\|f>.blend` (in `source/`) | `wudang_jade_m.blend` |
| Stage-A Bake / High-Poly (Archive) | `<Set>_<Slot>_baked.blend` (`source/bake/`) · `<Set>_<Slot>_highpoly.glb` (`source/raw/`) | `WudangJade_Feet_baked.blend` |
| Exported Outfit Mesh (FBX / `.uasset`) | `SK_<M\|F>_<Slot>_<Set>` | `SK_M_Feet_WudangJade` |
| Exported 3D Clip Volume (LOD 0–3, FBX / `.uasset`) | `SM_ClipVol_<Set>_Under<Slot>_<M\|F>` *(replaces legacy LOD0-only `SK_Mask_*`)* | `SM_ClipVol_WudangJade_UnderFeet_M` |
| PBR & RGB Dye Textures (PNG / `.uasset`) | `T_<Set>_<Slot>_<BC\|N\|ORM\|TintMask>` | `T_WudangJade_Torso_TintMask.png` |
| Outfit Material / Instance | `M_MurimOutfit_PBR` · `MI_<Set>_<Slot>` | `MI_WudangJade_Torso` |
| Child CustomizableObject | `CO_<Set>_<M\|F>` | `CO_WudangJade_M` |
| Hair / Groom SkeletalMesh | `MH_SK_Hair_<Name>` · `MH_SK_Beard_<Name>` | `MH_SK_Hair_Murim_HighPonytail_01` |
| Animation / AnimBP | `AS_<Pack>_<Clip>` · `ABP_<Name>` | `AS_GASP_Run`, `ABP_MurimHair_KawaiiPostProcess` |

## 5. Project Skills (Single Source of Truth) & Verification Gate
Every workflow domain has **one authoritative owner skill** under `.agents/skills/`. Read the matching skill BEFORE authoring, optimizing, or running QA — do not duplicate or guess contracts across skills:

| Project Skill | Single-Source Ownership |
|---|---|
| [murim-char-clothing-fit](.agents/skills/murim-char-clothing-fit/SKILL.md) | Stage 0–D modular outfit pipeline, Body-First slot contracts, watertight 3D `SM_ClipVol_*` (`ClipWithMesh`, `BaseBodySkin`), LOD 0/1 shared `700v` Chaos Cloth Proxy (`LODMaterialMap`, `LodMap[1]`, `bAllowCPUAccess`), Blender L1–L12 + 48/22-scenario PIE QA |
| [murim-char-haircard](.agents/skills/murim-char-haircard/SKILL.md) | Hair/beard/mustache/eyebrow/eyelash hair-card authoring, Tripo clay mold, `hair_tail_01..05` + KawaiiPhysics re-bind, `bSyncAttachParentLOD = false`, non-decimation rule, Hybrid 3D+Visual Fit QA & `seat_haircards_to_head.py`, Epic/Master Strand Atlas UV & Marschner shader parity |
| [murim-anim-retarget-qa](.agents/skills/murim-anim-retarget-qa/SKILL.md) | UE 5.9 MetaHuman animation retargeting (`SK_{Male,Female}_MH_Skeleton`), Cascadeur/mocap import, 16-bone swing-twist targets, 6-pass cleanup, Seamless-Loop Chaos Cloth discontinuity guard (`> 5 cm` / `> 15°`), 10 hard animation invariants |
| [ue5-asset-optimization](.agents/skills/ue5-asset-optimization/SKILL.md) | 4-LOD isometric `ScreenSize` (`1.00 / 0.52 / 0.28 / 0.16`) & tri/draw-call budgets, 3-tier Skin & Groom shaders + culling, Physics LOD caps (`MaxClothLOD = 1`, `LODThreshold = 1`), 244-texture VRAM & Groom LOD 0 `2048/1024/512` + `2× SSAA` atlas caps (`0 NoMipmaps`, `0 NeverStream`), rigid NPC socket-gear budgets (`perf_budget_check.py`), CO/material safe-edit prohibitions |
| [ue5-live-editor-visual-qa](.agents/skills/ue5-live-editor-visual-qa/SKILL.md) | Live UE 5.9 Editor ↔ headless MCP lifecycle, async `await` CO compile gate, `Lvl_MurimLobby` PIE driving (`MurimLobbyUIBridge`, `CameraActor_0`, `Rotator` kwargs, lighting honesty), unified QA runner commands, 10-point Character Visual Red-List |

- **Skill Authoring Rule (Enforced by `Pipeline/verify.py`):** Put every technical spec/table in **one** owner skill (other skills/rules link via relative Markdown paths — never copy-paste tables), keep every `SKILL.md <= 130` lines (offload deep detail to `references/`), zero hardcoded machine/user paths (resolve tools via `Pipeline/pipeline_config.json`), and register every skill in the table above.
- **Non-Negotiable Cross-Domain Invariants:** Hybrid Groom QA (NEVER prune/edit grooms from 3D metrics alone), single-file overwrite + external/read-only HP + GPU-first Cycles (zero duplicate heavy `.blend` / scratch bloat), `await` CO compile (`dirty = 0`), clean `Build.bat` with Editor closed (zero `.patch_*.dll`).
- Pipeline details: [Pipeline/AGENTS.md](Pipeline/AGENTS.md) · C++ & Build details: [Source/MutableSample/AGENTS.md](Source/MutableSample/AGENTS.md)
- Run single-command verification gatekeeper after edits (`--fast` default, `--build` + C++, `--live` + UE 5.9 MCP):
  `Pipeline\.venv\Scripts\python.exe Pipeline/verify.py`
