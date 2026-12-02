using UnrealBuildTool;

public class SabarmatiPrototype : ModuleRules
{
    public SabarmatiPrototype(ReadOnlyTargetRules Target) : base(Target)
    {
        if (Target.Platform == UnrealTargetPlatform.Mac) PublicFrameworks.Add("Foundation");
        if (Target.bBuildEditor) PrivateDependencyModuleNames.AddRange(new[] {
            "AssetRegistry", "MeshDescription", "StaticMeshDescription", "SkeletalMeshDescription",
            "UnrealEd", "Kismet", "BlueprintGraph", "KismetCompiler"
        });
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "AIModule"
        });
        PrivateDependencyModuleNames.AddRange(new[] {
            "Slate", "SlateCore", "ProceduralMeshComponent", "RenderCore", "RHI", "Json",
            "MoviePlayer", "MediaAssets", "ImageWriteQueue", "ImageWrapper",
            "LevelSequence", "MovieScene", "MovieSceneTracks", "ChaosVehicles",
            "AnimGraphRuntime", "AnimationCore",
            "HairStrandsCore", "ChaosClothAssetEngine", "ChaosOutfitAssetEngine"
        });
    }
}
