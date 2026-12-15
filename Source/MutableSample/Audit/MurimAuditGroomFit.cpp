// Native UE 5.9 C++ 3D Groom Fit Auditor (Hair, Beard, Mustache, Eyebrows vs live morphed HeadSkin).
#include "Audit/MurimAuditGroomFitInternal.h"

FMurimGroomFitAuditReport UMurimClothingAuditLibrary::AuditLiveGroomFit3D(
	USkeletalMeshComponent* SkelComp,
	float PokeFailDepthMm,
	int32 PokeFailVertCount,
	float FloatFailP10Mm,
	bool bDrawDebugMarkers,
	float DebugDurationSec)
{
	using namespace MurimAuditInternal;
	using namespace MurimGroomAuditInternal;

	FMurimGroomFitAuditReport Report;
	if (!SkelComp)
	{
		Report.SummaryJson = SerializeGroomReportJson(Report);
		return Report;
	}
	USkeletalMesh* SkelMesh = SkelComp->GetSkeletalMeshAsset();
	if (!SkelMesh)
	{
		Report.SummaryJson = SerializeGroomReportJson(Report);
		return Report;
	}
	const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
	if (!RenderData || RenderData->LODRenderData.IsEmpty())
	{
		Report.SummaryJson = SerializeGroomReportJson(Report);
		return Report;
	}

	const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
	const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
	const FSkinWeightVertexBuffer* SkinWeightBuf = SkelComp->GetSkinWeightBuffer(0);
	const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD0.MultiSizeIndexContainer.GetIndexBuffer();
	if (!SkinWeightBuf || !IndexBuf)
	{
		Report.SummaryJson = SerializeGroomReportJson(Report);
		return Report;
	}

	const uint32 TotalVerts = PosVB.GetNumVertices();
	const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
	const TArray<FMatrix44f>& RefBasesInv = SkelMesh->GetRefBasesInvMatrix();
	const TArray<FTransform>& CompTransforms = SkelComp->GetComponentSpaceTransforms();
	const int32 NumBones = FMath::Min3(RefSkel.GetNum(), RefBasesInv.Num(), CompTransforms.Num());
	if (TotalVerts == 0 || NumBones <= 0)
	{
		Report.SummaryJson = SerializeGroomReportJson(Report);
		return Report;
	}

	TArray<FMatrix44f> RefToLocal;
	RefToLocal.SetNumUninitialized(NumBones);
	for (int32 b = 0; b < NumBones; ++b)
	{
		RefToLocal[b] = RefBasesInv[b] * FMatrix44f(CompTransforms[b].ToMatrixWithScale());
	}

	const int32 MaxInfluences = FMath::Min<int32>((int32)SkinWeightBuf->GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);
	TArray<FVector> LivePos;
	LivePos.SetNumZeroed(TotalVerts);

	TArray<uint32> HeadVerts;
	TArray<FVector> HeadNormals;
	HeadNormals.SetNumZeroed(TotalVerts);
	FTriSpatialGrid HeadGrid;

	TMap<EGroomSlotKind, FGroomBucket> Buckets;

	// 1. Evaluate skinned component-space positions ONLY for HeadSkin + Groom sections
	for (int32 SecIdx = 0; SecIdx < LOD0.RenderSections.Num(); ++SecIdx)
	{
		const FSkelMeshRenderSection& Sec = LOD0.RenderSections[SecIdx];
		FString SlotName;
		const EGroomSlotKind Kind = ClassifyGroomSlot(SkelMesh, Sec, SlotName);
		if (Kind == EGroomSlotKind::None)
		{
			continue;
		}

		for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
		{
			const uint32 GlobalIdx = Sec.BaseVertexIndex + LocalIdx;
			if (GlobalIdx >= TotalVerts) { continue; }

			const FVector3f RestPos = PosVB.VertexPosition(GlobalIdx);
			const FSkinWeightInfo Weights = SkinWeightBuf->GetVertexSkinWeights(GlobalIdx);
			FVector3f SkinnedPos3f = FVector3f::ZeroVector;
			float TotalW = 0.0f;
			for (int32 k = 0; k < MaxInfluences; ++k)
			{
				const uint16 W16 = Weights.InfluenceWeights[k];
				if (W16 == 0) { continue; }
				const int32 MapIdx = (int32)Weights.InfluenceBones[k];
				if (!Sec.BoneMap.IsValidIndex(MapIdx)) { continue; }
				const int32 RefBoneIdx = (int32)Sec.BoneMap[MapIdx];
				if (!RefToLocal.IsValidIndex(RefBoneIdx)) { continue; }
				const float W = (float)W16 / 65535.0f;
				SkinnedPos3f += RefToLocal[RefBoneIdx].TransformPosition(RestPos) * W;
				TotalW += W;
			}
			if (TotalW > 1e-4f && FMath::Abs(TotalW - 1.0f) > 1e-3f)
			{
				SkinnedPos3f /= TotalW;
			}
			LivePos[GlobalIdx] = (FVector)SkinnedPos3f;

			if (Kind == EGroomSlotKind::HeadSkin)
			{
				HeadVerts.Add(GlobalIdx);
			}
		}

		if (Kind == EGroomSlotKind::HeadSkin)
		{
			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				const uint32 I0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
				const uint32 I1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
				const uint32 I2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
				if (I0 < TotalVerts && I1 < TotalVerts && I2 < TotalVerts)
				{
					const FVector& V0 = LivePos[I0];
					const FVector& V1 = LivePos[I1];
					const FVector& V2 = LivePos[I2];
					HeadGrid.AddTriangle(V0, V1, V2);
					const FVector FaceN = FVector::CrossProduct(V2 - V0, V1 - V0);
					HeadNormals[I0] += FaceN;
					HeadNormals[I1] += FaceN;
					HeadNormals[I2] += FaceN;
				}
			}
		}
		else
		{
			FGroomBucket& B = Buckets.FindOrAdd(Kind);
			B.Kind = Kind;
			B.Slots.AddUnique(SlotName);
			B.VertIndices.Reserve(B.VertIndices.Num() + (int32)Sec.NumVertices);
			for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
			{
				const uint32 GlobalIdx = Sec.BaseVertexIndex + LocalIdx;
				if (GlobalIdx < TotalVerts) { B.VertIndices.Add(GlobalIdx); }
			}
			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				const uint32 I0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
				const uint32 I1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
				const uint32 I2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
				if (I0 < TotalVerts && I1 < TotalVerts && I2 < TotalVerts)
				{
					B.Grid.AddTriangle(LivePos[I0], LivePos[I1], LivePos[I2]);
				}
			}
		}
	}

	Report.bValidMesh = (!HeadVerts.IsEmpty() && !HeadGrid.Tris.IsEmpty());
	Report.HeadSkinVertCount = HeadVerts.Num();
	Report.HeadSkinTriCount = HeadGrid.Tris.Num();
	if (!Report.bValidMesh)
	{
		Report.SummaryJson = SerializeGroomReportJson(Report);
		return Report;
	}

	// 2. Normalize HeadSkin vertex normals & auto-verify outward orientation against HeadCentroid
	FVector HeadCentroid = FVector::ZeroVector;
	for (uint32 VIdx : HeadVerts)
	{
		HeadCentroid += LivePos[VIdx];
	}
	HeadCentroid /= (double)HeadVerts.Num();

	double OutwardVote = 0.0;
	for (uint32 VIdx : HeadVerts)
	{
		HeadNormals[VIdx] = HeadNormals[VIdx].GetSafeNormal();
		OutwardVote += FVector::DotProduct(HeadNormals[VIdx], LivePos[VIdx] - HeadCentroid);
	}
	const double NormalSign = (OutwardVote < 0.0) ? -1.0 : 1.0;
	if (NormalSign < 0.0)
	{
		for (uint32 VIdx : HeadVerts) { HeadNormals[VIdx] = -HeadNormals[VIdx]; }
		for (FAuditTriangle& Tri : HeadGrid.Tris) { Tri.Normal = -Tri.Normal; }
	}

	const FTransform CompToWorld = SkelComp->GetComponentTransform();
	UWorld* World = SkelComp->GetWorld();
	TArray<int32> HeadEpoch;
	HeadEpoch.Init(0, HeadGrid.Tris.Num());
	int32 HeadQueryId = 0;

	// Resolve head bone component-space transform for animation-safe anatomical exclusions (Ear Pinna, Nose Wing)
	const int32 HeadBoneIdx = RefSkel.FindBoneIndex(TEXT("head"));
	const bool bHasHeadBone = (HeadBoneIdx != INDEX_NONE && CompTransforms.IsValidIndex(HeadBoneIdx));
	const FTransform HeadBoneTM = bHasHeadBone ? CompTransforms[HeadBoneIdx] : FTransform(HeadCentroid);

	// 3. Audit each active groom category (Hair, Beard, Mustache, Eyebrows, Eyelashes)
	const EGroomSlotKind Order[5] = {
		EGroomSlotKind::Hair,
		EGroomSlotKind::Beard,
		EGroomSlotKind::Mustache,
		EGroomSlotKind::Eyebrows,
		EGroomSlotKind::Eyelashes
	};

	bool bAnyFail = false;
	bool bAnyWarn = false;

	for (EGroomSlotKind Kind : Order)
	{
		FGroomBucket* B = Buckets.Find(Kind);
		if (!B || B->Grid.Tris.IsEmpty())
		{
			continue;
		}

		FMurimGroomCategoryFitResult Res;
		Res.Category = GroomKindToString(Kind);
		Res.MaterialSlots = B->Slots;
		Res.GroomVertCount = B->VertIndices.Num();
		Res.GroomTriCount = B->Grid.Tris.Num();

		const FVector Pad(3.2, 3.2, 3.2);
		const FVector GMin = B->Grid.GlobalMin - Pad;
		const FVector GMax = B->Grid.GlobalMax + Pad;

		TArray<int32> GroomEpoch;
		GroomEpoch.Init(0, B->Grid.Tris.Num());
		int32 GroomQueryId = 0;

		// 3A. Metric A: Exterior-Verified Radial Poke-Through (skipped for Eyelashes; excludes Ear Pinna & Nose Wing false positives)
		const FVector CategoryCenter = (Kind == EGroomSlotKind::Hair)
			? (HeadCentroid + FVector(0.0, 0.0, 4.5))
			: (Kind == EGroomSlotKind::Eyebrows
				? (HeadCentroid + FVector(0.0, 0.0, 2.5))
				: (HeadCentroid + FVector(0.0, 0.0, -3.5)));

		TArray<float> PokeDepthsMm;
		double MaxPokeMm = 0.0;
		const double MinPokeReportCm = 0.25; // 2.5mm ignores normal hair-card root embed

		if (Kind != EGroomSlotKind::Eyelashes)
		for (uint32 HIdx : HeadVerts)
		{
			const FVector& P = LivePos[HIdx];
			if (P.X < GMin.X || P.X > GMax.X || P.Y < GMin.Y || P.Y > GMax.Y || P.Z < GMin.Z || P.Z > GMax.Z)
			{
				continue;
			}
			// Anatomical protrusion exclusions in head-bone local space (X=Up, Y=Forward, Z=Left):
			//  - Outer Ear Pinna (|Z| >= 7.35cm) naturally protrudes past hair/sideburns tucked behind the ear
			//  - Nasal Wing / Tip naturally overhangs upper mustache roots
			if (bHasHeadBone)
			{
				const FVector HL = HeadBoneTM.InverseTransformPosition(P);
				if ((Kind == EGroomSlotKind::Hair || Kind == EGroomSlotKind::Beard) &&
					FMath::Abs(HL.Z) >= 7.35 && HL.Y >= -4.8 && HL.Y <= 2.8 && HL.X >= -1.5 && HL.X <= 8.5)
				{
					continue;
				}
				if (Kind == EGroomSlotKind::Mustache &&
					FMath::Abs(HL.Z) <= 4.0 && HL.Y >= 8.2 && HL.X >= -0.4)
				{
					continue;
				}
			}
			const FVector& N = HeadNormals[HIdx];
			if (N.SizeSquared() < 0.25) { continue; }

			const FVector RadialVec = P - CategoryCenter;
			const double RadialLen = RadialVec.Size();
			if (RadialLen < 3.0) { continue; }
			const FVector OutDir = RadialVec / RadialLen;

			// Must face outward radially (rejects inner mouth, eye sockets, nostrils, inner ear folds)
			if (FVector::DotProduct(OutDir, N) < 0.35)
			{
				continue;
			}

			// Step 1: Exterior verification — reject internal HeadSkin geometry (mouth cavity, ear canal, back of ear)
			++HeadQueryId;
			if (HeadGrid.TraceAnyHit(P + OutDir * 0.08, P + OutDir * 12.0, 0.04, true, HeadEpoch, HeadQueryId))
			{
				continue;
			}

			// Step 2: Outward coverage test — if an outer groom layer covers P along +OutDir within 4cm, skin is NOT exposed
			++GroomQueryId;
			if (B->Grid.TraceAnyHit(P + OutDir * 0.01, P + OutDir * 4.0, 0.01, true, GroomEpoch, GroomQueryId))
			{
				continue;
			}

			// Step 3: Radial inward test toward CategoryCenter (2.5mm .. 20mm inside head volume)
			++GroomQueryId;
			double HitDistCm = 0.0;
			FVector HitPos = FVector::ZeroVector;
			if (!TraceNearestHitCm(B->Grid, P, -OutDir, 2.0, MinPokeReportCm, GroomEpoch, GroomQueryId, HitDistCm, HitPos))
			{
				continue;
			}

			// Step 4: Thin-ear traversal guard — reject if inward ray exits HeadSkin before hitting the groom
			if (HitDistCm > 0.12)
			{
				++HeadQueryId;
				if (HeadGrid.TraceAnyHit(P - OutDir * 0.03, HitPos + OutDir * 0.02, 0.02, true, HeadEpoch, HeadQueryId))
				{
					continue;
				}
			}

			const float DepthMm = (float)(HitDistCm * 10.0);
			PokeDepthsMm.Add(DepthMm);
			++Res.PokeThroughVertCount;
			if (DepthMm >= PokeFailDepthMm)
			{
				++Res.SeverePokeVertCount;
			}
			if ((double)DepthMm > MaxPokeMm)
			{
				MaxPokeMm = (double)DepthMm;
				Res.WorstPokeWorldPos = CompToWorld.TransformPosition(P);
			}
			if (bDrawDebugMarkers && World && DepthMm >= PokeFailDepthMm && Res.SeverePokeVertCount <= 48)
			{
				DrawDebugSphere(World, CompToWorld.TransformPosition(P), 0.35f, 6, FColor::Red, false, DebugDurationSec, 0, 0.12f);
			}
		}

		Res.MaxPokeDepthMm = (float)MaxPokeMm;
		Res.P95PokeDepthMm = ComputePercentile(PokeDepthsMm, 0.95f);

		// 3B. Metric B: Floating groom root distance percentiles & buried groom percentage
		const int32 Stride = FMath::Max(1, B->VertIndices.Num() / 3500);
		TArray<float> RootOutsideDistsMm;
		RootOutsideDistsMm.Reserve(B->VertIndices.Num() / Stride + 1);
		int32 SampledCount = 0;
		int32 BuriedCount = 0;
		double BestFloatDistMm = -1.0;

		for (int32 i = 0; i < B->VertIndices.Num(); i += Stride)
		{
			const FVector& G = LivePos[B->VertIndices[i]];
			++HeadQueryId;
			double DistCm = 0.0;
			FVector ClosestPt = FVector::ZeroVector;
			FVector ClosestN = FVector::ZeroVector;
			if (!FindNearestSurfacePoint(HeadGrid, G, HeadEpoch, HeadQueryId, DistCm, ClosestPt, ClosestN))
			{
				continue;
			}
			++SampledCount;
			const float DistMm = (float)(DistCm * 10.0);
			const double SideDot = FVector::DotProduct((G - ClosestPt).GetSafeNormal(), ClosestN);
			if (SideDot < -0.15 && DistMm >= 1.5f)
			{
				++BuriedCount;
				RootOutsideDistsMm.Add(0.0f);
			}
			else
			{
				RootOutsideDistsMm.Add(DistMm);
				if ((double)DistMm > BestFloatDistMm)
				{
					BestFloatDistMm = (double)DistMm;
					Res.WorstFloatWorldPos = CompToWorld.TransformPosition(G);
				}
			}
		}

		if (!RootOutsideDistsMm.IsEmpty())
		{
			RootOutsideDistsMm.Sort();
			Res.RootMinDistMm = RootOutsideDistsMm[0];
			Res.RootP05DistMm = ComputePercentile(RootOutsideDistsMm, 0.05f);
			Res.RootP10DistMm = ComputePercentile(RootOutsideDistsMm, 0.10f);
			Res.RootP25DistMm = ComputePercentile(RootOutsideDistsMm, 0.25f);
		}
		if (SampledCount > 0)
		{
			Res.BuriedGroomPct = 100.0f * (float)BuriedCount / (float)SampledCount;
		}

		// 3C. Classify PASS / WARN / FAIL (tighter float thresholds for Eyelashes, Eyebrows, Mustaches)
		const bool bIsEyelashes = (Kind == EGroomSlotKind::Eyelashes);
		const bool bFaceHugging = (Kind == EGroomSlotKind::Eyebrows || Kind == EGroomSlotKind::Mustache);
		const float EffFloatP10FailMm = bIsEyelashes ? 3.2f : (bFaceHugging ? FMath::Min(FloatFailP10Mm, 4.0f) : FMath::Max(FloatFailP10Mm, 5.8f));
		const float EffFloatP05FailMm = bIsEyelashes ? 2.2f : (bFaceHugging ? 2.8f : 3.8f);
		const int32 EffPokeFailVerts = bFaceHugging ? FMath::Max(6, PokeFailVertCount / 2) : PokeFailVertCount;
		const float EffBuriedFailPct = bIsEyelashes ? 40.0f : 45.0f;
		const float EffBuriedWarnPct = bIsEyelashes ? 20.0f : 22.0f;

		TArray<FString> Reasons;
		bool bCatFail = false;
		bool bCatWarn = false;

		if (Res.SeverePokeVertCount >= EffPokeFailVerts || (Res.MaxPokeDepthMm >= 6.5f && Res.SeverePokeVertCount >= 4))
		{
			bCatFail = true;
			Reasons.Add(FString::Printf(TEXT("Poke:%dv(max %.1fmm)"), Res.SeverePokeVertCount, Res.MaxPokeDepthMm));
		}
		else if (Res.SeverePokeVertCount >= 4 || Res.MaxPokeDepthMm >= PokeFailDepthMm)
		{
			bCatWarn = true;
			Reasons.Add(FString::Printf(TEXT("MinorPoke:%dv(max %.1fmm)"), Res.SeverePokeVertCount, Res.MaxPokeDepthMm));
		}

		if (Res.RootP05DistMm >= EffFloatP05FailMm || Res.RootP10DistMm >= EffFloatP10FailMm)
		{
			bCatFail = true;
			Reasons.Add(FString::Printf(TEXT("FloatRoot:P05=%.1f/P10=%.1fmm"), Res.RootP05DistMm, Res.RootP10DistMm));
		}
		else if (Res.RootP05DistMm >= EffFloatP05FailMm * 0.72f && Res.RootP10DistMm >= EffFloatP10FailMm * 0.78f)
		{
			bCatWarn = true;
			Reasons.Add(FString::Printf(TEXT("LooseRoot:P05=%.1f/P10=%.1fmm"), Res.RootP05DistMm, Res.RootP10DistMm));
		}

		if (Res.BuriedGroomPct >= EffBuriedFailPct)
		{
			bCatFail = true;
			Reasons.Add(FString::Printf(TEXT("Buried:%.0f%%"), Res.BuriedGroomPct));
		}
		else if (Res.BuriedGroomPct >= EffBuriedWarnPct)
		{
			bCatWarn = true;
			Reasons.Add(FString::Printf(TEXT("DeepRoot:%.0f%%"), Res.BuriedGroomPct));
		}

		Res.Status = bCatFail ? TEXT("FAIL") : (bCatWarn ? TEXT("WARN") : TEXT("PASS"));
		Res.FailureReason = FString::Join(Reasons, TEXT("; "));
		bAnyFail |= bCatFail;
		bAnyWarn |= bCatWarn;
		Report.Categories.Add(Res);
	}

	Report.bOverallPassed = !bAnyFail;
	Report.WorstStatus = bAnyFail ? TEXT("FAIL") : (bAnyWarn ? TEXT("WARN") : TEXT("PASS"));
	Report.SummaryJson = SerializeGroomReportJson(Report);
	return Report;
}
