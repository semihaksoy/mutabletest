// UE 5.9 native Hybrid FKSkinnedTriangleMeshElem + 5-Core Capsule collider builder.
#include "Mutable/MurimClothCapsuleSolver.h"

#include "Chaos/SkinnedTriangleMesh.h"
#include "Chaos/TriangleMesh.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PhysicsEngine/SkinnedTriangleMeshElem.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"

namespace MurimClothCapsuleSolver
{
	UPhysicsAsset* BuildSkinnedTriangleMeshColliderFromMesh(
		USkeletalMesh* SkelMesh,
		UObject* OuterObj,
		float CollisionThicknessCm,
		const TArray<FVector>& DynamicSkirtVerts,
		FString& OutDiagSummary,
		bool bProxySagittaBoost)
	{
		if (!SkelMesh) { return nullptr; }
		const FSkeletalMeshRenderData* RenderData = SkelMesh->GetResourceForRendering();
		if (!RenderData || RenderData->LODRenderData.IsEmpty()) { return nullptr; }
		const FSkeletalMeshLODRenderData& LOD0 = RenderData->LODRenderData[0];
		const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
		const FSkinWeightVertexBuffer& SkinWeightBuf = LOD0.SkinWeightVertexBuffer;
		const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD0.MultiSizeIndexContainer.IsIndexBufferValid()
			? LOD0.MultiSizeIndexContainer.GetIndexBuffer() : nullptr;
		const uint32 TotalVerts = FMath::Min(PosVB.GetNumVertices(), SkinWeightBuf.GetNumVertices());
		if (!IndexBuf || TotalVerts == 0) { return nullptr; }

		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		const int32 NumBones = RefSkel.GetNum();
		TArray<FTransform> RefCompTM;
		BuildRefComponentTransforms(RefSkel, RefCompTM);

		const int32 RootIdx = 0;
		const int32 PelvisIdx = RefSkel.FindBoneIndex(TEXT("pelvis"));
		const int32 ThighLIdx = RefSkel.FindBoneIndex(TEXT("thigh_l"));
		const int32 ThighRIdx = RefSkel.FindBoneIndex(TEXT("thigh_r"));
		const int32 CalfLIdx  = RefSkel.FindBoneIndex(TEXT("calf_l"));
		const int32 CalfRIdx  = RefSkel.FindBoneIndex(TEXT("calf_r"));
		const int32 FootLIdx  = RefSkel.FindBoneIndex(TEXT("foot_l"));
		const int32 FootRIdx  = RefSkel.FindBoneIndex(TEXT("foot_r"));
		if (PelvisIdx == INDEX_NONE || ThighLIdx == INDEX_NONE || ThighRIdx == INDEX_NONE ||
			CalfLIdx == INDEX_NONE || CalfRIdx == INDEX_NONE || FootLIdx == INDEX_NONE || FootRIdx == INDEX_NONE)
		{
			return nullptr;
		}

		const FVector PelPos = RefCompTM[PelvisIdx].GetLocation();
		const FVector ThLPos = RefCompTM[ThighLIdx].GetLocation(), ThRPos = RefCompTM[ThighRIdx].GetLocation();
		const FVector CfLPos = RefCompTM[CalfLIdx].GetLocation(),  CfRPos = RefCompTM[CalfRIdx].GetLocation();
		const FVector FtLPos = RefCompTM[FootLIdx].GetLocation(),  FtRPos = RefCompTM[FootRIdx].GetLocation();

		auto NearestLimbAxisPoint = [&](const FVector& P) -> FVector
		{
			auto ClosestOnSeg = [](const FVector& Pt, const FVector& A, const FVector& B) -> FVector
			{
				const FVector AB = B - A;
				const double LenSq = AB.SizeSquared();
				return (LenSq < 1e-6) ? A : (A + AB * FMath::Clamp(FVector::DotProduct(Pt - A, AB) / LenSq, 0.0, 1.0));
			};
			const FVector Cands[5] = {
				ClosestOnSeg(P, FVector(PelPos.X, PelPos.Y, FMath::Min(ThLPos.Z, ThRPos.Z)), PelPos + FVector(0.0, 0.0, 10.0)),
				ClosestOnSeg(P, ThLPos, CfLPos), ClosestOnSeg(P, ThRPos, CfRPos),
				ClosestOnSeg(P, CfLPos, FtLPos), ClosestOnSeg(P, CfRPos, FtRPos)
			};
			FVector Best = Cands[0];
			double BestSq = FVector::DistSquared(P, Best);
			for (int32 k = 1; k < 5; ++k)
			{
				const double DSq = FVector::DistSquared(P, Cands[k]);
				if (DSq < BestSq) { BestSq = DSq; Best = Cands[k]; }
			}
			return Best;
		};

		const double FootZ = 0.5 * (FtLPos.Z + FtRPos.Z), PelvisZ = PelPos.Z;
		const double LegHeight = FMath::Max(20.0, PelvisZ - FootZ);
		const double MinZ = FootZ + 0.04 * LegHeight, MaxZ = PelvisZ + 0.10 * LegHeight;
		const double CrotchSplitZ = PelvisZ - 0.10 * LegHeight;

		auto IsLowerBodyBone = [&](int32 RefBoneIdx) -> bool
		{
			if (RefBoneIdx < 0 || RefBoneIdx >= NumBones) { return false; }
			const FString L = RefSkel.GetBoneName(RefBoneIdx).ToString().ToLower();
			return L == TEXT("pelvis") || L.StartsWith(TEXT("spine_01")) || L.StartsWith(TEXT("thigh")) ||
			       L.StartsWith(TEXT("calf")) || L.StartsWith(TEXT("foot")) || L.StartsWith(TEXT("ball"));
		};

		const double CellSize = 2.8;
		struct FClusterAccum { FVector PosSum = FVector::ZeroVector; int32 Count = 0; TMap<int32, float> BoneWeightSum; };
		auto PackKey = [](int32 X, int32 Y, int32 Z, int32 Side) -> uint64
		{
			return ((uint64)(uint16)(X + 32768) << 48) | ((uint64)(uint16)(Y + 32768) << 32) |
			       ((uint64)(uint16)(Z + 32768) << 16) | (uint64)(uint16)(Side + 16);
		};

		TMap<uint64, int32> KeyToCluster;
		TArray<FClusterAccum> Clusters;
		TArray<int32> VertToCluster;
		VertToCluster.Init(INDEX_NONE, TotalVerts);
		const int32 MaxInf = FMath::Min<int32>((int32)SkinWeightBuf.GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);
		TArray<Chaos::TVec3<int32>> RawClusterTris;

		for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
		{
			if (Sec.HasClothingData()) { continue; }
			const bool bLegOrPants = IsInnerLegOrPantsSection(SkelMesh, Sec, false);
			if (!bLegOrPants && !IsInnerLegOrPantsSection(SkelMesh, Sec, true)) { continue; }

			for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
			{
				const uint32 GIdx = Sec.BaseVertexIndex + LocalIdx;
				if (GIdx >= TotalVerts) { continue; }
				const FVector P = (FVector)PosVB.VertexPosition(GIdx);
				if (P.Z < MinZ || P.Z > MaxZ) { continue; }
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
				if (!IsLowerBodyBone(BestBone)) { continue; }

				const int32 Side = (P.Z < CrotchSplitZ) ? (P.X >= 0.0 ? 1 : -1) : 0;
				const uint64 Key = PackKey(FMath::FloorToInt(P.X / CellSize), FMath::FloorToInt(P.Y / CellSize), FMath::FloorToInt(P.Z / CellSize), Side);
				int32 CIdx = INDEX_NONE;
				if (const int32* Found = KeyToCluster.Find(Key)) { CIdx = *Found; }
				else { CIdx = Clusters.AddDefaulted(); KeyToCluster.Add(Key, CIdx); }

				FClusterAccum& Acc = Clusters[CIdx];
				Acc.PosSum += P;
				Acc.Count += 1;
				for (int32 k = 0; k < MaxInf; ++k)
				{
					const uint16 W16 = WInfo.InfluenceWeights[k];
					if (W16 == 0 || !Sec.BoneMap.IsValidIndex(WInfo.InfluenceBones[k])) { continue; }
					const int32 RB = (int32)Sec.BoneMap[WInfo.InfluenceBones[k]];
					if (IsLowerBodyBone(RB)) { Acc.BoneWeightSum.FindOrAdd(RB) += (float)W16 / 65535.0f; }
				}
				VertToCluster[GIdx] = CIdx;
			}

			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				const uint32 I0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
				const uint32 I1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
				const uint32 I2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
				if (I0 >= TotalVerts || I1 >= TotalVerts || I2 >= TotalVerts) { continue; }
				const int32 C0 = VertToCluster[I0], C1 = VertToCluster[I1], C2 = VertToCluster[I2];
				if (C0 != INDEX_NONE && C1 != INDEX_NONE && C2 != INDEX_NONE && C0 != C1 && C1 != C2 && C2 != C0)
				{
					RawClusterTris.Add(Chaos::TVec3<int32>(C0, C1, C2));
				}
			}
		}
		if (Clusters.Num() < 16 || RawClusterTris.Num() < 16) { return nullptr; }

