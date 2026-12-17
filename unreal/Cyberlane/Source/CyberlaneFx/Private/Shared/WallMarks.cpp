// What a wall or enclosure segment means for the viewer, as rings under its pillar. The pillar looks the same in
// every state; the marks say what cannot be told from it: "I can walk through this" and "this stops my shots".
// docs/unreal/modules/fx/shared.md, "WallMarks.cpp"; Fx.md 7.1 (`shared.wallMarks`, once per frame).
// Browser reference: wallMarks.ts:1-39, used at programFx.ts:275, 292.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Runtime/Holograms.h"
#include "Shared/ProgramHolo.h"

namespace CyberlaneFxWallMarks {
namespace view = cl::view;
namespace Holo = CyberlaneFxProgramHolo;

// Whether a side of a zone of `Owner` stops something of the viewer's team.
bool StopsViewer(view::Stops Side, view::Team Owner, view::Team Viewer) {
  return Side == view::Stops::All || (Side == view::Stops::Enemy && Owner != Viewer);
}

// The beat: Now only. Both marks can show at once; a wall that stops the viewer's movement and not their shots
// shows neither.
void SharedWallMarks(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat&) {
  // The colour of projectile barriers, so that everything that stops shots reads alike.
  static const FLinearColor ShotStop = CyberlaneFxRead::Hex(TEXT("38bdf8"));
  const view::Frame& F = CyberlaneFxFrame();
  FCyberlaneFxHolograms& Holograms = CyberlaneFxHolograms(Fx);
  for (const view::Zone& Wall : F.zones) {
    if (Wall.kind != view::ZoneKind::Wall) continue;
    // The zone's centre as ProgramFx.cpp takes it: with its source while it follows one that is seen.
    const view::Entity* Source = Wall.follows ? F.find(Wall.sourceId) : nullptr;
    const view::Vec2 Centre = Source ? Source->pos : Wall.pos;
    const double Radius = Wall.radius;
    if (!StopsViewer(Wall.stopsMove, Wall.team, F.self.team)) {
      // Passable for the viewer: a pale open ring in the owner's colour.
      Holograms.Draw(Holo::Ring(Centre, FMath::Max(0.05, Radius - 0.1), Radius),
                     Holo::Style(CyberlaneFxRead::TeamColour(Wall.team), ECyberlaneHoloLook::None, 0.36f));
    }
    if (StopsViewer(Wall.stopsShots, Wall.team, F.self.team)) {
      Holograms.Draw(Holo::Ring(Centre, Radius, Radius + 0.14), Holo::Style(ShotStop, ECyberlaneHoloLook::Tech, 0.88f));
    }
  }
}
}  // namespace CyberlaneFxWallMarks

CYBERLANE_REGISTER(Ability, SharedWallMarks) {
  Registry.Add(TEXT("shared.wallMarks"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxWallMarks::SharedWallMarks});
}
