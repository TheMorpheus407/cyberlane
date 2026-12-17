#include "ScreenFlow.h"
#include "ContentStreaming.h"
#include "CyberlaneAudioSubsystem.h"
#include "CyberlaneFigureTable.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneFxSubsystem.h"
#include "CyberlaneSettingsSubsystem.h"
#include "CyberlaneWorldSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneFlow, Log, All);

using namespace cl::view;

namespace {
constexpr int32 kWarmFrames = 12;
/** The row behind the card stands at least this long (warmStand.ts, STAND_FRAMES). */
constexpr int32 kStandFrames = 4;
/**
 * The loading card and the match's music come first: the stems and beds start with the card's first frame and rise
 * per game frame over 0.35 s and 0.45 s (MusicPlayer.cpp), and the build holds the game for seconds. Built from the
 * third frame, the first eight seconds of the loading were 6 dB quieter than its end.
 */
constexpr double kBeforeBuild = 0.6;
/** How long a frame behind the card waits for the view's streaming requests (FCyberlaneLoadWatch::StreamIn). */
constexpr float kStreamSlice = 0.1f;
/** After ready the flow keeps watching for this long and says what came late (the proof that nothing did). */
constexpr double kWatchSeconds = 12.0;
/**
 * The proof's switch, -CyberlaneLoadingBefore: the loading as it was before (the build in the third frame,
 * the roster and the three Drones one per frame, twelve frames and a steady frame time, then ready), so that one build
 * measures a match's start before and after under the same load of the machine. Hud/HudElement.cpp reads it too.
 */
bool Before() {
  static const bool bBefore = FParse::Param(FCommandLine::Get(), TEXT("CyberlaneLoadingBefore"));
  return bBefore;
}

const TCHAR* ScreenName(Screen Value) {
  switch (Value) {
    case Screen::Boot: return TEXT("Boot");
    case Screen::Home: return TEXT("Home");
    case Screen::Room: return TEXT("Room");
    case Screen::Loading: return TEXT("Loading");
    case Screen::Match: return TEXT("Match");
    default: return TEXT("Result");
  }
}
const TCHAR* StepName(FCyberlaneScreenFlow::EStep Step) {
  using EStep = FCyberlaneScreenFlow::EStep;
  switch (Step) {
    case EStep::Wait: return TEXT("wait");
    case EStep::Build: return TEXT("build");
    case EStep::Models: return TEXT("models");
    case EStep::Stand: return TEXT("stand");
    case EStep::Settle: return TEXT("settle");
    case EStep::Warm: return TEXT("warm");
    default: return TEXT("ready");
  }
}
float Part(int32 Done, int32 Total) { return Total > 0 ? FMath::Clamp(static_cast<float>(Done) / Total, 0.f, 1.f) : 1.f; }
FName NameOf(cl::view::Text Value) { return FName(UTF8_TO_TCHAR(std::string(Value).c_str())); }
}  // namespace

void FCyberlaneScreenFlow::FSteady::Add(double DeltaSeconds) {
  Mean = Mean <= 0.0 ? DeltaSeconds : Mean + (DeltaSeconds - Mean) * 0.15;
  Held = FMath::Abs(DeltaSeconds - Mean) <= 0.25 * Mean ? Held + DeltaSeconds : 0.0;
}

float FCyberlaneScreenFlow::Share(const FParts& P) {
  const float Sum = 0.05f * P.Sounds + 0.15f * P.Built + 0.15f * P.Models + 0.05f * P.Pictures + 0.30f * P.Pipelines + 0.10f * P.Textures + 0.10f * P.Warm + 0.10f * P.Settled;
  return FMath::Clamp(FMath::RoundToFloat(Sum * 1000.f) / 1000.f, 0.f, 1.f);
}

FString FCyberlaneScreenFlow::SceneFile(const FString& MapId) {
  FString File;
  if (FParse::Value(FCommandLine::Get(), TEXT("CyberlaneScene="), File)) return File.Replace(TEXT("{map}"), *MapId);
  for (const FString& Root : {FPaths::ProjectDir(), FPaths::LaunchDir(), FPaths::ProjectDir() / TEXT("..")}) {
    File = Root / TEXT("Scenes") / (MapId + TEXT(".json"));
    if (FPaths::FileExists(File)) return File;
  }
  // A package started without a launcher (Windows: its own executable) has the scene the Linux launcher would hand
  // over as Scenes/default.json (Build/ship/package_windows.sh).
  for (const FString& Root : {FPaths::ProjectDir(), FPaths::ProjectDir() / TEXT("..")}) {
    File = Root / TEXT("Scenes/default.json");
    if (FPaths::FileExists(File)) return File;
  }
  return FString();
}

