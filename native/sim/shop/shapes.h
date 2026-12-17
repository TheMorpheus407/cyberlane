// Delivery-shape switching, hit-rule switching, and condition/delay wrapping for the shop catalogue.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/programs/types.h"
#include "sim/shop/format.h"
#include "sim/shop/tree.h"
#include "sim/shop/types.h"

namespace cl::sim {

struct ShapeTemplate {
  std::string block;
  std::string label;
  std::string slot;
  bool friendly;
  bool hostile;
  base::Fn<base::Ref<PlainNode>(base::Array<base::Ref<PlainNode>> payload, double range, double radius, bool ally)> make;
};
CL_FIELDS(ShapeTemplate, block, label, slot, friendly, hostile, make);

base::Record<base::Ref<ShapeTemplate>> SHAPE_BY_BLOCK();

base::Array<base::Ref<PlainNode>> payloadOf(base::Ref<PlainNode> node);

bool isHelpfulPayload(base::Array<base::Ref<PlainNode>> nodes);

/** Emits shape-switch, hit-rule-switch, and condition/delay wrapper steps for `def`. */
void stepShapesAndWrappers(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def,
                           base::Array<base::Ref<VisitedNode>> visited, base::Array<base::Ref<CatalogueStep>> out);

}  // namespace cl::sim
