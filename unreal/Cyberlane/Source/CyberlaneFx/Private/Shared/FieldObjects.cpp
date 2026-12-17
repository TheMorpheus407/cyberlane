// The solid things a Program leaves on the road: summons (turret, pet, clone, decoy), the ward, and the ground objects
// of view::Zone (trap, brush, pickup, smoke, wall pillar, portal). docs/unreal/modules/fx/shared.md, "FieldObjects.cpp";
// Fx.md 7.1 (`shared.fieldObjects`, once per frame). The flat rings under them are ProgramFx's and WallMarks'.
// Browser reference: field/fieldKit.ts:57-466, world/programs/fieldKit.ts:12-125, world/programs/coat.ts:5-107,
// programFx.ts:257-277.
//
// What this file draws today: the portal's well, the one piece of these objects that is no delivered model and no
// delivered picture (a flat disc with a spiral computed per pixel).
//
// What it does not draw, and why. Every other piece is a delivered model or picture that no build script imports
// (Build/import_figures.py and import_world.py with their catalogues know none of them), and their coats are
// materials no build script makes:
//   turret, pet, ward, trap, brush, pickup   art/models/field/programs/<kind>.glb with its base and LED textures,
//                                            the field coat (field/material.ts) and the ink outline (field/ink.ts)
//   wall pillar, the portal's frame          meshes `pillar` and `portal` of art/world/gen/programs/field-kit.glb with
//                                            their vertex colours, art/world/gen/programs/armour.webp, the coat of coat.ts
//   smoke                                    art/world/gen/programs/smoke.webp: the vapour's shape is that picture, and a
//                                            pool's shader can sample the shared flow noise only (Fx.md 5.3)
//   clone, decoy                             the caster's figure with a hologram patch: a body, so Figures' (Figures.md,
//                                            `Look/Decoy.cpp`); their stand-in models clone.glb and decoy.glb are not
//                                            imported either
// Nothing stands in for them here: no engine shape, no noise in place of a picture. With them the deploy curves,
// the ward's hover, the turret's tracking, recoil and muzzle and the pet's clips are not written, since each of them
// poses a model that is not there.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"

namespace CyberlaneFxFieldObjects {
namespace view = cl::view;
using CyberlaneFxRead::Metres;

const FName WellPool(TEXT("shared:portalWell"));
// A portal Program leaves a pair; ten Operatives.
constexpr int32 WellCount = 24;
// A thing of the road: under the holograms (Runtime/DrawOrder.h), so that a telegraph or an aim shape that crosses a
// portal stays readable on it.
constexpr float WellOrder = 5.9f;
// The well as the mesh `portal` of field-kit.glb has it (the vertices of alpha 0.55): a puck of 32 sides, 0.833 m
// from the model's axis, its upper face 0.073 m above the model's foot.
constexpr float WellRadiusMetres = 0.833f;
constexpr double WellTopMetres = 0.073;
constexpr int32 WellSides = 32;
// world/programs/fieldKit.ts:99: every ground object of the legacy kit stands 0.018 m over the road.
constexpr double FootMetres = 0.018;
// The well is held: asked for again every frame under its zone's tag, and gone this long after the zone's last frame
// (the browser dropped it in the same frame; this is the shortest life a pool gives).
constexpr float HeldSeconds = 0.04f;

// The unit shape is the model's own well in metres, flat in the ground plane, so that the shader's distance from the
// axis is the model's (the spiral does not grow with the zone, coat.ts:79-83).
void Well(FCyberlaneFxShape& Shape) {
  Shape.Positions.Add(FVector3f::ZeroVector);
  Shape.UVs.Add(FVector2f(0.5f, 0.5f));
  for (int32 Side = 0; Side < WellSides; ++Side) {
    const float Angle = UE_TWO_PI * static_cast<float>(Side) / static_cast<float>(WellSides);
    const FVector2f Rim(FMath::Cos(Angle), FMath::Sin(Angle));
    Shape.Positions.Add(FVector3f(Rim.X * WellRadiusMetres, Rim.Y * WellRadiusMetres, 0.f));
    Shape.UVs.Add(FVector2f(0.5f, 0.5f) + Rim * 0.5f);
  }
  for (int32 Side = 0; Side < WellSides; ++Side) Shape.Triangles.Append({0, 1 + Side, 1 + (Side + 1) % WellSides});
}

void DrawPortalWell(FCyberlaneFxRuntime& Fx, const view::Frame& Frame, const view::Zone& Zone) {
  // programFx.ts:263-269: a zone that follows a seen source is drawn where the source is drawn.
  const view::Entity* Source = Zone.follows ? Frame.find(Zone.sourceId) : nullptr;
  // objects.ts:22: the model's scale is (r, 1, r) with r at least 0.01.
  const double Radius = FMath::Max(0.01, static_cast<double>(Zone.radius));
  FCyberlaneFxMesh Disc;
  Disc.Pool = WellPool;
  Disc.Tag = Zone.id + 1;
  Disc.Life = HeldSeconds;
  Disc.At = CyberlaneFxRead::Point(Source ? Source->pos : Zone.pos, FootMetres + WellTopMetres);
  Disc.Scale0 = FVector(Metres(Radius), Metres(Radius), Metres(1.0));
  Disc.Team = CyberlaneFxRead::TeamColour(Zone.team);
  Fx.Emit(Disc);
}

void SharedFieldObjects(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat&) {
  const view::Frame& Frame = CyberlaneFxFrame();
  for (const view::Zone& Zone : Frame.zones) {
    if (Zone.kind == view::ZoneKind::Portal) DrawPortalWell(Fx, Frame, Zone);
  }
}
}  // namespace CyberlaneFxFieldObjects

CYBERLANE_REGISTER(FxPool, SharedFieldObjects) {
  using namespace CyberlaneFxFieldObjects;
  Registry.Add(WellPool, {WellCount, WellOrder, false, TEXT("Shared/PortalWell"), &Well});
}

CYBERLANE_REGISTER(Ability, SharedFieldObjects) {
  using namespace CyberlaneFxFieldObjects;
  Registry.Add(TEXT("shared.fieldObjects"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedFieldObjects});
}