		TArray<FVector> ClusterPos;
		ClusterPos.SetNum(Clusters.Num());
		for (int32 i = 0; i < Clusters.Num(); ++i) { ClusterPos[i] = Clusters[i].PosSum / (double)FMath::Max(1, Clusters[i].Count); }

		TSet<FIntVector> SeenTris;
		SeenTris.Reserve(RawClusterTris.Num());
		TArray<Chaos::TVec3<int32>> CleanTris;
		CleanTris.Reserve(RawClusterTris.Num());
		for (const Chaos::TVec3<int32>& Tri : RawClusterTris)
		{
			int32 A = Tri[0], B = Tri[1], C = Tri[2], S0 = A, S1 = B, S2 = C;
			if (S0 > S1) { Swap(S0, S1); } if (S1 > S2) { Swap(S1, S2); } if (S0 > S1) { Swap(S0, S1); }
			bool bDup = false;
			SeenTris.Add(FIntVector(S0, S1, S2), &bDup);
			if (bDup) { continue; }
			const FVector Cross = FVector::CrossProduct(ClusterPos[C] - ClusterPos[A], ClusterPos[B] - ClusterPos[A]);
			if (Cross.SizeSquared() < 0.04) { continue; }
			const FVector TriCent = (ClusterPos[A] + ClusterPos[B] + ClusterPos[C]) / 3.0;
			CleanTris.Add(FVector::DotProduct(Cross, TriCent - NearestLimbAxisPoint(TriCent)) < 0.0 ? Chaos::TVec3<int32>(A, C, B) : Tri);
		}
		if (CleanTris.Num() < 16) { return nullptr; }

