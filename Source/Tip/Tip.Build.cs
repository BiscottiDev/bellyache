using UnrealBuildTool;

public class Tip : ModuleRules
{
	public Tip(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bUseUnity = false;
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "NetCore",
			"Slate", "SlateCore", "ApplicationCore", "RHI", "RenderCore", "Renderer",
			"Json", "AudioMixer", "EngineSettings", "AssetRegistry", "Sockets",
			"ProceduralMeshComponent"
		});
	}
}