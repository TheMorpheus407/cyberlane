// What every beat file of LUX's kit draws with besides her marks (LuxMarks.h): her palette, the names of her pools
// and of their looks, one way to turn a line of her sheet (metres, the sheet's scale order, its three angles) into a
// pooled instance, a trail or a push, and what the kit remembers of a unit and of a shot across frames.
// docs/unreal/modules/fx/lux.md: "Palette", "Pools", "Writing conventions of the recipes".
// Browser reference: luxFx/palette.ts, luxFx/draw.ts, luxFx/luxFxManager.ts:60-84 (the manager's maps).
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Lux/LuxMarks.h"

namespace LuxDraw {

/** The sheet writes metres; the engine's world is centimetres. */
inline constexpr double Metre = 100.0;
inline constexpr double Cm(double Metres) {
  return Metres * Metre;
}

// The kit's colours (linear).
inline const FLinearColor& Pearl() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("fff4e4")));
  return Colour;
}
inline const FLinearColor& Champagne() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("f2d39b")));
  return Colour;
}
inline const FLinearColor& Gold() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("d9a441")));
  return Colour;
}
inline const FLinearColor& CutRed() {
  static const FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("ff3b5c")));
  return Colour;
}

// Her seven pools (LuxPools.cpp).
namespace Pool {
inline const FName Glyphs(TEXT("lux:glyphs")), FlatGlyphs(TEXT("lux:flatGlyphs")), Ribbons(TEXT("lux:ribbons")), Ground(TEXT("lux:ground")),
    Cones(TEXT("lux:cones")), Blades(TEXT("lux:blades")), Beams(TEXT("lux:beams"));
}  // namespace Pool

/** The glyph look's `Mode`, and the two programmes of the shutter's `Extra.x`. */
namespace Glyph {
inline constexpr float Ring = 0.f, Shutter = 1.f, Eye = 2.f, Lips = 3.f, Brackets = 4.f, RecordDot = 5.f;
inline constexpr float Closes = -1.f, Opens = -2.f;
}  // namespace Glyph
/** The ribbon look's `Mode`. */
namespace Ribbon {
inline constexpr float Gloss = 0.f, Fibre = 1.f, Light = 2.f;
}
/** The beam look's `Mode`. */
namespace Beam {
inline constexpr float Shot = 0.f, Lock = 1.f, Growing = 2.f, Fading = 3.f;
}
/** The light look's `Mode` (the pool decides which is drawn; both pools read it). */
namespace Light {
inline constexpr float Cone = 0.f, Blade = 1.f;
}
/** The ground look (the sheet's `Mode` of `lux:ground`; it travels in P1, see OnRoad). */
namespace Road {
inline constexpr float Pool = 0.f, Sector = 1.f, Runway = 2.f;
}

/** The ground point under a world position, at a height in metres above the road. */
inline FVector AtHeight(const FVector& Ground, double HeightMetres) {
  return FVector(Ground.X, Ground.Y, Cm(HeightMetres));
}
/** A ground direction of the sheet (u, n, dir(a)) as a world vector. */
inline FVector Flat(const FVector2D& Ground) {
  return FVector(Ground.X, Ground.Y, 0.0);
}
/** The sheet's dir(a) = (sin a, cos a). */
inline FVector2D Dir(double Angle) {
  return FVector2D(FMath::Sin(Angle), FMath::Cos(Angle));
}
/** A sheet's scale (X side, Y up, Z forward; metres) as an instance's Scale0 or Scale1. */
inline FVector Size(double X, double Y, double Z) {
  return FVector(Cm(X), Cm(Z), Cm(Y));
}
/** A beat's length (the dispatch gives centimetres) in the sheet's metres. */
inline double Metres(double Centimetres) {
  return Centimetres / Metre;
}

/** One piece of a recipe with the sheet's defaults (ease 2.2, intensity 1.8, accent slot champagne). */
inline FCyberlaneFxMesh Piece(FName InPool, const FLinearColor& Team, float Life, const FVector& At, const FVector& Scale) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = InPool;
  Mesh.Life = Life;
  Mesh.At = At;
  Mesh.Scale0 = Scale;
  Mesh.Team = Team;
  Mesh.Accent = Champagne();
  return Mesh;
}
/** A billboarded glyph of a look: `lux:glyphs` scales evenly, from one half size to another (metres). */
inline FCyberlaneFxMesh Card(float Look, const FLinearColor& Team, float Life, const FVector& At, double From, double To) {
  FCyberlaneFxMesh Mesh = Piece(Pool::Glyphs, Team, Life, At, FVector(Cm(From)));
  if (To != From) Mesh.Scale1 = FVector(Cm(To));
  Mesh.bBillboard = true;
  Mesh.Mode = Look;
  return Mesh;
}
/** A glyph lying on the road (`lux:flatGlyphs`) of a look, from one half size to another (metres), at a height. */
inline FCyberlaneFxMesh RoadGlyph(float Look, const FLinearColor& Team, float Life, const FVector& Ground, double HeightMetres, double From, double To) {
  FCyberlaneFxMesh Mesh = Piece(Pool::FlatGlyphs, Team, Life, AtHeight(Ground, HeightMetres), Size(From, 1.0, From));
  if (To != From) Mesh.Scale1 = Size(To, 1.0, To);
  Mesh.Mode = Look;
  return Mesh;
}
/**
 * A piece of `lux:ground` of a look. The pool fades by ground, so the run time owns the instance's `Mode`
 * (Fx.md 5.2) and the look travels in `P1` (Shaders/Lux/Ground.ush reads it there), as SUDO's seals do.
 */
