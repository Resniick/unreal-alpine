using UnrealBuildTool;

public class AlpineEditorTarget : TargetRules
{
	public AlpineEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("Alpine");
		ExtraModuleNames.Add("AlpineEditor");
	}
}
