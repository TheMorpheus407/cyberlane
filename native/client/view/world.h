// The map as it is built: everything the layout rules place for one map, computed once when the map is known
// (Frame::world, replaced only when the map changes). The rules that decide it are the client's logic
// (native/client/world, translated file by file from packages/client/src/game/worldPlan.ts and world/*.ts and
// checked against the placements the TypeScript game computes); a drawing side instantiates what is listed here
// and decides no position, size or colour of the world itself.
#pragma once

#include "client/view/types.h"

namespace cl::view {

/** How a model is fitted to its place (world/groundAudit/inventory.ts, Install). */
enum class Install : std::uint8_t {
  Origin,  // the model's origin at `pos`/`height`, scaled per axis by `scale`
  Box,     // the bottom centre of the model's bounds at `pos`/`height`, one scale that fits it into `box`
  Fill,    // the model's bounds stretched per axis to `box`
};

/** One placed model. */
struct Placed {
  /** Path of the delivered file below art/, without tier and extension where tiers exist ("world/gen/buildings/bao"). */
  Text model;
  /** wall, edge, floor, roof, camp, base, street, building, lower, furniture, lantern, guide, mount, foundation. */
  Text family;
  Vec2 pos;
  float height = 0.f;  // metres above the walkable floor (the deck is 0.895, the lower city negative)
  float yaw = 0.f;     // radians about the up axis; the model's front points to map (sin yaw, cos yaw)
  Install install = Install::Origin;
  float scale[3] = {1.f, 1.f, 1.f};  // Origin: x, up, z
  float box[3] = {0.f, 0.f, 0.f};    // Box, Fill: width, depth, height in metres
  /** Stands in the way of units (the rules know it too); false for what is only looked at. */
  bool solid = false;
  /** Emissive strength of its self-lit parts relative to the delivered material (1 = as delivered). */
  float glow = 1.f;
  /** Fades when a unit stands behind it as seen from the camera (foreground roofs and storefronts). */
  bool cutsAway = false;
};

enum class LampKind : std::uint8_t { Lantern, Neon, Bollard, RailLens, Sign, ShopFront, Structure };

/** A light the world's rules place: where a lamp model stands, a sign glows, a shop front spills onto the street. */
struct Lamp {
  LampKind kind = LampKind::Lantern;
  Vec2 pos;
  float height = 0.f;
  std::uint32_t rgb = 0xffffff;
  /** The cone it stands for on the ground: height of the source, radius of its pool, relative power (0..1). */
  float coneHeight = 0.f;
  float coneRadius = 0.f;
  float power = 0.f;
};

enum class MarkKind : std::uint8_t {
  ShoulderLine,
  CentreDash,
  Chevron,
  Hazard,
  Text,
  ExchangeMark,
  CoreRing,
  CoreDash,
  SpawnBerth,
  Hex,
  CampPad,
  CourtSurface,
  Grate,
  Manhole,
};

/** A marking on the ground (enamelPlan.ts, nodeHalo.ts, the Core ring of kitShader.ts, accessPlan.ts). */
struct Mark {
  MarkKind kind = MarkKind::ShoulderLine;
  Vec2 pos;
  float yaw = 0.f;
  float length = 0.f;  // along its direction, or the outer radius for rings and hexes
  float width = 0.f;   // across, or the inner radius
  float opacity = 1.f;
  /** Text: the letters, and `size` their height in metres. */
  Text text;
  float size = 0.f;
  /** A marking that carries a team's colour (Core dashes, hexes of Nodes and Gates). */
  bool teamed = false;
  Team team = Team::Neutral;
  /** Polylines (the shoulder line): the points; empty for single marks. */
  List<Vec2> line;
};

/** One plant of a brush bed (plates/brushPlan.ts). */
struct Crown {
  Text model;  // world/gen/planting/<species>-<form>
  Vec2 pos;
  float yaw = 0.f;
  float radius = 0.f;
  float height = 0.f;
};

struct BrushBed {
  /** The cover rectangle of the map: centre, size, yaw. */
  Vec2 pos;
  float width = 0.f;
  float depth = 0.f;
  float yaw = 0.f;
  List<Crown> crowns;
};

/** A place steam rises from (atmosphere/steam.ts). */
struct Vent {
  Vec2 pos;
  float spread = 0.5f;
  bool warm = false;
};

/** A closed outline of the walkable ground, walkable side on the right of the direction of travel (contours.ts). */
struct Outline {
  List<Vec2> points;
};

enum class FloorKind : std::uint8_t { Lane, Alley, Trench, Base };

/** One lane's centreline waypoints on the map (content/maps/<id>.json), for the minimap. */
struct LanePath {
  List<Vec2> waypoints;
};

/** One team's base on the map (content/maps/<id>.json), for the minimap: the plaza and the home area inside it. */
struct BaseArea {
  Team team = Team::A;
  /** The plaza's disc. */
  Vec2 pos;
  float radius = 0.f;
  /** The home area: where the team's Operatives heal fast, shop and arm the sortie (the plaza itself on a map without one). */
  Vec2 home;
  float homeRadius = 0.f;
};

struct World {
  Text map;
  float width = 0.f;
  float height = 0.f;
  /** Counts up when a new map was laid out. */
  std::uint32_t revision = 0;

  // The ground. Walkable floor is at height 0, the tops of the blocks between at `deck`.
  float deck = 0.895f;
  /** The rules' grid: `open[row * cols + col]` is 1 where units walk; cells of `cell` metres. */
  int cols = 0;
  int rows = 0;
  float cell = 0.5f;
  List<std::uint8_t> open;
  /** Floor kind per cell of the same grid (meaningful where open). */
  List<FloorKind> floor;
  List<Outline> outlines;

  List<Placed> placed;
  List<Lamp> lamps;
  List<Mark> marks;
  List<BrushBed> brush;
  List<Vent> vents;

  /** Display name of the map (content/maps/<id>.json, e.g. "District"). */
  Text name;
  List<LanePath> lanes;
  List<BaseArea> bases;
};

}  // namespace cl::view
