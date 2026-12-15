#include "Audit/MurimClothStability_Internal.h"

DEFINE_LOG_CATEGORY_STATIC(LogMurimClothStability, Log, All);

namespace MurimClothStabilityInternal
{
	static TWeakObjectPtr<AWindDirectionalSource> GTempWindActor;
	static TArray<TWeakObjectPtr<AActor>> GTempMutableNpcs;
	static FTSTicker::FDelegateHandle GHitchProfilerHandle;
	static TArray<float> GHitchFrameMs;
	static double GHitchLastTickSec = 0.0;
}

FString UMurimClothingAuditLibrary::GetActiveClothDiagnosticsJson(USkeletalMeshComponent* SkelComp)
{
	using namespace MurimClothStabilityInternal;
	if (!SkelComp || !SkelComp->GetSkeletalMeshAsset())
	{
		return TEXT("{\"ok\":false,\"error\":\"null_skel_comp\"}");
	}
	USkeletalMesh* Mesh = SkelComp->GetSkeletalMeshAsset();
	UClothingAssetCommon* ClothAsset = nullptr;
	for (UClothingAssetBase* Base : Mesh->GetMeshClothingAssets())
	{
		if (UClothingAssetCommon* Common = Cast<UClothingAssetCommon>(Base))
		{
			ClothAsset = Common;
			break;
		}
	}
	if (!ClothAsset)
	{
		return TEXT("{\"ok\":false,\"error\":\"no_cloth_asset\"}");
	}

	float Density = 0.0f, Bending = 0.0f, Area = 0.0f, Edge = 0.0f, Drag = 0.0f, Lift = 0.0f;
	float Damping = 0.0f, LocalDamping = 0.0f, GravityScale = 1.0f, SelfColThick = 0.0f;
	bool bSelfCol = false, bPointWind = false;
	if (const UChaosClothConfig* Cfg = ClothAsset->GetClothConfig<UChaosClothConfig>())
	{
		Density = Cfg->Density;
		Bending = Cfg->BendingStiffnessWeighted.Low;
		Area = Cfg->AreaStiffnessWeighted.Low;
		Edge = Cfg->EdgeStiffnessWeighted.Low;
		Drag = Cfg->Drag.Low;
		Lift = Cfg->Lift.Low;
		Damping = Cfg->DampingCoefficient;
		LocalDamping = Cfg->LocalDampingCoefficient;
		GravityScale = Cfg->GravityScale;
		bSelfCol = Cfg->bUseSelfCollisions;
		SelfColThick = Cfg->SelfCollisionThickness;
		bPointWind = Cfg->bUsePointBasedWindModel;
	}

	int32 TotalCapsules = 0;
	TArray<FString> BoneNames;
	if (UPhysicsAsset* PA = ClothAsset->PhysicsAsset)
	{
		for (const USkeletalBodySetup* BS : PA->SkeletalBodySetups)
		{
			if (!BS) { continue; }
			const int32 Cnt = BS->AggGeom.TaperedCapsuleElems.Num() + BS->AggGeom.SphylElems.Num();
			if (Cnt > 0)
			{
				TotalCapsules += Cnt;
				BoneNames.Add(FString::Printf(TEXT("\"%s\""), *EscapeJson(BS->BoneName.ToString())));
			}
		}
	}

	// Sample live simulated cloth vertex centroid, max extent from pelvis, and NaN count
	FVector Centroid(0.0, 0.0, 0.0);
	int32 SimVerts = 0;
	int32 NanVerts = 0;
	float MaxExtentCm = 0.0f;
	const FVector PelvisComp = SkelComp->GetBoneTransform(FName(TEXT("pelvis")), RTS_Component).GetLocation();
	const TMap<int32, FClothSimulData>& SimMap = SkelComp->GetCurrentClothingData_AnyThread();
	for (const TPair<int32, FClothSimulData>& Pair : SimMap)
	{
		const FClothSimulData& Data = Pair.Value;
		const FTransform SimToComp = Data.ComponentRelativeTransform;
		for (const FVector3f& P : Data.Positions)
		{
			if (!FMath::IsFinite(P.X) || !FMath::IsFinite(P.Y) || !FMath::IsFinite(P.Z))
			{
				++NanVerts;
				continue;
			}
			const FVector CompP = SimToComp.TransformPosition((FVector)P);
			Centroid += CompP;
			++SimVerts;
			MaxExtentCm = FMath::Max(MaxExtentCm, (float)FVector::Dist(CompP, PelvisComp));
		}
		if (SimVerts > 0) { break; }
	}
	if (SimVerts > 0)
	{
		Centroid /= (double)SimVerts;
	}

	FString J;
	J += TEXT("{");
	J += TEXT("\"ok\":true,");
	J += FString::Printf(TEXT("\"asset\":\"%s\","), *EscapeJson(ClothAsset->GetName()));
	J += FString::Printf(TEXT("\"density\":%.3f,\"bending\":%.4f,\"area\":%.3f,\"edge\":%.3f,"), Density, Bending, Area, Edge);
	J += FString::Printf(TEXT("\"drag\":%.4f,\"lift\":%.4f,\"damping\":%.4f,\"local_damping\":%.4f,\"gravity_scale\":%.3f,"), Drag, Lift, Damping, LocalDamping, GravityScale);
	J += FString::Printf(TEXT("\"self_collision\":%s,\"self_collision_thickness\":%.3f,\"point_based_wind\":%s,"),
		bSelfCol ? TEXT("true") : TEXT("false"), SelfColThick, bPointWind ? TEXT("true") : TEXT("false"));
	J += FString::Printf(TEXT("\"total_capsules\":%d,\"capsule_bones\":[%s],"), TotalCapsules, *FString::Join(BoneNames, TEXT(",")));
	J += FString::Printf(TEXT("\"sim_verts\":%d,\"nan_verts\":%d,\"max_extent_cm\":%.2f,"), SimVerts, NanVerts, MaxExtentCm);
	J += FString::Printf(TEXT("\"centroid_comp_cm\":[%.2f,%.2f,%.2f],\"sim_physics\":%s"),
		Centroid.X, Centroid.Y, Centroid.Z, SkelComp->IsSimulatingPhysics() ? TEXT("true") : TEXT("false"));
	J += TEXT("}");
	return J;
}