void FCyberlaneScreenFlow::Begin() {
  Step = EStep::Wait;
  FramesHere = 0;
  Warm = 0;
  Loaded = 0;
  StandFrames = 0;
  SinceReport = SinceSaid = 0.0;
  QuietSince = -1.0;
  Arrived = -1;
  Least = MAX_int32;
  PeakPipelines = PeakTextures = 0;
  Pending = FCyberlaneLoadPending();
  Watch.Reset();
  bReady = false;
  ToLoad.Reset();
  Steady = FSteady();
}

void FCyberlaneScreenFlow::Enter(EStep Next, double Now) {
  UE_LOG(LogCyberlaneFlow, Display, TEXT("CYBERLANE flow: %s took %.2f s (%.2f s since the loading began, frame %d)"), StepName(Step), Now - StepAt, Now - BeganAt, FramesHere);
  Step = Next;
  StepAt = MovedAt = Now;
  Least = MAX_int32;
}

void FCyberlaneScreenFlow::EndStand(UWorld& World) {
  if (bStand) {
    World.GetSubsystem<UCyberlaneFiguresSubsystem>()->EndWarmStand();
    World.GetSubsystem<UCyberlaneFxSubsystem>()->WarmPools(false, StandAt);
    bStand = false;
  }
  if (bHurried) {
    FCyberlaneLoadWatch::Hurry(false);
    bHurried = false;
  }
}

