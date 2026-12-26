using UnrealBuildTool;

public class TheSeaHasEyesEditorTarget : TargetRules
{
	public TheSeaHasEyesEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("TheSeaHasEyes");
	}
}
