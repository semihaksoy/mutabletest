// Topology spike/stretch audit, A-Pose cyan capsule inflation gate, and summary/JSON serializer.
#include "Audit/MurimAuditPasses.h"

namespace MurimAuditPasses
{
	using namespace MurimAuditInternal;

	void RunTopologyAndStretchAudit(
		const FMurimLiveAuditContext& Ctx,
		EMurimAnimationTier AnimTier,
		FMurimClothing3DAuditReport& Report)
	{
		const FSkeletalMeshLODRenderData& LOD0 = *Ctx.LOD0;
		const FPositionVertexBuffer& PosVB = *Ctx.PosVB;
		const FRawStaticIndexBuffer16or32Interface* IndexBuf = Ctx.IndexBuf;
		const uint32 TotalVerts = Ctx.TotalVerts;

		TArray<FVector3f> NeighborSum;
		NeighborSum.Init(FVector3f::ZeroVector, TotalVerts);
		TArray<float> NeighborEdgeSum;
		NeighborEdgeSum.Init(0.0f, TotalVerts);
		TArray<int32> NeighborCount;
		NeighborCount.Init(0, TotalVerts);
		TSet<uint64> SeenEdges;
		SeenEdges.Reserve(TotalVerts * 3);

		auto ProcessEdge = [&](uint32 A, uint32 B)
		{
			if (A == B || A >= TotalVerts || B >= TotalVerts) { return; }
			const uint32 Lo = FMath::Min(A, B);
			const uint32 Hi = FMath::Max(A, B);
			const uint64 Key = ((uint64)Lo << 32) | (uint64)Hi;
			bool bAlready = false;
			SeenEdges.Add(Key, &bAlready);
			if (bAlready) { return; }

			const FVector3f RestA = PosVB.VertexPosition(Lo);
			const FVector3f RestB = PosVB.VertexPosition(Hi);
			const float RestLen = FVector3f::Dist(RestA, RestB);

			NeighborSum[Lo] += RestB;
			NeighborEdgeSum[Lo] += RestLen;
			NeighborCount[Lo] += 1;
			NeighborSum[Hi] += RestA;
			NeighborEdgeSum[Hi] += RestLen;
			NeighborCount[Hi] += 1;

			// Live Chaos Cloth edge-explosion check (catches genuine cloth tearing/blowups >= 6cm / 4.5x
			// without false-failing on small jagged-hem or side-slit seam openings; StaticSpikeCount guards all layers!)
			if (RestLen >= 0.4f && (Ctx.VertIsClothDynamic[Lo] != 0 || Ctx.VertIsClothDynamic[Hi] != 0))
			{
				const float LiveLen = (float)FVector::Dist(Ctx.LivePos[Lo], Ctx.LivePos[Hi]);
				const float Ratio = LiveLen / RestLen;
				if (Ratio > Report.MaxPoseStretchRatio)
				{
					Report.MaxPoseStretchRatio = Ratio;
				}
				if (Ratio > 4.5f && (LiveLen - RestLen) >= 6.0f)
				{
					++Report.PoseStretchEdgeCount;
				}
			}
		};

		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
		{
			if (Sec.NumVertices == 0) { continue; }
			const EMurimGarmentLayer Layer = Ctx.VertLayer[Sec.BaseVertexIndex];
			if (Layer == EMurimGarmentLayer::BodySkin || Layer == EMurimGarmentLayer::HairOrFace || Layer == EMurimGarmentLayer::Unknown)
			{
				continue;
			}
			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				const uint32 I0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
				const uint32 I1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
				const uint32 I2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
				ProcessEdge(I0, I1);
				ProcessEdge(I1, I2);
				ProcessEdge(I2, I0);
			}
		}

		// Outlier needle-spike detector in reshaped rest PosVB (catches BodyMuscleDef/Heroic needle spikes
		// without false-triggering on coarse jagged cloth hem tips!):
		// Compute 1-ring neighbor spread (base radius around centroid) and require Aspect = Disp / BaseRadius >= 2.8x.
		TArray<float> RingSpreadSum;
		RingSpreadSum.Init(0.0f, TotalVerts);
		for (uint64 EdgeKey : SeenEdges)
		{
			const uint32 Lo = (uint32)(EdgeKey >> 32);
			const uint32 Hi = (uint32)(EdgeKey & 0xFFFFFFFFu);
			if (NeighborCount[Lo] >= 4)
			{
				const FVector3f CentLo = NeighborSum[Lo] / (float)NeighborCount[Lo];
				RingSpreadSum[Lo] += FVector3f::Dist(PosVB.VertexPosition(Hi), CentLo);
			}
			if (NeighborCount[Hi] >= 4)
			{
				const FVector3f CentHi = NeighborSum[Hi] / (float)NeighborCount[Hi];
				RingSpreadSum[Hi] += FVector3f::Dist(PosVB.VertexPosition(Lo), CentHi);
			}
		}

