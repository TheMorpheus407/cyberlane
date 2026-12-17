using UnrealBuildTool;
public class CyberlaneTarget : TargetRules {
  public CyberlaneTarget(TargetInfo Target) : base(Target) {
    Type = TargetType.Game; DefaultBuildSettings = BuildSettingsVersion.Latest;
    IncludeOrderVersion = EngineIncludeOrderVersion.Latest; ExtraModuleNames.AddRange(new string[] { "CyberlaneSettings", "CyberlaneWorld", "CyberlaneFigures", "CyberlaneFx", "CyberlaneAudio", "CyberlaneUI", "CyberlaneGame" });
  }
}
