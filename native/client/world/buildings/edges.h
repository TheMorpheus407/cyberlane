#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::client {

struct AtResult {
  double x;
  double y;
};
CL_FIELDS(AtResult, x, y);

struct FrameResult {
  double x;
  double y;
  double yaw;
  double nx;
  double ny;
};
CL_FIELDS(FrameResult, x, y, yaw, nx, ny);

class StreetEdge {
 public:
  double length;

 private:
  base::Array<double> ends = {0};
  base::Array<double> vertices;

 public:
  explicit StreetEdge(base::Array<double> vertices);
  base::Ref<AtResult> at(double metres);
  base::Ref<FrameResult> frame(double metres, double width);
};

std::string streetDistrict(base::Ref<sim::MapData> map, double x, double y);

}  // namespace cl::client
