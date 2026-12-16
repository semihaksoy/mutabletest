// Studio LookDev LOD preview switcher (Auto / LOD0..LOD3), live Tri/DC telemetry, and Teeth visibility toggle.
#include "UI/MurimLobbyWebUI_Internal.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"

namespace MurimStudioLodInternal
{
	static bool IsTeethMaterialSlot(const USkeletalMeshComponent* Comp, const USkeletalMesh* Mesh, uint16 MaterialIndex)
	{
		if (Mesh)
		{
			const TArray<FSkeletalMaterial>& Mats = Mesh->GetMaterials();
			if (Mats.IsValidIndex(MaterialIndex))
			{
				if (Mats[MaterialIndex].MaterialSlotName.ToString().Contains(TEXT("Teeth"), ESearchCase::IgnoreCase))
				{
					return true;
				}
				if (Mats[MaterialIndex].MaterialInterface &&
					Mats[MaterialIndex].MaterialInterface->GetName().Contains(TEXT("Teeth"), ESearchCase::IgnoreCase))
				{
					return true;
				}
			}
		}
		if (Comp)
		{
			if (UMaterialInterface* LiveMat = Comp->GetMaterial(MaterialIndex))
			{
				if (LiveMat->GetName().Contains(TEXT("Teeth"), ESearchCase::IgnoreCase))
				{
					return true;
				}
			}
		}
		return false;
	}

	static void ApplyIsometricLodScreenSizes(USkeletalMesh* Mesh, USkeletalMeshComponent* Comp)
	{
		if (!Mesh)
		{
			return;
		}
		static constexpr float IsoScreenSizes[4] = { 1.0f, 0.48f, 0.22f, 0.10f };
		const int32 NumLods = Mesh->GetLODNum();
		bool bChanged = false;
		for (int32 LodIdx = 0; LodIdx < NumLods; ++LodIdx)
		{
			if (FSkeletalMeshLODInfo* LodInfo = Mesh->GetLODInfo(LodIdx))
			{
				const float TargetSS = (LodIdx < 4) ? IsoScreenSizes[LodIdx] : 0.06f;
				if (!FMath::IsNearlyEqual(LodInfo->ScreenSize.Default, TargetSS, 0.001f))
				{
					LodInfo->ScreenSize.Default = TargetSS;
					bChanged = true;
				}
				if (!FMath::IsNearlyEqual(LodInfo->LODHysteresis, 0.02f, 0.001f))
				{
					LodInfo->LODHysteresis = 0.02f;
					bChanged = true;
				}
			}
		}
		if (Comp && Comp->bSyncAttachParentLOD)
		{
			Comp->bSyncAttachParentLOD = false;
			bChanged = true;
		}
		if (bChanged && Comp)
		{
			Comp->MarkRenderStateDirty();
		}
	}

	static void ComputeLiveLodMetrics(
		USkeletalMeshComponent* Body,
		int32 ForcedLodMode,
		int32& OutLodCount,
		int32& OutActiveLod,
		int32& OutTris,
		int32& OutVerts,
		int32& OutDrawCalls,
		bool& OutHasTeeth)
	{
		OutLodCount = 0;
		OutActiveLod = 0;
		OutTris = 0;
		OutVerts = 0;
		OutDrawCalls = 0;
		OutHasTeeth = false;
		if (!Body)
		{
			return;
		}
		const USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset();
		const FSkeletalMeshRenderData* RD = Mesh ? Mesh->GetResourceForRendering() : nullptr;
		if (!RD || RD->LODRenderData.Num() <= 0)
		{
			return;
		}
		OutLodCount = RD->LODRenderData.Num();
		OutActiveLod = (ForcedLodMode >= 0)
			? FMath::Clamp(ForcedLodMode, 0, OutLodCount - 1)
			: FMath::Clamp(Body->GetPredictedLODLevel(), 0, OutLodCount - 1);

		const FSkeletalMeshLODRenderData& LodData = RD->LODRenderData[OutActiveLod];
		OutVerts = static_cast<int32>(LodData.GetNumVertices());
		for (int32 SecIdx = 0; SecIdx < LodData.RenderSections.Num(); ++SecIdx)
		{
			const FSkelMeshRenderSection& Sec = LodData.RenderSections[SecIdx];
			if (Sec.bDisabled || Sec.NumTriangles == 0)
			{
				continue;
			}
			if (IsTeethMaterialSlot(Body, Mesh, Sec.MaterialIndex))
			{
				OutHasTeeth = true;
			}
			if (!Body->IsMaterialSectionShown(Sec.MaterialIndex, OutActiveLod))
			{
				continue;
			}
			OutTris += static_cast<int32>(Sec.NumTriangles);
			OutDrawCalls += 1;
		}
	}

