// Internal context and pass declarations for UMurimClothingAuditLibrary::AuditLiveSkeletalMesh3D.
#pragma once

#include "Audit/MurimAuditInternal.h"

namespace MurimAuditPasses
{
	struct FMurimLiveAuditContext
	{
		USkeletalMeshComponent* SkelComp = nullptr;
		USkeletalMesh* SkelMesh = nullptr;
		UWorld* World = nullptr;
		const FSkeletalMeshLODRenderData* LOD0 = nullptr;
		int32 ActiveLodIdx = 0;
		const FPositionVertexBuffer* PosVB = nullptr;
		const FSkinWeightVertexBuffer* SkinWeightBuf = nullptr;
		const FRawStaticIndexBuffer16or32Interface* IndexBuf = nullptr;
		const FReferenceSkeleton* RefSkel = nullptr;
		const TArray<FTransform>* CompTransforms = nullptr;
		TArray<FMatrix44f> RefToLocal;
		FTransform CompToWorld = FTransform::Identity;
		uint32 TotalVerts = 0;

		TArray<FVector> BoneSegStart;
		TArray<FVector> BoneSegEnd;
		TArray<uint8> IsLimbBone;
		TArray<uint8> IsLegThighBone;
		TArray<uint8> IsLegCalfBone;

		TArray<FVector> LivePos;
		TArray<int32> VertAnchorBone;
		TArray<EMurimGarmentLayer> VertLayer;
		TArray<uint8> VertIsClothDynamic;

		TMap<EMurimGarmentLayer, MurimAuditInternal::FTriSpatialGrid> LayerGrids;
		TArray<MurimAuditInternal::FAuditCapsule> ActiveCapsules;
		int32 ActiveSkinnedTriMeshCount = 0;
	};

	void BuildBoneCenterlines(FMurimLiveAuditContext& Ctx);

	void EvaluateLiveMeshAndCapsules(
		FMurimLiveAuditContext& Ctx,
		FMurimClothing3DAuditReport& Report);

	void RunLayerPenetrationAudit(
		const FMurimLiveAuditContext& Ctx,
		float PenetrationFailDepthMm,
		int32 PenetrationFailVertCount,
		bool bDrawDebugMarkers,
		float DebugDurationSec,
		EMurimAnimationTier AnimTier,
		FMurimClothing3DAuditReport& Report);

	void RunCapsuleCoverageAudit(
		const FMurimLiveAuditContext& Ctx,
		EMurimAnimationTier AnimTier,
		FMurimClothing3DAuditReport& Report);

	void RunTopologyAndStretchAudit(
		const FMurimLiveAuditContext& Ctx,
		EMurimAnimationTier AnimTier,
		FMurimClothing3DAuditReport& Report);

	void RunAPoseCyanInflationAudit(
		const FMurimLiveAuditContext& Ctx,
		bool bDrawDebugMarkers,
		float DebugDurationSec,
		FMurimClothing3DAuditReport& Report);

	void FinalizeAuditSummaryAndJson(
		FMurimClothing3DAuditReport& Report,
		const FString& OptionalSaveJsonPath);
}
