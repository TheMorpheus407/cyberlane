// The fog of war as drawn: which ground the own team sees, on a 1 m field. It is computed from the own team's
// units in the latest view (radius and line of sight over walls, cover seen only from inside, like the core's
// vision), so it shows the area, never units: those come only from the view. The field fades towards each new
// result so that its edge moves smoothly.
//
// Two sources of M5 follow the core's rule in systems/vision.ts: an own source with `detects` (a Sensor of ESCORT)
// sees into every cover patch (the target's patch counts as its own), and while the own team holds the Relay its
// area (the map's walkable shapes with the Relay's vision tags) is seen without a line of sight, except inside cover
// patches. Tested against the core in test/objectivesFog.test.ts.
#pragma once

#include <string>

#include "base/base.h"
#include "client/game/nav.h"
#include "sim/content/data.h"
#include "sim/view/types.h"

namespace cl::client {

using WalkShape = sim::WalkShape;

/** The core's shape test of the Relay's area (systems/objectives.ts, inShape): a disc or a capsule. */
bool inWalkShape(WalkShape s, double x, double y);

/** The Relay's area on a map: its walkable shapes with one of the vision tags (none while the Relay is off). */
base::Array<WalkShape> relayArea(base::Ref<sim::MapData> map, base::Opt<base::Array<std::string>> visionTags = base::none, bool on = true);

class FogField {
 public:
  const double cols;
  const double rows;
  /** 0 = unseen, 1 = seen; what the texture shows, eased towards `target`. */
  const base::Float32Array value;
  /** Texture bytes, 0..255. */
  const base::Uint8Array bytes;

 private:
  const base::Uint8Array target;
  const base::Uint32Array fading;
  double fadingCount = 0;
  bool newTarget = true;
  const base::Int16Array cellCover;
  const base::Uint8Array cellOpen;
  /** 1 where the Relay shows its holder the ground: its area, outside cover. */
  const base::Uint8Array cellRelay;
  const base::Ref<Nav> nav;

 public:
  /** Whether the last result included the Relay's area (the own team held it). */
  bool relayOpen = false;
  /** Number of vision sources in the last view (diagnostics). */
  double sources = 0;
  /** Set when the bytes changed since the texture was last uploaded. */
  bool dirty = true;
  /** Monotonic revision incremented whenever any cell byte changes. */
  double version = 0;

  FogField(base::Ref<Nav> nav, double width, double height, base::Array<WalkShape> relayShapes = base::Array<WalkShape>{});

  /**
   * Recomputes what the own team sees from the vision sources in `view`: every own unit and structure with a
   * vision radius (the view carries them since the M2/M3 merge), judged by the core's own rule (`sourceSees`), so
   * the field matches the core's vision at every cell centre up to the 0.01 m rounding of positions.
   */
  void compute(base::Ref<sim::PlayerView> view);

  /** Eases the drawn field towards the latest result. `first` jumps straight there. */
  void ease(double seconds, bool first = false);

  /** Visibility (0..1) of the ground at a point, for dimming structures in fog. */
  double at(double x, double y);
};

}  // namespace cl::client
