using UnrealBuildTool;

public class MazeGeneratorEditor : ModuleRules
{
	public MazeGeneratorEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"Slate",
			"SlateCore",
			"UnrealEd",
			"LevelEditor",
			"ToolMenus",
			"DesktopPlatform",
			"ContentBrowser",
			"PropertyEditor",
			"AssetTools",
			"MazeGenerator"
		});
	}
}
