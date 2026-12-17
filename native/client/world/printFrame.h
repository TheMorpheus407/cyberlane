#pragma once

#include "base/base.h"

namespace cl::client {

struct Frame {
  double a;
  double b;
  double c;
  double d;
  double e;
  double f;
};
CL_FIELDS(Frame, a, b, c, d, e, f);

/** Keep the centre of the painted footprint as a reversed street baseline turns towards the reader. */
base::Ref<Frame> printFrame(base::Ref<Frame> frame, double cx, double cy);

}  // namespace cl::client
