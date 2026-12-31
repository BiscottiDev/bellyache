using UnrealBuildTool;

public class BellyacheEditorTarget : TargetRules
{
	public BellyacheEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Tip", "TipEditor" });
	}
}