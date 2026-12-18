// Copyright MurimSim. Native UE 5.9 C++ Automation Tests for 3D Clothing, Chaos Cloth & Capsule QA.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "MurimClothingAuditLibrary.h"
#include "MurimMutableTestLibrary.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MuCO/CustomizableObject.h"
#include "MuCO/CustomizableObjectInstance.h"
#include "MuCO/CustomizableSkeletalComponent.h"

static TAutoConsoleVariable<FString> CVarMurimAutomationTestOutfit(
	TEXT("murim.AutomationTestOutfit"),
	TEXT("CrimsonAssassin"),
	TEXT("Target outfit option name for MurimSim.Character.Clothing3DAudit.FullMatrix."));

namespace MurimAutomationInternal
{
	struct FMurimAuditScenario
	{
		FString Id;
		FString TorsoOpt;
		FString LegsOpt;
		float PhysiqueFat = 0.5f;    // [0.0 .. 1.0] (0.0=Skinny, 0.5=Normal Base, 1.0=Fat)
		float PhysiqueMuscle = 0.0f; // [0.0 .. 1.0]
		FString AnimAssetPath; // empty = A-Pose
		float StartTimeSec = 0.0f;
		float SimDurationSec = 0.65f;
		EMurimAnimationTier Tier = EMurimAnimationTier::Tier1_Core;
	};

	static bool FindLiveCharacterComponents(
		UWorld* PIEWorld,
		AActor*& OutCharActor,
		USkeletalMeshComponent*& OutBodyComp,
		UCustomizableSkeletalComponent*& OutMutComp)
	{
		OutCharActor = nullptr;
		OutBodyComp = nullptr;
		OutMutComp = nullptr;
		if (!PIEWorld)
		{
			return false;
		}
		for (TActorIterator<AActor> It(PIEWorld); It; ++It)
		{
			AActor* A = *It;
			if (!A || !A->GetClass()->GetName().Contains(TEXT("CharacterActor")))
			{
				continue;
			}
			USkeletalMeshComponent* BodyComp = nullptr;
			TArray<USkeletalMeshComponent*> Skels;
			A->GetComponents<USkeletalMeshComponent>(Skels);
			for (USkeletalMeshComponent* C : Skels)
			{
				if (C && C->GetName() == TEXT("Body"))
				{
					BodyComp = C;
					break;
				}
			}
			UCustomizableSkeletalComponent* MutComp = A->FindComponentByClass<UCustomizableSkeletalComponent>();
			if (BodyComp && MutComp)
			{
				OutCharActor = A;
				OutBodyComp = BodyComp;
				OutMutComp = MutComp;
				return true;
			}
		}
		return false;
	}

	static void SetSlotOptionSafe(UCustomizableObjectInstance* COI, const FString& ParamName, const FString& DesiredOpt)
	{
		if (!COI) { return; }
		const UCustomizableObject* CO = COI->GetCustomizableObject();
		if (CO && CO->ContainsParameter(ParamName))
		{
			const int32 N = CO->GetEnumParameterNumValues(ParamName);
			for (int32 i = 0; i < N; ++i)
			{
				if (CO->GetEnumParameterValue(ParamName, i).Equals(DesiredOpt, ESearchCase::IgnoreCase))
				{
					COI->SetEnumParameterSelectedOption(ParamName, CO->GetEnumParameterValue(ParamName, i));
					return;
				}
			}
			COI->SetEnumParameterSelectedOption(ParamName, TEXT("None"));
		}
	}

	static void ApplyScenarioOutfitAndMorphs(
		UWorld* PIEWorld,
		UCustomizableSkeletalComponent* MutComp,
		const FMurimAuditScenario& Scen,
		const FString& OutfitName)
	{
		if (!MutComp)
		{
			return;
		}
		if (PIEWorld)
		{
			if (APlayerController* PC = PIEWorld->GetFirstPlayerController())
			{
				PC->ConsoleCommand(TEXT("p.ClothPhysics 1"), false);
				PC->ConsoleCommand(TEXT("murim.ClothCapsulesEnabled 1"), false);
				PC->ConsoleCommand(TEXT("murim.ClothBackstopEnabled 1"), false);
			}
		}
		if (UCustomizableObjectInstance* COI = MutComp->GetCustomizableObjectInstance())
		{
			const FString HeadOpt = Scen.TorsoOpt.Equals(TEXT("None"), ESearchCase::IgnoreCase) ? TEXT("None") : OutfitName;
			SetSlotOptionSafe(COI, TEXT("Outfit_Head"), HeadOpt);
			SetSlotOptionSafe(COI, TEXT("Outfit_Torso"), Scen.TorsoOpt);
			SetSlotOptionSafe(COI, TEXT("Outfit_Hands"), OutfitName);
			SetSlotOptionSafe(COI, TEXT("Outfit_Legs"), Scen.LegsOpt);
			SetSlotOptionSafe(COI, TEXT("Outfit_Feet"), OutfitName);
			COI->SetEnumParameterSelectedOption(TEXT("ClothingReshape"), TEXT("On"));

			UMurimMutableTestLibrary::SetMurimPhysiqueOnInstance(COI, Scen.PhysiqueFat, Scen.PhysiqueMuscle, true);
		}
	}

