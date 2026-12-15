using UnrealBuildTool;

public class ElyGambitGameplay : ModuleRules
{
	public ElyGambitGameplay(ReadOnlyTargetRules Target) : base(Target)
	{
		bUseUnity = false;
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore", "GameplayAbilities", "GameplayTags", "GameplayTasks", "InputCore", "EnhancedInput" });
		PrivateDependencyModuleNames.AddRange(new[] { "AIModule", "DeveloperSettings", "AssetRegistry" });
	}
}
