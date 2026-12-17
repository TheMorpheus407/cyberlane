// `Cyberlane.Settings.Proof write|check [directory]`: the run that changes every setting by script and reads it back
// after a restart of the game. Two game starts, each with `-ExecCmds="Cyberlane.Settings.Proof <step> <dir>, quit"`:
//
//   write  every graphics setting of this module gets another level through the game's own subsystem (Choose), and
//          the log says whether it is in force at once (`Now`) or waits for the next match (`NextMatch`, then a
//          BeginMatch); every setting the client's logic lists (input, combat display, sound, accessibility) gets
//          another value and four actions another key, through a client of native/client on `<dir>/user` (the same
//          code and file store the game's client uses on Saved/User), and the next frame must show each. What was
//          chosen and the engine's values it drove go to `<dir>/expected.txt`.
//   check  after the restart: the subsystem must hold and have in force every chosen level, the engine's values
//          must be the same, and a new client on `<dir>/user` must list every value and key.
//
// Each line it logs starts with "CYBERLANE proof"; the last one says how many of how many held.
// A trial's tool: not part of a shipped game.
#if !UE_BUILD_SHIPPING

#include "CyberlaneSettingsLog.h"
#include "CyberlaneSettingsSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if CYBERLANE_NATIVE_CLIENT
#include <memory>
#include <string>

#include "client/view/client.h"
#endif

namespace RestartProof {
/** The engine's values the graphics settings drive (EngineSwitches.h and the files of Private/Settings). */
const TCHAR* const EngineValues[] = {TEXT("r.Nanite.MaxPixelsPerEdge"), TEXT("sg.TextureQuality"), TEXT("r.Streaming.MipBias"), TEXT("r.MaxAnisotropy"),
                                     TEXT("sg.ShadowQuality"), TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"),
                                     TEXT("r.Lumen.HardwareRayTracing"), TEXT("sg.EffectsQuality"), TEXT("r.BloomQuality"), TEXT("r.AntiAliasingMethod"),
                                     TEXT("sg.ResolutionQuality"), TEXT("t.MaxFPS"), TEXT("r.VSync")};

/** The actions that get another key, and the key (none of them is bound to another action by default). */
const TCHAR* const NewKeys[][2] = {{TEXT("attackMove"), TEXT("KeyG")}, {TEXT("stop"), TEXT("KeyH")}, {TEXT("shop"), TEXT("KeyJ")}, {TEXT("cameraLock"), TEXT("KeyU")}};

struct FTally {
  int32 Held = 0;
  int32 Total = 0;
  void Note(bool bHeld, const FString& What) {
    ++Total;
    Held += bHeld ? 1 : 0;
    UE_LOG(LogCyberlaneSettings, Display, TEXT("CYBERLANE proof: %s %s"), bHeld ? TEXT("ok  ") : TEXT("FAIL"), *What);
  }
};

FString EngineValue(const TCHAR* Name) {
  const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
  return Variable ? Variable->GetString() : FString(TEXT("(none)"));
}

FString ValueOf(const UCyberlaneSettingsSubsystem& Settings, FName Id, int32 Level) {
  const TArray<FCyberlaneOption> Options = Settings.Options(Id);
  return Options.IsValidIndex(Level) ? Options[Level].Value.ToString() : FString(TEXT("(none)"));
}

void WriteGraphics(UCyberlaneSettingsSubsystem& Settings, TArray<FString>& Expected, FTally& Tally) {
  for (FName Id : UCyberlaneSettingsSubsystem::MenuOrder()) {
    const TArray<FCyberlaneOption> Options = Settings.Options(Id);
    if (Options.Num() < 2) {
      UE_LOG(LogCyberlaneSettings, Display, TEXT("CYBERLANE proof: skip %s: %d option(s) on this machine"), *Id.ToString(), Options.Num());
      continue;
    }
    const int32 Before = Settings.Level(Id);
    const int32 Next = (Settings.Chosen(Id) + 1) % Options.Num();
    Settings.Choose(Id, Next);
    const bool bWaits = Settings.Waiting(ECyberlaneApply::NextMatch).Contains(Id);
    const bool bAtOnce = Settings.Level(Id) == Next;
    Tally.Note(Settings.Chosen(Id) == Next && (bAtOnce || (bWaits && Settings.Level(Id) == Before)),
               FString::Printf(TEXT("%s: chose %s; %s"), *Id.ToString(), *Options[Next].Value.ToString(), bAtOnce ? TEXT("in force at once") : TEXT("waits for the next match")));
    Expected.Add(FString::Printf(TEXT("graphics %s %s"), *Id.ToString(), *Options[Next].Value.ToString()));
  }
  Settings.BeginMatch();
  for (FName Id : UCyberlaneSettingsSubsystem::MenuOrder()) {
    if (Settings.Options(Id).Num() >= 2) Tally.Note(Settings.Level(Id) == Settings.Chosen(Id), FString::Printf(TEXT("%s: in force after the next match began"), *Id.ToString()));
  }
  for (const TCHAR* Name : EngineValues) Expected.Add(FString::Printf(TEXT("engine %s %s"), Name, *EngineValue(Name)));
}

void CheckGraphics(const UCyberlaneSettingsSubsystem& Settings, const TArray<FString>& Expected, FTally& Tally) {
  for (const FString& Line : Expected) {
    TArray<FString> Words;
    Line.ParseIntoArrayWS(Words);
    if (Words.Num() != 3) continue;
    if (Words[0] == TEXT("graphics")) {
      const FName Id(*Words[1]);
      const FString Chosen = ValueOf(Settings, Id, Settings.Chosen(Id)), InForce = ValueOf(Settings, Id, Settings.Level(Id));
      Tally.Note(Chosen == Words[2] && InForce == Words[2], FString::Printf(TEXT("%s after the restart: chosen %s, in force %s, expected %s"), *Words[1], *Chosen, *InForce, *Words[2]));
    } else if (Words[0] == TEXT("engine")) {
      const FString Now = EngineValue(*Words[1]);
      Tally.Note(Now == Words[2], FString::Printf(TEXT("%s after the restart: %s, expected %s"), *Words[1], *Now, *Words[2]));
    }
  }
}

/**
 * The client's file store writes `<userDir>/client.json` and does not make the directory; the game hands its client
 * `Saved/User` (CyberlaneGame, ClientSubsystem.cpp). Without the directory nothing the player sets survives a restart.
 */
void NoteGameUserDir(FTally& Tally) {
  const FString GameUserDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("User"));
  Tally.Note(IFileManager::Get().DirectoryExists(*GameUserDir), FString::Printf(TEXT("the game's own client can store its settings: %s exists"), *GameUserDir));
}

