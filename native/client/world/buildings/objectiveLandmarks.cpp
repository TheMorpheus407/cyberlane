#include "client/world/buildings/objectiveLandmarks.h"

#include "base/inexact.h"

namespace cl::client {

namespace {
CL_ENUM_DECLARED(Machine);
}

static base::Record<Machine> equipment();
static base::Record<base::Array<base::Ref<Lens>>> lamps();

base::Record<base::Array<double>> objectiveLandmarkDimensions() {
  static thread_local const base::Record<base::Array<double>> value = {
      {"wash-line", {3.718, 2.6, 2.621}},    {"salvage-winch", {3.503, 2.441, 3.3}},  {"vendor-bank", {2.601, 2.1, 1.993}},
      {"charging-rack", {3.126, 2.4, 2.23}}, {"demolition-jib", {5.5, 2.435, 3.602}}, {"relay-array", {2.572, 2.407, 4.4}},
  };
  return value;
}

namespace {
CL_ENUM_NAMED(Machine, (wash_line, "wash-line"), (salvage_winch, "salvage-winch"), (vendor_bank, "vendor-bank"), (charging_rack, "charging-rack"),
              (demolition_jib, "demolition-jib"), (relay_array, "relay-array"));
}

static base::Record<Machine> equipment() {
  static thread_local const base::Record<Machine> value = {
      {"discs", Machine::wash_line},
      {"hounds", Machine::salvage_winch},
      {"vendor", Machine::vendor_bank},
      {"strays", Machine::charging_rack},
  };
  return value;
}

// The installed lens mesh provides the surveyed lens centre and facing at each station.
static base::Record<base::Array<base::Ref<Lens>>> lamps() {
  static thread_local const base::Record<base::Array<base::Ref<Lens>>> value = {
      {"charging-rack",
       {
           base::make<Lens>({.x = -0.844, .y = 1.2265, .z = 0.5724, .width = 0.24, .height = 0.085, .rgb = {1, 0.65, 0.29}, .power = 0.88}),
           base::make<Lens>({.x = 0.0938, .y = 1.2265, .z = 0.5725, .width = 0.24, .height = 0.085, .rgb = {1, 0.65, 0.29}, .power = 0.88}),
           base::make<Lens>({.x = 0.9378, .y = 1.2265, .z = 0.5633, .width = 0.24, .height = 0.085, .rgb = {1, 0.65, 0.29}, .power = 0.88}),
       }},
      {"demolition-jib",
       {
           base::make<Lens>({.x = 0.275, .y = 1.4408, .z = 0.8267, .width = 0.38, .height = 0.14, .rgb = {1, 0.68, 0.38}, .power = 0.88}),
       }},
      {"relay-array",
       {
           base::make<Lens>({.x = 0.3086, .y = 1.496, .z = 0.7107, .width = 0.39, .height = 0.13, .rgb = {0.69, 0.84, 1}, .power = 0.88}),
       }},
      {"salvage-winch",
       {
           base::make<Lens>({.x = 1.191, .y = 2.409, .z = 0.2117, .width = 0.3, .height = 0.12, .rgb = {1, 0.57, 0.23}, .power = 0.88}),
       }},
      {"vendor-bank",
       {
           base::make<Lens>({.x = -0.6502, .y = 1.435, .z = 0.9628, .width = 0.29, .height = 0.105, .rgb = {0.4, 0.79, 1}, .power = 0.88}),
           base::make<Lens>({.x = 0.1821, .y = 1.435, .z = 0.9287, .width = 0.29, .height = 0.105, .rgb = {0.4, 0.79, 1}, .power = 0.88}),
           base::make<Lens>({.x = 0.7023, .y = 1.435, .z = 0.8956, .width = 0.29, .height = 0.105, .rgb = {0.4, 0.79, 1}, .power = 0.88}),
       }},
      {"wash-line",
       {
           base::make<Lens>({.x = 0.2231, .y = 2.2541, .z = 1.0791, .width = 0.72, .height = 0.16, .rgb = {1, 0.77, 0.46}, .power = 0.88}),
       }},
  };
  return value;
}

base::Array<base::Ref<Lens>> objectiveLampSockets(std::string kind) {
  const auto sockets = lamps().get(kind);
  return sockets.has() ? *sockets : base::Array<base::Ref<Lens>>{};
}

namespace {
struct ObjectiveLandmarkPlacesStation {
  double x;
  double y;
  base::Opt<Machine> machine;
  bool broad;
};
CL_FIELDS(ObjectiveLandmarkPlacesStation, x, y, machine, broad);
}  // namespace

void objectiveLandmarkPlaces(base::Ref<sim::MapData> map, PlaceOnPlot add) {
  const auto stations =
      map->camps
          .map([&](base::Ref<sim::MapCamp> c) {
            return base::make<ObjectiveLandmarkPlacesStation>({.x = c->x, .y = c->y, .machine = equipment().get(c->type), .broad = false});
          })
          .concat(map->objectives.map([&](base::Ref<sim::MapObjective> o) {
            return base::make<ObjectiveLandmarkPlacesStation>(
                {.x = o->x, .y = o->y, .machine = o->type == "relay" ? Machine::relay_array : Machine::demolition_jib, .broad = true});
          }));
  for (const auto& s : stations) {
    const double ahead = s->x <= map->width / 2 ? -1 : 1;
    const base::Array<double> offsets = {0, .52, -.52, 1.05, -1.05, 1.57, -1.57, 2.15, -2.15, base::inexact::PI};
    const double depth = objectiveLandmarkDimensions()[base::str(*s->machine)][1];
    const double inner = (s->broad ? 7.4 : 5.6) + depth / 2;
    for (const auto& radius : base::Array<double>{inner, inner + 1.5, inner + 3, inner + 4.5}) {
      if (offsets.some([&](double a) {
            const double yaw = a * ahead;
            return add(base::make<Site>({.x = s->x - base::inexact::sin(yaw) * radius, .y = s->y - base::inexact::cos(yaw) * radius, .yaw = yaw}),
                       *base::enumFrom<BuildingKind>(base::str(*s->machine)), .8, 1);
          }))
        break;
    }
  }
}

}  // namespace cl::client
