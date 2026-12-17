// The rings on the road that tell an objective's side to both teams: the Relay's capture circle in its holder's colour
// (cool white while nobody holds it, dashed while it is locked) and the ring that fills in the capturing team's colour
// while the team sees a capture. Who holds the Relay, its lock and a capture seen are the view's (Frame::objectives,
// public but for the capture, which the view gives only to a team that sees it); this file owns the look.
// docs/unreal/modules/fx/shared.md, "ObjectiveRings.cpp"; the numbers are World.md 5.8's, drawn here because
// the effects' runtime has the flat pools and builds their materials from text in every copy and delivery.
// Fx.md 7.1 (`shared.objectiveRings`, once per frame). Browser reference: objectiveLayer.ts:46-67, 305-311, 478-486.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Runtime/Shapes.h"

namespace CyberlaneFxObjectiveRings {
namespace view = cl::view;
using CyberlaneFxRead::Metres;

const FName RingPool(TEXT("shared:objectiveRing"));
// The Relay's circle and its progress ring; room for a second Relay.
constexpr int32 RingCount = 4;
// Below the range circles and the markers (AimIndicator.cpp: 4 and 5): the rings lie on the road under them.
constexpr float RingOrder = 3.f;
constexpr int32 CircleTag = 1, ProgressTag = 2;

// objectiveLayer.ts:478-486: the circle from R - 0.13 to R at 0.05 m, the progress ring from R - 0.62 to R - 0.2 at
// 0.06 m; the circle's strength 0.14 closed, 0.42 open, 0.6 held, 60 dashes while locked; the progress filled at 0.9,
// the rest at 0.1.
constexpr double CircleWidth = 0.13, CircleHeight = 0.05, ProgressInset = 0.2, ProgressWidth = 0.42, ProgressHeight = 0.06;
constexpr float ClosedStrength = 0.14f, OpenStrength = 0.42f, HeldStrength = 0.6f, LockedDashes = 60.f;
constexpr float ProgressRest = 0.1f, ProgressFilled = 0.9f, LeastFill = 0.001f;

/** objectiveLayer.ts:305-307: a side's colour, 0xdcefff for nobody. */
FLinearColor SideColour(view::Team Side) {
  static const FLinearColor Nobody = CyberlaneFxRead::Hex(TEXT("dcefff"));
  return Side == view::Team::Neutral ? Nobody : CyberlaneFxRead::TeamColour(Side);
}

/** The side of a relation as the viewer's team sees it (the view names a capture by its relation). */
view::Team SideOf(view::Relation Relation, view::Team Own) {
  if (Relation == view::Relation::Neutral || Own == view::Team::Neutral) return view::Team::Neutral;
  if (Relation == view::Relation::Enemy) return Own == view::Team::A ? view::Team::B : view::Team::A;
  return Own;
}

// A square on the road from -1 to 1: its scale is the ring's outer radius.
void Flat(FCyberlaneFxShape& Shape) {
  CyberlaneFxShapes::Plane(Shape, 2.f, 2.f);
}

FCyberlaneFxMesh Ring(const view::Objective& Objective, int32 Tag, double Outer, double Inner, double Height, const FLinearColor& Colour, float Life) {
  FCyberlaneFxMesh Piece;
  Piece.Pool = RingPool;
  Piece.Tag = Tag + 8 * static_cast<int32>(Objective.entityId & 0xffff);
  Piece.Life = Life;
  Piece.At = CyberlaneFxRead::Point(Objective.pos, Height);
  Piece.Scale0 = FVector(Metres(Outer), Metres(Outer), 100.0);
  Piece.Team = Colour;
  Piece.Extra = FVector4f(static_cast<float>(Inner / Outer), 0.f, 0.f, 0.f);
  return Piece;
}

// The beat: Now only.
void SharedObjectiveRings(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat&) {
  const view::Frame& F = CyberlaneFxFrame();
  // A piece redrawn every frame lives a little longer than one frame (AimIndicator.cpp's held life).
  const float Life = static_cast<float>(FMath::Clamp(2.5 * F.delta, 0.04, 0.15));
  for (const view::Objective& Objective : F.objectives) {
    if (Objective.type != view::ObjectiveType::Relay || Objective.captureRadius <= 0.f) continue;
    const double R = Objective.captureRadius;
    const view::Team Holder = Objective.owned ? Objective.owner : view::Team::Neutral;
    const bool bLocked = Objective.lockedUntil > F.now;

    FCyberlaneFxMesh Circle = Ring(Objective, CircleTag, R, R - CircleWidth, CircleHeight, SideColour(Holder), Life);
    Circle.P1 = bLocked ? LockedDashes : 0.f;
    Circle.Extra.Z = !Objective.up ? ClosedStrength : Objective.owned ? HeldStrength : OpenStrength;
    Fx.Emit(Circle);

    if (!Objective.capturing) continue;
    const double Outer = R - ProgressInset;
    FCyberlaneFxMesh Progress = Ring(Objective, ProgressTag, Outer, Outer - ProgressWidth, ProgressHeight, SideColour(SideOf(Objective.capturingRelation, F.self.team)), Life);
    Progress.Extra.Y = FMath::Max(LeastFill, Objective.captureProgress);
    Progress.Extra.Z = ProgressRest;
    Progress.Extra.W = ProgressFilled;
    Fx.Emit(Progress);
  }
}
}  // namespace CyberlaneFxObjectiveRings

CYBERLANE_REGISTER(FxPool, SharedObjectiveRings) {
  using namespace CyberlaneFxObjectiveRings;
  Registry.Add(RingPool, {RingCount, RingOrder, false, TEXT("Shared/ObjectiveRing"), &Flat});
}

CYBERLANE_REGISTER(Ability, SharedObjectiveRings) {
  Registry.Add(TEXT("shared.objectiveRings"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxObjectiveRings::SharedObjectiveRings});
}
