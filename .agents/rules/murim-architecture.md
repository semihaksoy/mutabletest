---
trigger: always_on
description: Enforces MutableSample folder layout, Blender vs UE5 boundaries, and strict file-size/modularity rules on every task.
---

# MutableSample Workspace Standards

Always follow these placement and coding rules when creating or editing files in `MutableSample`:

1. **Strict Line Caps (Enforced by `pytest`, Zero Exceptions):**
   - `Pipeline/` (`.py`, `.html`, `.css`, `.js`): **<= 350 lines** (split into subpackages/modules before exceeding).
   - `Content/MurimSim/UI/` (`.html`, `.css`, `.js`): **<= 350 lines** across all files.
   - `Source/MutableSample/` (`.h`, `.cpp`): **<= 550 lines** across all files.
2. **Exact File Placement:**
   - Raw source art/blends/exports/QA → `RawAssets/03_Outfits/<Set>/` or `RawAssets/04_Grooms/<Groom>/` (`{concepts,source,textures,exports,qa}`). Never edit `RawAssets/02_Templates/*.blend`.
   - Blender headless workers → `Pipeline/scripts/blender/`; UE5 MCP workers → `Pipeline/scripts/ue5/` (must emit `PIPELINE_RESULT:<json>` and read roots from `Pipeline/pipeline_config.json`).
   - UE game assets → `Content/MurimSim/` only (pure root; legacy Epic starter folders removed).
   - Public C++ `UCLASS`/`USTRUCT` headers → `Source/MutableSample/`; implementations → `Source/MutableSample/{Mutable,UI,Audit}/`.
3. **Zero Legacy Paths & Zero Bundler:**
   - Never hardcode `C:\Projects\MurimSim` or machine-specific paths in `Pipeline/` or `Source/`.
   - Keep both Hub UI and Lobby UI pure HTML + semantic CSS + vanilla JS IIFE modules (no Tailwind/npm, no inline CSS/JS).
4. **Domain Split:**
   - Blender = geometry, rig, UV, bake, 3D watertight `SM_ClipVol_*` clip volumes, FBX export.
   - UE 5.9 = Mutable CO/Child-CO, 4-LOD character pipeline (`LOD 0–3`), Chaos Cloth (`700v` proxy on `LOD 0` & `LOD 1`), KawaiiPhysics (`LOD 0` & `LOD 1`), C++ Randomizer, skin/aging look-dev, runtime QA.
5. **Canonical File Naming (Zero Version Suffixes `_v2`/`_v11`):**
   - Use ONLY the 5 canonical outfit slots: `Head`, `Torso`, `Hands`, `Legs`, `Feet` (never `Boots`/`Pants`/`Helmet`).
   - Meshes: `SK_<M|F>_<Slot>_<Set>` · 3D Clip Volumes (LOD 0–3): `SM_ClipVol_<Set>_Under<Slot>_<M|F>` *(supersedes legacy LOD0-only `SK_Mask_*`)* · Textures: `T_<Set>_<Slot>_<BC|N|ORM|TintMask>` · Materials: `MI_<Set>_<Slot>` · Child-CO: `CO_<Set>_<M|F>` · Master Blends: `<set_snake>_<m|f>.blend` · Grooms: `MH_SK_Hair_<Name>`.
6. **Skill-First Single Source of Truth (Mandatory):**
   - Read the matching project skill in `.agents/skills/` BEFORE executing any workflow — do not guess or duplicate budgets, masking, shader, or QA specs:
     - Outfits, `SM_ClipVol_*` 3D `ClipWithMesh`, & LOD 0/1 Chaos Cloth → `murim-char-clothing-fit`
     - Hair/facial grooms, KawaiiPhysics, & Hybrid Fit QA → `murim-char-haircard`
     - Animations, retargeting, & seamless-loop cloth guard → `murim-anim-retarget-qa`
     - 4-LOD budgets, 3-tier Skin/Groom shaders, VRAM/texture caps, & rigid props → `ue5-asset-optimization`
     - Live UE 5.9 Editor/MCP lifecycle, `Lvl_MurimLobby` PIE driving, & Visual Red-List → `ue5-live-editor-visual-qa`
   - **Skill Authoring Guard:** Never copy-paste specs across skills or rules — add them to the single owner skill and link via relative Markdown (`SKILL.md <= 130` lines, zero hardcoded machine/user paths, registered in `AGENTS.md`; enforced by `Pipeline/verify.py`).