bool UMurimClothingAuditLibrary::SetTemporaryWindSource(
	UObject* WorldContextObject,
	FRotator WindDirection,
	float Strength,
	float Speed)
{
	using namespace MurimClothStabilityInternal;
	if (AWindDirectionalSource* Existing = GTempWindActor.Get())
	{
		if (IsValid(Existing))
		{
			Existing->Destroy();
		}
		GTempWindActor.Reset();
	}
	if (Strength <= 0.0f)
	{
		return true;
	}
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World)
	{
		return false;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWindDirectionalSource* Wind = World->SpawnActor<AWindDirectionalSource>(FVector(0.0, 0.0, 150.0), WindDirection, SP);
	if (!Wind || !Wind->GetComponent())
	{
		return false;
	}
	UWindDirectionalSourceComponent* WC = Wind->GetComponent();
	WC->SetStrength(Strength);
	WC->SetSpeed(Speed);
	WC->SetMinimumGustAmount(0.8f);
	WC->SetMaximumGustAmount(1.6f);
	WC->MarkRenderStateDirty();
	GTempWindActor = Wind;
	return true;
}

AActor* UMurimClothingAuditLibrary::SpawnMutableTestNpc(
	UObject* WorldContextObject,
	UCustomizableObject* CustomizableObject,
	FVector Location,
	FRotator Rotation,
	float PhysiqueFat,
	float PhysiqueMuscle,
	FLinearColor DyePrimary,
	float DyeStrength,
	UAnimSequenceBase* OptionalAnim)
{
	using namespace MurimClothStabilityInternal;
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World || !CustomizableObject || !CustomizableObject->IsCompiled())
	{
		return nullptr;
	}

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASkeletalMeshActor* Npc = World->SpawnActor<ASkeletalMeshActor>(Location, Rotation, SP);
	if (!Npc || !Npc->GetSkeletalMeshComponent())
	{
		return nullptr;
	}
	USkeletalMeshComponent* SC = Npc->GetSkeletalMeshComponent();
	SC->SetMobility(EComponentMobility::Movable);

	UCustomizableSkeletalComponent* MutComp = NewObject<UCustomizableSkeletalComponent>(Npc, TEXT("Body_CSK"));
	Npc->AddInstanceComponent(MutComp);
	MutComp->AttachToComponent(SC, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	MutComp->RegisterComponent();
	MutComp->SetComponentName(FName(TEXT("Body")));

	UCustomizableObjectInstance* COI = CustomizableObject->CreateInstance();
	if (!COI)
	{
		Npc->Destroy();
		return nullptr;
	}
	COI->SetCurrentState(TEXT("Outfit"));
	if (CustomizableObject->ContainsParameter(TEXT("DyePrimaryRGB")))
	{
		COI->SetColorParameterSelectedOption(TEXT("DyePrimaryRGB"), DyePrimary);
	}
	if (CustomizableObject->ContainsParameter(TEXT("DyeStrength")))
	{
		COI->SetFloatParameterSelectedOption(TEXT("DyeStrength"), DyeStrength);
	}
	UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(COI, PhysiqueFat, PhysiqueMuscle, false);

	MutComp->SetCustomizableObjectInstance(COI);

	UMurimClothSyncComponent* SyncComp = NewObject<UMurimClothSyncComponent>(Npc, TEXT("MurimClothSyncComp"));
	SyncComp->BodyComponentName = NAME_None;
	SyncComp->MutableComponentName = NAME_None;
	Npc->AddInstanceComponent(SyncComp);
	SyncComp->RegisterComponent();

	MutComp->UpdateSkeletalMeshAsync(true);

	if (OptionalAnim)
	{
		SC->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SC->SetAnimation(OptionalAnim);
		SC->Play(true);
	}

	GTempMutableNpcs.Add(Npc);
	return Npc;
}

