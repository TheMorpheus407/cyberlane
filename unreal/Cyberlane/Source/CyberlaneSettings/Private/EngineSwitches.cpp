// The engine's side of the graphics settings (EngineSwitches.h).
#include "EngineSwitches.h"

#include "CyberlaneSettingsLog.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Scalability.h"
#include "UnrealEngine.h"
#include "Widgets/SWindow.h"

namespace EngineSwitches {
namespace {
IConsoleVariable* Find(const TCHAR* Name) {
  IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
  if (!Variable) {
    static TSet<FString> Reported;
    bool bAlready = false;
    Reported.Add(Name, &bAlready);
    if (!bAlready) UE_LOG(LogCyberlaneSettings, Warning, TEXT("The engine has no console variable %s; that part of a setting is not applied."), Name);
  }
  return Variable;
}

/** The same group on both sets of levels, through the engine's own setters (they clamp to the group's levels). */
void PutGroup(Scalability::FQualityLevels& Levels, EGroup Group, int32 Level) {
  switch (Group) {
    case EGroup::Texture: Levels.SetTextureQuality(Level); break;
    case EGroup::Shadow: Levels.SetShadowQuality(Level); break;
    case EGroup::GlobalIllumination: Levels.SetGlobalIlluminationQuality(Level); break;
    case EGroup::Reflection: Levels.SetReflectionQuality(Level); break;
    case EGroup::Effects: Levels.SetEffectsQuality(Level); break;
  }
}
}  // namespace

FName ResolutionSetting() {
  static const FName Id(TEXT("display.resolution"));
  return Id;
}

FCyberlaneOption Option(const TCHAR* Value, const TCHAR* Label) {
  return {FName(Value), FText::FromString(Label)};
}

void SetVariable(const TCHAR* Name, int32 Value) {
  if (IConsoleVariable* Variable = Find(Name)) Variable->Set(Value, ECVF_SetByGameOverride);
}

void SetVariable(const TCHAR* Name, float Value) {
  if (IConsoleVariable* Variable = Find(Name)) Variable->Set(Value, ECVF_SetByGameOverride);
}

void SetGroup(EGroup Group, int32 Level) {
  // The levels in force, not the record: a group someone set from the console stays as it is.
  Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
  PutGroup(Levels, Group, Level);
  Scalability::SetQualityLevels(Levels);
  if (UGameUserSettings* Settings = UserSettings()) PutGroup(Settings->ScalabilityQuality, Group, Level);
}

void SetResolutionScale(float Percent) {
  Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
  Levels.ResolutionQuality = Percent;
  Scalability::SetQualityLevels(Levels);
  if (UGameUserSettings* Settings = UserSettings()) Settings->ScalabilityQuality.ResolutionQuality = Percent;
}

void SetFrameLimit(float FramesPerSecond) {
  if (UGameUserSettings* Settings = UserSettings()) Settings->SetFrameRateLimit(FramesPerSecond);
  if (GEngine) GEngine->SetMaxFPS(FramesPerSecond);
}

UGameUserSettings* UserSettings() {
  return GEngine ? GEngine->GetGameUserSettings() : nullptr;
}

bool HasGameWindow() {
  return GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid();
}

void SaveRecord() {
  if (UGameUserSettings* Settings = UserSettings()) Settings->SaveSettings();
}

void ApplyWindow() {
  UGameUserSettings* Settings = UserSettings();
  if (!Settings || !HasGameWindow()) return;
  Settings->ApplyResolutionSettings(false);
  Settings->SaveSettings();
}

const TArray<FIntPoint>& DisplayModes() {
  static const TArray<FIntPoint> Modes = [] {
    TArray<FIntPoint> Found;
    UKismetSystemLibrary::GetSupportedFullscreenResolutions(Found);
    if (Found.IsEmpty()) {
      // The usual sizes of games' resolution lists; a size is offered when it fits the primary display.
      static constexpr int32 Usual[][2] = {{1280, 720},  {1280, 800},  {1366, 768},  {1600, 900},  {1680, 1050}, {1920, 1080},
                                           {1920, 1200}, {2560, 1080}, {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 1600},
                                           {3840, 2160}, {3840, 2400}, {3840, 2560}, {5120, 1440}, {5120, 2160}};
      FDisplayMetrics Metrics;
      FDisplayMetrics::RebuildDisplayMetrics(Metrics);
      const FIntPoint Primary(Metrics.PrimaryDisplayWidth, Metrics.PrimaryDisplayHeight);
      Found.Add(Primary);
      for (const FMonitorInfo& Monitor : Metrics.MonitorInfo) Found.Add(FIntPoint(Monitor.NativeWidth, Monitor.NativeHeight));
      for (const auto& Size : Usual) {
        if (Size[0] <= Primary.X && Size[1] <= Primary.Y) Found.Add(FIntPoint(Size[0], Size[1]));
      }
      Found.Add(FIntPoint(GSystemResolution.ResX, GSystemResolution.ResY));
    }
    Found.RemoveAll([](const FIntPoint& Mode) { return Mode.X <= 0 || Mode.Y <= 0; });
    Found.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
    // A list names a size once per refresh rate, and the sizes gathered above repeat each other.
    for (int32 Index = Found.Num() - 1; Index > 0; --Index) {
      if (Found[Index] == Found[Index - 1]) Found.RemoveAt(Index);
    }
    return Found;
  }();
  return Modes;
}

FCyberlaneOption ModeOption(FIntPoint Mode) {
  return {FName(*FString::Printf(TEXT("%dx%d"), Mode.X, Mode.Y)), FText::FromString(FString::Printf(TEXT("%d \u00D7 %d"), Mode.X, Mode.Y))};
}

FIntPoint DesktopResolution() {
  const UGameUserSettings* Settings = UserSettings();
  return Settings ? Settings->GetDesktopResolution() : FIntPoint::ZeroValue;
}
}  // namespace EngineSwitches