		TArray<FVector> ClusterNorms;
		ClusterNorms.Init(FVector::ZeroVector, ClusterPos.Num());
		for (const Chaos::TVec3<int32>& Tri : CleanTris)
		{
			const FVector N = FVector::CrossProduct(ClusterPos[Tri[2]] - ClusterPos[Tri[0]], ClusterPos[Tri[1]] - ClusterPos[Tri[0]]);
			ClusterNorms[Tri[0]] += N; ClusterNorms[Tri[1]] += N; ClusterNorms[Tri[2]] += N;
		}
		for (FVector& N : ClusterNorms) { N = N.GetSafeNormal(); }

		const float CushionCm = bProxySagittaBoost ? 0.60f : 0.35f;
		const double InsetBaseCm = (double)FMath::Max(0.20f, CollisionThicknessCm - CushionCm);
		for (int32 i = 0; i < ClusterPos.Num(); ++i)
		{
			if (!ClusterNorms[i].IsNearlyZero())
			{
				const double AxisDist = FVector::Dist(ClusterPos[i], NearestLimbAxisPoint(ClusterPos[i]));
				ClusterPos[i] -= ClusterNorms[i] * FMath::Min(InsetBaseCm, AxisDist * 0.48);
			}
		}
		if (!DynamicSkirtVerts.IsEmpty())
		{
			const double MinClearCm = (double)CollisionThicknessCm + 0.15;
			for (int32 i = 0; i < ClusterPos.Num(); ++i)
			{
				if (ClusterNorms[i].IsNearlyZero()) { continue; }
				const FVector& P = ClusterPos[i];
				double BestDist = 1e9;
				for (const FVector& S : DynamicSkirtVerts)
				{
					if (FMath::Abs(S.Z - P.Z) <= 4.0 && FMath::Abs(S.X - P.X) <= 4.0 && FMath::Abs(S.Y - P.Y) <= 4.0)
					{
						BestDist = FMath::Min(BestDist, FVector::Dist(P, S));
					}
				}
				if (BestDist < MinClearCm)
				{
					const double AxisDist = FVector::Dist(P, NearestLimbAxisPoint(P));
					ClusterPos[i] -= ClusterNorms[i] * FMath::Min(FMath::Min(2.2, MinClearCm - BestDist), AxisDist * 0.35);
				}
			}
		}

