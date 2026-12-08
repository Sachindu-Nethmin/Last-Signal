using UnrealBuildTool;

public class Out_of_Range : ModuleRules
{
	public Out_of_Range(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput",
			"AIModule", "NavigationSystem", "UMG", "Slate", "SlateCore",
			"Niagara", "LevelSequence", "MovieScene", "Landscape", "AnimationCore", "MoviePlayer", "RHI", "RenderCore", "AudioMixer"
		});

		if (Target.bBuildEditor)
		{
			// Landscape editing helpers used by the Python level-build scripts.
			PrivateDependencyModuleNames.AddRange(new string[] { "Foliage", "UnrealEd" });
		}
	}
}
