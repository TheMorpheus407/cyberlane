/**
 * MVP's four clockwork shapes as calls (a gear, an emblem, a strip, a ring), her palette, and what every beat file of
 * her kit needs once: the sheet's ground axes of a beat, sparks with their kind's numbers, lights, pushes, tags.
 * docs/unreal/modules/fx/mvp.md, "MvpDraw.cpp". Browser: mvpFx/draw.ts, mvpFx/basicAttackFx.ts:11-34.
 * The calls take the sheet's units: ground points in map metres, heights in metres, seconds, radians.
 */
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"
#include "Misc/Optional.h"

namespace CyberlaneMvp {
/** Metal accent and main chip colour, sRGB #ebc76a. */
extern const FLinearColor Brass;
/** Ivory edge, flares and chips, sRGB #fff1d6. */
extern const FLinearColor Ivory;
/** Gold of mended cracks, sRGB #ffd27a. */
extern const FLinearColor Kintsugi;

/** The sheet's FACE: the tilt that turns a flat plate to the match camera. */
inline constexpr float Face = 0.66f;
/** A plate "held up" (FACE + 0.9): it stands almost upright. */
inline constexpr float HeldUp = 1.56f;
/** The wind-up key stands beside her in world ground x, at shoulder height (stageFx.ts:14-16, uplinkFx.ts:17-19). */
inline constexpr double KeySide = -1.05;
inline constexpr float KeyHeight = 1.7f;
inline constexpr double Cm = 100.0;

enum class EMvpGearStyle : uint8 { Ring = 0, Wheel = 1, Pins = 2 };
enum class EMvpSealStyle : uint8 { Dial = 0, Spring = 1, Key = 2, Disc = 3, Cracks = 4 };
enum class EMvpRackStyle : uint8 { Ticks = 0, Rack = 1, Plate = 2, Thread = 3 };
enum class EMvpRingStyle : uint8 { Plates = 0, Chime = 1, Rim = 2 };
enum class EMvpRingWipe : uint8 { None = 0, Around = 1, Open = 2 };

/** The pieces that are held (drawn again every frame under one tag) or lit by a held light. */
enum class EMvpHeld : int32 { Prep = 1, Shot = 2, Dash = 3, UplinkDisc = 4, UplinkSpring = 5, UplinkKey = 6, UplinkPins = 7 };
/** A held piece's tag for a unit or a shot: two pieces never share one, whatever the ids are. */
inline int32 Tag(EMvpHeld Piece, int32 Id) {
  return (static_cast<int32>(Piece) << 24) ^ (Id & 0xffffff);
}

/**
 * Toothed ring, spoked wheel or circle of pins. Size is the quad's half-width in metres (tooth tips reach 0.86 of
 * it), Size1 where it grows to. Speed is in teeth per second (signed), in steps when bRatchet. Drift is the ground
 * velocity in m/s. Phase in radians.
 */
struct FCyberlaneMvpGearCall {
  EMvpGearStyle Style = EMvpGearStyle::Ring;
  float Size = 0.3f;
  TOptional<float> Size1 = {};
  int32 Teeth = 10;
  float Speed = 0;
  bool bRatchet = false;
  float Tilt = 0;
  float Yaw = 0;
  FVector2D Drift = FVector2D::ZeroVector;
  float Hdr = 1.1f;
  float Ease = 2.6f;
  float Phase = 0;
  int32 Tag = 0;
  double Delay = 0;
};
void Gear(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, double H, const FLinearColor& Team, const FCyberlaneMvpGearCall& Call);

/**
 * Dial, spring, key, disc or cracks. Count: the spring's coils, or the share of the dial's life in which its hand
 * completes the sweep. Speed: the dial's whole sweep in radians, key clicks per second, radians per second for the
 * spring and the disc. bGround: a decal on the road, which also gives way inside team rings.
 */
struct FCyberlaneMvpSealCall {
  EMvpSealStyle Style = EMvpSealStyle::Dial;
  float Size = 1.f;
  TOptional<float> Size1 = {};
  float Count = 0;
  float Speed = 0;
  bool bGround = false;
  float Tilt = 0;
  float Yaw = 0;
  float Hdr = 1.0f;
  float Ease = 2.6f;
  float Phase = 0;
  int32 Tag = 0;
  double Delay = 0;
};
void Seal(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, double H, const FLinearColor& Team, const FCyberlaneMvpSealCall& Call);

/** Ticks, rack, plate or thread: a strip that starts at the point and runs along Yaw. Swing is yaw spin in rad/s. */
struct FCyberlaneMvpRackCall {
  EMvpRackStyle Style = EMvpRackStyle::Ticks;
  float Length = 1.f;
  TOptional<float> Length1 = {};
  float Width = 0.15f;
  int32 Count = 1;
  bool bNavy = false;
  float Swing = 0;
  float Tilt = 0;
  float Yaw = 0;
  float Hdr = 1.1f;
  float Ease = 2.6f;
  int32 Tag = 0;
  double Delay = 0;
};
void Rack(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, double H, const FLinearColor& Team, const FCyberlaneMvpRackCall& Call);

/**
 * Plates, chime or rim with Count repeats. Share is the part of the circle that is drawn, centred on Yaw. Spin is
 * yaw spin in rad/s, Rise the vertical speed in m/s, Phase in turns.
 */
struct FCyberlaneMvpRingCall {
  EMvpRingStyle Style = EMvpRingStyle::Plates;
  float Radius = 1.f;
  TOptional<float> Radius1 = {};
  int32 Count = 12;
  float Share = 1;
  EMvpRingWipe Wipe = EMvpRingWipe::None;
  float Spin = 0;
  float Rise = 0;
  float Tilt = 0;
  float Yaw = 0;
  float Hdr = 1.1f;
  float Ease = 2.6f;
  float Phase = 0;
  int32 Tag = 0;
  double Delay = 0;
};
void Ring(FCyberlaneFxRuntime& Fx, float Life, const FVector2D& At, double H, const FLinearColor& Team, const FCyberlaneMvpRingCall& Call);

/** Throw ScaledCount(Count) chips about the unit ground direction U at Speed m/s. Every third is a streak; every
 * fifth takes Colour, every fourth of the rest ivory, the others brass. */
void CogChips(FCyberlaneFxRuntime& Fx, const FVector2D& At, double H, const FVector2D& U, int32 Count, float Speed, const FLinearColor& Colour);

/** The sheet's ground axes of a beat: u the aim, n = (u.y, -u.x) its side, yaw(u) = atan2(u.x, u.y). */
struct FMvpAim {
  FVector2D U = FVector2D(0, 1);
  FVector2D N = FVector2D(1, 0);
  float Yaw = 0;
};
FMvpAim AimOf(const FVector& Dir);
inline float YawOf(const FVector2D& U) { return static_cast<float>(FMath::Atan2(U.X, U.Y)); }
/** A world point as the sheet's ground point (map metres) and its height above the road (metres). */
inline FVector2D Road(const FVector& World) { return CyberlaneCoords::WorldToMap(World); }
inline double HeightOf(const FVector& World) { return World.Z / Cm; }
inline FVector Point(const FVector2D& At, double H) { return CyberlaneCoords::MapToWorld(At.X, At.Y, H); }
/** A beat's length (centimetres) in metres. */
inline double Metres(float Centimetres) { return Centimetres / Cm; }
/** The ground point at distance R from Centre under the sheet's angle A: Centre + R (sin a, cos a). */
inline FVector2D Around(const FVector2D& Centre, double A, double R) { return Centre + R * FVector2D(FMath::Sin(A), FMath::Cos(A)); }

/** Spark(kind, at, h, ground velocity, rise, colour, size, life, hdr) with the kind's gravity, drag and stretch. */
void Spark(FCyberlaneFxRuntime& Fx, ECyberlaneSpark Kind, const FVector2D& At, double H, const FVector2D& Ground, double Rise, const FLinearColor& Colour,
           float Size, float Life, float Hdr);
/** StarFlare at a ground point and height, size in metres. */
void Flare(FCyberlaneFxRuntime& Fx, const FVector2D& At, double H, const FLinearColor& Colour, float Size, float Life, float Hdr);
/** Embers on a disc of Radius metres on the road, starting BaseHeight metres up. */
void Embers(FCyberlaneFxRuntime& Fx, const FVector2D& At, double Radius, const FLinearColor& Team, const FLinearColor& Accent, int32 Count, float Life,
            double BaseHeight);
/** L(colour, radius m, peak, life, attack, priority) at a ground point and height, born at Now. */
void Light(FCyberlaneFxRuntime& Fx, double Now, const FLinearColor& Colour, const FVector2D& At, double H, double Radius, float Peak, float Life, float Attack,
           int32 Priority);
/** HL(colour, radius m, intensity, ttl) at a ground point and height. */
void HeldLight(FCyberlaneFxRuntime& Fx, int32 HeldTag, const FLinearColor& Colour, const FVector2D& At, double H, double Radius, float Intensity, float Ttl,
               int32 Priority);

/** A push of a drawn body: slide and lift in metres, tilt in radians, the peak at the Attack share of its life. */
struct FMvpPush {
  double Slide = 0, Lift = 0;
  float Tilt = 0, Life = 0.25f, Attack = 0.25f;
};
void Push(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, double StartsAt, const FVector2D& U, const FMvpPush& Motion);
}  // namespace CyberlaneMvp
