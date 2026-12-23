using UnrealBuildTool;

public class ElyGambitPresentation : ModuleRules
{
	public ElyGambitPresentation(ReadOnlyTargetRules Target) : base(Target)
	{
		bUseUnity = false;
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			// The opt-in frame recorder resolves the actual D3D12 device on hybrid notebooks.
			PrivateDependencyModuleNames.Add("D3D12RHI");
			PublicSystemLibraries.Add("dxgi.lib");
		}
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore", "ElyGambitGameplay", "GameplayTags", "GameplayAbilities", "Niagara" });
		PrivateDependencyModuleNames.AddRange(new[] { "AudioMixer", "LevelSequence", "MovieScene", "MediaAssets", "KawaiiPhysics", "CinematicCamera", "RHI" });
	}
}
