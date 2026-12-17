// Flat shapes on the ground for Programs and aim.
// Design: docs/unreal/modules/fx/shared.md, "Holograms.{h,cpp}", "Declarations".
// Browser: packages/client/src/game/holograms.ts
//          packages/client/src/game/holoPatterns.ts
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"

/** Flat shape drawn on the road. */
enum class ECyberlaneHoloKind : uint8 {
  /** Rectangle tapering to a point. */
  Line,
  /** Sector around the aim direction. */
  Cone,
  /** Filled disc. */
  Circle,
  /** Band between two radii. */
  Ring,
  /** Four corner brackets. */
  Target,
  /** Thin circle with inward ticks. */
  Range,
  /** Flying head and tail. */
  Bolt,
  /** Turning hexagon. */
  Shield
};

/** Damage type pattern in the fill. */
enum class ECyberlaneHoloLook : uint8 {
  /** Offset rows of dots. */
  None,
  /** Diagonal hatching. */
  Kinetic,
  /** Honeycomb with lit cells. */
  Tech,
  /** Horizontal interference blocks. */
  Override
};

/** One flat shape. Draw and Flash apply the shape limits. */
struct FCyberlaneHoloShape {
  /** Ground shape to draw. */
  ECyberlaneHoloKind Kind = ECyberlaneHoloKind::Circle;
  /** Ground point in centimetres (Z ignored): line start, cone apex, centre or bolt head. */
  FVector At = FVector::ZeroVector;
  /** Ground-plane unit direction, or (1, 0) for a shape without a direction. */
  FVector2D Dir = FVector2D(1, 0);
  /** Line length or bolt travel in centimetres. Negative bolt travel means no limit. */
  float Length = 0.f;
  /** Full line or bolt width in centimetres. */
  float Width = 0.f;
  /** Radius in centimetres. Used as cone range, ring outer radius or shield apothem. */
  float Radius = 0.f;
  /** Inner ring radius in centimetres. */
  float Inner = 0.f;
  /** Full cone angle in degrees. */
  float AngleDegrees = 0.f;
  /** Bolt flight height in centimetres. */
  float Height = 10.f;
};

/** How the shape is drawn. */
struct FCyberlaneHoloStyle {
  /** Shape colour in linear colour space. */
  FLinearColor Colour = FLinearColor::White;
  /** Damage type pattern. */
  ECyberlaneHoloLook Look = ECyberlaneHoloLook::None;
  /** Opacity clamped to 0..1. Negative selects 0.7 for Draw or 1 for Flash. */
  float Opacity = -1.f;
  /** Draw on the warning layer. */
  bool bWarn = false;
  /** Fraction reached from 0 to 1. Negative disables progress. */
  float Progress = -1.f;
  /** Show the invalid style with grey colour and a dashed outline. */
  bool bInvalid = false;
};

/** The range, zone, mark and warning layers of one runtime. */
class FCyberlaneFxHolograms {
public:
  /** Show the shape for this frame. Call every frame it should stay visible. */
  void Draw(const FCyberlaneHoloShape& Shape, const FCyberlaneHoloStyle& Style);

  /** Show the shape for 250 ms starting at Now, the runtime clock in seconds. */
  void Flash(double Now, const FCyberlaneHoloShape& Shape, const FCyberlaneHoloStyle& Style);

  /** Write draws since the last Step and flashes live at Now (seconds), then clear the draws. */
  void Step(double Now);

  FCyberlaneFxHolograms();
  ~FCyberlaneFxHolograms();

private:
  friend FCyberlaneFxHolograms& CyberlaneFxHolograms(FCyberlaneFxRuntime& Runtime);
  /** The layers' components and what was asked for since the last Step: the body's own. */
  struct FLayers;
  TUniquePtr<FLayers> Layers;
};

/** The holograms of a runtime: made on the first call (their components on the runtime's spark actor), destroyed with it. */
FCyberlaneFxHolograms& CyberlaneFxHolograms(FCyberlaneFxRuntime& Runtime);
