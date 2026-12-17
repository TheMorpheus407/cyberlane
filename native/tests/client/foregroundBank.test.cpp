#include "client/world/foregroundBank.h"
#include "base/test.h"
#include "client/world/fields.h"

namespace cl::client {

static constexpr double width = 32, step = .5;

static base::Ref<Field> walk() {
  static thread_local const base::Ref<Field> value = [] {
    const base::Float32Array d(width * width);
    for (double i = 0; i < d.length(); i++) {
      d.set(i, base::max(-2.5, base::min(2.5, (base::floor(i / width) + .5) * step - 8)));
    }
    return base::make<Field>({.cols = width, .rows = width, .step = step, .range = 2.5, .d = d});
  }();
  return value;
}

CL_TEST("only foreground banks request a silhouette and small units retain their shorter reach") {
  test::equal(foregroundBank(walk(), 8, 4, 8, 22, 4.6), true);
  test::equal(foregroundBank(walk(), 8, 4, 8, 22, 1.3), false);
  test::equal(foregroundBank(walk(), 8, 7.4, 8, 22, 1.3), true);
  test::equal(foregroundBank(walk(), 8, 7.4, 8, 0, 4.6), false);
  test::equal(foregroundBank(walk(), 8, 2, 8, 22, 4.6), false);
}

}  // namespace cl::client
