using UnrealBuildTool;

public class Out_of_RangeEditorTarget : TargetRules
{
	public Out_of_RangeEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("Out_of_Range");
	}
}