int32 UMurimClothingAuditLibrary::DestroyMutableTestNpcs(UObject* WorldContextObject)
{
	using namespace MurimClothStabilityInternal;
	int32 Destroyed = 0;
	for (TWeakObjectPtr<AActor>& WeakA : GTempMutableNpcs)
	{
		if (AActor* Act = WeakA.Get())
		{
			if (IsValid(Act))
			{
				Act->Destroy();
				++Destroyed;
			}
		}
	}
	GTempMutableNpcs.Reset();
	return Destroyed;
}

FString UMurimClothingAuditLibrary::MeasureNeckSeamGapMmJson(USkeletalMeshComponent* SkelComp)
{
	if (!SkelComp || !SkelComp->GetSkeletalMeshAsset())
	{
		return TEXT("{\"ok\":false,\"error\":\"null_skel_comp\"}");
	}
	USkeletalMesh* Mesh = SkelComp->GetSkeletalMeshAsset();
	FSkeletalMeshRenderData* RD = Mesh->GetResourceForRendering();
	if (!RD || RD->LODRenderData.IsEmpty())
	{
		return TEXT("{\"ok\":false,\"error\":\"no_render_data\"}");
	}
	const FSkeletalMeshLODRenderData& LOD0 = RD->LODRenderData[0];
	const FPositionVertexBuffer& PosVB = LOD0.StaticVertexBuffers.PositionVertexBuffer;
	const FSkinWeightVertexBuffer& SkinVB = LOD0.SkinWeightVertexBuffer;
	if (!PosVB.GetAllowCPUAccess() || PosVB.GetNumVertices() == 0)
	{
		return TEXT("{\"ok\":false,\"error\":\"no_cpu_access\"}");
	}

	// Build live component-space bone skinning matrices from current posed SkeletalMeshComponent
	const FReferenceSkeleton& RefSkel = Mesh->GetRefSkeleton();
	const int32 NumBones = RefSkel.GetNum();
	const TArray<FMatrix44f>& RefBasesInv = Mesh->GetRefBasesInvMatrix();
	const TArray<FTransform>& CompTransforms = SkelComp->GetComponentSpaceTransforms();
	if (CompTransforms.Num() < NumBones || RefBasesInv.Num() < NumBones)
	{
		return TEXT("{\"ok\":false,\"error\":\"bone_transforms_unavailable\"}");
	}
	TArray<FMatrix44f> SkinMats;
	SkinMats.SetNumUninitialized(NumBones);
	for (int32 b = 0; b < NumBones; ++b)
	{
		SkinMats[b] = RefBasesInv[b] * (FMatrix44f)CompTransforms[b].ToMatrixWithScale();
	}

	const int32 NeckIdx = RefSkel.FindBoneIndex(TEXT("neck_01"));
	const FVector NeckPosComp = (NeckIdx != INDEX_NONE) ? CompTransforms[NeckIdx].GetLocation() : FVector(0.0, 0.0, 150.0);
	const int32 MaxInf = FMath::Min<int32>((int32)SkinVB.GetMaxBoneInfluences(), MAX_TOTAL_INFLUENCES);

	auto EvalSkinnedPos = [&](const FSkelMeshRenderSection& Sec, uint32 GIdx) -> FVector3f
	{
		const FVector3f RestP = PosVB.VertexPosition(GIdx);
		const FSkinWeightInfo WI = SkinVB.GetVertexSkinWeights(GIdx);
		FVector3f OutP = FVector3f::ZeroVector;
		float SumW = 0.0f;
		for (int32 k = 0; k < MaxInf; ++k)
		{
			const uint16 RawW = WI.InfluenceWeights[k];
			if (RawW == 0) { continue; }
			const uint16 LocalB = WI.InfluenceBones[k];
			if (!Sec.BoneMap.IsValidIndex(LocalB)) { continue; }
			const int32 SkelB = (int32)Sec.BoneMap[LocalB];
			if (SkelB < 0 || SkelB >= NumBones) { continue; }
			const float W = (float)RawW / 65535.0f;
			OutP += SkinMats[SkelB].TransformPosition(RestP) * W;
			SumW += W;
		}
		return (SumW > 1e-4f) ? (OutP / SumW) : RestP;
	};

	// Collect exact OPEN BOUNDARY vertices of HeadSkin (edges shared by only 1 triangle in HeadSkin) near neck_01,
	// and all posed BodySkin vertices near neck_01 — guarantees exact seam-ring measurement & catches real seam tears!
	TArray<FVector3f> HeadSeamBoundary;
	TArray<FVector3f> BodyBand;
	const float BandRadCm = 13.0f;
	const FRawStaticIndexBuffer16or32Interface* IndexBuf = LOD0.MultiSizeIndexContainer.GetIndexBuffer();

	for (const FSkelMeshRenderSection& Sec : LOD0.RenderSections)
	{
		if (!Mesh->GetMaterials().IsValidIndex(Sec.MaterialIndex)) { continue; }
		UMaterialInterface* MI = Mesh->GetMaterials()[Sec.MaterialIndex].MaterialInterface;
		if (!MI) { continue; }
		FString MName = MI->GetName();
		for (UMaterialInstance* CurMI = Cast<UMaterialInstance>(MI); CurMI && CurMI->Parent; CurMI = Cast<UMaterialInstance>(CurMI->Parent))
		{
			MName += TEXT("|") + CurMI->Parent->GetName();
		}
		const bool bIsHead = MName.Contains(TEXT("HeadSkin"), ESearchCase::IgnoreCase);
		const bool bIsBody = MName.Contains(TEXT("BodySkin"), ESearchCase::IgnoreCase);
		if (!bIsHead && !bIsBody) { continue; }

		if (bIsBody)
		{
			for (uint32 i = 0; i < Sec.NumVertices; ++i)
			{
				const uint32 GIdx = Sec.BaseVertexIndex + i;
				if (GIdx >= PosVB.GetNumVertices()) { continue; }
				const FVector3f P = EvalSkinnedPos(Sec, GIdx);
				if (FVector::Dist((FVector)P, NeckPosComp) <= BandRadCm)
				{
					BodyBand.Add(P);
				}
			}
		}
		else if (bIsHead && IndexBuf)
		{
			// Weld coincident UV-split vertices in rest space (0.05mm grid) to find true geometric boundary edges
			TMap<FIntVector, uint32> PosWeld;
			TArray<uint32> VertToWeld;
			VertToWeld.SetNumUninitialized(Sec.NumVertices);
			for (uint32 i = 0; i < Sec.NumVertices; ++i)
			{
				const FVector3f RP = PosVB.VertexPosition(Sec.BaseVertexIndex + i);
				const FIntVector Key(FMath::RoundToInt(RP.X * 200.0f), FMath::RoundToInt(RP.Y * 200.0f), FMath::RoundToInt(RP.Z * 200.0f));
				uint32& WId = PosWeld.FindOrAdd(Key, MAX_uint32);
				if (WId == MAX_uint32) { WId = i; }
				VertToWeld[i] = WId;
			}
			TMap<uint64, int32> EdgeCnt;
			for (uint32 t = 0; t < Sec.NumTriangles; ++t)
			{
				const uint32 BaseI = Sec.BaseIndex + t * 3;
				const uint32 V[3] = {
					IndexBuf->Get(BaseI + 0) - Sec.BaseVertexIndex,
					IndexBuf->Get(BaseI + 1) - Sec.BaseVertexIndex,
					IndexBuf->Get(BaseI + 2) - Sec.BaseVertexIndex,
				};
				if (V[0] >= Sec.NumVertices || V[1] >= Sec.NumVertices || V[2] >= Sec.NumVertices) { continue; }
				for (int32 e = 0; e < 3; ++e)
				{
					const uint32 A = VertToWeld[V[e]];
					const uint32 B = VertToWeld[V[(e + 1) % 3]];
					if (A == B) { continue; }
					const uint64 EK = ((uint64)FMath::Min(A, B) << 32) | (uint64)FMath::Max(A, B);
					EdgeCnt.FindOrAdd(EK) += 1;
				}
			}
			TSet<uint32> BndWeldIds;
			for (const TPair<uint64, int32>& KV : EdgeCnt)
			{
				if (KV.Value == 1)
				{
					BndWeldIds.Add((uint32)(KV.Key >> 32));
					BndWeldIds.Add((uint32)(KV.Key & 0xFFFFFFFFu));
				}
			}
			for (uint32 LocalIdx : BndWeldIds)
			{
				const FVector3f P = EvalSkinnedPos(Sec, Sec.BaseVertexIndex + LocalIdx);
				// Exclude eye/mouth openings far above neck_01; capture full 360-deg HeadSkin/BodySkin neck seam loop!
				if (P.Z <= (float)NeckPosComp.Z + 10.0f && FVector::Dist((FVector)P, NeckPosComp) <= BandRadCm)
				{
					HeadSeamBoundary.Add(P);
				}
			}
		}
	}

	if (HeadSeamBoundary.IsEmpty() || BodyBand.IsEmpty())
	{
		return FString::Printf(TEXT("{\"ok\":false,\"head_seam_verts\":%d,\"body_band\":%d}"), HeadSeamBoundary.Num(), BodyBand.Num());
	}

	TArray<float> PairDistsMm;
	PairDistsMm.Reserve(HeadSeamBoundary.Num());
	for (const FVector3f& HP : HeadSeamBoundary)
	{
		float BestSq = 1e12f;
		for (const FVector3f& BP : BodyBand)
		{
			const float D2 = FVector3f::DistSquared(HP, BP);
			if (D2 < BestSq) { BestSq = D2; }
		}
		PairDistsMm.Add(FMath::Sqrt(BestSq) * 10.0f);
	}
	PairDistsMm.Sort();
	const int32 N = PairDistsMm.Num();
	const float MedMm = PairDistsMm[N / 2];
	const float P95Mm = PairDistsMm[FMath::Clamp((int32)(N * 0.95f), 0, N - 1)];
	const float MinMm = PairDistsMm[0];
	const bool bPassed = (MedMm <= 0.6f) && (P95Mm <= 1.5f) && (N >= 16);

	return FString::Printf(
		TEXT("{\"ok\":true,\"passed\":%s,\"paired_verts\":%d,\"min_gap_mm\":%.3f,\"median_gap_mm\":%.3f,\"p95_gap_mm\":%.3f,\"neck_comp_cm\":[%.1f,%.1f,%.1f]}"),
		bPassed ? TEXT("true") : TEXT("false"), N, MinMm, MedMm, P95Mm,
		NeckPosComp.X, NeckPosComp.Y, NeckPosComp.Z);
}

