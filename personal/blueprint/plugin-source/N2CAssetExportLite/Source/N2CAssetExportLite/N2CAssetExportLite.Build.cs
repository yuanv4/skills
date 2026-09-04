using UnrealBuildTool;

public class N2CAssetExportLite : ModuleRules
{
    public N2CAssetExportLite(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "Core",
                "CoreUObject",
                "Engine",
            }
        );
        PrivateDependencyModuleNames.AddRange(
            new string[]
            {
                "UnrealEd",
                "AssetRegistry",
                "BlueprintGraph",
                "Json",
                "UMG",
                "UMGEditor",
            }
        );
    }
}
