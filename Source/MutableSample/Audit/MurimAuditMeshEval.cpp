// Live bone centerlines, skinned + Chaos Cloth vertex evaluation, and active collider extraction.
#include "Audit/MurimAuditPasses.h"

namespace MurimAuditPasses
{
	using namespace MurimAuditInternal;

	void BuildBoneCenterlines(FMurimLiveAuditContext& Ctx)
	{
		const FReferenceSkeleton& RefSkel = *Ctx.RefSkel;
		const TArray<FTransform>& CompTransforms = *Ctx.CompTransforms;
		const int32 NumBones = RefSkel.GetNum();

		Ctx.BoneSegStart.SetNum(NumBones);
		Ctx.BoneSegEnd.SetNum(NumBones);
		Ctx.IsLimbBone.Init(0, NumBones);
		Ctx.IsLegThighBone.Init(0, NumBones);
		Ctx.IsLegCalfBone.Init(0, NumBones);

		for (int32 b = 0; b < NumBones; ++b)
		{
			const FName BName = RefSkel.GetBoneName(b);
			const FString BLower = BName.ToString().ToLower();
			if (BLower.StartsWith(TEXT("thigh"))) { Ctx.IsLegThighBone[b] = 1; }
			if (BLower.StartsWith(TEXT("calf")))  { Ctx.IsLegCalfBone[b] = 1; }

			FName ChildName = NAME_None;
			bool bLimb = false;
			const FName CanonStartName = MapBoneToCanonicalLimbSegment(BName, ChildName, bLimb);
			Ctx.IsLimbBone[b] = bLimb ? 1 : 0;

			const int32 StartIdx = RefSkel.FindBoneIndex(CanonStartName);
			const int32 UseStart = (StartIdx != INDEX_NONE && CompTransforms.IsValidIndex(StartIdx)) ? StartIdx : b;
			const FVector P0 = CompTransforms.IsValidIndex(UseStart) ? CompTransforms[UseStart].GetLocation() : FVector::ZeroVector;
			FVector P1 = P0;
			if (!ChildName.IsNone())
			{
				const int32 ChildIdx = RefSkel.FindBoneIndex(ChildName);
				if (ChildIdx != INDEX_NONE && CompTransforms.IsValidIndex(ChildIdx))
				{
					P1 = CompTransforms[ChildIdx].GetLocation();
				}
			}
			else if (b > 0)
			{
				// For terminal or finger phalanx bones, look for first direct child bone in RefSkel
				int32 DirectChild = INDEX_NONE;
				for (int32 c = b + 1; c < NumBones; ++c)
				{
					if (RefSkel.GetParentIndex(c) == b)
					{
						DirectChild = c;
						break;
					}
				}
				if (DirectChild != INDEX_NONE && CompTransforms.IsValidIndex(DirectChild))
				{
					P1 = CompTransforms[DirectChild].GetLocation();
				}
				else
				{
					const int32 ParentIdx = RefSkel.GetParentIndex(b);
					if (ParentIdx != INDEX_NONE && CompTransforms.IsValidIndex(ParentIdx))
					{
						P1 = P0 + (P0 - CompTransforms[ParentIdx].GetLocation()).GetSafeNormal() * 2.5;
					}
				}
			}
			Ctx.BoneSegStart[b] = P0;
			Ctx.BoneSegEnd[b] = P1;
		}
	}

