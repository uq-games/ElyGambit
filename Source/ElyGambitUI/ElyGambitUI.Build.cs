using UnrealBuildTool;

public class ElyGambitUI : ModuleRules
{
	public ElyGambitUI(ReadOnlyTargetRules Target) : base(Target)
	{
		bUseUnity = false;
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore", "ElyGambitGameplay", "UMG", "CommonUI", "ModelViewViewModel" });
		PrivateDependencyModuleNames.AddRange(new[] { "Slate", "SlateCore", "CommonInput" });
	}
}
