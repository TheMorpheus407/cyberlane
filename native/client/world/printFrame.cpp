#include "client/world/printFrame.h"

#include "base/inexact.h"

namespace cl::client {

/** Keep the centre of the painted footprint as a reversed street baseline turns towards the reader. */
base::Ref<Frame> printFrame(base::Ref<Frame> frame, double cx, double cy) {
  const double a = frame->a;
  const double b = frame->b;
  const double c = frame->c;
  const double d = frame->d;
  const double e = frame->e;
  const double f = frame->f;
  double angle = base::inexact::atan2(b, a);
  if (angle > base::inexact::PI / 2) angle -= base::inexact::PI;
  if (angle < -base::inexact::PI / 2) angle += base::inexact::PI;
  angle = base::max(-base::inexact::PI / 3, base::min(base::inexact::PI / 3, angle));
  const double x = base::inexact::cos(angle), y = base::inexact::sin(angle), sx = base::inexact::hypot(a, b), sy = base::inexact::hypot(c, d);
  const double na = x * sx, nb = y * sx, nc = -y * sy, nd = x * sy;
  return base::make<Frame>({.a = na, .b = nb, .c = nc, .d = nd, .e = e + (a - na) * cx + (c - nc) * cy, .f = f + (b - nb) * cx + (d - nd) * cy});
}

}  // namespace cl::client
