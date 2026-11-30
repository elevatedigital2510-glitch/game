using UnrealBuildTool;
using System.Collections.Generic;

// Build target for the packaged game (the .exe players run).
public class SteelCrownTarget : TargetRules
{
	public SteelCrownTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("SteelCrown");
	}
}
