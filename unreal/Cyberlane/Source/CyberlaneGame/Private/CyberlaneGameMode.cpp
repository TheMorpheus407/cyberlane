#include "CyberlaneGameMode.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CyberlaneCameraRig.h"
#include "CyberlaneClientSubsystem.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneFxSubsystem.h"
#include "CyberlaneMatchSubsystem.h"
#include "CyberlanePlayerController.h"
#include "CyberlaneWorldSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Replay/CyberlaneFlowClient.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogCyberlane, Log, All);

ACyberlaneGameMode::ACyberlaneGameMode() {
  PrimaryActorTick.bCanEverTick = true;
  DefaultPawnClass = nullptr;
  PlayerControllerClass = ACyberlanePlayerController::StaticClass();
  HUDClass = ACyberlaneStandInHUD::StaticClass();
}

void ACyberlaneGameMode::StartPlay() {
  Super::StartPlay();
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneShot="), ShotFile);
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneWarmup="), Warmup);
  UCyberlaneMatchSubsystem* Match = GetWorld()->GetSubsystem<UCyberlaneMatchSubsystem>();
  const bool bTopDown = !Match->HasClient() && FParse::Param(FCommandLine::Get(), TEXT("CyberlaneTopDown"));
  if (!bTopDown) Rig = Match->Rig();
  // The engine's own on-screen warnings (shadow budgets and the like) belong in the log, not over the game.
  GAreScreenMessagesEnabled = false;

  // ---- With a client the frame is the match subsystem's: it builds the world, moves the camera, takes the input.
  if (Match->HasClient()) {
    bLive = true;
    UCyberlaneClientSubsystem* Client = GetGameInstance()->GetSubsystem<UCyberlaneClientSubsystem>();
    Replay = Client->Recorded();
    FString List;
    if (Replay && FParse::Value(FCommandLine::Get(), TEXT("CyberlaneMoments="), List, false)) {
      TArray<FString> Parts;
      List.ParseIntoArray(Parts, TEXT(","));
      for (const FString& Part : Parts) Moments.Add(FMath::Min(FCString::Atod(*Part), Replay->Duration() - 0.5));
    }
    double StartAt = 0.0;
    FParse::Value(FCommandLine::Get(), TEXT("CyberlaneReplayAt="), StartAt);
    if (Replay) {
      // The first still needs the world settled: the clock starts `Warmup` seconds before its moment.
      Replay->Seek(Moments.Num() ? FMath::Max(0.0, Moments[0] - Warmup) : StartAt);
      UE_LOG(LogCyberlane, Display, TEXT("CYBERLANE replay: %.1f s of match, %d moments"), Replay->Duration(), Moments.Num());
    }
    if (Moments.Num()) {
      // Stills of a match follow the seat's own Operative.
      cl::view::SettingSet Lock;
      Lock.id = "cameraLocked";
      Lock.on = true;
      Match->Send(Lock);
    }
    return;
  }

  // ---- Without one: a still of a staged scene (-CyberlaneScene=, the look's work).
  FString SceneFile;
  if (!FParse::Value(FCommandLine::Get(), TEXT("CyberlaneScene="), SceneFile)) {
    UE_LOG(LogCyberlane, Display, TEXT("CYBERLANE no client and no -CyberlaneScene given: empty world"));
    return;
  }
  UCyberlaneWorldSubsystem* World = GetWorld()->GetSubsystem<UCyberlaneWorldSubsystem>();
  if (!World->LoadScene(SceneFile)) {
    UE_LOG(LogCyberlane, Error, TEXT("CYBERLANE scene unreadable: %s"), *SceneFile);
    FPlatformMisc::RequestExitWithStatus(false, 3);
    return;
  }
  GetWorld()->GetSubsystem<UCyberlaneFiguresSubsystem>()->Stage(*World->GetScene());
  if (bTopDown) {
    // Orthographic top-down capture over exact map bounds [0, MapWidth] x [0, MapHeight] (north up, east right),
    // used offline by Build/bake_minimap.py to produce the minimap texture from the real Unreal level.
    const FVector Center(World->MapWidth * 50.0, World->MapHeight * 50.0, 20000.0);
    const FQuat LookDown = FRotationMatrix::MakeFromXZ(FVector(0.0, 0.0, -1.0), FVector(0.0, -1.0, 0.0)).ToQuat();
    TopDown = GetWorld()->SpawnActor<ACameraActor>(Center, FRotator::ZeroRotator);
    if (TopDown) {
      TopDown->SetActorRotation(LookDown);
      UCameraComponent* Cam = TopDown->GetCameraComponent();
      Cam->SetProjectionMode(ECameraProjectionMode::Orthographic);
      Cam->bOverrideAspectRatioAxisConstraint = true;
      Cam->AspectRatioAxisConstraint = EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV;
      Cam->SetOrthoWidth(static_cast<float>(World->MapWidth * 100.0));
      Cam->SetOrthoNearClipPlane(100.f);
      Cam->SetOrthoFarClipPlane(50000.f);
      Cam->SetAspectRatio(static_cast<float>(World->MapWidth / FMath::Max(1.0, World->MapHeight)));
      Cam->SetConstraintAspectRatio(false);
      Cam->PostProcessBlendWeight = 0.f;
      if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) PC->SetViewTarget(TopDown);
      UE_LOG(LogCyberlane, Display, TEXT("CYBERLANE top-down ortho camera: %.1f x %.1f m"), World->MapWidth, World->MapHeight);
    }
    return;
  }
  Rig->SetMapSize(World->MapWidth, World->MapHeight);
  const TSharedPtr<FJsonObject>* Cam;
  if (World->GetScene()->TryGetObjectField(TEXT("camera"), Cam)) {
    double Fx = 0, Fy = 0, D = CyberlaneCamera::ZoomDefault, Aspect = 16.0 / 9.0;
    (*Cam)->TryGetNumberField(TEXT("focusX"), Fx);
    (*Cam)->TryGetNumberField(TEXT("focusY"), Fy);
    (*Cam)->TryGetNumberField(TEXT("distance"), D);
    (*Cam)->TryGetNumberField(TEXT("aspect"), Aspect);
    Rig->SetAspect(Aspect);
    // "pitch" (and "fov") leave the match camera: a close view for a still, never a view of the game.
    double PitchDeg = 0, FovDeg = CyberlaneCamera::FovDegrees;
    (*Cam)->TryGetNumberField(TEXT("fov"), FovDeg);
    if ((*Cam)->TryGetNumberField(TEXT("pitch"), PitchDeg)) Rig->DebugPose(PitchDeg, FovDeg, D);
    else Rig->DebugDistance(D);
    Rig->JumpTo(Fx, Fy);
  }
  FString Trial;
  if (FParse::Value(FCommandLine::Get(), TEXT("CyberlaneFxTrial="), Trial)) {
    FString Rate;
    if (Trial.Split(TEXT(","), &FxTrial, &Rate)) FxTrialRate = FCString::Atod(*Rate); else FxTrial = Trial;
  }
  // -CyberlaneFxMaterial=<material path>: four instances of a plane with an effect material at the focus, with the
  // instance floats Build/make_fx_materials.py's glue reads (ages 0.1 to 0.7, team and accent colours, Mode 0 and 1):
  // the proof that a pool's shader file compiles and draws before the mesh pools exist.
  FString FxMaterial;
  if (FParse::Value(FCommandLine::Get(), TEXT("CyberlaneFxMaterial="), FxMaterial)) {
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, *FxMaterial);
    if (Plane && Look) {
      AActor* Holder = GetWorld()->SpawnActor<AActor>();
      UInstancedStaticMeshComponent* Quads = NewObject<UInstancedStaticMeshComponent>(Holder);
      Holder->SetRootComponent(Quads);
      Quads->SetStaticMesh(Plane);
      Quads->SetMaterial(0, Look);
      Quads->SetCastShadow(false);
      Quads->NumCustomDataFloats = 17;
      Quads->RegisterComponent();
      for (int32 I = 0; I < 4; ++I) {
        const FVector At = CyberlaneCoords::MapToWorld(Rig->FocusX - 4.5 + 3.0 * I, Rig->FocusY, 1.2);
        Quads->AddInstance(FTransform(FRotator::ZeroRotator, At, FVector(2.4)), true);
        const float Data[17] = {0.1f + 0.2f * I, 0.f, 2.2f, I >= 2 ? 1.f : 0.f, 0, 0, 0, 0, 1.0f, 0.078f, 0.323f, 0.25f, 1.0f, 0.91f, 2.4f, 2.4f, 0.f};
        Quads->SetCustomData(I, MakeArrayView(Data, 17), I == 3);
      }
      UE_LOG(LogCyberlane, Display, TEXT("CYBERLANE fx material trial: %s"), *FxMaterial);
    } else {
      UE_LOG(LogCyberlane, Error, TEXT("CYBERLANE fx material missing: %s"), *FxMaterial);
    }
  }
  FString Pan;
  if (FParse::Value(FCommandLine::Get(), TEXT("CyberlanePan="), Pan, false)) {
    TArray<FString> P;
    Pan.ParseIntoArray(P, TEXT(","));
    if (P.Num() >= 4) {
      bPan = true;
      PanFromX = FCString::Atod(*P[0]); PanFromY = FCString::Atod(*P[1]);
      PanToX = FCString::Atod(*P[2]); PanToY = FCString::Atod(*P[3]);
      if (P.Num() > 4) PanSeconds = FCString::Atod(*P[4]);
      Rig->JumpTo(PanFromX, PanFromY);
    }
  }
}