	static void ApplyForcedLodToActor(AActor* CharActor, int32 LodMode)
	{
		if (!CharActor)
		{
			return;
		}
		TArray<USkeletalMeshComponent*> Comps;
		CharActor->GetComponents<USkeletalMeshComponent>(Comps);
		for (USkeletalMeshComponent* Comp : Comps)
		{
			if (!Comp)
			{
				continue;
			}
			int32 UeForced = 0; // 0 = Auto in UE SetForcedLOD
			if (LodMode >= 0)
			{
				int32 MaxLodIdx = 0;
				if (const USkeletalMesh* Mesh = Comp->GetSkeletalMeshAsset())
				{
					if (const FSkeletalMeshRenderData* RD = Mesh->GetResourceForRendering())
					{
						MaxLodIdx = FMath::Max(0, RD->LODRenderData.Num() - 1);
					}
				}
				UeForced = FMath::Clamp(LodMode, 0, MaxLodIdx) + 1;
			}
			Comp->SetForcedLOD(UeForced);
			Comp->MarkRenderStateDirty();
		}
	}

	static void ApplyTeethToggleToComp(USkeletalMeshComponent* Body, bool bVisible)
	{
		if (!Body)
		{
			return;
		}
		const USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset();
		const FSkeletalMeshRenderData* RD = Mesh ? Mesh->GetResourceForRendering() : nullptr;
		if (!RD)
		{
			return;
		}
		for (int32 LodIdx = 0; LodIdx < RD->LODRenderData.Num(); ++LodIdx)
		{
			const FSkeletalMeshLODRenderData& LodData = RD->LODRenderData[LodIdx];
			for (int32 SecIdx = 0; SecIdx < LodData.RenderSections.Num(); ++SecIdx)
			{
				const FSkelMeshRenderSection& Sec = LodData.RenderSections[SecIdx];
				if (IsTeethMaterialSlot(Body, Mesh, Sec.MaterialIndex))
				{
					Body->ShowMaterialSection(Sec.MaterialIndex, SecIdx, bVisible, LodIdx);
				}
			}
		}
	}
}

void UMurimLobbyWebUISubsystem::ApplyForcedLod(int32 LodMode)
{
	ForcedLodMode = FMath::Clamp(LodMode, -1, 3);
	MurimStudioLodInternal::ApplyForcedLodToActor(ResolveCharacterActor(), ForcedLodMode);
	if (USkeletalMeshComponent* Body = ResolveBodyMeshComponent())
	{
		LastObservedLodMesh = Body->GetSkeletalMeshAsset();
	}
}

void UMurimLobbyWebUISubsystem::ApplyTeethVisibility(bool bVisible)
{
	bTeethVisible = bVisible;
	USkeletalMeshComponent* Body = ResolveBodyMeshComponent();
	MurimStudioLodInternal::ApplyTeethToggleToComp(Body, bTeethVisible);
	if (Body)
	{
		LastObservedLodMesh = Body->GetSkeletalMeshAsset();
	}
}

