using UnrealBuildTool;
// Figures: delivered model, skeleton, clips, sockets, attack timing; units and structures.
// Design: docs/unreal/modules/Figures.md. One file, one responsibility; registrants are found by Build/make_registries.py.
public class CyberlaneFigures : ModuleRules {
  public CyberlaneFigures(ReadOnlyTargetRules Target) : base(Target) {
    PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
    // Every file is built on its own, without a unity build.
    bUseUnity = false;
    CppStandard = CppStandardVersion.Cpp20;
    // Every file is compiled alone: no helper or using-directive of one file reaches another.
    bUseUnity = false;
    // The toolchain already fails on warnings (-Werror); shadowed variables and undefined identifiers in #if are raised to errors too. Implicit
    // double-to-float conversions stay allowed: Unreal's vectors are double and half its setters take float.
    CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Error;
    CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Error;
    PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "CyberlaneNative", "Json", "CyberlaneSettings", "CyberlaneWorld" });
  }
}
