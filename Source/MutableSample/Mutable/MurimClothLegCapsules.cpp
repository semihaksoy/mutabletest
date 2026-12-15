// Anatomical leg, foot & multi-garment (Cloak/WideSleeves) PhysicsAsset capsule builders.
#include "Mutable/MurimClothCapsuleSolver.h"

#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"

namespace MurimClothCapsuleSolver
{
	static void TryAddSecondaryOvalQuadGuard(
		UPhysicsAsset* PA,
		const TArray<FTransform>& RefCompTM,
		const TMap<FName, TArray<FVector>>& RegionVerts,
		const TMap<FName, int32>& RegionPantsCount,
		const TArray<FVector>& SkirtPts,
		float CollisionThicknessCm,
		const FPendingTaperedLimb& PrimSpec,
		const FVector& PrimTop,
		const FVector& PrimBot,
		FString& OutDiagSummary)
	{
		const TArray<FVector>* Pts = RegionVerts.Find(PrimSpec.BoneName);
		if (!Pts || Pts->Num() < 20 || SkirtPts.IsEmpty()) { return; }
		const bool bHasPants = (RegionPantsCount.FindRef(PrimSpec.BoneName) > Pts->Num() / 3);

		const FVector Head = RefCompTM[PrimSpec.BoneIdx].GetLocation();
		const FVector Tail = RefCompTM[PrimSpec.ChildIdx].GetLocation();
		const double SegLen = (Tail - Head).Size();
		if (SegLen < 5.0) { return; }
		const FVector Dir = (Tail - Head) / SegLen;

		const FVector PrimAB = PrimBot - PrimTop;
		const double PrimABLenSq = FMath::Max(1e-6, PrimAB.SizeSquared());

		TArray<FVector> OutPts;
		double MaxProtCm = 0.0, SumProtW = 0.0, MinT = 1.0, MaxT = 0.0;
		FVector SumOutDir = FVector::ZeroVector;

		for (const FVector& P : *Pts)
		{
			const double BoneT = FVector::DotProduct(P - Head, Dir) / SegLen;
			if (BoneT < 0.12 || BoneT > 0.90) { continue; }
			if (bHasPants && FMath::Abs(P.X) < 5.5 && P.Z > 68.0) { continue; }
			if (P.Y < -2.5) { continue; }

			const double CapT = FMath::Clamp(FVector::DotProduct(P - PrimTop, PrimAB) / PrimABLenSq, 0.0, 1.0);
			const FVector OutVec = P - (PrimTop + PrimAB * CapT);
			const double Dist = OutVec.Size();
			const double Prot = Dist - (FMath::Lerp((double)PrimSpec.TopR, (double)PrimSpec.BotR, CapT) + (double)CollisionThicknessCm);
			if (Prot > 0.12 && Dist > 0.5)
			{
				OutPts.Add(P);
				MaxProtCm = FMath::Max(MaxProtCm, Prot);
				FVector RadialDir = OutVec / Dist;
				RadialDir -= Dir * FVector::DotProduct(RadialDir, Dir);
				if (RadialDir.SizeSquared() > 1e-4)
				{
					RadialDir.Normalize();
					SumOutDir += RadialDir * Prot;
					SumProtW += Prot;
				}
				MinT = FMath::Min(MinT, BoneT);
				MaxT = FMath::Max(MaxT, BoneT);
			}
		}
		if (OutPts.Num() < 6 || MaxProtCm < 0.22 || SumProtW <= 1e-5) { return; }

		const FVector QuadDir = SumOutDir.GetSafeNormal();
		const double GuardT0 = FMath::Clamp(MinT - 0.04, 0.08, 0.45);
		const double GuardT1 = FMath::Clamp(MaxT + 0.05, FMath::Max(GuardT0 + 0.25, 0.65), 0.96);
		const double ShiftCm = FMath::Clamp(3.8 + MaxProtCm * 0.65, 3.8, 5.6);
		const FVector TopOff = PrimSpec.MeanOffTop + QuadDir * ShiftCm;
		const FVector BotOff = PrimSpec.MeanOffBot + QuadDir * ShiftCm;

		TArray<float> TopRads, BotRads;
		const double MidT = 0.5 * (GuardT0 + GuardT1);
		for (const FVector& P : OutPts)
		{
			const double BT = FMath::Clamp(FVector::DotProduct(P - Head, Dir) / SegLen, GuardT0, GuardT1);
			const double Alpha = (GuardT1 > GuardT0 + 1e-4) ? ((BT - GuardT0) / (GuardT1 - GuardT0)) : 0.5;
			const float D = (float)FVector::Dist(P, Head + Dir * (BT * SegLen) + FMath::Lerp(TopOff, BotOff, Alpha));
			if (BT <= MidT + 0.05) { TopRads.Add(D); }
			if (BT >= MidT - 0.05) { BotRads.Add(D); }
		}
		const float FallbackTopR = FMath::Max(4.5f, PrimSpec.TopR - (float)ShiftCm + (float)MaxProtCm);
		const float FallbackBotR = FMath::Max(4.0f, PrimSpec.BotR - (float)ShiftCm + (float)MaxProtCm);

		FPendingTaperedLimb QuadSpec;
		QuadSpec.BoneName = PrimSpec.BoneName;
		QuadSpec.BoneIdx = PrimSpec.BoneIdx;
		QuadSpec.ChildIdx = PrimSpec.ChildIdx;
		QuadSpec.TipT0 = GuardT0;
		QuadSpec.TipT1 = GuardT1;
		QuadSpec.MeanOffTop = TopOff;
		QuadSpec.MeanOffBot = BotOff;
		QuadSpec.TopR = FMath::Clamp((TopRads.Num() >= 3 ? ComputePercentile(TopRads, 0.98f) : FallbackTopR) + 0.35f - CollisionThicknessCm, 4.2f, 12.2f);
		QuadSpec.BotR = FMath::Clamp((BotRads.Num() >= 3 ? ComputePercentile(BotRads, 0.98f) : FallbackBotR) + 0.35f - CollisionThicknessCm, 3.8f, 11.2f);
		QuadSpec.MinTopR = 2.0f; QuadSpec.MaxTopR = 12.2f;
		QuadSpec.MinBotR = 2.0f; QuadSpec.MaxBotR = 11.2f;
		QuadSpec.Tag = PrimSpec.Tag + TEXT("Q");

		CommitTaperedLimb(PA, RefCompTM, SkirtPts, CollisionThicknessCm, QuadSpec, true, OutDiagSummary, nullptr, nullptr, 1.0, 1.0, true, true);
	}

