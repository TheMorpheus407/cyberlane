#include "base/test.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("wld.sensor resolver: spawns orbiting vision Sensors that detect hidden enemies and can be destroyed") {
  const auto s = duel(18);
  const auto sensorProg = base::make<ProgramDef>(
      {.id = "orbit",
       .name = "Orbiters",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing",
            base::JsonArray{base::JsonObject{
                {"block", "wld.sensor"}, {"count", 2}, {"vision", 12}, {"distance", 4}, {"integrity", 100}, {"speed", 12}, {"orbitSeconds", 6}}}}}});
  equip(s, A, {sensorProg});
  run(s, 3);
  const auto sensors = s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::sensor && e->team == 0 && !e->removed; });
  test::equal(sensors.length(), 2, "two orbiting sensors spawned");
  test::equal(sensors[0]->vision, 12);
  test::equal(sensors[0]->detects, true);

  // Place B inside the cover patch (40, 24) and A nearby so a sensor sees into cover.
  place(s, operative(s, A), 36, 24);
  place(s, operative(s, B), 40, 24);
  run(s, 3);
  test::equal(seenByTeam(operative(s, B), 0), true, "sensor sees enemy inside cover");

  // Unequipping removes the sensors immediately.
  equip(s, A, {});
  run(s, 1);
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::sensor && !e->removed; }).length(), 0);
}

CL_TEST("wld.sensor price: grows with count, vision radius, orbit distance and Sensor Integrity") {
  const auto mk = [&](base::Record<double> p) {
    const base::JsonObject sensor{{"block", "wld.sensor"}, {"count", 1},  {"vision", 8},      {"distance", 3},
                                  {"integrity", 100},      {"speed", 10}, {"orbitSeconds", 6}};
    for (const auto& [key, value] : p.entries()) sensor.set(key, value);
    return base::JsonObject{{"id", "s"}, {"root", base::JsonObject{{"block", "act.passive"}, {"standing", base::JsonArray{sensor}}}}};
  };
  const double base_ = total({mk({})});
  test::ok(base_ > 100, base::cat("base sensor costs > 100 CR (got ", base_, ")"));
  test::ok(total({mk({{"count", 3}})}) > base_, "more sensors cost more");
  test::ok(total({mk({{"vision", 16}})}) > base_, "wider vision costs more");
  test::ok(total({mk({{"distance", 8}})}) > base_, "wider orbit costs more");
  test::ok(total({mk({{"integrity", 300}})}) > base_, "tougher sensors cost more");
}

}  // namespace cl::sim
