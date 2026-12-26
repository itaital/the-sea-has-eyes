using UnrealBuildTool;

public class TheSeaHasEyesTarget : TargetRules
{
	public TheSeaHasEyesTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("TheSeaHasEyes");
	}
}
