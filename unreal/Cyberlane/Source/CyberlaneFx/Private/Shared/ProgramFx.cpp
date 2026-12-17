// What Programs put in the world, drawn each frame as holograms: zones and telegraphs, shots with the path still
// ahead of them, wind-ups with their aim, wards, shields, protection rings and channel rings. The shape comes from
// the delivery, the pattern from the damage type, the colour from the team; an enemy announcement is drawn as a warning.
// docs/unreal/modules/fx/shared.md, "ProgramFx.cpp"; Fx.md 7.1 (`shared.programFx`, once per frame).
// Browser reference: programFx.ts:120-322, programLaunch.ts, lineHandoff.ts, castPredict.ts:231-261, 406-410, 844-1010,
// game.ts:2981-3015, 4319-4356. The walls' marks are WallMarks.cpp's, the aim AimIndicator.cpp's, the objects
// standing in a zone FieldObjects.cpp's, the status glyphs over the bars the interface's.
#include <string>

#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Runtime/Holograms.h"
#include "Runtime/Muzzle.h"
#include "Shared/ProgramHolo.h"

namespace CyberlaneFxProgramFx {
namespace view = cl::view;
namespace Holo = CyberlaneFxProgramHolo;
using CyberlaneFxRead::Metres;
using CyberlaneFxRead::Point;
using CyberlaneFxRead::TeamColour;

constexpr double TickSeconds = 1.0 / view::kTicksPerSecond;
// A shot leaves the hand: over its first 2.4 m it closes from the muzzle onto its path, at 0.52 m above the road.
constexpr double LaunchReach = 2.4;
constexpr double FlightHeight = 0.52;
// A line's warning is held past its release until its shot is seen, at most the command window. The view does not
// carry the match's window; this is the default the browser's ProgramFx was built with (programFx.ts:81).
constexpr double LineHandoffSeconds = 3 * TickSeconds;
constexpr double TakenBackSeconds = 0.22;
// Own instant area burst on wind-up release: opacity 0.9 falling linearly to 0 over 260 ms (castPredict.ts AREA_MS).
constexpr double InstantAreaSeconds = 0.26;

struct FDrawing {
  FCyberlaneHoloShape Shape;
  FCyberlaneHoloStyle Paint;
};

/** A zone across frames: a telegraph's longest remaining time, a plain zone's last circle. */
struct FZone {
  FDrawing Last;
  double Total = 0.0;
  int64 Seen = 0;
  bool bFlashesAtEnd = false;
};

/** A shot from the frame it is first seen (programLaunch.ts). */
struct FLaunch {
  FVector Start = FVector::ZeroVector;  // where it was first seen, on the road
  FVector Tip = FVector::ZeroVector;    // the owner's muzzle at that moment
  double Travel = 0.0;                  // its largest distance from Start so far, centimetres
  int64 Seen = 0;
  bool bFromHand = false;
};

/** A wind-up from its CastStart until its release. */
struct FWindup {
  view::EntityId Caster = view::kNoEntity;
  view::EntityId Target = view::kNoEntity;
  std::string Program;
  view::AimShape Shape = view::AimShape::None;
  view::Vec2 Aim;
  double Start = 0.0, Release = 0.0;
  // The Program's numbers, copied when the cast starts (metres, radians); bKnown false: the caster's build is not seen.
  bool bKnown = false;
  ECyberlaneHoloLook Look = ECyberlaneHoloLook::None;
  float Range = 0.f, Length = 0.f, Width = 0.f, Angle = 0.f, Radius = 0.f, Travel = 0.f;
  // An own cast, drawn from the prediction; bGameTimed: the game times its release itself (OMA).
  bool bOwn = false, bGameTimed = false;
  // Own casts: where the named unit stood when the cast was sent, for the frames it is not seen.
  bool bTargetStood = false;
  view::Vec2 TargetStood;
  float TargetRadius = 0.f;
  FDrawing Last;
  bool bDrawn = false;
};

/** What the prediction drew of the own casts in one frame, by what it is. */
struct FOwnPiece {
  enum class EKind : uint8 { Zone, Shot, Channel } Kind = EKind::Zone;
  view::EntityId Id = view::kNoEntity;
  FDrawing Drawing;
};

struct FTakenBack {
  FDrawing Drawing;
  double Since = 0.0;
};

/** Own instant area burst at release (cone, nova, instant circle, line area). */
struct FAreaBurst {
  FDrawing Drawing;
  double Since = 0.0;
};

/** What outlives a frame, per match. */
struct FState {
  int64 Frame = 0;
  TMap<view::EntityId, FZone> Zones;
  TMap<view::EntityId, FLaunch> Shots;
  TArray<FWindup> Windups;
  TArray<FAreaBurst> Areas;
  TArray<FOwnPiece> Own, OwnBefore;
  TArray<FTakenBack> TakenBack;
};

/** One call of the frame: what every part of it reads. */
struct FPass {
  FCyberlaneFxRuntime& Fx;
  FCyberlaneFxHolograms& Holograms;
  FState& State;
  const view::Frame& Frame;
  const Holo::FOwnFigure& Own;

