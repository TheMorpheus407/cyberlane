// Cyberlane.Settings (Settings.md section 5): the fifteen settings and their defaults, the four presets, a choice
// that survives a restart of the subsystem, the hardware's rules, who is told of a change, and the frame-time
// figure. Each test works on subsystems of its own over the section `Cyberlane` of the user settings file, and puts
// the section back as it found it.
#include "Algo/Find.h"
#include "CyberlaneSettingsSubsystem.h"
#include "EngineSwitches.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Subsystems/SubsystemCollection.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SettingsTest {
// Editor only: a start of the subsystem applies every setting to the process it runs in.
const EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
const TCHAR* const Section = TEXT("Cyberlane");
const FName Resolution(TEXT("display.resolution"));
const FName Display[] = {TEXT("display.frameLimit"), TEXT("display.mode"), TEXT("display.resolution"), TEXT("display.vsync")};

/** A section of an ini file as it was, put back when the test ends (also when it fails). */
class FKeptSection {
public:
  FKeptSection(const TCHAR* InName, const FString& InFile) : Name(InName), File(InFile) {
    if (const FConfigSection* Found = GConfig->GetSection(*Name, false, File)) {
      for (const TPair<FName, FConfigValue>& Pair : *Found) Lines.Add({Pair.Key.ToString(), Pair.Value.GetValue()});
    }
  }
  ~FKeptSection() {
    GConfig->EmptySection(*Name, File);
    for (const TPair<FString, FString>& Line : Lines) GConfig->SetString(*Name, *Line.Key, *Line.Value, File);
    GConfig->Flush(false, File);
  }

private:
  FString Name, File;
  TArray<TPair<FString, FString>> Lines;
};

/** The engine's record read again from the file once the sections are back (it is the first member: destroyed last). */
struct FReloadedRecord {
  ~FReloadedRecord() {
    if (UGameUserSettings* Record = GEngine ? GEngine->GetGameUserSettings() : nullptr) Record->LoadSettings(true);
  }
};

/**
 * Everything a start of the subsystem writes: its own section, and the engine's record of the video settings and
 * scalability groups that the settings' `Apply` keeps (EngineSwitches.h).
 */
struct FKeptFiles {
  FReloadedRecord Reload;
  FKeptSection Own{Section, GGameUserSettingsIni};
  FKeptSection Video{TEXT("/Script/Engine.GameUserSettings"), GGameUserSettingsIni};
  FKeptSection Groups{TEXT("ScalabilityGroups"), GGameUserSettingsIni};
  FKeptSection EditorGroups{TEXT("ScalabilityGroups"), GEditorSettingsIni};
};

/** A game start as far as this module sees one: a new subsystem over the stored section. */
UCyberlaneSettingsSubsystem* Start(FSubsystemCollection<UGameInstanceSubsystem>& Collection) {
  // A game instance subsystem lives inside a game instance; this one is never started.
  UGameInstance* Game = NewObject<UGameInstance>(GetTransientPackage());
  UCyberlaneSettingsSubsystem* Settings = NewObject<UCyberlaneSettingsSubsystem>(Game);
  Settings->Initialize(Collection);
  return Settings;
}

void Store(const TCHAR* Key, const TCHAR* Value) {
  GConfig->SetString(Section, Key, Value, GGameUserSettingsIni);
}

FString Stored(FName Id) {
  FString Value;
  GConfig->GetString(Section, *Id.ToString(), Value, GGameUserSettingsIni);
  return Value;
}

