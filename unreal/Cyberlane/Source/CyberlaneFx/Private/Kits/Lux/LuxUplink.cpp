// LUX's Uplink channel, transitions and respawn, from docs/unreal/modules/fx/lux.md
// and Fx.md §9. Browser reference: packages/client/src/game/luxFx/uplinkFx.ts (1-171).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"
#include "LuxMarks.h"

namespace {
constexpr double Cm = 100.0;
constexpr float RingRadius = 1.9f;
constexpr float RingQuad = RingRadius / 0.9f;
constexpr float Hold = 0.1f;

constexpr float GlyphRing = 0.f;
constexpr float GlyphShutter = 1.f;
constexpr float GlyphRecDot = 5.f;
constexpr float ShutterOpens = -2.f;
constexpr float LightCone = 0.f;
constexpr float BeamShot = 0.f;

const FLinearColor Pearl(FColor::FromHex(TEXT("fff4e4")));
const FLinearColor Champagne(FColor::FromHex(TEXT("f2d39b")));
const FLinearColor CutRed(FColor::FromHex(TEXT("ff3b5c")));

const FName FlatGlyphs(TEXT("lux:flatGlyphs"));
const FName UprightGlyphs(TEXT("lux:glyphs"));
const FName Cones(TEXT("lux:cones"));
const FName Beams(TEXT("lux:beams"));

FVector AtHeight(const FVector& Ground, double Height) {
  return FVector(Ground.X, Ground.Y, Height * Cm);
}

void VerticalLine(FCyberlaneFxRuntime& Fx, const FVector& Ground, const FLinearColor& Team, bool bDown) {
  FCyberlaneFxMesh Beam;
  Beam.Pool = Beams;
  Beam.Life = 0.3f;
  Beam.At = AtHeight(Ground, bDown ? 15.0 : 0.2);
  // Slight ground offset keeps the aim's azimuth well-defined along the vertical.
  Beam.Aim = AtHeight(Ground, bDown ? 0.2 : 15.0) + FVector(0.0, 0.1, 0.0);
  // CrossedBands spans local Y (0..1) with X/Z half-widths; MeshPools scales Y by distance in metres.
  Beam.Scale0 = FVector(0.28, 1.0, 0.28) * Cm;
  Beam.Team = Team;
  Beam.Accent = Champagne;
  Beam.Mode = BeamShot;
  Beam.Intensity = 1.4f;
  Beam.Extra.X = 15.f;
  Fx.Emit(Beam);
}

void Aftermath(FCyberlaneFxRuntime& Fx, double Now, double Delay, const FVector& Ground, const FLinearColor& Team, float From, float To) {
  FCyberlaneFxMesh Ring;
  Ring.Pool = FlatGlyphs;
  Ring.Delay = Delay;
  Ring.Life = 0.9f;
  Ring.At = AtHeight(Ground, 0.095);
  Ring.Scale0 = FVector(RingQuad * From, RingQuad * From, 1.0) * Cm;
  Ring.Scale1 = FVector(RingQuad * To, RingQuad * To, 1.0) * Cm;
  Ring.Team = Team;
  Ring.Accent = Champagne;
  Ring.Mode = GlyphRing;
  Ring.Intensity = 1.5f;
  Ring.Extra = FVector4f(0.f, 0.8f, 1.f, 0.f);
  Ring.Ease = 4.f;
  Fx.Emit(Ring);

  const FVector Centre = AtHeight(Ground, 0.0);
  const auto EmitEmbers = [Centre, Team](FCyberlaneFxRuntime& Runtime) {
    Runtime.Embers(Centre, RingRadius * 0.9f * Cm, Pearl, Team, Runtime.ScaledCount(10), 1.2f, 0.2f * Cm);
  };
  if (Delay > 0.0) Fx.Schedule(Now + Delay, EmitEmbers);
  else EmitEmbers(Fx);
}

void Channel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const float P = Beat.Progress;
  const float Ant = Beat.Anticipation;
  const int32 Id = Beat.Source;
  const FLinearColor Led = Beat.bEnemy ? CutRed : Beat.Team;
  const FVector Ground = AtHeight(Beat.At, 0.0);

