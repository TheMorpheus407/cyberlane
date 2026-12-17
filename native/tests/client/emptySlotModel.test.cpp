#include "client/game/guide/emptySlotModel.h"
#include "base/test.h"

namespace cl::client {

CL_TEST("the empty slot message points back to base when purchases are unavailable") {
  test::equal(emptySlotMessage("Q", false, "P"), "Q empty · Return to base to buy");
}

CL_TEST("the empty slot message shows the bound keys when purchases are available") {
  test::equal(emptySlotMessage("Shift+J", true, "K"), "Shift+J empty · Buy in shop (K)");
}

}  // namespace cl::client