	static void CommitFootCapsule(
		UPhysicsAsset* PA,
		const TArray<FTransform>& RefCompTM,
		bool bHasAnyBoots,
		float CollisionThicknessCm,
		const FName& FootBoneName,
		int32 FootBoneIdx,
		int32 BallBoneIdx,
		const TArray<FVector>& FootPts,
		const TCHAR* Tag,
		FString& OutDiagSummary)
	{
		const FVector FootPos = RefCompTM[FootBoneIdx].GetLocation();
		FVector Fwd = (BallBoneIdx != INDEX_NONE) ? (RefCompTM[BallBoneIdx].GetLocation() - FootPos) : FVector(0.0, 12.0, 0.0);
		Fwd.Z = 0.0;
		Fwd = (Fwd.SizeSquared() < 1e-4) ? FVector(0.0, 1.0, 0.0) : Fwd.GetSafeNormal();
		const FVector RightDir = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();

		double MinFwd = -5.5, MaxFwd = 14.5, CenterZ = FMath::Max(3.5, FootPos.Z * 0.55), CenterSide = 0.0;
		float HeelR = 4.5f, ToeR = 3.8f;

		if (FootPts.Num() >= 20)
		{
			TArray<float> FwdProjs;
			FwdProjs.Reserve(FootPts.Num());
			double SumZ = 0.0, SumSide = 0.0;
			for (const FVector& P : FootPts)
			{
				const FVector Rel = P - FootPos;
				FwdProjs.Add((float)FVector::DotProduct(Rel, Fwd));
				SumZ += P.Z;
				SumSide += FVector::DotProduct(Rel, RightDir);
			}
			MinFwd = (double)ComputePercentile(FwdProjs, 0.02f);
			MaxFwd = (double)ComputePercentile(FwdProjs, 0.97f);
			CenterZ = FMath::Clamp(SumZ / (double)FootPts.Num(), 2.5, FootPos.Z + 1.5);
			CenterSide = FMath::Clamp(SumSide / (double)FootPts.Num(), -2.5, 2.5);

			const double MidFwd = 0.5 * (MinFwd + MaxFwd);
			TArray<float> HeelRadii, ToeRadii;
			for (const FVector& P : FootPts)
			{
				const FVector Rel = P - FootPos;
				const double SideD = FVector::DotProduct(Rel, RightDir) - CenterSide;
				const double ZD = P.Z - CenterZ;
				const float R = (float)FMath::Sqrt(SideD * SideD + ZD * ZD);
				if (FVector::DotProduct(Rel, Fwd) <= MidFwd) { HeelRadii.Add(R); }
				else                                         { ToeRadii.Add(R); }
			}
			const float Margin = bHasAnyBoots ? 0.65f : 1.12f;
			if (HeelRadii.Num() >= 8)
			{
				HeelR = FMath::Clamp(ComputePercentile(HeelRadii, bHasAnyBoots ? 0.96f : 0.98f) + Margin - CollisionThicknessCm,
					bHasAnyBoots ? 3.6f : 4.4f, bHasAnyBoots ? 6.8f : 7.2f);
			}
			if (ToeRadii.Num() >= 8)
			{
				ToeR = FMath::Clamp(ComputePercentile(ToeRadii, bHasAnyBoots ? 0.95f : 0.96f) + Margin - CollisionThicknessCm,
					bHasAnyBoots ? 3.0f : 3.6f, bHasAnyBoots ? 6.0f : 6.4f);
			}
		}

		const double SpanFwd = FMath::Max(6.0, MaxFwd - MinFwd);
		const double InsetScale = ((double)(HeelR + ToeR) > SpanFwd - 2.0) ? ((SpanFwd - 2.0) / FMath::Max(1.0, (double)(HeelR + ToeR))) : 1.0;
		const FVector BaseOrigin(FootPos.X, FootPos.Y, CenterZ);
		const FVector CompHeel = BaseOrigin + RightDir * CenterSide + Fwd * (MinFwd + (double)HeelR * InsetScale - 0.55);
		const FVector CompToe  = BaseOrigin + RightDir * CenterSide + Fwd * (MaxFwd - (double)ToeR * InsetScale);

		const FTransform InvFoot = RefCompTM[FootBoneIdx].Inverse();
		const FVector LocHeel = InvFoot.TransformPosition(CompHeel);
		const FVector LocToe  = InvFoot.TransformPosition(CompToe);
		const FVector LocDirVec = LocHeel - LocToe;
		const double LocLen = LocDirVec.Size();

		FKTaperedCapsuleElem FootElem;
		FootElem.Center = (LocHeel + LocToe) * 0.5;
		FootElem.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, (LocLen > 1e-4) ? (LocDirVec / LocLen) : FVector::UpVector).Rotator();
		FootElem.Radius0 = HeelR;
		FootElem.Radius1 = ToeR;
		FootElem.Length = FMath::Max(1.0f, (float)LocLen);