void FCyberlaneScreenFlow::Update(UWorld& World, const Frame& Frame, double DeltaSeconds, const FVector2D& Focus, TFunctionRef<void(const Intent&)> Send) {
  const double Now = FPlatformTime::Seconds();
  if (Frame.screen != Seen) {
    UE_LOG(LogCyberlaneFlow, Display, TEXT("CYBERLANE screen %s -> %s"), ScreenName(Seen), ScreenName(Frame.screen));
    // A control that was clicked holds the keyboard; when its screen goes, the match's keys must not depend on it.
    if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
    // A match's loading starts: the settings that apply with the next match take force (Settings.md).
    if (Frame.screen == Screen::Loading)
      if (UGameInstance* Instance = World.GetGameInstance())
        if (UCyberlaneSettingsSubsystem* Settings = Instance->GetSubsystem<UCyberlaneSettingsSubsystem>()) Settings->BeginMatch();
    if (Frame.screen == Screen::Loading || (Frame.screen == Screen::Match && Seen != Screen::Loading)) {
      EndStand(World);
      Begin();
      // Another map than the one that stands: it is taken down and built anew (LoadScene unloads first).
      const UCyberlaneWorldSubsystem* Standing = World.GetSubsystem<UCyberlaneWorldSubsystem>();
      if (bBuilt && (!Standing->IsLoaded() || Standing->MapId != FString(UTF8_TO_TCHAR(std::string(Frame.map.id).c_str())))) bBuilt = false;
    }
    // Back in the menus: what the loading kept in memory for the match goes with it.
    if (Frame.screen == Screen::Home || Frame.screen == Screen::Room) {
      EndStand(World);
      Assets.Release();
    }
    Seen = Frame.screen;
  }
  const bool bLoading = Frame.screen == Screen::Loading;
  // The card is gone before the loading was through (the server stopped waiting): nothing stands in the open.
  if (!bLoading && bStand) EndStand(World);
  if (bReady) {
    // After ready nothing should arrive any more. What does is said, once a second: the proof's own measure.
    if (WatchUntil > 0.0 && Now >= WatchNext && (bLoading || Frame.screen == Screen::Match)) {
      WatchNext = Now + 1.0;
      const FCyberlaneLoadPending Late = FCyberlaneLoadWatch::MeasureQueues();
      if (Late.Pipelines + Late.Shaders + Late.Packages > 0) {
        ++LateSeen;
        UE_LOG(LogCyberlaneFlow, Display, TEXT("CYBERLANE flow: %.1f s after ready: %d pipelines, %d shader jobs, %d packages, %d textures still coming"),
               Now - (WatchUntil - kWatchSeconds), Late.Pipelines, Late.Shaders, Late.Packages, Late.Textures);
      }
      if (Now >= WatchUntil) {
        UE_LOG(LogCyberlaneFlow, Display, TEXT("CYBERLANE flow: in the %.0f s after ready %d of the measures found a pipeline, a shader job or a package still coming"), kWatchSeconds, LateSeen);
        WatchUntil = 0.0;
      }
    }
    return;
  }
  if (!bLoading && Frame.screen != Screen::Match) return;
  if (++FramesHere == 1) BeganAt = StepAt = MovedAt = Now;
  UCyberlaneWorldSubsystem* Map = World.GetSubsystem<UCyberlaneWorldSubsystem>();
  UCyberlaneFiguresSubsystem* Figures = World.GetSubsystem<UCyberlaneFiguresSubsystem>();
  UCyberlaneFxSubsystem* Fx = World.GetSubsystem<UCyberlaneFxSubsystem>();

  // In the background from the first frame: the match's sounds (the Audio module starts them with the frame) and the
  // interface's pictures and the effects' materials.
  int32 SoundsDone = 0, SoundsTotal = 0;
  World.GetSubsystem<UCyberlaneAudioSubsystem>()->PreloadProgress(SoundsDone, SoundsTotal);
  if (!Before() && !Assets.IsRequested()) Assets.Request();
  const bool bRest = SoundsDone >= SoundsTotal && Assets.NumDone() >= Assets.NumTotal();

  bool bNowReady = false;
  switch (Step) {
    case EStep::Wait:
      // A match that already runs (a late join) is not kept waiting for a card.
      if (bLoading && (FramesHere < 3 || (!Before() && Now - BeganAt < kBeforeBuild))) break;
      Enter(EStep::Build, Now);
      [[fallthrough]];
    case EStep::Build: {
      const FString MapId = FString(UTF8_TO_TCHAR(std::string(Frame.map.id).c_str()));
      const FString File = SceneFile(MapId);
      if (Map->IsLoaded() && (Map->MapId == MapId || BuiltFile == File)) {
        UE_LOG(LogCyberlaneFlow, Display, TEXT("CYBERLANE flow: the world of %s stands already"), *MapId);
      } else if (File.IsEmpty() || !Map->LoadScene(File)) {
        UE_LOG(LogCyberlaneFlow, Error, TEXT("CYBERLANE flow: no scene for map %s (%s): the match is drawn on an empty world"), *MapId,
               File.IsEmpty() ? TEXT("-CyberlaneScene= or Scenes/<map>.json") : *File);
      } else {
        UE_LOG(LogCyberlaneFlow, Display, TEXT("CYBERLANE flow: world of %s built from %s in %.1f s"), *MapId, *File, FPlatformTime::Seconds() - Now);
        BuiltFile = File;
      }
      bBuilt = true;
      // The roster's figures and every Drone, neutral and structure the figure table knows: a camp seen for the first
      // time five minutes in brings no model, no pipeline and no texture with it.
      for (const Player& P : Frame.players) ToLoad.AddUnique(TPair<int32, FName>(0, NameOf(P.figure)));
      TArray<FName> Names;
      if (Before()) Names = {FName("melee"), FName("ranged"), FName("siege")};
      else FCyberlaneFigureTable::Get().UnitSubtypes(Names);
      Names.Sort(FNameLexicalLess());
      for (FName Unit : Names) ToLoad.Add(TPair<int32, FName>(1, Unit));
      Names.Reset();
      if (Before()) Names = {FName("outer"), FName("gate"), FName("core")};
      else FCyberlaneFigureTable::Get().StructureKinds(Names);
      Names.Sort(FNameLexicalLess());
      for (FName Kind : Names) ToLoad.Add(TPair<int32, FName>(2, Kind));
      // The build held this thread: the time it took is no stall.
      Enter(EStep::Models, FPlatformTime::Seconds());
      break;
    }
    case EStep::Models:
      if (Loaded < ToLoad.Num()) {
        Figures->Preload(ToLoad[Loaded].Key, ToLoad[Loaded].Value);
        ++Loaded;
      }
      if (Loaded >= ToLoad.Num()) Enter(EStep::Stand, Now);
      break;
    case EStep::Stand:
      if (Before()) {
        Enter(EStep::Warm, Now);
        break;
      }
      // Everything a match draws stands behind the card from here on (the HUD's elements show from the loading on by
      // their own rule, Hud/HudElement.cpp). A match that already runs has no card to stand behind.
      if (bLoading) {
        StandAt = Focus;
        Figures->WarmStand(ToLoad, StandAt);
        const int32 Pools = Fx->WarmPools(true, StandAt);
        bStand = true;
        UE_LOG(LogCyberlaneFlow, Display, TEXT("CYBERLANE flow: behind the card at %.1f/%.1f: %d models in a row, %d effect pools"), StandAt.X, StandAt.Y, Figures->NumWarmStand(), Pools);
      }
      FCyberlaneLoadWatch::Hurry(true);
      bHurried = true;
      StandFrames = 0;
      QuietSince = -1.0;
      Enter(EStep::Settle, Now);
      break;
    case EStep::Settle: {
      ++StandFrames;
      Pending = Watch.Measure(World);
      PeakPipelines = FMath::Max(PeakPipelines, Pending.Pipelines + Pending.Shaders);
      PeakTextures = FMath::Max(PeakTextures, Pending.Textures);
      // Once nothing else is coming: every streaming request of the drawn view is made and waited for, a slice per
      // frame, until none is under way (the count before that is only what happens to be moving).
      const bool bOthers = StandFrames >= kStandFrames && bRest && Pending.Pipelines == 0 && Pending.Shaders == 0 && Pending.Packages == 0;
      if (bOthers) Pending.Textures = FCyberlaneLoadWatch::StreamIn(kStreamSlice);
      const bool bQuiet = bOthers && Pending.Textures == 0;
      QuietSince = !bQuiet ? -1.0 : QuietSince < 0.0 ? Now : QuietSince;
      if (bQuiet && Now - QuietSince >= QuietSeconds) {
        IRenderAssetStreamingManager& Streamer = IStreamingManager::Get().GetRenderAssetStreamingManager();
        UE_LOG(LogCyberlaneFlow, Display,
               TEXT("CYBERLANE flow: settled: at most %d pipelines and shader jobs and %d streaming requests were pending at once; the view's textures and meshes take %lld MB of a pool of %lld MB (%lld MB over)"),
               PeakPipelines, PeakTextures, Streamer.GetRequiredPoolSize() >> 20, Streamer.GetPoolSize() >> 20, Streamer.GetMemoryOverBudget() >> 20);
        // The row goes; the match's own view is what the last frames warm.
        if (bStand) {
          Figures->EndWarmStand();
          Fx->WarmPools(false, StandAt);
          bStand = false;
        }
        // What the loading left behind (the row's bodies, what the loads replaced) is collected now, behind the card,
        // and not by the engine's next periodic collection: that one fell a few seconds into the match as one frame of
        // half a second (three runs of three), and after a full purge the next is a minute away.
        if (GEngine) GEngine->ForceGarbageCollection(true);
        Warm = 0;
        Steady = FSteady();
        Enter(EStep::Warm, Now);
      }
      break;
    }
    case EStep::Warm: {
      if (!Before()) Pending = Watch.Measure(World);
      if (Pending.Pipelines + Pending.Shaders + Pending.Packages > 0) {
        // Something still arrived: the frames count from its end.
        Warm = 0;
        Steady = FSteady();
      } else {
        Warm = FMath::Min(kWarmFrames, Warm + 1);
        Steady.Add(DeltaSeconds);
      }
      bNowReady = Warm >= kWarmFrames && Steady.IsSteady();
      break;
    }
    default: break;
  }

  // What arrives keeps the loading waiting; a part that never settles does not hold the match for ever.
  const int32 ArrivedNow = Loaded + SoundsDone + Assets.NumDone() + Warm;
  const int32 Sum = Step == EStep::Settle || Step == EStep::Warm ? Pending.Sum() : MAX_int32;
  if (ArrivedNow != Arrived || Sum < Least) MovedAt = Now;
  Arrived = ArrivedNow;
  Least = FMath::Min(Least, Sum);
  if (!bNowReady && bBuilt && !Before() && Now - MovedAt > StallSeconds) {
    UE_LOG(LogCyberlaneFlow, Warning,
           TEXT("CYBERLANE flow: nothing arrived for %.0f s in step %s, the loading goes on with what is there: %d pipelines, %d shader jobs, %d textures, %d packages pending, sounds %d of %d, pictures %d of %d, frame time %s"),
           StallSeconds, StepName(Step), Pending.Pipelines, Pending.Shaders, Pending.Textures, Pending.Packages, SoundsDone, SoundsTotal, Assets.NumDone(), Assets.NumTotal(),
           Steady.IsSteady() ? TEXT("steady") : TEXT("not steady"));
    bNowReady = true;
  }

  FParts Parts;
  Parts.Sounds = Part(SoundsDone, SoundsTotal);
  Parts.Built = bBuilt ? 1.f : 0.f;
  Parts.Models = bBuilt ? Part(Loaded, ToLoad.Num()) : 0.f;
  Parts.Pictures = Part(Assets.NumDone(), Assets.NumTotal());
  const bool bSettled = Step == EStep::Warm || Step == EStep::Ready || bNowReady;
  Parts.Pipelines = bSettled ? 1.f : Step != EStep::Settle || PeakPipelines == 0 ? 0.f : 1.f - static_cast<float>(Pending.Pipelines + Pending.Shaders) / PeakPipelines;
  Parts.Textures = bSettled ? 1.f : Step != EStep::Settle || PeakTextures == 0 ? 0.f : 1.f - static_cast<float>(Pending.Textures) / PeakTextures;
  Parts.Warm = bNowReady ? 1.f : static_cast<float>(Warm) / kWarmFrames;
  Parts.Settled = bNowReady ? 1.f : 0.f;

  SinceReport += DeltaSeconds;
  SinceSaid += DeltaSeconds;
  if (bLoading && (SinceReport >= 0.1 || bNowReady)) {
    SinceReport = 0.0;
    LoadingProgress Progress;
    Progress.modelsDone = Loaded;
    Progress.modelsTotal = ToLoad.Num();
    Progress.soundsDone = SoundsDone;
    Progress.soundsTotal = SoundsTotal;
    Progress.built = Parts.Built;
    Progress.warm = Parts.Warm;
    Progress.settled = Before() ? Steady.IsSteady() : bNowReady;
    Progress.ready = bNowReady;
    Progress.share = Before() ? -1.f : Share(Parts);
    const FString Detail = bNowReady                               ? FString(TEXT("Ready"))
                           : !bBuilt                               ? FString(TEXT("Building the city"))
                           : Step == EStep::Models                 ? FString::Printf(TEXT("Loading models · %d of %d"), Loaded, ToLoad.Num())
                           : Step == EStep::Warm                   ? FString(TEXT("Drawing the match"))
                           : Pending.Pipelines + Pending.Shaders > 0 ? FString::Printf(TEXT("Preparing shaders · %d left"), Pending.Pipelines + Pending.Shaders)
                           : SoundsDone < SoundsTotal              ? FString::Printf(TEXT("Loading sounds · %d of %d"), SoundsDone, SoundsTotal)
                           : Pending.Textures > 0                  ? FString::Printf(TEXT("Loading textures · %d left"), Pending.Textures)
                                                                   : FString(TEXT("Drawing the match"));
    Progress.detail = TCHAR_TO_UTF8(*Detail);
    Send(Progress);
  }
  if (Step == EStep::Settle && SinceSaid >= 0.5) {
    SinceSaid = 0.0;
    UE_LOG(LogCyberlaneFlow, Display, TEXT("CYBERLANE flow: %.1f s: %d pipelines, %d shader jobs, %d textures, %d packages pending; sounds %d of %d, pictures %d of %d; bar %.0f %%"),
           Now - BeganAt, Pending.Pipelines, Pending.Shaders, Pending.Textures, Pending.Packages, SoundsDone, SoundsTotal, Assets.NumDone(), Assets.NumTotal(), Share(Parts) * 100.f);
  }
  if (bNowReady) {
    Enter(EStep::Ready, Now);
    EndStand(World);
    WatchUntil = Now + kWatchSeconds;
    WatchNext = Now + 1.0;
    LateSeen = 0;
    UE_LOG(LogCyberlaneFlow, Display, TEXT("CYBERLANE flow: ready after %d frames and %.1f s (%d models, %d sounds, %d pictures and effect materials, frame time %.1f ms)"), FramesHere,
           Now - BeganAt, ToLoad.Num(), SoundsTotal, Assets.NumTotal(), Steady.Mean * 1000.0);
  }
  bReady = bNowReady;
}
