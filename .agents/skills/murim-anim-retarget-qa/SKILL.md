---
name: murim-anim-retarget-qa
description: >-
  UE 5.9 MetaHuman Animation Retargeting, Cascadeur/Mocap Import, Seamless-Loop Cloth
  Discontinuity Guard, 16-Bone Twist Parity, and Automated Animated Mask/Cloth QA Protocol
  for MutableSample. Use whenever importing Cascadeur or mocap FBXs onto SK_Male_MH /
  SK_Female_MH, retargeting animation packs, enrolling Lobby Studio clips, fixing wrist twist
  or hand-in-torso clipping, or verifying animations with LOD 0/1 Chaos Cloth & 3D ClipWithMesh.
---

# `MutableSample` UE 5.9 MetaHuman Animation Retargeting & QA Protocol

Every animation entering `Content/MurimSim/Animations/` in `MutableSample` MUST respect MetaHuman skeleton parity, root-lock hygiene, seamless-loop cloth safety, and animated clothing/mask QA before being promoted into the main game repo.

---

## 1. Canonical Rig, Workspace & Naming (`MutableSample`)

1. **Canonical Target Skeletons:**
   - Male: `SK_Male_MH_Skeleton` (`93` bones = `root` + `88` Manny + `4` eyelids, `180.3 cm`).
   - Female: `SK_Female_MH_Skeleton` (`168.2 cm`, inherits Male animations via retargeter; torso clearance scales from `pelvis -> spine_05`).
2. **Exact File Placement (Zero `C:\Projects\MurimSim` Paths):**
   - Raw mocap / Cascadeur sources: `RawAssets/04_Animations/{Master_Rigs,Raw_Mocap,Work_Cascadeur,Exports_UE5,Previews}/`
   - Pipeline manifest: `Pipeline/manifests/animations/<pack_id>.json`
   - Cascadeur batch helpers: `Pipeline/scripts/cascadeur/`
   - Imported UE 5.9 assets: `Content/MurimSim/Animations/` — canonical naming **`AS_<Pack>_<Clip>`** (e.g., `AS_GASP_Run`, `AS_Katana_Combo`) and **`ABP_<Name>`** (e.g., `ABP_MurimHair_KawaiiPostProcess`).
   - Never commit multi-GB raw video captures to Git.

---

## 2. Retargeting, Cascadeur & Physics-Loop Hygiene Rules

1. **Pack Source Preference:**
   - When store packs ship both UE4 (`Sequence1`) and UE5 Manny (`Sequence2`) folders, ALWAYS retarget from **UE5 Manny (`Sequence2`)** for 1:1 spine/clavicle/metacarpal parity.
   - Always retarget from **`RootMotion` (`_RM`)** sources rather than `InPlace` (`_IP`) sources (which bake `-15..-19 cm/frame` backward pelvis snap-backs on recovery frames), then enforce `bEnableRootMotion = false` & `bForceRootLock = true`.
2. **16-Bone Swing-Twist Targets (Zero Candy-Wrapper Wrists & Shoulder Pinches):**
   - Forearm (`lowerarm -> hand`): `lowerarm_twist_01` (near wrist) = `+0.75`, `lowerarm_twist_02` (mid-forearm) = `+0.40`.
   - Upper arm (`clavicle -> upperarm`): `upperarm_twist_01` (deltoid) = `-0.68`, `upperarm_twist_02` (mid-bicep) = `-0.34`.
   - Thigh (`pelvis -> thigh`): `thigh_twist_01` (hip) = `-0.65`, `thigh_twist_02` (mid-thigh) = `-0.32`.
   - Calf (`calf -> foot`): `calf_twist_01` (ankle) = `+0.60`, `calf_twist_02` (upper-calf) = `+0.30`.
3. **6-Pass Cleanup Contract (Required Before Shipping to Main Game Repo):**
   - **Pass 1:** Quaternion continuity unwrap (`dot(q[k], q[k-1]) >= 0`), NaN sanitization, `(1, 1, 1)` bone scales.
   - **Pass 2:** Grounded foot-floor contact (`min(ball_l.z, ball_r.z) >= -2.2 cm` on `StandingGrounded` & `AcrobaticLeapAllowed`; resting planted feet at `Z ≈ +1.0 cm`).
   - **Pass 3:** Anatomical torso self-collision clearance (`hand_l/r` clearance `>= -0.75 cm` against proportion-scaled `spine_01..04` ellipsoids on non-lying/non-crawl clips).
   - **Pass 4:** Loop seam continuity (`<= 8.0 cm` start-to-end delta on looping clips).
   - **Pass 5:** 16-bone swing-twist track bake (for `LOD 2+` & exports; zero double-twisting with runtime twist solver).
   - **Pass 6:** Root-lock enforcement (`bEnableRootMotion = false`, `bForceRootLock = true`) and stripping all third-party pack Blueprint notifies.
