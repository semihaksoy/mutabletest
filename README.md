# mutabletest (MurimSim UE 5.9 Mutable + Chaos Cloth + Pipeline Hub)

Development repository for the **MurimSim Character Forge** UE 5.9 Mutable + Chaos Cloth + Blender 5.2 pipeline (`MutableSample`), organized with strict modularity (`<= 350` lines for Pipeline & Lobby UI, `<= 550` lines for C++, zero grandfathered exceptions):

- `Source/MutableSample/` — Modular C++ runtime & editor library (`MurimMutableTestLibrary`, `MurimHairKawaiiBuilder`, `MurimClothSyncComponent`, `MurimClothingAuditLibrary`, `MurimCharacterRandomizer`, `MurimLobbyWebUI`, `MutableSampleCustomizableActor`), split cleanly across `Mutable/`, `UI/`, and `Audit/`.
- `Content/MurimSim/` — Pure MurimSim UE 5.9 content (zero Epic starter folders):
  - `Mutable/CO_MurimBase_Male` & `CO_MurimBase_Female` (compiled Mutable bases + Male/Female parity, 101 Hair Card grooms, Complexion8, Wrinkle4/Elder75, Paket 2 tattoos/makeup/eyes).
  - `Lobby/` & `Maps/Lvl_MurimLobby` — Pure zero-BP-dependency Studio Lobby (`BP_MurimCharacterActor`, 4-light studio rig, native C++ turntable orbit/pan/zoom camera, modular HTML/CSS/JS WebBrowser UI in `Content/MurimSim/UI/`).
  - `Outfits/`, `Characters/`, `Animations/`.
- `Pipeline/` — FastAPI + Vanilla JS **Murim Character Forge Pipeline Hub** (`127.0.0.1:8787`), Blender 5.2 & UE 5.9 MCP workers, asset manifests, and automated `pytest` standard gates.
- `RawAssets/` — Structured Blender sources, concepts, PBR + RGB TintMask textures, FBX/Mask exports, and QA reports.

## Quick Verification & Build Commands
- **Pipeline & Code-Standard Gate (`pytest`):**
  `Pipeline\.venv\Scripts\python.exe -m pytest Pipeline/hub/tests -v`
- **Clean Persistent C++ Build (`PATCH_COUNT = 0`):** Close `UnrealEditor.exe` (never rely on Live Coding `.patch_*.dll`), then run:
  `Build.bat MutableSampleEditor Win64 Development -Project=".../MutableSample.uproject" -WaitMutex -FromMsBuild`
- **Start Pipeline Hub:** Run `Pipeline/start_hub.bat` (or Desktop shortcut `Murim Pipeline Hub`).

## Key Runtime Rules (Hair & Cloth Physics)
- **Mutable Transient Mesh KawaiiPhysics Re-bind:** Mutable's transient `Body_N` meshes drop `PostProcessAnimBlueprint`; `UMurimClothSyncComponent::EnsureHairKawaiiPostProcess()` automatically re-binds `/Game/MurimSim/Characters/Base/ABP_MurimHair_KawaiiPostProcess` (`LODThreshold = 1` for `LOD0`+`LOD1`, `TeleportRotationThreshold = 90°`) on every Mutable update.
- **Seamless Loop Cloth Guard:** `UMurimClothSyncComponent` auto-detects start-to-end bone discontinuity (`> 5 cm` or `> 15°`); seamless loops (`StandIdle`, `Walk`, `Run`, `Sprint`, `CrouchWalk`, `SitBench`, `Slide`, `ClimbHigh`) never reset cloth on wrap, while discontinuous clips (`Turn180`, `JumpRoll`, `Hurdle`, `KatanaCombo`, `GetUp`) wrap-reset cleanly once.
- **Google Drive Groom Pack (`.gitignore`d):** Heavy MetaHuman Hair Card `.uasset` meshes (`Content/MurimSim/Characters/Grooms/`) and 4K hair atlas textures (`Content/MurimSim/Characters/Textures/Hair/`, ~3.9 GB total) are excluded from Git and distributed via Google Drive.
- **Architecture Constitution:** See [AGENTS.md](AGENTS.md), [Pipeline/AGENTS.md](Pipeline/AGENTS.md), and [Source/MutableSample/AGENTS.md](Source/MutableSample/AGENTS.md).
