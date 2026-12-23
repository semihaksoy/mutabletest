// Spatial triangle grid, layer classifier, bone segment mapper & JSON builder declarations for 3D Clothing QA.
#pragma once

// Copyright MurimSim. Native UE 5.9 C++ 3D Clothing, Chaos Cloth & Capsule QA Auditor.

#include "MurimClothingAuditLibrary.h"

#include "ChaosCloth/ChaosClothConfig.h"
#include "ClothingAsset.h"
#include "ClothingSystemRuntimeTypes.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"

namespace MurimAuditInternal
{
	struct FAuditTriangle
	{
		FVector V0;
		FVector V1;
		FVector V2;
		FVector Normal;
		FVector MinB;
		FVector MaxB;
	};

	struct FAuditCapsule
	{
		FVector A;
		FVector B;
		float R0 = 0.0f;
		float R1 = 0.0f;
		FString BoneName;
	};

	struct FTriSpatialGrid
	{
		static constexpr float CellSize = 4.0f; // 4 cm spatial hash cells
		TArray<FAuditTriangle> Tris;
		TMap<FIntVector, TArray<int32>> Cells;
		FVector GlobalMin = FVector(1e9);
		FVector GlobalMax = FVector(-1e9);

		static FIntVector ToCell(const FVector& P)
		{
			return FIntVector(
				FMath::FloorToInt(P.X / CellSize),
				FMath::FloorToInt(P.Y / CellSize),
				FMath::FloorToInt(P.Z / CellSize));
		}

		void AddTriangle(const FVector& V0, const FVector& V1, const FVector& V2);

		static bool IntersectSegmentTriangle(
			const FVector& Origin,
			const FVector& Dir,
			double SegLen,
			const FAuditTriangle& Tri,
			double& OutT);

		bool TraceDeepestPiercing(
			const FVector& SegStart,
			const FVector& SegEnd,
			bool bAllowTwoSided,
			TArray<int32>& ScratchVisitedEpoch,
			int32 QueryEpoch,
			double& OutDepthCm,
			FVector& OutHitPos) const;

		bool TraceAnyHit(
			const FVector& SegStart,
			const FVector& SegEnd,
			double MinHitT,
			bool bAllowTwoSided,
			TArray<int32>& ScratchVisitedEpoch,
			int32 QueryEpoch) const;
	};

	FString ClassifyMaskRegionFromBone(const FString& BoneLower);
	FString LayerToString(EMurimGarmentLayer Layer);
	EMurimGarmentLayer ClassifySectionLayer(
		const USkeletalMesh* SkelMesh,
		const FSkelMeshRenderSection& Sec,
		FString& OutSlotName,
		FString& OutMatName,
		int32 ActiveLodIdx = 0);
	FName MapBoneToCanonicalLimbSegment(const FName& BoneName, FName& OutChildName, bool& bOutIsLimb);
	FVector ClosestPointOnSegment(const FVector& P, const FVector& A, const FVector& B, double& OutT);
	double SignedDistToCapsule(const FVector& P, const FAuditCapsule& Cap);
	float ComputePercentile(TArray<float>& Values, float Pct01);
	FString EscapeJson(const FString& In);
	FString SeverityToString(EMurimAuditSeverity S);
	FString TierToString(EMurimAnimationTier T);
	FString BuildJsonReport(const FMurimClothing3DAuditReport& R);
}
