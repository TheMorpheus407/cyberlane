#include "client/world/contours.h"

#include <tuple>

#include "base/inexact.h"
#include "client/world/fields.h"

namespace cl::client {

static void reverseLoop(base::Array<double> loop);

/** Closed loops of the field's zero line (marching squares with linear interpolation, saddles split). */
base::Array<base::Array<double>> traceLoops(base::Ref<Field> f) {
  const double cols = f->cols;
  const double rows = f->rows;
  const double step = f->step;
  const auto at = [&](double i, double j) -> double {
    return (i < 0 || j < 0 || i >= cols || j >= rows ? f->range : f->d[j * cols + i]);
  };
  const double W = cols + 2;
  // Edge ids: horizontal edge from sample (i, j) to (i + 1, j), vertical from (i, j) to (i, j + 1); i, j from -1.
  const auto hId = [&](double i, double j) -> double {
    return ((j + 1) * W + (i + 1)) * 2;
  };
  const auto vId = [&](double i, double j) -> double {
    return ((j + 1) * W + (i + 1)) * 2 + 1;
  };
  const base::Map<double, base::Array<double>> point{};
  const base::Array<base::Array<double>> segs{};
  const auto lerp = [&](double a, double b) -> double {
    return (a == b ? 0.5 : a / (a - b));
  };
  const auto px = [&](double i) -> double {
    return (i + 0.5) * step;
  };
  for (double j = -1; j < rows; j++) {
    for (double i = -1; i < cols; i++) {
      const double tl = at(i, j);
      const double tr = at(i + 1, j);
      const double br = at(i + 1, j + 1);
      const double bl = at(i, j + 1);
      const double code = base::bitOr(base::bitOr(base::bitOr(tl < 0 ? 8 : 0, tr < 0 ? 4 : 0), br < 0 ? 2 : 0), bl < 0 ? 1 : 0);
      if (code == 0 || code == 15) continue;
      const double T = hId(i, j);
      const double B = hId(i, j + 1);
      const double L = vId(i, j);
      const double R = vId(i + 1, j);
      if (!point.has(T)) point.set(T, {px(i) + lerp(tl, tr) * step, px(j)});
      if (!point.has(B)) point.set(B, {px(i) + lerp(bl, br) * step, px(j + 1)});
      if (!point.has(L)) point.set(L, {px(i), px(j) + lerp(tl, bl) * step});
      if (!point.has(R)) point.set(R, {px(i + 1), px(j) + lerp(tr, br) * step});
      const double centre = (tl + tr + br + bl) / 4;
      switch (base::toInt32(code)) {
        case 1:
        case 14:
          segs.push({L, B});
          break;
        case 2:
        case 13:
          segs.push({B, R});
          break;
        case 3:
        case 12:
          segs.push({L, R});
          break;
        case 4:
        case 11:
          segs.push({T, R});
          break;
        case 6:
        case 9:
          segs.push({T, B});
          break;
        case 7:
        case 8:
          segs.push({L, T});
          break;
        case 5:
          // tr and bl inside: joined through the middle if the centre is inside too.
          if (centre < 0)
            segs.push({L, T}, {B, R});
          else
            segs.push({L, B}, {T, R});
          break;
        case 10:
          if (centre < 0)
            segs.push({T, R}, {L, B});
          else
            segs.push({L, T}, {B, R});
          break;
        default:
          break;
      }
    }
  }
  const base::Map<double, base::Array<double>> byPoint{};
  segs.forEach([&](base::Array<double> seg, double k) {
    const double a = seg[0];
    const double b = seg[1];
    for (const auto& p : base::Array<double>{a, b}) {
      const auto list = byPoint.get(p);
      if (list)
        list->push(k);
      else
        byPoint.set(p, {k});
    }
  });
  const base::Uint8Array used(segs.length());
  const base::Array<base::Array<double>> loops{};
  for (double s0 = 0; s0 < segs.length(); s0++) {
    if (base::truthy(used[s0])) continue;
    used.set(s0, 1);
    const base::Array<double> ids{segs[s0][0], segs[s0][1]};
    double cur = segs[s0][1];
    for (;;) {
      const auto next = byPoint.get(cur).orElse(base::Array<double>{}).find([&](double k) { return !base::truthy(used[k]); });
      if (!next.has()) break;
      used.set(*next, 1);
      const double a = segs[*next][0];
      const double b = segs[*next][1];
      cur = a == cur ? b : a;
      if (cur == ids[0]) break;
      ids.push(cur);
    }
    if (ids.length() < 3) continue;
    const base::Array<double> loop{};
    for (const auto& id : ids) {
      for (const auto& coordinate : base::Array<double>(*point.get(id))) loop.push(coordinate);
    }
    loops.push(loop);
  }
  // Orientation: walkable on the right-hand side (map x right, y down: the right of (1, 0) is (0, 1)).
  for (const auto& loop : loops) {
    // Probe the side of the first segment.
    const double ax = loop[0];
    const double ay = loop[1];
    const double bx = loop[2];
    const double by = loop[3];
    const double l = base::truthyOr(base::inexact::hypot(bx - ax, by - ay), 1);
    const double rx = -(by - ay) / l;
    const double ry = (bx - ax) / l;
    const double right = sampleField(f, (ax + bx) / 2 + rx * 0.1, (ay + by) / 2 + ry * 0.1);
    const double left = sampleField(f, (ax + bx) / 2 - rx * 0.1, (ay + by) / 2 - ry * 0.1);
    if (right > left) reverseLoop(loop);
  }
  return loops;
}

static void reverseLoop(base::Array<double> loop) {
  const double n = loop.length() / 2;
  for (double a = 0, b = n - 1; a < b; a++, b--) {
    const double x = loop[a * 2];
    const double y = loop[a * 2 + 1];
    loop.set(a * 2, loop[b * 2]);
    loop.set(a * 2 + 1, loop[b * 2 + 1]);
    loop.set(b * 2, x);
    loop.set(b * 2 + 1, y);
  }
}

/** Douglas-Peucker on a closed loop; keeps the two points farthest apart and every point off the line by > tol. */
base::Array<double> simplifyLoop(base::Array<double> loop, double tol) {
  const double n = loop.length() / 2;
  if (n <= 4) return loop.slice();
  // Split at point 0 and the point farthest from it.
  double far = 0;
  double farD = -1;
  for (double k = 1; k < n; k++) {
    const double d = base::inexact::hypot(loop[k * 2] - loop[0], loop[k * 2 + 1] - loop[1]);
    if (d > farD) {
      farD = d;
      far = k;
    }
  }
  const base::Uint8Array keep(n);
  keep.set(0, 1);
  keep.set(far, 1);
  const base::Array<std::tuple<double, double>> stack{{0, far}, {far, n}};
  while (stack.length() > 0) {
    const auto [a, b] = *stack.pop();
    if (b - a < 2) continue;
    const double ax = loop[a * 2];
    const double ay = loop[a * 2 + 1];
    const double bx = loop[base::mod(b, n) * 2];
    const double by = loop[base::mod(b, n) * 2 + 1];
    const double lx = bx - ax;
    const double ly = by - ay;
    const double len = base::truthyOr(base::inexact::hypot(lx, ly), 1e-9);
    double best = -1;
    double bestD = tol;
    for (double k = a + 1; k < b; k++) {
      const double d = base::abs((loop[k * 2] - ax) * ly - (loop[k * 2 + 1] - ay) * lx) / len;
      if (d > bestD) {
        bestD = d;
        best = k;
      }
    }
    if (best >= 0) {
      keep.set(best, 1);
      stack.push({a, best}, {best, b});
    }
  }
  const base::Array<double> out{};
  for (double k = 0; k < n; k++)
    if (base::truthy(keep[k])) out.push(loop[k * 2], loop[k * 2 + 1]);
  return out;
}

}  // namespace cl::client
