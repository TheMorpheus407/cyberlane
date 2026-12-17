// Automation tests of the match camera's projection and of the coordinate rules (run: Build/remote.sh test).
#include "Camera/CameraDriver.h"
#include "CyberlaneCameraRig.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "CyberlaneCoords.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Input/MatchInput.h"
#include "Misc/AutomationTest.h"
#include "SceneView.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneCoordsTest, "Cyberlane.World.Coords", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneCoordsTest::RunTest(const FString&) {
  // Map metres (x east, y south, height) to Unreal centimetres.
  TestEqual(TEXT("map to world"), CyberlaneCoords::MapToWorld(23, 75, 0.895), FVector(2300, 7500, 89.5));
  TestEqual(TEXT("three.js y is up"), CyberlaneCoords::ThreeToWorld(1, 2, 3), FVector(100, 300, 200));
  // A browser yaw turns the model's front (Unreal +Y) to map (sin yaw, cos yaw).
  const FVector Front = CyberlaneCoords::YawToRotator(PI / 2).RotateVector(FVector(0, 1, 0));
  TestTrue(TEXT("yaw of 90 degrees faces east"), Front.Equals(FVector(1, 0, 0), 1e-4));
  // A three.js matrix: translation (4, 0.5, 9), yaw 90 degrees, scale 2.
  const TArray<double> M = {0, 0, -2, 0, 0, 2, 0, 0, 2, 0, 0, 0, 4, 0.5, 9, 1};
  const FTransform T = CyberlaneCoords::FromThreeMatrix(M);
  TestTrue(TEXT("matrix translation"), T.GetLocation().Equals(FVector(400, 900, 50), 1e-3));
  TestTrue(TEXT("matrix scale"), T.GetScale3D().Equals(FVector(2, 2, 2), 1e-4));
  TestTrue(TEXT("matrix front"), T.TransformVectorNoScale(FVector(0, 1, 0)).Equals(FVector(1, 0, 0), 1e-4));
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneCameraRigTest, "Cyberlane.Game.CameraRig", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneCameraRigTest::RunTest(const FString&) {
  UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
  ACyberlaneCameraRig* Rig = World->SpawnActor<ACyberlaneCameraRig>();
  Rig->SetMapSize(240, 150);
  Rig->SetAspect(16.0 / 9.0);
  Rig->JumpTo(19, 70.5);

  // The pose of camera.ts: 24 m away at 52 degrees, south of the focus, looking north.
  const FVector Pos = Rig->GetActorLocation();
  TestTrue(TEXT("height 18.91 m"), FMath::IsNearlyEqual(Pos.Z, 1891.2, 0.5));
  TestTrue(TEXT("14.78 m south of the focus"), FMath::IsNearlyEqual(Pos.Y - 7050.0, 1477.6, 0.5));

  // The centre of the screen is the focus; the focus projects to the centre.
  FVector2D Ground;
  TestTrue(TEXT("centre hits the ground"), Rig->GroundAt(0, 0, Ground));
  TestTrue(TEXT("centre is the focus"), Ground.Equals(FVector2D(19, 70.5), 1e-6));
  FVector2D Screen;
  TestTrue(TEXT("focus is visible"), Rig->ToScreen(19, 0, 70.5, 1600, 900, Screen));
  TestTrue(TEXT("focus at the screen's centre"), Screen.Equals(FVector2D(800, 450), 1e-6));

  // README decision 81: at 16:9 and default zoom the view shows about 12.7 m north and 7.7 m south of the focus.
  FVector2D Top, Bottom;
  Rig->GroundAt(0, 1, Top);
  Rig->GroundAt(0, -1, Bottom);
  TestTrue(TEXT("north edge"), FMath::IsNearlyEqual(70.5 - Top.Y, 12.7, 0.15));
  TestTrue(TEXT("south edge"), FMath::IsNearlyEqual(Bottom.Y - 70.5, 7.7, 0.15));

  // Round trip of any point on the ground.
  FVector2D P;
  Rig->GroundAt(0.4, -0.3, P);
  Rig->ToScreen(P.X, 0, P.Y, 2, 2, Screen);
  TestTrue(TEXT("round trip"), Screen.Equals(FVector2D(1.4, 1.3), 1e-6));

  // Zoom: one notch is 1.2 m, clamped to 19..33; the focus is clamped to the map.
  for (int32 I = 0; I < 40; ++I) Rig->Zoom(1);
  for (int32 I = 0; I < 600; ++I) Rig->Update(1.0 / 60.0, nullptr, 0, 0, 0);
  TestTrue(TEXT("zoom stops at 33"), FMath::IsNearlyEqual(Rig->Distance, 33.0, 1e-3));
  Rig->JumpTo(-50, 500);
  TestEqual(TEXT("focus x clamped"), Rig->FocusX, 0.0);
  TestEqual(TEXT("focus y clamped"), Rig->FocusY, 152.0);

  // The glide of cameraFocus.ts: 0.18 s + 0.0022 s per metre, within 0.20..0.34 s; smoothstep; lands exactly.
  TestTrue(TEXT("glide duration"), FMath::IsNearlyEqual(FCyberlaneFocusGlide::DurationFor(50.0), 0.29, 1e-9));
  FCyberlaneFocusGlide Glide;
  TestFalse(TEXT("no glide within 0.25 m"), Glide.Start(0, 0, 0.2, 0));
  TestTrue(TEXT("glide starts"), Glide.Start(0, 0, 50, 0));
  FVector2D At;
  Glide.Step(0.145, nullptr, At);
  TestTrue(TEXT("half way at half time"), FMath::IsNearlyEqual(At.X, 25.0, 1e-6));
  Glide.Step(0.2, nullptr, At);
  TestTrue(TEXT("lands on the target"), At.Equals(FVector2D(50, 0), 1e-9) && !Glide.bActive);

  World->DestroyWorld(false);
  return true;
}

