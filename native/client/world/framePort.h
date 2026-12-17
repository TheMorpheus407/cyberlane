#pragma once
#include "base/base.h"
#include "client/game/point.h"

namespace cl::client {

struct Rect : Point {
  double width;
  double depth;
};
CL_FIELDS_EXTENDS(Rect, Point, width, depth);

struct Shop : Point {
  double sx;
};
CL_FIELDS_EXTENDS(Shop, Point, sx);

struct PortText {
  double width;
  double depth;
};
CL_FIELDS(PortText, width, depth);

base::Ref<PortText> PORT_TEXT();

/** Reserve both the printed field and the whole machined berth, including its ring. */
base::Ref<Point> portLabel(base::Ref<Rect> apron, base::Array<base::Ref<Point>> berths, base::Array<base::Ref<Shop>> shops);

struct Court : Point {
  double r;
  base::Array<base::Ref<Point>> spawns;
};
CL_FIELDS_EXTENDS(Court, Point, r, spawns);

/** Keep the entire brass frame and its embedded lamps clear of every arrival ring. */
base::Ref<Shop> exchangeMark(base::Ref<Court> base_, base::Ref<Point> nominal);

}  // namespace cl::client