  FCyberlaneFxMesh Ring;
  Ring.Pool = FlatGlyphs;
  Ring.Life = Hold;
  Ring.At = AtHeight(Ground, 0.095);
  Ring.Scale0 = FVector(RingQuad, RingQuad, 1.0) * Cm;
  Ring.Rot = CyberlaneFxRot(UE_DOUBLE_PI);
  Ring.Team = Led;
  Ring.Accent = Champagne;
  Ring.Mode = GlyphRing;
  Ring.Intensity = 1.4f + 0.3f * Ant;
  Ring.P1 = 1.f;
  Ring.Extra = FVector4f(FMath::Max(0.002f, P), 0.9f, 1.f, 1.f);
  Ring.Tag = 4000 + Id;
  Fx.Emit(Ring);

  if (Ant > 0.f) {
    FCyberlaneFxMesh Shutter;
    Shutter.Pool = FlatGlyphs;
    Shutter.Life = Hold;
    Shutter.At = AtHeight(Ground, 0.1);
    Shutter.Scale0 = FVector(RingQuad, RingQuad, 1.0) * Cm;
    Shutter.Team = Led;
    Shutter.Accent = Champagne;
    Shutter.Mode = GlyphShutter;
    Shutter.Intensity = 1.2f;
    Shutter.P1 = 1.f;
    Shutter.Extra = FVector4f(1.f - Ant, 0.7f, 1.f, 0.25f * Ant);
    Shutter.Tag = 4100 + Id;
    Fx.Emit(Shutter);
  }

  const float CrownSize = 0.3f + 0.12f * P + 0.08f * Ant;
  FCyberlaneFxMesh Crown;
  Crown.Pool = FlatGlyphs;
  Crown.Life = Hold;
  CyberlaneLuxOnSocket(Fx, Crown, Beat.Source, TEXT("headTop"), Ground, FVector(0.0, 0.0, 0.3 * Cm));
  Crown.Scale0 = FVector(CrownSize, CrownSize, 1.0) * Cm;
  Crown.Team = Led;
  Crown.Accent = Champagne;
  Crown.Mode = GlyphRing;
  Crown.Intensity = 1.5f + 0.4f * P;
  Crown.P1 = 1.f;
  Crown.Extra = FVector4f(0.f, 2.2f, 0.f, 1.f);
  Crown.Tag = 4200 + Id;
  Fx.Emit(Crown);

  const float Haze = 1.3f - 0.5f * Ant;
  FCyberlaneFxMesh Cone;
  Cone.Pool = Cones;
  Cone.Life = Hold;
  Cone.At = AtHeight(Ground, 0.02);
  Cone.Scale0 = FVector(Haze, Haze, 7.0 + 2.0 * P) * Cm;
  Cone.Team = Led;
  Cone.Accent = Champagne;
  Cone.Mode = LightCone;
  Cone.Intensity = 1.4f;
  Cone.P1 = 1.f;
  Cone.Extra.X = 0.3f + 0.4f * P + 0.5f * Ant;
  Cone.Tag = 4300 + Id;
  Fx.Emit(Cone);

  FCyberlaneFxMesh Dot;
  Dot.Pool = UprightGlyphs;
  Dot.Life = Hold;
  CyberlaneLuxOnSocket(Fx, Dot, Beat.Source, TEXT("pip"), Ground, FVector(0.0, 0.0, 0.17 * Cm));
  Dot.bBillboard = true;
  Dot.Scale0 = FVector(0.07 * Cm);
  Dot.Team = Led;
  Dot.Accent = Champagne;
  Dot.Mode = GlyphRecDot;
  Dot.Intensity = 1.6f;
  Dot.P1 = 1.f;
  Dot.Tag = 4400 + Id;
  Fx.Emit(Dot);