		const FTransform RootRefTM = RefCompTM[RootIdx];
		const FTransform RootRefInv = RootRefTM.Inverse();
		TArray<FName> UsedBones;
		TMap<int32, uint16> RefBoneToUsed;
		TArray<Chaos::FWeightedInfluenceData> BoneData;
		BoneData.SetNum(Clusters.Num());
		TArray<Chaos::FVec3f> RefPositions;
		RefPositions.SetNum(Clusters.Num());

		for (int32 i = 0; i < Clusters.Num(); ++i)
		{
			const FVector LocalP = RootRefInv.TransformPosition(ClusterPos[i]);
			RefPositions[i] = Chaos::FVec3f((float)LocalP.X, (float)LocalP.Y, (float)LocalP.Z);
			TArray<TPair<int32, float>> SortedW;
			for (const TPair<int32, float>& KV : Clusters[i].BoneWeightSum)
			{
				if (KV.Value > 1e-4f) { SortedW.Add(KV); }
			}
			SortedW.Sort([](const TPair<int32, float>& A, const TPair<int32, float>& B) { return A.Value > B.Value; });
			const int32 Keep = FMath::Min(4, SortedW.Num());
			float SumW = 0.0f;
			for (int32 k = 0; k < Keep; ++k) { SumW += SortedW[k].Value; }

			Chaos::FWeightedInfluenceData& WD = BoneData[i];
			WD.NumInfluences = 0;
			if (Keep > 0 && SumW > 1e-5f)
			{
				for (int32 k = 0; k < Keep; ++k)
				{
					const int32 RB = SortedW[k].Key;
					uint16* FoundU = RefBoneToUsed.Find(RB);
					const uint16 UIdx = FoundU ? *FoundU : (uint16)UsedBones.Add(RefSkel.GetBoneName(RB));
					if (!FoundU) { RefBoneToUsed.Add(RB, UIdx); }
					WD.BoneIndices[WD.NumInfluences] = UIdx;
					WD.BoneWeights[WD.NumInfluences] = SortedW[k].Value / SumW;
					++WD.NumInfluences;
				}
			}
			else
			{
				uint16* FoundU = RefBoneToUsed.Find(PelvisIdx);
				const uint16 UIdx = FoundU ? *FoundU : (uint16)UsedBones.Add(RefSkel.GetBoneName(PelvisIdx));
				RefBoneToUsed.FindOrAdd(PelvisIdx) = UIdx;
				WD.BoneIndices[0] = UIdx; WD.BoneWeights[0] = 1.0f; WD.NumInfluences = 1;
			}
		}

