// The graphics settings' state (settings/sheet.md section 2.2): per setting the chosen option and the level in force,
// when a choice comes into force, and who is told. How a level reaches the engine is each setting's own `Apply`
// (Private/Settings/<Name>.cpp); what reaches a module above this one, that module reads with Level and OnChanged.
#include "CyberlaneSettingsSubsystem.h"

#include "CyberlaneSettingsLog.h"
#include "EngineSwitches.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PresetNames.h"

namespace CyberlaneSettingsSubsystem {
const TCHAR* ChooserName(ECyberlaneChosenBy By) {
  static const TCHAR* const Names[] = {TEXT("nobody"), TEXT("the hardware"), TEXT("the player")};
  return Names[static_cast<int32>(By)];
}
}  // namespace CyberlaneSettingsSubsystem

void UCyberlaneSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection) {
  using namespace CyberlaneSettingsSubsystem;
  Super::Initialize(Collection);
  const FCyberlaneSettingRegistry& Registry = CyberlaneSettingRegistry();
  for (FName Id : Registry.Ids()) ChosenValue.Add(Id, Registry.Find(Id)->Default);

  for (FIntPoint Mode : EngineSwitches::DisplayModes()) ResolutionChoices.Add(EngineSwitches::ModeOption(Mode));
  const FName Desktop = EngineSwitches::ModeOption(EngineSwitches::DesktopResolution()).Value;
  DesktopChoice = ResolutionChoices.IndexOfByPredicate([Desktop](const FCyberlaneOption& Option) { return Option.Value == Desktop; });
  if (DesktopChoice == INDEX_NONE) DesktopChoice = FMath::Max(0, ResolutionChoices.Num() - 1);

  Load();
  // The hardware chooses at the first start, and again only for another adapter while the choice is still its own.
  const bool bFirstStart = Machine.By == ECyberlaneChosenBy::Unset;
  const bool bNewAdapter = Machine.By == ECyberlaneChosenBy::Hardware && Machine.Adapter != Status().Adapter;
  if (bFirstStart || bNewAdapter) ChooseByHardware();
  TakeCommandLine();
  // The only moment a setting with `When == Restart` comes into force; every other one is applied here once too.
  for (FName Id : Registry.Ids()) Enforce(Id);
  // The engine's record as it now stands, once (the window settings only recorded it: there is no window yet).
  EngineSwitches::SaveRecord();

  FString InForceText;
  for (FName Id : MenuOrder()) {
    const TArray<FCyberlaneOption>* Choices = ChoicesOf(Id);
    if (Choices && Choices->IsValidIndex(Level(Id))) InForceText += FString::Printf(TEXT(" %s=%s"), *Id.ToString(), *(*Choices)[Level(Id)].Value.ToString());
  }
  UE_LOG(LogCyberlaneSettings, Display, TEXT("CYBERLANE settings: preset %s, chosen by %s for %s; in force:%s"), PresetNames::Of(Preset()), ChooserName(Machine.By),
         Machine.Adapter.IsEmpty() ? TEXT("(no adapter)") : *Machine.Adapter, *InForceText);
}

int32 UCyberlaneSettingsSubsystem::Level(FName Id) const {
  return InForce.FindRef(Id);
}

int32 UCyberlaneSettingsSubsystem::Chosen(FName Id) const {
  const FCyberlaneSettingEntry* Entry = CyberlaneSettingRegistry().Find(Id);
  if (!Entry) return 0;
  const FName* Value = ChosenValue.Find(Id);
  const int32 Index = Value ? IndexOf(Id, *Value) : INDEX_NONE;
  if (Index != INDEX_NONE) return Index;
  // `desktop` and a mode the monitor no longer offers both mean the desktop's mode.
  if (Id == EngineSwitches::ResolutionSetting()) return DesktopChoice;
  return FMath::Max(0, IndexOf(Id, Entry->Default));
}

TArray<FCyberlaneOption> UCyberlaneSettingsSubsystem::Options(FName Id) const {
  const TArray<FCyberlaneOption>* Choices = ChoicesOf(Id);
  return Choices ? *Choices : TArray<FCyberlaneOption>();
}

void UCyberlaneSettingsSubsystem::Choose(FName Id, int32 NewLevel) {
  const FCyberlaneSettingEntry* Entry = CyberlaneSettingRegistry().Find(Id);
  const TArray<FCyberlaneOption>* Choices = ChoicesOf(Id);
  if (!Entry || !Choices || !Choices->IsValidIndex(NewLevel)) return;
  ChosenValue.Add(Id, (*Choices)[NewLevel].Value);
  // A change of the picture makes the whole choice the player's; frame limit, window, resolution and sync are no part of it.
  if (!PresetValue(ECyberlanePreset::High, Id).IsNone()) Machine.By = ECyberlaneChosenBy::Player;
  Save();
  if (Entry->When == ECyberlaneApply::Now) Enforce(Id);
}

