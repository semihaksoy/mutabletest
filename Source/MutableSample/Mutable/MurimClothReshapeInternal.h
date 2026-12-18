// Shared internal types, CVar queries & helper declarations for Chaos Cloth reshape sync.
#pragma once

#include "CoreMinimal.h"
#include "MurimMutableTestLibrary.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Utils/ClothingMeshUtils.h"
#include "Mutable/MurimClothProxyBuilder.h"

class UChaosClothConfig;
class UClothingAssetCommon;
class UPhysicsAsset;
class USkeletalMesh;
struct FClothPhysicalMeshData;
struct FMeshToMeshVertData;
struct FSkelMeshRenderSection;
class FSkinWeightVertexBuffer;

namespace MurimClothReshape
{
	struct FMurimClothPresetValues
	{
		float Density = 0.36f;
		float EdgeStiffness = 0.92f;
		float AreaStiffness = 0.32f;
		float BendingStiffness = 0.025f;
		float TetherStiffness = 0.75f;
		float TetherScale = 1.04f;
		float Damping = 0.01f;
		float LocalDampingProxy = 0.025f;
		float LocalDampingFull = 0.015f;
		float Drag = 0.03f;
		float Lift = 0.015f;
		float GravityScale = 1.0f;
		float Friction = 0.04f;
		float LinearVelScale = 0.62f;
		float AngularVelScale = 0.45f;
		float FictitiousAngularScale = 0.70f;
		const TCHAR* Name = TEXT("LinenRobe");
	};

	struct FClothRuntimeCVars
	{
		bool bCapsulesEnabled = true;
		bool bBackstopEnabled = true;
		bool bUseSkinnedMeshCollider = false;
		int32 Subdivisions = 3;
		int32 Iterations = 6;
		int32 MaxIterations = 6;
		bool bUseCCD = true;
		bool bUseProxySimMesh = true;
		int32 TargetProxyVerts = 700;
		int32 SelfCollisionMode = -1;
		float WindScale = 1.0f;
	};

	struct FSeamAndGeodesicState
	{
		TArray<uint8> IsSeamPinned;
		TArray<uint32> MatchedRigidGIdx;
		TArray<const FSkelMeshRenderSection*> MatchedRigidSec;
		TArray<float> GeodesicDist;
		int32 SeamMatchedCount = 0;
		int32 TotalSeamPinned = 0;
		int32 NumBoundaryVerts = 0;
		int32 BndHist05 = 0;
		int32 BndHist20 = 0;
		int32 BndHist45 = 0;
		float MinSeamZ = 1e9f;
		float MaxSeamZ = -1e9f;
	};

	FClothRuntimeCVars ReadRuntimeCVars();
	FMurimClothPresetValues GetFabricPresetValues(EMurimClothFabricPreset Preset);
	EMurimClothFabricPreset ResolveFabricPreset(const FString& AssetAndMatName);
	EMurimClothGarmentType ResolveGarmentType(const FString& AssetAndMatName);
	const TCHAR* GarmentTypeToString(EMurimClothGarmentType Type);
	void ApplyFabricPresetToChaosConfig(
		UChaosClothConfig* ChaosCfg, EMurimClothFabricPreset Preset, bool bUseProxySimMesh,
		float CollisionThicknessCm, bool bUseCCD, bool bEnableSelfCollision, float WindScale);
	int32 OrientSkirtSimNormalsOutward(
		FClothPhysicalMeshData& PhysMesh,
		EMurimClothGarmentType GarmentType = EMurimClothGarmentType::Skirt);
	void CacheRuntimePhysicsAsset(UClothingAssetCommon* ClothAsset, UPhysicsAsset* PA);

	void ComputeSeamAndGeodesicDistances(
		const FClothPhysicalMeshData& PhysMesh,
		const TMap<FIntVector, TArray<MurimClothProxyBuilder::FTorsoRigidSample>>& RigidGrid,
		int32 RigidSampleCount,
		bool bBuiltFromProxyBuilder,
		float MinSkirtZ,
		float MaxSkirtZ,
		FSeamAndGeodesicState& InOutState);

	FString BuildClothSeamAndLegSkinning(
		USkeletalMesh* SkelMesh,
		UClothingAssetCommon* ClothAsset,
		FClothPhysicalMeshData& PhysMesh,
		const FSkelMeshRenderSection& Sec,
		const FSkinWeightVertexBuffer& SkinWeightBuf,
		int32 MaxSkinInf,
		const TArray<uint32>& SimToRenderVert,
		const FSeamAndGeodesicState& SeamState,
		EMurimClothGarmentType GarmentType = EMurimClothGarmentType::Skirt);

	void PaintClothWeightMaps(
		USkeletalMesh* SkelMesh,
		FClothPhysicalMeshData& PhysMesh,
		EMurimClothGarmentType GarmentType,
		float MinSkirtZ,
		float MaxSkirtZ,
		bool bCapsulesEnabled,
		bool bBackstopEnabled,
		const FSeamAndGeodesicState& SeamState,
		TArray<FVector>& OutDynamicSkirtVerts);

	FString GenerateAndSanitizeProxyMapping(
		const FClothPhysicalMeshData& PhysMesh,
		const FSkelMeshRenderSection& Sec,
		int32 SecIdx,
		bool bUseProxySimMesh,
		const MurimClothProxyBuilder::FClothProxyBuildResult& ProxyRes,
		int32& InOutUnmappedRenderVerts,
		TArray<TPair<int32, TArray<FMeshToMeshVertData>>>& OutPendingSectionMappings);
}
