// Dijkstra seam geodesics, seam/leg skinning, MaxDistance/AnimDrive/Backstop weight painting & proxy mapping.
#include "Mutable/MurimClothReshapeInternal.h"

#include "ClothLODData.h"
#include "ClothingAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Mutable/MurimClothCapsuleSolver.h"
#include "PointWeightMap.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "Utils/ClothingMeshUtils.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothWeights, Log, All);

namespace MurimClothReshape
{
	void ComputeSeamAndGeodesicDistances(
		const FClothPhysicalMeshData& PhysMesh,
		const TMap<FIntVector, TArray<MurimClothProxyBuilder::FTorsoRigidSample>>& RigidGrid,
		int32 RigidSampleCount,
		bool bBuiltFromProxyBuilder,
		float MinSkirtZ,
		float MaxSkirtZ,
		FSeamAndGeodesicState& State)
	{
		const int32 NumSimVerts = PhysMesh.Vertices.Num();
		const int32 NumTris = PhysMesh.Indices.Num() / 3;
		const float PinAboveZCm = MaxSkirtZ - 1.5f;

		TMap<uint64, int32> EdgeTriCount;
		EdgeTriCount.Reserve(NumTris * 2);
		TArray<TArray<TPair<int32, float>>> Adj;
		Adj.SetNum(NumSimVerts);
		for (int32 t = 0; t < NumTris; ++t)
		{
			const int32 V[3] = { (int32)PhysMesh.Indices[t * 3 + 0], (int32)PhysMesh.Indices[t * 3 + 1], (int32)PhysMesh.Indices[t * 3 + 2] };
			if (V[0] < 0 || V[0] >= NumSimVerts || V[1] < 0 || V[1] >= NumSimVerts || V[2] < 0 || V[2] >= NumSimVerts) { continue; }
			for (int32 e = 0; e < 3; ++e)
			{
				const int32 A = V[e], B = V[(e + 1) % 3];
				if (A == B) { continue; }
				const uint32 Lo = (uint32)FMath::Min(A, B), Hi = (uint32)FMath::Max(A, B);
				int32& Cnt = EdgeTriCount.FindOrAdd(((uint64)Lo << 32) | (uint64)Hi);
				if (Cnt == 0)
				{
					const float EdgeLen = FVector3f::Dist(PhysMesh.Vertices[Lo], PhysMesh.Vertices[Hi]);
					Adj[Lo].Add({ (int32)Hi, EdgeLen });
					Adj[Hi].Add({ (int32)Lo, EdgeLen });
				}
				++Cnt;
			}
		}

		if (!bBuiltFromProxyBuilder)
		{
			TArray<uint8> IsBoundaryVert;
			IsBoundaryVert.Init(0, NumSimVerts);
			for (const TPair<uint64, int32>& EK : EdgeTriCount)
			{
				if (EK.Value == 1)
				{
					const int32 Lo = (int32)(EK.Key >> 32), Hi = (int32)(EK.Key & 0xFFFFFFFFu);
					if (IsBoundaryVert[Lo] == 0) { IsBoundaryVert[Lo] = 1; ++State.NumBoundaryVerts; }
					if (IsBoundaryVert[Hi] == 0) { IsBoundaryVert[Hi] = 1; ++State.NumBoundaryVerts; }
				}
			}

			State.IsSeamPinned.Init(0, NumSimVerts);
			State.MatchedRigidGIdx.Init((uint32)INDEX_NONE, NumSimVerts);
			State.MatchedRigidSec.Init(nullptr, NumSimVerts);

			if (RigidSampleCount > 0)
			{
				for (int32 i = 0; i < NumSimVerts; ++i)
				{
					const FVector3f& P = PhysMesh.Vertices[i];
					const FIntVector C(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y), FMath::FloorToInt(P.Z));
					float BestDistSq = 1e9f;
					uint32 BestGIdx = (uint32)INDEX_NONE;
					const FSkelMeshRenderSection* BestSec = nullptr;
					for (int32 dx = -1; dx <= 1; ++dx)
					{
						for (int32 dy = -1; dy <= 1; ++dy)
						{
							for (int32 dz = -1; dz <= 1; ++dz)
							{
								if (const TArray<MurimClothProxyBuilder::FTorsoRigidSample>* Bucket = RigidGrid.Find(FIntVector(C.X + dx, C.Y + dy, C.Z + dz)))
								{
									for (const MurimClothProxyBuilder::FTorsoRigidSample& S : *Bucket)
									{
										const float DSq = FVector3f::DistSquared(P, S.Pos);
										if (DSq < BestDistSq) { BestDistSq = DSq; BestGIdx = S.GlobalIdx; BestSec = S.SecPtr; }
									}
								}
							}
						}
					}
					if (IsBoundaryVert[i] != 0)
					{
						if (BestDistSq <= FMath::Square(0.05f)) { ++State.BndHist05; }
						if (BestDistSq <= FMath::Square(0.20f)) { ++State.BndHist20; }
						if (BestDistSq <= FMath::Square(0.45f)) { ++State.BndHist45; }
					}
					if ((IsBoundaryVert[i] != 0 && BestDistSq <= FMath::Square(0.20f)) || BestDistSq <= FMath::Square(0.05f))
					{
						State.IsSeamPinned[i] = 1;
						State.MatchedRigidGIdx[i] = BestGIdx;
						State.MatchedRigidSec[i] = BestSec;
						++State.SeamMatchedCount;
						State.MinSeamZ = FMath::Min(State.MinSeamZ, P.Z);
						State.MaxSeamZ = FMath::Max(State.MaxSeamZ, P.Z);
					}
				}
			}

			const float TopRimThresholdZ = (State.SeamMatchedCount >= 10) ? (MaxSkirtZ - 0.6f) : PinAboveZCm;
			for (int32 i = 0; i < NumSimVerts; ++i)
			{
				if (State.IsSeamPinned[i] == 0 && PhysMesh.Vertices[i].Z >= TopRimThresholdZ)
				{
					State.IsSeamPinned[i] = 1;
					State.MinSeamZ = FMath::Min(State.MinSeamZ, PhysMesh.Vertices[i].Z);
					State.MaxSeamZ = FMath::Max(State.MaxSeamZ, PhysMesh.Vertices[i].Z);
				}
				if (State.IsSeamPinned[i] != 0) { ++State.TotalSeamPinned; }
			}
		}