	class FMurimFullMatrixLatentCommand : public IAutomationLatentCommand
	{
	public:
		FMurimFullMatrixLatentCommand(FAutomationTestBase* InTest, const FString& InOutfitName)
			: Test(InTest)
			, TargetOutfit(InOutfitName.IsEmpty() ? TEXT("CrimsonAssassin") : InOutfitName)
		{
			const FString Idle      = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_StandIdle.AS_GASP_StandIdle");
			const FString Walk      = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Walk.AS_GASP_Walk");
			const FString Run       = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Run.AS_GASP_Run");
			const FString Sprint    = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Sprint.AS_GASP_Sprint");
			const FString Crouch    = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_CrouchWalk.AS_GASP_CrouchWalk");
			const FString Turn180   = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Turn180.AS_GASP_Turn180");
			const FString Hurdle    = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Hurdle.AS_GASP_Hurdle");
			const FString JumpRoll  = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_JumpRoll.AS_GASP_JumpRoll");
			const FString Katana    = TEXT("/Game/MurimSim/Animations/AS_Katana_Combo.AS_Katana_Combo");
			const FString SitBench  = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_SitBench.AS_GASP_SitBench");
			const FString Slide     = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_Slide.AS_GASP_Slide");
			const FString ClimbHigh = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_ClimbHigh.AS_GASP_ClimbHigh");
			const FString GetUp     = TEXT("/Game/MurimSim/Animations/GASP/AS_GASP_GetUp.AS_GASP_GetUp");

			constexpr EMurimAnimationTier T1 = EMurimAnimationTier::Tier1_Core;
			constexpr EMurimAnimationTier T2 = EMurimAnimationTier::Tier2_Dynamic;
			constexpr EMurimAnimationTier T3 = EMurimAnimationTier::Tier3_Acrobatic;
			const FString& O = TargetOutfit;
			const FString NoneOpt = TEXT("None");

			Scenarios = {
				// Tier 1: Core & 5 Locked 2-Stat Physique Corners (PhysiqueFat in [0..1], 0.5 = Normal Base)
				{ TEXT("01_APOSE_NEUTRAL"),     O,       O,       0.5f, 0.0f, TEXT(""),  0.00f, 0.40f, T1 },
				{ TEXT("02_IDLE_NEUTRAL"),      O,       O,       0.5f, 0.0f, Idle,      0.20f, 0.50f, T1 },
				{ TEXT("03_BARE_LEGS_WALK"),    O,       NoneOpt, 0.5f, 0.0f, Walk,      0.40f, 0.65f, T1 },
				{ TEXT("04_FULL_NEUTRAL_WALK"), O,       O,       0.5f, 0.0f, Walk,      0.40f, 0.65f, T1 },
				{ TEXT("05_FULL_LEAN_WALK"),    O,       O,       0.0f, 0.0f, Walk,      0.40f, 0.65f, T1 },
				{ TEXT("06_FULL_HEROIC_WALK"),  O,       O,       0.5f, 1.0f, Walk,      0.40f, 0.65f, T1 },
				{ TEXT("07_FULL_FAT_WALK"),     O,       O,       1.0f, 0.0f, Walk,      0.40f, 0.65f, T1 },
				{ TEXT("08_FULL_BULKY_WALK"),   O,       O,       1.0f, 1.0f, Walk,      0.40f, 0.65f, T1 },
				{ TEXT("09_FULL_RUN"),          O,       O,       0.5f, 0.0f, Run,       0.15f, 0.65f, T1 },
				{ TEXT("10_FULL_TURN180"),      O,       O,       0.5f, 0.0f, Turn180,   0.10f, 0.65f, T1 },
				{ TEXT("11_FULL_SITBENCH"),     O,       O,       0.5f, 0.0f, SitBench,  0.50f, 0.65f, T1 },
				// Tier 2: Dynamic Combat / Parkour / ROM
				{ TEXT("12_BARE_LEGS_RUN"),     O,       NoneOpt, 0.5f, 0.0f, Run,       0.15f, 0.65f, T2 },
				{ TEXT("13_FULL_SPRINT"),       O,       O,       0.5f, 1.0f, Sprint,    0.10f, 0.65f, T2 },
				{ TEXT("14_FULL_CROUCHWALK"),   O,       O,       0.5f, 0.0f, Crouch,    0.20f, 0.65f, T2 },
				{ TEXT("15_FULL_KATANA_COMBO"), O,       O,       0.5f, 1.0f, Katana,    0.35f, 0.70f, T2 },
				{ TEXT("16_FULL_SLIDE_SPLIT"),  O,       O,       0.5f, 0.0f, Slide,     0.30f, 0.65f, T2 },
				{ TEXT("17_FULL_CLIMB_HIGH"),   O,       O,       0.5f, 1.0f, ClimbHigh, 0.40f, 0.70f, T2 },
				{ TEXT("18_SHIRTLESS_RUN"),     NoneOpt, O,       0.5f, 1.0f, Run,       0.15f, 0.65f, T2 },
				// Tier 3: Extreme Acrobatics
				{ TEXT("19_FULL_HURDLE"),       O,       O,       0.5f, 0.0f, Hurdle,    0.30f, 0.70f, T3 },
				{ TEXT("20_FULL_JUMPROLL"),     O,       O,       0.5f, 0.0f, JumpRoll,  0.40f, 0.70f, T3 },
				{ TEXT("21_FULL_GROUND_GETUP"), O,       O,       0.5f, 0.0f, GetUp,     0.80f, 0.70f, T3 }
			};
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();

			if (Phase == EPhase::EnsurePIE)
			{
				if (GEditor && GEditor->PlayWorld)
				{
					AActor* CharA = nullptr;
					USkeletalMeshComponent* BodyC = nullptr;
					UCustomizableSkeletalComponent* MutC = nullptr;
					if (FindLiveCharacterComponents(GEditor->PlayWorld, CharA, BodyC, MutC))
					{
						Phase = EPhase::StartScenario;
						return false;
					}
					if (Now - PhaseStartTime > 15.0)
					{
						Test->AddError(TEXT("PIE is running but CharacterActor/Body/CustomizableSkeletalComponent was not found."));
						return true;
					}
					return false;
				}
				if (!bRequestedPIE && GEditor)
				{
					bRequestedPIE = true;
					PhaseStartTime = Now;
					UWorld* EditorWorld = GEditor->GetEditorWorldContext().World();
					if (!EditorWorld || !EditorWorld->GetMapName().Contains(TEXT("Lvl_MurimLobby")))
					{
						FEditorFileUtils::LoadMap(TEXT("/Game/MurimSim/Maps/Lvl_MurimLobby"), false, true);
					}
					FRequestPlaySessionParams PlayParams;
					GEditor->RequestPlaySession(PlayParams);
				}
				if (Now - PhaseStartTime > 20.0)
				{
					Test->AddError(TEXT("Timed out waiting for PIE to start on Lvl_MurimLobby."));
					return true;
				}
				return false;
			}

			UWorld* PIEWorld = GEditor ? GEditor->PlayWorld : nullptr;
			AActor* CharA = nullptr;
			USkeletalMeshComponent* BodyC = nullptr;
			UCustomizableSkeletalComponent* MutC = nullptr;
			if (!FindLiveCharacterComponents(PIEWorld, CharA, BodyC, MutC))
			{
				Test->AddError(TEXT("Lost live PIE CharacterActor during matrix test."));
				return true;
			}

			if (Phase == EPhase::StartScenario)
			{
				if (ScenarioIdx >= Scenarios.Num())
				{
					// Save combined JSON summary
					const FString OutPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MurimQA"), TEXT("FullMatrix3DAudit.json"));
					IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutPath), true);
					FString Combined = TEXT("{\n  \"scenarios\": [\n");
					for (int32 i = 0; i < ScenarioJsonEntries.Num(); ++i)
					{
						Combined += ScenarioJsonEntries[i];
						Combined += (i + 1 < ScenarioJsonEntries.Num()) ? TEXT(",\n") : TEXT("\n");
					}
					Combined += TEXT("  ]\n}\n");
					FFileHelper::SaveStringToFile(Combined, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
					Test->AddInfo(FString::Printf(TEXT("Saved native C++ 3D Clothing Audit matrix report to: %s"), *OutPath));
					return true;
				}

				const FMurimAuditScenario& Scen = Scenarios[ScenarioIdx];
				UMurimClothingAuditLibrary::ClearAuditDebugMarkers(PIEWorld);
				ApplyScenarioOutfitAndMorphs(PIEWorld, MutC, Scen, TargetOutfit);
				PhaseStartTime = Now;
				Phase = EPhase::WaitMutable;
				return false;
			}

