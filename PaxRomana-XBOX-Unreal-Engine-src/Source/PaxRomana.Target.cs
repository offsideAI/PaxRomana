using UnrealBuildTool;

public class PaxRomanaTarget : TargetRules
{
	public PaxRomanaTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PaxRomana");
	}
}
