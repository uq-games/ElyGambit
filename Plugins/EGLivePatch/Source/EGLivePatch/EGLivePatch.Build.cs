using UnrealBuildTool;

public class EGLivePatch : ModuleRules
{
	public EGLivePatch(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore" });
		PrivateDependencyModuleNames.AddRange(new[] { "HTTP", "Json", "JsonUtilities" });
	}
}
