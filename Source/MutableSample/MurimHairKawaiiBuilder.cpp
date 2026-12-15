// Copyright MurimSim. All Rights Reserved.
// Builds /Game/MurimSim/Characters/Base/ABP_MurimHair_KawaiiPostProcess with 6 canonical KawaiiPhysics chains.

#include "MurimMutableTestLibrary.h"

#if WITH_EDITOR
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Animation/Skeleton.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_LinkedInputPose.h"
#include "AnimGraphNode_LocalToComponentSpace.h"
#include "AnimGraphNode_ComponentToLocalSpace.h"
#include "AnimGraphNode_KawaiiPhysics.h"
#include "AnimationGraph.h"
#include "AssetToolsModule.h"
#include "Factories/AnimBlueprintFactory.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace MurimHairKawaiiInternal
{
	static UEdGraphPin* FindPinByDir(UEdGraphNode* Node, EEdGraphPinDirection Dir, const TCHAR* NameFilter = nullptr)
	{
		if (!Node) { return nullptr; }
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (!Pin || Pin->Direction != Dir) { continue; }
			if (!NameFilter || Pin->PinName.ToString().Equals(NameFilter, ESearchCase::IgnoreCase))
			{
				return Pin;
			}
		}
		if (NameFilter)
		{
			for (UEdGraphPin* Pin : Node->Pins)
			{
				if (Pin && Pin->Direction == Dir) { return Pin; }
			}
		}
		return nullptr;
	}
}

