---
name: ue5-live-editor-visual-qa
description: >-
  Repeatable Live UE 5.9 Editor/MCP Lifecycle & Studio Lobby (Lvl_MurimLobby) PIE Visual QA
  Protocol for MutableSample. Covers headless-to-interactive Editor handoff, async CO compile
  gates, MurimLobbyUIBridge state driving, CameraActor_0 framing, Rotator keyword args,
  Studio lighting honesty, unified live QA runners, and the 10-Point Character Visual Red-List.
  Use whenever starting/stopping UE 5.9 Editor for MCP/PIE or visually verifying any character,
  outfit, groom, material, LOD, animation, or UI change in UE 5.9 PIE.
---

# UE 5.9 Live Editor Lifecycle & Studio Lobby Visual QA Protocol (`MutableSample`)

Always verify visual fidelity inside the **live interactive Unreal Engine 5.9 Editor (`Lvl_MurimLobby` PIE)** — full Lumen GI, VSM shadows, TSR, ACES tone-mapping, live Mutable composition, live Chaos Cloth, and live KawaiiPhysics — via `unreal-mcp` (`http://127.0.0.1:8000/mcp`), `Pipeline\.venv\Scripts\python.exe`, and `read_file` on captured PNGs.

---

## 1. Clean Headless ↔ Interactive UE 5.9 Editor Lifecycle

1. **C++ Build Handoff:** Close `UnrealEditor.exe` cleanly before compiling (never rely on Live Coding `.patch_*.dll`), then run `Pipeline\.venv\Scripts\python.exe Pipeline/verify.py --build` *(full `Build.bat` command & C++ layout: [Source/MutableSample/AGENTS.md](../../../Source/MutableSample/AGENTS.md))*.
2. **Launching Interactive UE 5.9 Editor with Built-in MCP:**
   - Launch `UnrealEditor.exe` (path from `Pipeline/pipeline_config.json`) pointing at `MutableSample.uproject` with `-ModelContextProtocolStartServer -ModelContextProtocolPort=8000`.
   - Wait for `http://127.0.0.1:8000/mcp` to respond and asset registry / shader compilation to drain before entering PIE (`AssetRegistry.wait_for_completion()`).
3. **Async CO Compilation Gate (CRITICAL):**
   - `co_sub.compile_customizable_object(co, True)` is **asynchronous**!
   - ALWAYS `await` compile completion before saving packages (`dirty = 0`) or entering PIE — otherwise PIE renders stale CO data or crashes on mid-compile meshes.
4. **PIE-Mode Save Guard, MCP Python Hygiene & Heavy Auto-LOD Timeouts:**
   - **Exit PIE Before Saving:** UE 5.9 rejects `save_loaded_asset` / `save_dirty_packages` while PIE is running (`The Editor is currently in a play mode`). Always call `les.editor_request_end_play()` and wait for `not les.is_in_play_in_editor()` BEFORE saving assets.
   - **MCP Python Top-Level Imports:** Keep all `import` statements at the top level of UE MCP `exec_python` scripts (inline imports inside blocks raise `ValueError: imports must be at the top level of the script`).
   - **Heavy Base Auto-LOD Rebuilds (`bRemapMorphTargets = True`):** Rebuilding LOD 1–3 across 75–78 morph targets on `SK_Male_MH` / `SK_Female_MH` takes several minutes per mesh — run one gender per MCP call with `timeout >= 600 s` instead of batching both in a single 360 s call.
5. **Before Committing / Closing Session:**
   - Save all modified packages (`dirty = 0`), exit PIE cleanly, and close `UnrealEditor.exe` (`exit code 0`) before running final git checks or `--build`.

---

## 2. `Lvl_MurimLobby` PIE Framing & State-Driving Rules (Verified Pitfalls!)

Never fight the Studio Lobby's native C++ watchdog or camera initialization:

1. **Always Drive State Through `MurimLobbyUIBridge` (NEVER Raw `body.play_animation()`):**
   - `EnsureStudioAnimationIntact` in `Source/MutableSample/UI/MurimLobbyWebUI_CameraAndAnim.cpp` detects and resets direct `body.play_animation(...)` calls!
   - Always drive animations, scrubbing, physique, gender, outfit slots, LOD preview (`ForceLOD 0/1/2/3/Auto`), and lighting presets through **`MurimLobbyUIBridge`** (`SelectAnimation`, `ScrubAnimation`, `SetPhysique`, etc.).
