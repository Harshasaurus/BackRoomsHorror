using UnrealBuildTool;
using System.Collections.Generic;

public class BackroomsTarget : TargetRules
{
	public BackroomsTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_4;
		ExtraModuleNames.Add("MyProject2");
	}
}
