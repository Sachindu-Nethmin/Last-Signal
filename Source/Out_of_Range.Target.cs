using UnrealBuildTool;

public class Out_of_RangeTarget : TargetRules
{
	public Out_of_RangeTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Out_of_Range");
	}
}
