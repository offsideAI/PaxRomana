using UnrealBuildTool;

public class PaxRomanaEditorTarget : TargetRules
{
	public PaxRomanaEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PaxRomana");
	}
}
