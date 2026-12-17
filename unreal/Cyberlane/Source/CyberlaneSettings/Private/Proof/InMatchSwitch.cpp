// `Cyberlane.Settings.Switch <directory> [settle seconds]`: a change made inside a running match is in force at
// once. Started with the game (`-ExecCmds="Cyberlane.Settings.Switch <dir>"`, a played match on screen), it waits for
// the world to settle (16 s by default), then chooses the presets Ultra, Low, Medium, High and Ultra again, three
// seconds apart, as the graphics panel does (ChoosePreset). After each choice it writes the frames 1, 3 and 10 frames
// later and one 2.5 s later as `<dir>/<n>-<preset>-f01.png`, `-f03`, `-f10`, `-later`, and the game ends. Only what
// applies now changes inside a match (the settings applying with the next match wait, as they must).
// A trial's tool: not part of a shipped game.
#if !UE_BUILD_SHIPPING

#include "CyberlaneSettingsLog.h"
#include "CyberlaneSettingsSubsystem.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "PresetNames.h"
#include "UnrealClient.h"

namespace InMatchSwitch {
constexpr ECyberlanePreset Plan[] = {ECyberlanePreset::Ultra, ECyberlanePreset::Low, ECyberlanePreset::Medium, ECyberlanePreset::High, ECyberlanePreset::Ultra};
/** The frames after a choice that are written, counted in drawn frames. */
constexpr uint64 FramesAfter[] = {1, 3, 10};
constexpr double StepSeconds = 3.0;
constexpr double LaterSeconds = 2.5;

/** The one run of a game process: where it stands in the plan. */
struct FRun {
  TWeakObjectPtr<UCyberlaneSettingsSubsystem> Settings;
  FString Dir;
  double SettleSeconds = 16.0;
  double Clock = 0.0;
  int32 Step = -1;
  double ChosenAt = 0.0;
  uint64 ChosenFrame = 0;
  int32 FramesTaken = 0;
  bool bLaterTaken = false;
};

void Shot(const FRun& Run, const FString& When) {
  const FString File = Run.Dir / FString::Printf(TEXT("%d-%s-%s.png"), Run.Step, PresetNames::Of(Plan[Run.Step]), *When);
  FScreenshotRequest::RequestScreenshot(File, false, false);
  UE_LOG(LogCyberlaneSettings, Display, TEXT("CYBERLANE switch: frame %llu, %.2f s after the choice: %s"), static_cast<unsigned long long>(GFrameCounter), Run.Clock - Run.ChosenAt, *File);
}

/** One engine tick; false once the plan is through (the ticker is removed then). */
bool Tick(FRun& Run, float DeltaSeconds) {
  UCyberlaneSettingsSubsystem* Settings = Run.Settings.Get();
  if (!Settings) return false;
  Run.Clock += DeltaSeconds;
  // The next choice once every frame of this one is written (a first switch to traced light can stall a few frames).
  const bool bDue = Run.Step < 0 ? Run.Clock >= Run.SettleSeconds : Run.bLaterTaken && Run.Clock - Run.ChosenAt >= StepSeconds;
  if (bDue) {
    if (++Run.Step >= UE_ARRAY_COUNT(Plan)) {
      UE_LOG(LogCyberlaneSettings, Display, TEXT("CYBERLANE switch: done"));
      FPlatformMisc::RequestExit(false);
      return false;
    }
    Settings->ChoosePreset(Plan[Run.Step]);
    Run.ChosenAt = Run.Clock;
    Run.ChosenFrame = GFrameCounter;
    Run.FramesTaken = 0;
    Run.bLaterTaken = false;
    UE_LOG(LogCyberlaneSettings, Display, TEXT("CYBERLANE switch: frame %llu, preset %s chosen; in force now: shadows %d, light %d, bloom %d, anti-aliasing %d, scale %d"),
           static_cast<unsigned long long>(GFrameCounter), PresetNames::Of(Plan[Run.Step]), Settings->Level(TEXT("world.shadows")),
           Settings->Level(TEXT("world.light")), Settings->Level(TEXT("post.bloom")), Settings->Level(TEXT("post.antialias")), Settings->Level(TEXT("display.scale")));
    return true;
  }
  if (Run.Step < 0) return true;
  if (Run.FramesTaken < UE_ARRAY_COUNT(FramesAfter) && GFrameCounter - Run.ChosenFrame >= FramesAfter[Run.FramesTaken]) {
    Shot(Run, FString::Printf(TEXT("f%02llu"), static_cast<unsigned long long>(FramesAfter[Run.FramesTaken])));
    ++Run.FramesTaken;
  } else if (Run.FramesTaken == UE_ARRAY_COUNT(FramesAfter) && !Run.bLaterTaken && Run.Clock - Run.ChosenAt >= LaterSeconds) {
    Shot(Run, TEXT("later"));
    Run.bLaterTaken = true;
  }
  return true;
}

void Start(const TArray<FString>& Args, UWorld* World) {
  UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
  UCyberlaneSettingsSubsystem* Settings = Game ? Game->GetSubsystem<UCyberlaneSettingsSubsystem>() : nullptr;
  if (!Settings || Args.IsEmpty()) {
    UE_LOG(LogCyberlaneSettings, Error, TEXT("CYBERLANE switch: usage Cyberlane.Settings.Switch <directory> [settle seconds], in a running game"));
    return;
  }
  TSharedRef<FRun> Run = MakeShared<FRun>();
  Run->Settings = Settings;
  Run->Dir = FPaths::ConvertRelativePathToFull(Args[0]);
  if (Args.Num() > 1) Run->SettleSeconds = FCString::Atod(*Args[1]);
  FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Run](float DeltaSeconds) { return Tick(*Run, DeltaSeconds); }));
}

FAutoConsoleCommandWithWorldAndArgs Command(TEXT("Cyberlane.Settings.Switch"), TEXT("<directory> [settle seconds]: presets chosen inside a running match, frames after each"),
                                            FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Start));
}  // namespace InMatchSwitch
#endif  // !UE_BUILD_SHIPPING
