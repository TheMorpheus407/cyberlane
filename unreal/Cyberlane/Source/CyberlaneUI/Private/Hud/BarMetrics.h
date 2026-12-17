// Where the bar over a unit or a structure stands and how large it is, in metres: the table "Sizes per kind" of
// docs/unreal/modules/ui/hud.md, section WorldBars.cpp. WorldBars draws by it; NameTags, StatusRows and CombatNumbers
// stand their marks against the same heights. Browser reference: game/units.ts:86-99, 876-878, 1115-1132.
#pragma once

#include "CoreMinimal.h"
#include "client/view/frame.h"

namespace CyberlaneHudBars {

/** One bar's place and size. */
struct FSize {
  /** False: this thing has no bar (a pickup, a projectile, an inert unit, a structure that is not up). */
  bool bShown = false;
  /** Metres above the ground of the bar's centre. */
  float Height = 0.f;
  /** The inner bar in metres; the frame adds FrameMetres on every side. */
  float Width = 0.f;
  float Thickness = 0.f;
  /** A clone or decoy shows no segments. */
  bool bSegments = true;
};

/** What the frame adds around the inner bar on every side, in metres. */
inline constexpr float FrameMetres = 0.045f;

/** The Chassis size of an Operative: max(1, radius / 0.5). */
float ChassisSize(const cl::view::Entity& Entity);
/** A figure's bar lift in metres (the Figures module's table as the sheet lists it); 0 for any other figure. */
float Lift(cl::view::Text Figure);
/** The bar of a unit; bOwn for the viewer's own Operative. The frame resolves the figure a clone or decoy shows. */
FSize Of(const cl::view::Frame& Frame, const cl::view::Entity& Entity, bool bOwn);
/** The bar of a structure. */
FSize Of(const cl::view::Structure& Structure);
/** "A row of marks" stands between bar and name: a camp buff, or any status other than a shield. */
bool HasMarksRow(const cl::view::Entity& Entity);

}  // namespace CyberlaneHudBars
