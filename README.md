# mutabletest (MurimSim UE 5.9 Mutable + Chaos Cloth Sandbox)

Backup & development repository for the UE 5.9 Mutable Character Customization + Chaos Cloth sandbox (`MutableSample`), containing:

- `Source/MutableSample/` — `MurimMutableTestLibrary`, `MurimHairKawaiiBuilder`, `MurimClothSyncComponent`, `MurimClothingAuditLibrary`, `MurimClothStabilityAudit`, `MurimClothingAutomationTests`, `MurimLobbyWebUI`, and `MutableSampleCustomizableActor`.
- `Config/` & `MutableSample.uproject` — UE 5.9 project configuration (`KawaiiPhysics v1.22.1` enabled).
- `Content/` — Mutable `CO_MurimMale_CrimsonTest` (`101` male Hair Card grooms, `0` Strands), `ABP_MurimHair_KawaiiPostProcess` (6 chains / 19 bones), MetaHuman base meshes (LFS), modular CrimsonAssassin outfits, GASP animations, and Lobby WebBrowser UI.

## Key Runtime Rules (Hair & Cloth Physics)

- **Mutable Transient Mesh KawaiiPhysics Re-bind:** Mutable's transient `Body_N` meshes drop `PostProcessAnimBlueprint`; `UMurimClothSyncComponent::EnsureHairKawaiiPostProcess()` automatically re-binds `/Game/MurimSim/Characters/Base/ABP_MurimHair_KawaiiPostProcess` (`LODThreshold = 1` for `LOD0`+`LOD1`, `TeleportRotationThreshold = 90°`) on every Mutable update.
- **Seamless Loop Cloth Guard:** `UMurimClothSyncComponent` auto-detects start-to-end bone discontinuity (`> 5 cm` or `> 15°`); seamless loops (`StandIdle`, `Walk`, `Run`, `Sprint`, `CrouchWalk`, `SitBench`, `Slide`, `ClimbHigh`) NEVER trigger `ForceClothNextUpdateTeleportAndReset()` on wrap (preventing mid-stride skirt pop), while discontinuous clips (`Turn180`, `JumpRoll`, `Hurdle`, `KatanaCombo`, `GetUp`) wrap-reset cleanly once.
- **Lobby Orbit Camera Sockets:** Preserve all 5 `root`-attached `MurimCam_*` sockets (`MurimCam_Pivot`, `MurimCam_Body_Far`, `MurimCam_Body_Near`, `MurimCam_Head_Far`, `MurimCam_Head_Near`) whenever editing `SK_Male_MH_Skeleton`.
- **Clean Persistent Build (`PATCH_COUNT = 0`):** Live Coding `.patch_*.dll` files do not persist across Editor restarts — after C++ edits, close Unreal Editor and build `MutableSampleEditor Win64 Development` cleanly via `Build.bat`.
- **Google Drive Groom Pack (`.gitignore`d):** Heavy MetaHuman Hair Card `.uasset` meshes (`Content/MurimSim/Characters/Grooms/`) and 4K hair atlas textures (`Content/MurimSim/Characters/Textures/Hair/`, ~3.9 GB total) are intentionally excluded from Git and distributed via Google Drive to keep this repository lean and fast.