int32 IndexOf(const UCyberlaneSettingsSubsystem& Settings, FName Id, const TCHAR* Value) {
  return Settings.Options(Id).IndexOfByPredicate([Value](const FCyberlaneOption& Option) { return Option.Value == Value; });
}
}  // namespace SettingsTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSettingsRegistryTest, "Cyberlane.Settings.Registry", SettingsTest::Flags)
bool FCyberlaneSettingsRegistryTest::RunTest(const FString&) {
  using namespace SettingsTest;
  const FCyberlaneSettingRegistry& Registry = CyberlaneSettingRegistry();
  TestEqual(TEXT("fifteen settings are registered"), Registry.Num(), 15);
  TestEqual(TEXT("the menu lists fifteen"), UCyberlaneSettingsSubsystem::MenuOrder().Num(), 15);
  for (FName Id : UCyberlaneSettingsSubsystem::MenuOrder()) {
    const FCyberlaneSettingEntry* Entry = Registry.Find(Id);
    if (!TestNotNull(*FString::Printf(TEXT("%s is registered"), *Id.ToString()), Entry)) continue;
    TestEqual(*FString::Printf(TEXT("%s is a graphics setting"), *Id.ToString()), Entry->Category, FName(TEXT("graphics")));
    TestFalse(*FString::Printf(TEXT("%s has a title"), *Id.ToString()), Entry->Label.IsEmpty());
    if (Id == Resolution) {
      TestTrue(TEXT("the resolution registers no options and defaults to the desktop"), Entry->Options.IsEmpty() && Entry->Default == TEXT("desktop"));
      continue;
    }
    const bool bDefaultIsOption = Entry->Options.ContainsByPredicate([Entry](const FCyberlaneOption& Option) { return Option.Value == Entry->Default; });
    TestTrue(*FString::Printf(TEXT("%s's default %s is one of its options"), *Id.ToString(), *Entry->Default.ToString()), bDefaultIsOption);
    TestEqual(*FString::Printf(TEXT("%s's cost line"), *Id.ToString()), Entry->Cost.IsEmpty(), Id == TEXT("display.mode"));
  }
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSettingsPresetsTest, "Cyberlane.Settings.Presets", SettingsTest::Flags)
bool FCyberlaneSettingsPresetsTest::RunTest(const FString&) {
  using namespace SettingsTest;
  FKeptFiles Kept;
  FSubsystemCollection<UGameInstanceSubsystem> Collection;
  UCyberlaneSettingsSubsystem* Settings = Start(Collection);
  const FString ModeBefore = Stored(TEXT("display.mode")), SyncBefore = Stored(TEXT("display.vsync"));
  int32 PictureSettings = 0;
  for (int32 Column = 0; Column < static_cast<int32>(ECyberlanePreset::Custom); ++Column) {
    const ECyberlanePreset Preset = static_cast<ECyberlanePreset>(Column);
    Settings->ChoosePreset(Preset);
    TestEqual(*FString::Printf(TEXT("preset %d is shown as itself"), Column), static_cast<int32>(Settings->Preset()), Column);
    TestEqual(TEXT("a preset makes the choice the player's"), static_cast<int32>(Settings->Hardware().By), static_cast<int32>(ECyberlaneChosenBy::Player));
    PictureSettings = 0;
    for (FName Id : UCyberlaneSettingsSubsystem::MenuOrder()) {
      const bool bDisplay = Algo::Find(Display, Id) != nullptr;
      if (bDisplay) continue;
      ++PictureSettings;
      // What the preset stored is one of the setting's options.
      TestTrue(*FString::Printf(TEXT("preset %d gives %s an option of it (%s)"), Column, *Id.ToString(), *Stored(Id)), IndexOf(*Settings, Id, *Stored(Id)) != INDEX_NONE);
    }
    TestEqual(TEXT("a preset leaves the window's mode alone"), Stored(TEXT("display.mode")), ModeBefore);
    TestEqual(TEXT("a preset leaves vertical sync alone"), Stored(TEXT("display.vsync")), SyncBefore);
  }
  TestEqual(TEXT("eleven settings belong to the picture"), PictureSettings, 11);
  // Ultra is everything as delivered.
  Settings->ChoosePreset(ECyberlanePreset::Ultra);
  TestEqual(TEXT("Ultra draws the models as delivered"), Stored(TEXT("world.detail")), FString(TEXT("ultra")));
  TestEqual(TEXT("Ultra keeps the textures as delivered"), Stored(TEXT("world.textures")), FString(TEXT("ultra")));
  TestEqual(TEXT("Ultra traces the light in hardware"), Stored(TEXT("world.light")), FString(TEXT("ultra")));
  TestEqual(TEXT("Ultra draws every pixel"), Stored(TEXT("display.scale")), FString(TEXT("100")));
  // One setting off a preset is Custom; window settings never are.
  Settings->Choose(TEXT("display.mode"), 2);
  TestEqual(TEXT("the window's mode does not make a preset Custom"), static_cast<int32>(Settings->Preset()), static_cast<int32>(ECyberlanePreset::Ultra));
  Settings->Choose(TEXT("post.bloom"), 0);
  TestEqual(TEXT("bloom off under Ultra is Custom"), static_cast<int32>(Settings->Preset()), static_cast<int32>(ECyberlanePreset::Custom));
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSettingsRestartTest, "Cyberlane.Settings.Restart", SettingsTest::Flags)
bool FCyberlaneSettingsRestartTest::RunTest(const FString&) {
  using namespace SettingsTest;
  FKeptFiles Kept;
  GConfig->EmptySection(Section, GGameUserSettingsIni);
  FSubsystemCollection<UGameInstanceSubsystem> Collection;

  // The first start: the hardware chooses (here, without a graphics chip, Low) and the choice is stored at once.
  UCyberlaneSettingsSubsystem* First = Start(Collection);
  TestEqual(TEXT("the first start is the hardware's choice"), static_cast<int32>(First->Hardware().By), static_cast<int32>(ECyberlaneChosenBy::Hardware));
  TestFalse(TEXT("the hardware's choice is stored"), Stored(TEXT("world.light")).IsEmpty());

  // A choice applying now is in force at once; one applying with the next match waits for it.
  const int32 Medium = IndexOf(*First, TEXT("world.light"), TEXT("medium"));
  First->Choose(TEXT("world.light"), Medium);
  TestEqual(TEXT("light: in force at once"), First->Level(TEXT("world.light")), Medium);
  TestEqual(TEXT("a choice makes the picture the player's"), static_cast<int32>(First->Hardware().By), static_cast<int32>(ECyberlaneChosenBy::Player));
  const int32 Before = First->Level(TEXT("fx.density"));
  const int32 Wanted = Before == 0 ? 1 : 0;
  First->Choose(TEXT("fx.density"), Wanted);
  TestEqual(TEXT("effects: not in force before the next match"), First->Level(TEXT("fx.density")), Before);
  TestTrue(TEXT("effects: waiting for the next match"), First->Waiting(ECyberlaneApply::NextMatch).Contains(FName(TEXT("fx.density"))));
  First->BeginMatch();
  TestEqual(TEXT("effects: in force with the next match"), First->Level(TEXT("fx.density")), Wanted);
  TestTrue(TEXT("nothing waits after the match began"), First->Waiting(ECyberlaneApply::NextMatch).IsEmpty());

  // A restart: everything chosen is chosen and in force again, and the player's choice is not measured over.
  UCyberlaneSettingsSubsystem* Second = Start(Collection);
  TestEqual(TEXT("after a restart: light chosen"), Second->Chosen(TEXT("world.light")), Medium);
  TestEqual(TEXT("after a restart: light in force"), Second->Level(TEXT("world.light")), Medium);
  TestEqual(TEXT("after a restart: effects in force"), Second->Level(TEXT("fx.density")), Wanted);
  TestEqual(TEXT("after a restart: still the player's"), static_cast<int32>(Second->Hardware().By), static_cast<int32>(ECyberlaneChosenBy::Player));

  // The hardware's rules: another adapter re-measures only while the choice is the hardware's.
  Store(TEXT("By"), TEXT("player"));
  Store(TEXT("Adapter"), TEXT("A card of another machine"));
  UCyberlaneSettingsSubsystem* Player = Start(Collection);
  TestEqual(TEXT("the player's choice on another adapter: not measured"), Player->Hardware().Adapter, FString(TEXT("A card of another machine")));
  TestEqual(TEXT("the player's choice on another adapter: kept"), Player->Chosen(TEXT("world.light")), Medium);
  Store(TEXT("By"), TEXT("hardware"));
  Store(TEXT("Adapter"), TEXT("A card of another machine"));
  UCyberlaneSettingsSubsystem* Hardware = Start(Collection);
  TestNotEqual(TEXT("the hardware's choice on another adapter: measured again"), Hardware->Hardware().Adapter, FString(TEXT("A card of another machine")));
  TestEqual(TEXT("the hardware's choice on another adapter: the hardware's again"), static_cast<int32>(Hardware->Hardware().By), static_cast<int32>(ECyberlaneChosenBy::Hardware));
  Store(TEXT("By"), TEXT("hardware"));
  Store(TEXT("Adapter"), *Hardware->Hardware().Adapter);
  Store(TEXT("world.light"), TEXT("medium"));
  UCyberlaneSettingsSubsystem* Same = Start(Collection);
  TestEqual(TEXT("the hardware's choice on the same adapter: not measured again"), Same->Chosen(TEXT("world.light")), Medium);

  // Stored text that is no option is left out (the default stands); the resolution keeps any mode and `desktop`.
  Store(TEXT("By"), TEXT("player"));
  Store(TEXT("world.shadows"), TEXT("extreme"));
  Store(TEXT("display.resolution"), TEXT("1234x567"));
  UCyberlaneSettingsSubsystem* Odd = Start(Collection);
  TestEqual(TEXT("an unknown shadow level is the default's"), Odd->Options(TEXT("world.shadows"))[Odd->Chosen(TEXT("world.shadows"))].Value, FName(TEXT("high")));
  TestEqual(TEXT("a mode is kept as stored"), Stored(Resolution), FString(TEXT("1234x567")));
  TestTrue(TEXT("a mode the monitor does not offer is the desktop's"), Odd->Options(Resolution).IsEmpty() || Odd->Options(Resolution).IsValidIndex(Odd->Chosen(Resolution)));
  Store(TEXT("By"), TEXT("somebody"));
  UCyberlaneSettingsSubsystem* Unknown = Start(Collection);
  TestTrue(TEXT("an unknown chooser is unset: the hardware chooses again"), Unknown->Hardware().By == ECyberlaneChosenBy::Hardware);
  return true;
}

