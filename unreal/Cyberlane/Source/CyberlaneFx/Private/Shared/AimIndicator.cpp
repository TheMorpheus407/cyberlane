// The aim of a cast being placed, the confirmation that it was sent, the queued cast, the hover ring, the click
// markers, the range circles and the tower's aim line. Whether an aim is valid, where it is clamped and which unit
// it takes are the view's (view::AimIndicator); this file owns the look.
// docs/unreal/modules/fx/shared.md, "AimIndicator.cpp"; Fx.md 7.1 (`shared.aimIndicator`, once per frame).
// Browser reference: castAim.ts:110-186 (the shapes), game.ts:715-726, 1780-1794, 2748-2760, 2866-2913, 3019-3029,
// 3336-3345, effects.ts:52-85, 121-203, 212-228, colors.ts:22-27.
// The aim shapes, the flash and the queued cast are holograms; the hover ring, the markers, the range circles and
// the aim line are four pools of this file, each at the browser's draw order.
#include <string>

#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Runtime/Holograms.h"
#include "Runtime/Shapes.h"
#include "Shared/ProgramHolo.h"

namespace CyberlaneFxAimIndicator {
namespace view = cl::view;
namespace Holo = CyberlaneFxProgramHolo;
using CyberlaneFxRead::Hex;
using CyberlaneFxRead::Metres;
using CyberlaneFxRead::Point;

const FName HoverPool(TEXT("shared:hoverRing")), CirclePool(TEXT("shared:rangeCircle")), MarkerPool(TEXT("shared:clickMarker")),
    LinePool(TEXT("shared:towerAimLine"));
// One hovered unit. The own range and the enemy structures near the own Operative. A move order's two pieces while
// the right button is dragged, which orders every 110 ms. One line per such structure.
constexpr int32 HoverCount = 1, CircleCount = 8, MarkerCount = 16, LineCount = 8;
// The browser's render orders (game.ts:725, effects.ts:57, 134, 162).
constexpr float HoverOrder = 2.f, CircleOrder = 4.f, MarkerOrder = 5.f, LineOrder = 6.f;

// What the three flat pools' shader draws (Shaders/Shared/ClickMarker.ush, Mode): a band that fades with its age,
// a band whose opacity the file sets every frame, a circle line one pixel wide.
constexpr float FadingBand = 0.f, HeldBand = 1.f, PixelCircle = 2.f;
// A band's inner radius as a share of its outer one: the markers' ring, the hover ring, a disc.
constexpr float MarkerInner = 0.82f, HoverInner = 0.85f, DiscInner = -1.f;

constexpr double AttackMarkerLife = 0.38;
// The aim line: its half width and the height of its far end, metres.
constexpr double LineHalfWidth = 0.072, LineTargetHeight = 0.9;

struct FDrawing {
  FCyberlaneHoloShape Shape;
  FCyberlaneHoloStyle Paint;
};

/** A confirmation flash that waits for its cast's release (OMA). */
struct FPendingFlash {
  double Due = 0.0;
  std::string Program;
  FDrawing Drawing;
};

/** What outlives a frame, per match. */
struct FState {
  int64 Frame = 0;
  // The aim's main shape as last drawn, for the flash of the cast that follows it.
  FDrawing Aim;
  int32 AimSlot = -1;
  int64 AimFrame = -1;
  bool bAimNamesUnit = false;
  TArray<FPendingFlash> Pending;
  // The last order seen, to tell a new one.
  bool bOrderSeen = false;
  double OrderAt = 0.0;
  view::EntityId OrderTarget = view::kNoEntity;
  // The attack marker while it closes on its target.
  bool bAttackMarker = false;
  double AttackBorn = 0.0;
  double AttackRadius = 0.0;
  view::Vec2 AttackAt;
};

struct FPass {
  FCyberlaneFxRuntime& Fx;
  FCyberlaneFxHolograms& Holograms;
  FState& State;
  const view::Frame& Frame;
  const Holo::FOwnFigure& Own;
  /** The own Operative as drawn, or nullptr. */
  const view::Entity* Self;
  /** How long a piece that is redrawn every frame lives without being redrawn. */
  float HeldLife;
};

// ---- The pools' shapes ----------------------------------------------------------------------------------------------

// A square on the road from -1 to 1: its scale is a radius.
void Flat(FCyberlaneFxShape& Shape) {
  CyberlaneFxShapes::Plane(Shape, 2.f, 2.f);
}

// The aim line's ribbon: from the instance's place one unit along the shape's side axis, one unit to either side
// of it. As a ribbon-billboard (FCyberlaneFxMesh::Axis) its width always faces the camera. UV.x runs along it.
void Ribbon(FCyberlaneFxShape& Shape) {
  Shape.Positions = {FVector3f(0.f, 0.f, -1.f), FVector3f(1.f, 0.f, -1.f), FVector3f(1.f, 0.f, 1.f), FVector3f(0.f, 0.f, 1.f)};
  Shape.UVs = {FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(1.f, 1.f), FVector2f(0.f, 1.f)};
  Shape.Triangles = {0, 1, 2, 0, 2, 3};
}

FCyberlaneFxMesh FlatPiece(FName Pool, view::Vec2 At, double Height, double Radius, const FLinearColor& Colour, float Mode, float Inner, float Opacity) {
  FCyberlaneFxMesh Piece;
  Piece.Pool = Pool;
  Piece.At = Point(At, Height);
  Piece.Scale0 = FVector(Metres(Radius), Metres(Radius), 100.0);
  Piece.Team = Colour;
  Piece.Mode = Mode;
  Piece.Extra = FVector4f(Inner, 0.f, Opacity, 0.f);
  return Piece;
}

// ---- The aim (castAim.ts:110-186, game.ts:3019-3029) ----------------------------------------------------------------

const view::ProgramSlot* SlotOf(const view::Frame& F, int32 Index) {
  for (const view::ProgramSlot& Slot : F.self.programs) {
    if (Slot.slot == Index) return &Slot;
  }
  return nullptr;
}

// The guide and the main shape of the aim; either may be missing.
void AimShapes(const FPass& Pass, const view::ProgramLook* Program, TOptional<FCyberlaneHoloShape>& Guide, TOptional<FCyberlaneHoloShape>& Main, bool& bNamesUnit) {
  const view::AimIndicator& Aim = Pass.Frame.self.aim;
  // A cast that aims at a unit. The indicator does not carry the stage's aim; a `Target` shape is a unit within
  // range (programs/model.ts:21), and only such a cast takes a unit.
  bNamesUnit = Aim.snapTarget != view::kNoEntity || Aim.shape == view::AimShape::Target;
  if (bNamesUnit) {
    Guide = Holo::Round(ECyberlaneHoloKind::Range, Aim.from, Aim.range);
    view::Vec2 At;
    float Radius = 0.f;
    if (Holo::Footprint(Pass.Frame, Aim.snapTarget, At, Radius)) Main = Holo::Round(ECyberlaneHoloKind::Target, At, Radius);
    return;
  }
  // Towards the pointer; towards the enemy side when the pointer is on the caster.
  double Distance = 0.0;
  const FVector2D Dir = Holo::Towards(Aim.from, Aim.to, FVector2D(Pass.Frame.self.team == view::Team::A ? 1.0 : -1.0, 0.0), Distance);
  const auto Ahead = [&](double Reach) {
    const FVector2D At = FVector2D(Aim.from.x, Aim.from.y) + Dir * FMath::Min(Distance, Reach);
    return view::Vec2{static_cast<float>(At.X), static_cast<float>(At.Y)};
  };
  const auto Line = [&](double Width) {
    FCyberlaneHoloShape Shape;
    Shape.Kind = ECyberlaneHoloKind::Line;
    Shape.At = Point(Aim.from);
    Shape.Dir = Dir;
    Shape.Length = static_cast<float>(Metres(Aim.range));
    Shape.Width = static_cast<float>(Metres(Width));
    return Shape;
  };
  switch (Aim.shape) {
    case view::AimShape::Line:
      Main = Line(Aim.width);
      break;
    case view::AimShape::Cone: {
      FCyberlaneHoloShape Cone = Holo::Round(ECyberlaneHoloKind::Cone, Aim.from, Aim.range);
      Cone.Dir = Dir;
      Cone.AngleDegrees = FMath::RadiansToDegrees(Aim.angle);
      Main = Cone;
      break;
    }
    case view::AimShape::Circle:
      Guide = Holo::Round(ECyberlaneHoloKind::Range, Aim.from, Aim.range);
      Main = Holo::Round(ECyberlaneHoloKind::Circle, Ahead(Aim.range), Aim.radius);
      break;
    case view::AimShape::Nova:
      Main = Holo::Round(ECyberlaneHoloKind::Circle, Aim.from, Aim.radius);
      break;
    case view::AimShape::Move:
      // A blink shows where the body lands, a dash the lane it takes. Which of the two a Program is, is its look's.
      if (!Program || !Pass.Self) break;
      if (Program->blink) {
        Guide = Holo::Round(ECyberlaneHoloKind::Range, Aim.from, Aim.range);
        Main = Holo::Round(ECyberlaneHoloKind::Circle, Ahead(Aim.range), Pass.Self->radius + 0.2);
      } else {
        Main = Line(2.0 * Pass.Self->radius);
      }
      break;
    case view::AimShape::Self:
      if (Pass.Self) Main = Holo::Ring(Aim.from, Pass.Self->radius + 0.15, Pass.Self->radius + 0.5);
      break;
    default:
      break;
  }
}

void DrawAim(const FPass& Pass) {
  static const FLinearColor White = Hex(TEXT("ffffff"));
  const view::Frame& F = Pass.Frame;
  const view::AimIndicator& Aim = F.self.aim;
  if (!Aim.shown) return;
  if (Aim.slot < 0) {
    // The own attack range while an attack-move is placed (effects.ts:121-140): the view gives its radius.
    if (!F.self.alive) return;
    FCyberlaneFxMesh Circle = FlatPiece(CirclePool, Aim.from, 0.08, Aim.range, White, PixelCircle, 0.f, 0.5f);
    Circle.Tag = 1;
    Circle.Life = Pass.HeldLife;
    Pass.Fx.Emit(Circle);
    return;
  }
  const view::ProgramSlot* Slot = SlotOf(F, Aim.slot);
  const view::ProgramLook* Program = Slot ? Holo::FindProgram(F, F.self.seat, Slot->id) : nullptr;
  TOptional<FCyberlaneHoloShape> Guide, Main;
  bool bNamesUnit = false;
  AimShapes(Pass, Program, Guide, Main, bNamesUnit);
  if (Guide.IsSet()) {
    FCyberlaneHoloStyle Paint = Holo::Style(White, ECyberlaneHoloLook::None, 0.45f);
    Paint.bInvalid = !Aim.valid;
    Pass.Holograms.Draw(Guide.GetValue(), Paint);
  }
  if (!Main.IsSet()) return;
  const ECyberlaneHoloLook Look = Holo::Pattern(Program);
  FCyberlaneHoloStyle Paint = Holo::Style(CyberlaneFxRead::TeamColour(F.self.team), Pass.Own.bPlainTelegraphs ? ECyberlaneHoloLook::None : Look, 0.6f);
  Paint.bInvalid = !Aim.valid;
  Pass.Holograms.Draw(Main.GetValue(), Paint);

  // Kept as the flash would draw it: the Program's look, full opacity.
  Pass.State.Aim.Shape = Main.GetValue();
  Pass.State.Aim.Paint = Holo::Style(Paint.Colour, Look, 1.f);
  Pass.State.AimSlot = Aim.slot;
  Pass.State.AimFrame = Pass.State.Frame;
  Pass.State.bAimNamesUnit = bNamesUnit;
}

// ---- The confirmation flash (game.ts:1780-1794, 2748-2760) ----------------------------------------------------------

// Builds the confirmation flash shape directly from CastStart when a cast fires in the same frame it was pressed
// (no prior aim frame on screen, e.g. a fast quick-cast tap or an action-bar click).
bool CastFlashDrawing(const FPass& Pass, const view::CastStart& Cast, FDrawing& Out) {
  if (Cast.aim == view::CastAim::Enemy || Cast.aim == view::CastAim::Ally || Cast.target != view::kNoEntity || !Pass.Self) return false;
  const view::Frame& F = Pass.Frame;
  for (const view::ProgramSlot& S : F.self.programs) {
    if (S.uplink && !S.id.empty() && S.id == Cast.program) return false;
  }
  const view::ProgramLook* Program = Holo::FindProgram(F, F.self.seat, Cast.program);
  if (!Program) return false;
  double Distance = 0.0;
  const FVector2D Dir = Holo::Towards(Cast.from, Cast.to, FVector2D(F.self.team == view::Team::A ? 1.0 : -1.0, 0.0), Distance);
  const auto Ahead = [&](double Reach) {
    const FVector2D At = FVector2D(Cast.from.x, Cast.from.y) + Dir * FMath::Min(Distance, Reach);
    return view::Vec2{static_cast<float>(At.X), static_cast<float>(At.Y)};
  };
  switch (Cast.shape) {
    case view::AimShape::Line:
      Out.Shape.Kind = ECyberlaneHoloKind::Line;
      Out.Shape.At = Point(Cast.from);
      Out.Shape.Dir = Dir;
      Out.Shape.Length = static_cast<float>(Metres(Program->length));
      Out.Shape.Width = static_cast<float>(Metres(Program->width));
      break;
    case view::AimShape::Cone:
      Out.Shape = Holo::Round(ECyberlaneHoloKind::Cone, Cast.from, Program->range);
      Out.Shape.Dir = Dir;
      Out.Shape.AngleDegrees = FMath::RadiansToDegrees(Program->angle);
      break;
    case view::AimShape::Circle:
      Out.Shape = Holo::Round(ECyberlaneHoloKind::Circle, Ahead(Program->range), Program->radius);
      break;
    case view::AimShape::Nova:
      Out.Shape = Holo::Round(ECyberlaneHoloKind::Circle, Cast.from, Program->radius);
      break;
    case view::AimShape::Move:
      if (Program->blink) {
        Out.Shape = Holo::Round(ECyberlaneHoloKind::Circle, Ahead(Program->range), Pass.Self->radius + 0.2);
      } else {
        Out.Shape.Kind = ECyberlaneHoloKind::Line;
        Out.Shape.At = Point(Cast.from);
        Out.Shape.Dir = Dir;
        Out.Shape.Length = static_cast<float>(Metres(Program->range));
        Out.Shape.Width = static_cast<float>(Metres(2.0 * Pass.Self->radius));
      }
      break;
    case view::AimShape::Self:
      Out.Shape = Program->radius > 0.f ? Holo::Round(ECyberlaneHoloKind::Circle, Cast.from, Program->radius)
                                        : Holo::Ring(Cast.from, Pass.Self->radius + 0.15, Pass.Self->radius + 0.5);
      break;
    default:
      return false;
  }
  Out.Paint = Holo::Style(CyberlaneFxRead::TeamColour(F.self.team), Holo::Pattern(Program), 1.f);
  return true;
}

// The frame the own cast is sent, the main shape of its aim flashes where it was aimed.
void FlashCasts(const FPass& Pass) {
  FState& State = Pass.State;
  const view::Frame& F = Pass.Frame;
  for (const view::Event& Event : F.events) {
    if (const view::CastStart* Cast = std::get_if<view::CastStart>(&Event.beat)) {
      if (!Cast->predicted || Cast->caster != F.self.entity) continue;
      // Not when the own kit replaces the telegraph fill (HUSH). Not for a cast that strikes its unit directly.
      if (Pass.Own.bPlainTelegraphs) continue;
      FDrawing Flash;
      bool bHaveFlash = false;
      if (!State.bAimNamesUnit && State.AimFrame >= State.Frame - 1) {
        const view::ProgramSlot* Slot = SlotOf(F, State.AimSlot);
        if (Slot && Slot->id == Cast->program) {
          Flash = State.Aim;
          bHaveFlash = true;
        }
      }
      if (!bHaveFlash) bHaveFlash = CastFlashDrawing(Pass, *Cast, Flash);
      if (!bHaveFlash) continue;
      if (Holo::GameTimed(F, Pass.Own, Cast->shape, Cast->program) && Cast->releaseAt > F.now) {
        // The game times OMA's release to her clip: the flash plays then.
        FPendingFlash Later;
        Later.Due = Cast->releaseAt;
        Later.Program.assign(Cast->program.data(), Cast->program.size());
        Later.Drawing = Flash;
        State.Pending.Add(MoveTemp(Later));
      } else {
        Pass.Holograms.Flash(F.now, Flash.Shape, Flash.Paint);
      }
    } else if (const view::CastEnded* Ended = std::get_if<view::CastEnded>(&Event.beat)) {
      State.Pending.RemoveAll([&](const FPendingFlash& Later) { return view::Text(Later.Program) == Ended->program; });
    } else if (const view::PredictionRetracted* Back = std::get_if<view::PredictionRetracted>(&Event.beat)) {
      if (Back->entity == F.self.entity) State.Pending.Reset();
    }
  }
  State.Pending.RemoveAll([&](const FPendingFlash& Later) {
    if (F.now < Later.Due) return false;
    Pass.Holograms.Flash(F.now, Later.Drawing.Shape, Later.Drawing.Paint);
    return true;
  });
}

// ---- The queued cast (game.ts:3336-3345) ----------------------------------------------------------------------------

// A targeted cast out of reach walks into range: its range around the own Operative. The mark on its unit is not
// drawn: the view names the queued slot and not its unit.
void DrawQueued(const FPass& Pass) {
  static const FLinearColor White = Hex(TEXT("ffffff"));
  if (!Pass.Frame.self.alive || !Pass.Self) return;
  for (const view::ProgramSlot& Slot : Pass.Frame.self.programs) {
    if (!Slot.queued) continue;
    Pass.Holograms.Draw(Holo::Round(ECyberlaneHoloKind::Range, Pass.Self->pos, Slot.range), Holo::Style(White, ECyberlaneHoloLook::None, 0.45f));
  }
}

// ---- The hover ring (game.ts:715-726, 2866-2876) --------------------------------------------------------------------

void DrawHover(const FPass& Pass) {
  static const FLinearColor OwnTeam = Hex(TEXT("ffffff")), Attackable = Hex(TEXT("ff4040")), Other = Hex(TEXT("7a8090"));
  for (const view::Entity& Seen : Pass.Frame.entities) {
    if (!Seen.ring.hovered || Seen.presence <= 0.f) continue;
    // White on an own-team unit, red on one that can be attacked (game.ts:1524), grey otherwise.
    const FLinearColor& Colour = Seen.team == Pass.Frame.self.team ? OwnTeam : !Seen.inert ? Attackable : Other;
    FCyberlaneFxMesh Ring = FlatPiece(HoverPool, Seen.pos, 0.05, Seen.radius + 0.35, Colour, HeldBand, HoverInner, 0.9f);
    Ring.Tag = 1;
    Ring.Life = Pass.HeldLife;
    Pass.Fx.Emit(Ring);
    return;
  }
}

// ---- The click markers (effects.ts:52-85, 212-228) ------------------------------------------------------------------

// A marker scales from `From` to `To` metres with e = 1 - (1 - t)^2 and is opaque until t = 0.375, then fades
// (the shader's FadingBand).
void Marker(const FPass& Pass, const FLinearColor& Colour, float Inner, double Height, float Life, double From, double To) {
  FCyberlaneFxMesh Piece = FlatPiece(MarkerPool, Pass.Frame.self.orderPoint, Height, From, Colour, FadingBand, Inner, 1.f);
  Piece.Life = Life;
  Piece.Scale1 = FVector(Metres(To), Metres(To), 100.0);
  Piece.Ease = 2.f;
  Pass.Fx.Emit(Piece);
}

void DrawMarkers(const FPass& Pass) {
  static const FLinearColor Move = Hex(TEXT("7af7e0")), AttackMove = Hex(TEXT("ff9a3c")), Attack = Hex(TEXT("ff4040")), Refused = Hex(TEXT("777777"));
  FState& State = Pass.State;
  const view::Self& Self = Pass.Frame.self;
  const double Now = Pass.Frame.now;

  // A new order is one whose time or target differs from the last one seen; the first frame of a match only looks.
  const bool bNewTime = State.bOrderSeen && Self.orderAt != State.OrderAt;
  const bool bNewTarget = State.bOrderSeen && Self.orderTarget != State.OrderTarget;
  State.bOrderSeen = true;
  State.OrderAt = Self.orderAt;
  State.OrderTarget = Self.orderTarget;

  if (Self.orderTarget != view::kNoEntity) {
    // An attack order on a unit: a ring that locks onto the target. None if the target is not seen (effects.ts:72-73).
    float Radius = 0.f;
    if ((bNewTime || bNewTarget) && Holo::Footprint(Pass.Frame, Self.orderTarget, State.AttackAt, Radius)) {
      State.bAttackMarker = true;
      State.AttackBorn = Now;
      State.AttackRadius = Radius;
    }
  } else if (bNewTime) {
    switch (Self.orderMark) {
      case view::OrderMark::Move:
        Marker(Pass, Move, MarkerInner, 0.05, 0.34f, 1.15, 0.22);
        Marker(Pass, Move, DiscInner, 0.04, 0.22f, 0.28, 0.06);
        break;
      case view::OrderMark::AttackMove:
        Marker(Pass, AttackMove, MarkerInner, 0.045, 0.48f, 0.7, 0.25);
        Marker(Pass, AttackMove, MarkerInner, 0.05, 0.36f, 1.3, 0.25);
        break;
      case view::OrderMark::Refused:
        Marker(Pass, Refused, MarkerInner, 0.05, 0.3f, 0.6, 0.6);
        break;
      default:
        break;
    }
  }

  if (!State.bAttackMarker) return;
  const double T = (Now - State.AttackBorn) / AttackMarkerLife;
  if (T >= 1.0 || T < 0.0) {
    State.bAttackMarker = false;
    return;
  }
  // It follows the target's drawn position every frame; while the target is not seen it stays where it was.
  float Radius = 0.f;
  if (State.OrderTarget != view::kNoEntity) Holo::Footprint(Pass.Frame, State.OrderTarget, State.AttackAt, Radius);
  const double Eased = 1.0 - (1.0 - T) * (1.0 - T);
  const double Size = FMath::Lerp(State.AttackRadius + 0.9, State.AttackRadius + 0.25, Eased);
  FCyberlaneFxMesh Ring = FlatPiece(MarkerPool, State.AttackAt, 0.06, Size, Attack, HeldBand, MarkerInner, static_cast<float>(FMath::Min(1.0, 1.6 * (1.0 - T))));
  Ring.Tag = 1;
  Ring.Life = Pass.HeldLife;
  Pass.Fx.Emit(Ring);
}

// ---- Tower range circles and aim lines (effects.ts:121-203, game.ts:2890-2913) --------------------------------------

// Every standing enemy structure whose range the view shows (Structure::rangeShown: 0.95 while it targets the own
// Operative, 0.3 while the own Operative is within its reach + 4 m): its reach as a circle, and the line from its
// muzzle to what it shoots at.
void DrawTowers(const FPass& Pass) {
  static const FLinearColor TowerRed = Hex(TEXT("ff3b3b"));
  if (!Pass.Self) return;
  for (const view::Structure& Tower : Pass.Frame.structures) {
    if (Tower.rangeShown <= 0.f || Tower.status != view::StructureStatus::Up || Tower.relation != view::Relation::Enemy) continue;
    FCyberlaneFxMesh Circle = FlatPiece(CirclePool, Tower.pos, 0.08, Tower.attackRange + Pass.Self->radius, TowerRed, PixelCircle, 0.f, Tower.rangeShown);
    Circle.Tag = 2 + Tower.id;
    Circle.Life = Pass.HeldLife;
    Pass.Fx.Emit(Circle);

    // The aim line: only to a target that is seen, and only from a muzzle that answers (game.ts:2907-2911).
    const view::Entity* Target = Pass.Frame.find(Tower.targetId);
    FVector From;
    if (!Target || !Pass.Fx.Muzzle(Tower.id, From)) continue;
    const FVector Along = Point(Target->pos, LineTargetHeight) - From;
    if (Along.IsNearlyZero()) continue;
    FCyberlaneFxMesh Line;
    Line.Pool = LinePool;
    Line.Tag = 1 + Tower.id;
    Line.Life = Pass.HeldLife;
    Line.At = From;
    Line.bBillboard = true;
    Line.Axis = Along;
    Line.Scale0 = FVector(Along.Size(), 100.0, Metres(LineHalfWidth));
    Line.Team = TowerRed;
    Line.Extra = FVector4f(0.f, 0.f, Target->id == Pass.Frame.self.entity ? 0.85f : 0.35f, 0.f);
    Pass.Fx.Emit(Line);
  }
}

// The beat: Now only. Drawn after ProgramFx.cpp's shapes (Fx.md 7.1, the order of the frame ids).
void SharedAimIndicator(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat&) {
  const view::Frame& F = CyberlaneFxFrame();
  FState& State = Fx.MatchPart<FState>();
  ++State.Frame;
  const FPass Pass{Fx, CyberlaneFxHolograms(Fx), State, F, Holo::OwnFigure(Fx, F), F.find(F.self.entity), static_cast<float>(FMath::Clamp(2.5 * F.delta, 0.04, 0.15))};
  DrawQueued(Pass);
  DrawAim(Pass);
  FlashCasts(Pass);
  DrawHover(Pass);
  DrawMarkers(Pass);
  DrawTowers(Pass);
}
}  // namespace CyberlaneFxAimIndicator

CYBERLANE_REGISTER(FxPool, SharedAimIndicator) {
  using namespace CyberlaneFxAimIndicator;
  Registry.Add(HoverPool, {HoverCount, HoverOrder, false, TEXT("Shared/HoverRing"), &Flat});
  Registry.Add(CirclePool, {CircleCount, CircleOrder, false, TEXT("Shared/RangeCircle"), &Flat});
  Registry.Add(MarkerPool, {MarkerCount, MarkerOrder, false, TEXT("Shared/ClickMarker"), &Flat});
  Registry.Add(LinePool, {LineCount, LineOrder, false, TEXT("Shared/TowerAimLine"), &Ribbon});
}

CYBERLANE_REGISTER(Ability, SharedAimIndicator) {
  Registry.Add(TEXT("shared.aimIndicator"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxAimIndicator::SharedAimIndicator});
}
