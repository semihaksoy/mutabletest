// Chaos Cloth CVars, fabric presets, outward normal fixer & editor cloth setup helpers.
#include "Mutable/MurimClothReshapeInternal.h"

#include "ChaosCloth/ChaosClothConfig.h"
#include "ClothLODData.h"
#include "ClothingAsset.h"
#include "ClothingAssetBase.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PointWeightMap.h"

#if WITH_EDITOR
#include "ClothingAssetFactory.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothSetup, Log, All);

namespace MurimClothReshape
{
	static TAutoConsoleVariable<int32> CVarMurimClothCapsulesEnabled(
		TEXT("murim.ClothCapsulesEnabled"), 1,
		TEXT("1 = Enable Chaos Cloth collision capsules (default), 0 = Disable collision capsules for QA comparison."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothBackstopEnabled(
		TEXT("murim.ClothBackstopEnabled"), 1,
		TEXT("1 = Enable Chaos Cloth Backstop constraint (default), 0 = Disable Backstop for QA comparison."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothUseSkinnedMeshCollider(
		TEXT("murim.ClothUseSkinnedMeshCollider"), 0,
		TEXT("0 = 5-Tapered-Capsule solver (default), 1 = UE 5.9 native FKSkinnedTriangleMeshElem oval leg+pelvis proxy collider."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothSubdivisions(
		TEXT("murim.ClothSubdivisions"), 3,
		TEXT("Chaos Cloth SubdivisionCount (substeps per frame). Default 3."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothIterations(
		TEXT("murim.ClothIterations"), 6,
		TEXT("Chaos Cloth IterationCount per substep. Default 6."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothMaxIterations(
		TEXT("murim.ClothMaxIterations"), 6,
		TEXT("Chaos Cloth MaxIterationCount cap per substep. Default 6."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothUseCCD(
		TEXT("murim.ClothUseCCD"), 1,
		TEXT("1 = Enable Chaos Cloth CCD (default), 0 = Disable CCD for perf benchmarking."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothUseProxySimMesh(
		TEXT("murim.ClothUseProxySimMesh"), 1,
		TEXT("1 = Simplify skirt simulation mesh via QEM proxy, 0 = Full-res render sim mesh."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothProxyTargetVerts(
		TEXT("murim.ClothProxyTargetVerts"), 700,
		TEXT("Target vertex count for the Chaos Cloth QEM proxy simulation mesh (clamped 150..2500)."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothFabricPreset(
		TEXT("murim.ClothFabricPreset"), -1,
		TEXT("-1 = Auto from asset/material name, 0 = LinenRobe, 1 = Silk, 2 = HeavyLeather."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothGarmentType(
		TEXT("murim.ClothGarmentType"), -1,
		TEXT("-1 = Auto from asset/material name, 0 = Skirt, 1 = Cloak, 2 = WideSleeves, 3 = FullCircleHanfu."), ECVF_Default);
	static TAutoConsoleVariable<int32> CVarMurimClothSelfCollision(
		TEXT("murim.ClothSelfCollision"), -1,
		TEXT("-1 = Auto (ON for FullCircleHanfu), 0 = Force OFF, 1 = Force ON."), ECVF_Default);
	static TAutoConsoleVariable<float> CVarMurimClothWindScale(
		TEXT("murim.ClothWindScale"), 1.0f,
		TEXT("Aerodynamic wind coupling multiplier (scales Drag/Lift, clamped 0.1..4.0)."), ECVF_Default);

	static TMap<TWeakObjectPtr<UClothingAssetCommon>, TWeakObjectPtr<UPhysicsAsset>> GCachedClothPhysicsAssets;

	FClothRuntimeCVars ReadRuntimeCVars()
	{
		FClothRuntimeCVars C;
		C.bCapsulesEnabled = (CVarMurimClothCapsulesEnabled.GetValueOnGameThread() != 0);
		C.bBackstopEnabled = (CVarMurimClothBackstopEnabled.GetValueOnGameThread() != 0);
		C.bUseSkinnedMeshCollider = (CVarMurimClothUseSkinnedMeshCollider.GetValueOnGameThread() != 0);
		C.Subdivisions = FMath::Clamp(CVarMurimClothSubdivisions.GetValueOnGameThread(), 1, 12);
		C.Iterations = FMath::Clamp(CVarMurimClothIterations.GetValueOnGameThread(), 1, 24);
		C.MaxIterations = FMath::Clamp(CVarMurimClothMaxIterations.GetValueOnGameThread(), C.Iterations, 32);
		C.bUseCCD = (CVarMurimClothUseCCD.GetValueOnGameThread() != 0);
		C.bUseProxySimMesh = (CVarMurimClothUseProxySimMesh.GetValueOnGameThread() != 0);
		C.TargetProxyVerts = FMath::Clamp(CVarMurimClothProxyTargetVerts.GetValueOnGameThread(), 150, 2500);
		C.SelfCollisionMode = CVarMurimClothSelfCollision.GetValueOnGameThread();
		C.WindScale = CVarMurimClothWindScale.GetValueOnGameThread();
		return C;
	}

	void CacheRuntimePhysicsAsset(UClothingAssetCommon* ClothAsset, UPhysicsAsset* PA)
	{
		if (ClothAsset && PA)
		{
			GCachedClothPhysicsAssets.Add(ClothAsset, PA);
		}
	}

	FMurimClothPresetValues GetFabricPresetValues(EMurimClothFabricPreset Preset)
	{
		FMurimClothPresetValues V;
		switch (Preset)
		{
		case EMurimClothFabricPreset::Silk:
			V.Density = 0.16f; V.EdgeStiffness = 0.88f; V.AreaStiffness = 0.22f; V.BendingStiffness = 0.006f;
			V.TetherStiffness = 0.70f; V.TetherScale = 1.05f; V.Damping = 0.008f;
			V.LocalDampingProxy = 0.018f; V.LocalDampingFull = 0.012f;
			V.Drag = 0.065f; V.Lift = 0.045f; V.GravityScale = 0.95f; V.Friction = 0.02f;
			V.LinearVelScale = 0.72f; V.AngularVelScale = 0.55f; V.FictitiousAngularScale = 0.80f;
			V.Name = TEXT("Silk");
			break;
		case EMurimClothFabricPreset::HeavyLeather:
			V.Density = 0.85f; V.EdgeStiffness = 0.96f; V.AreaStiffness = 0.60f; V.BendingStiffness = 0.180f;
			V.TetherStiffness = 0.88f; V.TetherScale = 1.02f; V.Damping = 0.022f;
			V.LocalDampingProxy = 0.045f; V.LocalDampingFull = 0.030f;
			V.Drag = 0.018f; V.Lift = 0.006f; V.GravityScale = 1.10f; V.Friction = 0.12f;
			V.LinearVelScale = 0.52f; V.AngularVelScale = 0.35f; V.FictitiousAngularScale = 0.55f;
			V.Name = TEXT("HeavyLeather");
			break;
		case EMurimClothFabricPreset::LinenRobe:
		default:
			V.Name = TEXT("LinenRobe");
			break;
		}
		return V;
	}

	EMurimClothFabricPreset ResolveFabricPreset(const FString& AssetAndMatName)
	{
		const int32 CVarVal = CVarMurimClothFabricPreset.GetValueOnGameThread();
		if (CVarVal >= 0 && CVarVal <= 2) { return static_cast<EMurimClothFabricPreset>(CVarVal); }
		if (AssetAndMatName.Contains(TEXT("Silk"), ESearchCase::IgnoreCase)) { return EMurimClothFabricPreset::Silk; }
		if (AssetAndMatName.Contains(TEXT("Leather"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("Lamellar"), ESearchCase::IgnoreCase))
		{
			return EMurimClothFabricPreset::HeavyLeather;
		}
		return EMurimClothFabricPreset::LinenRobe;
	}

	EMurimClothGarmentType ResolveGarmentType(const FString& AssetAndMatName)
	{
		const int32 CVarVal = CVarMurimClothGarmentType.GetValueOnGameThread();
		if (CVarVal >= 0 && CVarVal <= 3) { return static_cast<EMurimClothGarmentType>(CVarVal); }
		if (AssetAndMatName.Contains(TEXT("Cloak"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("Cape"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("Mantle"), ESearchCase::IgnoreCase))
		{
			return EMurimClothGarmentType::Cloak;
		}
		if (AssetAndMatName.Contains(TEXT("WideSleeve"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("Sleeve"), ESearchCase::IgnoreCase))
		{
			return EMurimClothGarmentType::WideSleeves;
		}
		if (AssetAndMatName.Contains(TEXT("Hanfu"), ESearchCase::IgnoreCase) || AssetAndMatName.Contains(TEXT("FullCircle"), ESearchCase::IgnoreCase))
		{
			return EMurimClothGarmentType::FullCircleHanfu;
		}
		return EMurimClothGarmentType::Skirt;
	}

	const TCHAR* GarmentTypeToString(EMurimClothGarmentType Type)
	{
		switch (Type)
		{
		case EMurimClothGarmentType::Cloak: return TEXT("Cloak");
		case EMurimClothGarmentType::WideSleeves: return TEXT("WideSleeves");
		case EMurimClothGarmentType::FullCircleHanfu: return TEXT("FullCircleHanfu");
		default: return TEXT("Skirt");
		}
	}

	void ApplyFabricPresetToChaosConfig(
		UChaosClothConfig* ChaosCfg, EMurimClothFabricPreset Preset, bool bUseProxySimMesh,
		float CollisionThicknessCm, bool bUseCCD, bool bEnableSelfCollision, float WindScale)
	{
		if (!ChaosCfg) { return; }
		const FMurimClothPresetValues P = GetFabricPresetValues(Preset);
		const float ClampedWind = FMath::Clamp(WindScale, 0.1f, 4.0f);
		ChaosCfg->MassMode = EClothMassMode::Density;
		ChaosCfg->Density = P.Density;
		ChaosCfg->CollisionThickness = CollisionThicknessCm;
		ChaosCfg->FrictionCoefficient = P.Friction;
		ChaosCfg->bUseCCD = bUseCCD;
		ChaosCfg->bUseSelfCollisions = bEnableSelfCollision;
		if (bEnableSelfCollision)
		{
			ChaosCfg->SelfCollisionThickness = bUseProxySimMesh ? 1.15f : 0.75f;
			ChaosCfg->SelfCollisionFriction = 0.08f;
		}
		ChaosCfg->bUseLegacyBackstop = false;
		ChaosCfg->bUsePointBasedWindModel = false;
		ChaosCfg->EdgeStiffnessWeighted = FChaosClothWeightedValue{ P.EdgeStiffness, P.EdgeStiffness };
		ChaosCfg->AreaStiffnessWeighted = FChaosClothWeightedValue{ P.AreaStiffness, P.AreaStiffness };
		ChaosCfg->BendingStiffnessWeighted = FChaosClothWeightedValue{ P.BendingStiffness, P.BendingStiffness };
		ChaosCfg->TetherStiffness = FChaosClothWeightedValue{ P.TetherStiffness, P.TetherStiffness };
		ChaosCfg->TetherScale = FChaosClothWeightedValue{ P.TetherScale, P.TetherScale };
		ChaosCfg->bUseGeodesicDistance = true;
		ChaosCfg->AnimDriveStiffness = FChaosClothWeightedValue{ 0.0f, 0.08f };
		ChaosCfg->AnimDriveDamping = FChaosClothWeightedValue{ 0.0f, 0.04f };
		ChaosCfg->DampingCoefficient = P.Damping;
		ChaosCfg->LocalDampingCoefficient = bUseProxySimMesh ? P.LocalDampingProxy : P.LocalDampingFull;
		ChaosCfg->Drag = FChaosClothWeightedValue{ P.Drag * ClampedWind, P.Drag * ClampedWind };
		ChaosCfg->Lift = FChaosClothWeightedValue{ P.Lift * ClampedWind, P.Lift * ClampedWind };
		ChaosCfg->GravityScale = P.GravityScale;
		ChaosCfg->LinearVelocityScale = FVector(P.LinearVelScale, P.LinearVelScale, P.LinearVelScale);
		ChaosCfg->AngularVelocityScale = P.AngularVelScale;
		ChaosCfg->FictitiousAngularScale = P.FictitiousAngularScale;
		ChaosCfg->bEnableLinearVelocityClamping = true;
		ChaosCfg->MaxLinearVelocity = FVector3f(650.f, 650.f, 650.f);
		ChaosCfg->bEnableLinearAccelerationClamping = true;
		ChaosCfg->MaxLinearAcceleration = FVector3f(20000.f, 20000.f, 20000.f);
		ChaosCfg->bEnableAngularVelocityClamping = true;
		ChaosCfg->MaxAngularVelocity = 180.f;
		ChaosCfg->bEnableAngularAccelerationClamping = true;
		ChaosCfg->MaxAngularAcceleration = 6000.f;
	}

	int32 OrientSkirtSimNormalsOutward(FClothPhysicalMeshData& PhysMesh, EMurimClothGarmentType GarmentType)
	{
		if (GarmentType == EMurimClothGarmentType::WideSleeves) { return 0; }
		const int32 NumVerts = PhysMesh.Vertices.Num();
		if (PhysMesh.Normals.Num() != NumVerts) { return 0; }
		int32 FlippedCount = 0;
		const bool bSplitLegCylinders = (GarmentType != EMurimClothGarmentType::Cloak);
		for (int32 i = 0; i < NumVerts; ++i)
		{
			const FVector3f& P = PhysMesh.Vertices[i];
			FVector3f AxisCenter(0.0f, 0.0f, P.Z);
			if (bSplitLegCylinders && P.Z < 78.0f)
			{
				if (P.X > 6.0f)       { AxisCenter.X = 9.5f; }
				else if (P.X < -6.0f) { AxisCenter.X = -9.5f; }
			}
			FVector3f OutDir(P.X - AxisCenter.X, P.Y - AxisCenter.Y, 0.0f);
			if (!OutDir.Normalize()) { OutDir = FVector3f(0.0f, (P.Y >= 0.0f) ? 1.0f : -1.0f, 0.0f); }
			FVector3f N = PhysMesh.Normals[i].GetSafeNormal();
			if (N.IsNearlyZero()) { N = OutDir; }
			else if (FVector3f::DotProduct(N, OutDir) < 0.0f) { N = -N; ++FlippedCount; }
			PhysMesh.Normals[i] = N;
		}
		return FlippedCount;
	}
}

#if WITH_EDITOR
bool UMurimMutableTestLibrary::SetupSkirtChaosCloth(
	USkeletalMesh* SkeletalMesh, int32 SectionIndex, const FString& AssetName,
	UPhysicsAsset* OptionalCollisionPhysicsAsset, float PinAboveZCm, float FullSwingZCm,
	float MaxSwingCm, float CollisionThicknessCm)
{
	using namespace MurimClothReshape;
	if (!SkeletalMesh)
	{
		UE_LOG(LogMurimClothSetup, Error, TEXT("SetupSkirtChaosCloth: null SkeletalMesh."));
		return false;
	}
	SkeletalMesh->Modify();

	TArray<TObjectPtr<UClothingAssetBase>>& ExistingAssets = SkeletalMesh->GetMeshClothingAssets();
	for (int32 i = ExistingAssets.Num() - 1; i >= 0; --i)
	{
		if (UClothingAssetBase* Existing = ExistingAssets[i])
		{
			ClothingAssetUtils::UnbindFromSkeletalMesh(*Existing, *SkeletalMesh, INDEX_NONE, INDEX_NONE);
			if (Existing->GetName() == AssetName || Existing->GetName().StartsWith(AssetName))
			{
				ExistingAssets.RemoveAt(i);
			}
		}
	}

	UClothingAssetFactory* Factory = NewObject<UClothingAssetFactory>(GetTransientPackage());
	FSkeletalMeshClothBuildParams Params;
	Params.LodIndex = 0;
	Params.SourceSection = SectionIndex;
	Params.AssetName = AssetName.IsEmpty() ? TEXT("Cloth_Skirt") : AssetName;
	Params.bRemoveFromMesh = false;
	if (OptionalCollisionPhysicsAsset) { Params.PhysicsAsset = OptionalCollisionPhysicsAsset; }

	UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(Factory->CreateFromSkeletalMesh(SkeletalMesh, Params));
	if (!ClothAsset)
	{
		UE_LOG(LogMurimClothSetup, Error, TEXT("SetupSkirtChaosCloth: CreateFromSkeletalMesh failed for %s sec %d"), *SkeletalMesh->GetName(), SectionIndex);
		return false;
	}
	SkeletalMesh->AddClothingAsset(ClothAsset);

	if (UChaosClothSharedSimConfig* SharedCfg = ClothAsset->GetClothConfig<UChaosClothSharedSimConfig>())
	{
		SharedCfg->SubdivisionCount = 6;
		SharedCfg->IterationCount = 12;
		SharedCfg->MaxIterationCount = 16;
	}
	ApplyFabricPresetToChaosConfig(ClothAsset->GetClothConfig<UChaosClothConfig>(), EMurimClothFabricPreset::LinenRobe, false, CollisionThicknessCm, true, false, 1.0f);

	int32 NumPinned = 0, NumDynamic = 0;
	if (ClothAsset->LodData.IsValidIndex(0))
	{
		FClothLODDataCommon& LodData = ClothAsset->LodData[0];
		const TArray<FVector3f>& SimVerts = LodData.PhysicalMeshData.Vertices;
		const int32 NumVerts = SimVerts.Num();
		const float ZSpan = FMath::Max(1.0f, PinAboveZCm - FullSwingZCm);

		auto FindOrCreateMap = [&](EWeightMapTargetCommon Target, const TCHAR* MapName) -> FPointWeightMap*
		{
			for (FPointWeightMap& Map : LodData.PointWeightMaps)
			{
				if (Map.CurrentTarget == (uint8)Target)
				{
					Map.Name = FName(MapName); Map.bEnabled = true; Map.Values.SetNumUninitialized(NumVerts);
					return &Map;
				}
			}
			FPointWeightMap& Added = LodData.PointWeightMaps.AddDefaulted_GetRef();
			Added.Name = FName(MapName); Added.CurrentTarget = (uint8)Target; Added.bEnabled = true;
			Added.Values.SetNumUninitialized(NumVerts);
			return &Added;
		};

		FPointWeightMap* MaxDistMap = FindOrCreateMap(EWeightMapTargetCommon::MaxDistance, TEXT("MaxDistance"));
		FPointWeightMap* BsDistMap = FindOrCreateMap(EWeightMapTargetCommon::BackstopDistance, TEXT("BackstopDistance"));
		FPointWeightMap* BsRadMap = FindOrCreateMap(EWeightMapTargetCommon::BackstopRadius, TEXT("BackstopRadius"));
		OrientSkirtSimNormalsOutward(LodData.PhysicalMeshData);

		const float BackstopTightZCm = 52.0f, BackstopHemDistCm = 1.2f, BackstopSphereRadiusCm = 10.0f;
		for (int32 i = 0; i < NumVerts; ++i)
		{
			const float Z = SimVerts[i].Z;
			float Dist = 0.0f, BsDist = 0.0f, BsRad = 0.0f;
			if (Z < PinAboveZCm)
			{
				Dist = FMath::Pow(FMath::Clamp((PinAboveZCm - Z) / ZSpan, 0.0f, 1.0f), 0.45f) * MaxSwingCm;
				BsRad = (OptionalCollisionPhysicsAsset == nullptr) ? BackstopSphereRadiusCm : 0.0f;
				if (BsRad > 0.0f && Z < BackstopTightZCm)
				{
					BsDist = FMath::Clamp((BackstopTightZCm - Z) / FMath::Max(1.0f, BackstopTightZCm - FullSwingZCm), 0.0f, 1.0f) * BackstopHemDistCm;
				}
			}
			MaxDistMap->Values[i] = Dist; BsDistMap->Values[i] = BsDist; BsRadMap->Values[i] = BsRad;
			if (Dist <= 0.05f) { ++NumPinned; } else { ++NumDynamic; }
		}
		ClothAsset->ApplyParameterMasks(true, true);
		ClothAsset->InvalidateFlaggedCachedData(EClothingCachedDataFlagsCommon::All);
	}
	SkeletalMesh->MarkPackageDirty();
	UE_LOG(LogMurimClothSetup, Display, TEXT("SetupSkirtChaosCloth: '%s' on %s Sec%d pinned=%d dyn=%d"), *ClothAsset->GetName(), *SkeletalMesh->GetName(), SectionIndex, NumPinned, NumDynamic);
	return true;
}

bool UMurimMutableTestLibrary::SetupGarmentChaosCloth(
	USkeletalMesh* SkeletalMesh, int32 SectionIndex, const FString& AssetName,
	UPhysicsAsset* OptionalCollisionPhysicsAsset, EMurimClothGarmentType GarmentType,
	EMurimClothFabricPreset FabricPreset, float PinAboveZCm, float FullSwingZCm,
	float MaxSwingCm, float CollisionThicknessCm)
{
	using namespace MurimClothReshape;
	if (!SetupSkirtChaosCloth(SkeletalMesh, SectionIndex, AssetName, OptionalCollisionPhysicsAsset, PinAboveZCm, FullSwingZCm, MaxSwingCm, CollisionThicknessCm))
	{
		return false;
	}
	for (UClothingAssetBase* BaseAsset : SkeletalMesh->GetMeshClothingAssets())
	{
		if (UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(BaseAsset))
		{
			if (ClothAsset->GetName() == AssetName || ClothAsset->GetName().StartsWith(AssetName))
			{
				const bool bSelfCol = (GarmentType == EMurimClothGarmentType::FullCircleHanfu);
				ApplyFabricPresetToChaosConfig(ClothAsset->GetClothConfig<UChaosClothConfig>(), FabricPreset, true, CollisionThicknessCm, true, bSelfCol, 1.0f);
				SkeletalMesh->MarkPackageDirty();
				UE_LOG(LogMurimClothSetup, Display, TEXT("SetupGarmentChaosCloth: '%s' Garment=%s Preset=%s SelfCol=%d"),
					*ClothAsset->GetName(), GarmentTypeToString(GarmentType), GetFabricPresetValues(FabricPreset).Name, bSelfCol ? 1 : 0);
				break;
			}
		}
	}
	return true;
}
#endif
