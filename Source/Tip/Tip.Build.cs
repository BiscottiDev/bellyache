using System.IO;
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
			"ProceduralMeshComponent", "OnlineSubsystem"
		});
		AddEngineThirdPartyPrivateStaticDependencies(Target, "Steamworks");
		// Steam asks for a number next to the program. 480 is the one Valve gives everybody for trying things out
		if (Target.Type == TargetType.Game) RuntimeDependencies.Add("$(TargetOutputDir)/steam_appid.txt", Path.Combine(ModuleDirectory, "../../Build/steam_appid.txt"), StagedFileType.NonUFS);
	}
}