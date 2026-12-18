# C++ Source AI Quick-Map (`Source/MutableSample`)

Read this file first before editing C++ in `MutableSample`. All public `UCLASS` / `USTRUCT` / `UFUNCTION` headers stay at module root so Blueprint, Level, Mutable CO, and Python bindings never break. Every `.h` and `.cpp` file is strictly `<= 550` lines (enforced by `pytest` with zero grandfathered exceptions).

## Module Layout
```text
Source/MutableSample/
├── MurimMutableTestLibrary.h          # Public UCLASS API for CO builder, Chaos Cloth & Skin/Details
├── MurimLobbyWebUI.h                  # Public UCLASS API for Lobby WebUI subsystem & JS bridge
├── MurimClothingAuditTypes.h          # Public UENUM/USTRUCT report types for 3D Clothing QA
├── MurimClothingAuditLibrary.h        # Public UCLASS API for 3D Clothing, Mask-Hole & Cloth QA
├── MurimCharacterRandomizer.h         # Public UCLASS API for Paket 3 NPC randomizer (7 regions x 5 arch)
├── MurimCharacterRandomizerInternal.h # Shared palette & helper declarations for randomizer
├── MurimCharacterRandomizer.cpp       # Core randomizer pipeline (heritage, sculpt, physique, aging, eyes)
├── MurimCharacterRandomizerDetails.cpp# Palettes, tattoos, freckles, makeup, grooms, outfit/dye & JSON
├── MurimClothSyncComponent.h/.cpp     # Runtime Chaos Cloth + KawaiiPhysics sync component
├── MurimHairKawaiiBuilder.h/.cpp      # KawaiiPhysics AnimBP builder
├── MutableSampleGameModeBase.h/.cpp   # Native Lobby GameMode (zero legacy Blueprint dependency)
├── MutableSampleCustomizableActor.h/.cpp # Mutable actor utility
├── Mutable/
│   ├── MurimMutableGraphHelpers.h         # Shared editor-only Mutable graph helper declarations
│   ├── MurimMutableGraphProps.cpp         # Node spawning, reflection property setters & pin helpers
│   ├── MurimMutableGraphBuilders.cpp      # Curves, param factories, RemoveMesh & SkeletalMesh builders
│   ├── MurimMutableCOBuilderInternal.h    # Shared CO build context & stage declarations
│   ├── MurimMutableCOBuilder.cpp          # BuildAndCompileMurimCrimsonCO orchestrator
│   ├── MurimMutableCOBuildHelpers.cpp     # Physique wiring, material params, morph chains, grooms, slots
│   ├── MurimMutableCOActorUtils.cpp       # Actor setup, refresh, ready-count & viewport PNG capture
│   ├── MurimClothCapsuleSolver.h          # Collision capsule & SkinnedTriangleMesh solver declarations
│   ├── MurimClothCapsuleHelpers.cpp       # Limb classifiers, ref transforms & tapered limb spec helpers
│   ├── MurimClothLegCapsules.cpp          # Anatomical leg/foot/multi-garment capsule builders
│   ├── MurimClothSkinnedMeshCollider.cpp  # SkinnedTriangleMesh collider builder
│   ├── MurimClothProxyBuilder.h           # QEM proxy sim-mesh builder declarations
│   ├── MurimClothProxyBuilder.cpp         # Welding, waist-seam detection, compaction & 2-ring FilterSets
│   ├── MurimClothProxyQem.cpp             # Garland-Heckbert topology-preserving QEM edge-collapse pass
│   ├── MurimClothReshapeInternal.h        # Shared cloth reshape types, CVars & helper declarations
│   ├── MurimClothPresetsAndSetup.cpp      # Fabric presets, CVars, SetupSkirt/GarmentChaosCloth
│   ├── MurimClothSkinAndWeights.cpp       # Geodesic seam distances, leg skinning, weight maps & proxy map
│   ├── MurimMutableClothReshapeSync.cpp   # SyncClothToReshapedMutableMesh orchestrator & GPU upload
│   ├── MurimMutablePhysique.cpp           # 2-stat physique weight math, instance setter & 0..1 curve upgrade
│   └── MurimMutableSkinAndDetails.cpp     # Complexion8, Wrinkle4 & Paket 2 details CO graph wiring
├── UI/
│   ├── MurimLobbyWebUI_Internal.h         # Shared JSON, physique & hybrid-age profile helpers
│   ├── MurimLobbyUIBridge_State.cpp       # GetFullStateJson, studio telemetry, state switch & enum cycler
│   ├── MurimLobbyUIBridge_Params.cpp      # Float/hybrid-age, physique, height, gender swap, dye & colors
│   ├── MurimLobbyUIBridge_Presets.cpp     # Outfit presets, resets, state randomize, NPC Forge bridge
│   ├── MurimLobbyUIBridge_Studio.cpp      # Studio anim playback, cloth toggles, camera & quick audit
│   ├── MurimLobbyWebUISubsystem.cpp       # Subsystem lifecycle, tick, WebBrowser overlay & PNG capture
│   └── MurimLobbyWebUI_CameraAndAnim.cpp  # Native Studio Camera (orbit/zoom/pan/framing) + anim watchdog
└── Audit/
    ├── MurimAuditInternal.h               # Spatial triangle grid, layer classifier & JSON declarations
    ├── MurimAuditSpatialGrid.cpp          # Spatial hash grid, segment-triangle tracing & capsule math
    ├── MurimAuditJsonReport.cpp           # Layer classifier, bone-to-limb mapping & JSON serialization
    ├── MurimAuditMaskBoundary.h           # Live animated 5-ray cone Exposed-Mask-Boundary QA gate
    ├── MurimAuditPasses.h                 # Shared live audit context & pass declarations
    ├── MurimAuditMeshEval.cpp             # Bone centerlines, skinned+cloth vertex eval & capsule capture
    ├── MurimAuditPenetrationAndCapsules.cpp # Segment-piercing penetration & capsule coverage passes
    ├── MurimAuditTopologyAndAPose.cpp     # Needle-spike, pose stretch, A-Pose cyan gate & summary/JSON
    ├── MurimClothingAuditLibrary.cpp      # AuditLiveSkeletalMesh3D orchestrator
    ├── MurimClothStability_Internal.h     # Shared cloth frame extraction & JSON helpers
    ├── MurimClothFlickerAndLodAudit.cpp   # Flicker sampling, LOD/material parity & GC churn snapshot
    ├── MurimClothRecoveryAudit.cpp        # Smooth motion, temporary crowd & recovery sampling
    └── MurimClothDiagnosticsAndProfiler.cpp # Cloth diag, wind, NPC spawn, neck gap & hitch profiler
```

## Build & Verify
- **Pre-Build Guard:** Close `UnrealEditor.exe` cleanly first (`Get-Process UnrealEditor -ErrorAction SilentlyContinue`) — never rely on Live Coding `.patch_*.dll` for permanent C++ changes.
- **Recommended Gatekeeper Build (resolves paths from `Pipeline/pipeline_config.json`):**
  ```powershell
  Pipeline\.venv\Scripts\python.exe Pipeline/verify.py --build
  ```
- **Direct Win64 Development Unity Compile:**
  ```powershell
  $buildBat = (Get-Content Pipeline/pipeline_config.json | ConvertFrom-Json).tools.ue_build_bat
  & $buildBat MutableSampleEditor Win64 Development `
    -Project="$((Get-Location).Path)\MutableSample.uproject" -WaitMutex -FromMsBuild -DisableAdaptiveUnity
  ```
- **Coding Rule:** Every `.h`/`.cpp` file stays `<= 550` lines (enforced by `pytest`), single responsibility per file, never define `TAutoConsoleVariable` in headers.
