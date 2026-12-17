// Two additions to basic attacks: an arc that jumps between the units a chaining attack struck (chain arc) and
// extra bolts that leave the same muzzle towards further targets (split volley).
// docs/unreal/modules/fx/shared.md, "Passives.cpp"; Fx.md 7.1 (`shared.passives`, once per frame).
// Browser reference: figureFx/passives.ts:75-253, figureFx/pools.ts:46-94, figureFx/arcPaths.ts:139-164,
// figureFx/renderer.ts:87-95, 165-215, game.ts (observeBasicDamage, observeBasicAttack).
//
// The third passive of the sheet, the glow of a held weapon charge, is not here: the sheet records that nothing in
// play ever set a charge (only the browser's debug showcase did), and the view names no level that the glow was fed
// from. Once one is named, it is one `shared.chargePulse` per charged unit and frame at its muzzle bone.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Runtime/Muzzle.h"
#include "Shared/FigureFx.h"

namespace CyberlaneFxPassives {
namespace view = cl::view;
namespace figure = CyberlaneFxFigureFx;
using CyberlaneFxRead::Metres;

// pools.ts:6-8: rings of 20 arcs of at most 5 hop points and of 24 bolts; renderer.ts:14: 6 segments per hop.
constexpr int32 MostArcs = 20;
constexpr int32 MostHopPoints = 5;
constexpr int32 HopSegments = 6;
constexpr int32 MostBolts = 24;
constexpr double ArcLife = 0.28;
// As played, an arc's ends stand at this height whatever was struck (game.ts observeBasicDamage).
constexpr double ArcHeight = 1.15;
constexpr double ArcBow = 0.28;
// A split bolt flies at this speed and for no less and no more than these times (passives.ts:102).
constexpr double BoltSpeed = 25.0, BoltSlowest = 8.0;
constexpr double BoltShortest = 0.08, BoltLongest = 0.65;
constexpr float BoltOpacity = 0.94f;
// renderer.ts:93: over the shot bolts (6), under the ribbons (8).
constexpr float BoltOrder = 7.f;
// Free: how far the bolt's core goes over white (as the shot bolt's), and the light of an arc.
constexpr float BoltGlow = 1.4f;
constexpr float ArcGlow = 0.9f;

// A split bolt is the figure's shot at this share of its length and of its width (passives.ts:103-104).
constexpr double BoltLengthShare = 0.86, BoltWidthShare = 0.84;

/** A figure's passive (figureFx/<figure>.ts, `passive`): the style, half-width and jitter of its arc, metres. */
struct FPassive {
  FName Figure;
  int32 ArcStyle;
  float ArcHalfWidth, ArcJitter;
};

const FPassive* PassiveOf(FName Figure) {
  static const FPassive Passives[] = {
      {TEXT("sudo"), 2, 0.17f, 0.30f},  {TEXT("hush"), 1, 0.20f, 0.16f}, {TEXT("lux"), 0, 0.15f, 0.20f},  {TEXT("magpie"), 2, 0.19f, 0.34f},
      {TEXT("volty"), 2, 0.20f, 0.36f}, {TEXT("halo"), 4, 0.17f, 0.22f}, {TEXT("afk"), 3, 0.16f, 0.26f},  {TEXT("oma"), 3, 0.14f, 0.14f},
      {TEXT("opal"), 0, 0.16f, 0.15f},  {TEXT("mvp"), 4, 0.17f, 0.22f},
  };
  for (const FPassive& Passive : Passives) {
    if (Passive.Figure == Figure) return &Passive;
  }
  return nullptr;
}

/** One arc through the units a chaining attack struck (figureFx/types.ts ChainArc). World space, centimetres. */
struct FArc {
  bool bActive = false;
  double Born = 0.0;
  double Seed = 0.0;  // 0..1, the arc's own writhing
  int32 Points = 0;
  FVector Hops[MostHopPoints];
  const FPassive* Look = nullptr;
  FLinearColor Team = FLinearColor::White;
  FLinearColor Accent = FLinearColor::White;
};

/** One extra bolt in flight (figureFx/types.ts SplitBolt). */
struct FBolt {
  bool bActive = false;
  double Born = 0.0;
  double Duration = 0.0;
  FVector At = FVector::ZeroVector;      // its head
  FVector Target = FVector::ZeroVector;  // where it was sent, fixed at its start
  FVector Along = FVector(0.0, 1.0, 0.0);  // its ground direction at the start: the bolt never turns
  double Travelled = 0.0;                // ground metres
  const figure::FSilhouette* Shot = nullptr;  // the shooting figure's bolt and accent
  FLinearColor Team = FLinearColor::White;
};

/** What the passives remember of a match. */
struct FState {
  FArc Arcs[MostArcs];
  int32 ArcCursor = 0;
  uint32 ArcSeed = 1;  // passives.ts:66: seed' = seed x 1664525 + 1013904223 mod 2^32, from 1
  FBolt Bolts[MostBolts];
  int32 BoltCursor = 0;
  figure::FAnswered Answered;
};

const FName BoltPool(TEXT("shared:splitBolt"));

// The shot bolt's ribbon (ShotBolt.cpp): its head at the instance's place, its tail one unit behind along the
// shape's side axis, one unit wide.
void BoltRibbon(FCyberlaneFxShape& Shape) {
  Shape.Positions = {FVector3f(-1.f, 0.f, -0.5f), FVector3f(0.f, 0.f, -0.5f), FVector3f(0.f, 0.f, 0.5f), FVector3f(-1.f, 0.f, 0.5f)};
  Shape.UVs = {FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(1.f, 1.f), FVector2f(0.f, 1.f)};
  Shape.Triangles = {0, 1, 2, 0, 2, 3};
}

// Where a unit or structure stands, if the frame knows it, and how large it is.
bool Body(const view::Frame& Frame, view::EntityId Id, view::Vec2& OutPos, float& OutRadius, bool& bOutOperative) {
  if (const view::Entity* E = Frame.find(Id)) {
    OutPos = E->pos;
    OutRadius = E->radius;
    bOutOperative = E->kind == view::EntityKind::Operative;
    return true;
  }
  if (const view::Structure* S = CyberlaneFxRead::FindStructure(Frame, Id)) {
    OutPos = S->pos;
    OutRadius = S->radius;
    bOutOperative = false;
    return true;
  }
  return false;
}

// A chaining basic attack struck these units in order: one arc through them (passives.ts:153-183, 202-223). A
// target the frame no longer lists has no place to draw to and is left out of the arc.
void StartArc(FCyberlaneFxRuntime& Fx, FState& State, const view::Frame& Frame, const view::AttackArc& Struck) {
  static const FName BasicImpact(TEXT("basicImpact"));
  figure::FActor Actor;
  if (!figure::FindActor(Frame, Struck.attacker, Actor) || figure::KitReplaces(Actor.Profile->Figure, BasicImpact)) return;
  const FPassive* Look = PassiveOf(Actor.Profile->Figure);
  if (!Look) return;

  FVector Hops[MostHopPoints];
  int32 Points = 0;
  for (const view::EntityId Target : Struck.targets) {
    if (Points >= MostHopPoints) break;
    view::Vec2 Pos;
    float Radius = 0.f;
    bool bOperative = false;
    if (Body(Frame, Target, Pos, Radius, bOperative)) Hops[Points++] = CyberlaneFxRead::Point(Pos, ArcHeight);
  }
  if (Points < 2) return;

  FArc& Arc = State.Arcs[State.ArcCursor];
  State.ArcCursor = (State.ArcCursor + 1) % MostArcs;
  State.ArcSeed = State.ArcSeed * 1664525u + 1013904223u;
  Arc.bActive = true;
  Arc.Born = Frame.now;
  Arc.Seed = static_cast<double>(State.ArcSeed) / MAX_uint32;
  Arc.Points = Points;
  for (int32 Index = 0; Index < Points; ++Index) Arc.Hops[Index] = Hops[Index];
  Arc.Look = Look;
  Arc.Team = CyberlaneFxRead::TeamColour(Actor.Team);
  Arc.Accent = Actor.Profile->Accent;
  // Free: the arc lights the road between the first two it joins for as long as it lives.
  Fx.LightBurst(Frame.now, (Hops[0] + Hops[1]) * 0.5, Arc.Team, static_cast<float>(Metres(2.6)), 0.7f, static_cast<float>(ArcLife), 0.02f, 0);
}

// arcPaths.ts:139-164: one hop from A to B, seven points: bowed upward in the middle, thrown sideways and up and
// down by a wave that runs with the arc's age.
void HopPath(const FArc& Arc, int32 Hop, double Age, FVector* Out) {
  const FVector& A = Arc.Hops[Hop];
  const FVector& B = Arc.Hops[Hop + 1];
  const FVector Way = B - A;
  const double Ground = Way.Size2D();
  // The ground normal of the way; two ends at one place have none, and the arc stands as a loop above it.
  const FVector Normal = Ground > 0.0 ? FVector(-Way.Y, Way.X, 0.0) / Ground : FVector::ZeroVector;
  const double Jitter = Arc.Look->ArcJitter;
  for (int32 Index = 0; Index <= HopSegments; ++Index) {
    const double W = static_cast<double>(Index) / HopSegments;
    const double Envelope = FMath::Sin(W * UE_DOUBLE_PI);
    const double Sideways = FMath::Sin(W * 23.7 + Arc.Seed * 61.3 + Hop * 7.1 + Age * 14.0) * Jitter * Envelope;
    const double Lift = Envelope * ArcBow + FMath::Cos(W * 19.1 + Arc.Seed * 31.0) * Jitter * 0.35 * Envelope;
    Out[Index] = A + Way * W + Normal * Metres(Sideways) + FVector(0.0, 0.0, Metres(Lift));
  }
}

void StepArcs(FCyberlaneFxRuntime& Fx, FState& State, double Now) {
  FVector Path[HopSegments + 1];
  for (FArc& Arc : State.Arcs) {
    if (!Arc.bActive) continue;
    if (Now - Arc.Born >= ArcLife) {
      Arc.bActive = false;
      continue;
    }
    const double Age = FMath::Clamp((Now - Arc.Born) / ArcLife, 0.0, 1.0);
    figure::FRibbon Ribbon;
    Ribbon.HalfWidth = Metres(Arc.Look->ArcHalfWidth);
    Ribbon.Age = static_cast<float>(Age);
    Ribbon.Style = Arc.Look->ArcStyle;
    Ribbon.Team = Arc.Team;
    Ribbon.Accent = Arc.Accent;
    Ribbon.Glow = ArcGlow;
    // Each hop is a ribbon of its own: its u runs from the unit it leaves to the unit it reaches.
    for (int32 Hop = 0; Hop + 1 < Arc.Points; ++Hop) {
      HopPath(Arc, Hop, Age, Path);
      figure::DrawRibbon(Fx, Ribbon, MakeArrayView(Path, HopSegments + 1));
    }
  }
}

// A basic attack that splits: one extra bolt from the muzzle to each further target (passives.ts:75-110). The
// bolt is the figure's own silhouette also for HALO and HUSH, whose kits draw their shots themselves: as played.
void Volley(FCyberlaneFxRuntime& Fx, FState& State, const view::Frame& Frame, const view::AttackRelease& R) {
  if (R.extraTargets.empty()) return;
  figure::FActor Actor;
  if (!figure::FindActor(Frame, R.attacker, Actor)) return;
  if (Actor.Entity && State.Answered.Again(R.attacker, Actor.Entity->action.serial, 0)) return;

  // The muzzle as the release's own shot leaves it: towards the first target, without one along the own facing.
  FVector Aim = FVector::ZeroVector;
  if (R.target != view::kNoEntity) Aim = CyberlaneFxRead::Point(R.to) - CyberlaneFxRead::Point(R.from);
  else if (Actor.Entity && R.attacker == Frame.self.entity) Aim = CyberlaneFxRead::Direction(Actor.Entity->facing);
  const FVector Muzzle = CyberlaneFxOperativeMuzzle(Fx, R.attacker, Actor.Profile->Figure, CyberlaneFxRead::Point(R.from), Aim);

  for (const view::EntityId TargetId : R.extraTargets) {
    view::Vec2 Pos;
    float Radius = 0.f;
    bool bOperative = false;
    if (!Body(Frame, TargetId, Pos, Radius, bOperative)) continue;
    // The height a shot is sent to: a large body's 2.2 m, an Operative's 1.15 m, anything else 0.6 m.
    const FVector Target = CyberlaneFxRead::Point(Pos, Radius > 1.f ? 2.2 : bOperative ? 1.15 : 0.6);
    const FVector Way = Target - Muzzle;
    const double Ground = Way.Size2D() / Metres(1.0);

    FBolt& Bolt = State.Bolts[State.BoltCursor];
    State.BoltCursor = (State.BoltCursor + 1) % MostBolts;
    Bolt.bActive = true;
    Bolt.Born = Frame.now;
    Bolt.Duration = FMath::Clamp((Ground > 0.0 ? Ground : 1.0) / FMath::Max(BoltSlowest, BoltSpeed), BoltShortest, BoltLongest);
    Bolt.At = Muzzle;
    Bolt.Target = Target;
    Bolt.Along = Way.GetSafeNormal2D(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0));
    Bolt.Travelled = 0.0;
    Bolt.Shot = Actor.Profile;
    Bolt.Team = CyberlaneFxRead::TeamColour(Actor.Team);
  }
}

