#include "client/world/buildings/edges.h"

#include "base/inexact.h"
#include "client/world/fields.h"
#include "sim/content/data.h"

namespace cl::client {

StreetEdge::StreetEdge(base::Array<double> vertices) {
  this->vertices = vertices;
  double length = 0;
  for (double i = 0; i < vertices.length(); i += 2) {
    const double j = base::mod(i + 2, vertices.length());
    length += base::inexact::hypot(vertices[j] - vertices[i], vertices[j + 1] - vertices[i + 1]);
    this->ends.push(length);
  }
  this->length = length;
}

base::Ref<AtResult> StreetEdge::at(double metres) {
  const double d = base::mod(base::mod(metres, this->length) + this->length, this->length);
  double low = 0, high = this->ends.length() - 1;
  while (low + 1 < high) {
    const double mid = base::ushr(low + high, 1);
    if (this->ends[mid] <= d)
      low = mid;
    else
      high = mid;
  }
  const double i = low * 2, j = base::mod(i + 2, this->vertices.length());
  const double t = (d - this->ends[low]) / (this->ends[high] - this->ends[low]);
  return base::make<AtResult>({
      .x = this->vertices[i] * (1 - t) + this->vertices[j] * t,
      .y = this->vertices[i + 1] * (1 - t) + this->vertices[j + 1] * t,
  });
}

base::Ref<FrameResult> StreetEdge::frame(double metres, double width) {
  const auto a = this->at(metres - width / 2), b = this->at(metres + width / 2), centre = this->at(metres);
  const double dx = b->x - a->x, dy = b->y - a->y;
  // A chord gives curved rows a common building line without kinking a single facade.
  const double yaw = base::inexact::atan2(-dy, dx);
  return base::make<FrameResult>({
      .x = centre->x,
      .y = centre->y,
      .yaw = yaw,
      .nx = base::inexact::sin(yaw),
      .ny = base::inexact::cos(yaw),
  });
}

std::string streetDistrict(base::Ref<sim::MapData> map, double x, double y) {
  sim::WalkShape nearest = map->walkable[0];
  double minimum = base::Infinity;
  for (const auto& s : map->walkable) {
    const double distance = base::abs(shapeDistance(s, x, y));
    if (distance < minimum) {
      nearest = s;
      minimum = distance;
    }
  }
  return CL_GET(nearest, tag);
}

}  // namespace cl::client
