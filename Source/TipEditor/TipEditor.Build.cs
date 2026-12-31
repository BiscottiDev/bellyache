using UnrealBuildTool;

public class TipEditor : ModuleRules
{
	public TipEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bUseUnity = false;
		PublicIncludePaths.Add(ModuleDirectory);

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "UnrealEd", "AssetTools", "AssetRegistry", "AudioEditor",
			"MeshDescription", "StaticMeshDescription", "SkeletalMeshDescription", "AnimationCore", "SkeletalMeshUtilitiesCommon",
			"MaterialEditor", "Json", "RenderCore", "RHI", "Slate", "SlateCore", "Tip"
		});
	}
}
