using UnrealBuildTool;

// Tells Unreal which engine modules our game code depends on.
public class SteelCrown : ModuleRules
{
	public SteelCrown(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Lets us write #include "Combat/CombatComponent.h" from anywhere in the module.
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",   // modern input system (keyboard + gamepad)
			"PhysicsCore",     // ragdolls, rope physics
			"AIModule",        // behavior trees (Part 5)
			"GameplayTasks",
			"NavigationSystem",
			"UMG",             // UI widgets (Part 8)
			"Slate",
			"SlateCore"
		});
	}
}
