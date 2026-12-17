#include "client/world/kitchenVents.h"

#include "client/world/buildings/layout.h"
#include "client/world/shopPlan.h"

namespace cl::client {

namespace {
struct SocketsValue {
  base::Array<double> offset;
  double depth;
  double channel;
};
CL_FIELDS(SocketsValue, offset, depth, channel);
}  // namespace

static base::Record<base::Ref<SocketsValue>, BuildingKind> sockets();

/** The copper kitchen flues use the source GLB's +Z frontage and width-normalised coordinates. */
static base::Record<base::Ref<SocketsValue>, BuildingKind> sockets() {
  static thread_local const base::Record<base::Ref<SocketsValue>, BuildingKind> value = {
      {BuildingKind::bao, base::make<SocketsValue>({.offset = {-.3825, 1.0601, -.4172}, .depth = 1.0936, .channel = 0})},
      {BuildingKind::bao_corner, base::make<SocketsValue>({.offset = {-.0613, .7822, .0931}, .depth = .4873, .channel = 1})},
  };
  return value;
}

base::Array<base::Ref<KitchenVentsResult>> kitchenVents(base::Array<base::Ref<BuildingPlace>> places) {
  return places.flatMap([&](base::Ref<BuildingPlace> p) -> base::Array<base::Ref<KitchenVentsResult>> {
    if (p->kind != BuildingKind::bao && p->kind != BuildingKind::bao_corner) return {};
    const auto socket = sockets()[p->kind];
    const base::Array<double> offset = socket->offset;
    const double depth = socket->depth;
    const double channel = socket->channel;
    const double across = offset[0];
    const double height = offset[1];
    const double forward = offset[2];
    const double scale = base::min(p->width, p->height / height, p->depth / depth);
    const auto [x, z] = bayPoint(p, across * scale, forward * scale);
    return {base::make<KitchenVentsResult>({.x = x, .y = p->bottom + height * scale, .z = z, .channel = channel, .phase = p->x * .47 + p->y})};
  });
}

}  // namespace cl::client
