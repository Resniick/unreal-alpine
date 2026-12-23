using UnrealBuildTool;

public class Alpine : ModuleRules
{
	public Alpine(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput" });
		PrivateDependencyModuleNames.AddRange(new[] { "ProceduralMeshComponent", "Slate", "SlateCore", "RenderCore", "RHI" });
	}
}
