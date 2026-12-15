// PhysicsAsset capsule & SkinnedTriangleMesh solver declarations for reshaped Mutable Chaos Cloth.
#pragma once

#include "CoreMinimal.h"
#include "MurimMutableTestLibrary.h"

class USkeletalMesh;
class UPhysicsAsset;
class USkeletalBodySetup;
struct FSkelMeshRenderSection;

namespace MurimClothCapsuleSolver
{
	struct FPendingTaperedLimb
	{
		FName BoneName;
		int32 BoneIdx = INDEX_NONE;
		int32 ChildIdx = INDEX_NONE;
		double TipT0 = 0.0;
		double TipT1 = 1.0;
		FVector MeanOffTop = FVector::ZeroVector;
		FVector MeanOffBot = FVector::ZeroVector;
		float TopR = 6.0f;
		float BotR = 5.0f;
		float MinTopR = 5.0f;
		float MaxTopR = 12.0f;
		float MinBotR = 4.0f;
		float MaxBotR = 11.0f;
		FString Tag;
	};

	float ComputePercentile(TArray<float>& Values, float Pct);
	FName MapBoneToLegRegion(const FName& BName);
	bool IsInnerLegOrPantsSection(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec, bool bIncludeBoots);
	bool IsTorsoRigidSection(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec);
	bool IsPantsSection(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec);
	double DistPointToSegment3D(const FVector& P, const FVector& A, const FVector& B);

	void BuildRefComponentTransforms(const FReferenceSkeleton& RefSkel, TArray<FTransform>& OutRefCompTM);
	USkeletalBodySetup* GetOrAddBodySetup(UPhysicsAsset* PA, const FName& BoneName, bool bEnableCollisionResponse = false);

	FPendingTaperedLimb ComputeTaperedLimbSpec(
		const TArray<FTransform>& RefCompTM,
		const TMap<FName, TArray<FVector>>& RegionVerts,
		const TMap<FName, int32>& RegionPantsCount,
		float CollisionThicknessCm,
		const FName& BoneName, int32 BoneIdx, int32 ChildIdx,
		double TipT0, double TipT1,
		double TopSliceT0, double TopSliceT1,
		double BotSliceT0, double BotSliceT1,
		float TopBarePct, float TopPantsPct, float TopFloorPantsPct,
		float BotBarePct, float BotPantsPct, float BotFloorPantsPct,
		float TopMarginCm, float BotMarginCm,
		float MinTopR, float MaxTopR,
		float MinBotR, float MaxBotR,
		const TCHAR* Tag);

	bool CommitTaperedLimb(
		UPhysicsAsset* PA,
		const TArray<FTransform>& RefCompTM,
		const TArray<FVector>& SkirtPts,
		float CollisionThicknessCm,
		FPendingTaperedLimb& Spec,
		bool bEnforceHardInsideSkirt,
		FString& OutDiagSummary,
		FVector* OutCommittedTop = nullptr,
		FVector* OutCommittedBot = nullptr,
		double MaxStepATopCm = 2.4,
		double MaxStepABotCm = 2.2,
		bool bRelativeStepADrift = false,
		bool bRejectIfTooSmallOrOverlapping = false);

	UPhysicsAsset* BuildAnatomicalLegCapsulesFromMesh(
		USkeletalMesh* SkelMesh,
		UObject* OuterObj,
		float CollisionThicknessCm,
		const TArray<FVector>& DynamicSkirtVerts,
		FString& OutDiagSummary);

	void AppendMultiGarmentCapsules(
		USkeletalMesh* SkelMesh,
		UPhysicsAsset* TargetPA,
		EMurimClothGarmentType GarmentType,
		float CollisionThicknessCm,
		FString& InOutDiagSummary);

	UPhysicsAsset* BuildSkinnedTriangleMeshColliderFromMesh(
		USkeletalMesh* SkelMesh,
		UObject* OuterObj,
		float CollisionThicknessCm,
		const TArray<FVector>& DynamicSkirtVerts,
		FString& OutDiagSummary,
		bool bProxySagittaBoost = false);
}
