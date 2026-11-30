using UnrealBuildTool;
using System.Collections.Generic;

// Build target used when you open the project in the Unreal Editor.
public class SteelCrownEditorTarget : TargetRules
{
	public SteelCrownEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("SteelCrown");
	}
}
