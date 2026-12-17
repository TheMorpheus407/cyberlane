#pragma once

#include <string>

#include "base/base.h"
#include "client/game/objectives.h"
#include "sim/content/data.h"
#include "sim/view/types.h"

namespace cl::client {

struct MapPoint {
  double x;
  double y;
};
CL_FIELDS(MapPoint, x, y);

struct MapPing : MapPoint {
  base::Null<sim::TeamName> team;
  double at;
};
CL_FIELDS_EXTENDS(MapPing, MapPoint, team, at);

struct MinimapModelResultStructures {
  double x;
  double y;
  sim::TeamName team;
  sim::StructureViewStatus status;
  std::string kind;
};
CL_FIELDS(MinimapModelResultStructures, x, y, team, status, kind);

struct MinimapModelResultPlacesRelay : MinimapMarkRelay {
  base::Null<std::string> timer;
};
CL_FIELDS_EXTENDS(MinimapModelResultPlacesRelay, MinimapMarkRelay, timer);
CL_TAG(MinimapModelResultPlacesRelay, kind);

struct MinimapModelResultPlacesWrecker : MinimapMarkWrecker {
  base::Null<std::string> timer;
};
CL_FIELDS_EXTENDS(MinimapModelResultPlacesWrecker, MinimapMarkWrecker, timer);
CL_TAG(MinimapModelResultPlacesWrecker, kind);

using MinimapModelResultPlaces = base::Union<MinimapModelResultPlacesRelay, MinimapModelResultPlacesWrecker>;

struct MinimapModelResultDrones {
  double x;
  double y;
  sim::ViewTeam team;
};
CL_FIELDS(MinimapModelResultDrones, x, y, team);

struct MinimapModelResultOperatives {
  double x;
  double y;
  sim::ViewTeam team;
};
CL_FIELDS(MinimapModelResultOperatives, x, y, team);

struct MinimapModelResultSelf : MapPoint {
  sim::TeamName team;
};
CL_FIELDS_EXTENDS(MinimapModelResultSelf, MapPoint, team);

struct MinimapModelResultRings : MapPing {
  double radius;
  double alpha;
};
CL_FIELDS_EXTENDS(MinimapModelResultRings, MapPing, radius, alpha);

struct MinimapModelResult {
  base::Array<base::Ref<MinimapModelResultStructures>> structures;
  base::Array<MinimapModelResultPlaces> places;
  base::Array<base::Union<MinimapMarkPickup, MinimapMarkMech>> things;
  base::Array<base::Ref<MinimapModelResultDrones>> drones;
  base::Array<base::Ref<MinimapModelResultOperatives>> operatives;
  base::Null<base::Ref<MinimapModelResultSelf>> self;
  base::Array<base::Ref<MapPoint>> footprint;
  base::Array<base::Ref<MapPing>> activePings;
  base::Array<base::Ref<MinimapModelResultRings>> rings;
};
CL_FIELDS(MinimapModelResult, structures, places, things, drones, operatives, self, footprint, activePings, rings);

base::Ref<MinimapModelResult> minimapModel(base::Ref<sim::PlayerView> view, base::Null<base::Ref<MapPoint>> position,
                                           base::Array<base::Ref<MapPoint>> footprint, base::Array<MinimapMark> marks,
                                           base::Array<base::Ref<MapPing>> pings, double now);

using MinimapModel = MinimapModelResult;

}  // namespace cl::client
