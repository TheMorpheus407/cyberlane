using UnrealBuildTool;
public class CyberlaneEditorTarget : TargetRules {
  public CyberlaneEditorTarget(TargetInfo Target) : base(Target) {
    Type = TargetType.Editor; DefaultBuildSettings = BuildSettingsVersion.Latest;
    IncludeOrderVersion = EngineIncludeOrderVersion.Latest; ExtraModuleNames.AddRange(new string[] { "CyberlaneSettings", "CyberlaneWorld", "CyberlaneFigures", "CyberlaneFx", "CyberlaneAudio", "CyberlaneUI", "CyberlaneGame" });
  }
}
