// The bars' sizes per kind: see BarMetrics.h. Design: docs/unreal/modules/ui/hud.md, section WorldBars.cpp.
#include "BarMetrics.h"

namespace CyberlaneHudBars {
namespace BarMetrics {

using cl::view::Text;

struct FRow {
  Text Subtype;
  float Height;
  float Width;
};

// Thickness of every bar that is not an Operative's or a structure's.
constexpr float ThinBar = 0.11f;
constexpr float OperativeBar = 0.20f;
constexpr float OwnBar = 0.28f;
constexpr float StructureBar = 0.30f;
constexpr float OperativeHeight = 2.35f;
constexpr float OperativeWidth = 1.5f;
constexpr float OwnWidthFactor = 1.25f;
/** How much of the Chassis size the bar's width follows. */
constexpr float WidthPerSize = 0.3f;
constexpr float CloneHeight = 2.32f;

// Drones by subtype; a subtype not listed is the melee Drone.
constexpr FRow Drones[] = {{"ranged", 1.3f, 0.85f}, {"siege", 1.6f, 1.1f}, {"wrecker", 4.75f, 2.3f}, {"turret", 1.72f, 0.85f}, {"pet", 1.48f, 0.85f}};
constexpr FRow MeleeDrone = {"", 1.15f, 0.85f};
// Neutrals by subtype; a subtype not listed is drawn as the strays.
constexpr FRow Neutrals[] = {{"discs", 1.7f, 0.8f}, {"hounds", 1.75f, 0.95f}, {"vendor", 2.35f, 1.2f}, {"relay", 5.8f, 2.f}, {"wrecker", 5.75f, 2.8f}};
constexpr FRow Strays = {"", 1.1f, 0.9f};
constexpr FRow Sensor = {"", 1.95f, 0.6f};
constexpr FRow Ward = {"ward", 2.05f, 0.72f};

struct FLift {
  Text Figure;
  float Metres;
};
constexpr FLift Lifts[] = {{"hush", 0.54f}, {"afk", 0.3f}, {"opal", 0.42f}, {"volty", 0.46f}, {"sudo", 1.24f}};

// A structure's bar stands this far over its model; without the model's height (the view has none) the sheet's
// heights "without a model" hold.
struct FStructureRow {
  Text Kind;
  float Height;
  float Width;
};
constexpr FStructureRow Structures[] = {{"outer", 6.2f, 2.f}, {"middle", 6.8f, 2.f}, {"gate", 6.6f, 3.f}, {"core", 7.2f, 4.f}};

const FRow& Find(TConstArrayView<FRow> Rows, Text Subtype, const FRow& Otherwise) {
  for (const FRow& Row : Rows)
    if (Row.Subtype == Subtype) return Row;
  return Otherwise;
}

FSize Thin(const FRow& Row) {
  return {true, Row.Height, Row.Width, ThinBar, true};
}

}  // namespace BarMetrics

float ChassisSize(const cl::view::Entity& Entity) {
  return FMath::Max(1.f, Entity.radius / 0.5f);
}

float Lift(cl::view::Text Figure) {
  for (const BarMetrics::FLift& Row : BarMetrics::Lifts)
    if (Row.Figure == Figure) return Row.Metres;
  return 0.f;
}

FSize Of(const cl::view::Frame& Frame, const cl::view::Entity& Entity, bool bOwn) {
  using namespace BarMetrics;
  using cl::view::EntityKind;
  if (!Entity.bar.shown || Entity.inert) return {};
  const float Size = ChassisSize(Entity);
  const float SizedWidth = OperativeWidth * (1.f + (Size - 1.f) * WidthPerSize);
  switch (Entity.kind) {
    case EntityKind::Operative:
      return {true, OperativeHeight * Size + Lift(Entity.subtype), bOwn ? SizedWidth * OwnWidthFactor : SizedWidth, bOwn ? OwnBar : OperativeBar, true};
    case EntityKind::Drone:
      if (Entity.decoy || Entity.subtype == "clone" || Entity.subtype == "decoy") {
        const cl::view::Entity* Shown = Frame.find(Entity.sourceId);
        return {true, CloneHeight * Size + (Shown ? Lift(Shown->subtype) : 0.f), SizedWidth, ThinBar, false};
      }
      return Thin(Find(Drones, Entity.subtype, MeleeDrone));
    case EntityKind::Neutral:
      return Thin(Find(Neutrals, Entity.subtype, Strays));
    case EntityKind::Sensor:
      return Thin(Entity.subtype == Ward.Subtype ? Ward : Sensor);
    case EntityKind::Projectile:
    case EntityKind::Pickup:
      break;
  }
  return {};
}

FSize Of(const cl::view::Structure& Structure) {
  if (!Structure.bar.shown || Structure.status != cl::view::StructureStatus::Up) return {};
  for (const BarMetrics::FStructureRow& Row : BarMetrics::Structures)
    if (Row.Kind == Structure.kind) return {true, Row.Height, Row.Width, BarMetrics::StructureBar, true};
  return {};
}

bool HasMarksRow(const cl::view::Entity& Entity) {
  if (!Entity.buffs.empty()) return true;
  for (const cl::view::Status& Status : Entity.statuses)
    if (Status.kind != cl::view::StatusKind::Shield) return true;
  return false;
}

}  // namespace CyberlaneHudBars