			if (Phase == EPhase::WaitMutable)
			{
				if (Now - PhaseStartTime < 1.35)
				{
					return false;
				}
				// Ensure cloth assets & capsules are synced to reshaped Mutable mesh
				UMurimMutableTestLibrary::SyncClothToReshapedMutableMesh(BodyC);

				const FMurimAuditScenario& Scen = Scenarios[ScenarioIdx];
				BodyC->SetAnimationMode(EAnimationMode::AnimationSingleNode);
				if (Scen.AnimAssetPath.IsEmpty())
				{
					BodyC->Stop();
					BodyC->SetAnimation(nullptr);
					BodyC->ForceClothNextUpdateTeleportAndReset();
				}
				else
				{
					UAnimSequence* AnimSeq = LoadObject<UAnimSequence>(nullptr, *Scen.AnimAssetPath);
					if (AnimSeq)
					{
						BodyC->SetAnimation(AnimSeq);
						BodyC->SetPosition(Scen.StartTimeSec, false);
						BodyC->Play(true);
					}
					else
					{
						Test->AddWarning(FString::Printf(TEXT("Scenario %s: Failed to load anim %s"), *Scen.Id, *Scen.AnimAssetPath));
					}
				}
				PhaseStartTime = Now;
				Phase = EPhase::WaitSimAndAudit;
				return false;
			}

