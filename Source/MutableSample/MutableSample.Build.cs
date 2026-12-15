// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class MutableSample : ModuleRules
{
	public MutableSample(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateIncludePaths.Add(ModuleDirectory);
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore" });

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"CustomizableObject",
			"AnimationSharing",
			"RenderCore",
			"ClothingSystemRuntimeInterface",
			"ClothingSystemRuntimeCommon",
			"Chaos",
			"ChaosCore",
			"ChaosCloth",
			"Slate",
			"SlateCore",
			"UMG",
			"WebBrowser",
			"WebBrowserWidget",
			"Json",
			"JsonUtilities",
			"KawaiiPhysics"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"UnrealEd",
				"CustomizableObjectEditor",
				"AssetRegistry",
				"LevelEditor",
				"ImageWrapper",
				"ClothingSystemEditorInterface",
				"ClothingSystemEditor",
				"KawaiiPhysicsEd",
				"AnimGraph",
				"AnimGraphRuntime",
				"BlueprintGraph",
				"KismetCompiler"
			});
		}

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
