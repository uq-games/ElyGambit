// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class ElyGambitEditorTarget : TargetRules
{
	public ElyGambitEditorTarget( TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new[] { "ElyGambitCore", "ElyGambitGameplay", "ElyGambitPresentation", "ElyGambitUI", "ElyGambit" });
		ExtraModuleNames.Add("ElyGambitEditor");
	}
}
