// The frame's beats into effects: for every beat of Fx.md section 4 the kit's ability `<figure>.<beat>`, the cast
// releases at their time, and the shared ids of Fx.md 7.1. docs/unreal/modules/fx/shared.md, "BeatDispatch.{h,cpp}",
// with these rules on top of it: one anticipation and one release per action;
// a release is due at now + clamp(releaseAt - now, 0.02, 0.45); `basicPrep` on every frame of the own wind-up; the
// match's memory is dropped when its clock steps back by more than a second; camera kicks are the camera driver's.
// Browser reference: game.ts (events 2054-2246, own wind-up 2455-2670, own release and shots 2870-2927, per-frame
// beats 3055-3090, Uplink 4100-4146, death 4170-4180, others' release 4233-4263, casts 4311-4386),
// sudoFx/sudoFxManager.ts:199-370, heroFx/registry.ts.
#include "Runtime/BeatDispatch.h"
#include "CyberlaneFigureBeats.h"
#include "CyberlaneFigureRegistry.h"
#include "CyberlaneFiguresSubsystem.h"
#include "CyberlaneFxSubsystem.h"
#include "CyberlaneKitRegistry.h"
#include "Engine/World.h"
#include "Runtime/FrameRead.h"
#include "Runtime/FxLog.h"
#include "Runtime/MeshPools.h"
#include "Runtime/Muzzle.h"
#include "Runtime/PrepTrail.h"

namespace CyberlaneFxBeatDispatch {
namespace view = cl::view;
using CyberlaneFxRead::Metres;
using CyberlaneFxRead::Point;

// The frame and the event being played: set for the length of the dispatch and of one Play call, null outside.
const view::Frame* CurrentFrame = nullptr;
const view::Event* CurrentEvent = nullptr;

// Heights of fx/shared.md, "BeatDispatch", in metres.
constexpr double HitHeightStructure = 2.4;
constexpr double HitHeightOperative = 1.15;
constexpr double TakeHitHeight = 1.12;
constexpr double ShotHeight = 1.0;             // a basic shot's path (units.ts:777-789)
constexpr double ProgramShotHeight = 0.85;     // the floor of a Program shot's drawn height
constexpr double PredictedProgramShotHeight = 1.12;
// A melee release and a melee hit, by edge distance (game.ts:2874, 2094).
constexpr double MeleeReach = 1.2;
constexpr double MeleeHitReach = 1.35;
// Pacing and re-keying (sudoFxManager.ts:293-316).
constexpr double ShedEvery = 0.03;
constexpr double ShotGoneAfter = 0.06;
constexpr double ShotForgottenAfter = 0.3;
constexpr double SteppedWithin = 0.3;
constexpr double ClockJump = 1.0;              // a step back by more than this is another match (a replay's jump)
constexpr float DashSlowest = 8.5f, DashFastest = 42.f;
constexpr int32 RememberedActions = 32;

/** What the dispatch knows of a body, kept past the frame it was last seen in (an attacker in the fog, a victim). */
struct FBody {
  view::EntityId Id = view::kNoEntity;
  FName Figure;   // an Operative's figure id, else none
  FName Subtype;  // a unit's subtype; a structure's kind
  view::Team Team = view::Team::Neutral;
  view::Relation Relation = view::Relation::Neutral;
  FVector Feet = FVector::ZeroVector;
  float Radius = 0.f, MaxIntegrity = 0.f;
  int32 Combo = 0;
  bool bStructure = false;
  bool bKnown = false;  // it has been seen: its place is its last one
  bool bSeen = false;   // it is in this frame
};

/** A projectile from its first frame to its last. */
struct FShot {
  FCyberlaneFxBeat Last;       // the beat of the frame it was last seen in
  FName Figure;                // the shooter's figure
  FVector MuzzleOffset = FVector::ZeroVector;  // where it left, from its path's start: closes as it flies
  double StartDistance = 0.0;  // to its target when it left, centimetres
  double Born = 0.0, Seen = 0.0, Shed = -1.0;
  bool bEnded = false;
};

/** A cast's release, waiting for its time. Played inside the dispatch of the frame it is due in. */
struct FRelease {
  double DueAt = 0.0;
  FName Ability;
  view::EntityId Caster = view::kNoEntity;
  uint32 Serial = 0;
  FCyberlaneFxBeat Beat;
};

/** An action that has had its beat: the same (unit, serial) arriving again, predicted or confirmed, is dropped. */
struct FPlayedAction {
  view::EntityId Unit = view::kNoEntity;
  uint32 Serial = 0;
  uint8 Kind = 0;
};

/** Where an own predicted shot will land, so that its hit takes the shot's direction. */
struct FPredictedImpact {
  view::EntityId Target = view::kNoEntity;
  view::Tick Tick = 0;
  uint32 Serial = 0;
  FVector Dir = FVector::ZeroVector;
  bool bMelee = false;
};

/** The own Operative's wind-up that has had its `basicWindup`. */
struct FOwnWindup {
  uint32 Serial = 0;
  double RaisedAt = 0.0;
  bool bRaised = false;
};

/** Everything the dispatch remembers of one match. */
struct FMatchMemory {
  TMap<view::EntityId, FBody> Bodies;
  TMap<view::EntityId, FShot> Shots;
  TArray<FRelease> Releases;
  TArray<FPredictedImpact> Impacts;
  TArray<FPlayedAction> Played;
  TMap<view::EntityId, double> StepIns, DashEmits, UplinkMotes;
  TMap<view::EntityId, bool> StructureDamaged;
  FOwnWindup Windup;
  TOptional<bool> bOwnAlive;
};

/** What outlives a match: which figures the pools are built for, and the clock of the last frame. */
struct FAcrossMatches {
  TArray<FName> Roster;
  double PreviousClock = 0.0;
  bool bPoolsBuilt = false;
  bool bInMatch = false;
};

const FName ShotBolt(TEXT("shotBolt")), RespawnColumn(TEXT("respawnColumn"));
const FName Wrecker(TEXT("wrecker"));
const FName Sudo(TEXT("sudo")), Afk(TEXT("afk")), Mvp(TEXT("mvp"));

// The kits' beats (Fx.md section 4).
namespace Beat {
const FName BasicPrep(TEXT("basicPrep")), BasicWindup(TEXT("basicWindup")), BasicRangedRelease(TEXT("basicRangedRelease")),
    BasicMeleeRelease(TEXT("basicMeleeRelease")), BasicShot(TEXT("basicShot")), ShotEnd(TEXT("shotEnd")), BasicHit(TEXT("basicHit")),
    Projectile(TEXT("projectile")), Dash(TEXT("dash")), ProgramHit(TEXT("programHit")), TakeHit(TEXT("takeHit")), Kill(TEXT("kill")),
    Death(TEXT("death")), Respawn(TEXT("respawn")), UplinkChannel(TEXT("uplinkChannel")), Figure(TEXT("figure"));
const FName UplinkSteps[] = {TEXT("uplinkStart"), TEXT("uplinkBreak"), TEXT("uplinkDepart"), TEXT("uplinkArrive")};
}  // namespace Beat

// The shared ids (Fx.md 7.1).
namespace Shared {
const FName BasicShot(TEXT("shared.basicShot")), Contact(TEXT("shared.contact")), Muzzle(TEXT("shared.muzzle")),
    ChargePulse(TEXT("shared.chargePulse")), UnitDeath(TEXT("shared.unitDeath")), OperativeDeath(TEXT("shared.operativeDeath")),
    RespawnColumn(TEXT("shared.respawnColumn")), StructureOnline(TEXT("shared.structureOnline")),
    StructureFracture(TEXT("shared.structureFracture")), ObjectiveBurst(TEXT("shared.objectiveBurst")),
    WreckerLanding(TEXT("shared.wreckerLanding")), Pickup(TEXT("shared.pickup")), Purchase(TEXT("shared.purchase")),
    Credits(TEXT("shared.credits"));
// Once per frame, in this order, after every beat of the frame.
const FName EveryFrame[] = {TEXT("shared.programFx"),   TEXT("shared.wallMarks"), TEXT("shared.aimIndicator"), TEXT("shared.fieldObjects"),
                            TEXT("shared.handTrails"), TEXT("shared.passives"),  TEXT("shared.combatLights"), TEXT("shared.occludedFigures"),
                            TEXT("shared.objectiveRings")};
}  // namespace Shared

// "<figure>.<beat>" as a name, made once per pair for the life of the process.
FName AbilityId(FName Figure, FName BeatName) {
  static TMap<TPair<FName, FName>, FName> Known;
  const TPair<FName, FName> Key(Figure, BeatName);
  if (const FName* Found = Known.Find(Key)) return *Found;
  return Known.Add(Key, FName(*(Figure.ToString() + TEXT(".") + BeatName.ToString())));
}

// A cast's beat names by its shape (figureFx/catalog.ts:48-66): nova and self are `Self`; a shape the view does
// not name goes by its aim.
struct FCastBeats {
  FName Anticipation, Release;
};
const FCastBeats& CastBeats(view::AimShape Shape, view::CastAim Aim) {
  static const FCastBeats Line{TEXT("castLineAnticipation"), TEXT("castLineRelease")}, Cone{TEXT("castConeAnticipation"), TEXT("castConeRelease")},
      Circle{TEXT("castCircleAnticipation"), TEXT("castCircleRelease")}, Target{TEXT("castTargetAnticipation"), TEXT("castTargetRelease")},
      Move{TEXT("castMoveAnticipation"), TEXT("castMoveRelease")}, Self{TEXT("castSelfAnticipation"), TEXT("castSelfRelease")};
  switch (Shape) {
    case view::AimShape::Line: return Line;
    case view::AimShape::Cone: return Cone;
    case view::AimShape::Circle: return Circle;
    case view::AimShape::Target: return Target;
    case view::AimShape::Move: return Move;
    case view::AimShape::Nova:
    case view::AimShape::Self: return Self;
    case view::AimShape::None: break;
  }
  return Aim == view::CastAim::Enemy || Aim == view::CastAim::Ally ? Target : Aim == view::CastAim::Point ? Circle : Self;
}

// The beat's `Shape`: one of line, cone, circle, nova, target, move, self.
FName ShapeName(view::AimShape Shape) {
  static const FName Names[] = {NAME_None, TEXT("self"), TEXT("target"), TEXT("line"), TEXT("cone"), TEXT("circle"), TEXT("nova"), TEXT("move")};
  return Names[static_cast<uint8>(Shape)];
}

bool Paced(TMap<view::EntityId, double>& Last, view::EntityId Id, double Now, double Every) {
  if (const double* Before = Last.Find(Id); Before && Now - *Before < Every && Now >= *Before) return false;
  Last.Add(Id, Now);
  return true;
}

/** One frame's dispatch. */
struct FDispatch {
  UCyberlaneFxSubsystem& Subsystem;
  FCyberlaneFxRuntime& Fx;
  const view::Frame& F;
  FMatchMemory& Memory;
  const UCyberlaneFiguresSubsystem* Figures;

