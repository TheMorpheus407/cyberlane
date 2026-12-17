// The stored graphics choice (settings/sheet.md section 2.1): the section `Cyberlane` of the game's user settings file
// (GameUserSettings.ini), read and written through GConfig. The browser kept the same record as JSON
// (Q/game/render/graphicsChoice.ts, `cyberlane.frame.v1` of C/game/render/rendererProbe.ts); nothing of it is
// migrated. Stored text is somebody else's: it is checked before it is taken.
//
// One rule reads the store of an earlier game: until store version 2 the default of `display.mode` was `borderless`,
// and the first start stored it with the hardware's choice although nobody had chosen it.
// A `borderless` in a store without version 2 is therefore read as no choice, and the default,
// full screen, stands. The launcher (Build/ship/launcher/cyberlane) reads the store by the same rule.
#include "Algo/AllOf.h"
#include "CyberlaneSettingsLog.h"
#include "CyberlaneSettingsSubsystem.h"
#include "EngineSwitches.h"
#include "Misc/ConfigCacheIni.h"

namespace Store {
const TCHAR* const Section = TEXT("Cyberlane");
const TCHAR* const ByKey = TEXT("By");
const TCHAR* const AdapterKey = TEXT("Adapter");
const TCHAR* const CpuKey = TEXT("CpuIndex");
const TCHAR* const GpuKey = TEXT("GpuIndex");
const TCHAR* const AverageKey = TEXT("FrameAverageMs");
const TCHAR* const P95Key = TEXT("FrameP95Ms");
const TCHAR* const ByTexts[] = {TEXT("unset"), TEXT("hardware"), TEXT("player")};  // ECyberlaneChosenBy's order
const TCHAR* const VersionKey = TEXT("StoreVersion");
/** 2: `display.mode` defaults to full screen; a store without it may hold the old default `borderless`. */
const int32 CurrentVersion = 2;
const TCHAR* const ModeKey = TEXT("display.mode");

bool Read(const TCHAR* Key, FString& Out) {
  return GConfig->GetString(Section, Key, Out, GGameUserSettingsIni);
}

void Dropped(const TCHAR* Key, const FString& Text) {
  UE_LOG(LogCyberlaneSettings, Warning, TEXT("GameUserSettings.ini [Cyberlane] %s=%s is not a value of it; left out."), Key, *Text);
}

/** A non-negative finite number; a frame time is also above 0. */
bool ReadNumber(const TCHAR* Key, float& Out, bool bFrameTime) {
  FString Text;
  if (!Read(Key, Text)) return false;
  float Number = 0.f;
  const bool bValid = LexTryParseString(Number, *Text) && FMath::IsFinite(Number) && Number >= 0.f && (!bFrameTime || Number > 0.f);
  if (bValid) Out = Number;
  else Dropped(Key, Text);
  return bValid;
}

/** `display.resolution` keeps a mode the monitor may not offer today: `desktop` or `<width>x<height>`. */
bool IsResolutionText(const FString& Text) {
  // In any case: the file takes a value's spelling from the engine's name table, which has `Desktop` already.
  if (Text.Equals(TEXT("desktop"), ESearchCase::IgnoreCase)) return true;
  const auto IsSide = [](const FString& Side) {
    return !Side.IsEmpty() && Side.Len() <= 5 && Algo::AllOf(Side, [](TCHAR Digit) { return Digit >= TEXT('0') && Digit <= TEXT('9'); }) && FCString::Atoi(*Side) > 0;
  };
  FString Width, Height;
  return Text.Split(TEXT("x"), &Width, &Height, ESearchCase::CaseSensitive) && IsSide(Width) && IsSide(Height);
}
}  // namespace Store

void UCyberlaneSettingsSubsystem::Load() {
  using namespace Store;
  int32 StoredVersion = 0;
  GConfig->GetInt(Section, VersionKey, StoredVersion, GGameUserSettingsIni);
  for (FName Id : CyberlaneSettingRegistry().Ids()) {
    const FString Key = Id.ToString();
    FString Text;
    if (!Read(*Key, Text)) continue;
    if (StoredVersion < CurrentVersion && Id == FName(ModeKey) && Text.Equals(TEXT("borderless"), ESearchCase::IgnoreCase)) {
      UE_LOG(LogCyberlaneSettings, Display, TEXT("GameUserSettings.ini [Cyberlane] %s=%s is the old default, no choice: the default stands."), *Key, *Text);
      continue;
    }
    const bool bResolution = Id == EngineSwitches::ResolutionSetting() && IsResolutionText(Text);
    const int32 Index = bResolution ? INDEX_NONE : IndexOf(Id, FName(*Text));
    if (bResolution) ChosenValue.Add(Id, FName(*Text));
    else if (Index != INDEX_NONE) ChosenValue.Add(Id, (*ChoicesOf(Id))[Index].Value);
    else Dropped(*Key, Text);
  }

  FString ByText;
  if (Read(ByKey, ByText)) {
    // An unknown text is `unset`: the hardware chooses again.
    Machine.By = ECyberlaneChosenBy::Unset;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(ByTexts); ++Index) {
      if (ByText.Equals(ByTexts[Index], ESearchCase::CaseSensitive)) Machine.By = static_cast<ECyberlaneChosenBy>(Index);
    }
    if (!ByText.Equals(ByTexts[static_cast<int32>(Machine.By)], ESearchCase::CaseSensitive)) Dropped(ByKey, ByText);
  }
  Read(AdapterKey, Machine.Adapter);
  ReadNumber(CpuKey, Machine.CpuIndex, false);
  ReadNumber(GpuKey, Machine.GpuIndex, false);

  // Both frame keys are absent before the first measured match; they count only together.
  float Average = 0.f, P95 = 0.f;
  bLastMeasured = ReadNumber(AverageKey, Average, true) && ReadNumber(P95Key, P95, true);
  if (bLastMeasured) {
    LastAverageMs = Average;
    LastP95Ms = P95;
  }
}

void UCyberlaneSettingsSubsystem::Save() const {
  using namespace Store;
  for (const TPair<FName, FName>& Choice : ChosenValue) GConfig->SetString(Section, *Choice.Key.ToString(), *Choice.Value.ToString(), GGameUserSettingsIni);
  GConfig->SetInt(Section, VersionKey, CurrentVersion, GGameUserSettingsIni);
  GConfig->SetString(Section, ByKey, ByTexts[static_cast<int32>(Machine.By)], GGameUserSettingsIni);
  GConfig->SetString(Section, AdapterKey, *Machine.Adapter, GGameUserSettingsIni);
  GConfig->SetFloat(Section, CpuKey, Machine.CpuIndex, GGameUserSettingsIni);
  GConfig->SetFloat(Section, GpuKey, Machine.GpuIndex, GGameUserSettingsIni);
  if (bLastMeasured) {
    GConfig->SetFloat(Section, AverageKey, LastAverageMs, GGameUserSettingsIni);
    GConfig->SetFloat(Section, P95Key, LastP95Ms, GGameUserSettingsIni);
  } else {
    GConfig->RemoveKey(Section, AverageKey, GGameUserSettingsIni);
    GConfig->RemoveKey(Section, P95Key, GGameUserSettingsIni);
  }
  GConfig->Flush(false, GGameUserSettingsIni);
}