	static void CollectClothPhysicsColliders(
		const UClothingAssetCommon* ClothAsset,
		const FReferenceSkeleton& RefSkel,
		const TArray<FTransform>& CompTransforms,
		FMurimLiveAuditContext& Ctx,
		FMurimClothing3DAuditReport& Report)
	{
		if (!ClothAsset)
		{
			return;
		}
		if (const UChaosClothConfig* ChaosCfg = ClothAsset->GetClothConfig<UChaosClothConfig>())
		{
			Report.ClothCollisionThicknessCm = FMath::Max(Report.ClothCollisionThicknessCm, ChaosCfg->CollisionThickness);
		}
		UPhysicsAsset* ClothPA = ClothAsset->PhysicsAsset;
		if (!ClothPA)
		{
			return;
		}
		for (const USkeletalBodySetup* BodySetup : ClothPA->SkeletalBodySetups)
		{
			if (!BodySetup) { continue; }
			const int32 BIdx = RefSkel.FindBoneIndex(BodySetup->BoneName);
			if (BIdx == INDEX_NONE || !CompTransforms.IsValidIndex(BIdx)) { continue; }
			const FTransform BoneTM = CompTransforms[BIdx];

			for (const FKSphylElem& Sphyl : BodySetup->AggGeom.SphylElems)
			{
				const FTransform ElemTM = Sphyl.GetTransform() * BoneTM;
				const FVector Axis = ElemTM.GetUnitAxis(EAxis::Z);
				const FVector C = ElemTM.GetLocation();
				const double HalfLen = (double)Sphyl.Length * 0.5;
				FAuditCapsule Cap;
				Cap.A = C - Axis * HalfLen;
				Cap.B = C + Axis * HalfLen;
				Cap.R0 = Sphyl.Radius + Report.ClothCollisionThicknessCm;
				Cap.R1 = Cap.R0;
				Cap.BoneName = BodySetup->BoneName.ToString();
				Ctx.ActiveCapsules.Add(Cap);
			}
			for (const FKTaperedCapsuleElem& Tap : BodySetup->AggGeom.TaperedCapsuleElems)
			{
				const FTransform ElemTM = Tap.GetTransform() * BoneTM;
				const FVector Axis = ElemTM.GetUnitAxis(EAxis::Z);
				const FVector C = ElemTM.GetLocation();
				const double HalfLen = (double)Tap.Length * 0.5;
				FAuditCapsule Cap;
				Cap.A = C + Axis * HalfLen; // Radius0 at +Z end in UE TaperedCapsule
				Cap.B = C - Axis * HalfLen;
				Cap.R0 = Tap.Radius0 + Report.ClothCollisionThicknessCm;
				Cap.R1 = Tap.Radius1 + Report.ClothCollisionThicknessCm;
				Cap.BoneName = BodySetup->BoneName.ToString();
				Ctx.ActiveCapsules.Add(Cap);
			}
			for (const FKSphereElem& Sph : BodySetup->AggGeom.SphereElems)
			{
				const FVector C = BoneTM.TransformPosition(Sph.Center);
				FAuditCapsule Cap;
				Cap.A = C;
				Cap.B = C;
				Cap.R0 = Sph.Radius + Report.ClothCollisionThicknessCm;
				Cap.R1 = Cap.R0;
				Cap.BoneName = BodySetup->BoneName.ToString();
				Ctx.ActiveCapsules.Add(Cap);
			}
			Ctx.ActiveSkinnedTriMeshCount += BodySetup->AggGeom.SkinnedTriangleMeshElems.Num();
		}
	}

