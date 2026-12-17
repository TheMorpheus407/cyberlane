#include "client/world/yardSurfacePlan.h"

namespace cl::client {

static base::Record<base::Ref<ServiceCourtResult>> courts();

static base::Record<base::Ref<ServiceCourtResult>> courts() {
  static thread_local const base::Record<base::Ref<ServiceCourtResult>> value = {
      {"discs", base::make<ServiceCourtResult>({.tile = 0, .title = "SPOTLESS"})},
      {"hounds", base::make<ServiceCourtResult>({.tile = 1, .title = "SALVAGE YARD"})},
      {"vendor", base::make<ServiceCourtResult>({.tile = 2, .title = "OVERVOLT"})},
      {"strays", base::make<ServiceCourtResult>({.tile = 3, .title = "CHARGING DEPOT"})},
      {"wrecker", base::make<ServiceCourtResult>({.tile = 4, .title = "WRECKER"})},
      {"relay", base::make<ServiceCourtResult>({.tile = 5, .title = "RELAY"})},
      {"loadTest", base::make<ServiceCourtResult>({.tile = 6, .title = "PROVING YARD"})},
      {"returns", base::make<ServiceCourtResult>({.tile = 7, .title = "RETURNS BAY"})},
  };
  return value;
}

base::Opt<base::Ref<ServiceCourtResult>> serviceCourt(base::Ref<ServiceCourtSite> site) {
  if (site->type == "strays") {
    if (base::endsWith(site->id, ".2")) return courts()["loadTest"];
    if (base::endsWith(site->id, ".3")) return courts()["returns"];
  }
  return courts().has(site->type) ? courts().get(site->type) : base::none;
}

base::Null<base::Ref<YardSurfacePlanResult>> yardSurfacePlan(base::Ref<sim::MapData> map) {
  const base::Uint8Array lookup(map->width * map->height);
  const base::Array<base::Ref<YardSurfacePlanResultRegions>> regions;
  for (const auto& site : map->camps
                              .map([&](base::Ref<sim::MapCamp> site) {
                                return base::make<sim::MapObjective>({.id = site->id, .type = site->type, .x = site->x, .y = site->y});
                              })
                              .concat(map->objectives)) {
    const auto court = serviceCourt(base::make<ServiceCourtSite>({.type = site->type, .id = site->id}));
    if (!court) continue;
    const double radius = site->type == "wrecker" ? 6.7 : site->type == "relay" ? 4.8 : 4.36;
    const double id = regions.push(base::make<YardSurfacePlanResultRegions>({.x = site->x, .z = site->y, .radius = radius, .stock = court->tile}));
    const double left = base::max(0, base::floor(site->x - radius));
    const double right = base::min(map->width, base::ceil(site->x + radius));
    for (double z = base::max(0, base::floor(site->y - radius)); z < base::min(map->height, base::ceil(site->y + radius)); z++) {
      lookup.fill(id, z * map->width + left, z * map->width + right);
    }
  }
  return base::truthy(regions.length())
             ? base::Null<base::Ref<YardSurfacePlanResult>>(base::make<YardSurfacePlanResult>({.lookup = lookup, .regions = regions}))
             : base::none;
}

/** The mounting shoe under the Relay and the Wrecker, kept below a step: when the objective spawns its body sits on the same axis. */
base::Array<base::Ref<ObjectiveMountsResult>> objectiveMounts(base::Ref<ObjectiveMountsMap> map) {
  return map->objectives.flatMap([&](base::Ref<sim::MapObjective> o) -> base::Array<base::Ref<ObjectiveMountsResult>> {
    if (o->type != "wrecker" && o->type != "relay") return {};
    const double width = o->type == "relay" ? 2.48 : 3.45;
    return {base::make<ObjectiveMountsResult>({.kind = o->type == "relay" ? "relay-foot" : "slew-bearing",
                                               .x = o->x,
                                               .y = o->y,
                                               .bottom = .006,
                                               .yaw = 0,
                                               .width = width,
                                               .depth = width,
                                               .height = o->type == "relay" ? .16 : .14})};
  });
}

}  // namespace cl::client
