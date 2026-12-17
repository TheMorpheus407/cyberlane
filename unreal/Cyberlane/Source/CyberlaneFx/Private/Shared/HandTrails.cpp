// The ribbon behind an attacking or casting hand (or tail, cane, key): one per gesture, in the figure's style, for
// 0.20 to 0.46 s. This file decides when a trail starts, keeps the 32 trails, samples their bones and lays each
// trail's path for the frame; the ribbon along the path is Shared/FigureFx.h's.
// docs/unreal/modules/fx/shared.md, "HandTrails.cpp"; Fx.md 7.1 (`shared.handTrails`, once per frame).
// Browser reference: figureFx/planner.ts:45-165, 217-221, figureFx/arcPaths.ts:5-136, figureFx/renderer.ts:99-163,
// figureFx/<figure>.ts (the specs), basicAttackSync.ts (the prep trails), game.ts (ensurePrepWhipTrail,
// cancelAttackPrep, the own release, releaseAttack, triggerFigureCastFx, the omaCasts).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFigureRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Runtime/Muzzle.h"
#include "Runtime/PrepTrail.h"
#include "Runtime/Shapes.h"
#include "Shared/FigureFx.h"

namespace CyberlaneFxHandTrails {
namespace view = cl::view;
namespace figure = CyberlaneFxFigureFx;
using CyberlaneFxRead::Metres;

// planner.ts and pools.ts: a ring of 32 trails, 24 bone samples each; renderer.ts:12: 22 segments.
constexpr int32 MostTrails = 32;
constexpr int32 MostSamples = 24;
constexpr int32 Segments = figure::RibbonPoints - 1;
// A bone sample is taken only this far from the last one (planner.ts:147): SUDO's tail 0.05 m, every other 0.02 m.
constexpr double TailStep = 0.05, HandStep = 0.02;
// SUDO's ribbon on her live tail (renderer.ts:114-137): sampled over the first 36 % of its life, kept below her
// bar and outside her body, and not followed into the tail's rebound.
constexpr double TailSampledUntilAge = 0.36;
constexpr double TailHighest = 1.46, TailNearest = 0.46;
constexpr double ReboundStep = 0.04, ReboundCosine = 0.30;
// The own melee strike of a figure without a prep trail starts no higher than this (game.ts, the own release).
constexpr double OwnMeleeHighest = 1.46;
// Action::reach at or below this is a melee strike (events.h, AttackWindup::melee).
constexpr float MeleeReach = 1.2f;
// OMA's own casts are drawn at their release (omaTimingSync.ts): within this of it; her dash once she has moved
// this far, or this long after its launch was due (12 ticks).
constexpr double OmaReleaseWithin = 0.008;
constexpr double OmaDashMoved = 0.14;
constexpr double OmaDashLate = 12.0 / view::kTicksPerSecond;
constexpr int32 MostHeldCasts = 4;
// Free: how far the white-hot spine goes over white (Ribbon.ush).
constexpr float Glow = 0.6f;

enum class ESweep : uint8 { Overhead, Horizontal, Fan, Slam, Halo, Dash, Thrust };
/** The gestures a profile has a trail for, in the order of its rows. */
enum class EGesture : uint8 { Ranged, Melee, CastLine, CastCone, CastCircle, CastTarget, CastMove, CastSelf };

/** One trail of a profile (figureFx/types.ts MotionArcSpec): seconds, metres, degrees. */
struct FSpec {
  FName Bone;
  float Duration;
  float HalfWidth;
  int32 Style;
  ESweep Sweep;
  float Radius, Height, SpanDegrees;
  float SideBias;  // positive along the sheet's n = (f.y, -f.x)
};

/** A figure's trail during the own wind-up (basicAttackSync.ts, prepTrail). */
struct FPrep {
  FName SeedBone;          // sampled as the trail's first point; none: the trail waits for its bone
  float HighestSample;     // metres; 0: not capped
  float MinReleaseRadius;  // the release's muzzle point joins the trail only this far from its origin; 0: always
  float FreezeFraction;    // at the release the trail is at least this old; negative: left as it is
};

struct FFigure {
  FName Figure;
  bool bFollowsTail;  // SUDO: the ribbon runs through the bone's samples instead of a sweep
  bool bSnapsToHand;  // the sweep's last point is drawn to the newest sample (every figure but MVP, MAGPIE, HALO, OMA, HUSH)
  bool bHasPrep;
  FPrep Prep;
  FSpec Specs[8];  // by EGesture
};

// The duration of a row that Runtime/PrepTrail.h holds (the dispatch times `basicPrep` by the same number).
constexpr float InPrepTrail = 0.f;

// The profiles whose trails are drawn. HALO's and HUSH's sixteen specs are not here: their kits replace the hand
// trails, and the dispatch times their wind-up without a trail. LUX and AFK have none.
const FFigure* FigureOf(FName Figure) {
  using enum ESweep;
  static const FName Tail(TEXT("spring_tail_end")), Hand(TEXT("socket_hand_r")), Head(TEXT("socket_head_top")), Cane(TEXT("cane_tip")),
      Key(TEXT("windup_key"));
  static const FPrep NoPrep{NAME_None, 0.f, 0.f, -1.f};
  static const FFigure Figures[] = {
      {TEXT("sudo"), true, false, true, {NAME_None, 1.46f, 0.46f, 0.28f},
       {{Tail, InPrepTrail, 0.145f, 0, Overhead, 0.96f, 1.32f, 148.f, -0.34f},
        {Tail, InPrepTrail, 0.165f, 0, Horizontal, 1.12f, 1.04f, 155.f, 0.f},
        {Tail, 0.34f, 0.28f, 0, Overhead, 1.45f, 1.55f, 170.f, -0.08f},
        {Tail, 0.36f, 0.34f, 0, Fan, 1.85f, 1.35f, 165.f, 0.f},
        {Tail, 0.36f, 0.28f, 0, Slam, 1.45f, 1.50f, 160.f, -0.18f},
        {Tail, 0.30f, 0.24f, 0, Overhead, 1.30f, 1.38f, 135.f, -0.32f},
        {Tail, 0.32f, 0.24f, 0, Dash, 1.35f, 0.95f, 80.f, 0.f},
        {Tail, 0.40f, 0.28f, 0, Halo, 1.25f, 1.62f, 310.f, 0.f}}},
      {TEXT("magpie"), false, false, true, {Hand, 0.f, 0.f, -1.f},
       {{Hand, InPrepTrail, 0.34f, 5, Horizontal, 1.32f, 1.18f, 135.f, -0.28f},
        {Hand, InPrepTrail, 0.40f, 5, Horizontal, 1.55f, 1.12f, 160.f, -0.15f},
        {Hand, 0.28f, 0.22f, 5, Thrust, 1.40f, 1.18f, 100.f, -0.20f},
        {Hand, 0.30f, 0.25f, 5, Fan, 1.72f, 1.15f, 155.f, 0.f},
        {Hand, 0.30f, 0.24f, 5, Slam, 1.42f, 1.30f, 145.f, -0.16f},
        {Hand, 0.24f, 0.20f, 5, Horizontal, 1.28f, 1.18f, 120.f, -0.24f},
        {Hand, 0.26f, 0.23f, 5, Dash, 1.32f, 1.05f, 80.f, -0.14f},
        {Hand, 0.34f, 0.22f, 5, Halo, 1.28f, 1.24f, 280.f, 0.f}}},
      {TEXT("volty"), false, true, false, NoPrep,
       {{Hand, 0.28f, 0.28f, 2, Horizontal, 1.25f, 1.10f, 135.f, -0.34f},
        {Hand, 0.30f, 0.36f, 2, Horizontal, 1.45f, 1.05f, 165.f, 0.f},
        {Hand, 0.34f, 0.30f, 2, Thrust, 1.35f, 1.12f, 105.f, -0.18f},
        {Hand, 0.36f, 0.36f, 2, Fan, 1.75f, 1.15f, 165.f, 0.f},
        {Hand, 0.36f, 0.30f, 2, Slam, 1.35f, 1.45f, 155.f, -0.16f},
        {Hand, 0.30f, 0.26f, 2, Thrust, 1.25f, 1.15f, 115.f, -0.26f},
        {Head, 0.34f, 0.34f, 2, Dash, 1.35f, 1.20f, 85.f, 0.f},
        {Hand, 0.42f, 0.32f, 2, Halo, 1.30f, 1.25f, 320.f, 0.f}}},
      {TEXT("oma"), false, false, false, NoPrep,
       {{Cane, 0.20f, 0.11f, 3, Thrust, 0.98f, 0.86f, 65.f, -0.18f},
        {Cane, 0.24f, 0.18f, 3, Slam, 0.88f, 0.68f, 155.f, -0.14f},
        {Cane, 0.24f, 0.11f, 3, Thrust, 1.06f, 0.86f, 65.f, -0.16f},
        {Cane, 0.28f, 0.16f, 3, Fan, 1.08f, 0.56f, 122.f, -0.06f},
        {Cane, 0.28f, 0.16f, 3, Slam, 0.94f, 0.56f, 165.f, -0.14f},
        {Cane, 0.26f, 0.16f, 3, Thrust, 0.92f, 0.78f, 65.f, -0.12f},
        {Cane, 0.32f, 0.22f, 3, Dash, 1.25f, 0.65f, 70.f, 0.f},
        {Cane, 0.42f, 0.24f, 3, Halo, 1.32f, 0.82f, 320.f, 0.f}}},
      {TEXT("opal"), false, true, false, NoPrep,
       {{Hand, 0.24f, 0.05f, 0, Thrust, 1.25f, 1.38f, 95.f, -0.20f},
        {Hand, 0.26f, 0.05f, 0, Horizontal, 1.42f, 1.18f, 155.f, 0.f},
        {Hand, 0.30f, 0.11f, 0, Thrust, 1.40f, 1.36f, 95.f, -0.16f},
        {Hand, 0.32f, 0.11f, 0, Fan, 1.75f, 1.22f, 155.f, 0.f},
        {Hand, 0.32f, 0.11f, 0, Slam, 1.35f, 1.46f, 140.f, -0.16f},
        {Hand, 0.26f, 0.11f, 0, Thrust, 1.30f, 1.40f, 100.f, -0.22f},
        {Head, 0.28f, 0.11f, 0, Dash, 1.35f, 1.35f, 75.f, 0.f},
        {Hand, 0.36f, 0.11f, 0, Halo, 1.30f, 1.50f, 320.f, 0.f}}},
      {TEXT("mvp"), false, false, false, NoPrep,
       {{Hand, 0.26f, 0.14f, 0, Overhead, 0.96f, 1.32f, 135.f, -0.22f},
        {Hand, 0.24f, 0.155f, 0, Horizontal, 1.02f, 1.04f, 215.f, 0.f},
        {Hand, 0.28f, 0.15f, 4, Thrust, 1.25f, 1.32f, 110.f, -0.14f},
        {Hand, 0.30f, 0.18f, 0, Fan, 1.38f, 1.22f, 165.f, 0.f},
        {Hand, 0.30f, 0.16f, 0, Slam, 1.15f, 1.34f, 145.f, -0.14f},
        {Hand, 0.24f, 0.13f, 0, Thrust, 0.96f, 1.18f, 105.f, -0.14f},
        {Key, 0.22f, 0.125f, 4, Dash, 0.62f, 0.98f, 75.f, 0.f},
        {Hand, 0.34f, 0.15f, 0, Halo, 1.06f, 1.48f, 320.f, 0.f}}},
  };
  for (const FFigure& Entry : Figures) {
    if (Entry.Figure == Figure) return &Entry;
  }
  return nullptr;
}

// The profile a figure's trails are drawn from; none for a figure without specs or whose kit replaces the trails.
const FFigure* DrawnFigure(FName Figure) {
  static const FName HandTrails(TEXT("handTrails"));
  const FFigure* Entry = FigureOf(Figure);
  return Entry && !figure::KitReplaces(Figure, HandTrails) ? Entry : nullptr;
}

// A gesture's trail as it is started (planner.ts:45-76).
FSpec SpecFor(const FFigure& Figure, EGesture Gesture, int32 Combo) {
  FSpec Spec = Figure.Specs[static_cast<int32>(Gesture)];
  if (Gesture != EGesture::Ranged && Gesture != EGesture::Melee) return Spec;
  const bool bMelee = Gesture == EGesture::Melee;
  const float PrepLife = CyberlaneFxPrepTrailLife(Figure.Figure, bMelee, Combo);
  if (PrepLife > 0.f) Spec.Duration = PrepLife;
  if (Figure.bFollowsTail) {
    // SUDO's combo variants. They also name another sweep, radius, height, span and side bias each, which her
    // ribbon on the live tail never reads: the half-width is what is seen of them (and the duration, above).
    if (!bMelee && Combo > 0 && Combo % 3 == 1) Spec.HalfWidth = 0.10f;
    else if (!bMelee && Combo > 0 && Combo % 3 == 2) Spec.HalfWidth = 0.11f;
    else if (bMelee && Combo % 2 == 1) Spec.HalfWidth = 0.115f;
  }
  return Spec;
}

// The cast's gesture from the Program's shape (figureFx/catalog.ts castKindOf).
EGesture GestureOf(view::AimShape Shape, view::CastAim Aim) {
  switch (Shape) {
    case view::AimShape::Line: return EGesture::CastLine;
    case view::AimShape::Cone: return EGesture::CastCone;
    case view::AimShape::Circle: return EGesture::CastCircle;
    case view::AimShape::Target: return EGesture::CastTarget;
    case view::AimShape::Move: return EGesture::CastMove;
    case view::AimShape::Nova:
    case view::AimShape::Self: return EGesture::CastSelf;
    case view::AimShape::None: break;
  }
  if (Aim == view::CastAim::Enemy || Aim == view::CastAim::Ally) return EGesture::CastTarget;
  return Aim == view::CastAim::Point ? EGesture::CastCircle : EGesture::CastSelf;
}

/** One live trail (figureFx/types.ts ActiveTrail). World space, centimetres. */
struct FTrail {
  bool bActive = false;
  uint32 Started = 0;  // which start of the match this is: tells a slot the ring has given to another trail
  view::EntityId Unit = view::kNoEntity;
  const FFigure* Figure = nullptr;
  FSpec Spec{};
  FLinearColor Team = FLinearColor::White;
  FLinearColor Accent = FLinearColor::White;
  FVector Origin = FVector::ZeroVector;  // the body's ground point when the trail started
  FVector Forward = FVector(0.0, 1.0, 0.0);
  FVector Left = FVector(1.0, 0.0, 0.0);
  double Born = 0.0;
  int32 SampleCount = 0;
  FVector Samples[MostSamples];
};

/** An own cast of OMA that waits for its release. */
struct FHeldCast {
  bool bWaiting = false;
  bool bDash = false;
  uint32 Serial = 0;
  FName Program;
  EGesture Gesture = EGesture::CastSelf;
  double ReleaseAt = 0.0;
  view::Vec2 Start;
  view::Vec2 Aim;
  view::EntityId Target = view::kNoEntity;
};

/** What the hand trails remember of a match. */
struct FState {
  FTrail Trails[MostTrails];
  int32 Cursor = 0;
  uint32 Starts = 0;
  figure::FAnswered Answered;
  // The own Operative: its profile, looked up once per body.
  view::EntityId OwnId = view::kNoEntity;
  const FFigure* OwnFigure = nullptr;
  const figure::FSilhouette* OwnProfile = nullptr;
  float OwnLead = 0.f;  // seconds before the release at which its wind-up's trail starts; 0: none
  // The own wind-up's trail: its slot, which start it was, and the attack it belongs to.
  int32 PrepSlot = INDEX_NONE;
  uint32 PrepStarted = 0;
  uint32 PrepAction = 0;
  bool bPrepAnswered = false;  // PrepAction has had its trail, or its release
  FHeldCast Held[MostHeldCasts];
};

// planner.ts:141-165.
void PushSample(FTrail& Trail, const FVector& At) {
  const int32 Count = Trail.SampleCount;
  if (Count > 0) {
    const double Step = Metres(Trail.Figure->bFollowsTail ? TailStep : HandStep);
    if (FVector::DistSquared(At, Trail.Samples[Count - 1]) < Step * Step) return;
  }
  if (Count < MostSamples) {
    Trail.Samples[Count] = At;
    Trail.SampleCount = Count + 1;
    return;
  }
  for (int32 Index = 1; Index < MostSamples; ++Index) Trail.Samples[Index - 1] = Trail.Samples[Index];
  Trail.Samples[MostSamples - 1] = At;
}

// planner.ts:96-137. The ring's next slot, whether or not its trail has ended. `Aim` is a map direction of any
// length; a zero one faces map (0, 1).
FTrail& Start(FState& State, double Now, view::EntityId Unit, const FFigure& Figure, const figure::FSilhouette& Profile, const FSpec& Spec, view::Team Team,
              view::Vec2 Origin, FVector2D Aim, const FVector* FirstSample) {
  FTrail& Trail = State.Trails[State.Cursor];
  State.Cursor = (State.Cursor + 1) % MostTrails;
  const double Length = Aim.Size();
  const FVector2D Facing = Length > 1e-4 ? Aim / Length : FVector2D(0.0, 1.0);
  Trail.bActive = true;
  Trail.Started = ++State.Starts;
  Trail.Unit = Unit;
  Trail.Figure = &Figure;
  Trail.Spec = Spec;
  Trail.Team = CyberlaneFxRead::TeamColour(Team);
  Trail.Accent = Profile.Accent;
  Trail.Origin = CyberlaneFxRead::Point(Origin);
  Trail.Forward = FVector(Facing.X, Facing.Y, 0.0);
  Trail.Left = FVector(Facing.Y, -Facing.X, 0.0);
  Trail.Born = Now;
  Trail.SampleCount = 0;
  if (FirstSample) PushSample(Trail, *FirstSample);
  return Trail;
}

FTrail* PrepTrail(FState& State) {
  if (State.PrepSlot < 0 || State.PrepSlot >= MostTrails) return nullptr;
  FTrail& Trail = State.Trails[State.PrepSlot];
  return Trail.bActive && Trail.Started == State.PrepStarted ? &Trail : nullptr;
}

// game.ts cancelAttackPrep: a wind-up that does not come to its release takes its trail with it at once.
void CancelPrep(FState& State) {
  if (FTrail* Trail = PrepTrail(State)) Trail->bActive = false;
  State.PrepSlot = INDEX_NONE;
}

FVector2D Towards(view::Vec2 From, view::Vec2 To) {
  return FVector2D(To.x - From.x, To.y - From.y);
}

FVector Capped(FVector At, double HighestMetres) {
  if (HighestMetres > 0.0) At.Z = FMath::Min(At.Z, Metres(HighestMetres));
  return At;
}

// The own wind-up (game.ts ensurePrepWhipTrail): a figure with a prep trail starts its attack's trail its lead
// before the release, the moment the dispatch raises `basicWindup`. The browser also waited for the attack clip to
// be prepared; the view does not say that, and the dispatch does not wait for it either.
void OwnWindup(FCyberlaneFxRuntime& Fx, FState& State, const view::Frame& Frame) {
  const view::Entity* Own = Frame.find(Frame.self.entity);
  if (!Own || !Frame.self.alive) {
    CancelPrep(State);
    return;
  }
  if (State.OwnId != Own->id) {
    State.OwnId = Own->id;
    const FName Figure = Own->kind == view::EntityKind::Operative ? CyberlaneFxRead::Name(Own->subtype) : FName();
    State.OwnFigure = DrawnFigure(Figure);
    State.OwnProfile = figure::SilhouetteOf(Figure);
    // The lead is the figure's attack timing (Figures), the number the dispatch raises `basicWindup` by.
    const FCyberlaneFigureEntry* Timing = CyberlaneFigureRegistry().Find(Figure);
    State.OwnLead = Timing ? Timing->Sync.TrailLead : 0.f;
  }
  const view::Action& Act = Own->action;
  const bool bAttacks = Act.kind == view::ActionKind::Attack;
  if (State.PrepSlot != INDEX_NONE && !(bAttacks && Act.serial == State.PrepAction)) CancelPrep(State);
  const FFigure* Figure = State.OwnFigure;
  if (!Figure || !State.OwnProfile || !Figure->bHasPrep || !bAttacks || Act.releaseAt <= Frame.now) return;
  if (State.bPrepAnswered && State.PrepAction == Act.serial) return;
  if (State.OwnLead <= 0.f || Act.releaseAt - Frame.now > State.OwnLead) return;

  const bool bMelee = Act.reach <= MeleeReach;
  // Towards the target as it is drawn; one that is not seen, where it stood; none, the default facing.
  const view::Entity* Target = Frame.find(Act.target);
  const FVector2D Aim = Target ? Towards(Own->pos, Target->pos) : Act.target != view::kNoEntity ? Towards(Own->pos, Act.aim) : FVector2D::ZeroVector;
  FVector Seed;
  const bool bSeeded = !Figure->Prep.SeedBone.IsNone() && Fx.Socket(Own->id, Figure->Prep.SeedBone, Seed);
  if (bSeeded) Seed = Capped(Seed, Figure->Prep.HighestSample);
  const FSpec Spec = SpecFor(*Figure, bMelee ? EGesture::Melee : EGesture::Ranged, Act.combo);
  const FTrail& Trail = Start(State, Frame.now, Own->id, *Figure, *State.OwnProfile, Spec, Own->team, Own->pos, Aim, bSeeded ? &Seed : nullptr);
  State.PrepSlot = static_cast<int32>(&Trail - State.Trails);
  State.PrepStarted = Trail.Started;
  State.PrepAction = Act.serial;
  State.bPrepAnswered = true;
}

// A basic attack leaves its attacker (game.ts: the own release, and releaseAttack for everybody else).
void Release(FCyberlaneFxRuntime& Fx, FState& State, const view::Frame& Frame, const view::AttackRelease& R) {
  figure::FActor Actor;
  if (!figure::FindActor(Frame, R.attacker, Actor)) return;
  const FFigure* Figure = DrawnFigure(Actor.Profile->Figure);
  if (!Figure) return;
  if (Actor.Entity && State.Answered.Again(R.attacker, Actor.Entity->action.serial, 0)) return;
  const bool bOwn = R.attacker == Frame.self.entity;

  // Towards the target; without one the own facing, and map (0, 1) for everybody else.
  FVector2D Aim = FVector2D::ZeroVector;
  if (R.target != view::kNoEntity) Aim = Towards(R.from, R.to);
  else if (bOwn && Actor.Entity) Aim = FVector2D(Actor.Entity->facing.x, Actor.Entity->facing.y);
  const FVector Muzzle = CyberlaneFxOperativeMuzzle(Fx, R.attacker, Actor.Profile->Figure, CyberlaneFxRead::Point(R.from), FVector(Aim.X, Aim.Y, 0.0));
  const EGesture Gesture = R.melee ? EGesture::Melee : EGesture::Ranged;

  if (bOwn && Figure->bHasPrep) {
    // The wind-up's trail takes the release: the muzzle point joins it, and it is made old enough to stop
    // following the bone. Without one (the wind-up was not seen) the trail starts now.
    FTrail* Prep = PrepTrail(State);
    State.PrepSlot = INDEX_NONE;
    if (Actor.Entity) {
      State.PrepAction = Actor.Entity->action.serial;
      State.bPrepAnswered = true;
    }
    const FVector Leaves = Capped(Muzzle, Figure->Prep.HighestSample);
    if (!Prep) {
      Start(State, Frame.now, R.attacker, *Figure, *Actor.Profile, SpecFor(*Figure, Gesture, R.combo), Actor.Team, R.from, Aim, &Leaves);
      return;
    }
    const double Nearest = Metres(Figure->Prep.MinReleaseRadius);
    if (Nearest <= 0.0 || FVector::Dist2D(Leaves, Prep->Origin) >= Nearest) PushSample(*Prep, Leaves);
    if (Figure->Prep.FreezeFraction >= 0.f) Prep->Born = FMath::Min(Prep->Born, Frame.now - Prep->Spec.Duration * Figure->Prep.FreezeFraction);
    return;
  }
  // Every other trail of a basic attack is a melee strike's.
  if (!R.melee) return;
  const FVector Leaves = bOwn ? Capped(Muzzle, OwnMeleeHighest) : Muzzle;
  Start(State, Frame.now, R.attacker, *Figure, *Actor.Profile, SpecFor(*Figure, Gesture, R.combo), Actor.Team, R.from, Aim, &Leaves);
}

// game.ts triggerFigureCastFx: the cast's trail from the caster's ground point towards the aim, its first sample the muzzle.
void StartCast(FCyberlaneFxRuntime& Fx, FState& State, double Now, view::EntityId Caster, const FFigure& Figure, const figure::FSilhouette& Profile,
               view::Team Team, EGesture Gesture, view::Vec2 From, FVector2D Aim) {
  const FVector Muzzle = CyberlaneFxOperativeMuzzle(Fx, Caster, Profile.Figure, CyberlaneFxRead::Point(From), FVector(Aim.X, Aim.Y, 0.0));
  Start(State, Now, Caster, Figure, Profile, SpecFor(Figure, Gesture, 0), Team, From, Aim, &Muzzle);
}

// A cast begins (game.ts: the own cast, castClip for the others). The browser left out a Program that strikes its
// target directly; the view does not name those, so their casts get a trail like every other.
void Cast(FCyberlaneFxRuntime& Fx, FState& State, const view::Frame& Frame, const view::CastStart& C) {
  figure::FActor Actor;
  if (!figure::FindActor(Frame, C.caster, Actor)) return;
  const FFigure* Figure = DrawnFigure(Actor.Profile->Figure);
  if (!Figure) return;
  // The recall is no cast to the eye: the Uplink's beats draw it.
  for (const view::ProgramSlot& Slot : Frame.self.programs) {
    if (Slot.uplink && !Slot.id.empty() && Slot.id == C.program) return;
  }
  const uint32 Serial = Actor.Entity ? Actor.Entity->action.serial : 0;
  if (Actor.Entity && State.Answered.Again(C.caster, Serial, 1)) return;
  const EGesture Gesture = GestureOf(C.shape, C.aim);

  // OMA's own casts are timed to the server: all but her line show their trail at the release, her dash when she moves.
  static const FName Oma(TEXT("oma"));
  if (C.predicted && C.caster == Frame.self.entity && Figure->Figure == Oma && Gesture != EGesture::CastLine) {
    for (FHeldCast& Held : State.Held) {
      if (Held.bWaiting) continue;
      Held = {true, Gesture == EGesture::CastMove, Serial, CyberlaneFxRead::Name(C.program), Gesture, C.releaseAt, C.from, C.to, C.target};
      return;
    }
  }
  StartCast(Fx, State, Frame.now, C.caster, *Figure, *Actor.Profile, Actor.Team, Gesture, C.from, Towards(C.from, C.to));
}

// game.ts, the omaCasts: a held cast is drawn from where OMA stands when it is released.
void HeldCasts(FCyberlaneFxRuntime& Fx, FState& State, const view::Frame& Frame) {
  const view::Entity* Own = Frame.find(Frame.self.entity);
  for (FHeldCast& Held : State.Held) {
    if (!Held.bWaiting) continue;
    if (!Own || !Frame.self.alive || !State.OwnFigure || !State.OwnProfile) {
      Held.bWaiting = false;
      continue;
    }
    FVector2D Aim;
    if (Held.bDash) {
      const bool bMoved = Towards(Held.Start, Own->pos).Size() > OmaDashMoved;
      if (!bMoved && Frame.now < Held.ReleaseAt + OmaDashLate) continue;
      Aim = Towards(Held.Start, Held.Aim);
    } else {
      if (Held.ReleaseAt - Frame.now > OmaReleaseWithin) continue;
      const view::Entity* Target = Frame.find(Held.Target);
      Aim = Towards(Own->pos, Target ? Target->pos : Held.Aim);
    }
    Held.bWaiting = false;
    StartCast(Fx, State, Frame.now, Own->id, *State.OwnFigure, *State.OwnProfile, Own->team, Held.Gesture, Own->pos, Aim);
  }
}

// renderer.ts:107-158: the trail's bone, read every frame and kept as a sample if it moved.
void Sample(const FCyberlaneFxRuntime& Fx, FTrail& Trail, double Age) {
  const bool bTail = Trail.Figure->bFollowsTail;
  if (bTail && Age > TailSampledUntilAge) return;
  FVector At;
  if (!Fx.Socket(Trail.Unit, Trail.Spec.Bone, At)) return;
  if (bTail) {
    At.Z = FMath::Min(At.Z, Metres(TailHighest));
    if (FVector::Dist2D(At, Trail.Origin) < Metres(TailNearest)) return;
    const int32 Count = Trail.SampleCount;
    if (Count >= 2) {
      const FVector Before = Trail.Samples[Count - 1] - Trail.Samples[Count - 2];
      const FVector Next = At - Trail.Samples[Count - 1];
      const double BeforeLength = Before.Size(), NextLength = Next.Size();
      if (BeforeLength > Metres(ReboundStep) && NextLength > Metres(ReboundStep) &&
          FVector::DotProduct(Before, Next) / (BeforeLength * NextLength) < ReboundCosine) {
        return;
      }
    }
  }
  PushSample(Trail, At);
}

// arcPaths.ts:16-61: SUDO's ribbon through her tail's samples; from four on a uniform Catmull-Rom curve through all
// of them (end points repeated). Returns the points written.
int32 TailPath(const FTrail& Trail, FVector* Out) {
  const int32 Count = Trail.SampleCount;
  if (Count <= 3) {
    for (int32 Index = 0; Index < Count; ++Index) Out[Index] = Trail.Samples[Index];
    return Count;
  }
  const int32 Last = Count - 1;
  const int32 Points = FMath::Min(Segments + 1, Last * 3 + 1);
  for (int32 Index = 0; Index < Points; ++Index) {
    const double Along = static_cast<double>(Index) / (Points - 1) * Last;
    const int32 Piece = FMath::Min(Last - 1, FMath::FloorToInt32(Along));
    const double T = Along - Piece, T2 = T * T, T3 = T2 * T;
    const FVector& P0 = Trail.Samples[FMath::Max(0, Piece - 1)];
    const FVector& P1 = Trail.Samples[Piece];
    const FVector& P2 = Trail.Samples[FMath::Min(Last, Piece + 1)];
    const FVector& P3 = Trail.Samples[FMath::Min(Last, Piece + 2)];
    Out[Index] = 0.5 * (2.0 * P1 + (P2 - P0) * T + (2.0 * P0 - 5.0 * P1 + 4.0 * P2 - P3) * T2 + (3.0 * P1 - P0 - 3.0 * P2 + P3) * T3);
  }
  return Points;
}

// arcPaths.ts:62-135: the seven sweeps, 23 points, drawn progressively (35 % of the sweep at birth, all of it from
// age 0.155). Metres along the trail's facing, to its left and above the road.
int32 SweepPath(const FTrail& Trail, double Age, FVector* Out) {
  const FSpec& Spec = Trail.Spec;
  const double Radius = Spec.Radius, Height0 = Spec.Height, Bias = Spec.SideBias;
  const double Span = FMath::DegreesToRadians(static_cast<double>(Spec.SpanDegrees));
  const double Progress = FMath::Min(1.0, Age * 4.2 + 0.35);
  for (int32 Index = 0; Index <= Segments; ++Index) {
    const double Frac = static_cast<double>(Index) / Segments * Progress;
    const double Arch = FMath::Sin(Frac * UE_DOUBLE_PI);
    double Along = 0.0, Side = 0.0, Height = Height0;
    switch (Spec.Sweep) {
      case ESweep::Overhead: {
        // Over the shoulder: from behind (0.88 pi) over the head to the front.
        const double Angle = UE_DOUBLE_PI * 0.88 - Frac * FMath::Min(UE_DOUBLE_PI * 0.86, Span);
        Along = FMath::Cos(Angle) * Radius;
        Side = Bias * (1.2 - 0.65 * Frac);
        Height = FMath::Max(0.65, Height0 + FMath::Sin(Angle) * Radius * 0.92 * 0.82);
        break;
      }
      case ESweep::Horizontal:
      case ESweep::Fan: {
        const double Angle = -Span * 0.52 + Frac * Span;
        const double Reach = Spec.Sweep == ESweep::Fan ? Radius * (0.85 + 0.25 * Arch) : Radius;
        Along = FMath::Cos(Angle) * Reach;
        Side = FMath::Sin(Angle) * Reach + Bias * 0.35;
        Height = Height0 + 0.14 * Arch;
        break;
      }
      case ESweep::Slam: {
        // The spec's height is not read: the slam comes down from its own.
        const double Angle = UE_DOUBLE_PI * 0.68 - Frac * Span * 0.62;
        Along = FMath::Cos(Angle) * Radius + 0.22;
        Side = Bias;
        Height = FMath::Max(0.18, 0.95 + FMath::Sin(Angle) * Radius * 0.85);
        break;
      }
      case ESweep::Halo: {
        const double Angle = Frac * Span;
        Along = FMath::Cos(Angle) * Radius;
        Side = FMath::Sin(Angle) * Radius;
        Height = Height0 + 0.28 * Arch;
        break;
      }
      case ESweep::Dash:
        Along = -0.15 - (1.0 - Frac) * Radius * 1.45;
        Side = Bias;
        Height = Height0 + 0.18 * Frac;
        break;
      case ESweep::Thrust:
        // The spec's span is not read.
        Along = -0.25 + Frac * Radius * 1.25;
        Side = Bias + 0.22 * Arch;
        Height = Height0 + 0.12 * Arch;
        break;
    }
    Out[Index] = Trail.Origin + (Trail.Forward * Along + Trail.Left * Side + FVector(0.0, 0.0, Height)) * Metres(1.0);
  }
  // The sweep's end is drawn to the hand: 35 % the formula, 65 % the newest sample.
  if (Trail.Figure->bSnapsToHand && Trail.SampleCount > 0) Out[Segments] = Out[Segments] * 0.35 + Trail.Samples[Trail.SampleCount - 1] * 0.65;
  return Segments + 1;
}

// renderer.ts:99-163 after planner.ts:217-221: a trail ends when its age reaches 1; until then its bone is
// sampled, its path laid and its ribbon drawn.
void Step(FCyberlaneFxRuntime& Fx, FState& State, double Now) {
  FVector Path[figure::RibbonPoints];
  for (FTrail& Trail : State.Trails) {
    if (!Trail.bActive) continue;
    if (Now - Trail.Born >= Trail.Spec.Duration) {
      Trail.bActive = false;
      continue;
    }
    const double Age = FMath::Clamp((Now - Trail.Born) / FMath::Max(0.01, static_cast<double>(Trail.Spec.Duration)), 0.0, 1.0);
    Sample(Fx, Trail, Age);
    const bool bTail = Trail.Figure->bFollowsTail;
    const int32 Points = bTail ? TailPath(Trail, Path) : SweepPath(Trail, Age, Path);
    // SUDO's ribbon waits for three samples of her tail.
    if (Points < 2 || (bTail && Trail.SampleCount < 3)) continue;
    figure::FRibbon Ribbon;
    Ribbon.HalfWidth = Metres(Trail.Spec.HalfWidth);
    Ribbon.Age = static_cast<float>(Age);
    Ribbon.Style = Trail.Spec.Style;
    Ribbon.Team = Trail.Team;
    Ribbon.Accent = Trail.Accent;
    Ribbon.Glow = Glow;
    figure::DrawRibbon(Fx, Ribbon, MakeArrayView(Path, Points));
  }
}

void SharedHandTrails(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const view::Frame& Frame = CyberlaneFxFrame();
  FState& State = Fx.MatchPart<FState>();
  for (const view::Event& E : Frame.events) {
    if (const auto* Released = std::get_if<view::AttackRelease>(&E.beat)) {
      Release(Fx, State, Frame, *Released);
    } else if (const auto* Started = std::get_if<view::CastStart>(&E.beat)) {
      Cast(Fx, State, Frame, *Started);
    } else if (const auto* Ended = std::get_if<view::CastEnded>(&E.beat)) {
      // The own cast ended without completing: a held trail of it does not come.
      const FName Program = CyberlaneFxRead::Name(Ended->program);
      for (FHeldCast& Held : State.Held) {
        if (Held.Program == Program) Held.bWaiting = false;
      }
    } else if (const auto* Undo = std::get_if<view::PredictionRetracted>(&E.beat)) {
      if (Undo->entity != Frame.self.entity) continue;
      if (State.PrepSlot != INDEX_NONE && State.PrepAction == Undo->actionSerial) CancelPrep(State);
      for (FHeldCast& Held : State.Held) {
        if (Held.Serial == Undo->actionSerial) Held.bWaiting = false;
      }
    }
  }
  OwnWindup(Fx, State, Frame);
  HeldCasts(Fx, State, Frame);
  Step(Fx, State, Beat.Now);
}

// The material of every ribbon belongs to a pool (a strip is drawn with a pool's material). The pool itself holds
// one instance (count 1) that nothing ever emits: its shape only says what the strip's coordinates are, u along and
// v across.
void StripSample(FCyberlaneFxShape& Shape) {
  CyberlaneFxShapes::Quad(Shape, 0.f, 1.f, -1.f, 1.f);
}
}  // namespace CyberlaneFxHandTrails

CYBERLANE_REGISTER(FxPool, SharedRibbon) {
  namespace figure = CyberlaneFxFigureFx;
  Registry.Add(figure::RibbonPool(), {1, figure::RibbonOrder, false, TEXT("Shared/Ribbon"), &CyberlaneFxHandTrails::StripSample});
}

CYBERLANE_REGISTER(Ability, SharedHandTrails) {
  Registry.Add(TEXT("shared.handTrails"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxHandTrails::SharedHandTrails});
}