	void EvaluateLiveMeshAndCapsules(
		FMurimLiveAuditContext& Ctx,
		FMurimClothing3DAuditReport& Report)
	{
		USkeletalMeshComponent* SkelComp = Ctx.SkelComp;
		USkeletalMesh* SkelMesh = Ctx.SkelMesh;
		const FSkeletalMeshLODRenderData& LOD0 = *Ctx.LOD0;
		const FPositionVertexBuffer& PosVB = *Ctx.PosVB;
		const FSkinWeightVertexBuffer* SkinWeightBuf = Ctx.SkinWeightBuf;
		const FRawStaticIndexBuffer16or32Interface* IndexBuf = Ctx.IndexBuf;
		const FReferenceSkeleton& RefSkel = *Ctx.RefSkel;
		const TArray<FTransform>& CompTransforms = *Ctx.CompTransforms;
		const uint32 TotalVerts = Ctx.TotalVerts;

		const TMap<int32, FClothSimulData>& ClothDataMap = SkelComp->GetCurrentClothingData_AnyThread();
		const FVector WorldScaleAbs = Ctx.CompToWorld.GetScale3D().GetAbs();
		const int32 MaxInfluences = FMath::Min<int32>((int32)SkinWeightBuf->GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);

		Ctx.LivePos.SetNumUninitialized(TotalVerts);
		Ctx.VertAnchorBone.Init(INDEX_NONE, TotalVerts);
		Ctx.VertLayer.Init(EMurimGarmentLayer::Unknown, TotalVerts);
		Ctx.VertIsClothDynamic.Init(0, TotalVerts);

		for (int32 SecIdx = 0; SecIdx < LOD0.RenderSections.Num(); ++SecIdx)
		{
			const FSkelMeshRenderSection& Sec = LOD0.RenderSections[SecIdx];
			FString SlotName, MatName;
			const EMurimGarmentLayer Layer = ClassifySectionLayer(SkelMesh, Sec, SlotName, MatName, Ctx.ActiveLodIdx);

			FMurimSectionAuditInfo SecInfo;
			SecInfo.SectionIndex = SecIdx;
			SecInfo.MaterialSlotName = SlotName;
			SecInfo.MaterialName = MatName;
			SecInfo.Layer = Layer;
			SecInfo.NumVertices = (int32)Sec.NumVertices;
			SecInfo.NumTriangles = (int32)Sec.NumTriangles;
			SecInfo.bHasClothingData = Sec.HasClothingData();

			const FClothSimulData* ClothSimData = nullptr;
			if (Sec.HasClothingData() && !SkelComp->bDisableClothSimulation && SkelComp->ClothBlendWeight > 0.0f)
			{
				ClothSimData = ClothDataMap.Find(Sec.CorrespondClothAssetIndex);
				if (!ClothSimData)
				{
					const int32 AssetIdx = SkelMesh->GetClothingAssetIndex(Sec.ClothingData.AssetGuid);
					if (AssetIdx != INDEX_NONE)
					{
						ClothSimData = ClothDataMap.Find(AssetIdx);
					}
				}
				if (ClothSimData && !ClothSimData->Positions.IsEmpty())
				{
					SecInfo.bLiveClothSimFound = true;
					Report.bClothSimActive = true;
					Report.TotalClothSimVerts += ClothSimData->Positions.Num();
				}

				const UClothingAssetCommon* ClothAsset = Cast<UClothingAssetCommon>(SkelMesh->GetClothingAsset(Sec.ClothingData.AssetGuid));
				CollectClothPhysicsColliders(ClothAsset, RefSkel, CompTransforms, Ctx, Report);
			}
			Report.Sections.Add(SecInfo);

			const int32 NumClothInf = (ClothSimData != nullptr && Sec.ClothMappingDataLODs.Num() > 0 && Sec.NumVertices > 0)
				? FMath::Max(1, Sec.ClothMappingDataLODs[0].Num() / (int32)Sec.NumVertices)
				: 1;
			const bool bHasMapping = (ClothSimData != nullptr && Sec.ClothMappingDataLODs.Num() > 0 && Sec.ClothMappingDataLODs[0].Num() >= (int32)Sec.NumVertices * NumClothInf);
			const FTransform ClothToComp = (ClothSimData != nullptr) ? ClothSimData->ComponentRelativeTransform : FTransform::Identity;

			for (uint32 LocalIdx = 0; LocalIdx < Sec.NumVertices; ++LocalIdx)
			{
				const uint32 GlobalIdx = Sec.BaseVertexIndex + LocalIdx;
				if (GlobalIdx >= TotalVerts) { continue; }
				Ctx.VertLayer[GlobalIdx] = Layer;

				const FVector3f RestPos = PosVB.VertexPosition(GlobalIdx);
				const FSkinWeightInfo Weights = SkinWeightBuf->GetVertexSkinWeights(GlobalIdx);

				FVector3f SkinnedPos3f = FVector3f::ZeroVector;
				float TotalW = 0.0f;
				int32 BestBone = INDEX_NONE;
				float BestW = -1.0f;
				int32 BestLimbBone = INDEX_NONE;
				float BestLimbW = -1.0f;

				for (int32 k = 0; k < MaxInfluences; ++k)
				{
					const uint16 W16 = Weights.InfluenceWeights[k];
					if (W16 == 0) { continue; }
					const int32 MapIdx = (int32)Weights.InfluenceBones[k];
					if (!Sec.BoneMap.IsValidIndex(MapIdx)) { continue; }
					const int32 RefBoneIdx = (int32)Sec.BoneMap[MapIdx];
					if (!Ctx.RefToLocal.IsValidIndex(RefBoneIdx)) { continue; }

					const float W = (float)W16 / 65535.0f;
					SkinnedPos3f += Ctx.RefToLocal[RefBoneIdx].TransformPosition(RestPos) * W;
					TotalW += W;

					if (W > BestW)
					{
						BestW = W;
						BestBone = RefBoneIdx;
					}
					if (Ctx.IsLimbBone.IsValidIndex(RefBoneIdx) && Ctx.IsLimbBone[RefBoneIdx] && W > BestLimbW)
					{
						BestLimbW = W;
						BestLimbBone = RefBoneIdx;
					}
				}
				if (TotalW > 1e-4f && FMath::Abs(TotalW - 1.0f) > 1e-3f)
				{
					SkinnedPos3f /= TotalW;
				}
				FVector FinalPos = (FVector)SkinnedPos3f;

				// Prefer limb bone centerline if vertex has meaningful limb weight (>= 0.25) so hip/groin crease stays on its own thigh
				Ctx.VertAnchorBone[GlobalIdx] = (BestLimbBone != INDEX_NONE && BestLimbW >= 0.25f) ? BestLimbBone : BestBone;

				if (bHasMapping)
				{
					auto GetSimP = [&](uint16 Idx) -> FVector {
						return ClothSimData->Positions.IsValidIndex(Idx)
							? (FVector)ClothSimData->Positions[Idx]
							: FVector::ZeroVector;
					};
					auto GetSimN = [&](uint16 Idx) -> FVector {
						return ClothSimData->Normals.IsValidIndex(Idx)
							? (FVector)ClothSimData->Normals[Idx]
							: FVector(0.0, 0.0, 1.0);
					};

					const int32 BaseMapIdx = (int32)LocalIdx * NumClothInf;
					const FMeshToMeshVertData& M0 = Sec.ClothMappingDataLODs[0][BaseMapIdx];
					if (M0.SourceMeshVertIndices[3] < 65535)
					{
						FVector AvgSimPos = FVector::ZeroVector;
						double SumWeights = 0.0;
						double SumSimulWeight = 0.0;
						int32 ValidInf = 0;

						for (int32 Inf = 0; Inf < NumClothInf; ++Inf)
						{
							const FMeshToMeshVertData& M = Sec.ClothMappingDataLODs[0][BaseMapIdx + Inf];
							if (M.SourceMeshVertIndices[3] >= 65535)
							{
								continue;
							}
							++ValidInf;
							SumSimulWeight += 1.0 - ((double)M.SourceMeshVertIndices[3] / 65535.0);
							const double W = (NumClothInf > 1) ? (double)M.Weight : 1.0;
							SumWeights += W;

							const FVector A = GetSimP(M.SourceMeshVertIndices[0]);
							const FVector B = GetSimP(M.SourceMeshVertIndices[1]);
							const FVector C = GetSimP(M.SourceMeshVertIndices[2]);
							const FVector NA = GetSimN(M.SourceMeshVertIndices[0]);
							const FVector NB = GetSimN(M.SourceMeshVertIndices[1]);
							const FVector NC = GetSimN(M.SourceMeshVertIndices[2]);
							const double Dist = (double)M.PositionBaryCoordsAndDist.W;

							const FVector InfPos =
								  (double)M.PositionBaryCoordsAndDist.X * (A + NA * Dist * WorldScaleAbs.X)
								+ (double)M.PositionBaryCoordsAndDist.Y * (B + NB * Dist * WorldScaleAbs.Y)
								+ (double)M.PositionBaryCoordsAndDist.Z * (C + NC * Dist * WorldScaleAbs.Z);
							AvgSimPos += InfPos * W;
						}

						if (ValidInf > 0 && SumWeights > 1e-6)
						{
							AvgSimPos /= SumWeights;
							const double SimulWeight = (NumClothInf > 1) ? (SumSimulWeight / (double)NumClothInf) : SumSimulWeight;
							const FVector SimPosComp = ClothToComp.TransformPosition(AvgSimPos);
							const double VertexBlend = FMath::Clamp((double)SkelComp->ClothBlendWeight * SimulWeight, 0.0, 1.0);
							FinalPos = FMath::Lerp(FinalPos, SimPosComp, VertexBlend);
							if (VertexBlend > 0.05)
							{
								Ctx.VertIsClothDynamic[GlobalIdx] = 1;
							}
						}
					}
				}

				Ctx.LivePos[GlobalIdx] = FinalPos;
			}

			// Populate spatial triangle grid for any potential outer layer (plus HeadGear & BodySkin for mask-hole visibility audit)
			if (Layer == EMurimGarmentLayer::ClothSkirt ||
				Layer == EMurimGarmentLayer::Pants ||
				Layer == EMurimGarmentLayer::TorsoRigid ||
				Layer == EMurimGarmentLayer::Boots ||
				Layer == EMurimGarmentLayer::Gloves ||
				Layer == EMurimGarmentLayer::HeadGear ||
				Layer == EMurimGarmentLayer::BodySkin)
			{
				FTriSpatialGrid& Grid = Ctx.LayerGrids.FindOrAdd(Layer);
				for (uint32 t = 0; t < Sec.NumTriangles; ++t)
				{
					const uint32 I0 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 0);
					const uint32 I1 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 1);
					const uint32 I2 = IndexBuf->Get(Sec.BaseIndex + t * 3 + 2);
					if (I0 < TotalVerts && I1 < TotalVerts && I2 < TotalVerts)
					{
						Grid.AddTriangle(Ctx.LivePos[I0], Ctx.LivePos[I1], Ctx.LivePos[I2]);
					}
				}
			}
		}

		Report.ActiveCapsuleCount = Ctx.ActiveCapsules.Num() + Ctx.ActiveSkinnedTriMeshCount;
	}
}
