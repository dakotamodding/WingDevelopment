using UnrealBuildTool;

public class WingDevelopment : ModuleRules
{
    public WingDevelopment(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;

        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "AkAudio", "WwiseSoundEngine", "FactoryGame", "SML", "DummyHeaders",
            "InputCore", "EnhancedInput", "GameplayTags", "GameplayTasks", "AIModule",
            "NetCore", "PhysicsCore", "DeveloperSettings", "UMG", "SlateCore", "Slate",
            "CinematicCamera", "AnimGraphRuntime", "Foliage", "GeometryCollectionEngine"
        });
        if (Target.bBuildEditor)
            PrivateDependencyModuleNames.AddRange(new[] { "AssetRegistry", "WwiseResourceLoader", "WwiseResourceCooker", "UnrealEd", "BlueprintGraph", "KismetCompiler", "AnimGraph", "UMGEditor" });
    }
}