  const FBody* Body(view::EntityId Id) const { return Id == view::kNoEntity ? nullptr : Memory.Bodies.Find(Id); }

  // The common part of every beat: the clock, the acting body and its side's colour, the kit's accent.
  FCyberlaneFxBeat MakeBeat(const FBody* Actor) const {
    FCyberlaneFxBeat B;
    B.Now = F.now;
    if (!Actor) {
      B.Team = CyberlaneFxRead::TeamColour(view::Team::Neutral);
      return B;
    }
    B.Source = Actor->Id;
    B.Origin = B.At = Actor->Feet;
    B.Team = CyberlaneFxRead::TeamColour(Actor->Team);
    B.bOwn = Actor->Id == F.self.entity;
    B.bEnemy = Actor->Relation == view::Relation::Enemy;
    B.Combo = Actor->Combo;
    if (const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Actor->Figure)) B.Accent = Kit->Accent;
    return B;
  }

  bool PlayKit(FName Figure, FName BeatName, const FCyberlaneFxBeat& B) const {
    return !Figure.IsNone() && Subsystem.Play(AbilityId(Figure, BeatName), B);
  }

  // A shared id; with an event's index it is of kind "event" (CyberlaneFxEvent answers inside the call).
  void PlayShared(FName Id, FCyberlaneFxBeat B, int32 EventIndex = INDEX_NONE) const {
    TGuardValue<const view::Event*> Scope(CurrentEvent, F.events.size() > static_cast<size_t>(FMath::Max(EventIndex, 0)) && EventIndex >= 0 ? &F.events[EventIndex] : nullptr);
    if (EventIndex >= 0) B.Id = EventIndex;
    Subsystem.Play(Id, B);
  }

