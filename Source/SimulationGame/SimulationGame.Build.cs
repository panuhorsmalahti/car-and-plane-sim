using UnrealBuildTool;
using System.IO;

public class SimulationGame : ModuleRules
{
    public SimulationGame(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        string Root = Path.GetFullPath(Path.Combine(ModuleDirectory, "../.."));
        PublicIncludePaths.Add(Path.Combine(Root, "Tools/Flight"));
        PublicAdditionalLibraries.Add(Path.Combine(Root, "Intermediate/BridgeBuild/Release/SimFlight.lib"));
        PrivateDependencyModuleNames.AddRange(new[] { "RenderCore", "RHI", "Slate", "ImageWrapper" });
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "PhysicsCore", "InputCore", "EnhancedInput",
            "ChaosVehicles", "ChaosVehiclesCore", "Chaos", "ProceduralMeshComponent", "AudioExtensions", "SlateCore"
        });
        // Speech for the tower.
        if (Target.Platform == UnrealTargetPlatform.Win64) PublicSystemLibraries.Add("sapi.lib");
        // VehicleMeshes.cpp builds static meshes.
        PrivateDependencyModuleNames.AddRange(new[] { "MeshDescription", "StaticMeshDescription" });
        if (Target.bBuildEditor) PrivateDependencyModuleNames.AddRange(new[] { "UnrealEd", "GeometryCore" });
    }
}
