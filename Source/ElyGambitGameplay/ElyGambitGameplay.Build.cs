using UnrealBuildTool;

public class ElyGambitGameplay : ModuleRules
{
	public ElyGambitGameplay(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore", "GameplayAbilities", "GameplayTags", "GameplayTasks" });
		PrivateDependencyModuleNames.AddRange(new[] { "AIModule", "EnhancedInput" });
	}
}
