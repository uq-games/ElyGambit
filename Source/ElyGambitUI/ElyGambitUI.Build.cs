using UnrealBuildTool;

public class ElyGambitUI : ModuleRules
{
	public ElyGambitUI(ReadOnlyTargetRules Target) : base(Target)
	{
		bUseUnity = false;
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore", "ElyGambitGameplay", "UMG", "CommonUI", "ModelViewViewModel", "GameplayTags", "FieldNotification", "SlateCore", "InputCore" });
		PrivateDependencyModuleNames.AddRange(new[] { "Slate", "CommonInput", "EnhancedInput", "GameplayAbilities", "GameplayTasks" });
	}
}
