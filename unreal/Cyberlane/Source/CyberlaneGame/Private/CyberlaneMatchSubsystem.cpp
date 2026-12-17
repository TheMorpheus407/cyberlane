#include "CyberlaneMatchSubsystem.h"
#include "CyberlaneSettingsSubsystem.h"
#include "CyberlaneCoords.h"
#include "Camera/CameraDriver.h"
#include "CyberlaneAudioSubsystem.h"
#include "CyberlaneCameraRig.h"
#include "CyberlaneClientSubsystem.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneFxSubsystem.h"
#include "CyberlaneUISubsystem.h"
#include "CyberlaneWorldSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Flow/ScreenFlow.h"
#include "GameFramework/PlayerController.h"
#include "Input/InputScript.h"
#include "Input/MatchInput.h"
#include "Input/PointerTrace.h"
#include "Kismet/GameplayStatics.h"
#include "Proof/FrameLog.h"
#include "Trials/MapShot.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

/** What the frame is made of, kept out of the header: plain classes of Private/. */
struct FCyberlaneMatchParts {
  FCyberlaneMatchInput Input;
  FCyberlaneCameraDriver Camera;
  FCyberlaneScreenFlow Flow;
  FCyberlaneInputScript Script;
  TOptional<FVector2D> PendingLookAt;
  /** The camera as the client's logic last heard of it (CameraFocus): focus x, y, zoom, width; and since when. */
  FVector4 SentListener = FVector4(-1e9, -1e9, 0, 0);
  double ListenerSentAgo = 0.0;
  bool bScriptAsked = false;
  bool bBound = false;
  FString ShotFile;
  cl::view::Frame Empty;
};

UCyberlaneMatchSubsystem::UCyberlaneMatchSubsystem() : Parts(new FCyberlaneMatchParts()) {}
UCyberlaneMatchSubsystem::~UCyberlaneMatchSubsystem() { delete Parts; }

static UCyberlaneClientSubsystem* ClientOf(const UWorld* World) {
  const UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
  return Instance ? Instance->GetSubsystem<UCyberlaneClientSubsystem>() : nullptr;
}

bool UCyberlaneMatchSubsystem::HasClient() const {
  const UCyberlaneClientSubsystem* Client = ClientOf(GetWorld());
  return Client && Client->HasClient();
}

const cl::view::Frame& UCyberlaneMatchSubsystem::Frame() const {
  const UCyberlaneClientSubsystem* Client = ClientOf(GetWorld());
  return Client && Client->HasClient() ? Client->Frame() : Parts->Empty;
}

bool UCyberlaneMatchSubsystem::UsesScreens() {
  static const bool bScreens = !FParse::Param(FCommandLine::Get(), TEXT("CyberlaneStandIn"));
  return bScreens;
}

void UCyberlaneMatchSubsystem::Send(const cl::view::Intent& Intent) {
  // An aim a screen began (a click on a Program slot) is the input's aim too: its confirming click sends ProgramUp.
  // The Uplink slot (24) casts immediately rather than aiming.
  if (const cl::view::ProgramDown* Down = std::get_if<cl::view::ProgramDown>(&Intent)) {
    if (Down->slot != 24) Parts->Input.BeginExternalAim(Down->slot);
  } else if (std::holds_alternative<cl::view::ProgramUp>(Intent) || std::holds_alternative<cl::view::CancelAim>(Intent)) {
    Parts->Input.ClearAim();
  }
  if (UCyberlaneClientSubsystem* Client = ClientOf(GetWorld())) Client->Send(Intent);
}

ACyberlaneCameraRig* UCyberlaneMatchSubsystem::Rig() {
  if (!CameraRig) CameraRig = GetWorld()->SpawnActor<ACyberlaneCameraRig>();
  return CameraRig;
}

FCyberlaneMatchInput& UCyberlaneMatchSubsystem::Input() { return Parts->Input; }
bool UCyberlaneMatchSubsystem::IsScripted() const { return Parts->Script.IsActive(); }
bool UCyberlaneMatchSubsystem::IsWorldBuilt() const { return Parts->Flow.IsBuilt(); }
bool UCyberlaneMatchSubsystem::WantsPointerHeld() const {
  return HasClient() && Frame().screen == cl::view::Screen::Match && !Parts->Input.bSuspended && Parts->Input.GetBindings().Toggle(TEXT("mouseCapture"), true);
}
const TCHAR* UCyberlaneMatchSubsystem::CameraModeName() const { return FCyberlaneCameraDriver::ModeName(Parts->Camera.Mode()); }
void UCyberlaneMatchSubsystem::ResetCamera() { Parts->Camera.Reset(); }