void ACyberlaneGameMode::TickLive(float DeltaSeconds) {
  if (!Replay || !Moments.Num() || ShotFile.IsEmpty()) return;
  UCyberlaneMatchSubsystem* Match = GetWorld()->GetSubsystem<UCyberlaneMatchSubsystem>();
  ++MomentFrames;
  if (MomentFrames > 120) FrameMs.Add(DeltaSeconds * 1000.f);
  if (MomentWait >= 0.0) {
    // The still was asked for; give it a second to be written, then go to the next moment or leave.
    MomentWait += DeltaSeconds;
    if (MomentWait >= 1.0) {
      MomentWait = -1.0;
      if (++MomentIndex >= Moments.Num()) {
        FPlatformMisc::RequestExit(false);
      } else {
        Replay->Seek(FMath::Max(0.0, Moments[MomentIndex] - 4.0));
        Match->ResetCamera();
        MomentFrames = 0;
      }
    }
  } else if (MomentIndex < Moments.Num() && Replay->Now() >= Moments[MomentIndex] && MomentFrames > 150) {
    FrameMs.Sort();
    const int32 N = FrameMs.Num();
    float Sum = 0;
    for (float F : FrameMs) Sum += F;
    const FString File = FPaths::GetPath(ShotFile) / FString::Printf(TEXT("%s-%04d.png"), *FPaths::GetBaseFilename(ShotFile), FMath::RoundToInt32(Moments[MomentIndex]));
    const UCyberlaneFiguresSubsystem* Figures = GetWorld()->GetSubsystem<UCyberlaneFiguresSubsystem>();
    UE_LOG(LogCyberlane, Display, TEXT("CYBERLANE live %d:%02d: %d bodies, %d structures, frame time ms mean %.2f, p99 %.2f, max %.2f over %d frames (%.1f fps mean) -> %s"),
      FMath::RoundToInt32(Moments[MomentIndex]) / 60, FMath::RoundToInt32(Moments[MomentIndex]) % 60, Figures->NumBodies(), Figures->NumStructures(),
      N ? Sum / N : 0.f, N ? FrameMs[FMath::Min(N - 1, N * 99 / 100)] : 0.f, N ? FrameMs[N - 1] : 0.f, N, N ? 1000.f * N / Sum : 0.f, *File);
    FScreenshotRequest::RequestScreenshot(File, false, false);
    FrameMs.Reset();
    MomentWait = 0.0;
  }
}