  void Draw(const FDrawing& Drawing) const { Holograms.Draw(Drawing.Shape, Drawing.Paint); }

  /** Draws a piece of the own prediction and remembers it for the frame a prediction is taken back. */
  void DrawOwn(FOwnPiece::EKind Kind, view::EntityId Id, FDrawing Drawing) const {
    if (Own.bPlainTelegraphs) Holo::MakePlain(Drawing.Paint);
    Draw(Drawing);
    State.Own.Add({Kind, Id, Drawing});
  }
};

// ---- Zones (programFx.ts:257-306) -----------------------------------------------------------------------------------

// The share of a telegraph's time that has passed. The browser had only the time left and took the longest it had
// seen as the total (programFx.ts:277-280); that stands in while the view gives no start.
float TelegraphProgress(const view::Zone& Zone, double Now, FZone& Kept) {
  if (Zone.startedAt > 0.0 && Zone.endsAt > Zone.startedAt) {
    return static_cast<float>(FMath::Clamp((Now - Zone.startedAt) / (Zone.endsAt - Zone.startedAt), 0.0, 1.0));
  }
  const double Left = Zone.endsAt > 0.0 ? FMath::Max(0.0, Zone.endsAt - Now) : 0.0;
  Kept.Total = FMath::Max(Left, Kept.Total);
  return Kept.Total > 0.0 ? static_cast<float>(1.0 - Left / Kept.Total) : 1.f;
}

void DrawZones(const FPass& Pass) {
  static const FLinearColor BarrierBlue = CyberlaneFxRead::Hex(TEXT("38bdf8")), TimeStopYellow = CyberlaneFxRead::Hex(TEXT("facc15"));
  const view::Frame& F = Pass.Frame;
  for (const view::Zone& Zone : F.zones) {
    // A wall has only its marks (WallMarks.cpp); FieldObjects.cpp draws its pillar.
    if (Zone.kind == view::ZoneKind::Wall) continue;
    const view::Entity* Source = Zone.follows ? F.find(Zone.sourceId) : nullptr;
    const view::Vec2 Centre = Source ? Source->pos : Zone.pos;
    const float Radius = Zone.radius;
    const bool bEnemy = Zone.relation == view::Relation::Enemy;
    FDrawing Area;
    Area.Shape = Holo::Round(ECyberlaneHoloKind::Circle, Centre, Radius);
    Area.Paint = Holo::Style(TeamColour(Zone.team), Holo::Pattern(Holo::FindProgram(F, Holo::SeatOf(F, Zone.sourceId), Zone.program)), 0.6f);

    if (Zone.predicted) {
      // The own casts' zones ahead of the server (castPredict.ts:953-966).
      if (Zone.kind == view::ZoneKind::Telegraph) {
        FZone& Kept = Pass.State.Zones.FindOrAdd(Zone.id);
        Kept.Seen = Pass.State.Frame;
        Area.Paint.Opacity = 0.7f;
        Area.Paint.Progress = TelegraphProgress(Zone, F.now, Kept);
      } else if (Zone.kind == view::ZoneKind::Trap) {
        Area.Paint.Opacity = 0.45f;
      }
      Pass.DrawOwn(FOwnPiece::EKind::Zone, Zone.id, Area);
      continue;
    }

    switch (Zone.kind) {
      case view::ZoneKind::Trap:
      case view::ZoneKind::Brush:
      case view::ZoneKind::Pickup:
      case view::ZoneKind::Smoke:
      case view::ZoneKind::Portal:
        // An object stands here (FieldObjects.cpp): only its edge is marked.
        Area.Shape = Holo::Ring(Centre, FMath::Max(0.05, Radius - 0.075), Radius);
        Area.Paint.Look = ECyberlaneHoloLook::None;
        Area.Paint.Opacity = 0.54f;
        break;
      case view::ZoneKind::Telegraph: {
        FZone& Kept = Pass.State.Zones.FindOrAdd(Zone.id);
        Kept.Seen = Pass.State.Frame;
        Area.Paint.Opacity = bEnemy ? 0.95f : 0.7f;
        Area.Paint.bWarn = bEnemy;
        Area.Paint.Progress = TelegraphProgress(Zone, F.now, Kept);
        break;
      }
      case view::ZoneKind::Barrier:
        Area.Shape = Holo::Ring(Centre, FMath::Max(0.2, Radius - 0.28), Radius);
        Area.Paint = Holo::Style(BarrierBlue, ECyberlaneHoloLook::Tech, 0.88f);
        break;
      case view::ZoneKind::TimeStop:
        Area.Shape = Holo::Ring(Centre, FMath::Max(0.2, Radius - 0.4), Radius);
        Area.Paint = Holo::Style(TimeStopYellow, ECyberlaneHoloLook::Tech, 0.9f);
        break;
      default: {
        // A plain zone: when it ends, its last circle flashes once.
        FZone& Kept = Pass.State.Zones.FindOrAdd(Zone.id);
        Kept.Seen = Pass.State.Frame;
        Kept.Last = Area;
        Kept.bFlashesAtEnd = true;
        break;
      }
    }
    Pass.Draw(Area);
  }

  for (auto It = Pass.State.Zones.CreateIterator(); It; ++It) {
    FZone& Kept = It.Value();
    if (Kept.Seen == Pass.State.Frame) continue;
    if (Kept.bFlashesAtEnd) {
      Kept.Last.Paint.Opacity = 0.9f;
      Pass.Holograms.Flash(F.now, Kept.Last.Shape, Kept.Last.Paint);
    }
    It.RemoveCurrent();
  }
}

// ---- Shots and their warning lines (programFx.ts:308-322, programLaunch.ts) -----------------------------------------

void DrawShot(const FPass& Pass, const view::Entity& Shot) {
  const view::Frame& F = Pass.Frame;
  const view::ProgramLook* Program = Holo::FindProgram(F, Holo::SeatOf(F, Shot.sourceId), Shot.program);
  // Its travel direction; east while it stands.
  const FVector2D Travel(Shot.travel.x, Shot.travel.y);
  const FVector2D Dir = Travel.SizeSquared() > 1e-8 ? Travel.GetSafeNormal() : FVector2D(1.0, 0.0);
  // The own homing shot is drawn 0.6 m wide whatever its Program (castPredict.ts:1003).
  const bool bOwnHoming = Shot.predicted && Shot.subtype == "homing";
  const double Width = Program && Program->shape == view::AimShape::Line && !bOwnHoming ? Program->width : 0.6;

  FDrawing Bolt;
  Bolt.Shape.Kind = ECyberlaneHoloKind::Bolt;
  Bolt.Shape.At = Point(Shot.pos);
  Bolt.Shape.Dir = Dir;
  Bolt.Shape.Width = static_cast<float>(Metres(Width));
  Bolt.Shape.Length = -1.f;
  // The shot's opacity is 1; the view may ease a shot in and out by its presence.
  Bolt.Paint = Holo::Style(TeamColour(Shot.team), Holo::Pattern(Program), Shot.presence);

  // The path still ahead of an enemy shot: what a player dodges.
  if (Shot.relation == view::Relation::Enemy && Shot.rangeLeft > 0.5f) {
    FDrawing Path = Bolt;
    Path.Shape.Kind = ECyberlaneHoloKind::Line;
    Path.Shape.Length = static_cast<float>(Metres(Shot.rangeLeft));
    Path.Paint.Opacity = 0.4f;
    Path.Paint.bWarn = true;
    Pass.Draw(Path);
  }

  FLaunch* Launch = Pass.State.Shots.Find(Shot.id);
  if (!Launch) {
    Launch = &Pass.State.Shots.Add(Shot.id);
    Launch->Start = Bolt.Shape.At;
    // A shot revealed in flight or made by a remote effect starts where it is.
    const view::Entity* Owner = F.find(Shot.sourceId);
    if (Owner && Owner->kind == view::EntityKind::Operative && FVector::Dist2D(Point(Owner->pos), Launch->Start) <= Metres(LaunchReach)) {
      // The tip is the owner's muzzle (game.ts:4319-4329), taken once, in the shot's first frame.
      Launch->Tip = CyberlaneFxOperativeMuzzle(Pass.Fx, Owner->id, CyberlaneFxRead::Name(Owner->subtype), Point(Owner->pos), FVector(Dir, 0.0));
      Launch->bFromHand = true;
    }
  }
  Launch->Seen = Pass.State.Frame;
  if (Launch->bFromHand) {
    // Travel never falls, so the offset applies to the outgoing part only: a returning shot stays on its path.
    Launch->Travel = FMath::Max(Launch->Travel, FVector::Dist2D(Bolt.Shape.At, Launch->Start));
    const double Weight = FMath::Max(0.0, 1.0 - Launch->Travel / Metres(LaunchReach));
    Bolt.Shape.At.X += (Launch->Tip.X - Launch->Start.X) * Weight;
    Bolt.Shape.At.Y += (Launch->Tip.Y - Launch->Start.Y) * Weight;
    Bolt.Shape.Height = static_cast<float>(Metres(FlightHeight) + (Launch->Tip.Z - Metres(FlightHeight)) * Weight);
    Bolt.Shape.Length = static_cast<float>(Launch->Travel);
  }

  if (Shot.predicted) Pass.DrawOwn(FOwnPiece::EKind::Shot, Shot.id, Bolt);
  else Pass.Draw(Bolt);
}

// ---- Summons and bodies (programFx.ts:169-203) ----------------------------------------------------------------------

// The colour of a body's protection ring. Rank 1 ends the search, rank 2 overwrites what was found, rank 3 counts
// only if nothing was found before it.
bool ProtectionColour(const view::Entity& Body, FLinearColor& Out) {
  struct FRule {
    view::Text Status;
    FLinearColor Colour;
    int32 Rank;
  };
  using CyberlaneFxRead::Hex;
  static const FRule Rules[] = {
      {"stasis", Hex(TEXT("facc15")), 1},        {"reviving", Hex(TEXT("facc15")), 1},       {"revive", Hex(TEXT("fde047")), 2},
      {"invulnerable", Hex(TEXT("fef08a")), 2},  {"untargetable", Hex(TEXT("c084fc")), 3},   {"spell_shield", Hex(TEXT("38bdf8")), 3},
      {"health_floor", Hex(TEXT("fb7185")), 3},  {"evasion", Hex(TEXT("34d399")), 3},        {"damage_reduction", Hex(TEXT("93c5fd")), 3},
      {"suppress", Hex(TEXT("f43f5e")), 3},      {"taunt", Hex(TEXT("f43f5e")), 3},          {"forced_attack", Hex(TEXT("f43f5e")), 3},
      {"commandeer", Hex(TEXT("22d3ee")), 3},    {"charm", Hex(TEXT("f472b6")), 3},          {"fear", Hex(TEXT("a855f7")), 3},
      {"polymorph", Hex(TEXT("a855f7")), 3},     {"tether", Hex(TEXT("a855f7")), 3},         {"sleep", Hex(TEXT("818cf8")), 3},
      {"ground", Hex(TEXT("818cf8")), 3},        {"break", Hex(TEXT("818cf8")), 3},          {"echo", Hex(TEXT("f97316")), 3},
      {"stick", Hex(TEXT("f97316")), 3},         {"heal_reduction", Hex(TEXT("84cc16")), 3}, {"stealth", Hex(TEXT("64748b")), 3},
      {"camouflage", Hex(TEXT("64748b")), 3},    {"disguise", Hex(TEXT("64748b")), 3},       {"true_sight", Hex(TEXT("22d3ee")), 3},
      {"terrain_pass", Hex(TEXT("38bdf8")), 3},  {"return_anchor", Hex(TEXT("38bdf8")), 3},
  };
  bool bFound = false;
  for (const view::Status& Status : Body.statuses) {
    for (const FRule& Rule : Rules) {
      if (Rule.Status != Status.rules) continue;
      if (Rule.Rank == 1) {
        Out = Rule.Colour;
        return true;
      }
      if (Rule.Rank == 2 || !bFound) Out = Rule.Colour;
      bFound = true;
      break;
    }
  }
  return bFound;
}

void DrawBody(const FPass& Pass, const view::Entity& Body) {
  const FLinearColor Team = TeamColour(Body.team);
  if (Body.id == Pass.Frame.self.entity) {
    // The own Operative is drawn from the prediction, and of its body the browser drew only the channel's ring
    // (castPredict.ts:905-907; an Uplink is a channel there too).
    if (Body.action.kind != view::ActionKind::Channel && Body.action.kind != view::ActionKind::Uplink) return;
    FDrawing Channel;
    Channel.Shape = Holo::Ring(Body.pos, Body.radius + 0.30, Body.radius + 0.55);
    Channel.Paint = Holo::Style(Team, ECyberlaneHoloLook::None, 0.7f);
    Channel.Paint.Progress = FMath::Clamp(Body.action.progress, 0.f, 1.f);
    Pass.DrawOwn(FOwnPiece::EKind::Channel, Body.id, Channel);
    return;
  }

  if (Body.kind == view::EntityKind::Sensor && Body.subtype == "ward") {
    // The vision rings under a hovering ward.
    Pass.Holograms.Draw(Holo::Ring(Body.pos, 1.48, 1.62), Holo::Style(Team, ECyberlaneHoloLook::None, 0.42f));
    Pass.Holograms.Draw(Holo::Ring(Body.pos, 0.42, 0.52), Holo::Style(Team, ECyberlaneHoloLook::None, 0.58f));
  }
  if (Body.shield > 0.f) {
    Pass.Holograms.Draw(Holo::Round(ECyberlaneHoloKind::Shield, Body.pos, Body.radius + 0.38), Holo::Style(Team, ECyberlaneHoloLook::Tech, 0.8f));
  }
  FLinearColor Protection;
  if (!Body.statuses.empty() && ProtectionColour(Body, Protection)) {
    Pass.Holograms.Draw(Holo::Ring(Body.pos, Body.radius + 0.16, Body.radius + 0.42), Holo::Style(Protection, ECyberlaneHoloLook::None, 0.85f));
  }
  // An enemy's channel can be broken: it is announced. An Uplink is its kit's.
  if (Body.kind == view::EntityKind::Operative && Body.relation == view::Relation::Enemy && Body.action.kind == view::ActionKind::Channel) {
    FCyberlaneHoloStyle Warning = Holo::Style(Team, ECyberlaneHoloLook::None, 0.8f);
    Warning.bWarn = true;
    Pass.Holograms.Draw(Holo::Ring(Body.pos, Body.radius + 0.30, Body.radius + 0.55), Warning);
  }
}

// ---- Wind-ups (castPredict.ts:231-261, programFx.ts:228-249) --------------------------------------------------------

bool WindupShape(const view::Frame& F, const FWindup& Windup, const view::Entity& Caster, FCyberlaneHoloShape& Out);
bool ShotOfCastSeen(const view::Frame& F, const FWindup& Windup);
bool ZoneOfCastSeen(const view::Frame& F, const FWindup& Windup);

void SpawnInstantArea(const FPass& Pass, const FWindup& Windup) {
  const view::Frame& F = Pass.Frame;
  if (!Windup.bOwn || !Windup.bKnown || Windup.Target != view::kNoEntity) return;
  const bool bAreaShape = Windup.Shape == view::AimShape::Cone || Windup.Shape == view::AimShape::Nova ||
                          (Windup.Shape == view::AimShape::Self && Windup.Radius > 0.f) ||
                          (Windup.Shape == view::AimShape::Circle && !ZoneOfCastSeen(F, Windup)) ||
                          (Windup.Shape == view::AimShape::Line && !ShotOfCastSeen(F, Windup));
  if (!bAreaShape) return;
  const view::Entity* Caster = F.find(Windup.Caster);
  if (!Caster) return;
  FDrawing Burst;
  if (!WindupShape(F, Windup, *Caster, Burst.Shape)) return;
  Burst.Paint = Holo::Style(TeamColour(Caster->team), Windup.Look, 0.9f);
  if (Pass.Own.bPlainTelegraphs) Holo::MakePlain(Burst.Paint);
  Pass.State.Areas.Add({Burst, F.now});
}

void StartWindup(const FPass& Pass, const view::Event& Event, const view::CastStart& Cast) {
  const view::Frame& F = Pass.Frame;
  const bool bOwn = Cast.predicted && Cast.caster == F.self.entity;
  const double Duration = FMath::Max(0.0, Cast.releaseAt - Event.at);
  if (!bOwn && Duration <= 0.0) return;
  // The server's word of an own cast that the prediction already shows is not drawn a second time (game.ts:1097, 2181).
  if (!Cast.predicted && Cast.caster == F.self.entity &&
      Pass.State.Windups.ContainsByPredicate([&](const FWindup& Shown) { return Shown.bOwn && view::Text(Shown.Program) == Cast.program; })) {
    return;
  }
  FWindup Windup;
  Windup.Caster = Cast.caster;
  Windup.Target = Cast.target;
  Windup.Program.assign(Cast.program.data(), Cast.program.size());
  Windup.Shape = Cast.shape;
  Windup.Aim = Cast.to;
  // Own predicted casts arrive with Event.at on the prediction clock (est / rate), which runs ahead of F.now
  // (renderTick / rate) by the render delay; anchor them to F.now so wind-up progress runs 0..1 immediately.
  Windup.Start = bOwn ? F.now : Event.at;
  Windup.Release = bOwn ? F.now + Duration : Cast.releaseAt;
  Windup.Travel = Cast.dashLength;
  if (const view::ProgramLook* Program = Holo::FindProgram(F, Holo::SeatOf(F, Cast.caster), Cast.program)) {
    Windup.bKnown = true;
    Windup.Look = Holo::Pattern(Program);
    Windup.Range = Program->range;
    Windup.Length = Program->length;
    Windup.Width = Program->width;
    Windup.Angle = Program->angle;
    Windup.Radius = Program->radius;
  }
  Windup.bOwn = bOwn;
  if (Windup.bOwn) {
    Windup.bGameTimed = Holo::GameTimed(F, Pass.Own, Cast.shape, Cast.program);
    Windup.bTargetStood = Holo::Footprint(F, Cast.target, Windup.TargetStood, Windup.TargetRadius);
    if (Duration <= 0.0) {
      SpawnInstantArea(Pass, Windup);
      return;
    }
  }
  Pass.State.Windups.Add(MoveTemp(Windup));
}

// The wind-up's shape at the caster; false when it names a unit that is not seen.
bool WindupShape(const view::Frame& F, const FWindup& Windup, const view::Entity& Caster, FCyberlaneHoloShape& Out) {
  if (Windup.Target != view::kNoEntity) {
    view::Vec2 At = Windup.TargetStood;
    float Radius = Windup.TargetRadius;
    if (!Holo::Footprint(F, Windup.Target, At, Radius) && !Windup.bTargetStood) return false;
    Out = Holo::Round(ECyberlaneHoloKind::Target, At, Radius);
    return true;
  }
  const double Body = Caster.radius;
  Out = Holo::Ring(Caster.pos, Body + 0.2, Body + 0.5);
  if (!Windup.bKnown) return true;
  double Distance = 0.0;
  const FVector2D Dir = Holo::Towards(Caster.pos, Windup.Aim, FVector2D(1.0, 0.0), Distance);
  switch (Windup.Shape) {
    case view::AimShape::Line:
      Out.Kind = ECyberlaneHoloKind::Line;
      Out.Dir = Dir;
      Out.Length = static_cast<float>(Metres(Windup.Length));
      Out.Width = static_cast<float>(Metres(Windup.Width));
      Out.Radius = Out.Inner = 0.f;
      break;
    case view::AimShape::Cone:
      Out.Kind = ECyberlaneHoloKind::Cone;
      Out.Dir = Dir;
      Out.Radius = static_cast<float>(Metres(Windup.Range));
      Out.AngleDegrees = FMath::RadiansToDegrees(Windup.Angle);
      Out.Inner = 0.f;
      break;
    case view::AimShape::Circle: {
      const FVector2D Centre = FVector2D(Caster.pos.x, Caster.pos.y) + Dir * FMath::Min(Distance, static_cast<double>(Windup.Range));
      Out = Holo::Round(ECyberlaneHoloKind::Circle, view::Vec2{static_cast<float>(Centre.X), static_cast<float>(Centre.Y)}, Windup.Radius);
      break;
    }
    case view::AimShape::Self:
      // A nova is a circle around the caster; the view may give it as `Self` with a radius.
      if (Windup.Radius <= 0.f) break;
      [[fallthrough]];
    case view::AimShape::Nova:
      Out = Holo::Round(ECyberlaneHoloKind::Circle, Caster.pos, Windup.Radius);
      break;
    case view::AimShape::Move:
      // The browser's length was min(the Program's distance, max(distance to the aim, 1 m)); the view gives the
      // metres the body will travel instead (CastStart::dashLength). Without them there is no line to draw.
      if (Windup.Travel <= 0.f) return false;
      Out.Kind = ECyberlaneHoloKind::Line;
      Out.Dir = Dir;
      Out.Length = static_cast<float>(Metres(Windup.Travel));
      Out.Width = static_cast<float>(Metres(2.0 * Body));
      Out.Radius = Out.Inner = 0.f;
      break;
    default:
      break;
  }
  return true;
}

// A wind-up shape fades in over the first third of the wind-up and is at half strength from the start, so that
// the area reads at once (castPredict.ts:406-410).
float WindupEaseIn(float Progress) {
  const float U = FMath::Clamp(Progress / 0.33f, 0.f, 1.f);
  return 0.5f + 0.5f * U * U * (3.f - 2.f * U);
}

bool ShotOfCastSeen(const view::Frame& F, const FWindup& Windup) {
  for (const view::Entity& Seen : F.entities) {
    if (Seen.kind == view::EntityKind::Projectile && Seen.sourceId == Windup.Caster && Seen.program == view::Text(Windup.Program)) return true;
  }
  return false;
}

bool ZoneOfCastSeen(const view::Frame& F, const FWindup& Windup) {
  for (const view::Zone& Zone : F.zones) {
    if (Zone.sourceId == Windup.Caster && Zone.program == view::Text(Windup.Program)) return true;
  }
  return false;
}

void DrawAreas(const FPass& Pass) {
  Pass.State.Areas.RemoveAll([&](const FAreaBurst& Burst) {
    const double Left = 1.0 - (Pass.Frame.now - Burst.Since) / InstantAreaSeconds;
    if (Left <= 0.0 || Left > 1.0) return true;
    FCyberlaneHoloStyle Paint = Burst.Drawing.Paint;
    Paint.Opacity *= static_cast<float>(Left);
    Pass.Holograms.Draw(Burst.Drawing.Shape, Paint);
    return false;
  });
}

void DrawWindups(const FPass& Pass, bool bRetracted) {
  const view::Frame& F = Pass.Frame;
  const view::Entity* Self = F.find(F.self.entity);
  Pass.State.Windups.RemoveAll([&](FWindup& Windup) {
    if (Windup.bOwn && bRetracted) {
      // A retraction ends the own Operative's cast (events.h, PredictionRetracted): the wind-up whose cast is no
      // longer the own action is the one taken back.
      const bool bStillCasting = Self && Self->action.kind == view::ActionKind::Cast && Self->action.program == view::Text(Windup.Program);
      if (!bStillCasting) {
        if (Windup.bDrawn) Pass.State.TakenBack.Add({Windup.Last, F.now});
        return true;
      }
    }
    if (F.now >= Windup.Release) {
      if (Windup.bOwn) {
        // The own wind-up stays up to the tick its objects appear (castPredict.ts:895); a game-timed one ends on its time.
        if (Windup.bGameTimed || F.now >= Windup.Release + TickSeconds) {
          SpawnInstantArea(Pass, Windup);
          return true;
        }
      } else {
        // A release may fall between two snapshots: a line's warning is held until its shot is seen (lineHandoff.ts).
        const bool bHeld = Windup.bKnown && Windup.Shape == view::AimShape::Line && F.now < Windup.Release + LineHandoffSeconds && !ShotOfCastSeen(F, Windup);
        if (!bHeld) return true;
      }
    }
    const view::Entity* Caster = F.find(Windup.Caster);
    if (!Caster) return false;
    FDrawing Drawing;
    if (!WindupShape(F, Windup, *Caster, Drawing.Shape)) return false;
    const bool bEnemy = Caster->relation == view::Relation::Enemy;
    const float Progress = static_cast<float>(FMath::Clamp((F.now - Windup.Start) / FMath::Max(TickSeconds, Windup.Release - Windup.Start), 0.0, 1.0));
    Drawing.Paint = Holo::Style(TeamColour(Caster->team), Windup.Look, bEnemy ? 0.9f : 0.6f);
    Drawing.Paint.Progress = Progress;
    if (Windup.bOwn) {
      const float Base = !Windup.bGameTimed ? 0.6f : Windup.Target != view::kNoEntity ? 0.68f : 0.22f;
      Drawing.Paint.Opacity = Base * WindupEaseIn(Progress);
      if (Pass.Own.bPlainTelegraphs) Holo::MakePlain(Drawing.Paint);
    } else {
      Drawing.Paint.bWarn = bEnemy;
    }
    Pass.Draw(Drawing);
    Windup.Last = Drawing;
    Windup.bDrawn = true;
    return false;
  });
}

// ---- Predictions the server took back (castPredict.ts:30-31, 859-861) -----------------------------------------------

// Everything of a prediction that was taken back is drawn invalid and fades over 220 ms. Its shots and zones leave
// the lists in the frame of the retraction (events.h): what the prediction drew a frame ago and does not draw now.
void DrawTakenBack(const FPass& Pass, bool bRetracted) {
  FState& State = Pass.State;
  if (bRetracted) {
    for (const FOwnPiece& Before : State.OwnBefore) {
      const bool bStillDrawn = State.Own.ContainsByPredicate([&](const FOwnPiece& Now) { return Now.Kind == Before.Kind && Now.Id == Before.Id; });
      if (!bStillDrawn) State.TakenBack.Add({Before.Drawing, Pass.Frame.now});
    }
  }
  State.TakenBack.RemoveAll([&](const FTakenBack& Gone) {
    const double Left = 1.0 - (Pass.Frame.now - Gone.Since) / TakenBackSeconds;
    if (Left <= 0.0 || Left > 1.0) return true;
    FCyberlaneHoloStyle Paint = Gone.Drawing.Paint;
    Paint.bInvalid = true;
    Paint.Opacity *= static_cast<float>(Left);
    Pass.Holograms.Draw(Gone.Drawing.Shape, Paint);
    return false;
  });
  Swap(State.Own, State.OwnBefore);
  State.Own.Reset();
}

// The beat: Now only. Order within the frame: zones, the flashes of ended zones, per entity (shot, ward, shield,
// protection ring, channel ring), wind-ups; the aim indicator follows as its own id.
void SharedProgramFx(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat&) {
  const view::Frame& F = CyberlaneFxFrame();
  FState& State = Fx.MatchPart<FState>();
  ++State.Frame;
  const FPass Pass{Fx, CyberlaneFxHolograms(Fx), State, F, Holo::OwnFigure(Fx, F)};

  bool bRetracted = false;
  for (const view::Event& Event : F.events) {
    if (const view::CastStart* Cast = std::get_if<view::CastStart>(&Event.beat)) {
      StartWindup(Pass, Event, *Cast);
    } else if (const view::CastEnded* Ended = std::get_if<view::CastEnded>(&Event.beat)) {
      // The own cast was cut (interrupted, cancelled): its wind-up ends here (castPredict.ts, cutAt).
      State.Windups.RemoveAll([&](const FWindup& Windup) { return Windup.bOwn && view::Text(Windup.Program) == Ended->program; });
    } else if (const view::PredictionRetracted* Back = std::get_if<view::PredictionRetracted>(&Event.beat)) {
      bRetracted |= Back->entity == F.self.entity;
    }
  }

  DrawZones(Pass);
  for (const view::Entity& Seen : F.entities) {
    if (Seen.presence <= 0.f) continue;
    if (Seen.kind == view::EntityKind::Projectile) {
      if (Seen.subtype == "program" || Seen.subtype == "homing") DrawShot(Pass, Seen);
    } else {
      DrawBody(Pass, Seen);
    }
  }
  // The record of a shot is dropped the first frame it is not drawn.
  for (auto It = State.Shots.CreateIterator(); It; ++It) {
    if (It.Value().Seen != State.Frame) It.RemoveCurrent();
  }
  DrawWindups(Pass, bRetracted);
  DrawAreas(Pass);
  DrawTakenBack(Pass, bRetracted);
}
}  // namespace CyberlaneFxProgramFx

CYBERLANE_REGISTER(Ability, SharedProgramFx) {
  Registry.Add(TEXT("shared.programFx"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxProgramFx::SharedProgramFx});
}
