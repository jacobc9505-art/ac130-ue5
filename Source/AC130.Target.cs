using UnrealBuildTool;
using System.Collections.Generic;

public class AC130Target : TargetRules
{
	public AC130Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("AC130");
	}
}