// Full screen by default; the old default `borderless` that an earlier game stored without
// anybody choosing it is no choice; a mode the player chooses is kept (Store.cpp).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSettingsDisplayModeTest, "Cyberlane.Settings.DisplayMode", SettingsTest::Flags)
bool FCyberlaneSettingsDisplayModeTest::RunTest(const FString&) {
  using namespace SettingsTest;
  FKeptFiles Kept;
  const FName Mode(TEXT("display.mode"));
  FSubsystemCollection<UGameInstanceSubsystem> Collection;
  GConfig->EmptySection(Section, GGameUserSettingsIni);
  UCyberlaneSettingsSubsystem* First = Start(Collection);
  const int32 Fullscreen = IndexOf(*First, Mode, TEXT("fullscreen")), Borderless = IndexOf(*First, Mode, TEXT("borderless"));
  TestEqual(TEXT("the first start is full screen"), First->Chosen(Mode), Fullscreen);
  TestEqual(TEXT("full screen is in force"), First->Level(Mode), Fullscreen);
  TestEqual(TEXT("the engine's record is full screen"), static_cast<int32>(GEngine->GetGameUserSettings()->GetFullscreenMode()), static_cast<int32>(EWindowMode::Fullscreen));
  TestEqual(TEXT("the store is version 2"), Stored(TEXT("StoreVersion")), FString(TEXT("2")));

  // A store of an earlier game: written by the game before version 2, `borderless` because it was the default.
  GConfig->EmptySection(Section, GGameUserSettingsIni);
  Store(TEXT("display.mode"), TEXT("borderless"));
  Store(TEXT("By"), TEXT("hardware"));
  Store(TEXT("Adapter"), *First->Hardware().Adapter);
  UCyberlaneSettingsSubsystem* Old = Start(Collection);
  TestEqual(TEXT("an earlier game's borderless is the default's full screen"), Old->Chosen(Mode), Fullscreen);
  Store(TEXT("display.mode"), TEXT("windowed"));
  TestEqual(TEXT("an earlier game's window stays a window"), Start(Collection)->Chosen(Mode), IndexOf(*Old, Mode, TEXT("windowed")));

  // From version 2 on, a stored borderless is a choice; and the player's choice in the menu survives a restart.
  Store(TEXT("StoreVersion"), TEXT("2"));
  Store(TEXT("display.mode"), TEXT("borderless"));
  TestEqual(TEXT("a borderless of version 2 is kept"), Start(Collection)->Chosen(Mode), Borderless);
  GConfig->EmptySection(Section, GGameUserSettingsIni);
  UCyberlaneSettingsSubsystem* Chooser = Start(Collection);
  Chooser->Choose(Mode, Borderless);
  TestEqual(TEXT("the choice is stored"), Stored(Mode).ToLower(), FString(TEXT("borderless")));
  TestEqual(TEXT("the player's borderless after a restart"), Start(Collection)->Chosen(Mode), Borderless);
  Chooser->Choose(Mode, Fullscreen);
  TestEqual(TEXT("the player's full screen after a restart"), Start(Collection)->Chosen(Mode), Fullscreen);
  return true;
}