  bool KitReplaces(FName Figure, FName What) const {
    const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Figure);
    return Kit && Kit->Replaces.Contains(What);
  }

  bool PlayedBefore(view::EntityId Unit, uint32 Serial, uint8 Kind) {
    for (const FPlayedAction& Action : Memory.Played) {
      if (Action.Unit == Unit && Action.Serial == Serial && Action.Kind == Kind) return true;
    }
    if (Memory.Played.Num() >= RememberedActions) Memory.Played.RemoveAt(0, EAllowShrinking::No);
    Memory.Played.Add({Unit, Serial, Kind});
    return false;
  }

  FVector OperativeMuzzle(const FBody& Actor, const FVector& Aim) const {
    return CyberlaneFxOperativeMuzzle(Fx, Actor.Id, Actor.Figure, Actor.Feet, Aim);
  }

  // Where a structure's or a unit's shot leaves: its model's muzzle; a structure without one 1.5 m under its bar
  // (units.ts:1058), a unit without one half its radius along the aim at the height of its radius.
  FVector PlainMuzzle(const FBody& Actor, const FVector& Aim) const {
    FVector At;
    if (Fx.Muzzle(Actor.Id, At)) return At;
    if (Actor.bStructure) {
      const view::Structure* S = CyberlaneFxRead::FindStructure(F, Actor.Id);
      return Actor.Feet + FVector(0.0, 0.0, Metres(S ? FMath::Max(0.5, S->bar.above - 1.5) : HitHeightStructure));
    }
    return Actor.Feet + Aim.GetSafeNormal2D() * Metres(0.5 * Actor.Radius) + FVector(0.0, 0.0, Metres(Actor.Radius));
  }

  // ---- The own Operative's wind-up, read from its action every frame ---------------------------------------------

  void OwnWindup(const view::Entity& E, const FBody& Own) {
    const view::Action& Act = E.action;
    if (Act.kind != view::ActionKind::Attack || Act.releaseAt <= F.now) return;
    // The figure's attack timing is Figures'. Its registry has no entry yet (the per-figure table is private to
    // Figures, Anim/AttackTiming.cpp): until it has, the shared table's defaults hold, which the record carries.
    const FCyberlaneFigureEntry* Figure = CyberlaneFigureRegistry().Find(Own.Figure);
    const FCyberlaneAttackSync Sync = Figure ? Figure->Sync : FCyberlaneAttackSync();
    const bool bMelee = Act.reach <= MeleeReach;
    const double Remaining = Act.releaseAt - F.now;
    const double WindupLead = bMelee ? Sync.WindupLeadMelee : Sync.WindupLeadRanged;
    // The wind-up's beat comes its trail's lead before the release; a figure without a wind-up trail has it at
    // its clip's wind-up lead.
    const double Lead = Sync.TrailLead > 0.f ? Sync.TrailLead : WindupLead;
    const FBody* Target = Body(Act.target);
    const FVector ToTarget = Target ? Target->Feet - Own.Feet : Act.target != view::kNoEntity ? Point(Act.aim) - Own.Feet : FVector::ZeroVector;

    FCyberlaneFxBeat B = MakeBeat(&Own);
    B.Target = Act.target;
    B.Dir = ToTarget;
    B.bMelee = bMelee;
    B.Combo = Act.combo;
    B.Until = Act.releaseAt;

    FOwnWindup& Windup = Memory.Windup;
    if (Remaining <= Lead && !(Windup.bRaised && Windup.Serial == Act.serial)) {
      Windup = {Act.serial, F.now, true};
      if (bMelee) Memory.StepIns.Add(Own.Id, F.now);
      PlayKit(Own.Figure, Beat::BasicWindup, B);
    }
    if (Windup.bRaised && Windup.Serial == Act.serial) {
      const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Own.Figure);
      FCyberlaneFxBeat Prep = B;
      if (Kit && !Kit->PrepSocket.IsNone() && Fx.Socket(Own.Id, Kit->PrepSocket, Prep.At)) {
        // Over 40 % of the wind-up ribbon's life; for a figure without one, over the lead itself.
        const float TrailLife = CyberlaneFxPrepTrailLife(Own.Figure, bMelee, Act.combo);
        const double Span = TrailLife > 0.f ? FMath::Max(0.05, 0.4 * TrailLife) : FMath::Max(0.05, Act.releaseAt - Windup.RaisedAt);
        Prep.Progress = static_cast<float>(FMath::Clamp((F.now - Windup.RaisedAt) / Span, 0.0, 1.0));
        PlayKit(Own.Figure, Beat::BasicPrep, Prep);
      }
    }
    // The charge glow of a hit that will be heavy (ChargePulse's caller table).
    if (Remaining > WindupLead || !Target || Target->MaxIntegrity <= 0.f || F.self.attackDamage < 0.15f * Target->MaxIntegrity) return;
    if (CyberlaneFxRead::ReducedMotion(F)) return;
    FCyberlaneFxBeat Charge = B;
    Charge.At = OperativeMuzzle(Own, ToTarget);
    Charge.Width = 1.35f;
    Charge.Progress = static_cast<float>(FMath::Clamp(1.0 - Remaining / FMath::Max(0.001, WindupLead), 0.0, 1.0));
    PlayShared(Shared::ChargePulse, Charge);
  }

  // ---- Events ----------------------------------------------------------------------------------------------------

  void Release(const view::AttackRelease& R, int32 EventIndex) {
    const FBody* Known = Body(R.attacker);
    if (!Known || Known->Subtype == Wrecker) return;
    FBody Actor = *Known;
    Actor.Feet = Point(R.from);
    const view::Entity* E = F.find(Actor.Id);
    if (E && PlayedBefore(Actor.Id, E->action.serial, 0)) return;

    FCyberlaneFxBeat B = MakeBeat(&Actor);
    B.Target = R.target;
    B.Combo = R.combo;
    B.bMelee = R.melee;
    // Not normalised; without a target the own facing, and (0, 1) for others.
    B.Dir = R.target != view::kNoEntity ? Point(R.to) - B.Origin : B.bOwn && E ? CyberlaneFxRead::Direction(E->facing) : FVector(0.0, 1.0, 0.0);

    if (!Actor.Figure.IsNone()) {
      if (B.bOwn && R.predicted && R.target != view::kNoEntity && E) {
        Memory.Impacts.Add({R.target, static_cast<view::Tick>(FMath::RoundToInt(R.impactAt * view::kTicksPerSecond)), E->action.serial, B.Dir.GetSafeNormal2D(), R.melee});
      }
      B.At = OperativeMuzzle(Actor, B.Dir);
      double SteppedAt = 0.0;
      if (Memory.StepIns.RemoveAndCopyValue(Actor.Id, SteppedAt)) B.bStepped = R.melee && F.now - SteppedAt < SteppedWithin;
      PlayKit(Actor.Figure, R.melee ? Beat::BasicMeleeRelease : Beat::BasicRangedRelease, B);
      return;
    }
    // The muzzle flash of a structure, and of a unit without a kit whose attack flies.
    if (!Actor.bStructure && R.melee) return;
    B.At = PlainMuzzle(Actor, B.Dir);
    FVector Plume = Point(R.to) - B.At;
    // A structure's plume pitches down to its target at 0.9 m; a unit's is flat.
    Plume.Z = Actor.bStructure ? Metres(0.9) - B.At.Z : 0.0;
    B.Dir = Plume.GetSafeNormal(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0));
    B.Radius = static_cast<float>(Metres(0.28) * (Actor.bStructure ? 1.7 : R.target == F.self.entity && R.target != view::kNoEntity ? 0.72 : 0.40));
    PlayShared(Shared::Muzzle, B, EventIndex);
  }

  void Cast(const view::CastStart& C, double StartedAt) {
    const FBody* Known = Body(C.caster);
    if (!Known || Known->Figure.IsNone()) return;
    // The recall Program has no cast effects: the Uplink's beats draw it.
    for (const view::ProgramSlot& Slot : F.self.programs) {
      if (Slot.uplink && !Slot.id.empty() && Slot.id == C.program) return;
    }
    const view::Entity* E = F.find(C.caster);
    const uint32 Serial = E ? E->action.serial : 0;
    if (E && PlayedBefore(C.caster, Serial, 1)) return;

    FBody Actor = *Known;
    Actor.Feet = Point(C.from);
    FCyberlaneFxBeat B = MakeBeat(&Actor);
    B.Target = C.target;
    B.Aim = Point(C.to);
    const FVector ToAim = B.Aim - B.Origin;
    const double Distance = ToAim.Size();
    B.Dir = Distance < Metres(0.0001) ? FVector(1.0, 0.0, 0.0) : ToAim / Distance;
    B.At = OperativeMuzzle(Actor, B.Dir);
    B.bUltimate = C.ultimate;
    B.Shape = ShapeName(C.shape);
    // The shape's numbers (game.ts:4330-4346), with the defaults of a shape that has none.
    B.Width = static_cast<float>(Metres(0.6));
    B.AngleDegrees = 60.f;
    for (const view::ProgramLook& Look : F.programs) {
      if (Look.id != C.program || (Look.owner != view::kNoSeat && E && Look.owner != E->seat)) continue;
      if (C.shape == view::AimShape::Line) {
        B.Length = static_cast<float>(Metres(Look.length));
        if (Look.width > 0.f) B.Width = static_cast<float>(Metres(Look.width));
      } else if (C.shape == view::AimShape::Cone) {
        B.Radius = static_cast<float>(Metres(Look.range));
        if (Look.angle > 0.f) B.AngleDegrees = FMath::RadiansToDegrees(Look.angle);
      } else if (C.shape == view::AimShape::Circle || C.shape == view::AimShape::Nova || (C.shape == view::AimShape::Self && Look.radius > 0.f)) {
        B.Radius = static_cast<float>(Metres(Look.radius));
      } else if (C.shape == view::AimShape::Move) {
        B.Length = static_cast<float>(Metres(Look.length > 0.f ? Look.length : Look.range));
      }
      break;
    }
    if (C.shape == view::AimShape::Move && C.dashLength > 0.f) B.Length = static_cast<float>(Metres(C.dashLength));
    B.DashLength = static_cast<float>(Metres(FMath::Clamp(B.Length > Metres(0.2) ? B.Length / Metres(1.0) : FMath::Max(3.2, Distance / Metres(1.0)), 2.8, 8.0)));
    B.Windup = static_cast<float>(FMath::Clamp(FMath::Max(0.05, C.releaseAt - StartedAt), 0.02, 0.45));
    const double Remaining = C.predicted && StartedAt > F.now ? (C.releaseAt - StartedAt) : (C.releaseAt - F.now);
    B.Until = F.now + FMath::Clamp(Remaining, 0.02, 0.45);

    const FCastBeats& Names = CastBeats(C.shape, C.aim);
    PlayKit(Actor.Figure, Names.Anticipation, B);
    Memory.Releases.Add({B.Until, AbilityId(Actor.Figure, Names.Release), C.caster, Serial, B});
  }

  void Hit(const view::Damage& D, int32 EventIndex) {
    // An attacker counts only with a last place (a roster's Operative that was never seen has none).
    const FBody* Attacker = Body(D.attacker);
    if (Attacker && !Attacker->bKnown) Attacker = nullptr;
    const FBody* Target = Body(D.target);
    const bool bTargetOperative = Target && !Target->Figure.IsNone();
    const double Height = Target && Target->bStructure ? HitHeightStructure : bTargetOperative ? HitHeightOperative : FMath::Max(0.55, 0.9 * (Target ? Target->Radius : 0.f));

    FCyberlaneFxBeat B = MakeBeat(Attacker);
    B.Target = D.target;
    B.At = Point(D.pos, Height);
    const FVector ToTarget = Attacker ? Point(D.pos) - Attacker->Feet : FVector::ZeroVector;
    B.Dir = ToTarget;
    B.Combo = D.combo;
    B.bMelee = D.melee;
    B.bHeavy = D.heavy;
    B.bUltimate = D.ultimate;
    B.Shape = ShapeName(D.shape);

    if (Attacker && D.sourceKind == view::SourceKind::BasicAttack) {
      B.bMelee = B.bMelee || ToTarget.Size2D() - Metres(Attacker->Radius + (Target ? Target->Radius : 0.f)) <= Metres(MeleeHitReach);
      if (B.bOwn) {
        // The own predicted shot that lands on this tick gives the hit its flight's direction (one tick either side).
        const view::Event& Event = F.events[EventIndex];
        const view::Tick Landed = Event.tick >= 0 ? Event.tick : static_cast<view::Tick>(FMath::RoundToInt(Event.at * view::kTicksPerSecond));
        const int32 Found = Memory.Impacts.IndexOfByPredicate([&](const FPredictedImpact& I) { return I.Target == D.target && FMath::Abs(I.Tick - Landed) <= 1; });
        if (Found != INDEX_NONE) {
          B.Dir = Memory.Impacts[Found].Dir;
          B.bMelee = B.bMelee || Memory.Impacts[Found].bMelee;
          Memory.Impacts.RemoveAt(Found, EAllowShrinking::No);
        }
      }
    }
    if (Attacker && !Attacker->Figure.IsNone()) {
      if (D.sourceKind == view::SourceKind::BasicAttack) PlayKit(Attacker->Figure, Beat::BasicHit, B);
      if (D.sourceKind == view::SourceKind::Program) PlayKit(Attacker->Figure, Beat::ProgramHit, B);
    }
    if (bTargetOperative) {
      FCyberlaneFxBeat Taken = MakeBeat(Target);
      Taken.Target = Target->Id;
      Taken.At = Point(D.pos, TakeHitHeight);
      Taken.Dir = Attacker ? ToTarget : FVector(1.0, 0.0, 0.0);
      Taken.Team = B.Team;  // the attacker's colour, neutral without one
      Taken.Distance = Attacker ? static_cast<float>(ToTarget.Size()) : 0.f;
      Taken.bHeavy = Target->MaxIntegrity > 0.f && D.amount >= 0.08f * Target->MaxIntegrity;
      PlayKit(Target->Figure, Beat::TakeHit, Taken);
    }
    if (D.amount + D.absorbed <= 0.f) return;
    // A hit from the fog has no direction of its own: the contact says so by a zero vector.
    PlayShared(Shared::Contact, B, EventIndex);
    // `shared.strike` (a direct-strike Program's streak) is not played: the view does not say which Program strikes
    // directly, nor that it holds such a hit back for the streak's flight.
  }

  // An Operative falls or stands up again; a unit dies.
  void Fall(const FBody& Actor, const FVector& At, int32 EventIndex) {
    FCyberlaneFxBeat B = MakeBeat(&Actor);
    B.At = At;
    B.Radius = static_cast<float>(Metres(Actor.Radius));
    if (!Actor.Figure.IsNone()) {
      PlayKit(Actor.Figure, Beat::Death, B);
      if (EventIndex < 0) B.Id = -1;  // the own Operative's fall, taken from the frame: no event
      PlayShared(Shared::OperativeDeath, B, EventIndex);
    } else if (Actor.Subtype == Wrecker) {
      B.Shape = Wrecker;
      PlayShared(Shared::ObjectiveBurst, B, EventIndex);
    } else {
      PlayShared(Shared::UnitDeath, B, EventIndex);
    }
  }

  void Rise(const FBody& Actor, const FVector& At, int32 EventIndex) {
    if (Actor.Figure.IsNone()) return;
    FCyberlaneFxBeat B = MakeBeat(&Actor);
    B.At = At;
    PlayKit(Actor.Figure, Beat::Respawn, B);
    if (!KitReplaces(Actor.Figure, RespawnColumn)) PlayShared(Shared::RespawnColumn, B, EventIndex);
  }

  void Killed(const view::Kill& K) {
    if (K.killer < 0) return;
    const view::Player* Killer = nullptr;
    const view::Player* Victim = nullptr;
    for (const view::Player& P : F.players) {
      if (P.seat == K.killer) Killer = &P;
      if (P.seat == K.victim) Victim = &P;
    }
    if (!Killer || !Victim) return;
    const FName Figure = CyberlaneFxRead::Name(Killer->figure);
    const FBody* Fallen = Body(Victim->entity);
    if (!CyberlaneKitRegistry().Find(Figure) || !Fallen || !Fallen->bKnown) return;
    FBody Actor;
    if (const FBody* Known = Body(Killer->entity)) Actor = *Known;
    Actor.Id = Killer->entity;
    Actor.Figure = Figure;
    Actor.Team = Killer->team;
    Actor.Relation = Killer->relation;
    FCyberlaneFxBeat B = MakeBeat(&Actor);
    B.At = Fallen->Feet;
    B.Target = Victim->entity;
    PlayKit(Figure, Beat::Kill, B);
  }

  void StructureEvent(const view::StructureChanged& Change, int32 EventIndex) {
    const view::Structure* S = CyberlaneFxRead::FindStructure(F, Change.structure);
    if (!S) return;
    if (!S->visible) {
      // Unseen: only where the fog at it is above a half.
      const view::Fog& Fog = F.fog;
      if (Fog.cell <= 0.f) return;
      const int32 Column = FMath::FloorToInt(Change.pos.x / Fog.cell), Row = FMath::FloorToInt(Change.pos.y / Fog.cell);
      if (Column < 0 || Column >= Fog.cols || Row < 0 || Row >= Fog.rows) return;
      const size_t Cell = static_cast<size_t>(Row) * Fog.cols + Column;
      if (Cell >= Fog.value.size() || Fog.value[Cell] <= 0.5f) return;
    }
    static const FName Core(TEXT("core")), Node(TEXT("node")), Gate(TEXT("gate"));
    FCyberlaneFxBeat B = MakeBeat(Body(S->id));
    B.Source = S->id;
    B.At = Point(Change.pos);
    B.Radius = static_cast<float>(Metres(S->radius));
    if (Change.change == view::StructureChange::Restored) {
      PlayShared(Shared::StructureOnline, B, EventIndex);
      return;
    }
    B.Shape = Change.change == view::StructureChange::Down ? Gate : Change.kind == "core" ? Core : Node;
    PlayShared(Shared::ObjectiveBurst, B, EventIndex);
  }

  void RelayCaptured(const view::ObjectiveChanged& Change, int32 EventIndex) {
    if (Change.objective != view::ObjectiveType::Relay || Change.change != view::ObjectiveChange::Captured || !Change.hasTeam) return;
    static const FName Relay(TEXT("relay"));
    const view::Team Enemy = F.self.team == view::Team::A ? view::Team::B : view::Team::A;
    FCyberlaneFxBeat B = MakeBeat(nullptr);
    B.Team = CyberlaneFxRead::TeamColour(Change.relation == view::Relation::Enemy ? Enemy : F.self.team);
    B.Shape = Relay;
    B.At = Point(Change.pos);
    for (const view::Objective& O : F.objectives) {
      if (O.type != view::ObjectiveType::Relay || O.pos.x != Change.pos.x || O.pos.y != Change.pos.y) continue;
      B.Source = O.entityId;
      B.Radius = static_cast<float>(Metres(O.radius));
      break;
    }
    PlayShared(Shared::ObjectiveBurst, B, EventIndex);
  }

  void Retract(const view::PredictionRetracted& Undo) {
    Memory.Impacts.RemoveAll([&](const FPredictedImpact& I) { return Undo.entity == F.self.entity && I.Serial == Undo.actionSerial; });
    Memory.Releases.RemoveAll([&](const FRelease& R) { return R.Caster == Undo.entity && R.Serial == Undo.actionSerial; });
    if (Undo.entity == F.self.entity && Memory.Windup.Serial == Undo.actionSerial) {
      Memory.Windup = {};
      Memory.StepIns.Remove(Undo.entity);
    }
  }

  void Event(const view::Event& E, int32 Index) {
    if (const auto* Released = std::get_if<view::AttackRelease>(&E.beat)) {
      Release(*Released, Index);
    } else if (const auto* Started = std::get_if<view::CastStart>(&E.beat)) {
      Cast(*Started, E.at);
    } else if (std::holds_alternative<view::CastEnded>(E.beat)) {
      // The own cast ended without completing: its release does not come.
      Memory.Releases.RemoveAll([&](const FRelease& R) { return R.Caster == F.self.entity; });
    } else if (const auto* Undo = std::get_if<view::PredictionRetracted>(&E.beat)) {
      Retract(*Undo);
    } else if (const auto* Damage = std::get_if<view::Damage>(&E.beat)) {
      Hit(*Damage, Index);
    } else if (const auto* Kill = std::get_if<view::Kill>(&E.beat)) {
      Killed(*Kill);
    } else if (const auto* Death = std::get_if<view::Death>(&E.beat)) {
      // The own Operative's fall is taken from the frame (it may come before the server's word).
      if (Death->entity == F.self.entity) return;
      if (Death->kind != view::EntityKind::Operative && Death->kind != view::EntityKind::Drone && Death->kind != view::EntityKind::Neutral) return;
      FBody Actor;
      if (const FBody* Known = Body(Death->entity)) Actor = *Known;
      Actor.Id = Death->entity;
      Actor.Subtype = CyberlaneFxRead::Name(Death->subtype);
      if (Death->kind == view::EntityKind::Operative) Actor.Figure = Actor.Subtype;
      Fall(Actor, Point(Death->pos), Index);
    } else if (const auto* Respawn = std::get_if<view::Respawn>(&E.beat)) {
      const FBody* Known = Body(Respawn->entity);
      if (Known && Respawn->entity != F.self.entity) Rise(*Known, Point(Respawn->pos), Index);
    } else if (const auto* Link = std::get_if<view::Uplink>(&E.beat)) {
      const FBody* Known = Body(Link->entity);
      if (!Known) return;
      FCyberlaneFxBeat B = MakeBeat(Known);
      B.At = Point(Link->pos);
      PlayKit(Known->Figure, Beat::UplinkSteps[static_cast<uint8>(Link->step)], B);
      Memory.UplinkMotes.Remove(Known->Id);
    } else if (const auto* Change = std::get_if<view::StructureChanged>(&E.beat)) {
      StructureEvent(*Change, Index);
    } else if (const auto* Objective = std::get_if<view::ObjectiveChanged>(&E.beat)) {
      RelayCaptured(*Objective, Index);
    } else if (const auto* Pickup = std::get_if<view::PickupTaken>(&E.beat)) {
      FCyberlaneFxBeat B = MakeBeat(Body(Pickup->entity));
      B.Source = Pickup->entity;
      B.At = Point(Pickup->pos);
      PlayShared(Shared::Pickup, B, Index);
    } else if (std::holds_alternative<view::Purchase>(E.beat)) {
      const FBody* Own = Body(F.self.entity);
      if (Own && Own->bSeen && F.self.alive) PlayShared(Shared::Purchase, MakeBeat(Own), Index);
    } else if (const auto* Last = std::get_if<view::LastHit>(&E.beat)) {
      if (Last->denied) return;
      const FBody* Own = Body(F.self.entity);
      FCyberlaneFxBeat B = MakeBeat(Own);
      B.Target = Last->target;
      // The target's place; unknown (the view sends the origin): the own Operative's.
      B.At = Body(Last->target) || Last->pos.x != 0.f || Last->pos.y != 0.f || !Own ? Point(Last->pos) : Own->Feet;
      PlayShared(Shared::Credits, B, Index);
    }
  }

  // ---- Per frame -------------------------------------------------------------------------------------------------

  void UplinkFrame(const FBody& Actor, const view::Action& Act, FCyberlaneFxBeat B) {
    B.Progress = Act.progress;
    B.Anticipation = Act.anticipation;
    B.Since = static_cast<float>(F.now - Act.startedAt);
    const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Actor.Figure);
    if (Kit && Kit->MoteInterval) B.bMote = Paced(Memory.UplinkMotes, Actor.Id, F.now, Kit->MoteInterval(B.Progress, B.Anticipation));
    PlayKit(Actor.Figure, Beat::UplinkChannel, B);

    // The charge glow on the figure's device (ChargePulse's caller table). A socket that does not answer draws nothing.
    const float Scale = 0.40f + 0.24f * Act.progress + 0.14f * Act.anticipation;
    FCyberlaneFxBeat Pulse = B;
    Pulse.Progress = 0.28f + 0.54f * Act.progress;
    const auto At = [&](FName Socket, float Factor) {
      if (!Fx.Socket(Actor.Id, Socket, Pulse.At)) return;
      Pulse.Width = Scale * Factor;
      PlayShared(Shared::ChargePulse, Pulse);
    };
    static const FName TailEnd(TEXT("spring_tail_end")), MuzzleSocket(TEXT("socket_muzzle")), Screen(TEXT("socket_screen")), Key(TEXT("windup_key"));
    if (Actor.Figure == Sudo) {
      At(TailEnd, 1.1f);
    } else if (Actor.Figure == Afk) {
      At(MuzzleSocket, 0.9f);
      At(Screen, 0.85f);
    } else if (Actor.Figure == Mvp) {
      static const FLinearColor Gold = CyberlaneFxRead::Hex(TEXT("ffd34d"));
      Pulse.Team = Gold;
      At(Key, 1.f);
    } else if (Fx.Muzzle(Actor.Id, Pulse.At)) {
      Pulse.Width = Scale * 0.85f;
      PlayShared(Shared::ChargePulse, Pulse);
    }
  }

  void Operative(const view::Entity& E) {
    const FBody* Actor = Body(E.id);
    if (!Actor || Actor->Figure.IsNone()) return;
    FCyberlaneFxBeat B = MakeBeat(Actor);
    B.Target = E.id;
    B.Dir = CyberlaneFxRead::Direction(E.facing);
    PlayKit(Actor->Figure, Beat::Figure, B);
    if (E.action.kind == view::ActionKind::Dash && E.speed > DashSlowest && E.speed < DashFastest) {
      FCyberlaneFxBeat Dash = B;
      Dash.Dir = CyberlaneFxRead::Direction(E.travel).GetSafeNormal(UE_SMALL_NUMBER, B.Dir);
      Dash.bEmit = Paced(Memory.DashEmits, E.id, F.now, ShedEvery);
      PlayKit(Actor->Figure, Beat::Dash, Dash);
    }
    if (E.action.kind == view::ActionKind::Uplink) UplinkFrame(*Actor, E.action, B);
    if (B.bOwn) OwnWindup(E, *Actor);
  }

  void Projectile(const view::Entity& E) {
    static const FName Basic(TEXT("basic")), Program(TEXT("program")), Homing(TEXT("homing"));
    const FName Kind = CyberlaneFxRead::Name(E.subtype);
    const bool bBasic = Kind == Basic;
    const FBody* Shooter = Body(E.sourceId);
    if (Shooter && Shooter->Subtype == Wrecker) return;
    const FName Figure = Shooter ? Shooter->Figure : NAME_None;
    // A Program's shot has kit beats only; a basic shot also the shared bolt.
    if (!bBasic && (Figure.IsNone() || (Kind != Program && Kind != Homing))) return;

    FCyberlaneFxBeat B = MakeBeat(Shooter);
    B.Source = E.sourceId;
    B.Team = CyberlaneFxRead::TeamColour(E.team);
    B.Id = E.id;
    B.Target = E.targetId;
    B.Dir = CyberlaneFxRead::Direction(E.facing).GetSafeNormal(UE_SMALL_NUMBER, FVector(0.0, 1.0, 0.0));
    const FVector OnPath = Point(E.pos, bBasic ? ShotHeight : E.predicted ? PredictedProgramShotHeight : ProgramShotHeight);

    FShot* Shot = Memory.Shots.Find(E.id);
    if (!Shot || F.now - Shot->Seen > ShotForgottenAfter || Shot->Last.Source != E.sourceId) {
      // A new shot: it leaves from the muzzle and closes onto its path as it nears its target.
      Shot = &Memory.Shots.Add(E.id, FShot());
      Shot->Born = F.now;
      Shot->Figure = Figure;
      if (bBasic && Shooter && Shooter->bSeen) {
        const FVector Muzzle = Figure.IsNone() ? PlainMuzzle(*Shooter, B.Dir) : OperativeMuzzle(*Shooter, B.Dir);
        Shot->MuzzleOffset = Muzzle - OnPath;
        const FBody* Target = Body(E.targetId);
        Shot->StartDistance = Target ? FVector::Dist2D(Target->Feet, OnPath) : 0.0;
      }
      Shot->Last.Origin = OnPath + Shot->MuzzleOffset;
    }
    double Closing = 0.0;
    if (!Shot->MuzzleOffset.IsZero()) {
      const FBody* Target = Body(E.targetId);
      Closing = Target && Shot->StartDistance > 0.0 ? FMath::Min(1.0, FVector::Dist2D(Target->Feet, OnPath) / Shot->StartDistance) : FMath::Max(0.0, 1.0 - (F.now - Shot->Born) / 0.3);
    }
    B.At = OnPath + Shot->MuzzleOffset * Closing;
    B.Origin = Shot->Last.Origin;
    B.Since = static_cast<float>(F.now - Shot->Born);
    B.bShed = Shot->Shed < 0.0 || F.now - Shot->Shed >= ShedEvery;
    if (B.bShed) Shot->Shed = F.now;
    Shot->Last = B;
    Shot->Seen = F.now;
    Shot->bEnded = false;

    if (!bBasic) {
      PlayKit(Figure, Beat::Projectile, B);
      return;
    }
    PlayKit(Figure, Beat::BasicShot, B);
    if (!KitReplaces(Figure, ShotBolt)) PlayShared(Shared::BasicShot, B);
  }

  void EndedShots() {
    for (auto It = Memory.Shots.CreateIterator(); It; ++It) {
      FShot& Shot = It.Value();
      const double Unseen = F.now - Shot.Seen;
      if (!Shot.bEnded && Unseen >= ShotGoneAfter) {
        Shot.bEnded = true;
        Shot.Last.Now = F.now;
        PlayKit(Shot.Figure, Beat::ShotEnd, Shot.Last);
      }
      if (Unseen > ShotForgottenAfter) It.RemoveCurrent();
    }
  }

  // An outer or middle structure's drawn state turns from intact to damaged while it is seen.
  void Fractures() {
    for (const view::Structure& S : F.structures) {
      if (!S.visible || S.maxIntegrity <= 0.f || (S.kind != "outer" && S.kind != "middle")) continue;
      // The share below which a structure is drawn damaged is Figures' (Figures.md, structure clips: one half);
      // its constant kCyberlaneStructureDamagedBelow is announced for CyberlaneFigureBeats.h and read here once it exists.
      constexpr float DamagedBelow = 0.5f;
      const bool bDamaged = S.integrity < DamagedBelow * S.maxIntegrity;
      const bool* Before = Memory.StructureDamaged.Find(S.id);
      if (bDamaged && S.status == view::StructureStatus::Up && Before && !*Before) {
        FCyberlaneFxBeat B = MakeBeat(Body(S.id));
        B.Source = S.id;
        B.At = Point(S.pos);
        B.Radius = static_cast<float>(Metres(S.radius));
        PlayShared(Shared::StructureFracture, B);
      }
      Memory.StructureDamaged.Add(S.id, bDamaged);
    }
  }

  // A Wrecker's landing clip touches down (Figures reports the clip's marker).
  void WreckerLandings() {
    static const FName Land(TEXT("land"));
    if (!Figures) return;
    // Beats() is not const in Figures' header; it is read only.
    for (const FCyberlaneFigureBeat& Marker : const_cast<UCyberlaneFiguresSubsystem*>(Figures)->Beats()) {
      if (Marker.Marker != Land) continue;
      const FBody* Unit = Body(Marker.Entity);
      const view::Entity* E = F.find(Marker.Entity);
      if (!Unit || !E || Unit->Subtype != Wrecker) continue;
      FCyberlaneFxBeat B = MakeBeat(Unit);
      B.Dir = CyberlaneFxRead::Direction(E->facing);
      B.At = Unit->Feet + B.Dir * Metres(1.45);
      PlayShared(Shared::WreckerLanding, B);
    }
  }

  void Run() {
    // Cast releases that are due, first: they belong to an earlier frame's cast.
    for (int32 Index = Memory.Releases.Num() - 1; Index >= 0; --Index) {
      if (F.now < Memory.Releases[Index].DueAt) continue;
      FRelease Due = MoveTemp(Memory.Releases[Index]);
      Memory.Releases.RemoveAt(Index, EAllowShrinking::No);
      Due.Beat.Now = F.now;
      Subsystem.Play(Due.Ability, Due.Beat);
    }

    // The own Operative falls and stands up by the frame's word.
    const FBody* Own = Body(F.self.entity);
    if (Own && Own->bKnown && Memory.bOwnAlive.IsSet() && Memory.bOwnAlive.GetValue() != F.self.alive) {
      if (F.self.alive) Rise(*Own, Own->Feet, INDEX_NONE);
      else Fall(*Own, Own->Feet, INDEX_NONE);
    }
    if (F.self.entity != view::kNoEntity) Memory.bOwnAlive = F.self.alive;

    for (int32 Index = 0; Index < static_cast<int32>(F.events.size()); ++Index) Event(F.events[Index], Index);
    Memory.Impacts.RemoveAll([&](const FPredictedImpact& I) { return I.Tick < F.tick - 1; });

    for (const view::Entity& E : F.entities) {
      if (E.presence <= 0.f) continue;
      if (E.kind == view::EntityKind::Projectile) {
        Projectile(E);
      } else if (E.kind == view::EntityKind::Operative && !E.decoy && E.action.kind != view::ActionKind::Dead && E.presence > 0.3f) {
        Operative(E);
      }
    }
    EndedShots();
    Fractures();
    WreckerLandings();

    FCyberlaneFxBeat Frame;
    Frame.Now = F.now;
    for (FName Id : Shared::EveryFrame) PlayShared(Id, Frame);
  }
};

