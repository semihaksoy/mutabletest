---
name: ue5-live-editor-visual-qa
description: >-
  Repeatable Live Interactive UE 5.9 Studio Lobby (Lvl_MurimLobby) & PIE Visual QA Protocol
  for MutableSample characters, 4-LOD chains (LOD 0-3), 3D ClipWithMesh body masking, LOD 0/1
  700v Chaos Cloth Proxy, Hybrid Groom Fit, and look-dev parity. Covers Editor MCP lifecycle,
  async CO compile gates, MurimLobbyUIBridge driving, CameraActor_0 framing, Studio lighting
  honesty, and a strict Red-List visual defect checklist. Use whenever visually verifying any
  character, outfit, groom, material, LOD, or UI change in UE 5.9 PIE.
---

# UE 5.9 Live-Editor & Studio Lobby Visual QA Protocol (`MutableSample`)

Always verify visual fidelity inside the **live interactive Unreal Engine 5.9 Editor (`Lvl_MurimLobby` PIE)** — full Lumen GI, VSM shadows, TSR, ACES tone-mapping, live Mutable composition, live Chaos Cloth, and live KawaiiPhysics — rather than trusting headless metrics alone.

> **Workspace Constraints:**
> - **NEVER** invoke the `browser` subagent or control the user's screen/browser UI. Use `unreal-mcp` (`http://127.0.0.1:8000/mcp`), Python scripts via `Pipeline\.venv\Scripts\python.exe`, and `read_file` on captured PNGs.
> - Zero `C:\Projects\MurimSim` paths — everything runs cleanly inside `MutableSample`.

---

## 1. Clean Headless ↔ Interactive UE 5.9 Editor Lifecycle

1. **Before C++ Edits or `Build.bat`:**
   - **Close `UnrealEditor.exe` cleanly** (never rely on Live Coding `.patch_*.dll` for permanent C++ changes!).
   - Verify no orphan `UnrealEditor.exe` locks DLLs (`Get-Process UnrealEditor -ErrorAction SilentlyContinue`), then compile cleanly with Unity build:
     ```powershell
     & "C:\Program Files\Epic Games\UE_5.9\Engine\Build\BatchFiles\Build.bat" `
       MutableSampleEditor Win64 Development `
       -Project="C:\Users\semih\OneDrive\Belgeler\Unreal Projects\MutableSample\MutableSample.uproject" `
       -WaitMutex -FromMsBuild -DisableAdaptiveUnity
     ```
2. **Launching Interactive UE 5.9 Editor with Built-in MCP:**
   - Launch `UnrealEditor.exe` pointing at `MutableSample.uproject` with `-ModelContextProtocolStartServer -ModelContextProtocolPort=8000`.
   - Wait for `http://127.0.0.1:8000/mcp` to respond and asset registry / shader compilation to drain before entering PIE (`AssetRegistry.wait_for_completion()`).
3. **Async CO Compilation Gate (CRITICAL):**
   - `co_sub.compile_customizable_object(co, True)` is **asynchronous**!
   - ALWAYS `await` compile completion before saving packages (`dirty = 0`) or entering PIE — otherwise PIE renders stale CO data or crashes on mid-compile meshes.
4. **Before Committing / Closing Session:**
   - Save all modified packages (`dirty = 0`), exit PIE cleanly, and close `UnrealEditor.exe` (`exit code 0`) before running final git checks or `Build.bat`.

---

## 2. `Lvl_MurimLobby` PIE Framing & State-Driving Rules (Verified Pitfalls!)

Never fight the Studio Lobby's native C++ watchdog or camera initialization:

1. **Always Drive State Through `MurimLobbyUIBridge` (NEVER Raw `body.play_animation()`):**
   - `EnsureStudioAnimationIntact` in `Source/MutableSample/UI/MurimLobbyWebUI_CameraAndAnim.cpp` detects and resets direct `body.play_animation(...)` calls!
   - Always drive animations, scrubbing, physique, gender, outfit slots, LOD preview (`ForceLOD 0/1/2/3/Auto`), and lighting presets through **`MurimLobbyUIBridge`** (`SelectAnimation`, `ScrubAnimation`, `SetPhysique`, etc.).