// Any number of frames per second, kept through a preset and a restart; with vertical sync the display's rate holds too.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSettingsFrameLimitTest, "Cyberlane.Settings.FrameLimit", SettingsTest::Flags)
bool FCyberlaneSettingsFrameLimitTest::RunTest(const FString&) {
  using namespace SettingsTest;
  FKeptFiles Kept;
  const FName Limit(TEXT("display.frameLimit"));
  const float Before = GEngine->GetMaxFPS();
  FSubsystemCollection<UGameInstanceSubsystem> Collection;
  GConfig->EmptySection(Section, GGameUserSettingsIni);
  UCyberlaneSettingsSubsystem* Settings = Start(Collection);
  TestEqual(TEXT("no limit at first"), GEngine->GetMaxFPS(), 0.f);
  TestEqual(TEXT("29 is no limit offered"), IndexOf(*Settings, Limit, TEXT("29")), static_cast<int32>(INDEX_NONE));
  TestEqual(TEXT("501 is no limit offered"), IndexOf(*Settings, Limit, TEXT("501")), static_cast<int32>(INDEX_NONE));
  for (const TCHAR* Number : {TEXT("30"), TEXT("97"), TEXT("240"), TEXT("500")}) {
    Settings->Choose(Limit, IndexOf(*Settings, Limit, Number));
    TestEqual(*FString::Printf(TEXT("%s is in force"), Number), GEngine->GetMaxFPS(), FCString::Atof(Number));
  }
  Settings->Choose(Limit, IndexOf(*Settings, Limit, TEXT("97")));
  Settings->ChoosePreset(ECyberlanePreset::Ultra);
  TestEqual(TEXT("a preset leaves the limit alone"), Stored(Limit), FString(TEXT("97")));
  TestEqual(TEXT("a limit does not make a preset Custom"), static_cast<int32>(Settings->Preset()), static_cast<int32>(ECyberlanePreset::Ultra));
  UCyberlaneSettingsSubsystem* Again = Start(Collection);
  TestEqual(TEXT("the limit after a restart"), Again->Chosen(Limit), IndexOf(*Again, Limit, TEXT("97")));
  TestEqual(TEXT("and in force"), GEngine->GetMaxFPS(), 97.f);
  Again->Choose(Limit, 0);
  TestEqual(TEXT("off again"), GEngine->GetMaxFPS(), 0.f);

  TestEqual(TEXT("a display of 144"), EngineSwitches::RateOf(144.f), 144.f);
  TestEqual(TEXT("a display that does not say"), EngineSwitches::RateOf(0.f), 60.f);
  TestEqual(TEXT("neither: none"), EngineSwitches::LimitOf(0.f, 0.f), 0.f);
  TestEqual(TEXT("the display alone"), EngineSwitches::LimitOf(0.f, 240.f), 240.f);
  TestEqual(TEXT("the player alone"), EngineSwitches::LimitOf(97.f, 0.f), 97.f);
  TestEqual(TEXT("the lower of both"), EngineSwitches::LimitOf(300.f, 240.f), 240.f);
  TestEqual(TEXT("the lower of both, the player's"), EngineSwitches::LimitOf(97.f, 240.f), 97.f);
  GEngine->SetMaxFPS(Before);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSettingsListenersTest, "Cyberlane.Settings.Listeners", SettingsTest::Flags)
