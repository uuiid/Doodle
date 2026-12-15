using UnrealBuildTool;

public class DoodleGeomCacheFix : ModuleRules
{
	public DoodleGeomCacheFix(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		bEnableExceptions = true;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"AssetRegistry",
			"AssetTools",
			"EditorWidgets",
			"PropertyEditor",
			"InputCore",
			"Slate",
			"SlateCore",
			"EditorStyle",
			"ToolMenus",
			"WorkspaceMenuStructure",
			"LevelSequence",
			"MovieScene",
			"AnimationCore",
			"SkeletalMeshUtilitiesCommon",
			"SkeletalMeshDescription",
			"MeshDescription",
			"GeometryCache",
			"AlembicLibrary",
			"AlembicImporter",
			"AlembicLib",
			"Imath",
		});
	}
}