#if CYBERLANE_NATIVE_CLIENT
std::unique_ptr<cl::view::Client> OpenClient(const FString& UserDir) {
  IFileManager::Get().MakeDirectory(*UserDir, true);
  cl::view::ClientConfig Config;
  Config.contentDir = TCHAR_TO_UTF8(*FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Data/content")));
  Config.userDir = TCHAR_TO_UTF8(*UserDir);
  return cl::view::Client::create(Config);
}

const cl::view::Frame& Settle(cl::view::Client& Client) {
  for (int32 Step = 0; Step < 5; ++Step) Client.advance(1.0 / 60.0);
  return Client.frame();
}

FString Text(cl::view::Text Value) {
  return UTF8_TO_TCHAR(std::string(Value).c_str());
}

/** One expected line per setting the frame lists: `toggle <id> 0|1`, `slider <id> <value>`, `choice <id> <value>`, `key <action> <code> 0|1`. */
FString Describe(const cl::view::Setting& Setting) {
  using cl::view::SettingKind;
  switch (Setting.kind) {
    case SettingKind::Toggle: return FString::Printf(TEXT("toggle %s %d"), *Text(Setting.id), Setting.on ? 1 : 0);
    case SettingKind::Slider: return FString::Printf(TEXT("slider %s %.2f"), *Text(Setting.id), Setting.value);
    case SettingKind::Choice:
      for (const cl::view::Choice& Choice : Setting.choices) {
        if (Choice.selected) return FString::Printf(TEXT("choice %s %s"), *Text(Setting.id), *Text(Choice.id));
      }
      return FString::Printf(TEXT("choice %s (none)"), *Text(Setting.id));
    case SettingKind::Key: return FString::Printf(TEXT("key %s %s %d"), *Text(Setting.id), *Text(Setting.key), Setting.shift ? 1 : 0);
    default: return FString();
  }
}

TArray<FString> Listed(const cl::view::Frame& Frame) {
  TArray<FString> Lines;
  for (const cl::view::Setting& Setting : Frame.settings.settings) {
    if (Setting.category == "scriptKeys") continue;
    const FString Line = Describe(Setting);
    if (!Line.IsEmpty()) Lines.Add(Line);
  }
  return Lines;
}

void WriteClient(const FString& UserDir, TArray<FString>& Expected, FTally& Tally) {
  using cl::view::SettingKind;
  std::unique_ptr<cl::view::Client> Client = OpenClient(UserDir);
  const cl::view::Frame& Before = Settle(*Client);
  TArray<FString> Wanted;
  for (const cl::view::Setting& Setting : Before.settings.settings) {
    const std::string Id(Setting.id);
    if (Setting.kind == SettingKind::Toggle) {
      Client->send(cl::view::SettingSet{.id = Id, .on = !Setting.on});
      Wanted.Add(FString::Printf(TEXT("toggle %s %d"), *Text(Setting.id), Setting.on ? 0 : 1));
    } else if (Setting.kind == SettingKind::Slider) {
      const float Step = Setting.step > 0.f ? Setting.step : 0.01f;
      float Target = Setting.min + FMath::RoundToFloat((Setting.max - Setting.min) * 0.7f / Step) * Step;
      if (FMath::IsNearlyEqual(Target, Setting.value, Step * 0.5f)) Target = Setting.min + FMath::RoundToFloat((Setting.max - Setting.min) * 0.3f / Step) * Step;
      Client->send(cl::view::SettingSet{.id = Id, .value = Target});
      Wanted.Add(FString::Printf(TEXT("slider %s %.2f"), *Text(Setting.id), Target));
    } else if (Setting.kind == SettingKind::Choice) {
      for (const cl::view::Choice& Choice : Setting.choices) {
        if (Choice.selected || !Choice.enabled) continue;
        Client->send(cl::view::SettingSet{.id = Id, .choice = std::string(Choice.id)});
        Wanted.Add(FString::Printf(TEXT("choice %s %s"), *Text(Setting.id), *Text(Choice.id)));
        break;
      }
    }
  }
  for (const auto& Pair : NewKeys) {
    Client->send(cl::view::KeyBind{.action = TCHAR_TO_UTF8(Pair[0]), .key = TCHAR_TO_UTF8(Pair[1]), .shift = false});
    Wanted.Add(FString::Printf(TEXT("key %s %s 0"), Pair[0], Pair[1]));
  }
  const cl::view::Frame& After = Settle(*Client);
  const TArray<FString> Now = Listed(After);
  for (const FString& Line : Wanted) {
    Tally.Note(Now.Contains(Line), FString::Printf(TEXT("client, the next frame: %s"), *Line));
    Expected.Add(TEXT("client ") + Line);
  }
}

void CheckClient(const FString& UserDir, const TArray<FString>& Expected, FTally& Tally) {
  std::unique_ptr<cl::view::Client> Client = OpenClient(UserDir);
  const TArray<FString> Now = Listed(Settle(*Client));
  for (const FString& Line : Expected) {
    if (!Line.StartsWith(TEXT("client "))) continue;
    const FString Wanted = Line.RightChop(7);
    Tally.Note(Now.Contains(Wanted), FString::Printf(TEXT("client after the restart: %s"), *Wanted));
  }
}
#endif

void Run(const TArray<FString>& Args, UWorld* World) {
  UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
  UCyberlaneSettingsSubsystem* Settings = Game ? Game->GetSubsystem<UCyberlaneSettingsSubsystem>() : nullptr;
  if (!Settings || Args.IsEmpty() || (Args[0] != TEXT("write") && Args[0] != TEXT("check"))) {
    UE_LOG(LogCyberlaneSettings, Error, TEXT("CYBERLANE proof: usage Cyberlane.Settings.Proof write|check [directory], in a running game"));
    return;
  }
  const FString Dir = FPaths::ConvertRelativePathToFull(Args.Num() > 1 ? Args[1] : FPaths::ProjectSavedDir() / TEXT("SettingsProof"));
  const FString ExpectedFile = Dir / TEXT("expected.txt");
  FTally Tally;
  TArray<FString> Expected;
  if (Args[0] == TEXT("write")) {
    WriteGraphics(*Settings, Expected, Tally);
    NoteGameUserDir(Tally);
#if CYBERLANE_NATIVE_CLIENT
    WriteClient(Dir / TEXT("user"), Expected, Tally);
#else
    UE_LOG(LogCyberlaneSettings, Warning, TEXT("CYBERLANE proof: this build does not link native/client; the client's settings are not part of the run"));
#endif
    FFileHelper::SaveStringArrayToFile(Expected, *ExpectedFile);
  } else {
    if (!FFileHelper::LoadFileToStringArray(Expected, *ExpectedFile)) {
      UE_LOG(LogCyberlaneSettings, Error, TEXT("CYBERLANE proof: %s is missing; run the write step first"), *ExpectedFile);
      return;
    }
    CheckGraphics(*Settings, Expected, Tally);
    NoteGameUserDir(Tally);
#if CYBERLANE_NATIVE_CLIENT
    CheckClient(Dir / TEXT("user"), Expected, Tally);
#endif
  }
  UE_LOG(LogCyberlaneSettings, Display, TEXT("CYBERLANE proof: %s: %d of %d held%s"), *Args[0], Tally.Held, Tally.Total, Tally.Held == Tally.Total ? TEXT("") : TEXT(" - FAILED"));
}

FAutoConsoleCommandWithWorldAndArgs Command(TEXT("Cyberlane.Settings.Proof"), TEXT("write|check [directory]: change every setting and read it back after a restart"),
                                            FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Run));
}  // namespace RestartProof
#endif  // !UE_BUILD_SHIPPING