bool UMurimClothingAuditLibrary::StartFrameHitchProfiler()
{
	using namespace MurimClothStabilityInternal;
	if (GHitchProfilerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GHitchProfilerHandle);
		GHitchProfilerHandle.Reset();
	}
	GHitchFrameMs.Reset();
	GHitchFrameMs.Reserve(512);
	GHitchLastTickSec = FPlatformTime::Seconds();
	GHitchProfilerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([](float) -> bool
		{
			const double Now = FPlatformTime::Seconds();
			const float DtMs = (float)((Now - GHitchLastTickSec) * 1000.0);
			GHitchLastTickSec = Now;
			if (DtMs > 0.1f && DtMs < 5000.0f)
			{
				GHitchFrameMs.Add(DtMs);
			}
			return true;
		}),
		0.0f);
	return true;
}

FString UMurimClothingAuditLibrary::StopFrameHitchProfilerJson()
{
	using namespace MurimClothStabilityInternal;
	if (GHitchProfilerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GHitchProfilerHandle);
		GHitchProfilerHandle.Reset();
	}
	const int32 N = GHitchFrameMs.Num();
	if (N == 0)
	{
		return TEXT("{\"ok\":false,\"frames\":0}");
	}
	float Sum = 0.0f, MaxMs = 0.0f;
	int32 Gt33 = 0, Gt50 = 0;
	for (float V : GHitchFrameMs)
	{
		Sum += V;
		if (V > MaxMs) { MaxMs = V; }
		if (V > 33.3f) { ++Gt33; }
		if (V > 50.0f) { ++Gt50; }
	}
	TArray<float> Sorted = GHitchFrameMs;
	Sorted.Sort();
	const float MedMs = Sorted[N / 2];
	const float P95Ms = Sorted[FMath::Clamp((int32)(N * 0.95f), 0, N - 1)];
	return FString::Printf(
		TEXT("{\"ok\":true,\"frames\":%d,\"mean_ms\":%.2f,\"median_ms\":%.2f,\"p95_ms\":%.2f,\"max_frame_ms\":%.2f,\"hitch_gt33ms\":%d,\"hitch_gt50ms\":%d}"),
		N, Sum / (float)N, MedMs, P95Ms, MaxMs, Gt33, Gt50);
}
