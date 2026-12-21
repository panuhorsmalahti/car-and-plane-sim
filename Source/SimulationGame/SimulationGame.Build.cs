using UnrealBuildTool;

public class SimulationGame : ModuleRules
{
    public SimulationGame(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "PhysicsCore", "InputCore", "EnhancedInput",
            "ChaosVehicles", "ProceduralMeshComponent", "AudioExtensions"
        });
    }
}