2. **Drive `StudioCam` (`CameraActor_0`) Through `MurimLobbyUIBridge` (NEVER Fight the Tick Overwrite!):**
   - In `Lvl_MurimLobby` PIE, `UMurimLobbyWebUISubsystem::UpdateViewportCameraControls` **overwrites `CameraActor_0` location & rotation every tick** (direct `set_actor_location_and_rotation` calls snap right back, e.g., locking onto the helmet top!).
   - Always frame Lobby shots via **`MurimLobbyUIBridge`**: `SetCameraPreset("body"|"head")`, `SetCameraOrbit(yaw, pitch)` (**positive `pitch` (`+45..+55°`) = top-down looking DOWN into boot/collar mouths**; negative `pitch` = bottom-up!), and `cam_comp.set_field_of_view(fov)`, then wait **`~1.0 s`** for `FInterpTo` smoothing to settle before calling `CaptureActiveViewportToPng`. (Reserve explicit `unreal.MathLibrary.find_look_at_rotation(cam_pos, target_pos)` strictly for non-Lobby maps or before the Lobby subsystem mounts.)
3. **UE 5.9 Python `Rotator` Keyword-Arg Guard:**
   - Positional args of `unreal.Rotator(a, b, c)` are **`(roll, pitch, yaw)`** — passing `(0, 75, 0)` tilts the character sideways! ALWAYS use keyword args: `unreal.Rotator(roll=0.0, pitch=0.0, yaw=75.0)`.
4. **Zero Editor Chrome:**
   - Capture clean full-frame game viewport PNGs via `MurimMutableTestLibrary` (`CaptureActiveViewportToPng`) with warmup frames so TSR/Lumen converge before pixel readback.
5. **Studio Lighting Honesty (`MurimLobbyWebUI_Lighting.cpp`):**
   - Three presets exist: `Studio`, `Daylight`, `Lantern`.
   - **Known Behavior:** The `Studio` preset (`LinearExposure = 0.65`, `SkyLightIntensity = 0.95`) pushes highly saturated reds (like `CrimsonAssassin`) toward pinkish ACES Filmic desaturation — cross-check saturated cloth/skin colors in `Lantern` or `Daylight` before blaming textures/MIs!
   - Never silently modify lighting presets unless the user explicitly asks.

---

## 3. Mandatory Automated + Visual QA Suite (`Pipeline/scripts/ue5/`)

Run the matching automated gates via `Pipeline\.venv\Scripts\python.exe`, then inspect every generated PNG/contact sheet **1:1 via `read_file`** (never sign off from metrics alone!):

```powershell
$py = "Pipeline\.venv\Scripts\python.exe"

# 1. Single-Command Gatekeeper (pytest + line caps + skill integrity + py_compile + patch guard; add --build / --live):
& $py Pipeline/verify.py

# 2. Live 4-LOD Master Summary Infographic (measures & renders LOD 0/1/2/3 in PIE):
& $py Pipeline/scripts/ue5/generate_4lod_summary.py --outfit CrimsonAssassin

# 3. Hybrid Groom Fit QA (3D Scan + Neutral Studio Contact Sheets):
& $py Pipeline/scripts/ue5/run_groom_fit_audit.py
& $py Pipeline/scripts/ue5/run_hair_runtime_qa_gate.py

# 4. Outfit Surface X-Ray (BC7/Mask/3D UV-Seam/GBuffer) + 48-Scenario Mask & 22-Scenario Chaos Cloth QA:
& $py Pipeline/scripts/ue5/run_outfit_surface_qa.py --outfit Ronin --slot Torso
& $py Pipeline/scripts/ue5/run_mask_hole_anim_qa_gate.py --outfit CrimsonAssassin
& $py Pipeline/scripts/ue5/run_cpp_clothing_audit_ue5.py --outfit CrimsonAssassin --gender both
```

---

## 4. Mandatory 10-Point Character Red-List Checklist (Inspect Every PNG via `read_file`)

Reject and fix via the owning skill immediately if ANY of the following appear in live PIE captures:

