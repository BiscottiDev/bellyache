using UnrealBuildTool;

public class BellyacheTarget : TargetRules
{
	public BellyacheTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Tip");
		bAllowEnginePluginsEnabledByDefault = false;
		EnablePlugins.AddRange(new string[] { "XInputDevice", "WindowsDeviceProfileSelector", "ACLPlugin", "OnlineSubsystemSteam", "SteamShared", "SteamSockets" });
	}
}