// The bodies of the frame over what is remembered of them. A unit that is gone keeps its entry for one more frame
// (its death's event names it); the roster's Operatives and the structures keep theirs for the match.
void RememberBodies(FMatchMemory& Memory, const view::Frame& Frame) {
  for (auto It = Memory.Bodies.CreateIterator(); It; ++It) {
    FBody& Body = It.Value();
    if (!Body.bSeen && Body.Figure.IsNone() && !Body.bStructure) {
      It.RemoveCurrent();
      continue;
    }
    Body.bSeen = false;
  }
  for (const view::Player& P : Frame.players) {
    if (P.entity == view::kNoEntity) continue;
    FBody& Body = Memory.Bodies.FindOrAdd(P.entity);
    Body.Id = P.entity;
    Body.Figure = CyberlaneFxRead::Name(P.figure);
    Body.Subtype = Body.Figure;
    Body.Team = P.team;
    Body.Relation = P.relation;
  }
  for (const view::Entity& E : Frame.entities) {
    if (E.kind == view::EntityKind::Projectile || E.kind == view::EntityKind::Pickup || E.kind == view::EntityKind::Sensor) continue;
    FBody& Body = Memory.Bodies.FindOrAdd(E.id);
    Body.Id = E.id;
    Body.Subtype = CyberlaneFxRead::Name(E.subtype);
    Body.Figure = E.kind == view::EntityKind::Operative && !E.decoy ? Body.Subtype : NAME_None;
    Body.Team = E.team;
    Body.Relation = E.relation;
    Body.Feet = Point(E.pos);
    Body.Radius = E.radius;
    Body.MaxIntegrity = E.maxIntegrity;
    Body.Combo = E.action.combo;
    Body.bKnown = Body.bSeen = true;
  }
  for (const view::Structure& S : Frame.structures) {
    FBody& Body = Memory.Bodies.FindOrAdd(S.id);
    Body.Id = S.id;
    Body.Subtype = CyberlaneFxRead::Name(S.kind);
    Body.Team = S.team;
    Body.Relation = S.relation;
    Body.Feet = Point(S.pos);
    Body.Radius = S.radius;
    if (S.visible) Body.MaxIntegrity = S.maxIntegrity;
    Body.bStructure = Body.bKnown = Body.bSeen = true;
  }
}

