using UnrealBuildTool;
// Graphics settings on Unreal's scalability, chosen by hardware at the first start. The lowest module: it also holds the registry template every module registers with.
// Design: docs/unreal/modules/Settings.md. One file, one responsibility; registrants are found by Build/make_registries.py.
public class CyberlaneSettings : ModuleRules {
  public CyberlaneSettings(ReadOnlyTargetRules Target) : base(Target) {
    PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
    CppStandard = CppStandardVersion.Cpp20;
    // Every file is compiled alone: no helper or using-directive of one file reaches another.
    bUseUnity = false;
    // The toolchain already fails on warnings (-Werror); shadowed variables and undefined identifiers in #if are raised to errors too. Implicit
    // double-to-float conversions stay allowed: Unreal's vectors are double and half its setters take float.
    CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Error;
    CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Error;
    PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "CyberlaneNative" });
    // The adapter, its driver and ray tracing support (RHI); whether ray tracing is on for this run (RenderCore); the
    // monitors where the graphics interface lists no modes (ApplicationCore).
    PrivateDependencyModuleNames.AddRange(new string[] { "RHI", "RenderCore", "ApplicationCore", "Slate", "SlateCore" });
    // The display's rate comes from the engine's own SDL. Only in one linked program is it the same SDL: in the editor's
    // separate libraries this module would get a second one that knows no window.
    bool bReadsDisplayRate = Target.IsInPlatformGroup(UnrealPlatformGroup.Linux) && Target.LinkType == TargetLinkType.Monolithic;
    PrivateDefinitions.Add("CYBERLANE_READS_DISPLAY_RATE=" + (bReadsDisplayRate ? "1" : "0"));
    if (bReadsDisplayRate) AddEngineThirdPartyPrivateStaticDependencies(Target, "SDL3");
  }
}