		State.GeodesicDist.Init(FLT_MAX, NumSimVerts);
		struct FSeamHeapPred { bool operator()(const TPair<float, int32>& A, const TPair<float, int32>& B) const { return A.Key < B.Key; } };
		TArray<TPair<float, int32>> Heap;
		Heap.Reserve(NumSimVerts);
		for (int32 i = 0; i < NumSimVerts; ++i)
		{
			if (State.IsSeamPinned[i] != 0)
			{
				State.GeodesicDist[i] = 0.0f;
				Heap.HeapPush({ 0.0f, i }, FSeamHeapPred());
			}
		}
		while (!Heap.IsEmpty())
		{
			TPair<float, int32> Top;
			Heap.HeapPop(Top, FSeamHeapPred(), EAllowShrinking::No);
			if (Top.Key > State.GeodesicDist[Top.Value] + 1e-4f) { continue; }
			for (const TPair<int32, float>& Nb : Adj[Top.Value])
			{
				const float ND = Top.Key + Nb.Value;
				if (ND < State.GeodesicDist[Nb.Key])
				{
					State.GeodesicDist[Nb.Key] = ND;
					Heap.HeapPush({ ND, Nb.Key }, FSeamHeapPred());
				}
			}
		}
		for (int32 i = 0; i < NumSimVerts; ++i)
		{
			if (State.GeodesicDist[i] >= FLT_MAX * 0.5f)
			{
				const float ZDist = FMath::Max(0.0f, PinAboveZCm - PhysMesh.Vertices[i].Z);
				State.GeodesicDist[i] = ZDist;
				if (ZDist <= 0.01f) { State.IsSeamPinned[i] = 1; ++State.TotalSeamPinned; }
			}
		}
	}

	FString BuildClothSeamAndLegSkinning(
		USkeletalMesh* SkelMesh, UClothingAssetCommon* ClothAsset, FClothPhysicalMeshData& PhysMesh,
		const FSkelMeshRenderSection& Sec, const FSkinWeightVertexBuffer& SkinWeightBuf, int32 MaxSkinInf,
		const TArray<uint32>& SimToRenderVert, const FSeamAndGeodesicState& SeamState,
		EMurimClothGarmentType GarmentType)
	{
		const int32 NumSimVerts = PhysMesh.Vertices.Num();
		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		const int32 NumSkelBones = RefSkel.GetNum();
		TArray<FTransform> RefComp;
		MurimClothCapsuleSolver::BuildRefComponentTransforms(RefSkel, RefComp);

		const int32 SkelPelvis = RefSkel.FindBoneIndex(TEXT("pelvis"));
		const int32 SkelThighL = RefSkel.FindBoneIndex(TEXT("thigh_l")), SkelThighR = RefSkel.FindBoneIndex(TEXT("thigh_r"));
		const int32 SkelCalfL  = RefSkel.FindBoneIndex(TEXT("calf_l")),  SkelCalfR  = RefSkel.FindBoneIndex(TEXT("calf_r"));
		const int32 SkelFootL  = RefSkel.FindBoneIndex(TEXT("foot_l")),  SkelBallL  = RefSkel.FindBoneIndex(TEXT("ball_l"));

		auto EnsureUsedBone = [&](const FName& BoneName) -> int32
		{
			int32 Idx = ClothAsset->UsedBoneNames.IndexOfByKey(BoneName);
			return (Idx == INDEX_NONE) ? ClothAsset->UsedBoneNames.Add(BoneName) : Idx;
		};

		if (SkelPelvis != INDEX_NONE && SkelThighL != INDEX_NONE && SkelThighR != INDEX_NONE &&
			SkelCalfL != INDEX_NONE && SkelCalfR != INDEX_NONE && PhysMesh.BoneData.Num() == NumSimVerts)
		{
			const int32 UBPelvis = EnsureUsedBone(TEXT("pelvis"));
			const int32 UBThighL = EnsureUsedBone(TEXT("thigh_l")), UBThighR = EnsureUsedBone(TEXT("thigh_r"));
			const FVector PelPos = RefComp[SkelPelvis].GetLocation();
			const FVector ThLPos = RefComp[SkelThighL].GetLocation(), ThRPos = RefComp[SkelThighR].GetLocation();
			const FVector CfLPos = RefComp[SkelCalfL].GetLocation(),  CfRPos = RefComp[SkelCalfR].GetLocation();

			FVector ForwardDir(0.0, 1.0, 0.0);
			if (SkelFootL != INDEX_NONE && SkelBallL != INDEX_NONE)
			{
				FVector Fw = RefComp[SkelBallL].GetLocation() - RefComp[SkelFootL].GetLocation();
				Fw.Z = 0.0;
				if (Fw.SizeSquared() > 1.0) { ForwardDir = Fw.GetSafeNormal(); }
			}

			for (int32 i = 0; i < NumSimVerts; ++i)
			{
				const FVector P = (FVector)PhysMesh.Vertices[i];
				FClothVertBoneData& BD = PhysMesh.BoneData[i];
				FMemory::Memset(BD.BoneIndices, 0, sizeof(BD.BoneIndices));
				FMemory::Memset(BD.BoneWeights, 0, sizeof(BD.BoneWeights));
				BD.NumInfluences = 0;

				auto MergeW = [&](int32 UBIdx, float W)
				{
					if (W <= 0.002f) { return; }
					for (int32 k = 0; k < BD.NumInfluences; ++k)
					{
						if (BD.BoneIndices[k] == (uint16)UBIdx) { BD.BoneWeights[k] += W; return; }
					}
					if (BD.NumInfluences < MAX_TOTAL_INFLUENCES)
					{
						BD.BoneIndices[BD.NumInfluences] = (uint16)UBIdx;
						BD.BoneWeights[BD.NumInfluences] = W;
						++BD.NumInfluences;
					}
				};

				auto AddExactSkin = [&](uint32 SrcGIdx, const FSkelMeshRenderSection* SrcSec, float Scale) -> bool
				{
					if (Scale <= 0.002f || !SrcSec || SrcGIdx == (uint32)INDEX_NONE || SrcGIdx >= SkinWeightBuf.GetNumVertices()) { return false; }
					const FSkinWeightInfo WInfo = SkinWeightBuf.GetVertexSkinWeights(SrcGIdx);
					bool bAdded = false;
					for (int32 k = 0; k < MaxSkinInf; ++k)
					{
						const uint16 W16 = WInfo.InfluenceWeights[k];
						if (W16 == 0 || !SrcSec->BoneMap.IsValidIndex((int32)WInfo.InfluenceBones[k])) { continue; }
						const int32 RefBIdx = (int32)SrcSec->BoneMap[(int32)WInfo.InfluenceBones[k]];
						if (RefBIdx < 0 || RefBIdx >= NumSkelBones) { continue; }
						MergeW(EnsureUsedBone(RefSkel.GetBoneName(RefBIdx)), ((float)W16 / 65535.0f) * Scale);
						bAdded = true;
					}
					return bAdded;
				};

				if (SeamState.IsSeamPinned[i] != 0)
				{
					if (!AddExactSkin(SeamState.MatchedRigidGIdx[i], SeamState.MatchedRigidSec[i], 1.0f) &&
						!AddExactSkin(SimToRenderVert[i], &Sec, 1.0f))
					{
						MergeW(UBPelvis, 1.0f);
					}
				}
				else if (GarmentType == EMurimClothGarmentType::Cloak || GarmentType == EMurimClothGarmentType::WideSleeves)
				{
					// Non-skirt upper-body cloth (cloaks, wide sleeves) preserves its exact authored render skin weights.
					if (!AddExactSkin(SimToRenderVert[i], &Sec, 1.0f))
					{
						MergeW(EnsureUsedBone(GarmentType == EMurimClothGarmentType::Cloak ? TEXT("spine_03") : TEXT("pelvis")), 1.0f);
					}
				}
				else
				{
					const double HipJointZ = 0.5 * (ThLPos.Z + ThRPos.Z);
					const float SeamBlend = FMath::Clamp(SeamState.GeodesicDist[i] / 5.0f, 0.0f, 1.0f) *
					                        FMath::Clamp((float)((HipJointZ - 1.5 - P.Z) / 6.0), 0.0f, 1.0f);
					if (SeamBlend < 0.995f && !AddExactSkin(SimToRenderVert[i], &Sec, 1.0f - SeamBlend))
					{
						MergeW(UBPelvis, 1.0f - SeamBlend);
					}
					if (SeamBlend > 0.005f)
					{
						const double FwdCoord = FVector::DotProduct(P - PelPos, ForwardDir);
						const float RearMask = FMath::Clamp((float)((-5.0 - FwdCoord) / 5.0), 0.0f, 1.0f) *
						                       FMath::Clamp((float)((8.5 - FMath::Abs(P.X - PelPos.X)) / 4.5), 0.0f, 1.0f);
						const float LegMask = 1.0f - RearMask;
						const double DistL = MurimClothCapsuleSolver::DistPointToSegment3D(P, ThLPos, CfLPos);
						const double DistR = MurimClothCapsuleSolver::DistPointToSegment3D(P, ThRPos, CfRPos);
						const float WLeft = 0.5f * (1.0f + FMath::Clamp((float)((DistR - DistL) / 5.5), -1.0f, 1.0f));
						const float WPelvis = (1.0f - LegMask) + LegMask * 0.06f;
						const float WLeg = 1.0f - WPelvis;
						MergeW(UBPelvis, SeamBlend * WPelvis);
						MergeW(UBThighL, SeamBlend * WLeg * WLeft);
						MergeW(UBThighR, SeamBlend * WLeg * (1.0f - WLeft));
					}
				}

				float SumW = 0.0f;
				for (int32 k = 0; k < BD.NumInfluences; ++k) { SumW += BD.BoneWeights[k]; }
				if (SumW > 1e-5f) { for (int32 k = 0; k < BD.NumInfluences; ++k) { BD.BoneWeights[k] /= SumW; } }
			}
			ClothAsset->RefreshBoneMapping(SkelMesh);
			PhysMesh.CalculateNumInfluences();
		}

		TMap<FName, int32> BoneCounts;
		for (const FClothVertBoneData& BD : PhysMesh.BoneData)
		{
			int32 BestB = INDEX_NONE;
			float BestW = -1.0f;
			for (int32 k = 0; k < BD.NumInfluences && k < 12; ++k)
			{
				if (BD.BoneWeights[k] > BestW && ClothAsset->UsedBoneNames.IsValidIndex(BD.BoneIndices[k]))
				{
					BestW = BD.BoneWeights[k]; BestB = BD.BoneIndices[k];
				}
			}
			if (BestB != INDEX_NONE) { BoneCounts.FindOrAdd(ClothAsset->UsedBoneNames[BestB]) += 1; }
		}
		BoneCounts.ValueSort([](int32 A, int32 B) { return A > B; });
		FString BoneDiag;
		int32 Shown = 0;
		for (const TPair<FName, int32>& Pair : BoneCounts)
		{
			BoneDiag += FString::Printf(TEXT("%s:%d "), *Pair.Key.ToString(), Pair.Value);
			if (++Shown >= 6) { break; }
		}
		return BoneDiag;
	}

	void PaintClothWeightMaps(
		USkeletalMesh* SkelMesh, FClothPhysicalMeshData& PhysMesh, EMurimClothGarmentType GarmentType,
		float MinSkirtZ, float MaxSkirtZ, bool bCapsulesEnabled, bool bBackstopEnabled,
		const FSeamAndGeodesicState& SeamState, TArray<FVector>& OutDynamicSkirtVerts)
	{
		const int32 NumSimVerts = PhysMesh.Vertices.Num();
		const FReferenceSkeleton& RefSkel = SkelMesh->GetRefSkeleton();
		TArray<FTransform> CT;
		MurimClothCapsuleSolver::BuildRefComponentTransforms(RefSkel, CT);

		// 1. MaxDistance weight map
		const float GeodesicRampSpanCm = FMath::Max(18.0f, MaxSkirtZ - MinSkirtZ);
		TArray<TPair<FVector3f, FVector3f>> ArmSegs;
		if (GarmentType == EMurimClothGarmentType::WideSleeves)
		{
			auto TryArm = [&](const TCHAR* A, const TCHAR* B)
			{
				const int32 AI = RefSkel.FindBoneIndex(A), BI = RefSkel.FindBoneIndex(B);
				if (AI != INDEX_NONE && BI != INDEX_NONE) { ArmSegs.Add({ (FVector3f)CT[AI].GetLocation(), (FVector3f)CT[BI].GetLocation() }); }
			};
			TryArm(TEXT("upperarm_l"), TEXT("lowerarm_l")); TryArm(TEXT("lowerarm_l"), TEXT("hand_l"));
			TryArm(TEXT("upperarm_r"), TEXT("lowerarm_r")); TryArm(TEXT("lowerarm_r"), TEXT("hand_r"));
		}

		OutDynamicSkirtVerts.Reset(NumSimVerts);
		FPointWeightMap& MaxDistMap = PhysMesh.FindOrAddWeightMap(EWeightMapTargetCommon::MaxDistance);
		MaxDistMap.Values.SetNum(NumSimVerts);
		const float MaxSwingForType = (GarmentType == EMurimClothGarmentType::WideSleeves) ? 38.0f
			: (GarmentType == EMurimClothGarmentType::Cloak ? 95.0f : 85.0f);

		TArray<uint8> ArmPinnedMask;
		ArmPinnedMask.Init(0, NumSimVerts);
		for (int32 i = 0; i < NumSimVerts; ++i)
		{
			bool bArmPinned = false;
			if (GarmentType == EMurimClothGarmentType::WideSleeves)
			{
				const FVector3f& P = PhysMesh.Vertices[i];
				for (const TPair<FVector3f, FVector3f>& Seg : ArmSegs)
				{
					const FVector3f AB = Seg.Value - Seg.Key;
					const float U = FMath::Clamp(FVector3f::DotProduct(P - Seg.Key, AB) / FMath::Max(1e-4f, AB.SizeSquared()), 0.0f, 1.0f);
					const FVector3f Closest = Seg.Key + AB * U;
					if (P.Z >= Closest.Z - 1.5f && FVector3f::Dist(P, Closest) <= 10.0f) { bArmPinned = true; break; }
				}
			}
			ArmPinnedMask[i] = bArmPinned ? 1 : 0;
			if (SeamState.IsSeamPinned[i] != 0 || bArmPinned || SeamState.GeodesicDist[i] <= 0.01f)
			{
				MaxDistMap.Values[i] = 0.0f;
			}
			else
			{
				MaxDistMap.Values[i] = FMath::Pow(FMath::Clamp(SeamState.GeodesicDist[i] / GeodesicRampSpanCm, 0.0f, 1.0f), 0.95f) * MaxSwingForType;
				OutDynamicSkirtVerts.Add((FVector)PhysMesh.Vertices[i]);
			}
		}

		// 2. AnimDriveStiffness & Backstop Seal (GarmentType-aware: geodesic for WideSleeves/Cloak, hip-Z for Skirt/Hanfu)
		const int32 PelIdx = RefSkel.FindBoneIndex(TEXT("pelvis")), FtLIdx = RefSkel.FindBoneIndex(TEXT("foot_l"));
		const int32 CfLIdx = RefSkel.FindBoneIndex(TEXT("calf_l")), CfRIdx = RefSkel.FindBoneIndex(TEXT("calf_r"));
		const int32 ThLIdx = RefSkel.FindBoneIndex(TEXT("thigh_l")), ThRIdx = RefSkel.FindBoneIndex(TEXT("thigh_r"));

		float AnimDriveLowZ = 76.0f, AnimDriveSpanZ = 12.0f, UpperHipMinZ = 89.0f, UpperHipFadeZ = 5.0f;
		if (PelIdx != INDEX_NONE && FtLIdx != INDEX_NONE)
		{
			const float LH = FMath::Max(20.0f, (float)(CT[PelIdx].GetLocation().Z - CT[FtLIdx].GetLocation().Z));
			if (CfLIdx != INDEX_NONE && CfRIdx != INDEX_NONE)
			{
				AnimDriveLowZ = 0.5f * (float)(CT[CfLIdx].GetLocation().Z + CT[CfRIdx].GetLocation().Z) + 0.30f * LH;
				AnimDriveSpanZ = FMath::Max(5.0f, 0.14f * LH);
			}
			if (ThLIdx != INDEX_NONE && ThRIdx != INDEX_NONE)
			{
				UpperHipMinZ = 0.5f * (float)(CT[ThLIdx].GetLocation().Z + CT[ThRIdx].GetLocation().Z) - 0.19f * LH;
				UpperHipFadeZ = FMath::Max(5.0f, 0.10f * LH);
			}
		}

		FPointWeightMap& AnimMap = PhysMesh.FindOrAddWeightMap(EWeightMapTargetCommon::AnimDriveStiffness);
		FPointWeightMap& AnimDamp = PhysMesh.FindOrAddWeightMap((uint32)EWeightMapTargetCommon::AnimDriveDamping_DEPRECATED);
		FPointWeightMap& BsDistMap = PhysMesh.FindOrAddWeightMap(EWeightMapTargetCommon::BackstopDistance);
		FPointWeightMap& BsRadMap  = PhysMesh.FindOrAddWeightMap(EWeightMapTargetCommon::BackstopRadius);
		AnimMap.Values.SetNum(NumSimVerts); AnimDamp.Values.SetNum(NumSimVerts);
		BsDistMap.Values.SetNum(NumSimVerts); BsRadMap.Values.SetNum(NumSimVerts);

		for (int32 i = 0; i < NumSimVerts; ++i)
		{
			const bool bPinned = (SeamState.IsSeamPinned[i] != 0 || ArmPinnedMask[i] != 0);
			const float GeoCm = SeamState.GeodesicDist[i];

			if (GarmentType == EMurimClothGarmentType::WideSleeves)
			{
				// Geodesic taper from arm/shoulder attachment only — zero hip/thigh Z coupling
				const float WA = bPinned ? 1.0f : FMath::Clamp(1.0f - (GeoCm / 14.0f), 0.0f, 1.0f);
				AnimMap.Values[i] = WA; AnimDamp.Values[i] = WA;
				BsDistMap.Values[i] = 0.0f;
				BsRadMap.Values[i] = (!bPinned && bBackstopEnabled && !bCapsulesEnabled) ? 6.0f : 0.0f;
			}
			else if (GarmentType == EMurimClothGarmentType::Cloak)
			{
				// Collar/shoulder geodesic taper — upper-shoulder seal only, free-flowing lower cape
				const float WA = bPinned ? 1.0f : FMath::Clamp(1.0f - (GeoCm / 18.0f), 0.0f, 1.0f);
				AnimMap.Values[i] = WA; AnimDamp.Values[i] = WA;
				if (bPinned || !bBackstopEnabled) { BsDistMap.Values[i] = 0.0f; BsRadMap.Values[i] = 0.0f; }
				else if (!bCapsulesEnabled) { BsDistMap.Values[i] = 0.0f; BsRadMap.Values[i] = 8.0f; }
				else if (GeoCm < 16.0f)
				{
					const float W = FMath::Clamp(1.0f - (GeoCm / 16.0f), 0.0f, 1.0f);
					BsRadMap.Values[i] = 4.0f * FMath::Sqrt(W);
					BsDistMap.Values[i] = (1.0f - W) * 0.5f;
				}
				else { BsDistMap.Values[i] = 0.0f; BsRadMap.Values[i] = 0.0f; }
			}
			else
			{
				// Skirt / FullCircleHanfu: waist-to-thigh Z AnimDrive & upper-hip backstop seal
				const float Z = PhysMesh.Vertices[i].Z;
				const float WA = FMath::Clamp((Z - AnimDriveLowZ) / AnimDriveSpanZ, 0.0f, 1.0f);
				AnimMap.Values[i] = WA; AnimDamp.Values[i] = WA;

				if (bPinned || !bBackstopEnabled) { BsDistMap.Values[i] = 0.0f; BsRadMap.Values[i] = 0.0f; }
				else if (!bCapsulesEnabled) { BsDistMap.Values[i] = 0.0f; BsRadMap.Values[i] = 8.0f; }
				else if (Z >= UpperHipMinZ)
				{
					const float W = FMath::Clamp((Z - UpperHipMinZ) / UpperHipFadeZ, 0.0f, 1.0f);
					BsRadMap.Values[i] = 6.0f * FMath::Sqrt(W);
					BsDistMap.Values[i] = (1.0f - W) * 0.6f;
				}
				else { BsDistMap.Values[i] = 0.0f; BsRadMap.Values[i] = 0.0f; }
			}
		}

		PhysMesh.CalculateInverseMasses();
		PhysMesh.CalculateTethers(false, true);
	}

	FString GenerateAndSanitizeProxyMapping(
		const FClothPhysicalMeshData& PhysMesh, const FSkelMeshRenderSection& Sec, int32 SecIdx,
		bool bUseProxySimMesh, const MurimClothProxyBuilder::FClothProxyBuildResult& ProxyRes,
		int32& InOutUnmappedRenderVerts, TArray<TPair<int32, TArray<FMeshToMeshVertData>>>& OutPendingSectionMappings)
	{
		const double MapStartSec = FPlatformTime::Seconds();
		ClothingMeshUtils::ClothMeshDesc TargetDesc(ProxyRes.RenderPositions, ProxyRes.RenderNormals, ProxyRes.RenderTangents, ProxyRes.RenderLocalIndices);
		ClothingMeshUtils::ClothMeshDesc SourceDesc(PhysMesh.Vertices, PhysMesh.Indices);

		TArray<FMeshToMeshVertData> NewMapping;
		ClothingMeshUtils::GenerateMeshToMeshVertData(
			NewMapping, TargetDesc, SourceDesc, PhysMesh.FindWeightMap(EWeightMapTargetCommon::MaxDistance),
			true, false, 0.0f, ProxyRes.FilterSets);

		if (NewMapping.Num() != (int32)Sec.NumVertices)
		{
			return FString::Printf(TEXT("Proxy=MAP_FAIL(got %d vs %u)"), NewMapping.Num(), Sec.NumVertices);
		}

		TArray<float> AbsDists;
		AbsDists.Reserve(NewMapping.Num());
		InOutUnmappedRenderVerts = 0;
		int32 SanitizedCount = 0;
		for (int32 LocalIdx = 0; LocalIdx < NewMapping.Num(); ++LocalIdx)
		{
			FMeshToMeshVertData& MD = NewMapping[LocalIdx];
			if (ProxyRes.RenderIsSeam.IsValidIndex(LocalIdx) && ProxyRes.RenderIsSeam[LocalIdx] != 0)
			{
				MD.SourceMeshVertIndices[3] = 0xFFFF;
			}
			if (MD.SourceMeshVertIndices[3] >= 0xFFFF) { ++InOutUnmappedRenderVerts; }
			else
			{
				const float MaxAbsBary = FMath::Max3(FMath::Abs(MD.PositionBaryCoordsAndDist.X), FMath::Abs(MD.PositionBaryCoordsAndDist.Y), FMath::Abs(MD.PositionBaryCoordsAndDist.Z));
				if (MaxAbsBary > 1.35f || FMath::Abs(MD.PositionBaryCoordsAndDist.W) > 3.5f)
				{
					auto ClampBary = [](FVector4f& V, float MaxDistCm)
					{
						float X = FMath::Clamp(V.X, 0.0f, 1.0f), Y = FMath::Clamp(V.Y, 0.0f, 1.0f), Z = FMath::Clamp(V.Z, 0.0f, 1.0f);
						const float S = X + Y + Z;
						if (S > 1e-4f) { X /= S; Y /= S; Z /= S; } else { X = 1.0f; Y = 0.0f; Z = 0.0f; }
						V.X = X; V.Y = Y; V.Z = Z; V.W = FMath::Clamp(V.W, -MaxDistCm, MaxDistCm);
					};
					ClampBary(MD.PositionBaryCoordsAndDist, 1.5f);
					ClampBary(MD.NormalBaryCoordsAndDist, 1.5f);
					ClampBary(MD.TangentBaryCoordsAndDist, 1.5f);
					++SanitizedCount;
				}
			}
			AbsDists.Add(FMath::Abs(MD.PositionBaryCoordsAndDist.W));
		}
		if (SanitizedCount > 0)
		{
			UE_LOG(LogMurimClothWeights, Display, TEXT("SyncCloth Proxy Barycentric Sanitizer clamped %d runaway extrapolated verts!"), SanitizedCount);
		}
		AbsDists.Sort();
		const float MapP95Cm = AbsDists.IsEmpty() ? 0.0f : AbsDists[FMath::Clamp((int32)(AbsDists.Num() * 0.95f), 0, AbsDists.Num() - 1)];
		const float MapMaxCm = AbsDists.IsEmpty() ? 0.0f : AbsDists.Last();
		const double MapMs = (FPlatformTime::Seconds() - MapStartSec) * 1000.0;

		OutPendingSectionMappings.Add({ SecIdx, MoveTemp(NewMapping) });
		return FString::Printf(TEXT("Proxy=%s(%dv->%dv %dt->%dt medE=%.2fcm maxE=%.2fcm bld=%.1fms map=%.1fms distP95=%.2fcm max=%.2fcm)"),
			bUseProxySimMesh ? TEXT("ON") : TEXT("RESTORED"), ProxyRes.RawWeldedVerts, ProxyRes.ProxyVerts,
			ProxyRes.RawWeldedTris, ProxyRes.ProxyTris, ProxyRes.MedianEdgeCm, ProxyRes.MaxEdgeCm, ProxyRes.BuildMs, MapMs, MapP95Cm, MapMaxCm);
	}
}
