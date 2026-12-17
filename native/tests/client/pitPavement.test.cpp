#include "base/host.h"
#include "base/inexact.h"
#include "base/test.h"
#include "client/world/fields.h"
#include "client/world/placements.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

static base::Json district() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("maps/district.json"));
  return value;
}

static base::Json kitTable() {
  static thread_local const auto value = base::readJsonFile(base::repoPath("art/world/world_table.json"));
  return value;
}

CL_TEST("every two-centimetre sample of the walkable pit lip has a matching drawn paving tile") {
  const auto map = base::castJson<base::Ref<sim::MapData>>(district());
  const base::Record<base::Ref<KitDims>> kit;
  for (const auto& [key, value] : kitTable().asObject().entries()) {
    if (key != "_doc") kit.set(key, base::castJson<base::Ref<KitDims>>(value));
  }
  const auto plan = planWorld(map, base::make<PlanOptions>({.kit = kit}));
  const auto quantise = [&](base::Ref<Field> f) {
    return fieldFromBytes(fieldBytes(f), f);
  };
  const auto walk = quantise(plan->walk);
  const base::Record<base::Ref<Field>, FloorKind> kinds;
  for (const auto& kind : FLOOR_KINDS()) kinds.set(kind, quantise(plan->kinds[kind]));
  const auto tileKey = [&](double x, double y, FloorKind kind) {
    return base::cat(base::floor(x / 4), "/", base::floor(y / 4), "/", base::str(kind));
  };
  const auto drawn = base::Set<std::string>::from(plan->placements.flatMap([&](base::Ref<WorldPlacement> p) {
    return p->layer == Layer::floor && p->floor.has() ? base::Array<std::string>{tileKey(p->x, p->y, *p->floor)} : base::Array<std::string>{};
  }));
  for (const auto& pit : map->walkable) {
    if (CL_GET(pit, tag) != "pit" || !pit.is<sim::DiscShape>()) continue;
    const auto pitDisc = pit.as<sim::DiscShape>();
    const double spacing = .02, limit = base::ceil((pitDisc->r + .6) / spacing);
    double inSeam = 0;
    for (double i = -limit; i <= limit; i++) {
      for (double j = -limit; j <= limit; j++) {
        const double u = i * spacing, v = j * spacing;
        if (base::abs(base::inexact::hypot(u, v) - pitDisc->r) > .6) continue;
        const double x = pitDisc->x + u, y = pitDisc->y + v;
        const double d = sampleField(walk, x, y);
        if (d >= 0) continue;
        if (FLOOR_KINDS().every([&](FloorKind k) { return sampleField(kinds[k], x, y) >= 0; })) inSeam++;
        const auto owner = floorMaterialAt(d, kinds, x, y);
        test::ok(owner.has() && drawn.has(tileKey(x, y, *owner)), base::cat("missing paving at ", x, ",", y));
      }
    }
    test::ok(inSeam > 0, "exercise the junction between independently filtered stock masks");
  }
}

}  // namespace cl::client
