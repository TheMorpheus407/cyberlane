// What every beat file of VOLTY's kit draws with: his colours, the sheet's ground axes of a beat, and the few calls
// his recipes are written in (a ground sheet, a line, an upright sign, loose fizz, jagged sparks, a light).
// docs/unreal/modules/fx/volty.md: the head of the sheet (palette, axes) and "VoltyFizz.cpp".
// Browser reference: voltyFx/fizz.ts:9-18, 45-175.
//
// The recipes are written as the sheet writes them: places on the road in map metres (x east, y south), heights in
// metres above the road, seconds, radians. The calls here turn them into the run time's centimetres and angles.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"

namespace VoltyFizz {

// The kit's colours (linear).
const FLinearColor& Spark();     // #ecffa8, the pale lime: the kit's accent and nearly every light
const FLinearColor& White();     // #f6fbff: star flares, a third of the fizz
const FLinearColor& BreakRed();  // #ff3b5c: a broken Uplink, in place of the team colour

/** `Mode` of a `volty:sheets` instance (fx/volty.md, "volty:sheets"). */
namespace Sheets {
inline constexpr float Lid = 0.f, Fan = 1.f, Emblem = 2.f, Lane = 3.f, Shock = 4.f;
/** The emblem's kind, its `Ex0`: full (a kill), draining (his death, a broken Uplink), refilling (his re-entry), charging to `Ex2`. */
inline constexpr float EmblemFull = 0.f, EmblemDrains = 1.f, EmblemRefills = 2.f, EmblemCharges = 3.f;
}  // namespace Sheets
/** `Mode` of a `volty:bolts` instance. */
namespace Bolts {
inline constexpr float Lightning = 0.f, Fizz = 1.f, Lock = 2.f;
}
/** `Mode` of a `volty:marks` instance. */
namespace Marks {
inline constexpr float Pop = 0.f, Bubbles = 1.f, Bolt = 2.f, Tab = 3.f, Can = 4.f;
}

/** The sheet's ground axes of a beat: `u` along the aim, `n` = (u.y, -u.x), yaw = atan2(u.x, u.y). */
struct FAim {
  FVector2D U = FVector2D(0.0, 1.0);
  FVector2D N = FVector2D(1.0, 0.0);
  double Yaw = 0.0;
};
/** From any vector along the aim (a beat's `Dir` is not always a unit vector); one without a ground part aims along map +y. */
FAim AimOf(const FVector& Along);

/** A beat's position as the sheet's ground point (map metres) and its height above the road (metres). */
inline FVector2D Road(const FVector& World) {
  return FVector2D(World.X, World.Y) * 0.01;
}
inline double HeightOf(const FVector& World) {
  return World.Z * 0.01;
}
/** A beat's length (centimetres, as the dispatch raises `Radius`, `Length`, `Width`, `DashLength`) in the sheet's metres. */
inline double Metres(float Centimetres) {
  return Centimetres * 0.01;
}
/** The sheet's dir(a) = (sin a, cos a): the ground direction of a yaw. */
inline FVector2D Dir(double Yaw) {
  return FVector2D(FMath::Sin(Yaw), FMath::Cos(Yaw));
}

/** A tag of a held piece that belongs to a unit or a shot: two pieces of one unit and two units of one piece never share one. */
enum class EHeld : int32 { Prep = 1, Uplink = 2, UplinkBolt = 3, Shot = 4 };
inline int32 Tag(EHeld Piece, int32 Id) {
  return (static_cast<int32>(Piece) << 20) ^ (Id & 0xfffff);
}

/** What a sheet's line gives beyond life, place, radius and mode. */
struct FSheetLook {
  /** Yaw of the sheet's forward axis. */
  double Yaw = 0.0;
  float Flag = 0.f;
  float Ex0 = 0.f;
  /** `Extra.z`; unset: the half width if one is given, else 0. */
  TOptional<float> Ex2;
  float Intensity = 1.15f;
  /** Half width in metres when the sheet is not round (the lane). */
  TOptional<double> HalfWidth;
  int32 Tag = 0;
  double Delay = 0.0;
};
/** A ground sheet of Radius metres, 0.096 m above the road (above the Programs' own telegraphs). */
void Sheet(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, FVector2D Centre, double Radius, float Mode, const FSheetLook& Look = {});

struct FBoltLook {
  bool bTravels = false;
  float Intensity = 1.25f;
  double Delay = 0.0;
  int32 Tag = 0;
};
/** A line lying flat from one ground point to another at Height, Width metres across. A span under 0.05 m draws nothing. */
void Bolt(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, FVector2D From, FVector2D To, double Height, double Width, float Mode,
          const FBoltLook& Look = {});
/** A line that stands at a ground point and runs Height metres up from BaseHeight (a strike from above, a rocket's jet); intensity 1.3. */
void StandingBolt(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, FVector2D At, double BaseHeight, double Height, double Width,
                  float Mode, bool bTravels = false, double Delay = 0.0);

struct FMarkLook {
  /** Metres per second: on the ground, and upwards. */
  FVector2D Drift = FVector2D::ZeroVector;
  double Rise = 0.0;
  /** Size at the end of its life, as a factor. */
  float Grow = 1.f;
  float Seed = 0.f;
  float Intensity = 1.2f;
  double Delay = 0.0;
};
/** An upright sign of Size metres (half extent) at a height, tilted towards the match camera. */
void Mark(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, float Life, FVector2D At, double Height, double Size, float Mode,
          const FMarkLook& Look = {});
/** A sign that is asked for every frame under a tag and so does not animate by its age; it leaves 0.09 s after the last call. */
void HeldMark(FCyberlaneFxRuntime& Fx, const FLinearColor& Team, FVector2D At, double Height, double Size, float Mode, int32 Tag,
              float Intensity = 1.1f);

/**
 * Loose fizz: `ScaledCount(Count)` round sparks on a disc of radius Spread that float up at about Rise m/s and
 * drift, in the given colour, his pale lime and white by turns. With a delay they start then.
 */
void Fizz(FCyberlaneFxRuntime& Fx, FVector2D At, double Height, double Spread, int32 Count, const FLinearColor& Colour, float Rise = 1.6f,
          double Delay = 0.0);
/** Jagged sparks thrown along a ground direction: what a bolt leaves where it lands. Speed in m/s. */
void Zap(FCyberlaneFxRuntime& Fx, FVector2D At, double Height, FVector2D U, int32 Count, const FLinearColor& Colour, float Speed = 8.5f);
/** A white star flare of Size metres. */
void Flare(FCyberlaneFxRuntime& Fx, FVector2D At, double Height, double Size, float Life, float Hdr);

/** The sheets' `L(colour, radius m, peak, life s, attack s, priority)` at a ground point and height; with a delay it is born then. */
void Light(FCyberlaneFxRuntime& Fx, const FLinearColor& Colour, FVector2D At, double Height, double Radius, float Peak, float Life, float Attack,
           int32 Priority, double Delay = 0.0);
/** The sheets' `HL(#ecffa8, radius, intensity, ttl)` under a tag. */
void HeldLight(FCyberlaneFxRuntime& Fx, int32 Tag, FVector2D At, double Height, double Radius, float Intensity, float Ttl, int32 Priority);

/** A hit's push of the struck body along `u` (slide and lift in metres, tilt in radians, the peak at 0.2 of its life) and how long its pose holds. */
struct FKnock {
  double Slide = 0.0, Lift = 0.0;
  float Tilt = 0.f, Life = 0.25f;
  float HitStop = 0.f;
};
void Knock(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, FVector2D U, const FKnock& Motion);

/** A kit's own camera kick for the viewer's own cast, along a ground direction. */
void Kick(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, FVector2D Along, float Pixels, float Milliseconds);

}  // namespace VoltyFizz