void UMurimLobbyWebUISubsystem::EnsureStudioLodAndTeethIntact()
{
	USkeletalMeshComponent* Body = ResolveBodyMeshComponent();
	USkeletalMesh* CurMesh = Body ? Body->GetSkeletalMeshAsset() : nullptr;
	if (!CurMesh)
	{
		return;
	}
	if (LastObservedLodMesh.Get() != CurMesh)
	{
		LastObservedLodMesh = CurMesh;
		MurimStudioLodInternal::ApplyIsometricLodScreenSizes(CurMesh, Body);
		if (ForcedLodMode >= 0)
		{
			MurimStudioLodInternal::ApplyForcedLodToActor(ResolveCharacterActor(), ForcedLodMode);
		}
		if (!bTeethVisible)
		{
			MurimStudioLodInternal::ApplyTeethToggleToComp(Body, false);
		}
		LastObservedActiveLod = -1;
		LastObservedLodDistM = -1.0f;
		BroadcastJsEvent(TEXT("window.onMurimLodMeshUpdated && window.onMurimLodMeshUpdated();"));
		return;
	}

	int32 LodCount = 0, ActiveLod = 0, ActiveTris = 0, ActiveVerts = 0, ActiveDC = 0;
	bool bHasTeeth = false;
	MurimStudioLodInternal::ComputeLiveLodMetrics(
		Body, ForcedLodMode, LodCount, ActiveLod, ActiveTris, ActiveVerts, ActiveDC, bHasTeeth);
	const float DistM = FMath::RoundToFloat(CurrentCamDistCm / 10.0f) * 0.1f;

	if (ActiveLod != LastObservedActiveLod || FMath::Abs(DistM - LastObservedLodDistM) >= 0.2f)
	{
		LastObservedActiveLod = ActiveLod;
		LastObservedLodDistM = DistM;
		BroadcastJsEvent(FString::Printf(
			TEXT("window.onMurimLodTelemetry && window.onMurimLodTelemetry(%d,%d,%d,%.1f,%s);"),
			ActiveLod, ActiveTris, ActiveDC, DistM, bHasTeeth ? TEXT("true") : TEXT("false")));
	}
}

void UMurimLobbyWebUISubsystem::AppendLodTelemetryToJson(TSharedRef<FJsonObject> StudioObj)
{
	int32 LodCount = 0;
	int32 ActiveLod = 0;
	int32 ActiveTris = 0;
	int32 ActiveVerts = 0;
	int32 ActiveDrawCalls = 0;
	bool bHasTeethSection = false;

	if (USkeletalMeshComponent* Body = ResolveBodyMeshComponent())
	{
		MurimStudioLodInternal::ApplyIsometricLodScreenSizes(Body->GetSkeletalMeshAsset(), Body);
		MurimStudioLodInternal::ComputeLiveLodMetrics(
			Body, ForcedLodMode, LodCount, ActiveLod, ActiveTris, ActiveVerts, ActiveDrawCalls, bHasTeethSection);
	}

	StudioObj->SetNumberField(TEXT("forcedLod"), ForcedLodMode);
	StudioObj->SetNumberField(TEXT("activeLod"), ActiveLod);
	StudioObj->SetNumberField(TEXT("lodCount"), LodCount);
	StudioObj->SetNumberField(TEXT("activeTris"), ActiveTris);
	StudioObj->SetNumberField(TEXT("activeVerts"), ActiveVerts);
	StudioObj->SetNumberField(TEXT("activeDrawCalls"), ActiveDrawCalls);
	StudioObj->SetNumberField(TEXT("camDistM"), FMath::RoundToFloat(CurrentCamDistCm / 10.0f) * 0.1f);
	StudioObj->SetBoolField(TEXT("teethVisible"), bTeethVisible);
	StudioObj->SetBoolField(TEXT("hasTeethSection"), bHasTeethSection);
}

FString UMurimLobbyUIBridge::SetForcedLod(int32 LodMode)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	OwnerSubsystem->ApplyForcedLod(LodMode);
	return GetStudioStatusJson();
}

FString UMurimLobbyUIBridge::SetTeethVisible(bool bVisible)
{
	if (!OwnerSubsystem)
	{
		return TEXT("{\"ok\":false}");
	}
	OwnerSubsystem->ApplyTeethVisibility(bVisible);
	return GetStudioStatusJson();
}
