// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class ElyGambitTarget : TargetRules
{
	public ElyGambitTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new[] { "ElyGambitCore", "ElyGambitGameplay", "ElyGambitPresentation", "ElyGambitUI", "ElyGambit" });
	}
}
