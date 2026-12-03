// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class GridInventorySystem : ModuleRules
{
	public GridInventorySystem(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput",
            "HTTP",
            "Json",
            "JsonUtilities",
            "GameplayTags",
            "OnlineSubsystem"
        });

		PrivateDependencyModuleNames.AddRange(new string[] {  });

        // Uncomment if you are using Slate UI
        // PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

        // Uncomment if you are using online features
        // PrivateDependencyModuleNames.Add("OnlineSubsystem");

        PublicIncludePaths.AddRange(new string[] { "GridInventorySystem" });

        // To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
    }
}