// A tag of a split bolt's instance: one per slot of the ring (0 means "no tag" to the pools).
int32 BoltTag(int32 Slot) {
  return Slot + 1;
}

// passives.ts:226-244 and renderer.ts:195-215: each frame a bolt covers the share of its remaining way that the
// frame is of its remaining time, in a straight line, ground and height together, and is gone when its time is up.
void StepBolts(FCyberlaneFxRuntime& Fx, FState& State, const view::Frame& Frame) {
  // A bolt is redrawn every frame under its tag and must outlive the frame in between (as the shot bolt's).
  const float HeldLife = static_cast<float>(FMath::Clamp(2.5 * Frame.delta, 0.04, 0.15));
  for (int32 Slot = 0; Slot < MostBolts; ++Slot) {
    FBolt& Bolt = State.Bolts[Slot];
    if (!Bolt.bActive) continue;
    const double T = (Frame.now - Bolt.Born) / Bolt.Duration;
    if (T >= 1.0) {
      Bolt.bActive = false;
      continue;
    }
    const double Share = FMath::Min(1.0, (Frame.delta / Bolt.Duration) / FMath::Max(0.05, 1.0 - T));
    const FVector Step = (Bolt.Target - Bolt.At) * Share;
    Bolt.At += Step;
    Bolt.Travelled += Step.Size2D() / Metres(1.0);

    // Its length grows out of the muzzle.
    const double Length = Bolt.Shot->Length * BoltLengthShare;
    const double Grown = FMath::Min(1.0, (0.14 + Bolt.Travelled) / FMath::Max(0.5, Length));
    FCyberlaneFxMesh Mesh;
    Mesh.Pool = BoltPool;
    Mesh.Tag = BoltTag(Slot);
    Mesh.Life = HeldLife;
    Mesh.At = Bolt.At;
    Mesh.bBillboard = true;
    Mesh.Axis = Bolt.Along;
    Mesh.Scale0 = FVector(Metres(Length * Grown), 100.0, Metres(Bolt.Shot->Width * BoltWidthShare));
    Mesh.Team = Bolt.Team;
    Mesh.Accent = Bolt.Shot->Accent;
    Mesh.Mode = Bolt.Shot->Style;
    Mesh.Extra = FVector4f(0.f, 0.f, BoltOpacity, 0.f);
    Mesh.Intensity = BoltGlow;
    Fx.Emit(Mesh);
  }
}

void SharedPassives(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const view::Frame& Frame = CyberlaneFxFrame();
  FState& State = Fx.MatchPart<FState>();
  for (const view::Event& E : Frame.events) {
    if (const auto* Struck = std::get_if<view::AttackArc>(&E.beat)) {
      StartArc(Fx, State, Frame, *Struck);
    } else if (const auto* Released = std::get_if<view::AttackRelease>(&E.beat)) {
      Volley(Fx, State, Frame, *Released);
    }
  }
  StepArcs(Fx, State, Beat.Now);
  StepBolts(Fx, State, Frame);
}
}  // namespace CyberlaneFxPassives

CYBERLANE_REGISTER(FxPool, SharedSplitBolt) {
  using namespace CyberlaneFxPassives;
  Registry.Add(BoltPool, {MostBolts, BoltOrder, false, TEXT("Shared/SplitBolt"), &BoltRibbon});
}

CYBERLANE_REGISTER(Ability, SharedPassives) {
  Registry.Add(TEXT("shared.passives"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxPassives::SharedPassives});
}