// The shared pools and the pools of every kit whose figure plays, built once per roster.
void BuildPoolsFor(FCyberlaneFxRuntime& Fx, FAcrossMatches& Across, const view::Frame& Frame) {
  TArray<FName, TInlineAllocator<16>> Figures;
  for (const view::Player& P : Frame.players) {
    const FName Figure = CyberlaneFxRead::Name(P.figure);
    if (!Figure.IsNone()) Figures.AddUnique(Figure);
  }
  Figures.Sort(FNameLexicalLess());
  if (Across.bPoolsBuilt && Across.Roster.Num() == Figures.Num() && CompareItems(Across.Roster.GetData(), Figures.GetData(), Figures.Num())) return;
  CyberlaneFxMeshPools(Fx).Build(Fx, Figures);
  Across.Roster = TArray<FName>(Figures);
  Across.bPoolsBuilt = true;
}
}  // namespace CyberlaneFxBeatDispatch

const cl::view::Frame& CyberlaneFxFrame() {
  static const cl::view::Frame None;
  return CyberlaneFxBeatDispatch::CurrentFrame ? *CyberlaneFxBeatDispatch::CurrentFrame : None;
}

const cl::view::Event* CyberlaneFxEvent(const FCyberlaneFxBeat& Beat) {
  using namespace CyberlaneFxBeatDispatch;
  if (!CurrentEvent || !CurrentFrame || Beat.Id < 0 || static_cast<size_t>(Beat.Id) >= CurrentFrame->events.size()) return nullptr;
  return &CurrentFrame->events[Beat.Id] == CurrentEvent ? CurrentEvent : nullptr;
}