		TArray<FTransform> RefRelTransforms;
		RefRelTransforms.SetNum(UsedBones.Num());
		for (int32 u = 0; u < UsedBones.Num(); ++u)
		{
			const int32 RB = RefSkel.FindBoneIndex(UsedBones[u]);
			RefRelTransforms[u] = (RB != INDEX_NONE) ? (RootRefTM * RefCompTM[RB].Inverse()) : FTransform::Identity;
		}

		Chaos::FTriangleMesh TriMesh(MoveTemp(CleanTris));
		const int32 FinalTriCount = TriMesh.GetNumElements(), FinalVertCount = RefPositions.Num(), FinalBoneCount = UsedBones.Num();
		TRefCountPtr<Chaos::FSkinnedTriangleMesh> SkinnedTriMesh(new Chaos::FSkinnedTriangleMesh(
			MoveTemp(TriMesh), MoveTemp(RefPositions), MoveTemp(BoneData),
			MoveTemp(UsedBones), FTransform(RootRefTM), MoveTemp(RefRelTransforms)));
		SkinnedTriMesh->UpdateSpatialHierarchy();

		FString InnerCapDiag;
		UPhysicsAsset* PA = BuildAnatomicalLegCapsulesFromMesh(SkelMesh, OuterObj, 0.72f, DynamicSkirtVerts, InnerCapDiag);
		const float ThickDeltaCm = FMath::Max(0.0f, CollisionThicknessCm - 0.72f);
		if (PA)
		{
			for (USkeletalBodySetup* CoreBS : PA->SkeletalBodySetups)
			{
				if (!CoreBS) { continue; }
				const bool bIsCalf = (CoreBS->BoneName == FName(TEXT("calf_l")) || CoreBS->BoneName == FName(TEXT("calf_r")));
				const float ExtraInsetCm = bIsCalf ? 0.25f : 1.15f;
				const float MaxScale = bIsCalf ? 0.96f : 0.78f;
				for (FKTaperedCapsuleElem& TC : CoreBS->AggGeom.TaperedCapsuleElems)
				{
					TC.Radius0 = FMath::Clamp(TC.Radius0 - ThickDeltaCm - ExtraInsetCm, 2.0f, TC.Radius0 * MaxScale);
					TC.Radius1 = FMath::Clamp(TC.Radius1 - ThickDeltaCm - ExtraInsetCm, 2.0f, TC.Radius1 * MaxScale);
				}
				for (FKSphylElem& SP : CoreBS->AggGeom.SphylElems)
				{
					SP.Radius = FMath::Clamp(SP.Radius - ThickDeltaCm - 1.15f, 2.0f, SP.Radius * 0.78f);
				}
			}
		}
		else
		{
			PA = NewObject<UPhysicsAsset>(OuterObj ? OuterObj : (UObject*)GetTransientPackage());
		}

		USkeletalBodySetup* BS = NewObject<USkeletalBodySetup>(PA);
		BS->BoneName = RefSkel.GetBoneName(RootIdx);
		BS->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		FKSkinnedTriangleMeshElem Elem;
		Elem.SetSkinnedTriangleMesh(MoveTemp(SkinnedTriMesh));
		BS->AggGeom.SkinnedTriangleMeshElems.Add(Elem);
		PA->SkeletalBodySetups.Add(BS);
		PA->UpdateBodySetupIndexMap();
		PA->UpdateBoundsBodiesArray();

		OutDiagSummary = FString::Printf(TEXT("HybridSTM(v=%d t=%d b=%d +5CoreCaps thick=%.2f)"),
			FinalVertCount, FinalTriCount, FinalBoneCount, CollisionThicknessCm);
		return PA;
	}
}
