#include "client/game/guide/firstCastGuideModel.h"
#include "base/test.h"

namespace cl::client {

CL_TEST("the first cast cue is tied to the live preview and can return after cancellation") {
  const auto label = [&](Action) {
    return "Q";
  };
  test::deepEqual(firstCastGuideModel(false, 0, label), base::make<FirstCastGuideModel>({.column = 0, .key = "Q"}));
  test::equal(firstCastGuideModel(false, base::none, label), base::none);
  test::deepEqual(firstCastGuideModel(false, 0, label), base::make<FirstCastGuideModel>({.column = 0, .key = "Q"}));
}

CL_TEST("the cue follows the aimed slot and names the actual key to release") {
  test::deepEqual(firstCastGuideModel(false, 19,
                                      [&](Action action) {
                                        test::equal(action, "program20");
                                        return "Shift+J";
                                      }),
                  base::make<FirstCastGuideModel>({.column = 7, .key = "J"}));
}

CL_TEST("the cue stays off when an earlier cast has been confirmed") {
  test::equal(firstCastGuideModel(true, 0, [&](Action) { return "Q"; }), base::none);
}

}  // namespace cl::client
