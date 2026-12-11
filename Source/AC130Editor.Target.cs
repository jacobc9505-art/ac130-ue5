using UnrealBuildTool;
using System.Collections.Generic;

public class AC130EditorTarget : TargetRules
{
	public AC130EditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("AC130");
	}
}