		for (uint32 v = 0; v < TotalVerts; ++v)
		{
			if (NeighborCount[v] < 4) { continue; }
			const FVector3f AvgPos = NeighborSum[v] / (float)NeighborCount[v];
			const float BaseRadius = FMath::Max(RingSpreadSum[v] / (float)NeighborCount[v], 0.25f);
			const float DispCm = FVector3f::Dist(PosVB.VertexPosition(v), AvgPos);
			const float Aspect = DispCm / BaseRadius;
			const float DispMm = DispCm * 10.0f;
			if (DispCm >= 2.5f && Aspect >= 2.8f)
			{
				++Report.StaticSpikeCount;
				Report.MaxStaticSpikeMm = FMath::Max(Report.MaxStaticSpikeMm, DispMm);
			}
		}

		const int32 StretchFailEdgeLimit =
			(AnimTier == EMurimAnimationTier::Tier3_Acrobatic) ? 180 :
			(AnimTier == EMurimAnimationTier::Tier2_Dynamic) ? 140 : 60;
		const float StretchFailRatioLimit =
			(AnimTier == EMurimAnimationTier::Tier3_Acrobatic) ? 5.0f : 4.0f;

		if (Report.StaticSpikeCount > 0 || (Report.PoseStretchEdgeCount > StretchFailEdgeLimit && Report.MaxPoseStretchRatio > StretchFailRatioLimit))
		{
			Report.bTopologyAndStretchPassed = false;
		}
		else if (Report.PoseStretchEdgeCount > 15)
		{
			++Report.WarnCount;
		}
	}

	void RunAPoseCyanInflationAudit(
		const FMurimLiveAuditContext& Ctx,
		bool bDrawDebugMarkers,
		float DebugDurationSec,
		FMurimClothing3DAuditReport& Report)
	{
		// HARD GATE: A-Pose Capsule CYAN & Zero Outward Hip/Thigh Inflation Check
		const FReferenceSkeleton& RefSkel = *Ctx.RefSkel;
		const TArray<FTransform>& CompTransforms = *Ctx.CompTransforms;
		const FPositionVertexBuffer& PosVB = *Ctx.PosVB;
		UWorld* World = Ctx.World;

		bool bDetectedAPose = true;
		const TCHAR* CheckBones[] = { TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r") };
		int32 CheckedCnt = 0;
		for (const TCHAR* BName : CheckBones)
		{
			const int32 BIdx = RefSkel.FindBoneIndex(BName);
			if (BIdx != INDEX_NONE && Ctx.RefToLocal.IsValidIndex(BIdx))
			{
				++CheckedCnt;
				const FMatrix44f& M = Ctx.RefToLocal[BIdx];
				const float TransErr = FVector3f(M.M[3][0], M.M[3][1], M.M[3][2]).Size();
				const float RotTrace = M.M[0][0] + M.M[1][1] + M.M[2][2];
				// Identity matrix has Trace == 3.0; 3 deg rotation has Trace ~ 2.997
				if (TransErr > 1.5f || RotTrace < 2.992f)
				{
					bDetectedAPose = false;
					break;
				}
			}
		}
		Report.bIsAPoseDetected = (CheckedCnt >= 4 && bDetectedAPose);

		if (!Report.bIsAPoseDetected || !Report.bClothSimActive || (Ctx.ActiveCapsules.IsEmpty() && Ctx.ActiveSkinnedTriMeshCount <= 0))
		{
			return;
		}

		const int32 PelIdx = RefSkel.FindBoneIndex(TEXT("pelvis"));
		const FVector PelvisRef = (PelIdx != INDEX_NONE && CompTransforms.IsValidIndex(PelIdx))
			? CompTransforms[PelIdx].GetLocation()
			: FVector(0.0, 0.0, 93.0);

		// (a) Per-capsule overlap against rest A-Pose dynamic cloth skirt vertices (exact RED capsule detector!)
		const int32 NumCaps = Ctx.ActiveCapsules.Num();
		TArray<int32> CapOverlapVerts;
		TArray<float> CapMaxOverlapMm;
		CapOverlapVerts.Init(0, NumCaps);
		CapMaxOverlapMm.Init(0.0f, NumCaps);

		int32 InflatedMarkers = 0;
		for (uint32 v = 0; v < Ctx.TotalVerts; ++v)
		{
			if (Ctx.VertLayer[v] != EMurimGarmentLayer::ClothSkirt || Ctx.VertIsClothDynamic[v] == 0)
			{
				continue;
			}
			const FVector RestP = (FVector)PosVB.VertexPosition(v);
			const FVector LiveP = Ctx.LivePos[v];

			for (int32 ci = 0; ci < NumCaps; ++ci)
			{
				const double SD = SignedDistToCapsule(RestP, Ctx.ActiveCapsules[ci]);
				if (SD < -0.05) // > 0.5 mm penetration into Capsule+Thickness -> turns capsule RED!
				{
					const float OverlapMm = (float)(-SD * 10.0);
					++CapOverlapVerts[ci];
					CapMaxOverlapMm[ci] = FMath::Max(CapMaxOverlapMm[ci], OverlapMm);
				}
			}

			// (b) Outward radial inflation in hip & upper/mid-thigh zone (Z >= 70cm): detects visible saddlebag/hip bulge
			//     without false-failing on loose lower-hem flaps hanging straight down under natural gravity below Z=70cm!
			if (RestP.Z >= 70.0)
			{
				const double RestRad = FMath::Sqrt(FMath::Square(RestP.X - PelvisRef.X) + FMath::Square(RestP.Y - PelvisRef.Y));
				const double LiveRad = FMath::Sqrt(FMath::Square(LiveP.X - PelvisRef.X) + FMath::Square(LiveP.Y - PelvisRef.Y));
				const float OutwardMm = (float)((LiveRad - RestRad) * 10.0);
				if (OutwardMm > Report.APoseMaxOutwardInflationMm)
				{
					Report.APoseMaxOutwardInflationMm = OutwardMm;
				}
				if (OutwardMm >= 10.0f)
				{
					++Report.APoseOutwardInflationVerts;
					if (bDrawDebugMarkers && World && InflatedMarkers < 80)
					{
						DrawDebugSphere(World, Ctx.CompToWorld.TransformPosition(LiveP), 0.95f, 6, FColor::Orange, false, DebugDurationSec, SDPG_Foreground, 0.25f);
						++InflatedMarkers;
					}
				}
			}
		}

		for (int32 ci = 0; ci < NumCaps; ++ci)
		{
			const bool bIsUpper = Ctx.ActiveCapsules[ci].BoneName.Contains(TEXT("pelvis"), ESearchCase::IgnoreCase)
				|| Ctx.ActiveCapsules[ci].BoneName.Contains(TEXT("thigh"), ESearchCase::IgnoreCase);
			if (CapOverlapVerts[ci] >= 3 && CapMaxOverlapMm[ci] >= 1.5f)
			{
				++Report.APoseRedTotalCapsuleCount;
				if (bIsUpper)
				{
					++Report.APoseRedUpperCapsuleCount;
				}
				Report.APoseMaxCapsuleOverlapMm = FMath::Max(Report.APoseMaxCapsuleOverlapMm, CapMaxOverlapMm[ci]);
				Report.APoseRedCapsuleSummary += FString::Printf(TEXT("%s(%dv/+%.1fmm) "),
					*Ctx.ActiveCapsules[ci].BoneName, CapOverlapVerts[ci], CapMaxOverlapMm[ci]);
			}
		}

		// Hard Gate:
		//  1. Upper capsules (pelvis/thigh_l/thigh_r) MUST stay strictly inside rest A-Pose skirt (0 RED caps, <=1.5mm).
		//  2. Live A-Pose hip/upper-thigh outward inflation MUST stay < 22.0mm max and < 80 verts >= 10.0mm
		//     (separates natural ~6..15mm gravity slit settle cleanly from true +40..160mm capsule hip bulges!).
		if (Report.APoseRedUpperCapsuleCount > 0 ||
			Report.APoseMaxOutwardInflationMm >= 22.0f ||
			Report.APoseOutwardInflationVerts >= 80)
		{
			Report.bAPoseInflationPassed = false;
		}
		else if (Report.APoseRedTotalCapsuleCount > 0 || Report.APoseMaxOutwardInflationMm >= 16.0f)
		{
			++Report.WarnCount;
		}
	}

	void FinalizeAuditSummaryAndJson(
		FMurimClothing3DAuditReport& Report,
		const FString& OptionalSaveJsonPath)
	{
		Report.bOverallPassed = Report.bPenetrationPassed && Report.bCapsuleCoveragePassed && Report.bTopologyAndStretchPassed && Report.bAPoseInflationPassed && Report.bMaskBoundaryPassed;
		Report.Severity = !Report.bOverallPassed
			? EMurimAuditSeverity::Fail
			: (Report.WarnCount > 0 ? EMurimAuditSeverity::Warn : EMurimAuditSeverity::Pass);

		FString Summary;
		Summary += FString::Printf(
			TEXT("[%s|%s] LOD0=%d verts/%d secs | ClothSim=%s (%d simVerts, %d caps, thick=%.2fcm) | Spikes=%d (max %.1fmm) | StretchEdges=%d (max %.2fx) | Warns=%d\n"),
			*SeverityToString(Report.Severity),
			*TierToString(Report.AnimationTier),
			Report.TotalLOD0Verts, Report.TotalLOD0Sections,
			Report.bClothSimActive ? TEXT("ACTIVE") : TEXT("OFF"),
			Report.TotalClothSimVerts, Report.ActiveCapsuleCount, Report.ClothCollisionThicknessCm,
			Report.StaticSpikeCount, Report.MaxStaticSpikeMm,
			Report.PoseStretchEdgeCount, Report.MaxPoseStretchRatio,
			Report.WarnCount);
		if (Report.bIsAPoseDetected && Report.bClothSimActive)
		{
			Summary += FString::Printf(
				TEXT("  [%s] APoseCyanGate: redUpperCaps=%d redTotalCaps=%d maxOverlap=%.1fmm | outwardInflate=%dv (max=+%.1fmm) %s\n"),
				Report.bAPoseInflationPassed ? TEXT("PASS") : TEXT("FAIL"),
				Report.APoseRedUpperCapsuleCount, Report.APoseRedTotalCapsuleCount, Report.APoseMaxCapsuleOverlapMm,
				Report.APoseOutwardInflationVerts, Report.APoseMaxOutwardInflationMm,
				*Report.APoseRedCapsuleSummary);
		}

		for (const FMurimPenetrationPairReport& P : Report.PenetrationPairs)
		{
			Summary += FString::Printf(
				TEXT("  [%s] %s: severe=%d (any=%d/%d) max=%.1fmm p95=%.1fmm worstBone=%s\n"),
				*SeverityToString(P.Severity),
				*P.PairName, P.SeverePenetratingVerts, P.PenetratingVerts, P.TestedInnerVerts,
				P.MaxDepthMm, P.P95DepthMm, *P.WorstBoneName);
		}
		for (const FMurimCapsuleCoverageRegionReport& C : Report.CapsuleRegions)
		{
			Summary += FString::Printf(
				TEXT("  [%s] CapCover %s: outside=%d/%d (%.1f%%) p95=+%.1fmm max=+%.1fmm\n"),
				C.bPassed ? TEXT("PASS") : TEXT("FAIL"),
				*C.RegionName, C.OutsideCount, C.TestedVerts, C.PctOutside,
				C.P95ProtrusionMm, C.MaxProtrusionMm);
		}
		if (Report.TotalMaskBoundaryVerts > 0 || Report.ExposedMaskBoundaryVerts > 0)
		{
			Summary += FString::Printf(
				TEXT("  [%s] MaskBoundaryGate: exposed=%d/%d verts (%d loops) worst=%s (%s)\n"),
				Report.bMaskBoundaryPassed ? TEXT("PASS") : TEXT("FAIL"),
				Report.ExposedMaskBoundaryVerts, Report.TotalMaskBoundaryVerts, Report.ExposedMaskLoopCount,
				*Report.WorstExposedMaskRegion, *Report.WorstExposedMaskBone);
			for (const FMurimExposedMaskRegionReport& M : Report.ExposedMaskRegions)
			{
				if (M.ExposedBoundaryVerts > 0)
				{
					Summary += FString::Printf(
						TEXT("    [%s] MaskRegion %s: exposed=%d/%d worstBone=%s\n"),
						M.bPassed ? TEXT("PASS") : TEXT("FAIL"),
						*M.RegionName, M.ExposedBoundaryVerts, M.TestedBoundaryVerts, *M.WorstBoneName);
				}
			}
		}
		Report.SummaryText = Summary;
		Report.JsonReport = BuildJsonReport(Report);

		if (!OptionalSaveJsonPath.IsEmpty())
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(OptionalSaveJsonPath), true);
			FFileHelper::SaveStringToFile(Report.JsonReport, *OptionalSaveJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	}
}