		GetOrAddBodySetup(PA, FootBoneName)->AggGeom.TaperedCapsuleElems.Add(FootElem);
		OutDiagSummary += FString::Printf(TEXT("%s=%.2f->%.2f "), Tag, HeelR, ToeR);
	}

	UPhysicsAsset* BuildAnatomicalLegCapsulesFromMesh(
		USkeletalMesh* SkelMesh,
		UObject* OuterObj,
		float CollisionThicknessCm,
		const TArray<FVector>& DynamicSkirtVerts,
		FString& OutDiagSummary)
	{
		if (!SkelMesh) { return nullptr; }
		const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
		if (!RenderData || RenderData->LODRenderData.IsEmpty()) { return nullptr; }
		const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
		const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& SkinWeightBuf = LOD0.SkinWeightVertexBuffer;
		const uint32 TotalVerts = FMath::Min(PosVB.GetNumVertices(), SkinWeightBuf.GetNumVertices());
		if (TotalVerts == 0) { return nullptr; }

		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		TArray<FTransform> RefCompTM;
		BuildRefComponentTransforms(RefSkel, RefCompTM);

		const int32 PelvisIdx = RefSkel.FindBoneIndex(TEXT("pelvis"));
		const int32 ThighLIdx = RefSkel.FindBoneIndex(TEXT("thigh_l"));
		const int32 ThighRIdx = RefSkel.FindBoneIndex(TEXT("thigh_r"));
		const int32 CalfLIdx  = RefSkel.FindBoneIndex(TEXT("calf_l"));
		const int32 CalfRIdx  = RefSkel.FindBoneIndex(TEXT("calf_r"));
		const int32 FootLIdx  = RefSkel.FindBoneIndex(TEXT("foot_l"));
		const int32 FootRIdx  = RefSkel.FindBoneIndex(TEXT("foot_r"));
		const int32 BallLIdx  = RefSkel.FindBoneIndex(TEXT("ball_l"));
		const int32 BallRIdx  = RefSkel.FindBoneIndex(TEXT("ball_r"));
		if (PelvisIdx == INDEX_NONE || ThighLIdx == INDEX_NONE || ThighRIdx == INDEX_NONE ||
			CalfLIdx == INDEX_NONE || CalfRIdx == INDEX_NONE || FootLIdx == INDEX_NONE || FootRIdx == INDEX_NONE)
		{
			return nullptr;
		}

		const double FootZ = 0.5 * (RefCompTM[FootLIdx].GetLocation().Z + RefCompTM[FootRIdx].GetLocation().Z);
		const double KneeZ = 0.5 * (RefCompTM[CalfLIdx].GetLocation().Z + RefCompTM[CalfRIdx].GetLocation().Z);
		const double PelvisZ = RefCompTM[PelvisIdx].GetLocation().Z;
		const double LegHeight = FMath::Max(20.0, PelvisZ - FootZ);
		const double MinLegZ = FootZ + 0.04 * LegHeight;
		const double MaxLegZ = PelvisZ + 0.06 * LegHeight;
		const double BootMaxZ = KneeZ - 0.05 * LegHeight;

		TMap<FName, TArray<FVector>> RegionVerts;
		TMap<FName, int32> RegionPantsCount;
		bool bHasAnyBoots = false, bHasAnyPants = false;
		TArray<FVector> FootVertsL, FootVertsR, FallbackSkirtVerts;
		const int32 MaxInf = FMath::Min<int32>((int32)SkinWeightBuf.GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);

		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
		{
			if (Sec.HasClothingData())
			{
				if (DynamicSkirtVerts.IsEmpty())
				{
					for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
					{
						const uint32 GIdx = Sec.BaseVertexIndex + LocalIdx;
						if (GIdx < TotalVerts) { FallbackSkirtVerts.Add((FVector)PosVB.VertexPosition(GIdx)); }
					}
				}
				continue;
			}
			const bool bIsLegOrPants = IsInnerLegOrPantsSection(SkelMesh, Sec, false);
			const bool bIsBoot = !bIsLegOrPants && IsInnerLegOrPantsSection(SkelMesh, Sec, true);
			if (!bIsLegOrPants && !bIsBoot) { continue; }
			if (bIsBoot) { bHasAnyBoots = true; }
			const bool bIsPants = bIsLegOrPants && IsPantsSection(SkelMesh, Sec);
			if (bIsPants) { bHasAnyPants = true; }

			for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
			{
				const uint32 GIdx = Sec.BaseVertexIndex + LocalIdx;
				if (GIdx >= TotalVerts) { continue; }
				const FVector P = (FVector)PosVB.VertexPosition(GIdx);
				if (P.Z > MaxLegZ || (bIsBoot && P.Z > BootMaxZ)) { continue; }

				const FSkinWeightInfo WInfo = SkinWeightBuf.GetVertexSkinWeights(GIdx);
				int32 BestBone = INDEX_NONE;
				uint16 BestW = 0;
				for (int32 k = 0; k < MaxInf; ++k)
				{
					if (WInfo.InfluenceWeights[k] > BestW && Sec.BoneMap.IsValidIndex(WInfo.InfluenceBones[k]))
					{
						BestW = WInfo.InfluenceWeights[k];
						BestBone = (int32)Sec.BoneMap[WInfo.InfluenceBones[k]];
					}
				}
				if (BestBone == INDEX_NONE) { continue; }
				const FName BestBoneName = RefSkel.GetBoneName(BestBone);

				if (P.Z <= FootZ + 0.07 * LegHeight)
				{
					const FString BL = BestBoneName.ToString().ToLower();
					if (BL.StartsWith(TEXT("foot_l")) || BL.StartsWith(TEXT("ball_l"))) { FootVertsL.Add(P); }
					else if (BL.StartsWith(TEXT("foot_r")) || BL.StartsWith(TEXT("ball_r"))) { FootVertsR.Add(P); }
				}
				if (P.Z < MinLegZ) { continue; }
				const FName Reg = MapBoneToLegRegion(BestBoneName);
				if (Reg != NAME_None && (!bIsBoot || Reg == FName(TEXT("calf_l")) || Reg == FName(TEXT("calf_r"))))
				{
					RegionVerts.FindOrAdd(Reg).Add(P);
					if (bIsPants) { RegionPantsCount.FindOrAdd(Reg) += 1; }
				}
			}
		}

		const TArray<FVector>& SkirtPts = DynamicSkirtVerts.IsEmpty() ? FallbackSkirtVerts : DynamicSkirtVerts;
		UPhysicsAsset* PA = NewObject<UPhysicsAsset>(OuterObj ? OuterObj : (UObject*)GetTransientPackage());

		// 1. Pelvis / Hip Capsule (hard inside-skirt ceiling)
		{
			const FVector PelvisLoc = RefCompTM[PelvisIdx].GetLocation();
			const double HalfSpanX = FMath::Max(2.2, FMath::Abs(RefCompTM[ThighLIdx].GetLocation().X) * 0.42);
			const double HipZ = PelvisLoc.Z - 0.055 * LegHeight;
			const double HipBandHalfZ = 0.065 * LegHeight;
			TArray<float> HipRadii;
			double SumY = 0.0;
			int32 HipCnt = 0;
			const TArray<FVector>* PelPts = RegionVerts.Find(FName(TEXT("pelvis")));
			if (PelPts)
			{
				for (const FVector& P : *PelPts)
				{
					if (P.Z >= HipZ - HipBandHalfZ && P.Z <= HipZ + HipBandHalfZ) { SumY += P.Y; ++HipCnt; }
				}
			}
			const double MeanY = (HipCnt >= 10) ? FMath::Clamp(SumY / (double)HipCnt, -2.5, 2.0) : PelvisLoc.Y;
			const FVector SegA(-HalfSpanX, MeanY, HipZ), SegB(+HalfSpanX, MeanY, HipZ);
			if (PelPts)
			{
				for (const FVector& P : *PelPts)
				{
					if (P.Z >= HipZ - HipBandHalfZ && P.Z <= HipZ + HipBandHalfZ) { HipRadii.Add((float)DistPointToSegment3D(P, SegA, SegB)); }
				}
			}
			float HipR = FMath::Clamp(((HipCnt >= 10) ? ComputePercentile(HipRadii, 0.90f) : 9.0f) - CollisionThicknessCm, 6.0f, 12.6f);
			if (!SkirtPts.IsEmpty())
			{
				float MinSkirtDist = 1e9f;
				for (const FVector& S : SkirtPts)
				{
					if (S.Z >= HipZ - 14.0 && S.Z <= HipZ + 14.0)
					{
						MinSkirtDist = FMath::Min(MinSkirtDist, (float)DistPointToSegment3D(S, SegA, SegB));
					}
				}
				if (MinSkirtDist < 1e8f) { HipR = FMath::Clamp(FMath::Min(HipR, MinSkirtDist - CollisionThicknessCm - 0.10f), 5.5f, 12.6f); }
			}
			const FTransform InvPel = RefCompTM[PelvisIdx].Inverse();
			const FVector LocA = InvPel.TransformPosition(SegA), LocB = InvPel.TransformPosition(SegB);
			FKSphylElem PelElem;
			PelElem.Center = (LocA + LocB) * 0.5;
			PelElem.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, (LocB - LocA).GetSafeNormal()).Rotator();
			PelElem.Radius = HipR;
			PelElem.Length = FMath::Max(1.0f, (float)FVector::Dist(LocA, LocB));
			GetOrAddBodySetup(PA, FName(TEXT("pelvis")))->AggGeom.SphylElems.Add(PelElem);
			OutDiagSummary += FString::Printf(TEXT("Pel=%.2f "), HipR);
		}

		// 2. Thighs + Secondary Oval Quad Guards
		FPendingTaperedLimb ThL = ComputeTaperedLimbSpec(RefCompTM, RegionVerts, RegionPantsCount, CollisionThicknessCm,
			FName(TEXT("thigh_l")), ThighLIdx, CalfLIdx, 0.00, 1.09, 0.16, 0.48, 0.60, 0.96, 0.985f, 0.965f, 0.92f, 0.985f, 0.965f, 0.92f, 0.35f, 0.55f, 5.4f, 15.6f, 4.8f, 14.2f, TEXT("ThL"));
		FPendingTaperedLimb ThR = ComputeTaperedLimbSpec(RefCompTM, RegionVerts, RegionPantsCount, CollisionThicknessCm,
			FName(TEXT("thigh_r")), ThighRIdx, CalfRIdx, 0.00, 1.09, 0.16, 0.48, 0.60, 0.96, 0.985f, 0.965f, 0.92f, 0.985f, 0.965f, 0.92f, 0.35f, 0.55f, 5.4f, 15.6f, 4.8f, 14.2f, TEXT("ThR"));
		FVector ThLTop, ThLBot, ThRTop, ThRBot;
		if (CommitTaperedLimb(PA, RefCompTM, SkirtPts, CollisionThicknessCm, ThL, true, OutDiagSummary, &ThLTop, &ThLBot))
		{
			TryAddSecondaryOvalQuadGuard(PA, RefCompTM, RegionVerts, RegionPantsCount, SkirtPts, CollisionThicknessCm, ThL, ThLTop, ThLBot, OutDiagSummary);
		}
		if (CommitTaperedLimb(PA, RefCompTM, SkirtPts, CollisionThicknessCm, ThR, true, OutDiagSummary, &ThRTop, &ThRBot))
		{
			TryAddSecondaryOvalQuadGuard(PA, RefCompTM, RegionVerts, RegionPantsCount, SkirtPts, CollisionThicknessCm, ThR, ThRTop, ThRBot, OutDiagSummary);
		}

		// 3. Calves & 4. Feet
		const bool bFullBootedPants = (bHasAnyBoots && bHasAnyPants);
		const float CalfTopPct = bFullBootedPants ? 0.950f : 0.985f, CalfBotPct = bFullBootedPants ? 0.950f : 0.990f;
		const float CalfTopM = bFullBootedPants ? 0.72f : 1.05f, CalfBotM = bFullBootedPants ? 0.85f : 1.48f;
		const float CalfMaxBotR = bFullBootedPants ? 10.4f : 11.2f;
		FPendingTaperedLimb CfL = ComputeTaperedLimbSpec(RefCompTM, RegionVerts, RegionPantsCount, CollisionThicknessCm,
			FName(TEXT("calf_l")), CalfLIdx, FootLIdx, -0.10, 1.04, 0.06, 0.48, 0.54, 0.94, CalfTopPct, 0.96f, 0.92f, CalfBotPct, 0.965f, 0.92f, CalfTopM, CalfBotM, 4.8f, 12.2f, 4.6f, CalfMaxBotR, TEXT("CfL"));
		FPendingTaperedLimb CfR = ComputeTaperedLimbSpec(RefCompTM, RegionVerts, RegionPantsCount, CollisionThicknessCm,
			FName(TEXT("calf_r")), CalfRIdx, FootRIdx, -0.10, 1.04, 0.06, 0.48, 0.54, 0.94, CalfTopPct, 0.96f, 0.92f, CalfBotPct, 0.965f, 0.92f, CalfTopM, CalfBotM, 4.8f, 12.2f, 4.6f, CalfMaxBotR, TEXT("CfR"));
		CommitTaperedLimb(PA, RefCompTM, SkirtPts, CollisionThicknessCm, CfL, true, OutDiagSummary);
		CommitTaperedLimb(PA, RefCompTM, SkirtPts, CollisionThicknessCm, CfR, true, OutDiagSummary);

		CommitFootCapsule(PA, RefCompTM, bHasAnyBoots, CollisionThicknessCm, FName(TEXT("foot_l")), FootLIdx, BallLIdx, FootVertsL, TEXT("FtL"), OutDiagSummary);
		CommitFootCapsule(PA, RefCompTM, bHasAnyBoots, CollisionThicknessCm, FName(TEXT("foot_r")), FootRIdx, BallRIdx, FootVertsR, TEXT("FtR"), OutDiagSummary);

		PA->UpdateBodySetupIndexMap();
		PA->UpdateBoundsBodiesArray();
		return PA;
	}

	void AppendMultiGarmentCapsules(
		USkeletalMesh* SkelMesh, UPhysicsAsset* TargetPA, EMurimClothGarmentType GarmentType,
		float CollisionThicknessCm, FString& InOutDiagSummary)
	{
		if (!SkelMesh || !TargetPA || (GarmentType != EMurimClothGarmentType::Cloak && GarmentType != EMurimClothGarmentType::WideSleeves)) { return; }
		const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
		if (!RenderData || RenderData->LODRenderData.IsEmpty()) { return; }
		const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
		const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
		const uint32 TotalVerts = PosVB.GetNumVertices();
		if (TotalVerts == 0) { return; }

		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		TArray<FTransform> RefCompTM;
		BuildRefComponentTransforms(RefSkel, RefCompTM);

		TArray<FVector> UpperVerts;
		UpperVerts.Reserve(TotalVerts / 2);
		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
		{
			if (Sec.HasClothingData()) { continue; }
			for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
			{
				const uint32 GIdx = Sec.BaseVertexIndex + LocalIdx;
				if (GIdx < TotalVerts) { UpperVerts.Add((FVector)PosVB.VertexPosition(GIdx)); }
			}
		}

		auto AddMeasuredBoneCapsule = [&](const FName& BoneName, const FName& ChildName, float MinR, float MaxR, float MaxSearchR, float Pct, const TCHAR* Tag)
		{
			const int32 BIdx = RefSkel.FindBoneIndex(BoneName), CIdx = RefSkel.FindBoneIndex(ChildName);
			if (BIdx == INDEX_NONE || CIdx == INDEX_NONE) { return; }
			const FVector A = RefCompTM[BIdx].GetLocation(), B = RefCompTM[CIdx].GetLocation();
			const double Len = (B - A).Size();
			if (Len < 4.0) { return; }
			const FVector Dir = (B - A) / Len;
			TArray<float> TopRads, BotRads;
			for (const FVector& P : UpperVerts)
			{
				const double T = FVector::DotProduct(P - A, Dir) / Len;
				if (T < 0.05 || T > 0.95) { continue; }
				const float R = (float)FVector::Dist(P, A + Dir * (T * Len));
				if (R <= MaxSearchR) { (T <= 0.50 ? TopRads : BotRads).Add(R); }
			}
			const float R0 = TopRads.Num() >= 10 ? FMath::Clamp(ComputePercentile(TopRads, Pct) - CollisionThicknessCm * 0.45f, MinR, MaxR) : (MinR + MaxR) * 0.5f;
			const float R1 = BotRads.Num() >= 10 ? FMath::Clamp(ComputePercentile(BotRads, Pct) - CollisionThicknessCm * 0.45f, MinR, MaxR) : (MinR + MaxR) * 0.5f;
			const FTransform InvB = RefCompTM[BIdx].Inverse();
			const FVector LocA = InvB.TransformPosition(A + Dir * (Len * 0.08));
			const FVector LocB = InvB.TransformPosition(B - Dir * (Len * 0.08));
			const FVector LocVec = LocA - LocB;
			const double LocLen = LocVec.Size();
			FKTaperedCapsuleElem Elem;
			Elem.Center = (LocA + LocB) * 0.5;
			Elem.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, (LocLen > 1e-4) ? (LocVec / LocLen) : FVector::UpVector).Rotator();
			Elem.Radius0 = R0; Elem.Radius1 = R1; Elem.Length = FMath::Max(2.0f, (float)LocLen);
			GetOrAddBodySetup(TargetPA, BoneName, true)->AggGeom.TaperedCapsuleElems.Add(Elem);
			InOutDiagSummary += FString::Printf(TEXT("%s=%.2f->%.2f "), Tag, R0, R1);
		};

		if (GarmentType == EMurimClothGarmentType::Cloak)
		{
			AddMeasuredBoneCapsule(FName(TEXT("spine_03")), FName(TEXT("spine_05")), 11.5f, 22.0f, 26.0f, 0.90f, TEXT("Sp3"));
			AddMeasuredBoneCapsule(FName(TEXT("spine_05")), FName(TEXT("neck_01")), 10.5f, 21.0f, 26.0f, 0.88f, TEXT("Sp5"));
			AddMeasuredBoneCapsule(FName(TEXT("upperarm_l")), FName(TEXT("lowerarm_l")), 4.2f, 9.2f, 13.0f, 0.92f, TEXT("UaL"));
			AddMeasuredBoneCapsule(FName(TEXT("upperarm_r")), FName(TEXT("lowerarm_r")), 4.2f, 9.2f, 13.0f, 0.92f, TEXT("UaR"));
		}
		else if (GarmentType == EMurimClothGarmentType::WideSleeves)
		{
			AddMeasuredBoneCapsule(FName(TEXT("upperarm_l")), FName(TEXT("lowerarm_l")), 4.2f, 9.2f, 13.0f, 0.94f, TEXT("UaL"));
			AddMeasuredBoneCapsule(FName(TEXT("upperarm_r")), FName(TEXT("lowerarm_r")), 4.2f, 9.2f, 13.0f, 0.94f, TEXT("UaR"));
			AddMeasuredBoneCapsule(FName(TEXT("lowerarm_l")), FName(TEXT("hand_l")), 3.4f, 7.6f, 11.5f, 0.95f, TEXT("LaL"));
			AddMeasuredBoneCapsule(FName(TEXT("lowerarm_r")), FName(TEXT("hand_r")), 3.4f, 7.6f, 11.5f, 0.95f, TEXT("LaR"));
		}
		TargetPA->UpdateBodySetupIndexMap();
		TargetPA->UpdateBoundsBodiesArray();
	}
}
