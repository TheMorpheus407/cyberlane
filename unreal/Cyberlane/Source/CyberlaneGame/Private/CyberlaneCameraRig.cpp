// Reference: packages/client/src/game/camera.ts and cameraFocus.ts (CameraFocusGlide): same numbers, same behaviour.
#include "CyberlaneCameraRig.h"
#include "Camera/CameraComponent.h"
#include "CyberlaneCoords.h"

bool FCyberlaneFocusGlide::Start(double FromX, double FromY, double ToX, double ToY) {
  const double Dist = FMath::Sqrt(FMath::Square(ToX - FromX) + FMath::Square(ToY - FromY));
  StartX = FromX; StartY = FromY; TargetX = ToX; TargetY = ToY; Elapsed = 0;
  if (Dist < 0.25) { bActive = false; return false; }
  Duration = DurationFor(Dist);
  bActive = true;
  return true;
}

bool FCyberlaneFocusGlide::Step(double Dt, const FVector2D* Follow, FVector2D& Out) {
  if (!bActive) return false;
  if (Follow) { TargetX = Follow->X; TargetY = Follow->Y; }
  Elapsed += FMath::Max(0.0, Dt);
  const double U = FMath::Min(1.0, Elapsed / Duration);
  const double E = U * U * (3 - 2 * U);
  if (U >= 1) { bActive = false; Out = FVector2D(TargetX, TargetY); return true; }
  Out = FVector2D(StartX + (TargetX - StartX) * E, StartY + (TargetY - StartY) * E);
  return true;
}

ACyberlaneCameraRig::ACyberlaneCameraRig() {
  PrimaryActorTick.bCanEverTick = false;
  Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
  SetRootComponent(Camera);
  Camera->SetConstraintAspectRatio(false);
  Camera->PostProcessBlendWeight = 0.f;
  SetAspect(Aspect);
}

void ACyberlaneCameraRig::SetAspect(double InAspect) {
  Aspect = InAspect;
  // The browser keeps the vertical field of view; Unreal's camera takes the horizontal one. Under the engine's
  // AspectRatio_MaintainYFOV (BaseEngine.ini, LocalPlayer) the projection turns it back into a vertical angle with
  // the camera's own aspect ratio (CameraStackTypes.cpp, CalculateProjectionMatrixGivenViewRectangle), so that ratio
  // must be the viewport's too: left at its default of 16:9, the drawn picture was 29.8 degrees high at 3840 x 2560
  // and 45.9 at 3440 x 1440, and GroundAt, Ray and ToScreen missed it everywhere but in the centre.
  Camera->SetAspectRatio(static_cast<float>(Aspect));
  Camera->SetFieldOfView(FMath::RadiansToDegrees(2.0 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Fov) / 2.0) * Aspect)));
}

void ACyberlaneCameraRig::JumpTo(double X, double Y) {
  Glide.Cancel();
  FocusX = X; FocusY = Y;
  Clamp();
  Apply();
}

void ACyberlaneCameraRig::FocusOnRelocation(double X, double Y) {
  const double Tx = FMath::Clamp(X, 0.0, MapWidth);
  const double Ty = FMath::Clamp(Y, 4.0, MapHeight + 2);
  if (!Glide.Start(FocusX, FocusY, Tx, Ty)) { FocusX = Tx; FocusY = Ty; Apply(); }
}

void ACyberlaneCameraRig::DebugDistance(TOptional<double> D) {
  ZoomGoal = D.Get(CyberlaneCamera::ZoomDefault);
  Distance = ZoomGoal;
  Apply();
}

void ACyberlaneCameraRig::DebugPose(TOptional<double> PitchDeg, double InFov, TOptional<double> InDistance) {
  Pitch = FMath::DegreesToRadians(PitchDeg.Get(CyberlaneCamera::PitchDegrees));
  Fov = PitchDeg.IsSet() ? InFov : CyberlaneCamera::FovDegrees;
  SetAspect(Aspect);
  DebugDistance(PitchDeg.IsSet() ? InDistance : TOptional<double>());
}

void ACyberlaneCameraRig::Zoom(double DeltaY) {
  ZoomGoal = FMath::Clamp(ZoomGoal + FMath::Sign(DeltaY) * 1.2, CyberlaneCamera::ZoomMin, CyberlaneCamera::ZoomMax);
}

void ACyberlaneCameraRig::Update(double Seconds, const FVector2D* Follow, double PanX, double PanY, double Speed) {
  Distance += (ZoomGoal - Distance) * FMath::Min(1.0, Seconds * 12);
  FVector2D Step;
  if (Glide.Step(Seconds, Follow, Step)) {
    FocusX = Step.X; FocusY = Step.Y;
  } else if (Follow) {
    const double K = FMath::Min(1.0, Seconds * 30);
    FocusX += (Follow->X - FocusX) * K;
    FocusY += (Follow->Y - FocusY) * K;
  } else if (PanX != 0 || PanY != 0) {
    const double S = Speed * Seconds * (Distance / CyberlaneCamera::ZoomDefault);
    FocusX += PanX * S;
    FocusY += PanY * S;
  }
  Clamp();
  Apply();
}

void ACyberlaneCameraRig::Kick(double NowMs, double Dx, double Dz, double StrengthPx, double DurationMs, double CooldownMs) {
  if (NowMs - ImpactAt < CooldownMs && StrengthPx <= ImpactPx) return;
  const double Len = FMath::Sqrt(Dx * Dx + Dz * Dz);
  ImpactAt = NowMs;
  ImpactX = Len > 1e-4 ? Dx / Len : 1;
  ImpactZ = Len > 1e-4 ? Dz / Len : 0;
  ImpactPx = FMath::Clamp(StrengthPx, 1.5, 8.5);
  ImpactMs = FMath::Max(60.0, DurationMs);
}

