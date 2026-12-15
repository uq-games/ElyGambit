using UnrealBuildTool;

public class ElyGambitEditor : ModuleRules
{
    public ElyGambitEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        bUseUnity = false;
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[]
        {
            "Core", "CoreUObject", "Engine", "UnrealEd", "AssetRegistry", "DataValidation",
            "ElyGambitCore", "ElyGambitGameplay", "ElyGambitPresentation", "ElyGambitUI",
            "GameplayTags", "GameplayAbilities", "GameplayTasks", "EnhancedInput", "InputCore", "Slate", "SlateCore", "Niagara", "UMG", "CommonUI", "CommonInput", "ModelViewViewModel", "FieldNotification", "UMGEditor"
        });
    }
}
