// Every object the world view places on a map (worldView.ts), with the model it installs and how it installs it: the
// same plan and street dressing (streetDressing.ts), the same filters, and the transform each installer applies.
#include "client/world/layout.h"

#include <tuple>

#include "client/world/buildings/bankPlan.h"
#include "client/world/buildings/layout.h"
#include "client/world/buildings/lodFiles.h"
#include "client/world/drawnGround.h"
#include "client/world/exchangeGuides.h"
#include "client/world/filteredStock.h"
#include "client/world/kitDelivery.h"
#include "client/world/overlook.h"
#include "client/world/placements.h"
#include "client/world/streetDressing.h"
#include "client/world/structureFootprint.h"
#include "client/world/worldPlan.h"
#include "client/world/yardSurfacePlan.h"
#include "sim/content/data.h"

namespace cl::client {

static base::Record<std::string> STRUCTURE_MODEL();
static base::Null<Family> kitFamily(base::Ref<WorldPlacement> p);
static base::Ref<PlacedObject> boxed(Family family, std::string name, std::string model, base::Ref<BankSite> p);

static base::Record<std::string> STRUCTURE_MODEL() {
  static thread_local const base::Record<std::string> value = {{"outer", "node"}, {"middle", "node"}, {"gate", "gate"}, {"core", "core"}};
  return value;
}

static base::Null<Family> kitFamily(base::Ref<WorldPlacement> p) {
  if (p->layer == Layer::floor || p->layer == Layer::roof || p->layer == Layer::cover) return base::none;
  if (p->layer == Layer::wall || p->layer == Layer::edge) return Family::wall;
  if (p->layer == Layer::scenery) return Family::street;
  return *base::enumFrom<Family>(base::str(p->layer));
}

static base::Ref<PlacedObject> boxed(Family family, std::string name, std::string model, base::Ref<BankSite> p) {
  return base::make<PlacedObject>({.family = family,
                                   .name = name,
                                   .model = model,
                                   .install = base::make<InstallBox>({.kind = InstallTag::box,
                                                                      .x = p->x,
                                                                      .y = p->y,
                                                                      .bottom = p->bottom,
                                                                      .yaw = p->yaw,
                                                                      .width = p->width,
                                                                      .depth = p->depth,
                                                                      .height = p->height})});
}

base::Ref<Inventory> inventory(base::Ref<InventoryInput> input) {
  const auto map = input->map;
  const auto kit = input->kit;
  const auto plan = planWorld(map, base::make<PlanOptions>({.kit =
                                                                [&] {
                                                                  const base::Record<base::Ref<KitDims>> dimensions;
                                                                  for (const auto& key : kit.keys()) dimensions.set(key, kit[key]);
                                                                  return dimensions;
                                                                }(),
                                                            .scenery = true,
                                                            .objectiveRadius = input->objectiveRadius}));
  const auto streetDressingResult = streetDressing(map, plan, [&] {
    const base::Record<base::Ref<KitDims>> dimensions;
    for (const auto& key : kit.keys()) dimensions.set(key, kit[key]);
    return dimensions;
  }());
  const auto streetscape = streetDressingResult->streetscape;
  const auto lowerCity = streetDressingResult->lowerCity;
  const auto lanterns = streetDressingResult->lanterns;
  const auto signs = streetDressingResult->signs;
  const auto footed = streetDressingResult->footed;
  const auto stock = filteredStock(plan->placements, streetscape.map([](base::Ref<BuildingPlace> p) -> base::Ref<StreetVolume> { return p; }), [&] {
    const base::Record<base::Ref<KitDims>> dimensions;
    for (const auto& key : kit.keys()) dimensions.set(key, kit[key]);
    return dimensions;
  }());
  const base::Array<base::Ref<PlacedObject>> objects = {};
  for (const auto& p : plan->placements.concat(signs)) {
    const auto family = kitFamily(p);
    if (!family.has() || !hasKitModel(p->part) || !kit.get(p->part)) continue;
    if (p->layer == Layer::scenery && !stock.has(p) && !signs.includes(p)) continue;
    objects.push(base::make<PlacedObject>(
        {.family = *family,
         .name = p->part,
         .model = kit[p->part]->glb,
         .install = base::make<InstallOrigin>(
             {.kind = InstallTag::origin, .x = p->x, .y = p->y, .elev = p->elev, .yaw = p->yaw, .sx = p->sx, .sy = p->sy, .sz = p->sz})}));
  }
  for (const auto& [family, places] :
       base::Array<std::tuple<Family, base::Array<base::Ref<BuildingPlace>>>>{{Family::building, streetscape}, {Family::lower, lowerCity}}) {
    for (const auto& p : places) {
      const auto files = buildingFiles(base::str(p->kind), WorldQuality::high);
      if (!files) continue;
      const std::string file = CL_GET(*files, variants)[CL_GET(*files, variants).length() - 1];
      const bool furniture = CL_GET(*files, family) == BuildingFilesResultTag::furniture;
      objects.push(boxed(furniture ? Family::furniture : family, base::str(p->kind),
                         base::cat("world/gen/", base::str(CL_GET(*files, family)), "/", file),
                         base::make<BankSite>(
                             {.x = p->x, .y = p->y, .yaw = p->yaw, .bottom = p->bottom, .width = p->width, .depth = p->depth, .height = p->height})));
    }
  }
  for (const auto& l : lanterns)
    objects.push(boxed(
        Family::lantern, "quay-lantern", "world/gen/fixtures/quay-lantern.glb",
        base::make<BankSite>({.x = l->x, .y = l->y, .yaw = l->yaw, .bottom = l->bottom, .width = l->width, .depth = l->depth, .height = l->height})));
  for (const auto& g : exchangeGuides(plan->placements))
    objects.push(boxed(Family::guide, "inset-beacon", "world/gen/fixtures/inset-beacon.glb",
                       base::make<BankSite>({.x = g->x,
                                             .y = g->y,
                                             .yaw = g->yaw,
                                             .bottom = GUIDE_BOX()->bottom,
                                             .width = GUIDE_BOX()->width,
                                             .depth = GUIDE_BOX()->depth,
                                             .height = GUIDE_BOX()->height})));
  for (const auto& m : objectiveMounts(base::make<ObjectiveMountsMap>({.objectives = map->objectives})))
    objects.push(boxed(
        Family::mount, m->kind, base::cat("world/gen/planting/", m->kind, "-high.glb"),
        base::make<BankSite>({.x = m->x, .y = m->y, .yaw = m->yaw, .bottom = m->bottom, .width = m->width, .depth = m->depth, .height = m->height})));
  const auto fill = [&](std::string name, base::Ref<BankSite> s) {
    return base::make<PlacedObject>({.family = Family::foundation,
                                     .name = name,
                                     .model = base::cat("world/gen/edges/", name, ".glb"),
                                     .install = base::make<InstallFill>({.kind = InstallTag::fill,
                                                                         .x = s->x,
                                                                         .y = s->y,
                                                                         .bottom = s->bottom,
                                                                         .yaw = s->yaw,
                                                                         .width = s->width,
                                                                         .depth = s->depth,
                                                                         .height = s->height})});
  };
  for (const auto& s : quaySites(map->width, map->height, southOverlook(base::make<SouthOverlookMap>({.id = map->id, .walkable = map->walkable}))))
    objects.push(fill("quay", s));
  for (const auto& s : foundationSites(footed.map([](base::Ref<StreetDressingFooted> p) {
         return base::make<FoundationSitesPlaces>(
             {{.x = p->x, .y = p->y, .yaw = p->yaw, .width = p->width, .depth = p->depth, .height = p->height}, p->bottom});
       }),
                                       map->width, map->height, openDrop(map)))
    objects.push(fill("foundation", s));
  for (const auto& s : map->structures) {
    const std::string name = STRUCTURE_MODEL()[base::str(s->kind)];
    const auto entry = input->structures.get(name);
    if (!entry) continue;
    const double scale = fitStructureFootprint(entry->radius, input->structureRadius.get(base::str(s->kind)).orElse(base::NaN));
    objects.push(base::make<PlacedObject>(
        {.family = Family::structure,
         .name = name,
         .model = base::cat("models/", entry->glb),
         .install = base::make<InstallOrigin>(
             {.kind = InstallTag::origin, .x = s->x, .y = s->y, .elev = 0, .yaw = 0, .sx = scale, .sy = scale, .sz = scale})}));
  }
  return base::make<Inventory>({.plan = plan, .objects = objects});
}

}  // namespace cl::client
