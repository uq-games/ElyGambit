using UnrealBuildTool;

public class ElyGambitPresentation : ModuleRules
{
	public ElyGambitPresentation(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore", "ElyGambitGameplay" });
		PrivateDependencyModuleNames.AddRange(new[] { "Niagara", "AudioMixer", "LevelSequence", "MovieScene", "MediaAssets", "KawaiiPhysics" });
	}
}