void UCyberlaneMatchSubsystem::Initialize(FSubsystemCollectionBase& Collection) {
  Super::Initialize(Collection);
  BeforeActors = FWorldDelegates::OnWorldPreActorTick.AddWeakLambda(this, [this](UWorld* World, ELevelTick, float DeltaSeconds) {
    if (World == GetWorld()) Tick(DeltaSeconds);
  });
}

void UCyberlaneMatchSubsystem::Deinitialize() {
  FWorldDelegates::OnWorldPreActorTick.Remove(BeforeActors);
  Super::Deinitialize();
}

void UCyberlaneMatchSubsystem::Tick(float DeltaSeconds) {
  UWorld* World = GetWorld();
  FVector2D ViewSize(1920, 1080);
  if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(ViewSize);
  // The rig is the view, whoever drives it.
  if (CameraRig) {
    if (ViewSize.Y > 0) CameraRig->SetAspect(ViewSize.X / ViewSize.Y);
    if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
      if (PC->GetViewTarget() != CameraRig) PC->SetViewTarget(CameraRig);
  }
  UCyberlaneClientSubsystem* Client = ClientOf(World);
  if (!Client || !Client->HasClient()) return;
  ACyberlaneCameraRig* View = Rig();
  UCyberlaneWorldSubsystem* Map = World->GetSubsystem<UCyberlaneWorldSubsystem>();
  UCyberlaneFiguresSubsystem* Figures = World->GetSubsystem<UCyberlaneFiguresSubsystem>();
  const auto SendNow = [Client](const cl::view::Intent& Intent) { Client->Send(Intent); };

  // Once per world: what the modules below the game need of it (Game.md 4.1).
  if (!Parts->bBound) {
    Parts->bBound = true;
    FCyberlaneUiHooks Hooks;
    Hooks.Send = [this](const cl::view::Intent& Intent) { Send(Intent); };
    Hooks.ScreenOf = [this](double MapX, double Height, double MapY, FVector2D& OutScreen) {
      // By the view that is drawn (the player's projection), in Slate units: pixels over the interface's scale.
      // (ACyberlaneCameraRig::ToScreen did not land on the drawn bodies in the first connected stills; until that
      // is found, nothing that must sit on a body uses it.)
      APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
      FVector2D Pixel;
      if (!PC || !PC->ProjectWorldLocationToScreen(CyberlaneCoords::MapToWorld(MapX, MapY, Height), Pixel, false)) return false;
      // The scale Slate really draws at: the viewport's pixels over the interface's own measure of it. The viewport
      // client's GetDPIScale() answers 1 in a game without a window while Slate draws at its DPI curve's scale, and
      // every bar stood off by that factor.
      FVector2D Pixels(1920, 1080);
      if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Pixels);
      const double Units = GetWorld()->GetSubsystem<UCyberlaneUISubsystem>()->Context().Viewport.X;
      OutScreen = Pixel * (Units > 0 && Pixels.X > 0 ? Units / Pixels.X : 1.0);
      // "False outside the view" (UI.md, FCyberlaneUiHooks), with the margin ACyberlaneCameraRig::ToScreen has (a
      // fifth of the half view): the interface keeps a mark on a unit only while this answers true, and the name tags
      // of units beyond the upper edge stood in a row at the top.
      const FVector2D Share = Pixel / Pixels;
      return Share.X > -0.1 && Share.X < 1.1 && Share.Y > -0.1 && Share.Y < 1.1;
    };
    Hooks.CameraDistance = [View]() { return View->Distance; };
    Hooks.CameraFootprint = [this, View]() {
      // Follow the drawn view's projection (the same one ScreenOf uses), intersecting the four viewport corners
      // with the ground plane Z = 0, so the minimap's view quadrilateral matches the drawn frame at every aspect ratio.
      APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
      FVector2D Pixels(0.0, 0.0);
      if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Pixels);
      if (PC && Pixels.X > 0.0 && Pixels.Y > 0.0) {
        const FVector2D Corners[4] = {
          FVector2D(0.0, 0.0),
          FVector2D(Pixels.X, 0.0),
          FVector2D(Pixels.X, Pixels.Y),
          FVector2D(0.0, Pixels.Y),
        };
        TArray<FVector2D> Points;
        Points.Reserve(4);
        for (const FVector2D& Corner : Corners) {
          FVector Origin, Direction;
          if (!PC->DeprojectScreenPositionToWorld(Corner.X, Corner.Y, Origin, Direction) || Direction.Z >= -1e-6) {
            Points.Reset();
            break;
          }
          const double T = -Origin.Z / Direction.Z;
          Points.Add(CyberlaneCoords::WorldToMap(Origin + Direction * T));
        }
        if (Points.Num() == 4) return Points;
      }
      return View->Footprint();
    };
    Hooks.LookAt = [this, View](double MapX, double MapY) {
      if (Parts->Input.GetBindings().Toggle(TEXT("cameraLocked"), false)) {
        cl::view::SettingSet Unlock;
        Unlock.id = "cameraLocked";
        Unlock.on = false;
        Send(Unlock);
      }
      // Keep the jump across this tick's Camera.Update, which still reads the bindings snapshot from before Unlock.
      Parts->PendingLookAt = FVector2D(MapX, MapY);
      View->JumpTo(MapX, MapY);
    };
    Hooks.MouseHeld = [this]() { return WantsPointerHeld(); };
    World->GetSubsystem<UCyberlaneUISubsystem>()->Bind(MoveTemp(Hooks));
    if (UsesScreens()) {
      // Escape with nothing else to close: the help or the script panel closes, else the interface's menu opens or closes.
      UCyberlaneUISubsystem* Screens = World->GetSubsystem<UCyberlaneUISubsystem>();
      Parts->Input.ScreenEscape = [Screens]() {
        if (!Screens->CloseOnEscape()) Screens->SetMenuOpen(!Screens->IsMenuOpen());
      };
      Parts->Input.ScreenMenuOpen = [Screens]() { return Screens->IsMenuOpen(); };
    }
    World->GetSubsystem<UCyberlaneAudioSubsystem>()->SetSend([this](const cl::view::Intent& Intent) { Send(Intent); });
  }

  // 1. Input since the last frame becomes intents.
  CyberlanePointerTrace::Install();
  if (!Parts->bScriptAsked) {
    Parts->bScriptAsked = true;
    FString File;
    FParse::Value(FCommandLine::Get(), TEXT("CyberlaneShot="), Parts->ShotFile);
    if (FParse::Value(FCommandLine::Get(), TEXT("CyberlaneInput="), File) && !Parts->Script.Load(File))
      UE_LOG(LogTemp, Error, TEXT("CYBERLANE input script unreadable: %s"), *File);
  }
  const cl::view::Frame& Last = Client->Frame();
  if (Parts->Script.IsActive() && !Parts->Script.Run(DeltaSeconds, Last, Parts->Input, *View, *Figures, ViewSize, Parts->ShotFile, SendNow))
    FPlatformMisc::RequestExit(false);
  // The pointer's ray through the view that is drawn: the player's projection, the one the bars (ScreenOf) and the
  // minimap's frame use, so that the ground point, the marker and the picked body are under the pointer as the
  // player sees it (with a camera kick too). Map space (x, height, y); the rig's own projection only without a player.
  const auto RayAt = [this, View, ViewSize](const FVector2D& Pixel, FVector& Origin, FVector& Direction) {
    FVector WorldOrigin, WorldDirection;
    APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
    if (PC && PC->DeprojectScreenPositionToWorld(Pixel.X, Pixel.Y, WorldOrigin, WorldDirection)) {
      Origin = FVector(WorldOrigin.X / 100.0, WorldOrigin.Z / 100.0, WorldOrigin.Y / 100.0);
      Direction = FVector(WorldDirection.X, WorldDirection.Z, WorldDirection.Y);
      return;
    }
    View->Ray(Pixel.X / ViewSize.X * 2.0 - 1.0, 1.0 - Pixel.Y / ViewSize.Y * 2.0, Origin, Direction);
  };
  Parts->Input.Flush(
    Last,
    [&RayAt](const FVector2D& Pixel, FVector2D& OutMap) {
      FVector Origin, Direction;
      RayAt(Pixel, Origin, Direction);
      if (Direction.Y >= -1e-9) return false;
      const double T = -Origin.Y / Direction.Y;
      OutMap = FVector2D(Origin.X + Direction.X * T, Origin.Z + Direction.Z * T);
      return true;
    },
    [Figures, &RayAt](const FVector2D& Pixel, const FVector2D&, FCyberlaneMatchInput::FCounts Counts) {
      FCyberlanePicked Picked;
      FVector Origin, Direction;
      RayAt(Pixel, Origin, Direction);
      Figures->PickRay(Origin, Direction, Picked.Id, Picked.Relation, Counts);
      return Picked;
    },
    SendNow);
  if (Parts->Input.bQuit) FPlatformMisc::RequestExit(false);

  if (UGameInstance* Instance = World->GetGameInstance())
    if (UCyberlaneSettingsSubsystem* Settings = Instance->GetSubsystem<UCyberlaneSettingsSubsystem>()) Settings->NoteFrame(DeltaSeconds);

  // 2. The client advances (the browser capped a frame's step at 0.1 s). A map shot (Trials/MapShot.cpp) holds it at one
  // frame instead: that frame, without its beats, is drawn again until the last picture is taken.
  const cl::view::Frame* Held = CyberlaneMapShot::Held();
  const cl::view::Frame& Now = Held ? *Held : Client->Get()->advance(FMath::Min(static_cast<double>(DeltaSeconds), 0.1));
  CyberlanePointerTrace::NoteOrder(Now, UGameplayStatics::GetPlayerController(this, 0), Parts->Input.PointerPixel());
  CyberlaneFrameLog::Note(Now);

  // 3. The flow: the world of the frame's map, the roster in memory, the report to the loading screen.
  Parts->Flow.Update(*World, Now, DeltaSeconds, FVector2D(View->FocusX, View->FocusY), SendNow);
  if (Map->IsLoaded()) View->SetMapSize(Map->MapWidth, Map->MapHeight);

  // 4. and 5. The drawn map and bodies.
  Map->ApplyFrame(Now);
  Figures->ApplyFrame(Now);

  // 6. The camera, after the bodies and before effects and interface: it follows the own Operative as drawn. It is the
  // match's from the loading screen on (behind the card it stands on the own spawn, so the countdown is drawn over the
  // match's first view), and refreshing the player camera manager here keeps Fx (FigureWindows, billboards) and UI
  // (ScreenOf) on this frame's view instead of last frame's.
  if (Held) {
    CyberlaneMapShot::Pose(*View);
  } else if (FCyberlaneCameraDriver::IsMatchCamera(Now)) {
    Parts->Camera.Update(*View, Now, Parts->Input, DeltaSeconds, ViewSize.Y);
    if (Parts->PendingLookAt.IsSet()) {
      View->JumpTo(Parts->PendingLookAt->X, Parts->PendingLookAt->Y);
      Parts->PendingLookAt.Reset();
    }
  } else {
    Parts->PendingLookAt.Reset();
    Parts->Camera.Reset();
  }
  if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) {
    if (PC->GetViewTarget() != View) PC->SetViewTarget(View);
    PC->UpdateCameraManager(0.f);
    CyberlanePointerTrace::NoteBodies(Now, PC, *Figures, ViewSize);
  }

  // 7. The effects' run time. -CyberlaneNoEffects leaves it out: a picture without it, a fault to narrow down.
  static const bool bEffects = !FParse::Param(FCommandLine::Get(), TEXT("CyberlaneNoEffects"));
  if (bEffects) World->GetSubsystem<UCyberlaneFxSubsystem>()->ApplyFrame(Now);

  // 8. and 9. Sound and interface (the listener and the bars use the camera of step 7). The match is heard where the
  // player looks (sounds belong to the part of the map on the screen, whatever the own Operative's place): the
  // camera's focus, its zoom, and how much wider than 16:9 the view is. The client's logic decides at the same
  // listener which sounds and lines are started at all (CameraFocus; before it, it listened at the own Operative and
  // dropped what was out of hearing there); it hears of a move at once and of a resting camera twice a second.
  const float ListenZoom = static_cast<float>(View->Distance / CyberlaneCamera::ZoomDefault);
  const float ListenWidth = ViewSize.Y > 0 ? FMath::Max(1.f, static_cast<float>(ViewSize.X / ViewSize.Y) / (16.f / 9.f)) : 1.f;
  World->GetSubsystem<UCyberlaneAudioSubsystem>()->SetListener(FVector2D(View->FocusX, View->FocusY), ListenZoom, ListenWidth);
  Parts->ListenerSentAgo += DeltaSeconds;
  if (FCyberlaneCameraDriver::IsMatchCamera(Now)) {
    const FVector4 Listener(View->FocusX, View->FocusY, ListenZoom, ListenWidth);
    const FVector4 Moved = Listener - Parts->SentListener;
    if (FMath::Abs(Moved.X) + FMath::Abs(Moved.Y) > 0.01 || FMath::Abs(Moved.Z) + FMath::Abs(Moved.W) > 0.001 || Parts->ListenerSentAgo >= 0.5) {
      Parts->SentListener = Listener;
      Parts->ListenerSentAgo = 0.0;
      SendNow(cl::view::CameraFocus{cl::view::Vec2{static_cast<float>(Listener.X), static_cast<float>(Listener.Y)}, ListenZoom, ListenWidth});
    }
  }
  // The frame says what is heard on every screen: the menu's music and previews, the match's music under the loading
  // screen, the match's own sound from the screen Match on (native/client/seam/seamSound.h).
  World->GetSubsystem<UCyberlaneAudioSubsystem>()->ApplyFrame(Now);
  // The interface's screens are held back until they stand a match (the host once crashed on its first frame):
  // -CyberlaneScreens turns them on for a trial; without it the stand-in texts are the interface.
  if (UsesScreens()) World->GetSubsystem<UCyberlaneUISubsystem>()->ApplyFrame(Now);
}
