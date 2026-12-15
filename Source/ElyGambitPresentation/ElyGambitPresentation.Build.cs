using UnrealBuildTool;

public class ElyGambitPresentation : ModuleRules
{
	public ElyGambitPresentation(ReadOnlyTargetRules Target) : base(Target)
	{
		bUseUnity = false;
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore", "ElyGambitGameplay", "GameplayTags", "GameplayAbilities", "Niagara" });
		PrivateDependencyModuleNames.AddRange(new[] { "AudioMixer", "LevelSequence", "MovieScene", "MediaAssets", "KawaiiPhysics", "CinematicCamera" });
	}
}
