using UnrealBuildTool;

// One module. Sim/ is the game itself in plain C++ (no engine headers: it is also compiled and tested on its own,
// see Tests/run.sh). The files beside it are the Unreal layer: they draw what the game core describes, play its
// sound and feed it input.
public class PaxRomana : ModuleRules
{
	public PaxRomana(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "ApplicationCore", "RenderCore", "RHI" });
		PrivateIncludePaths.Add(ModuleDirectory);
	}
}
