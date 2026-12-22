// A row of stills over a stretch of a recorded match, for contact sheets of motion (a trial's tool, never part of
// a played game): it does nothing unless the game is started with
//
//   -CyberlaneReplay=<file> -CyberlaneReplayAt=<from> -CyberlaneShot=<base>.png
//   -CyberlaneSequence=<from>,<to>,<step>     match seconds; one still each step, <base>-<match milliseconds>.png
//   [-CyberlaneWatch=<entity id>]             whom the camera keeps in its middle (default: the seat's own Operative)
//   [-CyberlaneClose=<pitch>,<distance>]      a close view instead of the match camera (degrees, metres)
//   [-CyberlaneSequenceWarmup=<seconds>]      real seconds for the world to settle before the stretch (default 14)
//
// It registers itself (no other file knows it), seeks the recording two seconds before <from>, and after the last
// still it ends the game. The stretch runs at a fixed step of 1/120 s per frame, however long a still takes to write. The camera is moved after the match subsystem's frame; a still is the frame as drawn.
#include "CoreMinimal.h"
#include "CyberlaneCameraRig.h"
#include "CyberlaneClientSubsystem.h"
#include "CyberlaneMatchSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Replay/CyberlaneStreamClient.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneSequence, Log, All);

namespace {
struct FSequenceShots {
  double From = 0, To = 0, Step = 0.25, Warmup = 14, Elapsed = 0, NextAt = 0, ClosePitch = 0, CloseDistance = 0, EndAt = -1;
  int32 Watch = -1, Taken = 0;
  bool bClose = false, bStarted = false;
  FString Base;
  FVector2D Last = FVector2D::ZeroVector;

  void Tick(UWorld* World, float DeltaSeconds) {
    if (!World || !World->IsGameWorld()) return;
    UCyberlaneMatchSubsystem* Match = World->GetSubsystem<UCyberlaneMatchSubsystem>();
    UCyberlaneClientSubsystem* Client = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UCyberlaneClientSubsystem>() : nullptr;
    FCyberlaneStreamClient* Replay = Client ? Client->Recorded() : nullptr;
    if (!Match || !Replay || !Match->HasClient()) return;
    Elapsed += DeltaSeconds;
    if (EndAt < 0 && Replay->Duration() < To) {
      UE_LOG(LogCyberlaneSequence, Error, TEXT("CYBERLANE sequence: the recording ends at %.1f s, before %.1f s"), Replay->Duration(), To);
      EndAt = Elapsed;
    }
    if (EndAt >= 0) {
      if (Elapsed >= EndAt) FPlatformMisc::RequestExit(false);
      return;
    }
    if (!bStarted) {
      if (!Match->IsWorldBuilt() || Elapsed < Warmup) {
        // The recording waits where the stretch will start, so that what loads is what will be seen.
        if (Replay->Now() > From - 1.0) Replay->Seek(FMath::Max(0.0, From - 2.0));
      } else {
        bStarted = true;
        Replay->Seek(FMath::Max(0.0, From - 2.0));
        Match->ResetCamera();
        cl::view::SettingSet Lock;
        Lock.id = "cameraLocked";
        Lock.on = Watch < 0 && !bClose;
        Match->Send(Lock);
        NextAt = From;
        FApp::SetFixedDeltaTime(1.0 / 120.0);
        FApp::SetUseFixedTimeStep(true);
      }
    }
    const cl::view::Frame& Frame = Match->Frame();
    const cl::view::EntityId Whom = Watch >= 0 ? Watch : Frame.self.entity;
    if (const cl::view::Entity* Body = Frame.find(Whom)) Last = FVector2D(Body->pos.x, Body->pos.y);
    ACyberlaneCameraRig* Rig = Match->Rig();
    if (bClose) Rig->DebugPose(ClosePitch, CyberlaneCamera::FovDegrees, CloseDistance);
    if (Watch >= 0 || bClose) Rig->JumpTo(Last.X, Last.Y);
    if (!bStarted || Replay->Now() < NextAt) return;
    const FString File = FString::Printf(TEXT("%s-%06d.png"), *(FPaths::GetPath(Base) / FPaths::GetBaseFilename(Base)), FMath::RoundToInt32(Replay->Now() * 1000.0));
    FScreenshotRequest::RequestScreenshot(File, false, false);
    ++Taken;
    while (NextAt <= Replay->Now()) NextAt += Step;
    if (NextAt > To + 1e-6 || Replay->Now() >= Replay->Duration() - 0.2) {
      UE_LOG(LogCyberlaneSequence, Display, TEXT("CYBERLANE sequence: %d stills from %.2f to %.2f s"), Taken, From, To);
      EndAt = Elapsed + 1.5;
    }
  }
};

FDelayedAutoRegisterHelper GRegisterSequenceShots(EDelayedRegisterRunPhase::EndOfEngineInit, [] {
  FString List;
  if (!FParse::Value(FCommandLine::Get(), TEXT("CyberlaneSequence="), List, false)) return;
  TArray<FString> Parts;
  List.ParseIntoArray(Parts, TEXT(","));
  if (Parts.Num() < 2) return;
  TSharedRef<FSequenceShots> Shots = MakeShared<FSequenceShots>();
  Shots->From = FCString::Atod(*Parts[0]);
  Shots->To = FCString::Atod(*Parts[1]);
  if (Parts.Num() > 2) Shots->Step = FMath::Max(0.02, FCString::Atod(*Parts[2]));
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneShot="), Shots->Base);
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneWatch="), Shots->Watch);
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneSequenceWarmup="), Shots->Warmup);
  FString Close;
  if (FParse::Value(FCommandLine::Get(), TEXT("CyberlaneClose="), Close, false)) {
    TArray<FString> P;
    Close.ParseIntoArray(P, TEXT(","));
    if (P.Num() >= 2) {
      Shots->bClose = true;
      Shots->ClosePitch = FCString::Atod(*P[0]);
      Shots->CloseDistance = FCString::Atod(*P[1]);
    }
  }
  if (Shots->Base.IsEmpty()) return;
  FWorldDelegates::OnWorldPostActorTick.AddLambda([Shots](UWorld* World, ELevelTick, float DeltaSeconds) { Shots->Tick(World, DeltaSeconds); });
});
}  // namespace