  if (Beat.bMote) {
    FRandomStream& Random = Fx.Random();
    const float Angle = Random.FRandRange(0.f, 2.f * UE_PI);
    const float Radius = 0.7f + 0.9f * Random.FRand();
    FCyberlaneSparkSpec Mote;
    Mote.Kind = Ant > 0.f ? ECyberlaneSpark::Streak : ECyberlaneSpark::Ember;
    Mote.Origin = Ground + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.3 + 1.4 * Random.FRand()) * Cm;
    Mote.Velocity = FVector(0.0, 0.0, (1.6 + 2.0 * P + 5.0 * Ant) * Cm);
    Mote.Colour = Random.FRand() < 0.5f ? Pearl : Led;
    Mote.Size = (0.08f + 0.06f * Random.FRand()) * Cm;
    Mote.Life = 1.0f + 0.4f * Random.FRand();
    Mote.Hdr = 1.6f;
    Mote.Gravity = -0.8f * Cm;
    Mote.Drag = 0.5f;
    Fx.Sparks().Emit(Mote);
  }

  Fx.LightHold(4000 + Id, AtHeight(Ground, 1.6), Pearl, 2.6f * Cm, 0.48f + 0.3f * P + 0.36f * Ant, 0.09f, 4);
}

void Depart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector Ground = AtHeight(Beat.At, 0.0);
  VerticalLine(Fx, Ground, Beat.Team, false);

  FCyberlaneFxMesh Shutter;
  Shutter.Pool = FlatGlyphs;
  Shutter.Life = 0.5f;
  Shutter.At = AtHeight(Ground, 0.1);
  Shutter.Scale0 = FVector(RingQuad, RingQuad, 1.0) * Cm;
  Shutter.Team = Beat.Team;
  Shutter.Accent = Champagne;
  Shutter.Mode = GlyphShutter;
  Shutter.Intensity = 1.2f;
  Shutter.Extra = FVector4f(0.f, 0.7f, 1.f, 0.3f);
  Fx.Emit(Shutter);

  CyberlaneLuxSparkle(Fx, AtHeight(Ground, 1.3), 1.9f, 0.16f);
  Aftermath(Fx, Beat.Now, 0.0, Ground, Beat.Team, 1.f, 1.5f);
  CyberlaneLuxGlitter(Fx, AtHeight(Ground, 1.2), FVector::UpVector, 14, 7.f, 0.5f);
  Fx.LightBurst(Beat.Now, AtHeight(Ground, 1.6), Pearl, 3.0f * Cm, 1.32f, 0.4f, 0.015f, 4);
}

void Arrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector Ground = AtHeight(Beat.At, 0.0);
  VerticalLine(Fx, Ground, Beat.Team, true);

  FCyberlaneFxMesh Shutter;
  Shutter.Pool = FlatGlyphs;
  Shutter.Life = 0.5f;
  Shutter.At = AtHeight(Ground, 0.1);
  Shutter.Scale0 = FVector(RingQuad, RingQuad, 1.0) * Cm;
  Shutter.Team = Beat.Team;
  Shutter.Accent = Champagne;
  Shutter.Mode = GlyphShutter;
  Shutter.Intensity = 1.2f;
  Shutter.Extra = FVector4f(ShutterOpens, 0.7f, 1.f, 0.3f);
  Fx.Emit(Shutter);

  FCyberlaneFxMesh Cone;
  Cone.Pool = Cones;
  Cone.Life = 0.6f;
  Cone.At = AtHeight(Ground, 0.02);
  Cone.Scale0 = FVector(1.2, 1.2, 8.0) * Cm;
  Cone.Team = Beat.Team;
  Cone.Accent = Champagne;
  Cone.Mode = LightCone;
  Cone.Intensity = 1.5f;
  Fx.Emit(Cone);

  Fx.Schedule(Beat.Now + 0.05, [Chest = AtHeight(Ground, 1.3)](FCyberlaneFxRuntime& Runtime) {
    CyberlaneLuxSparkle(Runtime, Chest, 1.7f, 0.16f);
  });
  Aftermath(Fx, Beat.Now, 0.05, Ground, Beat.Team, 1.7f, 1.f);
  Fx.LightBurst(Beat.Now, AtHeight(Ground, 1.4), Pearl, 3.0f * Cm, 1.32f, 0.6f, 0.02f, 4);
}