4. **Archetype Ground Policies:** Classify every clip cleanly as `StandingGrounded` (`max_pelvis_z <= 135.0 cm`), `AcrobaticLeapAllowed`, `SeatedOrKneeling`, or `LyingOrCrawl`.
5. **Never Trust Filenames for 3D Orientation:** Before enrolling any collapse, knockdown, or get-up clip, sample 3D bones live: verify `start_pz >= 65 cm` (standing start), `hop_cm <= 16 cm`, `end_pz <= 22 cm`, and `spine_03 +Y` (`chest_fwd.z >= 0` = Supine face-up, `< 0` = Prone face-down).

---

## 3. `MutableSample` Runtime Cloth, Hair & Lobby Integration Rules

1. **Seamless Loop Chaos Cloth Guard (`Source/MutableSample/MurimClothSyncComponent.cpp`):**
   - `UMurimClothSyncComponent` auto-detects start-to-end bone discontinuity (`> 5 cm` or `> 15°`):
     - **Seamless loops** (`StandIdle`, `Walk`, `Run`, `Sprint`, `CrouchWalk`, `SitBench`, `Slide`, `ClimbHigh`): NEVER reset Chaos Cloth on loop wrap.
     - **Discontinuous clips** (`Turn180`, `JumpRoll`, `Hurdle`, `KatanaCombo`, `GetUp`): proactively wrap-reset Chaos Cloth once before loop wrap so skirts never explode.
   - Chaos Cloth runs via the **shared 700v QEM proxy on BOTH `LOD 0` and `LOD 1`** (`MaxClothLOD = 1`), and switches cleanly to `0.00 ms` skinned deformation on `LOD 2` & `LOD 3`.
2. **Mutable Transient Mesh KawaiiPhysics Re-Bind:**
   - Every Mutable customization update drops `PostProcessAnimBlueprint` on transient `Body_N` meshes; `UMurimClothSyncComponent::EnsureHairKawaiiPostProcess()` automatically re-binds `/Game/MurimSim/Characters/Base/ABP_MurimHair_KawaiiPostProcess` (`LODThreshold = 1`, `TeleportRotationThreshold = 90°`) so hair/beard physics remains active on `LOD 0` & `LOD 1`.
3. **Driving Animations in `Lvl_MurimLobby` PIE (CRITICAL UE 5.9 Pitfall):**
   - `EnsureStudioAnimationIntact` in `MurimLobbyWebUI_CameraAndAnim.cpp` overrides raw `body.play_animation(...)` calls!
   - ALWAYS drive playback, clip selection, and frame scrubbing through **`MurimLobbyUIBridge`** (`SelectAnimation`, `ScrubAnimation`, `SetPhysique`) when running live PIE QA or capturing screenshots.

---

## 4. Mandatory 10-Point Hygiene & Live `MutableSample` QA Gates

Before committing any animation batch or adding clips to the Studio Lobby:

### 10 Hard Animation Invariants (`0` Hard Failures)
1. **Skeleton & Track Integrity:** Bound to `SK_Male_MH_Skeleton` / `SK_Female_MH_Skeleton`, `length > 0.02 s`, non-empty data model.
2. **Root-Lock Hygiene:** `bEnableRootMotion == false` and `bForceRootLock == true`.
3. **16-Bone Twist Activation:** Whenever `|wrist_roll| > 45°`, `|lowerarm_twist_01| >= 0.40 * |wrist_roll|`.
4. **Hand-in-Torso Clearance:** `clearance >= -0.75 cm` on non-lying/non-crawl clips.
5. **Foot-Floor Contact:** `min(ball_l.z, ball_r.z) >= -2.2 cm` on `StandingGrounded` & `AcrobaticLeapAllowed`.
6. **Joint Velocity / Spike Check:** `0` sudden `> 95°` single-frame limb jumps; quaternions unwrapped.
7. **Loop Seam Continuity:** Looping roles `<= 8.0 cm` start-to-end delta (and seamless loops `<= 5 cm` / `<= 15°` for cloth wrap safety).
8. **Grounded vs. Aerial Hygiene:** `StandingGrounded` clips satisfy `max_pelvis_z <= 135.0 cm`.
9. **AnimNotify Hygiene:** `0` third-party Blueprint notifies.
10. **Scale & NaN Hygiene:** All bone scales `≈ 1.0`, `0` NaN/Inf.

### Live `MutableSample` Clothing & Mask Regression Commands
Verify that new animations do not break LOD 0–3 `SM_ClipVol_*` body masking or LOD 0/1 700v Chaos Cloth Proxy:
```powershell
$py = "Pipeline\.venv\Scripts\python.exe"
& $py Pipeline/scripts/ue5/run_mask_hole_anim_qa_gate.py --outfit CrimsonAssassin
& $py Pipeline/scripts/ue5/run_cpp_clothing_audit_ue5.py
```
Visually confirm at least one close-up of high-wrist-twist, chest-contact, and Run/CrouchWalk/Titan-Heavy (`0.95/0.95`) frames across `LOD 0` and `LOD 1` via `read_file`.
