using UnrealBuildTool;

public class EGLivePatch : ModuleRules
{
	public EGLivePatch(ReadOnlyTargetRules Target) : base(Target)
	{
		bUseUnity = false;
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "ElyGambitCore" });
		PrivateDependencyModuleNames.AddRange(new[] { "HTTP", "Json" });
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PrivateDependencyModuleNames.Add("OpenSSL");
			PublicSystemLibraries.Add("bcrypt.lib");
		}
		RuntimeDependencies.Add("$(PluginDir)/Resources/Ed25519/base.json", StagedFileType.UFS);
		RuntimeDependencies.Add("$(PluginDir)/Resources/Ed25519/manifest.pub", StagedFileType.UFS);
	}
}
