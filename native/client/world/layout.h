// Every object the world view places on a map (worldView.ts), with the model it installs and how it installs it: the
// same plan and street dressing (streetDressing.ts), the same filters, and the transform each installer applies.
#pragma once

#include <string>

#include "base/base.h"
#include "client/world/placements.h"
#include "client/world/worldPlan.h"
#include "sim/content/data.h"

namespace cl::client {

CL_ENUM(Family, building, lower, furniture, lantern, guide, mount, street, wall, camp, base_, objective, structure, foundation);

CL_ENUM(InstallTag, origin, box, fill);

struct InstallOrigin {
  InstallTag kind = InstallTag::origin;
  double x;
  double y;
  double elev;
  double yaw;
  double sx;
  double sy;
  double sz;
};
CL_FIELDS(InstallOrigin, kind, x, y, elev, yaw, sx, sy, sz);
CL_TAG(InstallOrigin, kind);

struct InstallBox {
  InstallTag kind = InstallTag::box;
  double x;
  double y;
  double bottom;
  double yaw;
  double width;
  double depth;
  double height;
};
CL_FIELDS(InstallBox, kind, x, y, bottom, yaw, width, depth, height);
CL_TAG(InstallBox, kind);

struct InstallFill {
  InstallTag kind = InstallTag::fill;
  double x;
  double y;
  double bottom;
  double yaw;
  double width;
  double depth;
  double height;
};
CL_FIELDS(InstallFill, kind, x, y, bottom, yaw, width, depth, height);
CL_TAG(InstallFill, kind);

/** origin: the model's origin at (x, elev, y), scaled per axis (the kit). box: its bounds' bottom centre at (x, bottom, y),
 *  one scale that fits the box (BuildingMesh). fill: its bounds stretched to the box (the retaining castings). */
using Install = base::Union<InstallOrigin, InstallBox, InstallFill>;

struct PlacedObject {
  Family family;
  std::string name;
  /** Path below art/. */
  std::string model;
  Install install;
};
CL_FIELDS(PlacedObject, family, name, model, install);

struct KitEntry : KitDims {
  std::string glb;
};
CL_FIELDS_EXTENDS(KitEntry, KitDims, glb);

struct StructureModelEntry {
  std::string glb;
  double radius;
};
CL_FIELDS(StructureModelEntry, glb, radius);

struct InventoryInput {
  base::Ref<sim::MapData> map;
  base::Record<base::Ref<KitEntry>> kit;
  base::Record<double> objectiveRadius;
  base::Record<base::Ref<StructureModelEntry>> structures;
  /** Collision radius of each structure kind (balance.json). */
  base::Record<double> structureRadius;
};
CL_FIELDS(InventoryInput, map, kit, objectiveRadius, structures, structureRadius);

struct Inventory {
  base::Ref<WorldPlan> plan;
  base::Array<base::Ref<PlacedObject>> objects;
};
CL_FIELDS(Inventory, plan, objects);

base::Ref<Inventory> inventory(base::Ref<InventoryInput> input);

}  // namespace cl::client