			if (Phase == EPhase::WaitSimAndAudit)
			{
				const FMurimAuditScenario& Scen = Scenarios[ScenarioIdx];
				if (Now - PhaseStartTime < (double)Scen.SimDurationSec)
				{
					return false;
				}
				BodyC->Stop();

				const FString PerScenPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MurimQA"), Scen.Id + TEXT(".json"));
				const FMurimClothing3DAuditReport Rep = UMurimClothingAuditLibrary::AuditLiveSkeletalMesh3D(
					BodyC, 3.0f, 8, true, 1.5f, PerScenPath, Scen.Tier);

				const FString Header = FString::Printf(TEXT("[%s] %s"), *Scen.Id, *Rep.SummaryText);
				if (Rep.Severity == EMurimAuditSeverity::Fail)
				{
					Test->AddError(Header);
				}
				else if (Rep.Severity == EMurimAuditSeverity::Warn)
				{
					Test->AddWarning(Header);
				}
				else
				{
					Test->AddInfo(Header);
				}

				ScenarioJsonEntries.Add(FString::Printf(TEXT("    {\"id\": \"%s\", \"report\": %s}"), *Scen.Id, *Rep.JsonReport));

				++ScenarioIdx;
				Phase = EPhase::StartScenario;
				return false;
			}

			return true;
		}

	private:
		enum class EPhase : uint8
		{
			EnsurePIE,
			StartScenario,
			WaitMutable,
			WaitSimAndAudit
		};

		FAutomationTestBase* Test = nullptr;
		FString TargetOutfit;
		TArray<FMurimAuditScenario> Scenarios;
		TArray<FString> ScenarioJsonEntries;
		int32 ScenarioIdx = 0;
		EPhase Phase = EPhase::EnsurePIE;
		bool bRequestedPIE = false;
		double PhaseStartTime = 0.0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMurimClothingCurrentPIEAuditTest,
	"MurimSim.Character.Clothing3DAudit.CurrentPIE",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMurimClothingCurrentPIEAuditTest::RunTest(const FString& Parameters)
{
	UWorld* PIEWorld = GEditor ? GEditor->PlayWorld : nullptr;
	if (!PIEWorld)
	{
		AddError(TEXT("No active PIE session found. Start PIE on Lvl_MurimLobby (or run MurimSim.Character.Clothing3DAudit.FullMatrix)."));
		return false;
	}

	AActor* CharA = nullptr;
	USkeletalMeshComponent* BodyC = nullptr;
	UCustomizableSkeletalComponent* MutC = nullptr;
	if (!MurimAutomationInternal::FindLiveCharacterComponents(PIEWorld, CharA, BodyC, MutC))
	{
		AddError(TEXT("CharacterActor / Body SkeletalMeshComponent not found in PIE."));
		return false;
	}

	const FString OutPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("MurimQA"), TEXT("CurrentPIE3DAudit.json"));
	const FMurimClothing3DAuditReport Rep = UMurimClothingAuditLibrary::AuditLiveSkeletalMesh3D(
		BodyC, 3.0f, 8, true, 8.0f, OutPath);

	if (Rep.bOverallPassed)
	{
		AddInfo(Rep.SummaryText);
	}
	else
	{
		AddError(Rep.SummaryText);
	}
	return Rep.bOverallPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMurimClothingFullMatrixAuditTest,
	"MurimSim.Character.Clothing3DAudit.FullMatrix",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMurimClothingFullMatrixAuditTest::RunTest(const FString& Parameters)
{
	const FString Outfit = Parameters.IsEmpty() ? CVarMurimAutomationTestOutfit.GetValueOnGameThread() : Parameters;
	ADD_LATENT_AUTOMATION_COMMAND(MurimAutomationInternal::FMurimFullMatrixLatentCommand(this, Outfit));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
