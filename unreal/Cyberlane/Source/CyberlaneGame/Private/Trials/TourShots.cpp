// A tour of camera places over the map with one still at each, for checking how every object of the scene is
// drawn where it stands (a trial's tool, never part of a played game): it does nothing unless the game is started with
//
//   -CyberlaneTour=<file>            lines "<name> <x> <y> [<distance> [<pitch>]]" in map metres; without distance
//                                    and pitch the stop is the match camera, with them a close view
//   -CyberlaneTourOut=<directory>    one still <name>.png per stop
//   [-CyberlaneTourSettle=<seconds>] real seconds the camera rests at a stop before its still (default 3)
//   [-CyberlaneTourWarmup=<seconds>] real seconds before the first stop (default 14)
//   [-CyberlaneTourExec=<a;b>]       console commands run once after the last still (ListTextures, ...)
//
// It works on a staged scene (-CyberlaneScene) and over a recorded match (-CyberlaneReplay; the camera is unlocked
// and the match goes on while the tour runs). Per stop it logs the mean frame time while the camera rested and what
// the texture streamer holds, wants and lacks, so that a still can be read beside its numbers.
#include "ContentStreaming.h"
#include "CoreMinimal.h"
#include "CyberlaneCameraRig.h"
#include "CyberlaneClientSubsystem.h"
#include "CyberlaneMatchSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderCore.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneTour, Log, All);

namespace {
struct FTourStop {
  FString Name;
  double X = 0, Y = 0, Distance = 0, Pitch = 0;
  bool bClose = false;
};

struct FTourShots {
  TArray<FTourStop> Stops;
  FString Out, Exec;
  double Settle = 3, Warmup = 14, Elapsed = 0, AtStop = 0, FrameSum = 0, EndAt = -1;
  int32 Index = -1, Frames = 0, After = 0;
  bool bUnlocked = false, bAsked = false;

  void Tick(UWorld* World, float DeltaSeconds) {
    if (!World || !World->IsGameWorld()) return;
    UCyberlaneMatchSubsystem* Match = World->GetSubsystem<UCyberlaneMatchSubsystem>();
    if (!Match) return;
    ACyberlaneCameraRig* Rig = Match->Rig();
    if (!Rig) return;
    if (Match->HasClient() && !Match->IsWorldBuilt()) return;
    Elapsed += DeltaSeconds;
    if (EndAt >= 0) {
      if (Elapsed >= EndAt) FPlatformMisc::RequestExit(false);
      return;
    }
    if (Match->HasClient() && !bUnlocked) {
      cl::view::SettingSet Lock;
      Lock.id = "cameraLocked";
      Lock.on = false;
      Match->Send(Lock);
      bUnlocked = true;
    }
    if (Index < 0) {
      if (Elapsed < Warmup) { Pose(Rig, Stops[0]); return; }
      Index = 0;
      AtStop = 0; FrameSum = 0; Frames = 0; After = 0; bAsked = false;
    }
    const FTourStop& Stop = Stops[Index];
    Pose(Rig, Stop);
    AtStop += DeltaSeconds;
    if (AtStop > Settle * 0.4) { FrameSum += DeltaSeconds; ++Frames; }
    if (!bAsked && AtStop >= Settle) {
      FScreenshotRequest::RequestScreenshot(Out / Stop.Name + TEXT(".png"), false, false);
      bAsked = true;
      const IRenderAssetStreamingManager& Streamer = IStreamingManager::Get().GetRenderAssetStreamingManager();
      const double Mb = 1.0 / (1024.0 * 1024.0);
      UE_LOG(LogCyberlaneTour, Display, TEXT("CYBERLANE tour: %s at %.1f/%.1f frame %.2f ms; streaming pool %.0f MB, required %.0f MB, over budget %.0f MB, most ever required %.0f MB"),
             *Stop.Name, Stop.X, Stop.Y, Frames ? 1000.0 * FrameSum / Frames : 0.0, Streamer.GetPoolSize() * Mb, Streamer.GetRequiredPoolSize() * Mb,
             Streamer.GetMemoryOverBudget() * Mb, Streamer.GetMaxEverRequired() * Mb);
      return;
    }
    // The still is the frame after the request; the next stop starts three frames later.
    if (bAsked && ++After >= 3) {
      if (++Index >= Stops.Num()) {
        TArray<FString> Commands;
        Exec.ParseIntoArray(Commands, TEXT(";"));
        for (const FString& Command : Commands) GEngine->Exec(World, *Command);
        UE_LOG(LogCyberlaneTour, Display, TEXT("CYBERLANE tour: %d stills"), Stops.Num());
        EndAt = Elapsed + 2.0;
        Index = Stops.Num() - 1;
        return;
      }
      AtStop = 0; FrameSum = 0; Frames = 0; After = 0; bAsked = false;
    }
  }

  static void Pose(ACyberlaneCameraRig* Rig, const FTourStop& Stop) {
    if (Stop.bClose) Rig->DebugPose(Stop.Pitch, CyberlaneCamera::FovDegrees, Stop.Distance);
    else Rig->DebugPose(TOptional<double>());
    Rig->JumpTo(Stop.X, Stop.Y);
  }
};

FDelayedAutoRegisterHelper GRegisterTourShots(EDelayedRegisterRunPhase::EndOfEngineInit, [] {
  FString File;
  if (!FParse::Value(FCommandLine::Get(), TEXT("CyberlaneTour="), File)) return;
  TArray<FString> Lines;
  if (!FFileHelper::LoadFileToStringArray(Lines, *File)) {
    UE_LOG(LogCyberlaneTour, Error, TEXT("CYBERLANE tour: unreadable %s"), *File);
    return;
  }
  TSharedRef<FTourShots> Tour = MakeShared<FTourShots>();
  for (const FString& Line : Lines) {
    TArray<FString> P;
    Line.TrimStartAndEnd().ParseIntoArrayWS(P);
    if (P.Num() < 3 || P[0].StartsWith(TEXT("#"))) continue;
    FTourStop Stop;
    Stop.Name = P[0];
    Stop.X = FCString::Atod(*P[1]);
    Stop.Y = FCString::Atod(*P[2]);
    if (P.Num() > 3) {
      Stop.bClose = true;
      Stop.Distance = FCString::Atod(*P[3]);
      Stop.Pitch = P.Num() > 4 ? FCString::Atod(*P[4]) : CyberlaneCamera::PitchDegrees;
    }
    Tour->Stops.Add(Stop);
  }
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneTourOut="), Tour->Out);
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneTourSettle="), Tour->Settle);
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneTourWarmup="), Tour->Warmup);
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneTourExec="), Tour->Exec, false);
  if (!Tour->Stops.Num() || Tour->Out.IsEmpty()) return;
  UE_LOG(LogCyberlaneTour, Display, TEXT("CYBERLANE tour: %d stops from %s"), Tour->Stops.Num(), *File);
  FWorldDelegates::OnWorldPostActorTick.AddLambda([Tour](UWorld* World, ELevelTick, float DeltaSeconds) { Tour->Tick(World, DeltaSeconds); });
});
}  // namespace