void UCyberlaneSettingsSubsystem::BeginMatch() {
  KeepFrameFigure();
  const FCyberlaneSettingRegistry& Registry = CyberlaneSettingRegistry();
  for (FName Id : Registry.Ids()) {
    if (Registry.Find(Id)->When == ECyberlaneApply::NextMatch && Chosen(Id) != Level(Id)) Enforce(Id);
  }
}

void UCyberlaneSettingsSubsystem::Enforce(FName Id) {
  const FCyberlaneSettingEntry* Entry = CyberlaneSettingRegistry().Find(Id);
  if (!Entry) return;
  const int32 NewLevel = Chosen(Id);
  const int32* Previous = InForce.Find(Id);
  const bool bChanged = !Previous || *Previous != NewLevel;
  InForce.Add(Id, NewLevel);
  // Applied also when the level stays: choosing it again puts back what something else changed in the engine.
  if (Entry->Apply) Entry->Apply(NewLevel);
  // Told only of a level that changed.
  if (bChanged) OnChanged.Broadcast(Id, NewLevel);
}

TArray<FName> UCyberlaneSettingsSubsystem::Waiting(ECyberlaneApply When) const {
  TArray<FName> Pending;
  for (FName Id : MenuOrder()) {
    const FCyberlaneSettingEntry* Entry = CyberlaneSettingRegistry().Find(Id);
    if (Entry && Entry->When == When && Chosen(Id) != Level(Id)) Pending.Add(Id);
  }
  return Pending;
}

const TArray<FName>& UCyberlaneSettingsSubsystem::MenuOrder() {
  static const TArray<FName> Order = {
      TEXT("world.detail"), TEXT("world.textures"), TEXT("world.shadows"),  TEXT("world.light"),        TEXT("fx.density"),
      TEXT("world.weather"), TEXT("world.plants"),  TEXT("post.bloom"),     TEXT("post.grade"),         TEXT("post.antialias"),
      TEXT("display.scale"), TEXT("display.frameLimit"), TEXT("display.mode"), TEXT("display.resolution"), TEXT("display.vsync")};
  return Order;
}

void UCyberlaneSettingsSubsystem::TakeCommandLine() {
  using namespace CyberlaneSettingsSubsystem;
  const TCHAR* CommandLine = FCommandLine::Get();
  // A whole preset first (frames of each level side by side), then single settings over it.
  FString PresetText;
  if (FParse::Value(CommandLine, TEXT("-CyberlanePreset="), PresetText)) {
    bool bKnown = false;
    for (int32 Column = 0; Column < static_cast<int32>(ECyberlanePreset::Custom); ++Column) {
      const ECyberlanePreset Candidate = static_cast<ECyberlanePreset>(Column);
      if (!PresetText.Equals(PresetNames::Of(Candidate), ESearchCase::IgnoreCase)) continue;
      for (FName Id : MenuOrder()) {
        const FName Value = PresetValue(Candidate, Id);
        if (!Value.IsNone()) ChosenValue.Add(Id, Value);
      }
      bKnown = true;
    }
    if (!bKnown) UE_LOG(LogCyberlaneSettings, Warning, TEXT("-CyberlanePreset=%s names no preset (low, medium, high, ultra)."), *PresetText);
  }
  FString Token;
  while (FParse::Token(CommandLine, Token, false)) {
    if (!Token.RemoveFromStart(TEXT("-CyberlaneSetting="))) continue;
    FString Key, Value;
    if (Token.Split(TEXT("="), &Key, &Value) && IndexOf(FName(*Key), FName(*Value)) != INDEX_NONE) {
      ChosenValue.Add(FName(*Key), FName(*Value));
    } else {
      UE_LOG(LogCyberlaneSettings, Warning, TEXT("-CyberlaneSetting=%s names no setting and option of it; ignored."), *Token);
    }
  }
}

const TArray<FCyberlaneOption>* UCyberlaneSettingsSubsystem::ChoicesOf(FName Id) const {
  if (Id == EngineSwitches::ResolutionSetting()) return &ResolutionChoices;
  const FCyberlaneSettingEntry* Entry = CyberlaneSettingRegistry().Find(Id);
  return Entry ? &Entry->Options : nullptr;
}

int32 UCyberlaneSettingsSubsystem::IndexOf(FName Id, FName Value) const {
  const TArray<FCyberlaneOption>* Choices = ChoicesOf(Id);
  return Choices ? Choices->IndexOfByPredicate([Value](const FCyberlaneOption& Option) { return Option.Value == Value; }) : INDEX_NONE;
}