bool FCyberlaneSettingsListenersTest::RunTest(const FString&) {
  using namespace SettingsTest;
  FKeptFiles Kept;
  FSubsystemCollection<UGameInstanceSubsystem> Collection;
  UCyberlaneSettingsSubsystem* Settings = Start(Collection);
  Settings->ChoosePreset(ECyberlanePreset::High);
  Settings->BeginMatch();
  FString Told;
  Settings->OnChanged.AddLambda([&Told](FName Id, int32 Level) { Told += FString::Printf(TEXT("%s=%d "), *Id.ToString(), Level); });
  Settings->ChoosePreset(ECyberlanePreset::High);
  TestEqual(TEXT("the same preset again tells nobody"), Told, FString());
  // High to Ultra changes textures, shadows and light (now) and the models (with the next match).
  Settings->ChoosePreset(ECyberlanePreset::Ultra);
  TestEqual(TEXT("High to Ultra tells of what changed now"), Told, FString(TEXT("world.textures=3 world.shadows=3 world.light=3 ")));
  Told.Reset();
  Settings->BeginMatch();
  TestEqual(TEXT("the next match brings the models"), Told, FString(TEXT("world.detail=3 ")));
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneSettingsFrameFigureTest, "Cyberlane.Settings.FrameFigure", SettingsTest::Flags)
bool FCyberlaneSettingsFrameFigureTest::RunTest(const FString&) {
  using namespace SettingsTest;
  FKeptFiles Kept;
  FSubsystemCollection<UGameInstanceSubsystem> Collection;
  UCyberlaneSettingsSubsystem* Settings = Start(Collection);
  Settings->BeginMatch();
  for (int32 Frame = 0; Frame < 9; ++Frame) Settings->NoteFrame(0.010);
  const FCyberlaneRendererStatus Nine = Settings->Status();
  TestTrue(TEXT("nine frames are no figure of this match"), !Nine.bMeasured || Nine.AverageMs != 10.f);
  // 300 frames: 100 of 30 ms that the window of 240 forgets, then 228 of 10 ms and 12 of 20 ms; a pause is no frame.
  for (int32 Frame = 0; Frame < 100; ++Frame) Settings->NoteFrame(0.030);
  for (int32 Frame = 0; Frame < 228; ++Frame) Settings->NoteFrame(0.010);
  Settings->NoteFrame(0.0);
  Settings->NoteFrame(2.5);
  for (int32 Frame = 0; Frame < 12; ++Frame) Settings->NoteFrame(0.020);
  const FCyberlaneRendererStatus Figure = Settings->Status();
  TestTrue(TEXT("measured"), Figure.bMeasured);
  TestEqual(TEXT("the mean of the last 240"), Figure.AverageMs, (228.f * 10.f + 12.f * 20.f) / 240.f, 0.01f);
  TestEqual(TEXT("the 95th percentile is the value at floor(240 x 0.95)"), Figure.P95Ms, 20.f, 0.01f);
  // The match ends: the figure is the last match's, also after a restart.
  Settings->BeginMatch();
  UCyberlaneSettingsSubsystem* Restarted = Start(Collection);
  const FCyberlaneRendererStatus Last = Restarted->Status();
  TestTrue(TEXT("the last match's figure after a restart"), Last.bMeasured && FMath::IsNearlyEqual(Last.AverageMs, Figure.AverageMs, 0.01f));
  return true;
}

#endif
