// What structures and objectives show when their state changes: online again, cracked, down or destroyed, the Relay
// captured, a Wrecker killed, a Wrecker landing. docs/unreal/modules/fx/shared.md, "StructureFx.cpp"; Fx.md 7.1
// (`shared.structureOnline`, `shared.structureFracture`, `shared.objectiveBurst`, `shared.wreckerLanding`).
// The dispatch decides whether an effect is seen (visible, or the fog above a half) and gives the place, the radius
// and, for the burst, the kind in `Shape`. A mace hit's dust ring is Contact.cpp's.
// Browser reference: vfx.ts:170-199, objectiveBurst.ts:6-29.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Shared/Particles.h"

namespace CyberlaneFxStructureFx {
using CyberlaneFxParticles::FPiece;
using CyberlaneFxRead::Metres;

const FName Column(TEXT("shared:particleColumn")), Ring(TEXT("shared:particleRing")), Shards(TEXT("shared:particleShards")),
    Smoke(TEXT("shared:particleSmoke")), Pressure(TEXT("shared:particlePressure")), Glow(TEXT("shared:particleGlow"));

// A point of a recipe: metres east, south (map +y, towards the camera) and up from the beat's place on the road.
FVector From(const FCyberlaneFxBeat& Beat, double East, double South, double Up) {
  return Beat.At + FVector(Metres(East), Metres(South), Metres(Up));
}

FVector OnRoad(const FCyberlaneFxBeat& Beat) {
  return From(Beat, 0.0, 0.0, CyberlaneFxParticles::GroundHeightMetres);
}

// Free (Fx.md 2): a glow's colour above white, which the engine blooms. Its shape and alpha stay the recipe's.
FLinearColor Hot(const FLinearColor& Colour, float Times) {
  return FLinearColor(Colour.R * Times, Colour.G * Times, Colour.B * Times, Colour.A);
}

// A Gate is back: a column that rises and two rings that open (vfx.ts structureOnline).
// The beat: At the structure, Radius its radius, Team its side's colour.
void SharedStructureOnline(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const double Size = FMath::Max(3.5, 2.6 * Beat.Radius / Metres(1.0));

  FPiece Scan;
  Scan.Pool = Column;
  Scan.At = From(Beat, 0.0, 0.0, 3.0);
  Scan.Size = 1.4;
  Scan.Tall = 3.0;
  Scan.Colour = Beat.Team;
  Scan.Life = 0.9f;
  Scan.Extra = 1.f;  // the bands scroll five band lengths over the life
  CyberlaneFxParticles::Billboard(Fx, Scan);

  FPiece Opening;
  Opening.Pool = Ring;
  Opening.At = OnRoad(Beat);
  Opening.Size = Size;
  Opening.Colour = Beat.Team;
  Opening.Life = 0.6f;
  Opening.Extra = 0.2f;  // the line starts at this share of the size
  CyberlaneFxParticles::Ground(Fx, Opening);

  Opening.Size = 1.4 * Size;
  Opening.Colour = FLinearColor::White;
  Opening.Alpha = 0.7f;
  Opening.Life = 0.7f;
  Opening.Delay = 0.15;
  CyberlaneFxParticles::Ground(Fx, Opening);

  // Free: the column lights the structure and the road while it scans, and motes rise inside the first ring.
  Fx.LightBurst(Beat.Now, From(Beat, 0.0, 0.0, 2.2), Beat.Team, static_cast<float>(Metres(1.3 * Size)), 1.1f, 0.9f, 0.1f, 2);
  if (!CyberlaneFxRead::ReducedMotion(CyberlaneFxFrame())) {
    Fx.Embers(Beat.At, static_cast<float>(Metres(0.5 * Size)), Beat.Team, FLinearColor::White, Fx.ScaledCount(10), 0.9f, static_cast<float>(Metres(0.3)));
  }
}

// An outer or middle structure cracks: chips and a puff where the hull breaks (vfx.ts fracture).
// The beat: At the structure.
void SharedStructureFracture(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FLinearColor Chip = CyberlaneFxRead::Hex(TEXT("ffbd7e")), Dust = CyberlaneFxRead::Hex(TEXT("8d8582"));

  FPiece Chips;
  Chips.Pool = Shards;
  Chips.At = From(Beat, 0.0, 0.0, 2.8);
  Chips.Size = 1.2;
  Chips.Colour = Chip;
  Chips.Life = 0.14f;
  Chips.Extra = 4.f;  // four slivers
  CyberlaneFxParticles::Billboard(Fx, Chips);

  FPiece Puff;
  Puff.Pool = Smoke;
  Puff.At = From(Beat, 0.0, 0.0, 2.4);
  Puff.Size = 0.9;
  Puff.Grow = 1.7f;
  Puff.Colour = Dust;
  Puff.Alpha = 0.7f;
  Puff.Life = 0.36f;
  Puff.Rise = 1.1;
  CyberlaneFxParticles::Billboard(Fx, Puff);

  // Free: the crack throws a few sparks and a short warm light on the hull.
  Fx.LightBurst(Beat.Now, Chips.At, Chip, static_cast<float>(Metres(3.0)), 0.6f, 0.18f, 0.012f, 1);
  if (!CyberlaneFxRead::ReducedMotion(CyberlaneFxFrame())) Fx.SparkBurst(Chips.At, Chip, FLinearColor::White, Fx.ScaledCount(6), static_cast<float>(Metres(3.2)));
}

// The Relay is taken: a ring on the road, a glow before it and a column in the capturing side's colour
// (objectiveBurst.ts:9-15). Values with a second number hold when motion is reduced.
void RelayCaptured(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, double Spread, bool bReduced) {
  FPiece Line;
  Line.Pool = Ring;
  Line.At = OnRoad(Beat);
  Line.Size = 1.9 * Spread;
  Line.Colour = Beat.Team;
  Line.Alpha = bReduced ? 0.55f : 0.9f;
  Line.Life = 0.62f;
  Line.Extra = 0.5f;
  CyberlaneFxParticles::Ground(Fx, Line);

  FPiece Flash;
  Flash.Pool = Glow;
  Flash.At = From(Beat, 0.0, 0.65 * Spread, 1.5);
  Flash.Size = 1.15 * Spread;
  Flash.Colour = Hot(Beat.Team, 1.4f);
  Flash.Alpha = bReduced ? 0.4f : 0.8f;
  Flash.Life = 0.24f;
  CyberlaneFxParticles::Billboard(Fx, Flash);

  FPiece Scan;
  Scan.Pool = Column;
  Scan.At = From(Beat, 0.0, 0.0, 1.8);
  Scan.Size = 0.55 * Spread;
  Scan.Tall = 2.2;
  Scan.Colour = Beat.Team;
  Scan.Alpha = 0.85f;
  Scan.Life = 0.85f;
  Scan.Rise = bReduced ? 0.0 : 1.4;
  Scan.Extra = 1.f;
  CyberlaneFxParticles::Billboard(Fx, Scan);

  // Free: the capture lights the Relay in the side's colour, as strongly as its glow is drawn, and motes rise in the ring.
  Fx.LightBurst(Beat.Now, Flash.At, Beat.Team, static_cast<float>(Metres(3.4 * Spread)), 1.6f * Flash.Alpha, 0.6f, 0.03f, 3);
  if (!bReduced) Fx.Embers(Beat.At, static_cast<float>(Metres(1.2 * Spread)), Beat.Team, FLinearColor::White, Fx.ScaledCount(12), 1.0f, static_cast<float>(Metres(0.3)));
}

// The free part of a burst (Fx.md 2), in one place for whoever tunes it against the picture: how far above white
// its glows are drawn, its two lights (reach as a multiple of the spread, peak in the sheets' strength, seconds) and
// its secondary sparks and motes for a Node (FBody::Debris scales them per body).
constexpr float FlashHeat = 1.6f, EmberHeat = 2.2f;
constexpr double FlashLightReach = 3.6, EmberLightReach = 2.4;
constexpr float FlashLightPeak = 2.1f, FlashLightLife = 0.42f, EmberLightPeak = 0.5f, EmberLightLife = 1.5f;
constexpr float SparkCount = 22.f, SparkSize = 1.4f, SparkHdr = 2.6f, MoteCount = 12.f, MoteLife = 1.4f;
constexpr double SparkSpeed = 6.0;    // metres per second
constexpr double EmbersBegin = 0.10;  // the first ember's delay

/** What differs between the bodies that burst (objectiveBurst.ts:7, 17). */
struct FBody {
  double Height = 0.0;  // of the flash, metres
  FLinearColor Flash = FLinearColor::White;
  float Debris = 1.f;  // free: how much the body throws, against a Node
};

bool BodyOf(FName Kind, FBody& Out) {
  static const FName Node(TEXT("node")), Gate(TEXT("gate")), Core(TEXT("core")), Wrecker(TEXT("wrecker"));
  static const FLinearColor Fire = CyberlaneFxRead::Hex(TEXT("ffa454")), WreckerFire = CyberlaneFxRead::Hex(TEXT("ffa812"));
  if (Kind == Node) {
    Out = {3.1, Fire, 1.f};
  } else if (Kind == Gate) {
    Out = {2.2, Fire, 0.8f};
  } else if (Kind == Core) {
    Out = {3.8, Fire, 1.6f};
  } else if (Kind == Wrecker) {
    Out = {1.7, WreckerFire, 0.7f};
  } else {
    return false;
  }
  return true;
}

// A Node, the Core, a Gate or a Wrecker goes down: a dust front on the road, a flash before the body, embers around
// it and smoke (objectiveBurst.ts:16-28). The side's colour is not used.
// The beat: At the body, Radius its radius, Shape the kind (`relay`: Team the capturing side's colour).
void SharedObjectiveBurst(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FName Relay(TEXT("relay"));
  static const FLinearColor DustColour = CyberlaneFxRead::Hex(TEXT("ceab87")), EmberColour = CyberlaneFxRead::Hex(TEXT("ff922f")),
                            SmokeColour = CyberlaneFxRead::Hex(TEXT("797583"));
  const bool bReduced = CyberlaneFxRead::ReducedMotion(CyberlaneFxFrame());
  const double Spread = FMath::Max(1.55, Beat.Radius / Metres(1.0));
  if (Beat.Shape == Relay) {
    RelayCaptured(Fx, Beat, Spread, bReduced);
    return;
  }
  FBody Body;
  if (!BodyOf(Beat.Shape, Body)) return;

  FPiece Dust;
  Dust.Pool = Pressure;
  Dust.At = OnRoad(Beat);
  Dust.Size = 1.75 * Spread;
  Dust.Colour = DustColour;
  Dust.Alpha = bReduced ? 0.22f : 0.40f;
  Dust.Life = 0.65f;
  CyberlaneFxParticles::Ground(Fx, Dust);

  FPiece Flash;
  Flash.Pool = Glow;
  Flash.At = From(Beat, 0.0, 0.65 * Spread, Body.Height);
  Flash.Size = 1.38 * Spread;
  Flash.Colour = Hot(Body.Flash, FlashHeat);
  Flash.Alpha = bReduced ? 0.45f : 0.94f;
  Flash.Life = 0.24f;
  CyberlaneFxParticles::Billboard(Fx, Flash);

  // The embers stand on a circle 2.4 radians apart, each later, larger by thirds, shrinking as it rises.
  const int32 EmberCount = bReduced ? 2 : 6;
  for (int32 Index = 0; Index < EmberCount; ++Index) {
    const double Angle = 2.4 * Index;
    FPiece Ember;
    Ember.Pool = Glow;
    Ember.At = From(Beat, 0.76 * Spread * FMath::Cos(Angle), 0.76 * Spread * FMath::Sin(Angle), 0.26);
    Ember.Size = 0.13 + 0.06 * (Index % 3);
    Ember.Grow = 0.4f;
    Ember.Colour = Hot(EmberColour, EmberHeat);
    Ember.Life = 1.65f;
    Ember.Delay = 0.10 + 0.07 * Index;
    Ember.Rise = 0.28;
    CyberlaneFxParticles::Billboard(Fx, Ember);
  }

  const int32 SmokeCount = bReduced ? 1 : 3;
  for (int32 Index = 0; Index < SmokeCount; ++Index) {
    FPiece Puff;
    Puff.Pool = Smoke;
    Puff.At = From(Beat, 0.5 * (Index - 1), 0.75 * Spread, 0.62 * Body.Height);
    Puff.Size = 0.45 * Spread;
    Puff.Grow = 2.25f;
    Puff.Colour = SmokeColour;
    Puff.Alpha = 0.58f;
    Puff.Life = 1.65f;
    Puff.Delay = 0.085 * Index;
    Puff.Rise = 0.85;
    CyberlaneFxParticles::Billboard(Fx, Puff);
  }

  // Free from here on. The flash is a real light on the road, the wreck and the bodies around it, as strong as the
  // flash is drawn and outlasting it a little; the embers leave a low warm light for as long as they glow.
  const float Seen = Flash.Alpha / 0.94f;
  Fx.LightBurst(Beat.Now, Flash.At, Body.Flash, static_cast<float>(Metres(FlashLightReach * Spread)), FlashLightPeak * Seen * FMath::Sqrt(Body.Debris),
                FlashLightLife, 0.02f, 4);
  Fx.LightBurst(Beat.Now + EmbersBegin, From(Beat, 0.0, 0.0, 0.6), EmberColour, static_cast<float>(Metres(EmberLightReach * Spread)), EmberLightPeak * Seen,
                EmberLightLife, 0.2f, 1);
  if (bReduced) return;
  // Sparks leave the flash in every direction and fall; motes rise among the embers when those begin.
  Fx.SparkBurst(Flash.At, EmberColour, Body.Flash, Fx.ScaledCount(FMath::RoundToInt(SparkCount * Body.Debris)), static_cast<float>(Metres(SparkSpeed)), nullptr,
                0.65f, SparkSize, SparkHdr);
  const FVector Centre = Beat.At;
  const float Around = static_cast<float>(Metres(0.76 * Spread));
  const int32 Motes = FMath::RoundToInt(MoteCount * Body.Debris);
  const FLinearColor Fire = Body.Flash;
  Fx.Schedule(Beat.Now + EmbersBegin, [Centre, Around, Motes, Fire](FCyberlaneFxRuntime& Later) {
    Later.Embers(Centre, Around, EmberColour, Fire, Later.ScaledCount(Motes), MoteLife, static_cast<float>(Metres(0.26)));
  });
}

// A Wrecker's landing touches down: a dust front and puffs low over the road (vfx.ts groundImpact).
// The beat: At the Wrecker + 1.45 m along its facing.
void SharedWreckerLanding(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FLinearColor DustColour = CyberlaneFxRead::Hex(TEXT("b99c82")), PuffColour = CyberlaneFxRead::Hex(TEXT("967f72"));

  FPiece Dust;
  Dust.Pool = Pressure;
  Dust.At = OnRoad(Beat);
  Dust.Size = 3.4;
  Dust.Colour = DustColour;
  Dust.Alpha = 0.52f;
  Dust.Life = 0.48f;
  CyberlaneFxParticles::Ground(Fx, Dust);

  const int32 PuffCount = CyberlaneFxRead::ReducedMotion(CyberlaneFxFrame()) ? 1 : 3;
  for (int32 Index = 0; Index < PuffCount; ++Index) {
    FPiece Puff;
    Puff.Pool = Smoke;
    Puff.At = From(Beat, 0.55 * (Index - 1), 0.0, 0.34);
    Puff.Size = 0.76;
    Puff.Grow = 2.1f;
    Puff.Colour = PuffColour;
    Puff.Alpha = 0.48f;
    Puff.Life = 0.8f;
    Puff.Rise = 0.65;
    CyberlaneFxParticles::Billboard(Fx, Puff);
  }
}
}  // namespace CyberlaneFxStructureFx

CYBERLANE_REGISTER(Ability, SharedStructureFx) {
  using namespace CyberlaneFxStructureFx;
  Registry.Add(TEXT("shared.structureOnline"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedStructureOnline});
  Registry.Add(TEXT("shared.structureFracture"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedStructureFracture});
  Registry.Add(TEXT("shared.objectiveBurst"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedObjectiveBurst});
  Registry.Add(TEXT("shared.wreckerLanding"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedWreckerLanding});
}