1. **LOD 1–3 Clothed Skin Poke-Through:** Any bare shoulder, thigh, waist, modesty-short, shin, or boot skin poking through outfits in A-Pose, Run, CrouchWalk, or Titan Heavy (`0.95/0.95`) → fix via [murim-char-clothing-fit](../murim-char-clothing-fit/SKILL.md) (`SM_ClipVol_*` + `ClipWithMesh`).
2. **LOD 1+ Disappearing Grooms:** Any Hair, Beard, Mustache, or Eyebrow vanishing prematurely at LOD 1 → fix via [murim-char-haircard](../murim-char-haircard/SKILL.md) (`bSyncAttachParentLOD = false`, LOD 0/1/2 parity).
3. **LOD 0/1/2/3 Color or Gloss Pop:** Black hair shifting grey/glossy at LOD 2, skin becoming shiny/plastic at LOD 2–3, or abrupt eyebrow disappearance at LOD 2 → fix via [ue5-asset-optimization](../ue5-asset-optimization/SKILL.md) (3-tier Skin/Groom shaders & `BrowLOD2`).
4. **LOD 1 Chaos Cloth Misbinding or Freeze:** White-shin / warped-boot artifact or stiff frozen skirt at LOD 1 → fix via [murim-char-clothing-fit/references/qa_and_rig_gates.md](../murim-char-clothing-fit/references/qa_and_rig_gates.md) (`LODMaterialMap`, `ClothAsset->LodMap[1]`, `LODInfo[1].bAllowCPUAccess`).
5. **A-Pose Capsule Penetration or Cloth Explosion:** Any red capsule overlap on A-Pose Cyan Gate (`redUpper > 0`), seam split at waistline, or needle spikes on Titan Heavy morphs → fix via [murim-char-clothing-fit](../murim-char-clothing-fit/SKILL.md) (or [murim-anim-retarget-qa](../murim-anim-retarget-qa/SKILL.md) on loop wrap).
6. **Floating Haircard Roots / Bald Scalp Patches:** Confirmed visually on Neutral Studio Contact Sheets across `Base`, `SubId_Mix`, `Heavy_Wide`, `Gaunt_Narrow` (NEVER prune from 3D numbers alone!) → fix via [murim-char-haircard](../murim-char-haircard/SKILL.md) (`seat_haircards_to_head.py`).
7. **Z-Fighting, Inverted Normals or Open Seam Slivers:** Coplanar inner/outer cloth flicker, dark inside-out cuffs, or bare-skin slivers under bloused cuffs/waistbands from low/bottom-up angles → fix via [murim-char-clothing-fit](../murim-char-clothing-fit/SKILL.md).
8. **Texture Mipmap / Streaming Violations:** Any `NoMipmaps = True` or `NeverStream = True`, or any groom exceeding LOD 0 caps → fix via [ue5-asset-optimization](../ue5-asset-optimization/SKILL.md).
9. **Material Presets, Rigid Helmets, `ClipMorph` Cuffs & LOD 1–3 Morph Collapse:**
   - **Matte/Plastic Metal, Stray Chrome Crumbs, UV-Seam Breaks or Missing `512px` Detail:** Verify `UseMaterialPresets = 1.0`, `FullPBRMicroAlbedoScale > 0`, `TC_BC7` on Full PBR `BC`, `0` unpainted black `(0,0,0)` pixels in `TintMask`, and inspect `run_outfit_surface_qa.py` 4×4 `Lit/Unlit/Metallic/Roughness` X-Ray sheet via `read_file` → fix via [murim-char-clothing-fit/references/qa_and_rig_gates.md](../murim-char-clothing-fit/references/qa_and_rig_gates.md).
   - **Rigid Helmet Warping / `ClipMorph` Cuff Gaps or Creases:** Verify rigid `FullFaceHelmet` brims/visors stay undistorted under Titan Heavy (`0.95/0.95`) + Face Morphs (`Color.R = 0.0` + `Mesh Reshape` bypass), and verify smooth gap-free/crease-free `Pants↔Feet` & `NormalSleeves↔Hands` tuck-in on BOTH same-set and cross-set combos → fix via [murim-char-clothing-fit/references/ue5_mutable_layering.md](../murim-char-clothing-fit/references/ue5_mutable_layering.md).
   - **Animation Clip / LOD 1–3 Morph Collapse:** Verify physique/face/`Fit_*` morphs hold pixel-identically when switching animation clips (`Stand Idle` ↔ `Walk`) and stepping `ForceLOD 0 → 1 → 2 → 3` (`bRemapMorphTargets = True` + `States["Body"].RuntimeParameters`) → fix via [ue5-asset-optimization](../ue5-asset-optimization/SKILL.md).
10. **CO Graph Warnings, Unsaved State & Evidence Integrity:** Zero `"Node contains deprecated pins"` warnings, `dirty == 0` packages after exiting PIE, and clear multi-LOD / animated comparison proof sheets (e.g., `Pipeline/qa/groom_fit/`) — never sign off from an angled pedestal edge, tiny thumbnail, or single static A-Pose when motion/LOD behavior changed.
