#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CyberlaneCameraRig.generated.h"

class UCameraComponent;

/** The game camera's numbers in one place (packages/client/src/game/camera.ts, CAMERA). */
namespace CyberlaneCamera {
constexpr double PitchDegrees = 52.0;
constexpr double FovDegrees = 35.0;  // vertical
constexpr double ZoomMin = 19.0;
constexpr double ZoomMax = 33.0;
constexpr double ZoomDefault = 24.0;
// cameraFocus.ts
constexpr double RelocateThresholdM = 8.0;
constexpr double MaxContinuousSpeedMps = 65.0;
constexpr double GlideMinS = 0.20;
constexpr double GlideMaxS = 0.34;
}

/** cameraFocus.ts, CameraFocusGlide: one eased focus move to a relocation's landing spot. */
struct CYBERLANEGAME_API FCyberlaneFocusGlide {
  bool bActive = false;
  double StartX = 0, StartY = 0, TargetX = 0, TargetY = 0, Elapsed = 0, Duration = CyberlaneCamera::GlideMinS;
  static double DurationFor(double Distance) { return FMath::Clamp(0.18 + Distance * 0.0022, CyberlaneCamera::GlideMinS, CyberlaneCamera::GlideMaxS); }
  bool Start(double FromX, double FromY, double ToX, double ToY);
  void Cancel() { bActive = false; }
  /** Advances by Dt; false once inactive. Follow (if given) is tracked into arrival. */
  bool Step(double Dt, const FVector2D* Follow, FVector2D& Out);
};

/**
 * camera.ts, CameraRig: fixed pitch, no rotation, a narrow zoom range. Positions are map metres (x east, y south).
 * The owner of the frame (the game module) calls Update once per frame with the point to follow or the pan input.
 */
UCLASS()
class CYBERLANEGAME_API ACyberlaneCameraRig : public AActor {
  GENERATED_BODY()
public:
  ACyberlaneCameraRig();

  void SetMapSize(double Width, double Height) { MapWidth = Width; MapHeight = Height; }
  void SetAspect(double InAspect);
  void JumpTo(double X, double Y);
  void FocusOnRelocation(double X, double Y);
  bool IsGliding() const { return Glide.bActive; }
  void DebugDistance(TOptional<double> D);
  void DebugPose(TOptional<double> PitchDeg, double Fov = CyberlaneCamera::FovDegrees, TOptional<double> InDistance = TOptional<double>());
  /** Mouse wheel: one notch changes the distance by 1.2 m within the range. */
  void Zoom(double DeltaY);
  /** One frame: Follow is the point to keep centred or null; PanX/PanY in -1..1; Speed in metres per second. */
  void Update(double Seconds, const FVector2D* Follow, double PanX, double PanY, double Speed);
  void Impact(double NowMs, double Dx = 1, double Dz = 0) { Kick(NowMs, Dx, Dz, 5.5, 115, 300); }
  void Kick(double NowMs, double Dx = 1, double Dz = 0, double StrengthPx = 4.5, double DurationMs = 115, double CooldownMs = 120);
  void UltPulse(double NowMs, double ZoomDipMetres = 1.35, double ShakePx = 6.2);
  /** Applies kick and pulse on top of the pose (after Update, before the frame is drawn). */
  void DrawImpact(double NowMs, double ViewportHeight, bool bEnabled);

  /** Ground point (map x, y) under a screen position in normalised device coordinates (-1..1, y up). */
  bool GroundAt(double NdcX, double NdcY, FVector2D& Out, double Height = 0.0) const;
  /** The ray under a screen position in map space as (x, height, y): where it starts and where it goes (not normalised). */
  void Ray(double NdcX, double NdcY, FVector& OutOrigin, FVector& OutDirection) const;
  /** Screen position (pixels) of a point given in map x, height, map y; false when outside the generous view. */
  bool ToScreen(double X, double H, double Y, double W, double Hgt, FVector2D& Out) const;
  /** The ground corners of the view, for the minimap. */
  TArray<FVector2D> Footprint() const;

  double FocusX = 0, FocusY = 0, Distance = CyberlaneCamera::ZoomDefault;
  UCameraComponent* GetCamera() const { return Camera; }

private:
  void Clamp();
  void Apply();

  UPROPERTY() TObjectPtr<UCameraComponent> Camera;
  double MapWidth = 240, MapHeight = 150, Aspect = 16.0 / 9.0;
  double ZoomGoal = CyberlaneCamera::ZoomDefault;
  double Pitch = FMath::DegreesToRadians(CyberlaneCamera::PitchDegrees);
  double Fov = CyberlaneCamera::FovDegrees;
  double ImpactX = 1, ImpactZ = 0, ImpactAt = -1e18, ImpactPx = 5.5, ImpactMs = 115, UltPulseAt = -1e18, UltZoomDip = 0;
  FCyberlaneFocusGlide Glide;
};