7. **Core Safety & Verification Gates:**
   - **Certified Stage-A Gate Chain (`HARD BLOCK` — Zero Skipped Steps):** Every Stage-A transition (`Stage 0 Plates → Step 1A Open HP → Step 1B Pre-UV LP → Step 2 UV → Step 3 4K Delight/PBR → Step 4 2K Bake`) MUST pass its 1-call certified gate in `murim_auto_tailor.stage_a_gates` (`pass == True`, `blocking_reasons == []`, matching SHA-256 certificate verified via `verify_stage_a_certificate` / `verify_preuv_pass_certificate`, and 1:1 `read_file` visual inspection of every generated sheet) BEFORE advancing to the next step; re-run Step 1B `run_universal_preuv_gate` after EVERY geometry edit (even `1–2 mm`) and NEVER export Step 1B LP for Step 2 UV except via `export_verified_preuv_fbx` after explicit user visual sign-off (see `murim-char-clothing-fit/references/stage_a_tripo_bake.md`).
   - **No Blender QuadriFlow (`HARD BAN`):** NEVER use Blender `QuadriFlow` remeshing anywhere in the pipeline (produces severe pinch clusters, bake misses, and ragged folds). Always start from Tripo's all-quad remesh and fix local defects with surgical Blender local retopology (edge-flow-preserving Coons patches, directed HP projection, rim loops).
   - **Hybrid Groom QA:** NEVER prune or edit grooms from raw 3D metrics alone — always visually inspect contact sheets first.
   - **Adversarial Visual QA & Anti-Regression Gate:** NEVER treat automated `PASS` metrics as sufficient for visual sign-off on any 3D asset (outfits, grooms, animations, PIE renders). When inspecting renders via `read_file`, actively critique every panel against the raw/HP source and reference concept — and after texture generation, ALWAYS inspect **4-view occluded blind-spots** (surfaces hidden behind cords/straps/arms/armpits/inner crotch/overlaps) via oblique close-ups and 2D UV BaseColor inspection (see `murim-char-clothing-fit`); if an automated cleanup/repair pass degrades fine geometry or shading (e.g., crushed tassels/cords/straps, new MatCap pinches, quad-ratio drop), roll back immediately and fix surgically BEFORE requesting user approval.
   - **Critical Decisions & Uncertainty Escalation:** Whenever a task involves a critical/high-impact change (destructive geometry edits, silhouette/proportion trade-offs, fallback pipeline switches, or credit-spending steps) OR when there is genuine uncertainty between viable options, STOP and ask the user with concise options + visual/metric trade-offs, then proceed strictly per the user's decision — never guess or push ahead silently.
   - **Pre-UE-Export Groom Visual Sign-Off:** After Blender haircard QA passes (`10/10`), ALWAYS show multi-angle renders to the user and get explicit approval BEFORE exporting/importing to UE 5.9 (see `murim-char-haircard`).
   - **UE 5.9 CO & Material Safety:** Always `await` CO compile (`dirty = 0`) before saving/PIE; never `delete_all_material_expressions` on CO-referenced master materials; spawn fresh section nodes instead of in-place Material swaps with deprecated pins.
   - **Working-File, Disk & Fast-Iteration Hygiene:** NEVER accumulate versioned heavy `.blend` clones (`V1..V7` with embedded multi-million-face HP) or stale trial folders (`preuv_p1..v6`) in scratch/workspace. Keep HP external/read-only (`.glb` or library-linked), overwrite ONE lightweight working LP `.blend` and ONE `qa/` folder, auto-clean `_tmp_*.png` & one-off `.py` scripts on completion, use Cycles GPU (`_enable_cycles_gpu`, never hardcoded `"CPU"`), and run targeted fast checks during intermediate edits — reserving full `2K` bake + multi-sheet certified gates for milestone sign-off (details in `murim-char-clothing-fit/references/stage_a_tripo_bake.md`).
   - **Proactive Pipeline Friction & Reusable-Script Escalation:** Without waiting for the user to ask, proactively surface a brief 1–3 line *"Sisteme ekleyelim mi?"* proposal at the end of a step/milestone (never derailing mid-edit unless actively blocking) whenever any of these trigger: (a) the same ad-hoc script, command, or manual workaround is repeated `>= 2` times, (b) a clear measurable bottleneck or bloat appears (e.g., unexpected `> 20–30 s` stall, heavy file/temp accumulation), or (c) a recurring cross-asset defect or unsafe blind-automation pattern is spotted. In every proposal, explicitly classify whether the new script/automation is **always-safe automatic** (read-only triage/diagnostics, caching, GPU, temp/orphan hygiene — never mutates assets) or **agent-supervised opt-in (`default=False` / explicit flags)** (ANY operation that edits, cuts, prunes, or alters geometry, textures, or rigs — NEVER blind auto-on), and always wait for explicit user approval before modifying permanent pipeline scripts, addons, or rules.
   - **Clean C++ Builds & Gatekeeper:** Close `UnrealEditor.exe` before `Build.bat` (zero persistent `.patch_*.dll`), and run `Pipeline\.venv\Scripts\python.exe Pipeline/verify.py` (`--fast` default; add `--build` / `--live`) after `Pipeline/`, UI, skill, or C++ changes.
