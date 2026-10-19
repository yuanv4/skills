using UnrealBuildTool;

public class BlueprintInspect : ModuleRules
{
    public BlueprintInspect(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
        PrivateDependencyModuleNames.AddRange(new string[] {
            "UnrealEd", "BlueprintGraph", "UMG", "UMGEditor", "Json", "JsonUtilities"
        });
    }
}