void ACyberlaneGameMode::Tick(float DeltaSeconds) {
  Super::Tick(DeltaSeconds);
  if (!Rig && !TopDown) return;
  Elapsed += DeltaSeconds;
  ++Frames;
  if (bLive) {
    TickLive(DeltaSeconds);
    return;
  }
  if (TopDown) {
    if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
      if (PC->GetViewTarget() != TopDown) PC->SetViewTarget(TopDown);
  } else if (bPan) {
    const double U = FMath::Clamp((Elapsed - 5.0) / PanSeconds, 0.0, 1.0);
    const FVector2D Follow(FMath::Lerp(PanFromX, PanToX, U), FMath::Lerp(PanFromY, PanToY, U));
    Rig->Update(DeltaSeconds, &Follow, 0, 0, 0);
  } else {
    Rig->Update(DeltaSeconds, nullptr, 0, 0, 0);
  }
  if (!FxTrial.IsEmpty()) {
    // Hits scattered over the ground in view, FxTrialRate per second, as a fight would raise them.
    FxTrialDue += DeltaSeconds * FxTrialRate;
    static FRandomStream Random(7);
    for (; FxTrialDue >= 1.0; FxTrialDue -= 1.0) {
      const FVector At = CyberlaneCoords::MapToWorld(Rig->FocusX + Random.FRandRange(-12.f, 12.f), Rig->FocusY + Random.FRandRange(-7.f, 6.f), 1.15);
      if (FxTrial == TEXT("niagara")) {
        static UNiagaraSystem* Burst = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Niagara/DefaultAssets/Templates/Systems/RadialBurst.RadialBurst"));
        if (Burst) UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Burst, At);
      } else {
        FCyberlaneFxBeat Beat;
        Beat.Now = GetWorld()->GetTimeSeconds();
        Beat.At = At;
        Beat.Dir = FVector(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f), 0.f);
        Beat.Team = FLinearColor(FColor::FromHex(Random.FRand() < 0.5f ? TEXT("ff4f9a") : TEXT("d8f53a")));
        Beat.bHeavy = Random.FRand() < 0.3f;
        GetWorld()->GetSubsystem<UCyberlaneFxSubsystem>()->Play(FName(*FxTrial), Beat);
      }
    }
  }
  if (ShotFile.IsEmpty()) return;
  if (Elapsed > 5.0 && ExitAt < 0) FrameMs.Add(DeltaSeconds * 1000.f);
  const double ShotAt = bPan ? FMath::Max<double>(Warmup, 5.0 + PanSeconds) : Warmup;
  if (ExitAt < 0 && Elapsed >= ShotAt && Frames > 60) {
    FrameMs.Sort();
    const int32 N = FrameMs.Num();
    float Sum = 0;
    for (float F : FrameMs) Sum += F;
    if (N > 0)
      UE_LOG(LogCyberlane, Display, TEXT("CYBERLANE frame time ms: mean %.2f, median %.2f, p95 %.2f, p99 %.2f, max %.2f over %d frames (%.1f fps mean)%s"),
        Sum / N, FrameMs[N / 2], FrameMs[FMath::Min(N - 1, N * 95 / 100)], FrameMs[FMath::Min(N - 1, N * 99 / 100)], FrameMs[N - 1], N, 1000.f * N / Sum, bPan ? TEXT(", camera moving") : TEXT(""));
    if (TopDown) {
      if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) {
        const UCyberlaneWorldSubsystem* WorldSub = GetWorld()->GetSubsystem<UCyberlaneWorldSubsystem>();
        FVector2D TL, BR;
        if (WorldSub && PC->ProjectWorldLocationToScreen(CyberlaneCoords::MapToWorld(0.0, 0.0, 0.0), TL, false) &&
            PC->ProjectWorldLocationToScreen(CyberlaneCoords::MapToWorld(WorldSub->MapWidth, WorldSub->MapHeight, 0.0), BR, false)) {
          UE_LOG(LogCyberlane, Display, TEXT("CYBERLANE top-down map bounds in pixels: (%.2f, %.2f) .. (%.2f, %.2f)"), TL.X, TL.Y, BR.X, BR.Y);
        }
      }
    }
    FScreenshotRequest::RequestScreenshot(ShotFile, false, false);
    UE_LOG(LogCyberlane, Display, TEXT("CYBERLANE shot requested after %.1f s: %s"), Elapsed, *ShotFile);
    ExitAt = Elapsed + 3.0;
  } else if (ExitAt > 0 && Elapsed >= ExitAt) {
    FPlatformMisc::RequestExit(false);
  }
}