// Re-entry on the base pad: "Chat, we're live." The arrival of a teleport, and her ring light coming back on above
// her (luxFxManager.ts:356-359, reactionFx.ts:119-133).
void Respawn(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  Arrive(Fx, Beat);
  const FVector Above = AtHeight(Beat.At, 2.15);
  FCyberlaneFxMesh Ring;
  Ring.Pool = FlatGlyphs;
  Ring.Delay = 0.1;
  Ring.Life = 0.9f;
  Ring.At = Above;
  Ring.Scale0 = FVector(0.15, 0.15, 1.0) * Cm;
  Ring.Scale1 = FVector(0.5, 0.5, 1.0) * Cm;
  Ring.Team = Beat.Team;
  Ring.Accent = Champagne;
  Ring.Mode = GlyphRing;
  Ring.Intensity = 1.8f;
  Ring.Extra = FVector4f(0.f, 2.2f, 0.f, 1.f);
  Ring.Ease = 4.f;
  Fx.Emit(Ring);
  Fx.Schedule(Beat.Now + 0.1, [Above](FCyberlaneFxRuntime& Runtime) { CyberlaneLuxSparkle(Runtime, Above, 0.8f); });
}

void BreakChannel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector Ground = AtHeight(Beat.At, 0.0);

  FCyberlaneFxMesh Ring;
  Ring.Pool = FlatGlyphs;
  Ring.Life = 0.5f;
  Ring.At = AtHeight(Ground, 0.095);
  Ring.Scale0 = FVector(RingQuad, RingQuad, 1.0) * Cm;
  Ring.Scale1 = FVector(RingQuad * 1.15, RingQuad * 1.15, 1.0) * Cm;
  Ring.Team = CutRed;
  Ring.Accent = CutRed;
  Ring.Mode = GlyphRing;
  Ring.Intensity = 1.5f;
  Ring.Extra = FVector4f(0.62f, 1.0f, 1.f, 1.f);
  Fx.Emit(Ring);

  FCyberlaneFxMesh Shutter;
  Shutter.Pool = FlatGlyphs;
  Shutter.Life = 0.4f;
  Shutter.At = AtHeight(Ground, 0.1);
  Shutter.Scale0 = FVector(RingQuad, RingQuad, 1.0) * Cm;
  Shutter.Team = CutRed;
  Shutter.Accent = CutRed;
  Shutter.Mode = GlyphShutter;
  Shutter.Intensity = 1.2f;
  Shutter.Extra = FVector4f(0.12f, 0.7f, 1.f, 0.3f);
  Fx.Emit(Shutter);

  CyberlaneLuxGlitter(Fx, AtHeight(Ground, 1.2), FVector(0.0, 0.0, 0.6), 10, 5.f, 1.0f);
  Fx.LightBurst(Beat.Now, AtHeight(Ground, 1.0), CutRed, 2.4f * Cm, 0.72f, 0.34f, 0.015f, 2);
}
}  // namespace

CYBERLANE_REGISTER(Ability, LuxUplink) {
  static const FName Kit(TEXT("lux"));
  Registry.Add(TEXT("lux.uplinkChannel"), FCyberlaneAbilityEntry{Kit, &Channel});
  Registry.Add(TEXT("lux.uplinkDepart"), FCyberlaneAbilityEntry{Kit, &Depart});
  Registry.Add(TEXT("lux.uplinkArrive"), FCyberlaneAbilityEntry{Kit, &Arrive});
  Registry.Add(TEXT("lux.respawn"), FCyberlaneAbilityEntry{Kit, &Respawn});
  Registry.Add(TEXT("lux.uplinkBreak"), FCyberlaneAbilityEntry{Kit, &BreakChannel});
}