2. **Explicit `CameraActor_0` Aiming on Fresh PIE Boot:**
   - On fresh PIE boot, `CameraActor_0` starts at `pitch = -82.2°` (pointing at the pedestal edge!) until the Lobby WebBrowser overlay finishes mounting.
   - Always position and orient `CameraActor_0` explicitly via `unreal.MathLibrary.find_look_at_rotation(cam_pos, target_pos)` before calling `CaptureActiveViewportToPng`.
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

# 4. Outfit 48-Scenario Mask-Hole & 22-Scenario Chaos Cloth / A-Pose Cyan QA:
& $py Pipeline/scripts/ue5/run_mask_hole_anim_qa_gate.py --outfit CrimsonAssassin
& $py Pipeline/scripts/ue5/run_cpp_clothing_audit_ue5.py
```

---

## 4. Mandatory 10-Point Character Red-List Checklist (Inspect Every PNG via `read_file`)

Reject and fix immediately if ANY of the following appear in live PIE captures:

1. **LOD 1–3 Clothed Skin Poke-Through:** Any bare shoulder, thigh, waist, modesty-short, shin, or boot skin poking through outfits in A-Pose, Run, CrouchWalk, or Titan Heavy (`0.95/0.95`) → verify watertight `SM_ClipVol_*` + `("BaseBody","BaseBodySkin")` tag + `ClipWithMesh`.
2. **LOD 1+ Disappearing Grooms:** Any Hair, Beard, Mustache, or Eyebrow vanishing prematurely at LOD 1 → verify `bSyncAttachParentLOD = false` and groom LOD 0/1/2 existence (`130/130`).
3. **LOD 0/1/2/3 Color or Gloss Pop:** Black hair shifting grey/glossy at LOD 2 (`M_Murim_Hair_LOD_Far`), skin becoming overly shiny/plastic at LOD 2–3 (`M_MurimChar_Skin_LOD_Far` / `LOD3_Crowd`), or abrupt eyebrow disappearance at LOD 2 (`T_MH_Head_BrowLOD2_RGBA`).
4. **LOD 1 Chaos Cloth Misbinding or Freeze:** White-shin / warped-boot artifact (raw `MaterialIndex` not resolved through `LODMaterialMap`), or stiff frozen skirt at LOD 1 (`ClothAsset->LodMap[1]` missing or `bAllowCPUAccess` false on `LODInfo[1]`).
5. **A-Pose Capsule Penetration or Cloth Explosion:** Any red capsule overlap on A-Pose Cyan Gate (`redUpper > 0`), seam split at waistline, or needle spikes on Titan Heavy morphs.
6. **Floating Haircard Roots / Bald Scalp Patches:** Confirmed visually on Neutral Studio Contact Sheets across `Base`, `SubId_Mix`, `Heavy_Wide`, `Gaunt_Narrow` (fix via `seat_haircards_to_head.py`; NEVER prune from 3D numbers alone!).
7. **Z-Fighting, Inverted Normals or Open Seam Slivers:** Coplanar inner/outer cloth flicker, dark inside-out cuffs, or bare-skin slivers under bloused cuffs/waistbands from low/bottom-up angles.
8. **Texture Mipmap / Streaming Violations:** Any `NoMipmaps = True` or `NeverStream = True` on character/groom/outfit textures, or any groom exceeding `2048/1024/512`.
9. **CO Graph Warnings or Unsaved State:** Any `"Node contains deprecated pins"` warning on `CO_MurimBase_{Male,Female}`, or `dirty != 0` packages left unsaved.
10. **Framing / Evidence Integrity:** Never sign off from an angled pedestal edge, tiny unreadable thumbnail, or single static A-Pose when motion/LOD behavior changed — always produce clear multi-LOD / animated comparison proof sheets (e.g., `Pipeline/qa/groom_fit/`).
