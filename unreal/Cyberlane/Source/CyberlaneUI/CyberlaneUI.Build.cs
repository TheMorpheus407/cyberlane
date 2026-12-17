using UnrealBuildTool;
// HUD, shop, build orders, menus, loading screen in Slate (C++), no widget assets.
// Design: docs/unreal/modules/UI.md. One file, one responsibility; registrants are found by Build/make_registries.py.
public class CyberlaneUI : ModuleRules {
  public CyberlaneUI(ReadOnlyTargetRules Target) : base(Target) {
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
    PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "CyberlaneNative", "Slate", "SlateCore", "CyberlaneSettings" });
    // Keys (FKey, EKeys): the widgets of Common read the keyboard and the mouse.
    PrivateDependencyModuleNames.Add("InputCore");
    // Build orders are passed on through the clipboard (ApplicationCore) and the platform's file dialogs
    // (DesktopPlatform: its headers only, the module is loaded when it is there; Shop/OrderShare.cpp has the fallback).
    PrivateDependencyModuleNames.Add("ApplicationCore");
    PrivateIncludePathModuleNames.Add("DesktopPlatform");
    DynamicallyLoadedModuleNames.Add("DesktopPlatform");
  }
}