// The rig's own projection (GroundAt, ToScreen) against the picture the engine draws from the rig's camera, at
// 3840 x 2560 and 3440 x 1440, the reference and two more shapes: the same pixel for the same ground point, and a
// picture 35 degrees high at every aspect (camera.ts). With the camera's aspect ratio left at 16:9 the picture was
// 29.8 degrees high at 3840 x 2560.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneCameraPictureTest, "Cyberlane.Game.CameraPicture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneCameraPictureTest::RunTest(const FString&) {
  UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
  ACyberlaneCameraRig* Rig = World->SpawnActor<ACyberlaneCameraRig>();
  Rig->SetMapSize(240, 150);
  const EAspectRatioAxisConstraint Axis = GetDefault<ULocalPlayer>()->AspectRatioAxisConstraint;
  const FIntPoint Sizes[] = {{3840, 2560}, {3440, 1440}, {1920, 1080}, {2560, 1440}, {1280, 1024}};
  const double Points[][2] = {{0, 0}, {-0.95, 0.95}, {0.95, 0.95}, {0.95, -0.95}, {-0.95, -0.95}, {0.4, -0.3}, {-0.7, 0.2}};
  for (const FIntPoint& Size : Sizes) {
    const FString Name = FString::Printf(TEXT("%d x %d"), Size.X, Size.Y);
    Rig->SetAspect(static_cast<double>(Size.X) / Size.Y);
    Rig->JumpTo(60, 70);
    FMinimalViewInfo View;
    Rig->GetCamera()->GetCameraView(0.f, View);
    const FIntRect Rect(0, 0, Size.X, Size.Y);
    FSceneViewProjectionData Data;
    Data.ViewOrigin = View.Location;
    Data.ViewRotationMatrix = FInverseRotationMatrix(View.Rotation) * FMatrix(FPlane(0, 0, 1, 0), FPlane(1, 0, 0, 0), FPlane(0, 1, 0, 0), FPlane(0, 0, 0, 1));
    Data.SetViewRectangle(Rect);
    FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle(View, Axis, Rect, Data);
    const double Height = FMath::RadiansToDegrees(2.0 * FMath::Atan(1.0 / Data.ProjectionMatrix.M[1][1]));
    TestTrue(FString::Printf(TEXT("%s: the picture is 35 degrees high (%.2f)"), *Name, Height), FMath::IsNearlyEqual(Height, 35.0, 0.01));
    const FMatrix ViewProjection = Data.ComputeViewProjectionMatrix();
    for (const auto& P : Points) {
      FVector2D Ground, Drawn, Rigged;
      TestTrue(FString::Printf(TEXT("%s: %.2f/%.2f on the ground"), *Name, P[0], P[1]), Rig->GroundAt(P[0], P[1], Ground));
      const FVector2D Pixel((P[0] + 1) / 2 * Size.X, (1 - P[1]) / 2 * Size.Y);
      FSceneView::ProjectWorldToScreen(CyberlaneCoords::MapToWorld(Ground.X, Ground.Y, 0.0), Rect, ViewProjection, Drawn);
      Rig->ToScreen(Ground.X, 0.0, Ground.Y, Size.X, Size.Y, Rigged);
      TestTrue(FString::Printf(TEXT("%s: the ground under pixel %.0f,%.0f is drawn there (%.1f,%.1f)"), *Name, Pixel.X, Pixel.Y, Drawn.X, Drawn.Y), Drawn.Equals(Pixel, 0.5));
      TestTrue(FString::Printf(TEXT("%s: ToScreen agrees (%.1f,%.1f)"), *Name, Rigged.X, Rigged.Y), Rigged.Equals(Pixel, 0.01));
    }
  }
  World->DestroyWorld(false);
  return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneCountdownCameraTest, "Cyberlane.Game.CountdownCamera", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FCyberlaneCountdownCameraTest::RunTest(const FString&) {
  using namespace cl::view;
  // The loading screen of a 1v1 against a bot, the own Operative (id 12) at its spawn.
  LoadingSeat Seats[2];
  Seats[0].own = true;
  Seats[1].bot = true;
  Seats[1].ready = true;
  Entity Bodies[1];
  Bodies[0].id = 12;
  Bodies[0].kind = EntityKind::Operative;
  Bodies[0].pos = Vec2{19.f, 70.5f};
  Frame F;
  F.loading.seats = Seats;
  F.entities = Bodies;
  F.self.entity = 12;

  // The match's camera from the loading screen on (the browser placed its rig on the spawn when the match was made).
  for (const Screen S : {Screen::Boot, Screen::Home, Screen::Room}) {
    F.screen = S;
    TestFalse(TEXT("a menu has no match camera"), FCyberlaneCameraDriver::IsMatchCamera(F));
  }
  for (const Screen S : {Screen::Loading, Screen::Match, Screen::Result}) {
    F.screen = S;
    TestTrue(TEXT("loading, countdown, match and result have it"), FCyberlaneCameraDriver::IsMatchCamera(F));
  }

  // Two seconds of loading behind the card and three of countdown, the input suspended (as MatchInput has it off the
  // screen Match) and a key held to pan: the rig stands on the own Operative at the match's pose all along, and the
  // match's first frame does not move it.
  UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
  ACyberlaneCameraRig* Rig = World->SpawnActor<ACyberlaneCameraRig>();
  Rig->SetMapSize(240, 150);
  Rig->SetAspect(3840.0 / 2560.0);
  FCyberlaneCameraDriver Driver;
  FCyberlaneMatchInput Input;
  Input.bSuspended = true;
  Input.Pan = FVector2D(1, 0);
  F.screen = Screen::Loading;
  for (int32 I = 0; I < 120; ++I) Driver.Update(*Rig, F, Input, 1.0 / 60.0, 2560);
  TestTrue(TEXT("behind the loading card: on the own Operative"), FVector2D(Rig->FocusX, Rig->FocusY).Equals(FVector2D(19, 70.5), 1e-4));
  Seats[0].ready = true;
  F.loading.phase = LoadingPhase::Countdown;
  for (int32 I = 0; I < 180; ++I) Driver.Update(*Rig, F, Input, 1.0 / 60.0, 2560);
  TestTrue(TEXT("the countdown: still there"), FVector2D(Rig->FocusX, Rig->FocusY).Equals(FVector2D(19, 70.5), 1e-4));
  TestEqual(TEXT("at the match's distance"), Rig->Distance, CyberlaneCamera::ZoomDefault);
  TestTrue(TEXT("at the match's height"), FMath::IsNearlyEqual(Rig->GetActorLocation().Z, 1891.2, 0.5));
  TestEqual(TEXT("the camera says so"), FString(FCyberlaneCameraDriver::ModeName(Driver.Mode())), FString(TEXT("suspended")));
  const FTransform Pose = Rig->GetActorTransform();
  F.screen = Screen::Match;
  F.loading.phase = LoadingPhase::Go;
  Input.bSuspended = false;
  Input.Pan = FVector2D::ZeroVector;
  Driver.Update(*Rig, F, Input, 1.0 / 60.0, 2560);
  TestTrue(TEXT("the match begins without a jump"), Rig->GetActorTransform().Equals(Pose, 1e-3));

  // The next match, its loading straight after the result: the camera goes to the new spawn.
  Rig->JumpTo(100, 40);
  F.screen = Screen::Result;
  Driver.Update(*Rig, F, Input, 1.0 / 60.0, 2560);
  Bodies[0].pos = Vec2{200.f, 80.f};
  F.screen = Screen::Loading;
  F.loading.phase = LoadingPhase::Loading;
  Input.bSuspended = true;
  Driver.Update(*Rig, F, Input, 1.0 / 60.0, 2560);
  TestTrue(TEXT("a new loading: the new spawn"), FVector2D(Rig->FocusX, Rig->FocusY).Equals(FVector2D(200, 80), 1e-4));

  World->DestroyWorld(false);
  return true;
}

#endif
