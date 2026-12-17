#include "Film.h"
#include "CyberlaneCameraRig.h"
#include "CyberlaneClientSubsystem.h"
#include "CyberlaneMatchSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Replay/CyberlaneStreamClient.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlaneFilm, Log, All);

namespace {
// The clock runs this long before the first still, so that bodies stand, walk and attack as they did.
constexpr double kLeadSeconds = 3.0;
// Frames drawn before the clock is set: the world is built, shaders and textures are there.
constexpr int32 kWarmFrames = 240;
}  // namespace

void UCyberlaneFilmSubsystem::Tick(float DeltaSeconds) {
  Super::Tick(DeltaSeconds);
  if (!bAsked) {
    bAsked = true;
    bActive = FParse::Value(FCommandLine::Get(), TEXT("CyberlaneFilm="), Prefix) && !Prefix.IsEmpty();
    FParse::Value(FCommandLine::Get(), TEXT("CyberlaneFilmAt="), At);
    FParse::Value(FCommandLine::Get(), TEXT("CyberlaneFilmFrames="), Count);
    FParse::Value(FCommandLine::Get(), TEXT("CyberlaneFilmFps="), Fps);
    FParse::Value(FCommandLine::Get(), TEXT("CyberlaneFilmOn="), On);
    FString Close;
    if (FParse::Value(FCommandLine::Get(), TEXT("CyberlaneFilmClose="), Close, false)) {
      TArray<FString> Parts;
      Close.ParseIntoArray(Parts, TEXT(","));
      bClose = Parts.Num() > 0;
      if (Parts.Num() > 0) CloseDistance = FCString::Atod(*Parts[0]);
      if (Parts.Num() > 1) ClosePitch = FCString::Atod(*Parts[1]);
      if (Parts.Num() > 2) CloseFov = FCString::Atod(*Parts[2]);
    }
  }
  if (!bActive) return;
  UWorld* World = GetWorld();
  UCyberlaneMatchSubsystem* Match = World->GetSubsystem<UCyberlaneMatchSubsystem>();
  UCyberlaneClientSubsystem* Client = World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UCyberlaneClientSubsystem>() : nullptr;
  FCyberlaneStreamClient* Replay = Client ? Client->Recorded() : nullptr;
  if (!Match || !Replay || !Match->IsWorldBuilt()) return;
  ACyberlaneCameraRig* Rig = Match->Rig();
  const cl::view::Frame& Frame = Match->Frame();
  const int32 Body = On >= 0 ? On : Frame.self.entity;
  // The filmed body: an entity, or a structure of that id.
  const cl::view::Entity* Entity = Frame.find(Body);
  TOptional<cl::view::Vec2> Seen;
  float Tall = 2.f;
  if (Entity) Seen = Entity->pos;
  else for (const cl::view::Structure& S : Frame.structures) if (S.id == Body) { Seen = S.pos; Tall = 5.f; }

  if (!bSought) {
    if (++Warm < kWarmFrames) return;
    bSought = true;
    Replay->Seek(FMath::Max(0.0, At - kLeadSeconds));
    Match->ResetCamera();
    FApp::SetUseFixedTimeStep(true);
    FApp::SetFixedDeltaTime(1.0 / FMath::Max(1, Fps));
    if (bClose) Rig->DebugPose(ClosePitch, CloseFov, CloseDistance);
    UE_LOG(LogCyberlaneFilm, Display, TEXT("CYBERLANE film: %d stills from %.3f s at %d per second on body %d%s"), Count, At, Fps, Body, bClose ? TEXT(", close") : TEXT(""));
    return;
  }
  // The camera stays on the body (the driver neither follows nor pans while nothing is pressed).
  if (Seen) Rig->JumpTo(Seen->x, Seen->y);
  if (Shot >= Count) {
    if (++After > 45) FPlatformMisc::RequestExit(false);
    return;
  }
  if (Replay->Now() + 0.5 / FMath::Max(1, Fps) < At) return;
  FVector2D ViewSize(1920, 1080), Feet, Head;
  if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(ViewSize);
  if (Seen) {
    Rig->ToScreen(Seen->x, 0.0, Seen->y, ViewSize.X, ViewSize.Y, Feet);
    Rig->ToScreen(Seen->x, Tall, Seen->y, ViewSize.X, ViewSize.Y, Head);
  }
  const FString File = FString::Printf(TEXT("%s-%03d.png"), *Prefix, Shot);
  FScreenshotRequest::RequestScreenshot(File, false, false);
  UE_LOG(LogCyberlaneFilm, Display, TEXT("CYBERLANE film %03d t=%.4f frame=%llu feet=%.0f,%.0f head=%.0f,%.0f"), Shot, Replay->Now(),
         static_cast<unsigned long long>(GFrameCounter), Feet.X, Feet.Y, Head.X, Head.Y);
  ++Shot;
}