UAnimBlueprint* UMurimMutableTestLibrary::BuildMurimHairKawaiiPostProcessBP(
	const FString& PackagePath,
	const FString& AssetName,
	USkeleton* TargetSkeleton,
	int32 LodThreshold)
{
	if (!TargetSkeleton || PackagePath.IsEmpty() || AssetName.IsEmpty())
	{
		return nullptr;
	}

	const FString FullPath = PackagePath / AssetName;
	UAnimBlueprint* AnimBP = LoadObject<UAnimBlueprint>(nullptr, *FullPath);
	if (!AnimBP)
	{
		FAssetToolsModule& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools");
		UAnimBlueprintFactory* Factory = NewObject<UAnimBlueprintFactory>();
		Factory->TargetSkeleton = TargetSkeleton;
		Factory->ParentClass = UAnimInstance::StaticClass();
		AnimBP = Cast<UAnimBlueprint>(AssetTools.Get().CreateAsset(AssetName, PackagePath, UAnimBlueprint::StaticClass(), Factory));
	}
	if (!AnimBP)
	{
		return nullptr;
	}

	AnimBP->TargetSkeleton = TargetSkeleton;

	UAnimationGraph* AnimGraph = nullptr;
	for (UEdGraph* G : AnimBP->FunctionGraphs)
	{
		if (UAnimationGraph* AG = Cast<UAnimationGraph>(G))
		{
			AnimGraph = AG;
			break;
		}
	}
	if (!AnimGraph)
	{
		return nullptr;
	}

	UAnimGraphNode_Root* RootNode = nullptr;
	TArray<UEdGraphNode*> ToRemove;
	for (UEdGraphNode* N : AnimGraph->Nodes)
	{
		if (UAnimGraphNode_Root* R = Cast<UAnimGraphNode_Root>(N))
		{
			RootNode = R;
		}
		else if (N)
		{
			ToRemove.Add(N);
		}
	}
	for (UEdGraphNode* N : ToRemove)
	{
		AnimGraph->RemoveNode(N);
	}
	if (!RootNode)
	{
		return nullptr;
	}
	for (UEdGraphPin* Pin : RootNode->Pins)
	{
		if (Pin) { Pin->BreakAllPinLinks(); }
	}

	// InputPose -> LocalToComponentSpace -> 6x KawaiiPhysics -> ComponentToLocalSpace -> OutputPose
	FGraphNodeCreator<UAnimGraphNode_LinkedInputPose> InputCreator(*AnimGraph);
	UAnimGraphNode_LinkedInputPose* InputNode = InputCreator.CreateNode();
	InputNode->Node.Name = FAnimNode_LinkedInputPose::DefaultInputPoseName;
	InputNode->NodePosX = -760;
	InputNode->NodePosY = 0;
	InputCreator.Finalize();

	FGraphNodeCreator<UAnimGraphNode_LocalToComponentSpace> L2CCreator(*AnimGraph);
	UAnimGraphNode_LocalToComponentSpace* L2CNode = L2CCreator.CreateNode();
	L2CNode->NodePosX = -520;
	L2CNode->NodePosY = 0;
	L2CCreator.Finalize();

	struct FKawaiiHairChainSpec
	{
		const TCHAR* RootBone;
		float DummyBoneLen;
		float Damping;
		float Stiffness;
		float WorldDampLoc;
		float WorldDampRot;
		float Radius;
		float LimitAngle;
		float WindScale;
		bool bIsBeard;
	};
	static const FKawaiiHairChainSpec HairChains[] = {
		{ TEXT("hair_tail_01"),   5.0f, 0.14f, 0.06f, 0.72f, 0.65f, 2.5f, 42.0f, 0.65f, false },
		{ TEXT("hair_back_l_01"), 5.0f, 0.16f, 0.07f, 0.75f, 0.68f, 2.5f, 38.0f, 0.60f, false },
		{ TEXT("hair_back_r_01"), 5.0f, 0.16f, 0.07f, 0.75f, 0.68f, 2.5f, 38.0f, 0.60f, false },
		{ TEXT("hair_bang_l_01"), 4.0f, 0.20f, 0.12f, 0.80f, 0.75f, 2.0f, 26.0f, 0.45f, false },
		{ TEXT("hair_bang_r_01"), 4.0f, 0.20f, 0.12f, 0.80f, 0.75f, 2.0f, 26.0f, 0.45f, false },
		{ TEXT("hair_beard_01"),  3.5f, 0.24f, 0.16f, 0.82f, 0.78f, 2.0f, 22.0f, 0.40f, true  },
	};

	auto AddSphereLimit = [](FAnimNode_KawaiiPhysics& N, const TCHAR* BoneName, const FVector& Offset, float Radius)
	{
		FSphericalLimit Lim;
		Lim.DrivingBone = FBoneReference(FName(BoneName));
		Lim.OffsetLocation = Offset;
		Lim.Radius = Radius;
		Lim.LimitType = ESphericalLimitType::Outer;
		N.SphericalLimits.Add(Lim);
	};

	auto AddCapsuleLimit = [](FAnimNode_KawaiiPhysics& N, const TCHAR* BoneName, const FVector& Offset, const FRotator& Rot, float Radius, float Length)
	{
		FCapsuleLimit Lim;
		Lim.DrivingBone = FBoneReference(FName(BoneName));
		Lim.OffsetLocation = Offset;
		Lim.OffsetRotation = Rot;
		Lim.Radius = Radius;
		Lim.Length = Length;
		N.CapsuleLimits.Add(Lim);
	};

	const FReferenceSkeleton& RefSkel = TargetSkeleton->GetReferenceSkeleton();
	UEdGraphNode* LastCSNode = L2CNode;
	int32 NextX = -260;

	using namespace MurimHairKawaiiInternal;

	for (const FKawaiiHairChainSpec& Spec : HairChains)
	{
		if (RefSkel.FindBoneIndex(FName(Spec.RootBone)) == INDEX_NONE)
		{
			continue;
		}

		FGraphNodeCreator<UAnimGraphNode_KawaiiPhysics> KpCreator(*AnimGraph);
		UAnimGraphNode_KawaiiPhysics* KpNode = KpCreator.CreateNode();
		KpNode->NodePosX = NextX;
		KpNode->NodePosY = 0;
		NextX += 280;

		FAnimNode_KawaiiPhysics& N = KpNode->Node;
		N.LODThreshold = FMath::Max(0, LodThreshold);
		N.RootBone = FBoneReference(FName(Spec.RootBone));
		N.DummyBoneLength = Spec.DummyBoneLen;
		N.BoneForwardAxis = EBoneForwardAxis::Y_Negative;
		N.SimulationSpace = EKawaiiPhysicsSimulationSpace::ComponentSpace;
		N.TeleportDistanceThreshold = 150.0f;
		N.TeleportRotationThreshold = 90.0f;
		N.ResetBoneTransformWhenBoneNotFound = false;

		N.PhysicsSettings.Damping = Spec.Damping;
		N.PhysicsSettings.Stiffness = Spec.Stiffness;
		N.PhysicsSettings.WorldDampingLocation = Spec.WorldDampLoc;
		N.PhysicsSettings.WorldDampingRotation = Spec.WorldDampRot;
		N.PhysicsSettings.Radius = Spec.Radius;
		N.PhysicsSettings.LimitAngleMode = EKawaiiPhysicsLimitAngleMode::Cone;
		N.PhysicsSettings.LimitAngle = Spec.LimitAngle;

		N.Gravity = FVector(0.0f, 0.0f, -980.0f);
		N.bUseWorldSpaceGravity = true;
		N.bEnableWind = true;
		N.WindScale = Spec.WindScale;

		N.SphericalLimits.Reset();
		N.CapsuleLimits.Reset();
		if (Spec.bIsBeard)
		{
			AddCapsuleLimit(N, TEXT("neck_02"), FVector(0.0f, 0.5f, 0.0f), FRotator(0.0f, 0.0f, 90.0f), 6.2f, 10.0f);
			AddCapsuleLimit(N, TEXT("spine_05"), FVector(6.0f, 2.0f, 0.0f), FRotator::ZeroRotator, 11.2f, 14.0f);
		}
		else
		{
			AddSphereLimit(N, TEXT("head"), FVector(6.6f, -1.3f, 0.0f), 9.5f);
			AddSphereLimit(N, TEXT("head"), FVector(0.1f, 4.2f, 0.0f), 7.4f);
			AddCapsuleLimit(N, TEXT("neck_02"), FVector(0.0f, 0.0f, 0.0f), FRotator(0.0f, 0.0f, 90.0f), 5.8f, 10.0f);
			AddCapsuleLimit(N, TEXT("spine_05"), FVector(6.0f, 0.0f, 0.0f), FRotator::ZeroRotator, 11.5f, 14.0f);
			AddCapsuleLimit(N, TEXT("clavicle_l"), FVector(9.5f, 0.0f, 0.0f), FRotator(0.0f, 0.0f, 90.0f), 7.2f, 12.0f);
			AddCapsuleLimit(N, TEXT("clavicle_r"), FVector(9.5f, 0.0f, 0.0f), FRotator(0.0f, 0.0f, 90.0f), 7.2f, 12.0f);
		}

		KpCreator.Finalize();

		if (UEdGraphPin* POut = FindPinByDir(LastCSNode, EGPD_Output))
		{
			if (UEdGraphPin* PIn = FindPinByDir(KpNode, EGPD_Input, TEXT("ComponentPose")))
			{
				POut->MakeLinkTo(PIn);
			}
		}
		LastCSNode = KpNode;
	}

	FGraphNodeCreator<UAnimGraphNode_ComponentToLocalSpace> C2LCreator(*AnimGraph);
	UAnimGraphNode_ComponentToLocalSpace* C2LNode = C2LCreator.CreateNode();
	C2LNode->NodePosX = NextX;
	C2LNode->NodePosY = 0;
	C2LCreator.Finalize();

	if (UEdGraphPin* POut = FindPinByDir(InputNode, EGPD_Output))
	{
		if (UEdGraphPin* PIn = FindPinByDir(L2CNode, EGPD_Input, TEXT("LocalPose")))
		{
			POut->MakeLinkTo(PIn);
		}
	}
	if (UEdGraphPin* POut = FindPinByDir(LastCSNode, EGPD_Output))
	{
		if (UEdGraphPin* PIn = FindPinByDir(C2LNode, EGPD_Input, TEXT("ComponentPose")))
		{
			POut->MakeLinkTo(PIn);
		}
	}
	if (UEdGraphPin* POut = FindPinByDir(C2LNode, EGPD_Output))
	{
		if (UEdGraphPin* PIn = FindPinByDir(RootNode, EGPD_Input))
		{
			POut->MakeLinkTo(PIn);
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(AnimBP);
	FKismetEditorUtilities::CompileBlueprint(AnimBP, EBlueprintCompileOptions::SkipGarbageCollection);

	UPackage* Pkg = AnimBP->GetOutermost();
	Pkg->MarkPackageDirty();
	const FString FileName = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	UPackage::SavePackage(Pkg, AnimBP, *FileName, SaveArgs);

	return AnimBP;
}
#endif
