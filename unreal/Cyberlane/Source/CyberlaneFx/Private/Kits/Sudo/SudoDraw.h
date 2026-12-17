// What every beat file of SUDO's kit draws with: her palette, the sheet's ground axes, and one way to turn a line of
// the sheet (metres, the sheet's scale order, its three angles) into a pooled instance or a spark.
// docs/unreal/modules/fx/sudo.md: "Palette", the head of the sheet (axes) and "Writing conventions of the recipes".
// Browser reference: sudoFx/fxKit.ts (FxMeshConfig and its defaults), sudoFx/sparks.ts:212-249 (a spark's defaults).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"

namespace SudoDraw {

/** The sheet writes metres; the engine's world is centimetres. */
inline constexpr double Metre = 100.0;
inline constexpr double Cm(double Metres) {
  return Metres * Metre;
}

// The kit's colours (linear).
const FLinearColor& Apricot();      // #ffb482, the kit's accent
const FLinearColor& CoreWhite();    // #fff3e2, every star flare
const FLinearColor& WarmWhite();    // #ffe4c4, the accent of the one warm dome arch
const FLinearColor& KillGold();     // #ffcf5c
const FLinearColor& BreakRed();     // #ff3b5c, a broken Uplink and her death
const FLinearColor& GlitchViolet(); // #9e1eff

// Her sixteen pools (SudoPools.cpp).
namespace Pool {
inline const FName Seals(TEXT("sudo:seals")), Slashes(TEXT("sudo:slashes")), Wisps(TEXT("sudo:wisps")), ArcLines(TEXT("sudo:arcLines")),
    FanBlades(TEXT("sudo:fanBlades")), Spirals(TEXT("sudo:spirals")), DomeArcs(TEXT("sudo:domeArcs")), DashRibbons(TEXT("sudo:dashRibbons")),
    Whips(TEXT("sudo:whips")), Helices(TEXT("sudo:helices")), Domes(TEXT("sudo:domes")), Columns(TEXT("sudo:columns")),
    Spinners(TEXT("sudo:spinners")), Lances(TEXT("sudo:lances")), CornerBrackets(TEXT("sudo:cornerBrackets")), Starbursts(TEXT("sudo:starbursts"));
}  // namespace Pool

/** The stroke look's `Mode` (fx/sudo.md, "Stroke look"). */
namespace Stroke {
inline constexpr float Slash = 0.f, Ribbon = 1.f, Sweep = 3.f;
}
/** The seal look (fx/sudo.md, "Seal look"); `Stamp` takes its kind in Extra.x. */
namespace Seal {
inline constexpr float Ultimate = 0.f, Crater = 1.f, Sector = 2.f, Chevrons = 3.f, Uplink = 4.f, Stamp = 5.f;
inline constexpr float StampKill = 0.f, StampReentry = 1.f, StampDeath = 2.f;
}  // namespace Seal

/** The sheet's ground axes of a beat: `u` along the aim, `n` = (u.y, -u.x) the caster's right, `psi` = atan2(u.x, u.y). */
struct FAim {
  FVector U = FVector(0.0, 1.0, 0.0);
  FVector N = FVector(1.0, 0.0, 0.0);
  double Yaw = 0.0;
};
/** From any vector along the aim (a beat's `Dir` is not always normalised); one without a ground part aims along map +y. */
FAim AimOf(const FVector& Along);

/** The sheet's dir(a) = (sin a, cos a) and circ(a) = (cos a, sin a) as ground directions. */
inline FVector Dir(double Angle) {
  return FVector(FMath::Sin(Angle), FMath::Cos(Angle), 0.0);
}
inline FVector Circ(double Angle) {
  return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
}

/** The ground point under a world position, at a height in metres above the road. */
inline FVector AtHeight(const FVector& Ground, double HeightMetres) {
  return FVector(Ground.X, Ground.Y, Cm(HeightMetres));
}

/** A sheet's scale (X side, Y up, Z forward; metres) as an instance's Scale0 or Scale1. */
inline FVector Size(double X, double Y, double Z) {
  return FVector(Cm(X), Cm(Z), Cm(Y));
}
/** A sheet's velocity (ground part, metres per second upwards). */
inline FVector Velocity(const FVector& GroundMetresPerSecond, double UpMetresPerSecond) {
  return FVector(Cm(GroundMetresPerSecond.X), Cm(GroundMetresPerSecond.Y), Cm(UpMetresPerSecond));
}

/**
 * One piece of a recipe with the sheet's defaults (ease 2.2, intensity 1.8, team slot the beat's colour, accent
 * slot apricot); the caller sets what its line of the sheet says besides.
 */
FCyberlaneFxMesh Piece(FName Pool, const FCyberlaneFxBeat& Beat, float Life, const FVector& At, const FVector& Scale);

/**
 * A spinner ring from one diameter to another. A ring lies in its shape's side/forward plane and its thickness is
 * the shape's height: the ring keeps round while it grows or closes (Fx.md 9, "SUDO's spinner rings stay round"),
 * and its thickness keeps the start's.
 */
FCyberlaneFxMesh Ring(const FCyberlaneFxBeat& Beat, float Life, const FVector& At, double Size0, double Size1);

/**
 * A ground seal of a look. `sudo:seals` fades by ground, so the run time owns the instance's `Mode` (Fx.md 5.2);
 * the look travels in `P1`, as it did in the browser (fx/sudo.md, "Seal look", writes it as `Mode`).
 */
FCyberlaneFxMesh SealOn(const FCyberlaneFxBeat& Beat, float Look, float Life, const FVector& Ground, double HeightMetres, double Radius0, double Radius1);

/** A tag of a held piece that belongs to a unit or a shot: pieces of one pool and lights of one kit never share one. */
inline int32 Tag(int32 Piece, int32 Id) {
  return ((Piece & 0x3ff) << 20) ^ (Id & 0xfffff);
}

/** A push of a drawn body: slide and lift in metres, tilt in radians, the peak at the Attack share of its life. */
struct FShove {
  double Slide = 0.0, Lift = 0.0;
  float Tilt = 0.f, Life = 0.25f, Attack = 0.25f;
};
/** Pushes a unit's drawn body along a ground direction, starting at a time on the effect clock. */
void Shove(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, double StartsAt, const FVector& Along, const FShove& Motion);

/**
 * A cast with bUltimate draws the ultimate's recipe whatever its shape, and nothing of the shape's own
 * (fx/sudo.md, "Files"): SudoUltimate.cpp has no header and is reached through the registry. True when the cast
 * is an ultimate; the shape's handler then returns.
 */
bool PlayedAsUltimate(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, bool bRelease);

/** A spark with its kind's defaults (gravity 7.5 m/s2, drag 2.6 /s; a streak's stretch 3.8); sizes and speeds in the sheet's metres. */
FCyberlaneSparkSpec Spark(ECyberlaneSpark Kind, const FVector& At, const FVector& VelocityCm, const FLinearColor& Colour, double SizeMetres, float Life, float Hdr);

/** Several sparks at once; with a delay they are born then and not before (Fx.md 5.2). */
void EmitSparks(FCyberlaneFxRuntime& Fx, double Now, double Delay, TArray<FCyberlaneSparkSpec>&& Sparks);

}  // namespace SudoDraw
