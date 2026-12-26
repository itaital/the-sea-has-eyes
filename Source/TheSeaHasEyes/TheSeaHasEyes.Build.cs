using UnrealBuildTool;

public class TheSeaHasEyes : ModuleRules
{
	public TheSeaHasEyes(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Sim/ (portable simulation) and Game/ (Unreal presentation) are included
		// relative to the module root.
		PrivateIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore" });
	}
}