inline FCyberlaneFxMesh OnRoad(float Look, const FLinearColor& Team, float Life, const FVector& Ground, const FVector& Scale, float Intensity) {
  FCyberlaneFxMesh Mesh = Piece(Pool::Ground, Team, Life, AtHeight(Ground, 0.09), Scale);
  Mesh.P1 = Look;
  Mesh.Intensity = Intensity;
  return Mesh;
}

/** A recipe's socket trail: half width in metres; team slot and intensity as the recipe names them, accent champagne. */
inline FCyberlaneFxTrail Trail(float Look, double HalfWidthMetres, float Record, float Fade, float Window, const FLinearColor& Team, float Intensity) {
  FCyberlaneFxTrail T;
  T.Mode = Look;
  T.HalfWidth = static_cast<float>(Cm(HalfWidthMetres));
  T.Record = Record;
  T.Fade = Fade;
  T.Window = Window;
  T.Team = Team;
  T.Accent = Champagne();
  T.Intensity = Intensity;
  return T;
}

/** A push of a drawn body: slide and lift in metres, tilt in radians, the peak at the Attack share of its life. */
struct FShove {
  double Slide = 0.0, Lift = 0.0;
  float Tilt = 0.f, Life = 0.25f, Attack = 0.25f;
};
inline void Shove(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, double StartsAt, const FVector2D& Along, const FShove& Motion) {
  FCyberlaneBodyPush Push;
  Push.Dir = Along;
  Push.Slide = static_cast<float>(Cm(Motion.Slide));
  Push.Lift = static_cast<float>(Cm(Motion.Lift));
  Push.Tilt = Motion.Tilt;
  Push.Life = Motion.Life;
  Push.Attack = Motion.Attack;
  Fx.Push(Unit, StartsAt, Push);
}

/** A light burst of the sheet, `L(colour, radius m, peak, life, attack, priority)`, born after a delay and not before (Fx.md 5.2 and 9). */
inline void LightAfter(FCyberlaneFxRuntime& Fx, double Now, double Delay, const FVector& At, const FLinearColor& Colour, double RadiusMetres, float Peak, float Life,
                       float Attack, int32 Priority) {
  const float Radius = static_cast<float>(Cm(RadiusMetres));
  if (Delay <= 0.0) {
    Fx.LightBurst(Now, At, Colour, Radius, Peak, Life, Attack, Priority);
    return;
  }
  Fx.Schedule(Now + Delay, [At, Colour, Radius, Peak, Life, Attack, Priority](FCyberlaneFxRuntime& Runtime) {
    Runtime.LightBurst(Runtime.Clock(), At, Colour, Radius, Peak, Life, Attack, Priority);
  });
}

/** Embers of the sheet (radius and base height in metres, the count before the budget), born after a delay. */
inline void EmbersAfter(FCyberlaneFxRuntime& Fx, double Now, double Delay, const FVector& Ground, double RadiusMetres, const FLinearColor& Team,
                        const FLinearColor& Accent, int32 Count, float Life, double BaseHeightMetres) {
  const auto Rise = [Centre = AtHeight(Ground, 0.0), Radius = static_cast<float>(Cm(RadiusMetres)), Team, Accent, Count, Life,
                     Base = static_cast<float>(Cm(BaseHeightMetres))](FCyberlaneFxRuntime& Runtime) {
    Runtime.Embers(Centre, Radius, Team, Accent, Runtime.ScaledCount(Count), Life, Base);
  };
  if (Delay <= 0.0) Rise(Fx);
  else Fx.Schedule(Now + Delay, Rise);
}

/**
 * A cast with bUltimate draws the crown's recipe whatever its shape, and nothing of the shape's own (fx/lux.md,
 * "Files"): LuxCrown.cpp has no header and is reached through the registry. True when the cast is an ultimate;
 * the shape's handler then returns.
 */
inline bool PlayedAsUltimate(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, bool bRelease) {
  if (!Beat.bUltimate) return false;
  static const FName Anticipation(TEXT("lux.castSelfAnticipation")), Release(TEXT("lux.castSelfRelease"));
  const FCyberlaneAbilityEntry* Crown = CyberlaneAbilityRegistry().Find(bRelease ? Release : Anticipation);
  if (Crown && Crown->Play) Crown->Play(Fx, Beat);
  return true;
}

/** What the kit remembers of one LUX (luxFxManager.ts: drawn, meleeWindupAt, meleeStrokeAt, rangedWindups, dashSeenAt). */
struct FUnitMemory {
  FVector Ground = FVector::ZeroVector;      // where she was last drawn
  FLinearColor Team = FLinearColor::White;   // her side's colour as last drawn
  bool bDrawn = false;
  double MeleeWindupAt = -1e9;               // the last melee wind-up that pushed her
  double MeleeStrokeAt = -1e9;               // the last sweep stroke started
  double RangedSeen = -1e9;                  // the last frame of a ranged wind-up
  float RangedLength = 0.f;                  // its length when first seen
  bool bIrisAsked = false;                   // PIP's iris was asked to close for this wind-up
  double DashSeen = -1e9;                    // the last frame of a dash
};
/** A Program shot by its id (luxFxManager.ts: shots): where it was first seen, where last, when it last shed glitter. */
struct FShotMemory {
  FVector Start = FVector::ZeroVector, Last = FVector::ZeroVector;
  FLinearColor Team = FLinearColor::White;
  double Seen = 0.0, Shed = -1e9;
};
/** One per match (FCyberlaneFxRuntime::MatchPart). */
struct FMemory {
  TMap<cl::view::EntityId, FUnitMemory> Units;
  TMap<int32, FShotMemory> Shots;
};
inline FMemory& Memory(FCyberlaneFxRuntime& Fx) {
  return Fx.MatchPart<FMemory>();
}

}  // namespace LuxDraw
