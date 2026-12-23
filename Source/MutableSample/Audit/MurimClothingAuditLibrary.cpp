// Orchestrator for UMurimClothingAuditLibrary::AuditLiveSkeletalMesh3D.
#include "MurimClothingAuditLibrary.h"
#include "Audit/MurimAuditMaskBoundary.h"
#include "Audit/MurimAuditPasses.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothingAudit, Log, All);

void UMurimClothingAuditLibrary::ClearAuditDebugMarkers(UObject* WorldContextObject)
{
	if (WorldContextObject && WorldContextObject->GetWorld())
	{
		FlushPersistentDebugLines(WorldContextObject->GetWorld());
	}
}

FMurimClothing3DAuditReport UMurimClothingAuditLibrary::AuditLiveSkeletalMesh3D(
	USkeletalMeshComponent* SkelComp,
	float PenetrationFailDepthMm,
	int32 PenetrationFailVertCount,
	bool bDrawDebugMarkers,
	float DebugDurationSec,
	const FString& OptionalSaveJsonPath,
	EMurimAnimationTier AnimTier)
{
	using namespace MurimAuditInternal;
	using namespace MurimAuditPasses;

	FMurimClothing3DAuditReport Report;
	Report.AnimationTier = AnimTier;
	if (!SkelComp)
	{
		Report.SummaryText = TEXT("FAIL: Null USkeletalMeshComponent.");
		return Report;
	}
	USkeletalMesh* SkelMesh = SkelComp->GetSkeletalMeshAsset();
	if (!SkelMesh)
	{
		Report.SummaryText = TEXT("FAIL: Null USkeletalMesh on component.");
		return Report;
	}
	const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty())
	{
		Report.SummaryText = TEXT("FAIL: Missing LODRenderData.");
		return Report;
	}

	int32 ActiveLodIdx = (SkelComp->GetForcedLOD() > 0)
		? FMath::Clamp(SkelComp->GetForcedLOD() - 1, 0, RenderData->LODRenderData.Num() - 1)
		: 0;
	if (!RenderData->LODRenderData[ActiveLodIdx].StaticVertexBuffers.PositionVertexBuffer.GetAllowCPUAccess()
		|| !SkelComp->GetSkinWeightBuffer(ActiveLodIdx))
	{
		ActiveLodIdx = 0;
	}
	const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[ActiveLodIdx];
	const FSkinWeightVertexBuffer* SkinWeightBuf = SkelComp->GetSkinWeightBuffer(ActiveLodIdx);
	const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD0.MultiSizeIndexContainer.IsIndexBufferValid()
		? LOD0.MultiSizeIndexContainer.GetIndexBuffer()
		: nullptr;
	if (!SkinWeightBuf || !IndexBuf)
	{
		Report.SummaryText = TEXT("FAIL: Missing SkinWeightVertexBuffer or IndexBuffer on LOD0.");
		return Report;
	}

	// Ensure parallel Chaos Cloth simulation has finished writing current frame data
	SkelComp->WaitForExistingParallelClothSimulation_GameThread();

	const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
	const uint32 TotalVerts = PosVB.GetNumVertices();
	Report.TotalLOD0Verts = (int32)TotalVerts;
	Report.TotalLOD0Sections = LOD0.RenderSections.Num();

	FMurimLiveAuditContext Ctx;
	Ctx.SkelComp = SkelComp;
	Ctx.SkelMesh = SkelMesh;
	Ctx.World = SkelComp->GetWorld();
	Ctx.LOD0 = &LOD0;
	Ctx.ActiveLodIdx = ActiveLodIdx;
	Ctx.PosVB = &PosVB;
	Ctx.SkinWeightBuf = SkinWeightBuf;
	Ctx.IndexBuf = IndexBuf;
	Ctx.RefSkel = &SkelMesh->GetRefSkeleton();
	Ctx.CompTransforms = &SkelComp->GetComponentSpaceTransforms();
	SkelComp->CacheRefToLocalMatrices(Ctx.RefToLocal);
	Ctx.CompToWorld = SkelComp->GetComponentTransform();
	Ctx.TotalVerts = TotalVerts;

	// 1. Precompute canonical bone-segment centerlines in live component space
	BuildBoneCenterlines(Ctx);

	// 2. Evaluate exact component-space skinned + live Chaos Cloth positions and extract active colliders
	EvaluateLiveMeshAndCapsules(Ctx, Report);

	// 3. Bone-Centerline-to-Surface Segment Piercing Penetration Audit
	RunLayerPenetrationAudit(Ctx, PenetrationFailDepthMm, PenetrationFailVertCount, bDrawDebugMarkers, DebugDurationSec, AnimTier, Report);

	// 4. Live 3D Capsule Coverage Audit
	RunCapsuleCoverageAudit(Ctx, AnimTier, Report);

	// 5. Static MeshReshape Needle-Spike Check & Live Pose/Cloth Edge-Stretch Check
	RunTopologyAndStretchAudit(Ctx, AnimTier, Report);

	// 6. HARD GATE: A-Pose Capsule CYAN & Zero Outward Hip/Thigh Inflation Check
	RunAPoseCyanInflationAudit(Ctx, bDrawDebugMarkers, DebugDurationSec, Report);

	// 7. HARD GATE: Live Animated Exposed-Mask-Boundary (Over-Masking / Skin-Hole) Audit
	RunExposedMaskBoundaryAudit(
		LOD0, PosVB, IndexBuf, TotalVerts, Ctx.LivePos, Ctx.VertAnchorBone, Ctx.VertLayer,
		Ctx.LayerGrids, *Ctx.RefSkel, Ctx.CompToWorld, Ctx.World, bDrawDebugMarkers, DebugDurationSec, Report);

	// 8. Finalize overall verdict, human-readable summary & optional JSON export
	FinalizeAuditSummaryAndJson(Report, OptionalSaveJsonPath);

	UE_LOG(LogMurimClothingAudit, Display, TEXT("\n%s"), *Report.SummaryText);
	return Report;
}
