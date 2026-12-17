#pragma once

#include <string>

#include "base/base.h"
#include "client/world/placements.h"
#include "sim/content/data.h"

namespace cl::client {

using Team = sim::TeamName;

struct Run {
  double x;
  double y;
  double angle;
  double length;
  double radius;
  std::string name;
};
CL_FIELDS(Run, x, y, angle, length, radius, name);

struct LaneRun : Run {
  double station;
  double middle;
  Team startTeam;
};
CL_FIELDS_EXTENDS(LaneRun, Run, station, middle, startTeam);

struct StreetPlanSite {
  double x;
  double y;
  double radius;
  std::string title;
  std::string serial;
  base::Opt<Team> team = base::none;
};
CL_FIELDS(StreetPlanSite, x, y, radius, title, serial, team);

struct ApronFramePort {
  double x;
  double y;
};
CL_FIELDS(ApronFramePort, x, y);

struct ApronSpawns {
  double x;
  double y;
};
CL_FIELDS(ApronSpawns, x, y);

struct Apron {
  double x;
  double y;
  double width;
  double depth;
  Team team;
  base::Ref<ApronFramePort> framePort;
  base::Array<base::Ref<ApronSpawns>> spawns;
};
CL_FIELDS(Apron, x, y, width, depth, team, framePort, spawns);

struct StreetPlanShops {
  double x;
  double y;
  double sx;
};
CL_FIELDS(StreetPlanShops, x, y, sx);

struct StreetPlan {
  double width;
  double height;
  base::Array<base::Ref<sim::MapCover>> cover;
  base::Array<base::Ref<LaneRun>> lanes;
  base::Array<base::Ref<Run>> services;
  base::Array<base::Ref<StreetPlanSite>> sites;
  base::Array<base::Ref<StreetPlanShops>> shops;
  base::Array<base::Ref<Apron>> aprons;
};
CL_FIELDS(StreetPlan, width, height, cover, lanes, services, sites, shops, aprons);

base::Ref<StreetPlan> streetPlan(base::Ref<sim::MapData> map, base::Array<base::Ref<WorldPlacement>> placements);

/** Stationing along each lane keeps both approaches equal even on a curved street. */
Team approachAt(base::Ref<LaneRun> run, double along);

base::Opt<Team> laneEdgeAt(base::Array<base::Ref<LaneRun>> lanes, double x, double y);

}  // namespace cl::client