void ACyberlaneCameraRig::UltPulse(double NowMs, double ZoomDipMetres, double ShakePx) {
  UltPulseAt = NowMs;
  UltZoomDip = FMath::Clamp(ZoomDipMetres, 0.4, 2.0);
  Kick(NowMs, 0.35, 0.94, ShakePx, 175, 0);
}

void ACyberlaneCameraRig::DrawImpact(double NowMs, double ViewportHeight, bool bEnabled) {
  if (!bEnabled || ViewportHeight <= 0) return;
  // three.js position (x, y up, z south) of the pose, then the offsets, then back to Unreal.
  double Px = FocusX, Py = FMath::Sin(Pitch) * Distance, Pz = FocusY + FMath::Cos(Pitch) * Distance;
  bool bMoved = false;
  const double T = FMath::Max(0.0, NowMs - ImpactAt) / ImpactMs;
  if (T >= 0 && T < 1) {
    const double MetresPerPixel = (2 * Distance * FMath::Tan(FMath::DegreesToRadians(Fov) / 2.0)) / ViewportHeight;
    const double Damp = (1 - T) * (1 - T);
    const double Wave = FMath::Cos(T * PI * 1.5);
    const double Impulse = ImpactPx * MetresPerPixel * Damp * (0.65 + 0.35 * Wave);
    Px += ImpactX * Impulse;
    Pz += (ImpactZ * Impulse) / FMath::Max(0.5, FMath::Sin(Pitch));
    bMoved = true;
  }
  const double UElapsed = NowMs - UltPulseAt;
  if (UElapsed >= 0 && UElapsed < 500 && UltZoomDip > 0.01) {
    const double Dip = UElapsed < 115 ? 1 - FMath::Pow(1 - UElapsed / 115, 2.0) : FMath::Pow(1 - (UElapsed - 115) / 385, 2.6);
    const double Pull = UltZoomDip * FMath::Max(0.0, Dip);
    Py -= FMath::Sin(Pitch) * Pull;
    Pz -= FMath::Cos(Pitch) * Pull;
    bMoved = true;
  }
  if (bMoved) SetActorLocation(CyberlaneCoords::ThreeToWorld(Px, Py, Pz));
}

void ACyberlaneCameraRig::Clamp() {
  FocusX = FMath::Clamp(FocusX, 0.0, MapWidth);
  FocusY = FMath::Clamp(FocusY, 4.0, MapHeight + 2);
}

void ACyberlaneCameraRig::Apply() {
  const FVector Pos = CyberlaneCoords::ThreeToWorld(FocusX, FMath::Sin(Pitch) * Distance, FocusY + FMath::Cos(Pitch) * Distance);
  const FVector Target = CyberlaneCoords::MapToWorld(FocusX, FocusY, 0);
  SetActorLocationAndRotation(Pos, (Target - Pos).Rotation());
}

bool ACyberlaneCameraRig::GroundAt(double NdcX, double NdcY, FVector2D& Out, double Height) const {
  // In three.js axes: the camera looks along (0, -sin p, -cos p), right is +x, up is (0, cos p, -sin p).
  const double TanHalf = FMath::Tan(FMath::DegreesToRadians(Fov) / 2.0);
  const double Sp = FMath::Sin(Pitch), Cp = FMath::Cos(Pitch);
  const double Dx = NdcX * TanHalf * Aspect;
  const double Dy = -Sp + NdcY * TanHalf * Cp;
  const double Dz = -Cp - NdcY * TanHalf * Sp;
  if (Dy >= -1e-9) return false;
  const double Oy = Sp * Distance, Oz = FocusY + Cp * Distance;
  const double T = (Height - Oy) / Dy;
  Out = FVector2D(FocusX + Dx * T, Oz + Dz * T);
  return true;
}

void ACyberlaneCameraRig::Ray(double NdcX, double NdcY, FVector& OutOrigin, FVector& OutDirection) const {
  const double TanHalf = FMath::Tan(FMath::DegreesToRadians(Fov) / 2.0);
  const double Sp = FMath::Sin(Pitch), Cp = FMath::Cos(Pitch);
  OutOrigin = FVector(FocusX, Sp * Distance, FocusY + Cp * Distance);
  OutDirection = FVector(NdcX * TanHalf * Aspect, -Sp + NdcY * TanHalf * Cp, -Cp - NdcY * TanHalf * Sp);
}

bool ACyberlaneCameraRig::ToScreen(double X, double H, double Y, double W, double Hgt, FVector2D& Out) const {
  const double TanHalf = FMath::Tan(FMath::DegreesToRadians(Fov) / 2.0);
  const double Sp = FMath::Sin(Pitch), Cp = FMath::Cos(Pitch);
  const double Rx = X - FocusX, Ry = H - Sp * Distance, Rz = Y - (FocusY + Cp * Distance);
  const double Depth = -Ry * Sp - Rz * Cp;  // along the view direction
  if (Depth <= 1e-6) { Out = FVector2D::ZeroVector; return false; }
  const double Vx = Rx / (Depth * TanHalf * Aspect);
  const double Vy = (Ry * Cp - Rz * Sp) / (Depth * TanHalf);
  Out = FVector2D((Vx + 1) / 2 * W, (1 - Vy) / 2 * Hgt);
  return Depth < 400 && FMath::Abs(Vx) < 1.2 && FMath::Abs(Vy) < 1.2;
}

TArray<FVector2D> ACyberlaneCameraRig::Footprint() const {
  TArray<FVector2D> Points;
  static const double Corners[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
  for (const auto& C : Corners) {
    FVector2D P;
    if (GroundAt(C[0], C[1], P)) Points.Add(P);
  }
  return Points;
}
