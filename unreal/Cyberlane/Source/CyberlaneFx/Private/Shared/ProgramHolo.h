// What ProgramFx.cpp, AimIndicator.cpp and WallMarks.cpp share when they hand flat shapes to the holograms
// (Runtime/Holograms.h): a shape from the sheets' metres, a Program's look as a pattern, the Program a seat holds,
// and what the own figure's kit changes about the own telegraphs.
// docs/unreal/modules/fx/shared.md, "ProgramFx.cpp", "AimIndicator.cpp", "WallMarks.cpp"; Fx.md 7.1.
// Browser reference: programFx.ts:103-113 (programOf, seatOfEntity), game.ts:738 (ownTelegraphPlain),
// omaTimingSync.ts:32-35.
#pragma once

#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneKitRegistry.h"
#include "Runtime/FrameRead.h"
#include "Runtime/Holograms.h"

namespace CyberlaneFxProgramHolo {
namespace view = cl::view;

/** A shape around a map point: a circle, target, range or shield of `Outer` metres, or a ring from `Inner` to `Outer`. */
inline FCyberlaneHoloShape Round(ECyberlaneHoloKind Kind, view::Vec2 Centre, double Outer, double Inner = 0.0) {
  FCyberlaneHoloShape Shape;
  Shape.Kind = Kind;
  Shape.At = CyberlaneFxRead::Point(Centre);
  Shape.Radius = static_cast<float>(CyberlaneFxRead::Metres(Outer));
  Shape.Inner = static_cast<float>(CyberlaneFxRead::Metres(Inner));
  return Shape;
}

inline FCyberlaneHoloShape Ring(view::Vec2 Centre, double Inner, double Outer) {
  return Round(ECyberlaneHoloKind::Ring, Centre, Outer, Inner);
}

inline FCyberlaneHoloStyle Style(const FLinearColor& Colour, ECyberlaneHoloLook Look, float Opacity) {
  FCyberlaneHoloStyle Result;
  Result.Colour = Colour;
  Result.Look = Look;
  Result.Opacity = Opacity;
  return Result;
}

/** The unit vector from one map point to another, and their distance in metres; `Fallback` when they are closer than a millimetre. */
inline FVector2D Towards(view::Vec2 From, view::Vec2 To, const FVector2D& Fallback, double& OutDistance) {
  const FVector2D Delta(To.x - From.x, To.y - From.y);
  OutDistance = Delta.Size();
  return OutDistance > 1e-3 ? Delta / OutDistance : Fallback;
}

/** The pattern of a Program: its damage type; none for a harmless or an unknown one (its owner is not seen). */
inline ECyberlaneHoloLook Pattern(const view::ProgramLook* Program) {
  if (!Program || Program->harmless) return ECyberlaneHoloLook::None;
  switch (Program->look) {
    case view::DamageType::Kinetic:
      return ECyberlaneHoloLook::Kinetic;
    case view::DamageType::Tech:
      return ECyberlaneHoloLook::Tech;
    case view::DamageType::Override:
      return ECyberlaneHoloLook::Override;
  }
  return ECyberlaneHoloLook::None;
}

/** The seat behind a unit: its own, or that of the player whose Operative it is; kNoSeat when neither is known. */
inline view::Seat SeatOf(const view::Frame& Frame, view::EntityId Unit) {
  if (Unit == view::kNoEntity) return view::kNoSeat;
  if (const view::Entity* Seen = Frame.find(Unit)) return Seen->seat;
  for (const view::Player& Player : Frame.players) {
    if (Player.entity == Unit) return Player.seat;
  }
  return view::kNoSeat;
}

/** The Program a seat holds under an id (or an innate Program with owner kNoSeat), or nullptr. */
inline const view::ProgramLook* FindProgram(const view::Frame& Frame, view::Seat Owner, view::Text Id) {
  if (Id.empty()) return nullptr;
  const view::ProgramLook* Shared = nullptr;
  for (const view::ProgramLook& Program : Frame.programs) {
    if (Program.id != Id) continue;
    if (Owner != view::kNoSeat && Program.owner == Owner) return &Program;
    if (Program.owner == view::kNoSeat) Shared = &Program;
  }
  return Shared;
}

/** Where a unit or a standing structure the viewer sees is drawn, and its radius. */
inline bool Footprint(const view::Frame& Frame, view::EntityId Unit, view::Vec2& OutAt, float& OutRadius) {
  if (Unit == view::kNoEntity) return false;
  if (const view::Entity* Seen = Frame.find(Unit)) {
    OutAt = Seen->pos;
    OutRadius = Seen->radius;
    return true;
  }
  const view::Structure* Building = CyberlaneFxRead::FindStructure(Frame, Unit);
  if (!Building || !Building->visible || Building->status != view::StructureStatus::Up) return false;
  OutAt = Building->pos;
  OutRadius = Building->radius;
  return true;
}

/** What the own Operative's figure changes about the own telegraphs; read once per match. */
struct FOwnFigure {
  view::EntityId Entity = view::kNoEntity;
  /** The kit replaces the telegraph fill (HUSH): own wind-ups, zones and shots lose their pattern and 40 % of their opacity, the aim its pattern, and no cast flashes. */
  bool bPlainTelegraphs = false;
  /** OMA: the game times the release of her casts to her clip. */
  bool bOma = false;
};

inline const FOwnFigure& OwnFigure(FCyberlaneFxRuntime& Fx, const view::Frame& Frame) {
  FOwnFigure& Figure = Fx.MatchPart<FOwnFigure>();
  if (Figure.Entity == Frame.self.entity) return Figure;
  if (const view::Entity* Own = Frame.find(Frame.self.entity)) {
    static const FName TelegraphFill(TEXT("telegraphFill")), Oma(TEXT("oma"));
    const FName Id = CyberlaneFxRead::Name(Own->subtype);
    const FCyberlaneKitEntry* Kit = CyberlaneKitRegistry().Find(Id);
    Figure.Entity = Own->id;
    Figure.bPlainTelegraphs = Kit && Kit->Replaces.Contains(TelegraphFill);
    Figure.bOma = Id == Oma;
  }
  return Figure;
}

/** The own style under a kit that replaces the telegraph fill (game.ts:3009-3011): no pattern, 0.6 of the opacity. */
inline void MakePlain(FCyberlaneHoloStyle& Paint) {
  Paint.Look = ECyberlaneHoloLook::None;
  Paint.Opacity *= 0.6f;
}

/**
 * Whether the game times this own cast's release itself (omaTimingSync.ts:32-35, game.ts:1697-1699): OMA's casts
 * of every shape but a line and a move, the Uplink excepted. The browser also counted a Program that strikes its
 * unit directly whatever its shape; the view does not say which Programs do, so the shape alone decides here.
 */
inline bool GameTimed(const view::Frame& Frame, const FOwnFigure& Own, view::AimShape Shape, view::Text Program) {
  if (!Own.bOma || Shape == view::AimShape::Line || Shape == view::AimShape::Move || Shape == view::AimShape::None) return false;
  for (const view::ProgramSlot& Slot : Frame.self.programs) {
    if (Slot.uplink && Slot.id == Program) return false;
  }
  return true;
}

}  // namespace CyberlaneFxProgramHolo
