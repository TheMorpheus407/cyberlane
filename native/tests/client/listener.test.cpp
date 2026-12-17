// Where the match is heard (client/audio/mixModel.h spatialize, view/intents.h CameraFocus): the camera's focus, its
// zoom, and how much wider than 16:9 the view is. Native only: the browser had no width.
#include <cmath>
#include <string>

#include "base/test.h"
#include "client/audio/mixModel.h"

namespace cl::client {

namespace {

bool near(double a, double b) {
  return std::abs(a - b) < 1e-4;
}

/** The sheet's formula (docs/unreal/modules/audio/sheet.md, section 4) with the width, written out again. */
SpatialResult expected(double east, double south, double zoom, double width) {
  const double z = std::fmax(0.65, std::fmin(1.65, zoom));
  const double w = std::fmax(1, std::fmin(3, width));
  const double dx = east / z / w;
  const double dy = south * 1.2 / z;
  const double d = std::hypot(dx, dy);
  const double gain = d <= 11 ? 1 : d >= 32 ? 0 : std::pow(1 - (d - 11) / 21, 1.6);
  return {.gain = gain, .pan = std::fmax(-0.85, std::fmin(0.85, dx / 13.5 * 0.85))};
}

}  // namespace

CL_TEST("listener: a view of 16:9 or narrower hears with the browser's numbers") {
  // The listener away from the origin, a sound 11 m east of it: full gain, pan 0.6926 (sheet, section 4).
  for (const double width : {1.0, 0.84375, 0.0, -2.0}) {
    const auto at = spatialize(124, 40, 113, 40, 1, false, width);
    test::ok(near(at->gain, 1) && near(at->pan, 0.6926), "width " + std::to_string(width) + " counts as 1");
    const auto plain = spatialize(124, 40, 113, 40, 1, false);
    test::equal(at->gain, plain->gain, "the same gain as without a width");
    test::equal(at->pan, plain->pan, "the same pan as without a width");
  }
  const auto north = spatialize(113, 20, 113, 40, 1, false, 1);
  test::ok(near(north->gain, 0.2135) && near(north->pan, 0), "20 m north at zoom 1");
}

CL_TEST("listener: a wider view hears its edge where a 16:9 view hears its edge") {
  // 3440 x 1440: width (3440 / 1440) / (16 / 9) = 1.34375; the view's edge at the focus's row is 24 m * tan(17.5 deg) *
  // 2.3889 = 18.08 m out, which is heard as a 16:9 view's edge 13.45 m out: pan 0.847, gain 0.8198.
  const double width = 3440.0 / 1440.0 / (16.0 / 9.0);
  const double edge = 24 * std::tan(17.5 * 3.14159265358979323846 / 180) * 3440.0 / 1440.0;
  const auto right = spatialize(50 + edge, 60, 50, 60, 1, false, width);
  test::ok(near(right->gain, 0.8198) && near(right->pan, 0.8470), "the right edge");
  const auto left = spatialize(50 - edge, 60, 50, 60, 1, false, width);
  test::ok(near(left->gain, 0.8198) && near(left->pan, -0.8470), "the left edge");
  const auto mono = spatialize(50 - edge, 60, 50, 60, 1, true, width);
  test::ok(near(mono->gain, 0.8198) && mono->pan == 0, "mono keeps the gain");
  // The depth is not stretched: 20 m north is the same as on a 16:9 view.
  const auto north = spatialize(50, 40, 50, 60, 1, false, width);
  test::ok(near(north->gain, 0.2135) && near(north->pan, 0), "20 m north");
  // Zoom and width together, and the width held at 3.
  for (const double zoom : {0.79, 1.0, 1.375}) {
    for (const double w : {1.2, 1.34375, 2.0, 3.0, 5.0}) {
      for (const double east : {-30.0, -14.0, 9.0, 21.0, 40.0}) {
        const auto got = spatialize(50 + east, 66, 50, 60, zoom, false, w);
        const auto want = expected(east, 6, zoom, w);
        test::ok(near(got->gain, want.gain) && near(got->pan, want.pan),
                 "zoom " + std::to_string(zoom) + ", width " + std::to_string(w) + ", " + std::to_string(east) + " m east");
      }
    }
  }
}

CL_TEST("listener: what is out of hearing at the camera is still dropped") {
  // The director starts no sound at or below gain 0.01 and says no line below 0.22 (client/frame/audio.cpp play and
  // sayLine): at the camera's focus, a fight in the middle of the view is in full, one 40 m beside it is not heard.
  test::ok(spatialize(120, 25, 120, 25, 1, false, 1)->gain == 1, "a fight in the middle of the view");
  test::ok(spatialize(160, 25, 120, 25, 1, false, 1)->gain <= 0.01, "a fight 40 m beside the view");
  // On a view of 3440 x 1440 the edge is 18 m out: 40 m beside it is faint (0.027), 50 m is out of hearing.
  test::ok(near(spatialize(160, 25, 120, 25, 1, false, 1.34375)->gain, expected(40, 0, 1, 1.34375).gain), "40 m beside a wide view");
  test::ok(spatialize(170, 25, 120, 25, 1, false, 1.34375)->gain <= 0.01, "50 m beside a wide view");
}

}  // namespace cl::client
