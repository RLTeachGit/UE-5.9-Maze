using UnrealBuildTool;

public class MazeGenerator : ModuleRules
{
	public MazeGenerator(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UMG",
			"EnhancedInput"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json",
			"InputCore",
			"Slate",
			"SlateCore",
			"AssetRegistry"
		});
	}
}
