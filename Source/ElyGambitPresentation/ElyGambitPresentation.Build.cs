using UnrealBuildTool;

public class ElyGambitPresentation : ModuleRules
{
	public ElyGambitPresentation(ReadOnlyTargetRules Target) : base(Target)
	{
		bUseUnity = false;
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore", "ElyGambitGameplay", "GameplayTags" });
		PrivateDependencyModuleNames.AddRange(new[] { "Niagara", "AudioMixer", "LevelSequence", "MovieScene", "MediaAssets", "KawaiiPhysics", "GameplayAbilities", "CinematicCamera" });
	}
}