void CyberlaneFxDispatchFrame(UCyberlaneFxSubsystem& Subsystem, const cl::view::Frame& Frame) {
  using namespace CyberlaneFxBeatDispatch;
  FCyberlaneFxRuntime& Fx = Subsystem.Runtime();
  FAcrossMatches& Across = Fx.Part<FAcrossMatches>();
  const bool bInMatch = Frame.screen == view::Screen::Match || Frame.screen == view::Screen::Result;
  // A match that ended, and a clock that jumped back (a replay): nothing of before belongs to what comes now.
  if ((Across.bInMatch && !bInMatch) || Frame.now < Across.PreviousClock - ClockJump) Fx.EndMatch();
  Across.bInMatch = bInMatch;
  Across.PreviousClock = Frame.now;
  BuildPoolsFor(Fx, Across, Frame);

  FMatchMemory& Memory = Fx.MatchPart<FMatchMemory>();
  RememberBodies(Memory, Frame);
  TGuardValue<const view::Frame*> FrameScope(CurrentFrame, &Frame);
  TGuardValue<const view::Event*> EventScope(CurrentEvent, nullptr);
  const UWorld* World = Subsystem.GetWorld();
  FDispatch Dispatch{Subsystem, Fx, Frame, Memory, World ? World->GetSubsystem<UCyberlaneFiguresSubsystem>() : nullptr};
  Dispatch.Run();
}
